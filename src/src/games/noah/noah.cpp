// What the engine calls of the CHAOS;HEAD NOAH interface: the update of a frame, the display threads, the scene
// layers. Addresses are functions of Game_Steam.exe.
#include "noah.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "emu.h"
#include "noahfuncs.h"
#include "patchtext.h"
#include "../../audio/audiochannel.h"
#include "../../audio/audiostream.h"
#include "../../audio/audiosystem.h"
#include "../../io/vfs.h"
#include "../../debugtools.h"
#include "../../inputsystem.h"
#include "../../log.h"
#include "../../mem.h"
#include "../../renderer/window.h"
#include "../../profile/game.h"
#include "../../profile/scriptinput.h"
#include "../../profile/scriptvars.h"
#include "../../renderer/renderer.h"
#include "../../spritesheet.h"
#include "../../text/dialoguepage.h"
#include "../../video/videosystem.h"
#include "../../vm/interface/input.h"
#include "../../vm/vm.h"

namespace Impacto {
namespace Noah {

using namespace Impacto::Vm::Interface;

namespace {

template <typename T>
T& G(uint64_t address) {
  return Emu::At<T>(address);
}

// ------------------------------------------------------------------------------------------------ hit areas

// The list the draw code fills (0x141badf88, 0x48 bytes per area): used, group, index, shape, x, y, w, h (or three
// points). 0x140062ee0 turns it into the flags 0x1419adf80 at the start of the next frame.
struct Area {
  uint8_t Used, Hit, Pad[2];
  int Group, Index, Shape;
  uint8_t Pad2[8];
  float P[8];
  float Pad3[2];
  float InsideX, InsideY;
};
static_assert(sizeof(Area) == 0x48);

// one flag per area: 0xffff of each of 32 groups
uint8_t& HoverFlag(int group, int index) { return (&G<uint8_t>(0x1419adf80))[group * 0xffff + index]; }
std::vector<std::pair<int, int>> Hover;  // the flags that are set

void ClearHover() {
  for (const auto& [group, index] : Hover) HoverFlag(group, index) = 0;
  Hover.clear();
}

bool Contains(const Area& a, glm::vec2 p) {
  if (a.Shape == 1) {
    const auto side = [&](int i, int k) {
      return (p.y - a.P[i + 1]) * (a.P[k] - a.P[i]) - (p.x - a.P[i]) * (a.P[k + 1] - a.P[i + 1]);
    };
    const float s0 = side(0, 2), s1 = side(2, 4), s2 = side(4, 0);
    return (s0 > 0 && s1 > 0 && s2 > 0) || (s0 < 0 && s1 < 0 && s2 < 0);
  }
  return p.x >= a.P[0] && p.y >= a.P[1] && p.x <= a.P[0] + a.P[2] && p.y <= a.P[1] + a.P[3];
}

uint32_t MouseWentDown() {
  uint32_t bits = 0;
  if (Input::MouseButtonWentDown[SDL_BUTTON_LEFT] || Input::TouchTapCount == 1) bits |= 1;
  if (Input::MouseButtonWentDown[SDL_BUTTON_RIGHT] || Input::TouchTapCount == 2 ||
      Input::KeyboardButtonWentDown[SDL_SCANCODE_AC_BACK])
    bits |= 2;
  if (Input::MouseButtonWentDown[SDL_BUTTON_MIDDLE]) bits |= 4;
  return bits;
}

void HitTest() {
  ClearHover();
  uint32_t& count = G<uint32_t>(0x141badf6c);
  Area* areas = G<Area*>(0x141badf88);
  const bool pointer = Input::CurrentInputDevice == Input::Device::Mouse ||
                       Input::CurrentInputDevice == Input::Device::Touch;
  for (uint32_t i = 0; pointer && i < count; i++) {
    Area& a = areas[i];
    if (!a.Used || a.Group < 0 || a.Group >= 32 || a.Index < 0 || a.Index >= 0xffff) continue;
    // title: the original looks for "blue sky" far below its text (0x14002f480). LanguageBarrier moves the area to 140
    // (BlueSkyPromptFix) and removes it with flag 1931 (TitleScreenRenderCHN); here the Japanese version has it too.
    if (a.Group == 10 && a.Index == 0 && a.P[0] == 608.0f && a.P[1] == 328.0f) {
      a.P[1] = 140.0f;
      if (Patched() && GetFlag(1931)) continue;
    }
    if (a.Shape == 0) {
      a.InsideX = std::clamp((Input::CurMousePos.x - a.P[0]) / a.P[2], 0.0f, 1.0f);
      a.InsideY = std::clamp((Input::CurMousePos.y - a.P[1]) / a.P[3], 0.0f, 1.0f);
    }
    if (!Contains(a, Input::CurMousePos)) continue;
    HoverFlag(a.Group, a.Index) = 1;
    Hover.push_back({a.Group, a.Index});
  }
  count = 0;
}

bool KeyCustom(int index, bool isDown) {
  const auto keys = KBcustom.find((uint8_t)index);
  if (keys == KBcustom.end()) return false;
  for (const auto code : keys->second)
    if (isDown ? Input::KeyboardButtonIsDown[code] : Input::KeyboardButtonWentDown[code]) return true;
  return false;
}

// ------------------------------------------------------------------------------------------------ sound

// The sound code is the original's (0x140027180 every tick, the instructions 00:21..00:3E): requests, fades, volumes
// and pauses of ten channels, in the order of the engine's channel numbers: 3 effects, 3 voices, the voice of the
// backlog, 3 for music. It drives player objects, here on the engine's channels; one more plays the system sounds.
// The channel positions of the scripts (6270..6289) end in 0x1405a7188..0x1405a71a0, which nothing reads: the
// original has no 3D sound either (FUN_1400286b0).
constexpr uint64_t PlayerBase = 0x141d90900, SystemPlayer = 0x141dc3df0, Archives = 0x141bb1850;
constexpr size_t PlayerSize = 0x5218, ArchiveSize = 0xb3e0;
constexpr int PlayerCount = 11;
struct PlayerObject {
  uint8_t Pad0[8], Valid, Pad1[4], Paused, Pad2[5], Loop, Pad3[4];
  float Volume;  // +18
  uint8_t Pad4[8];
  int Samples, Rate;  // +24
  uint8_t Pad5[12];
  int64_t Position;  // +38
  uint8_t Pad6[8];
  int State;  // +48: 0 stopped, 3 playing, 4 at its end, 6 error
  uint8_t Pad7[0x1d8 - 0x4c];
  int64_t Milliseconds;  // +1d8
};
static_assert(offsetof(PlayerObject, Volume) == 0x18 && offsetof(PlayerObject, Samples) == 0x24 &&
              offsetof(PlayerObject, Position) == 0x38 && offsetof(PlayerObject, State) == 0x48 &&
              offsetof(PlayerObject, Milliseconds) == 0x1d8);
bool FirstTick = false;

// A file with one channel on both loudspeakers as the original's library (CRI Atom) places it: sin(pi / 4) on each
// (0x14013a720 with the position 0 of 0x14012c798). OpenAL Soft would play it 1.5 dB lower.
class CentredStream : public Audio::AudioStream {
 public:
  explicit CentredStream(std::unique_ptr<Audio::AudioStream> mono) : Mono(std::move(mono)) {
    ChannelCount = 2;
    SampleRate = Mono->SampleRate;
    BitDepth = 16;
    LoopStart = Mono->LoopStart;
    LoopEnd = Mono->LoopEnd;
    Duration = Mono->Duration;
    ReadPosition = Mono->ReadPosition;
    BaseStream = const_cast<Io::Stream*>(Mono->GetBaseStream());  // for its file number: the mouths follow the voice
  }
  ~CentredStream() override { BaseStream = nullptr; }  // the other stream's
  int Read(void* buffer, int samples) override {
    int16_t* const out = static_cast<int16_t*>(buffer);
    const int count = Mono->Read(out, samples);
    for (int i = count - 1; i >= 0; i--)
      out[2 * i] = out[2 * i + 1] = (int16_t)std::lround(out[i] * 0.70710677f);
    ReadPosition = Mono->ReadPosition;
    return count;
  }
  void Seek(int samples) override {
    Mono->Seek(samples);
    ReadPosition = Mono->ReadPosition;
  }

 private:
  std::unique_ptr<Audio::AudioStream> Mono;
};

PlayerObject& Player(int i) { return G<PlayerObject>(i == PlayerCount - 1 ? SystemPlayer : PlayerBase + i * PlayerSize); }
Audio::AudioChannel& PlayerChannel(int i) {
  return *Audio::Channels[i == PlayerCount - 1 ? (int)Audio::AC_SSE0 : (int)Audio::AC_SE0 + i];
}
int PlayerIndex(longlong object) {
  const uint64_t address = (uint64_t)(object - (longlong)Emu::Mem) + Emu::Base;
  if (address == SystemPlayer) return PlayerCount - 1;
  const uint64_t offset = address - PlayerBase;
  return offset % PlayerSize == 0 && offset / PlayerSize < PlayerCount - 1 ? (int)(offset / PlayerSize) : -1;
}

// what the player reports about its file (0x1400760a0)
void ReadPlayer(int i) {
  PlayerObject& o = Player(i);
  if (o.State != 3) return;
  const Audio::AudioChannel& c = PlayerChannel(i);
  if (c.GetState() == Audio::ACS_Stopped) {
    o.State = 4;
    return;
  }
  // the count of samples goes on when the file loops
  const int64_t position = (int64_t)((double)c.PositionInSeconds() * o.Rate);
  const Audio::AudioStream* const stream = c.GetStream();
  const int64_t length = stream ? stream->LoopEnd - stream->LoopStart : 0;
  if (o.Loop && length > 0 && position < o.Position)
    o.Position = position + (o.Position - position + length - 1) / length * length;
  else
    o.Position = position;
}

// volume and pause of the objects onto the channels
void WritePlayer(int i) {
  const PlayerObject& o = Player(i);
  Audio::AudioChannel& c = PlayerChannel(i);
  c.SetVolume(o.Volume);
  if (o.Paused) c.Pause();
  else c.Resume();
}

void UpdateSound() {
  static bool ready = false;
  if (!ready) {
    ready = true;
    for (int i = 0; i < PlayerCount; i++) {
      Player(i).Valid = 1;
      Player(i).Volume = 1.0f;
    }
    FUN_1400285e0();
  }
  for (int i = 0; i < PlayerCount; i++) ReadPlayer(i);
  FUN_140027180();
  using namespace Audio;
  // the volumes of the objects are complete
  GroupVolumes[ACG_BGM] = GroupVolumes[ACG_SE] = GroupVolumes[ACG_Voice] = 1.0f;
  GroupVolumes[ACG_Movie] = (float)(G<uint32_t>(0x1417abdb8) * 0x32 / 100) * G<float>(0x1401efea4);
  for (int i = 0; i < PlayerCount; i++) WritePlayer(i);
}

// what 0x140011260 does before it draws the layers of the scene: the TIPS notice, scrolling pictures, rain and snow
void UpdateScene() {
  uint32_t& notices = G<uint32_t>(0x1405afabc);
  if (notices != 0 && !GetFlag(2490) && (ScrWork[2113] & 4) == 0) {
    int* const list = &G<int>(0x1405afae0);  // tip, time, width of the name
    if (list[1] < 0x4f4) {
      list[1] += 8;
    } else {
      notices--;
      std::memmove(list, list + 3, notices * 3 * sizeof(int));
    }
  }
  int& slow = G<int>(0x1405378e0);
  int& fast = G<int>(0x1405425a0);
  slow = slow + 1 > 0x77f ? slow - 0x77f : slow + 1;
  fast = fast + 2 > 0x77f ? fast - 0x77e : fast + 2;
  FUN_14001b280();
  FUN_14001c130();
}

}  // namespace

bool AreaHovered(int group, int index) {
  return group >= 0 && group < 32 && index >= 0 && index < 0xffff && HoverFlag(group, index) != 0;
}

// a key of the keyboard configuration went down (0x140026e70); the wheel stands for the backlog key
longlong FUN_140026e70(uint index) {
  if (index == 0x34 && (Input::MouseWheelDeltaY > 0 || Input::TouchFlickDown)) return 1;
  if (!KeyCustom((int)index, false)) return 0;
  for (const auto code : KBcustom[(uint8_t)index]) Input::KeyboardButtonWentDown[code] = false;  // counts once
  return 1;
}

void SyncInput() {
  G<uint32_t>(0x1405a70d0) = PADinputButtonIsDown;
  G<uint32_t>(0x1405a70d4) = PADinputButtonWentDown;
  G<uint32_t>(0x1405a6f74) = PADinputButtonRepeatDown;
}

void UpdateInput() {
  Emu::Init();
  SyncScripts();
  HitTest();
  SyncInput();
  G<uint8_t>(0x1417add76) = 1;  // the pointer is in use
  G<uint64_t>(0x140586a58) = 0;
  G<uint64_t>(0x1417add90) = MouseWentDown();
  // the message boxes only take the pad button: the way back on a touch screen
  if ((ScrWork[3326] != 0 || ScrWork[3327] != 0) &&
      (Input::KeyboardButtonWentDown[SDL_SCANCODE_AC_BACK] || Input::TouchTapCount == 2))
    PADinputButtonWentDown |= G<uint32_t>(0x140872dd8);
  G<uint64_t>(0x1417adda8) = (Input::MouseButtonIsDown[SDL_BUTTON_LEFT] || Input::TouchHeldDown ? 1u : 0u) |
                             (Input::MouseButtonIsDown[SDL_BUTTON_RIGHT] ? 2u : 0u);
  G<int>(0x1417addd0) = Input::MouseWheelDeltaY > 0 ? 1 : Input::MouseWheelDeltaY < 0 ? -1 : 0;
  // the pointer in window pixels; here the window is 1920x1080
  G<int>(0x141badf60) = (int)Input::CurMousePos.x;
  G<int>(0x141badf68) = (int)Input::CurMousePos.y;
  static glm::vec2 last = Input::CurMousePos;
  // a finger dragging a list stands for the wheel, unless it holds a scroll bar
  static float dragged = 0.0f;
  constexpr float DragStep = 60.0f;
  if (Input::CurrentInputDevice == Input::Device::Touch && Input::TouchHeldDown && !G<uint8_t>(0x1417add73)) {
    dragged += Input::CurMousePos.y - last.y;
    if (std::abs(dragged) >= DragStep) {
      G<int>(0x1417addd0) = dragged > 0.0f ? 1 : -1;
      dragged -= dragged > 0.0f ? DragStep : -DragStep;
    }
  } else {
    dragged = 0.0f;
  }
  G<int>(0x1417ade00) = (int)(Input::CurMousePos.x - last.x);
  G<int>(0x1417ade04) = (int)(Input::CurMousePos.y - last.y);
  last = Input::CurMousePos;
  G<float>(0x1417adf9c) = 1.0f;
  G<float>(0x141badf78) = Profile::Game::DesignWidth;
  G<float>(0x141badf7c) = Profile::Game::DesignHeight;
  // the key held for skipping, read directly from the key states: a key code that is not used otherwise
  G<uint32_t>(0x140872780) = 1;
  G<uint8_t>(0x141bae7e0 + 1) = KeyCustom(0x32, true) ? 0x80 : 0;
  // the vertex arena is refilled every frame
  G<uint32_t>(0x140231c6c) = 0;
  FirstTick = true;
}

void Tick(float dt) {
  Emu::Init();
  if (!FirstTick) {  // further ticks of a frame (debug speed): the clicks were taken
    G<uint64_t>(0x140586a58) = 0;
    G<uint64_t>(0x1417add90) = 0;
    G<int>(0x1417addd0) = 0;
    ClearHover();
  }
  FirstTick = false;
  SyncInput();
  G<uint8_t>(0x140543836) = 0;  // set when skip or auto was switched: the input of the tick is used up
  // the vertex arena is refilled every frame
  G<uint32_t>(0x140231c6c) = 0;
  UpdateSound();
  DescribeSurfaces();
  G<uint8_t>(0x141d8be28) = Video::Players[0] && Video::Players[0]->IsPlaying;
  uint32_t& mode = G<uint32_t>(0x1417ac2ec);  // 1 skip read text, 2 skip all, 4 auto
  static bool forced = false;
  if (DebugTools::ForcedSkip()) mode = (mode & ~3u) | 2;
  else if (forced) mode &= ~3u;
  forced = DebugTools::ForcedSkip();
  FUN_14005df40();
  UpdateScene();
  PADinputButtonWentDown = G<uint32_t>(0x1405a70d4);
  // what the rest of the engine asks for
  SkipModeEnabled = (mode & 3) != 0;
  AutoModeEnabled = (mode & 4) != 0;
}

// 0x140075fd0: plays a file of an archive (0x141bb1850: 6 voice, 7 effects, 8 music, 10 system sounds)
undefined8 FUN_140075fd0(longlong object, undefined8 archive, undefined4 file) {
  const int i = PlayerIndex(object);
  if (i < 0) return 0x80000000;
  PlayerObject& o = Player(i);
  FUN_140075ca0(object);
  o.Samples = o.Rate = 0;
  o.Position = o.Milliseconds = 0;
  o.State = 6;
  const char* mount = nullptr;
  switch ((archive - (uint64_t)&G<uint8_t>(Archives)) / ArchiveSize) {
    case 6: mount = "voice"; break;
    case 7: mount = "se"; break;
    case 8: mount = "bgm"; break;
    case 10: mount = "sysse"; break;
    default: return 0x80000000;
  }
  Io::Stream* stream = nullptr;
  if (Io::VfsOpen(mount, (uint32_t)file, &stream) != IoError_OK) return 0x80000000;
  std::unique_ptr<Audio::AudioStream> sound{Audio::AudioStream::Create(stream)};
  if (!sound || sound->SampleRate <= 0) return 0x80000000;
  if (sound->ChannelCount == 1 && sound->BitDepth == 16) sound = std::make_unique<CentredStream>(std::move(sound));
  o.Samples = sound->Duration;
  o.Rate = sound->SampleRate;
  o.Milliseconds = (int64_t)sound->Duration * 1000 / sound->SampleRate;
  o.State = 3;
  // the player repeats what the file marks as its loop; a file without one ends
  const bool loop = o.Loop && sound->LoopEnd < sound->Duration;
  PlayerChannel(i).Play(std::move(sound), loop, 0.0f);
  WritePlayer(i);
  return 0;
}

// 0x140075ca0: stops a player
undefined8 FUN_140075ca0(longlong object) {
  const int i = PlayerIndex(object);
  if (i < 0) return 0x80000000;
  PlayerChannel(i).Stop(0.0f);
  Player(i).State = 0;
  return 0;
}

// 0x1400286b0: levels of six loudspeakers from the positions 6270..6289, which nothing reads
void FUN_1400286b0(uint) {}

// 0x140050850: a movie ends the voices, and the effects unless flag 2488 keeps them
void StopSoundForMovie() {
  Emu::Init();
  struct Request {
    int File, Loop, AutoPlay, Pending;
    uint8_t Rest[0x98 - 16];
  };
  Request* const requests = &G<Request>(0x1405a7110);
  int* const running = &G<int>(0x1405a70d8);
  for (int i = GetFlag(2488) ? 3 : 0; i < 6; i++) {
    if (i < 3) {
      FUN_140075ca0((longlong)&Player(i));
      running[i] = 0;
      ScrWork[4311 + i] = 0xffff;
    }
    requests[i].File = -1;
    requests[i].Pending = 0;
  }
}

bool QuestionnaireOpen() { return Emu::Mem && G<int>(0x14053208c) != 0; }

// the debug mode restored the script variables: their music
void RestoreMusic() {
  Emu::Init();
  const int file = ScrWork[4310];
  int* const request = &G<int>(0x1405a7110 + 0x98 * (uint64_t)G<uint32_t>(0x14020dde8));
  request[0] = file >= 0 && file < 10000 ? file : -1;
  request[1] = request[2] = 1;
  request[3] = request[0] >= 0;
}

namespace {
Sprite Shot;
bool ShotPending = false;
}  // namespace

void RenderMain() {
  if (!GetFlag(1206)) return;
  SetFlag(1206, false);
  const RectF viewport = Window->GetViewport();
  if (Shot.Sheet.Texture == 0 || Shot.Sheet.DesignWidth != viewport.Width ||
      Shot.Sheet.DesignHeight != viewport.Height) {
    if (Shot.Sheet.Texture != 0) Renderer->FreeTexture(Shot.Sheet.Texture);
    std::vector<uint8_t> black((size_t)viewport.Width * (size_t)viewport.Height * 4, 0);
    Shot.Sheet.Texture = Renderer->SubmitTexture(TexFmt_RGBA, black.data(), (int)viewport.Width, (int)viewport.Height);
  }
  Renderer->CaptureScreencap(Shot);
  ShotPending = true;
}

// The saves copy the picture from 0x140587350; it is only read back from the graphics driver when one may be made.
void ReadThumbnail() {
  if (!ShotPending) return;
  ShotPending = false;
  const std::vector<uint8_t> pixels = Renderer->GetSpriteSheetImage(Shot.Sheet);
  const int w = (int)Shot.Sheet.DesignWidth, h = (int)Shot.Sheet.DesignHeight;
  if (pixels.size() < (size_t)w * h * 4) return;
  uint8_t* out = &G<uint8_t>(0x140587350);
  for (int y = 0; y < 135; y++) {
    const int y0 = y * h / 135, y1 = std::max(y0 + 1, (y + 1) * h / 135);
    for (int x = 0; x < 240; x++, out += 4) {
      const int x0 = x * w / 240, x1 = std::max(x0 + 1, (x + 1) * w / 240);
      uint32_t sum[3] = {};
      for (int sy = y0; sy < y1; sy++)
        for (int sx = x0; sx < x1; sx++)
          for (int c = 0; c < 3; c++) sum[c] += pixels[((size_t)sy * w + sx) * 4 + c];
      const uint32_t n = (uint32_t)((y1 - y0) * (x1 - x0));
      for (int c = 0; c < 3; c++) out[c] = (uint8_t)(sum[c] / n);
      out[3] = 0xff;
    }
  }
}

void RenderLayer(int layer) {
  Emu::Init();
  const auto at = [&](int var) { return ScrWork[var] == layer; };
  // on the backgrounds: text messages, chat, message board (6984), the sparks of 6993
  for (int bg = 0; bg < 8; bg++) {
    if (!GetFlag(2400 + bg) || GetFlag(1270 + bg)) continue;
    if (!at(4508 + bg * 40) && !at(4518 + bg * 40)) continue;
    if (ScrWork[6984] == 0) FUN_1400069c0(bg);
    if (ScrWork[6984] == 1) FUN_140006fb0(bg);
    if (ScrWork[6984] == 2) FUN_140007320(bg);
    FUN_140007810(bg);
  }
  if (at(5810)) FUN_1400165a0(0);
  if (at(5830)) FUN_1400165a0(1);
  // documents and web pages seen at an angle
  if (ScrWork[6944] != 0 && (at(6945) || at(6939))) FUN_140005f40();
  // rain, snow and the like
  constexpr struct {
    int Var, Set, Kind;
  } Particles[] = {{6011, 0, 1}, {6010, 0, 0}, {6031, 1, 1}, {6030, 1, 0}, {6018, 0, 1}, {6017, 0, 0}, {6038, 1, 1}, {6037, 1, 0}};
  for (const auto& p : Particles)
    if (at(p.Var)) FUN_14001b630(p.Kind, p.Set);
  constexpr struct {
    int Var, Set, Kind;
  } Particles2[] = {{6049, 0, 1}, {6048, 0, 0}, {6069, 1, 1}, {6068, 1, 0}, {6053, 0, 1}, {6052, 0, 0}, {6073, 1, 1}, {6072, 1, 0}};
  for (const auto& p : Particles2)
    if (at(p.Var)) FUN_14001c4b0(p.Kind, p.Set);
  if (at(6107) && ScrWork[6106] != 0) FUN_140019e50(0);
  if (ScrWork[6084] != 0 && at(6086) && ScrWork[6085] != 0) FUN_14000c050(0);
  if (ScrWork[6094] != 0 && at(6096) && ScrWork[6095] != 0) FUN_14000c050(1);
  if (at(6114) && ScrWork[6115] != 0) FUN_14000c3f0();
  if (at(6454) && ScrWork[6456] != 0) FUN_14000be90(ScrWork[6455], ScrWork[6456]);
  if (at(6457) && ScrWork[6456] != 0) FUN_14000be90(ScrWork[6455], ScrWork[6456]);
  FUN_14002c0f0(layer);

  // the delusion trigger
  if (at(6997) && GetFlag(2833)) {
    if (ScrWork[7001] == 0) {
      if ((uint32_t)ScrWork[7000] < 0x21) {
        FUN_140009c80(0, 0, 0, 0, 0, 0x80, ScrWork[7000], 0x20);
        FUN_140009c80(1, 0, 0, 0, 0, 0x80, ScrWork[7000], 0x20);
      }
    } else if (ScrWork[7001] == 1) {
      FUN_140009c80(0, 0, 0, 0, 0x80, 0x80, 0, 1);
      FUN_140009c80(1, 0, 0, 0, 0x80, 0x80, 0, 1);
    }
  }
  if (at(6991)) {
    FUN_1400093e0(0, 0);
    FUN_14000a030(0, 0);
    FUN_14000a9c0();
  }
  if (at(6992)) FUN_14000b370(0, 0, 0);

  // the delusion trigger: frame, picture inside of it, the two choices, their sides of the screen as hit areas
  if (at(6937) && G<int>(0x140531fa4) != 0) {
    FUN_140008480();
    G<uint32_t>(0x140586a54) = 0;
    DrawTriggerFrame();
    const float w = G<float>(0x1401f0004), h = G<float>(0x1401f0154), y = G<float>(0x1401f0288);
    FUN_1400228b0(0x50, (float)(G<uint32_t>(0x1405358c8) * 0x38) + G<float>(0x1401f0480), G<float>(0x1401f0584), w, h,
                  0.0f, y, 0xffffff, 0x100);
    FUN_1400228b0(0x50, (float)(G<uint32_t>(0x1405358cc) * 0x38) + G<float>(0x1401f04f0), G<float>(0x1401f0584), w, h,
                  G<float>(0x1401f06cc), y, 0xffffff, 0x100);
    uint32_t& count = G<uint32_t>(0x141badf6c);
    Area* areas = G<Area*>(0x141badf88);
    for (int i = 0; i < 2 && count < G<uint32_t>(0x1417adf98); i++) {
      Area& a = areas[count++];
      a = Area{};
      a.Used = 1;
      a.Group = 0x1e;
      a.Index = i;
      a.P[0] = i == 0 ? 0.0f : 1882.0f;
      a.P[1] = 431.0f;
      a.P[2] = 40.0f;
      a.P[3] = 218.0f;
    }
  }
}

bool RenderComponent(int type) {
  Emu::Init();
  switch (type) {
    case 0:
      if (!GetFlag(1244)) {
        FUN_140046e20();
        if (ScrWork[2108] != 0) {
          FUN_140042a70(ScrWork[2108]);
          FUN_14003ef60(0, 7, ScrWork[2108]);
          FUN_14003ef60(1, 7, ScrWork[2108]);
        }
      }
      if ((ScrWork[2113] & 4) == 0) {
        if (GetFlag(1205) && !GetFlag(1244)) {
          uint32_t& frame = G<uint32_t>(0x1407cb03c);
          if (++frame > 0x53) frame = 0;
          const int cell = (int)(frame >> 2);
          FUN_1400228b0(0x50, (float)(cell % 7 * 0x2a), (float)(cell / 7 * 0x2a), 42.0f, 42.0f,
                        G<float>(0x1401f0690), G<float>(0x1401f04c4), 0xffffff, G<int>(0x1417adc88));
        }
      } else {
        G<uint32_t>(0x1407cb03c) = 0;
      }
      FUN_14002c2a0();
      return true;
    case 4:
      if (ScrWork[2110] != 0) {
        const int alpha = ScrWork[2110] - ((uint32_t)ScrWork[2111] >> 1);
        FUN_140043410(0, alpha);
        FUN_14003ef60(0, 5, alpha);
      }
      if (ScrWork[2111] != 0) {
        FUN_140043410(1, ScrWork[2111]);
        FUN_14003ef60(0, 6, ScrWork[2111]);
      }
      return true;
    case 6:
      FUN_14005e3f0();
      return true;
    case 10: {
      FUN_14002e710(0, 0, 0);
      FUN_140028eb0();
      const int count = G<int>(0x1405afaa0);
      const int* list = &G<int>(0x1405afa30);
      for (int i = count - 1; i >= 0; i--)
        if (list[i * 2] != 0xff) FUN_140028b90(list[i * 2], list[i * 2 + 1], 0, 0);
      return true;
    }
    case 0xb:
      if (ScrWork[3326] != 0) FUN_14003d480(0, ScrWork[3326]);
      return true;
    case 0x17:
      if (ScrWork[3327] != 0) {
        FUN_140022790(0, 0, 1920.0f, 1080.0f, 0, (uint32_t)(ScrWork[3327] * 3) >> 2);
        FUN_14003d480(1, ScrWork[3327]);
      }
      return true;
    default:
      return false;
  }
}

}  // namespace Noah
}  // namespace Impacto
