#include "preload.h"

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <thread>

#include "impacto.h"
#include "io/memorystream.h"
#include "io/vfs.h"
#include "log.h"
#include "profile/vm.h"
#include "renderer/renderer.h"
#include "vm/vm.h"
#include "workqueue.h"

namespace Impacto {
namespace Preload {

namespace {

struct Picture {
  std::string Mount;
  uint32_t Id = 0;
  std::shared_ptr<const Texture> Data;  // empty while it is being read, and again once it is in the graphics memory
  std::shared_ptr<const std::vector<uint8_t>> Layout;  // of a character
  bool Failed = false;
  bool Claimed = false;  // a loader has it: it is not sent
  uint32_t Sent = 0;     // the texture
  int Width = 0, Height = 0, Rows = 0;  // and how much of it is there
  int Uses = 0;
  bool Ready() const { return Sent != 0 && Rows == Height; }
  size_t Bytes() const { return (Data ? Data->Buffer.size() : 0) + (size_t)(Sent ? Width * Height * 4 : 0); }
};

std::vector<uint32_t> Unwanted;  // textures to delete (on the main thread)

constexpr size_t MaxBytes = 300u << 20;  // some 35 full screens
constexpr size_t FrameBytes = 2u << 20;  // sent in one frame
constexpr size_t LookAhead = 7;

std::mutex Mutex;
std::condition_variable Wake, Ready;
std::list<Picture> Kept;  // the one used last first
std::deque<std::pair<std::string, uint32_t>> Wanted;
std::thread Worker;
bool Stop = false;

std::list<Picture>::iterator Find(std::string const& mount, uint32_t id) {
  return std::find_if(Kept.begin(), Kept.end(), [&](Picture const& p) { return p.Id == id && p.Mount == mount; });
}

void Trim() {
  size_t bytes = 0;
  for (auto it = Kept.begin(); it != Kept.end();) {
    bytes += it->Bytes();
    if (it->Uses == 0 && ((bytes > MaxBytes && it->Bytes() != 0) || it->Failed)) {
      if (it->Sent) Unwanted.push_back(it->Sent);
      it = Kept.erase(it);
    } else {
      ++it;
    }
  }
}

// The graphics chip knows no pictures without transparency; made here, the driver need not do it on the main thread
void AddAlpha(Texture& t) {
  if (t.Format != TexFmt_RGB) return;
  std::vector<uint8_t> out((size_t)t.Width * t.Height * 4);
  const uint8_t* __restrict from = t.Buffer.data();
  uint8_t* __restrict to = out.data();
  for (size_t i = 0, n = (size_t)t.Width * t.Height; i < n; i++) {
    to[4 * i] = from[3 * i], to[4 * i + 1] = from[3 * i + 1], to[4 * i + 2] = from[3 * i + 2], to[4 * i + 3] = 0xFF;
  }
  t.Buffer.swap(out);
  t.Format = TexFmt_RGBA;
}

std::shared_ptr<const std::vector<uint8_t>> ReadLayout(std::string const& mount, uint32_t id) {
  if (mount != "chara") return nullptr;
  Io::Stream* stream;
  if (Io::VfsOpen(mount, id + 1, &stream) != IoError_OK) return nullptr;
  auto bytes = std::make_shared<std::vector<uint8_t>>((size_t)std::max<int64_t>(0, stream->Meta.Size));
  const bool ok = stream->Read(bytes->data(), (int64_t)bytes->size()) == (int64_t)bytes->size();
  delete stream;
  return ok ? bytes : nullptr;
}

std::shared_ptr<const Texture> Read(std::string const& mount, uint32_t id) {
  Io::Stream* stream;
  if (Io::VfsOpen(mount, id, &stream) != IoError_OK) return nullptr;
  auto t = std::make_shared<Texture>();
  const bool ok = t->Load(stream);
  delete stream;
  if (ok) AddAlpha(*t);
  return ok ? t : nullptr;
}

void Finish(std::string const& mount, uint32_t id, std::shared_ptr<const Texture> data,
            std::shared_ptr<const std::vector<uint8_t>> layout) {
  if (const auto it = Find(mount, id); it != Kept.end()) {
    it->Failed = data == nullptr;
    it->Data = std::move(data);
    if (layout) it->Layout = std::move(layout);
  }
  Trim();
  Ready.notify_all();
}

void Work() {
  std::unique_lock lock(Mutex);
  while (true) {
    Wake.wait(lock, [] { return Stop || !Wanted.empty(); });
    if (Stop) return;
    const auto [mount, id] = Wanted.front();
    Wanted.pop_front();
    if (Find(mount, id) != Kept.end()) continue;
    Kept.push_front({.Mount = mount, .Id = id});
    lock.unlock();
    WorkQueue::Busy++;
    auto layout = ReadLayout(mount, id);
    auto data = Read(mount, id);
    WorkQueue::Busy--;
    lock.lock();
    Finish(mount, id, std::move(data), std::move(layout));
  }
}

// An expression that is one plain number; moves p behind it.
std::optional<int> Number(std::span<const uint8_t> d, size_t& p) {
  std::optional<int> value;
  int parts = 0;
  while (p + 8 < d.size() && d[p] != 0) {
    const uint8_t b = d[p];
    if (b & 0x80) {
      int x = b & 0x1F;
      switch (b & 0x60) {
        case 0x00: x = (x ^ 0x10) - 0x10, p += 2; break;
        case 0x20: x = ((x << 8 | d[p + 1]) ^ 0x1000) - 0x1000, p += 3; break;
        case 0x40: x = ((x << 16 | d[p + 2] << 8 | d[p + 1]) ^ 0x100000) - 0x100000, p += 4; break;
        default: x = (int)(d[p + 1] | d[p + 2] << 8 | d[p + 3] << 16 | (uint32_t)d[p + 4] << 24), p += 6; break;
      }
      value = x;
      parts++;
    } else {
      p += 2;
      parts += 2;
    }
  }
  p++;
  return parts == 1 ? value : std::nullopt;
}

}  // namespace

void Look(uint32_t scriptBuffer, uint32_t offset) {
#if IMPACTO_HAVE_THREADS
  if (Profile::Vm::GameInstructionSet != Vm::InstructionSet::SGHD || scriptBuffer >= Vm::MaxLoadedScripts) return;
  const std::span<const uint8_t> d = Vm::ScriptBuffers[scriptBuffer];
  std::vector<std::pair<std::string, uint32_t>> found;
  // the code ends where the first text begins; 12 KB are several minutes of the story
  const size_t end = std::min<size_t>(d.size(), offset + 12288);
  for (size_t p = offset; p + 16 < end && found.size() < LookAhead; p++) {
    if (d[p] != 0x10 || (d[p + 1] != 0x01 && d[p + 1] != 0x05)) continue;  // BGload, CHAload
    const bool character = d[p + 1] == 0x05;
    size_t q = p + (character ? 3 : 2);
    const auto buffer = Number(d, q);
    if (!buffer || *buffer < 1 || *buffer > 128 || (*buffer & (*buffer - 1)) != 0) continue;
    const auto id = Number(d, q);
    if (!id || *id < 0 || (!character && (*id & 0xFF000000)) || (*id & 0xFFFF) >= 2000) continue;
    std::pair<std::string, uint32_t> item{character ? "chara" : "bg", (uint32_t)*id & 0xFFFF};
    if (std::find(found.begin(), found.end(), item) == found.end()) found.push_back(std::move(item));
    p = q - 1;
  }
  std::lock_guard lock(Mutex);
  Wanted.clear();
  for (auto it = found.rbegin(); it != found.rend(); ++it) {  // the next one is kept the longest
    if (const auto k = Find(it->first, it->second); k != Kept.end()) Kept.splice(Kept.begin(), Kept, k);
  }
  for (auto& item : found)
    if (Find(item.first, item.second) == Kept.end()) Wanted.push_back(std::move(item));
  if (Wanted.empty()) return;
  if (!Worker.joinable()) Worker = std::thread(Work);
  Wake.notify_one();
#endif
}

bool Load(std::string const& mount, uint32_t id, Texture& out) {
  if (id == 0xFFFF) return false;  // "nothing"
  std::unique_lock lock(Mutex);
  std::erase_if(Wanted, [&](auto const& w) { return w.second == id && w.first == mount; });
  if (const auto it = Find(mount, id); it != Kept.end()) it->Claimed = true;
  Ready.wait(lock, [&] {
    const auto it = Find(mount, id);
    return it == Kept.end() || it->Data || it->Failed || it->Ready();
  });
  auto it = Find(mount, id);
  std::shared_ptr<const Texture> data;
  if (it != Kept.end() && it->Data) {
    data = it->Data;
    it->Claimed = false;
    Kept.splice(Kept.begin(), Kept, it);
    lock.unlock();
  } else {
    const bool there = it != Kept.end();
    if (!there) Kept.push_front({.Mount = mount, .Id = id});
    lock.unlock();
    auto layout = there ? nullptr : ReadLayout(mount, id);
    data = Read(mount, id);
    if (!there) {
      lock.lock();
      Finish(mount, id, data, std::move(layout));
      lock.unlock();
    }
  }
  if (!data) return false;
  out = *data;
  return true;
}

void Pump() {
  if (!Renderer) return;
  std::vector<uint32_t> gone;
  std::unique_lock lock(Mutex);
  gone.swap(Unwanted);
  size_t left = FrameBytes;
  // the one that is needed next is the first in line
  for (auto& p : Kept) {
    if (left == 0) break;
    if (!p.Data || p.Claimed || p.Failed || p.Ready()) continue;
    const auto data = p.Data;
    if (!p.Sent) {
      p.Width = data->Width, p.Height = data->Height, p.Rows = 0;
      p.Sent = Renderer->BeginTexture(data->Format, p.Width, p.Height);
      if (!p.Sent) {
        p.Claimed = true;  // (cannot be sent in pieces)
        continue;
      }
    }
    const size_t row = (size_t)p.Width * 4;
    const int rows = std::min(p.Height - p.Rows, (int)std::max<size_t>(1, left / row));
    Renderer->FillTexture(p.Sent, data->Format, data->Buffer.data(), p.Width, p.Rows, rows);
    p.Rows += rows;
    left -= std::min(left, row * (size_t)rows);
    if (p.Ready()) p.Data.reset();
  }
  lock.unlock();
  for (const uint32_t id : gone) Renderer->FreeTexture(id);
}

bool Take(std::string const& mount, uint32_t id, uint32_t& texture, int& width, int& height) {
  if (!Renderer) return false;
  std::lock_guard lock(Mutex);
  const auto it = Find(mount, id);
  if (it == Kept.end() || (!it->Ready() && (!it->Data || it->Claimed || !it->Sent))) return false;
  if (!it->Ready()) {  // the rest of it now
    Renderer->FillTexture(it->Sent, it->Data->Format, it->Data->Buffer.data(), it->Width, it->Rows, it->Height - it->Rows);
    it->Rows = it->Height;
    it->Data.reset();
  }
  it->Uses++;
  texture = it->Sent, width = it->Width, height = it->Height;
  Kept.splice(Kept.begin(), Kept, it);
  return true;
}

bool Release(uint32_t texture) {
  if (texture == 0) return false;
  std::lock_guard lock(Mutex);
  const auto it = std::find_if(Kept.begin(), Kept.end(), [&](Picture const& p) { return p.Sent == texture; });
  if (it == Kept.end()) return false;
  if (it->Uses > 0) it->Uses--;
  return true;
}

Io::Stream* OpenLayout(std::string const& mount, uint32_t id) {
  {
    std::lock_guard lock(Mutex);
    if (const auto it = Find(mount, id); it != Kept.end() && it->Layout) {
      void* copy = std::malloc(it->Layout->size());
      std::memcpy(copy, it->Layout->data(), it->Layout->size());
      return new Io::MemoryStream(copy, (int64_t)it->Layout->size(), true);
    }
  }
  Io::Stream* stream;
  return Io::VfsOpen(mount, id + 1, &stream) == IoError_OK ? stream : nullptr;
}

void Shutdown() {
  {
    std::lock_guard lock(Mutex);
    Stop = true;
  }
  Wake.notify_all();
  if (Worker.joinable()) Worker.join();
}

}  // namespace Preload
}  // namespace Impacto
