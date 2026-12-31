#include "debugtools.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <vector>

#include <SDL3/SDL_events.h>

#include "audio/audiochannel.h"
#include "audio/audiosystem.h"
#include "background2d.h"
#include "character2d.h"
#include "data/savesystem.h"
#include "data/tipssystem.h"
#include "profile/data/tipssystem.h"
#include "games/noah/noah.h"
#include "games/sghd/phone.h"
#include "games/sg0/phone.h"
#include "inputsystem.h"
#include "log.h"
#include "mem.h"
#include "profile/configsystem.h"
#include "profile/data/savesystem.h"
#include "profile/game.h"
#include "profile/scriptvars.h"
#include "profile/vm.h"
#include "text/dialoguepage.h"
#include "ui/ui.h"
#include "userconfig.h"
#include "spritesheet.h"
#include "video/videosystem.h"
#include "vm/interface/input.h"
#include "vm/vm.h"

#ifndef IMPACTO_DISABLE_IMGUI
#include <imgui.h>
#include <imgui_internal.h>
#endif
#include <set>

namespace Impacto {
namespace DebugTools {

using namespace Impacto::Profile::ScriptVars;

namespace {

struct Snapshot {
  std::string Label;
  std::string Script;
  int ScriptId = -1, Line = -1;
  int64_t When = 0;
  std::vector<int> Scr;
  std::vector<uint8_t> Flags;
  Vm::VmState Vm;
  std::vector<uint8_t> Game;  // the game's own state kept in saves (S;G: the phone)
  std::vector<int> Sprites;   // system textures loaded by the scripts: surface, archive, file
};

struct JumpRequest {
  int Thread = -1, Buffer = 3, ScriptId = 0, Label = 0;
  bool ClearStack = false;
};

constexpr int Speeds[] = {1, 2, 4, 8, 16, 32, 64};

int Speed = 1;
bool Paused = false;
int StepRequests = 0;
bool ForceSkip = false;
int GotoScript = -1, GotoLine = -1;  // "goto": skips on to a line of a script, then plays on at the normal speed
// the language of the porting tools (the ImGui font, Noto Sans CJK, has the Chinese glyphs)
bool Chinese = true;
const char* L(const char* en, const char* zh) { return Chinese ? zh : en; }
bool SkipReadBefore = true;  // the "skip read text only" setting, put back when the forced skip ends
bool AutoSnapshots = true;
size_t MaxHistory = 300;
bool OpenRequest = false;
int Fingers = 0;

std::deque<Snapshot> History;
std::vector<Snapshot> Saved;
bool SavedLoaded = false;
std::optional<Snapshot> PendingRestore;
std::optional<JumpRequest> PendingJump;
std::string LastMessage;

bool IsSghd() { return Profile::Vm::GameInstructionSet == Vm::InstructionSet::SGHD; }
bool IsSg0() { return Profile::Vm::GameInstructionSet == Vm::InstructionSet::SG0; }

int MainThreadIndex() {
  const int id = ScrWork[SW_MAINTHDP] & 0x7FFFFFFF;
  return id >= 0 && id < Vm::MaxThreads ? id : -1;
}

std::string ScriptName(int buffer) {
  if (buffer < 0 || buffer >= Vm::MaxLoadedScripts || Vm::ScriptBuffers[buffer].empty()) return "-";
  return Vm::LoadedScriptMetas[buffer].FileName;
}

// the id of the last checkpoint: the line number in the script (SW_LINEID is not used by every game)
int LastCheckpoint = -1;

Snapshot Capture(std::string label) {
  Snapshot s;
  s.Scr.assign(ScrWork.begin(), ScrWork.end());
  s.Flags.assign(FlagWork.begin(), FlagWork.end());
  Vm::SaveVmState(s.Vm);
  if (IsSghd()) s.Game.assign(SGHD::Phone::SaveData(), SGHD::Phone::SaveData() + SGHD::Phone::SaveDataSize);
  if (IsSg0()) {
    s.Game.resize(SG0::Phone::SaveDataSize);
    SG0::Phone::Save(s.Game.data());
  }
  const int main = MainThreadIndex();
  if (main >= 0) {
    const int buffer = (int)Vm::ThreadPool[main].ScriptBufferId;
    s.Script = ScriptName(buffer);
    s.ScriptId = Vm::ScriptBuffers[buffer].empty() ? -1 : (int)Vm::LoadedScriptMetas[buffer].Id;
  }
  s.Line = LastCheckpoint;
  for (const auto& [surf, loader] : SpriteLoader::Sprites) {
    if (!loader || loader->Status != LoadStatus::Loaded || loader->ArchiveId < 0) continue;
    s.Sprites.insert(s.Sprites.end(), {surf, loader->ArchiveId, loader->FileId});
  }
  s.When = (int64_t)std::time(nullptr);
  const bool hasLine = s.Line >= 0 && s.Line != 0xffff;
  const std::string where = hasLine ? s.Script + " #" + std::to_string(s.Line) : s.Script;
  s.Label = label.empty() ? where : label;
  return s;
}

// what the scripts would load again after a restore: backgrounds, characters, the music
void Resync() {
  for (int i = 0; i < 8; i++) {
    const int surf = ScrWork[SW_BG1SURF + i];
    const int id = ScrWork[SW_BG1NO + i * Profile::Vm::ScrWorkBgStructSize];
    auto it = Backgrounds2D.find(surf);
    if (it == Backgrounds2D.end() || !it->second || it->second->Status == LoadStatus::Loading) continue;
    it->second->LoadAsync((uint32_t)id);
  }
  for (int i = 0; i < (int)MaxCharacters2D; i++) {
    const int surf = ScrWork[SW_CHA1SURF + i];
    if (surf < 0 || surf >= (int)MaxCharacters2D) continue;
    Character2D& cha = Characters2D[surf];
    if (cha.Status == LoadStatus::Loading) continue;
    const size_t off = (size_t)Profile::Vm::ScrWorkChaStructSize * i;
    const int id = ScrWork[SW_CHA1NO + off];
    if (id == 0) {
      if (cha.Status == LoadStatus::Loaded) cha.Unload();
      continue;
    }
    cha.LoadAsync((uint32_t)id | ((uint32_t)ScrWork[SW_CHA1FACE + off] << 16));
  }
  if (Profile::Vm::GameInstructionSet == Vm::InstructionSet::NOAH) {
    Noah::RestoreMusic();
    return;
  }
  const int bgm = ScrWork[SW_BGMREQNO];
  if (bgm >= 0 && bgm < 0xFFFF) {
    Audio::Channels[Audio::AC_BGM0]->Play("bgm", (uint32_t)bgm, true, 0.5f);
  } else {
    Audio::Channels[Audio::AC_BGM0]->Stop(0.5f);
  }
}

void Restore(const Snapshot& s) {
  for (auto* player : Video::Players)
    if (player && player->IsPlaying) player->Stop();
  std::copy_n(s.Scr.begin(), std::min(s.Scr.size(), ScrWork.size()), ScrWork.begin());
  std::copy_n(s.Flags.begin(), std::min(s.Flags.size(), FlagWork.size()), FlagWork.begin());
  Vm::RestoreVmState(s.Vm);
  // the text on screen belongs to the later state: empty and hide the pages; the next message shows the box
  // again when its window is open (SF_MESWINDOW0OPENFL), as after loading a save
  for (DialoguePage& page : DialoguePages) {
    page.Clear();
    page.Hide();
    page.FadeAnimation.Finish();
  }
  if (UI::SelectionMenuPtr && UI::SelectionMenuPtr->State != UI::MenuState::Hidden) {
    UI::SelectionMenuPtr->Hide();
    UI::SelectionMenuPtr->State = UI::MenuState::Hidden;
  }
  if (IsSg0() && s.Game.size() == SG0::Phone::SaveDataSize) SG0::Phone::Load(s.Game.data());
  if (IsSghd() && s.Game.size() == (size_t)SGHD::Phone::SaveDataSize) {
    std::copy(s.Game.begin(), s.Game.end(), SGHD::Phone::SaveData());
    SGHD::Phone::AfterLoad();
  }
  for (size_t i = 0; i + 2 < s.Sprites.size(); i += 3) {
    const int surf = s.Sprites[i];
    if (SpriteLoader::Sprites.contains(surf)) continue;
    SpriteLoader::Sprites.emplace(surf, new SpriteLoader());
    SpriteLoader::Sprites[surf]->LoadAsync(surf, s.Sprites[i + 1], s.Sprites[i + 2]);
  }
  LastCheckpoint = s.Line;
  Resync();
  LastMessage = std::string(L("restored: ", "已恢复：")) + s.Label;
}

void Jump(const JumpRequest& j) {
  const int thread = j.Thread >= 0 ? j.Thread : MainThreadIndex();
  if (thread < 0 || j.Buffer < 0 || j.Buffer >= Vm::MaxLoadedScripts) return;
  if (Vm::ScriptBuffers[j.Buffer].empty() || (int)Vm::LoadedScriptMetas[j.Buffer].Id != j.ScriptId) {
    if (!Vm::LoadScript((uint32_t)j.Buffer, (uint32_t)j.ScriptId)) {
      LastMessage = L("cannot load script ", "无法载入剧本 ") + std::to_string(j.ScriptId);
      return;
    }
  }
  Vm::Sc3VmThread& t = Vm::ThreadPool[thread];
  t.ScriptBufferId = (uint32_t)j.Buffer;
  t.IpOffset = Vm::ScriptGetLabelAddress((uint32_t)j.Buffer, (uint32_t)j.Label);
  t.WaitCounter = 0;
  t.Flags &= ~(uint32_t)Vm::TF_Pause;
  if (j.ClearStack) t.CallStackDepth = 0;
  LastMessage = L("thread ", "线程 ") + std::to_string(thread) + " -> " + ScriptName(j.Buffer) +
                L(" label ", " 标签 ") + std::to_string(j.Label);
}

int LabelCount(int buffer) {
  if (buffer < 0 || buffer >= Vm::MaxLoadedScripts || Vm::ScriptBuffers[buffer].size() < 16) return 0;
  const uint32_t first = Vm::ScriptGetLabelAddress((uint32_t)buffer, 0);
  return first > 12 ? (int)((first - 12) / 4) : 0;
}

// ---------------------------------------------------------------- saved states (a file next to the save file)

std::string StatesPath() {
  std::filesystem::path p(Profile::SaveSystem::SaveFilePath);
  return (p.parent_path() / "debug-states.bin").string();
}

template <typename T>
void Put(std::ofstream& f, const T& v) {
  f.write(reinterpret_cast<const char*>(&v), sizeof(T));
}
template <typename T>
bool Get(std::ifstream& f, T& v) {
  return (bool)f.read(reinterpret_cast<char*>(&v), sizeof(T));
}
void PutBytes(std::ofstream& f, const void* p, size_t n) {
  Put(f, (uint64_t)n);
  f.write(static_cast<const char*>(p), (std::streamsize)n);
}
template <typename T>
bool GetVector(std::ifstream& f, std::vector<T>& v) {
  uint64_t n = 0;
  if (!Get(f, n) || n > (1u << 28)) return false;
  v.resize((size_t)(n / sizeof(T)));
  return (bool)f.read(reinterpret_cast<char*>(v.data()), (std::streamsize)n);
}

constexpr uint32_t StatesMagic = 0x32534454;  // "TDS2"

void WriteStates() {
  // the save folder only exists once the game has saved; a fresh install has none yet
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(StatesPath()).parent_path(), ec);
  std::ofstream f(StatesPath(), std::ios::binary | std::ios::trunc);
  if (!f) {
    LastMessage = L("cannot write ", "无法写入 ") + StatesPath();
    return;
  }
  Put(f, StatesMagic);
  Put(f, (uint32_t)Saved.size());
  Put(f, (uint32_t)sizeof(Vm::Sc3VmThread));
  for (const Snapshot& s : Saved) {
    PutBytes(f, s.Label.data(), s.Label.size());
    PutBytes(f, s.Script.data(), s.Script.size());
    Put(f, s.ScriptId), Put(f, s.Line), Put(f, s.When);
    PutBytes(f, s.Scr.data(), s.Scr.size() * sizeof(int));
    PutBytes(f, s.Flags.data(), s.Flags.size());
    PutBytes(f, s.Vm.Pool.data(), s.Vm.Pool.size() * sizeof(Vm::VmState::Thread));
    Put(f, s.Vm.Heads), Put(f, s.Vm.Tails), Put(f, s.Vm.Counts), Put(f, s.Vm.States), Put(f, s.Vm.NextFree);
    Put(f, s.Vm.ScriptIds);
    PutBytes(f, s.Game.data(), s.Game.size());
    PutBytes(f, s.Sprites.data(), s.Sprites.size() * sizeof(int));
  }
}

void ReadStates() {
  SavedLoaded = true;
  Saved.clear();
  std::ifstream f(StatesPath(), std::ios::binary);
  uint32_t magic = 0, count = 0, threadSize = 0;
  if (!f || !Get(f, magic) || magic != StatesMagic || !Get(f, count) || !Get(f, threadSize) ||
      threadSize != sizeof(Vm::Sc3VmThread))
    return;  // none yet, or written by another build
  for (uint32_t i = 0; i < count; i++) {
    Snapshot s;
    std::vector<char> label, script;
    if (!GetVector(f, label) || !GetVector(f, script)) return;
    s.Label.assign(label.begin(), label.end());
    s.Script.assign(script.begin(), script.end());
    if (!Get(f, s.ScriptId) || !Get(f, s.Line) || !Get(f, s.When)) return;
    if (!GetVector(f, s.Scr) || !GetVector(f, s.Flags) || !GetVector(f, s.Vm.Pool)) return;
    if (!Get(f, s.Vm.Heads) || !Get(f, s.Vm.Tails) || !Get(f, s.Vm.Counts) || !Get(f, s.Vm.States) ||
        !Get(f, s.Vm.NextFree) || !Get(f, s.Vm.ScriptIds) || !GetVector(f, s.Game) || !GetVector(f, s.Sprites))
      return;
    Saved.push_back(std::move(s));
  }
}

// ---------------------------------------------------------------- unlocks

// as if the movie had ended: the scripts waiting for it go on. The forced skip leaves the looping movies (title,
// backgrounds: play modes 2, 3 and 5, +8 with alpha) alone, nothing waits for them.
void SkipMovies(bool keepLooping = false) {
  for (int i = 0; i < Video::VP_Count; i++) {
    if (!Video::Players[i] || !Video::Players[i]->IsPlaying) continue;
    const int mode = ScrWork[SW_MOVIE_PLAYMODE + 20 * i] % 20 % 8;
    if (keepLooping && (mode == 2 || mode == 3 || mode == 5)) continue;
    Video::Players[i]->Stop();
    // STEINS;GATE 0 polls the frame counter (e.g. MACROSYS2 label 310 waits for frame 20)
    if (i == 0) ScrWork[SW_MOVIEFRAME] = std::max(ScrWork[SW_MOVIETOTALFRAME] - 1, ScrWork[SW_MOVIEFRAME]);
    SetFlag(SF_MOVIEPLAY + i, false);
    SetFlag(SF_MOVIE_DRAWWAIT + i, false);  // scripts wait for the first frame before they wait for the end
  }
}

void UnlockAll() {
  auto* save = SaveSystem::Implementation;
  if (!save) return;
  for (int i = 0; i < 1200; i++) save->SetEVStatus(i);
  for (int i = 0; i < 200; i++) save->SetBgmFlag(i, true);
  if (auto* tips = TipsSystem::Implementation.get()) {
    // a game whose TIPS screen is its own code (STEINS;GATE 0) leaves the engine tips table empty
    const size_t count = tips->TipEntryCount ? tips->TipEntryCount : Profile::TipsSystem::MaxTipsCount;
    for (size_t i = 0; i < count; i++) save->SetTipStatus(i, false, false, false);
  }
  SaveSystem::SaveSystemData();
  LastMessage = L("CG, music and tips unlocked", "已解锁 CG、音乐与 TIPS");
}

}  // namespace

bool Enabled() {
  return UserConfig::CommonSettings.DebugMode;
}

bool OpenRequested() {
  const bool r = OpenRequest;
  OpenRequest = false;
  return r;
}

// is a point (window pixels) on a shown debug window that takes input
static bool OnDebugWindow(float x, float y) {
#ifndef IMPACTO_DISABLE_IMGUI
  ImGuiContext* g = ImGui::GetCurrentContext();
  if (!g) return false;
  for (ImGuiWindow* w : g->Windows) {
    if (!w->WasActive || w->Hidden || (w->Flags & ImGuiWindowFlags_NoInputs)) continue;
    if (w->Rect().Contains(ImVec2(x, y))) return true;
  }
#endif
  return false;
}

// fingers that went down on a debug window: the game sees none of their events
static std::set<SDL_FingerID> CapturedFingers;
// fingers the game saw go down, and those of them that are part of the three finger gesture
static std::set<SDL_FingerID> GameFingers, GestureFingers;

bool HandleEvent(SDL_Event& e) {
  if (!Enabled()) return false;
  switch (e.type) {
    case SDL_EVENT_FINGER_DOWN: {
      if (++Fingers == 3) {
        OpenRequest = true;
        GestureFingers.insert(GameFingers.begin(), GameFingers.end());
        CapturedFingers.insert(e.tfinger.fingerID);
        return true;
      }
#ifndef IMPACTO_DISABLE_IMGUI
      const ImVec2 size = ImGui::GetIO().DisplaySize;
      if (OnDebugWindow(e.tfinger.x * size.x, e.tfinger.y * size.y)) {
        CapturedFingers.insert(e.tfinger.fingerID);
        return true;
      }
#endif
      GameFingers.insert(e.tfinger.fingerID);
      return false;
    }
    case SDL_EVENT_FINGER_MOTION:
      return CapturedFingers.count(e.tfinger.fingerID) != 0;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
      Fingers = std::max(0, Fingers - 1);
      GameFingers.erase(e.tfinger.fingerID);
      if (GestureFingers.erase(e.tfinger.fingerID) != 0) e.type = SDL_EVENT_FINGER_CANCELED;
      return CapturedFingers.erase(e.tfinger.fingerID) != 0;
    default:
      return false;
  }
}

void PollCommands(bool pads = true);
void UpdatePad();

bool SingleSteps() { return Enabled() && Paused; }

int TicksThisFrame() {
  if (!Enabled()) return 1;
  if (Paused) {
    if (StepRequests == 0) PollCommands(false);
    if (StepRequests > 0) {
      UpdatePad();
      StepRequests--;
      return 1;
    }
    return 0;
  }
  return Speed;
}

bool ForcedSkip() { return Enabled() && ForceSkip; }

void BeforeExtraTick() {
  using namespace Vm::Interface;
  PADinputButtonWentDown = 0;
  PADinputMouseWentDown = 0;
  PADinputButtonRepeatDown = 0;
  // the menus read the raw input: a press of the frame must not count again in its later ticks
  std::fill(std::begin(Input::MouseButtonWentDown), std::end(Input::MouseButtonWentDown), false);
  std::fill(std::begin(Input::ControllerButtonWentDown), std::end(Input::ControllerButtonWentDown), false);
  std::fill(std::begin(Input::ControllerAxisWentDownLight), std::end(Input::ControllerAxisWentDownLight), false);
  std::fill(std::begin(Input::ControllerAxisWentDownHeavy), std::end(Input::ControllerAxisWentDownHeavy), false);
  std::fill(std::begin(Input::KeyboardButtonWentDown), std::end(Input::KeyboardButtonWentDown), false);
  Input::MouseWheelDeltaX = Input::MouseWheelDeltaY = 0;
  Input::TouchTapCount = 0;
  Input::TouchFlickLeft = Input::TouchFlickRight = Input::TouchFlickDown = Input::TouchFlickUp = false;
  Input::TouchPinchIn = false;
}

void BeforeVmUpdate() {
  if (!Enabled() || !ForceSkip) return;
  // also where ChkMesSkip has no message window to skip (movies, effects): the scripts skip what they see flagged
  SetFlag(SF_MESSKIP, true);
  SetFlag(SF_MESALLSKIP, true);
  SkipMovies(true);
}

// Automation of the porting tools (adb, scripts): a debug-cmd.txt next to the saves is run once and deleted. One
// command per line: "load <n>" (saved state n, 1 = first), "save [name]", "speed <1..64>", "skip <0|1>" (the forced
// skip), "pause <0|1>", "flag <n> <0|1>", "var <n> <value>" (ScrWork),
// "jump <buffer> <label>" (the story thread to a label of a loaded script), "unlock" (CG, music and tips).
// "pad a up*3 b:30 wait:60 ls_down:20 ..." : presses of a controller, one after the other (ticks held, 6 if not given)
std::deque<std::pair<int, int>> PadQueue;  // button or 100 + axis * 2 + sign (-1 = wait), ticks
int PadTicks = 0;

void PadEvent(int code, bool down) {
  SDL_Event e{};
  if (code >= 100) {
    e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    e.gaxis.axis = (uint8_t)((code - 100) / 2);
    e.gaxis.value = down ? ((code & 1) ? 32767 : -32767) : 0;
  } else {
    e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.button = (uint8_t)code;
    e.gbutton.down = down;
  }
  if (Paused) Input::HandleEvent(&e);  // (an event would come in a frame without a tick)
  else SDL_PushEvent(&e);
}

void ParsePad(const std::string& arg) {
  static const std::map<std::string, int> names{
      {"a", 0}, {"b", 1}, {"y", 2}, {"x", 3}, {"minus", 4}, {"plus", 6}, {"l3", 7}, {"r3", 8}, {"l", 9}, {"r", 10},
      {"up", 11}, {"down", 12}, {"left", 13}, {"right", 14}, {"zl", 109}, {"zr", 111}, {"ls_left", 100},
      {"ls_right", 101}, {"ls_up", 102}, {"ls_down", 103}, {"rs_left", 104}, {"rs_right", 105}, {"rs_up", 106},
      {"rs_down", 107}, {"wait", -1}};
  std::stringstream words(arg);
  for (std::string w; words >> w;) {
    int n = 1, ticks = 6;
    if (const size_t c = w.find(':'); c != std::string::npos) ticks = std::atoi(w.c_str() + c + 1), w.resize(c);
    if (const size_t c = w.find('*'); c != std::string::npos) n = std::atoi(w.c_str() + c + 1), w.resize(c);
    const auto it = names.find(w);
    if (it == names.end()) continue;
    for (int i = 0; i < n; i++) {
      PadQueue.emplace_back(it->second, ticks);
      if (it->second >= 0) PadQueue.emplace_back(-1, 14);
    }
  }
}

void UpdatePad() {
  if (PadQueue.empty()) return;
  const auto [code, ticks] = PadQueue.front();
  if (PadTicks == 0 && code >= 0) PadEvent(code, true);
  if (++PadTicks < ticks) return;
  if (code >= 0) PadEvent(code, false);
  PadTicks = 0;
  PadQueue.pop_front();
}

void PollCommands(bool pads) {
  static int ticks = 0;
  if (pads) UpdatePad();
  if (pads && ++ticks % 10 != 0) return;
  const std::filesystem::path path = std::filesystem::path(StatesPath()).parent_path() / "debug-cmd.txt";
  std::error_code ec;
  if (!std::filesystem::exists(path, ec)) return;
  std::vector<std::string> lines;
  {
    std::ifstream f(path);
    for (std::string line; std::getline(f, line);) lines.push_back(line);
  }
  std::filesystem::remove(path, ec);
  if (!SavedLoaded) ReadStates();
  for (const std::string& line : lines) {
    const size_t sp = line.find(' ');
    const std::string cmd = line.substr(0, sp);
    const std::string arg = sp == std::string::npos ? "" : line.substr(sp + 1);
    const int n = std::atoi(arg.c_str());
    if (cmd == "load" && n >= 1 && n <= (int)Saved.size()) {
      PendingRestore = Saved[n - 1];
    } else if (cmd == "save") {
      Snapshot snap = History.empty() ? Capture("") : History.back();
      if (!arg.empty()) snap.Label = arg;
      Saved.push_back(std::move(snap));
      WriteStates();
    } else if (cmd == "speed") {
      for (int v : Speeds)
        if (v == n) Speed = v;
    } else if (cmd == "skip") {
      if (n != 0 && !ForceSkip) SkipReadBefore = Profile::ConfigSystem::SkipRead;
      if (n == 0 && ForceSkip) {
        SkipModeEnabled = false;
        Profile::ConfigSystem::SkipRead = SkipReadBefore;
      }
      ForceSkip = n != 0;
    } else if (cmd == "goto") {
      // "goto <file id> <line>"
      std::sscanf(arg.c_str(), "%d %d", &GotoScript, &GotoLine);
      if (!ForceSkip) SkipReadBefore = Profile::ConfigSystem::SkipRead;
      ForceSkip = true, Speed = Speeds[std::size(Speeds) - 1];
    } else if (cmd == "pause") {
      Paused = n != 0;
    } else if (cmd == "script") {
      // "script <file id> [label]": the story goes on in another script
      JumpRequest j;
      int label = 0;
      std::sscanf(arg.c_str(), "%d %d", &j.ScriptId, &label);
      j.Label = label;
      j.Thread = (int)((uint32_t)ScrWork[SW_MAINTHDP] & 0x7FFFFFFF);
      for (int b = 0; b < Vm::MaxLoadedScripts; b++)
        if (!Vm::ScriptBuffers[b].empty() && ScriptName(b).starts_with("SG")) j.Buffer = b;
      if (j.Thread >= 0 && j.Thread < Vm::MaxThreads && Vm::ThreadPool[j.Thread].CallStackDepth > 1)
        Vm::ThreadPool[j.Thread].CallStackDepth = 1;
      PendingJump = j;
    } else if (cmd == "step") {
      Paused = true, StepRequests += n;
    } else if (cmd == "state") {
      // what decides about skip and auto
      fprintf(stderr, "STATE skip %d auto %d readonly %d read %d all %d sysmes %d gamestate %x uihidden %d script %d line %d page %d alpha %d phone %d/%d allowed %d sysdis %d menu %d/%d sub %d: %d/%d\n",
              SkipModeEnabled, AutoModeEnabled, Profile::ConfigSystem::SkipRead, (int)GetFlag(Profile::ScriptVars::SF_MESREAD),
              (int)GetFlag(Profile::ScriptVars::SF_MESALLSKIP), ScrWork[Profile::ScriptVars::SW_SYSMESALPHA],
              ScrWork[Profile::ScriptVars::SW_GAMESTATE], (int)GetFlag(Profile::ScriptVars::SF_UIHIDDEN),
              ScrWork[Profile::ScriptVars::SW_SCRIPTID], ScrWork[Profile::ScriptVars::SW_LINEID],
              (int)DialoguePages[0].GetState(), ScrWork[Profile::ScriptVars::SW_MESWINDOW0ALPHA], (int)GetFlag(2610), ScrWork[6801], (int)GetFlag(1611),
              (int)GetFlag(Profile::ScriptVars::SF_SYSMENUDISABLE), ScrWork[Profile::ScriptVars::SW_SYSMENUCT],
              ScrWork[Profile::ScriptVars::SW_SYSMENUALPHA], ScrWork[Profile::ScriptVars::SW_SYSSUBMENUNO],
              ScrWork[Profile::ScriptVars::SW_SYSSUBMENUCT], ScrWork[Profile::ScriptVars::SW_SYSSUBMENUALPHA]);
      fprintf(stderr, "STATE2 focus %p; menu %p focused %d state %d; backlog %p focused %d state %d; save %p focused %d state %d\n",
              (void*)UI::FocusedMenu, (void*)UI::SystemMenuPtr, UI::SystemMenuPtr->IsFocused, (int)UI::SystemMenuPtr->State,
              (void*)UI::BacklogMenuPtr, UI::BacklogMenuPtr->IsFocused, (int)UI::BacklogMenuPtr->State, (void*)UI::SaveMenuPtr,
              UI::SaveMenuPtr->IsFocused, (int)UI::SaveMenuPtr->State);
    } else if (cmd == "pad") {
      ParsePad(arg);
    } else if (cmd == "unlock") {
      UnlockAll();
    } else if (cmd == "jump") {
      uint32_t buffer = 0, label = 0;
      const uint32_t id = (uint32_t)ScrWork[SW_MAINTHDP] & 0x7FFFFFFF;
      // CHAOS;HEAD NOAH's questionnaire draws its text from the story thread's script
      if (Profile::Vm::GameInstructionSet == Vm::InstructionSet::NOAH && Noah::QuestionnaireOpen())
        ImpLog(LogLevel::Warning, LogChannel::General, "debug command: no jump out of the questionnaire\n");
      else if (std::sscanf(arg.c_str(), "%u %u", &buffer, &label) == 2 && id < Vm::MaxThreads &&
          buffer < Vm::MaxLoadedScripts && !Vm::ScriptBuffers[buffer].empty()) {
        Vm::Sc3VmThread& thread = Vm::ThreadPool[id];
        thread.ScriptBufferId = buffer;
        thread.IpOffset = Vm::ScriptGetLabelAddress(buffer, (uint16_t)label);
        thread.CallStackDepth = 0;
      }
    } else if (cmd == "flag" || cmd == "var") {
      // "flag <n> <0|1>", "var <n> <value>" (ScrWork)
      const size_t sp2 = arg.find(' ');
      const int v = sp2 == std::string::npos ? 0 : std::atoi(arg.c_str() + sp2 + 1);
      if (cmd == "flag")
        SetFlag((uint32_t)n, v != 0);
      else if (n >= 0 && n < (int)ScrWork.size())
        ScrWork[n] = v;
    }
    ImpLog(LogLevel::Info, LogChannel::General, "debug command: {}\n", line);
  }
}

// for the test build of the Switch: "a wait:60 down*2 y"
void TestPad(const std::string& words) {
  if (!words.empty()) ParsePad(words);
  UpdatePad();
}

void AfterTick() {
  if (!Enabled()) return;
  PollCommands(!Paused);
  if (ForceSkip) {
    // the engine skip mode (ChkMesSkip turns it into SF_MESSKIP / SF_MESALLSKIP every tick)
    SkipModeEnabled = true;
    Profile::ConfigSystem::SkipRead = false;  // unread text too
  }
  if (PendingRestore) {
    Restore(*PendingRestore);
    PendingRestore.reset();
  }
  if (PendingJump) {
    Jump(*PendingJump);
    PendingJump.reset();
  }
}

float ScaleFrameTime(float dt) {
  if (!Enabled()) return dt;
  if (Paused) return StepRequests > 0 ? 1.0f / 60.0f : 0.0f;
  return dt * (float)Speed;
}

void OnCheckpoint(int id) {
  if (!Enabled()) return;
  LastCheckpoint = id;
  if (GotoLine >= 0 && id != 0xffff && id >= GotoLine) {
    bool there = false;
    for (int b = 0; b < Vm::MaxLoadedScripts; b++) there |= !Vm::ScriptBuffers[b].empty() && (int)Vm::LoadedScriptMetas[b].Id == GotoScript;
    if (there) {
      GotoLine = -1, ForceSkip = false, SkipModeEnabled = false, Speed = 1;
      Profile::ConfigSystem::SkipRead = SkipReadBefore;
    }
  }
  if (AutoSnapshots) SnapshotPending = true;
}

void TakePendingSnapshot(int thread, uint32_t instructionStart) {
  SnapshotPending = false;
  Snapshot s = Capture("");
  if (thread >= 0 && thread < (int)s.Vm.Pool.size()) s.Vm.Pool[thread].Data.IpOffset = instructionStart;
  // the checkpoint instruction runs again after a restore: that is the line already kept
  if (!History.empty() && History.back().ScriptId == s.ScriptId && History.back().Line == s.Line) History.pop_back();
  History.push_back(std::move(s));
  while (History.size() > MaxHistory) History.pop_front();
}

// ---------------------------------------------------------------- UI

void ShowStatus() {
#ifndef IMPACTO_DISABLE_IMGUI
  if (!Enabled()) return;
  ImGui::SetNextWindowPos(ImVec2(4, 4), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.45f);
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
  if (ImGui::Begin("##DebugStatus", nullptr, flags)) {
    const int main = MainThreadIndex();
    const std::string script = main >= 0 ? ScriptName((int)Vm::ThreadPool[main].ScriptBufferId) : "-";
    const std::string line =
        LastCheckpoint >= 0 && LastCheckpoint != 0xffff ? " #" + std::to_string(LastCheckpoint) : std::string();
    ImGui::Text("%s x%d%s%s  %s%s  %s %zu", Paused ? L("PAUSED", "暂停") : L("RUN", "运行"), Speed,
                ForceSkip ? L(" SKIP", " 快进") : "", AutoSnapshots ? "" : L(" (no snapshots)", "（不快照）"),
                script.c_str(), line.c_str(), L("rewind", "可回退"), History.size());
  }
  ImGui::End();
#endif
}

const char* PortingTitle() { return Chinese ? "适配工具###Porting" : "Porting###Porting"; }
const char* PortingWindowTitle() {
  return Chinese ? "适配工具###PortingToolsWindow" : "Porting###PortingToolsWindow";
}

void ShowTab() {
#ifndef IMPACTO_DISABLE_IMGUI
  if (!SavedLoaded) ReadStates();

  if (ImGui::RadioButton("中文", Chinese)) Chinese = true;
  ImGui::SameLine();
  if (ImGui::RadioButton("English", !Chinese)) Chinese = false;
  // the result of the last action, where it is always in view
  if (!LastMessage.empty()) ImGui::TextWrapped("%s", LastMessage.c_str());

  // ---- time
  ImGui::SeparatorText(L("Speed", "速度"));
  for (int s : Speeds) {
    ImGui::SameLine();
    char label[16];
    std::snprintf(label, sizeof(label), "x%d", s);
    if (ImGui::RadioButton(label, Speed == s)) Speed = s;
  }
  if (ImGui::Button(Paused ? L("Resume", "继续") : L("Pause", "暂停"))) Paused = !Paused;
  ImGui::SameLine();
  ImGui::BeginDisabled(!Paused);
  if (ImGui::Button(L("Step 1 frame", "单步 1 帧"))) StepRequests += 1;
  ImGui::SameLine();
  if (ImGui::Button(L("Step 60 frames", "单步 60 帧"))) StepRequests += 60;
  ImGui::EndDisabled();
  if (ImGui::Button(L("Skip movie", "跳过当前视频"))) SkipMovies();
  if (ImGui::Checkbox(L("Skip everything (unread text too)", "强制快进（未读文字也跳过）"), &ForceSkip)) {
    if (ForceSkip) {
      SkipReadBefore = Profile::ConfigSystem::SkipRead;
    } else {
      SkipModeEnabled = false;
      Profile::ConfigSystem::SkipRead = SkipReadBefore;
    }
  }

  // ---- rewind
  ImGui::SeparatorText(L("Rewind", "回退"));
  ImGui::Checkbox(L("Snapshot every line", "每句自动快照"), &AutoSnapshots);
  ImGui::SameLine();
  int max = (int)MaxHistory;
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
  if (ImGui::InputInt(L("kept", "保留句数"), &max, 50)) MaxHistory = (size_t)std::clamp(max, 10, 5000);
  if (ImGui::Button(L("Back 1 line", "退 1 句")) && History.size() >= 2) {
    History.pop_back();
    PendingRestore = History.back();
  }
  ImGui::SameLine();
  if (ImGui::Button(L("Back 10 lines", "退 10 句")) && History.size() >= 2) {
    for (int i = 0; i < 10 && History.size() > 1; i++) History.pop_back();
    PendingRestore = History.back();
  }
  if (ImGui::BeginListBox("##history", ImVec2(-FLT_MIN, 8 * ImGui::GetTextLineHeightWithSpacing()))) {
    for (int i = (int)History.size() - 1; i >= 0; i--) {
      ImGui::PushID(i);
      if (ImGui::Selectable(History[i].Label.c_str(), false)) {
        PendingRestore = History[i];
        History.erase(History.begin() + i + 1, History.end());
      }
      ImGui::PopID();
    }
    ImGui::EndListBox();
  }

  // ---- states
  ImGui::SeparatorText(L("Saved states", "保存的状态"));
  static char name[64] = "";
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
  ImGui::InputTextWithHint("##statename", L("name", "名称"), name, sizeof(name));
  ImGui::SameLine();
  if (ImGui::Button(L("Save state", "保存当前状态"))) {
    // the snapshot of the line on screen, taken before it showed: a restore shows the line again. One taken in the
    // middle of a line would wait for a line the restore cannot show.
    Snapshot s = History.empty() ? Capture("") : History.back();
    if (name[0]) s.Label = name;
    Saved.push_back(std::move(s));
    name[0] = 0;
    WriteStates();
  }
  for (size_t i = 0; i < Saved.size(); i++) {
    ImGui::PushID((int)i);
    if (ImGui::Button(L("Load", "读取"))) PendingRestore = Saved[i];
    ImGui::SameLine();
    if (ImGui::Button(L("Delete", "删除"))) {
      Saved.erase(Saved.begin() + (ptrdiff_t)i);
      WriteStates();
      ImGui::PopID();
      break;
    }
    ImGui::SameLine();
    const std::string where = Saved[i].Script + " #" + std::to_string(Saved[i].Line);
    if (Saved[i].Label == where || Saved[i].Label == Saved[i].Script)
      ImGui::TextUnformatted(Saved[i].Label.c_str());
    else
      ImGui::Text("%s  (%s)", Saved[i].Label.c_str(), where.c_str());
    ImGui::PopID();
  }

  // ---- jump
  ImGui::SeparatorText(L("Jump", "跳转"));
  static int thread = -1, buffer = 3, scriptId = 0, label = 0;
  static bool clearStack = false;
  const int main = MainThreadIndex();
  ImGui::Text(L("main thread %d: %s, buffer %u, ip 0x%X, call depth %u",
                "主线程 %d：%s，缓冲区 %u，ip 0x%X，调用深度 %u"),
              main,
              main >= 0 ? ScriptName((int)Vm::ThreadPool[main].ScriptBufferId).c_str() : "-",
              main >= 0 ? Vm::ThreadPool[main].ScriptBufferId : 0, main >= 0 ? Vm::ThreadPool[main].IpOffset : 0,
              main >= 0 ? Vm::ThreadPool[main].CallStackDepth : 0);
  // until a script is picked, the jump targets the script the main thread is in
  static bool scriptPicked = false;
  if (!scriptPicked && main >= 0) {
    buffer = (int)Vm::ThreadPool[main].ScriptBufferId;
    scriptId = Vm::ScriptBuffers[buffer].empty() ? 0 : (int)Vm::LoadedScriptMetas[buffer].Id;
  }
  static std::map<uint32_t, std::string> files;
  if (files.empty()) Io::VfsListFiles("script", files);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
  const auto it = files.find((uint32_t)scriptId);
  if (ImGui::BeginCombo(L("script", "剧本"), it != files.end() ? it->second.c_str() : "?")) {
    for (const auto& [id, file] : files) {
      char item[160];
      std::snprintf(item, sizeof(item), "%u  %s", id, file.c_str());
      if (ImGui::Selectable(item, (int)id == scriptId)) {
        scriptId = (int)id;
        scriptPicked = true;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
  ImGui::InputInt(L("label", "标签"), &label);
  label = std::max(0, label);
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
  if (ImGui::InputInt(L("buffer", "缓冲区"), &buffer)) scriptPicked = true;
  buffer = std::clamp(buffer, 0, Vm::MaxLoadedScripts - 1);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
  ImGui::InputInt(L("thread (-1 main)", "线程（-1 = 主线程）"), &thread);
  thread = std::clamp(thread, -1, Vm::MaxThreads - 1);
  ImGui::SameLine();
  ImGui::Checkbox(L("clear call stack", "清空调用栈"), &clearStack);
  if ((int)Vm::LoadedScriptMetas[buffer].Id == scriptId && !Vm::ScriptBuffers[buffer].empty())
    ImGui::Text(L("%d labels in this script", "本剧本共 %d 个标签"), LabelCount(buffer));
  if (ImGui::Button(L("Jump", "跳转"))) {
    PendingJump = JumpRequest{thread, buffer, scriptId, label, clearStack};
  }
  ImGui::SameLine();
  if (ImGui::Button(L("Restart current script", "从头重开当前剧本"))) {
    if (main >= 0) {
      const int b = (int)Vm::ThreadPool[main].ScriptBufferId;
      PendingJump = JumpRequest{main, b, (int)Vm::LoadedScriptMetas[b].Id, 0, false};
    }
  }

  // ---- progress
  ImGui::SeparatorText(L("Progress", "进度"));
  if (ImGui::Button(L("Unlock CG, music, tips", "解锁 CG、音乐、TIPS"))) UnlockAll();
  ImGui::SameLine();
  if (ImGui::Button(L("Write save data", "立即写入存档"))) {
    SaveSystem::SaveSystemData();
    SaveSystem::WriteSaveFile();
    LastMessage = L("save file written", "存档已写入");
  }

#endif
}

}  // namespace DebugTools
}  // namespace Impacto
