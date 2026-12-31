// The Switch's side of the port: threads on all three cores, folders, and a plain message when the game's files are
// missing. SPDX-License-Identifier: ISC
#include "nx.h"

#include "../game.h"

#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>

#include "../data/savesystem.h"
#include "../debugtools.h"
#include "../inputsystem.h"
#include "../mem.h"
#include "../profile/scriptvars.h"
#include "../renderer/renderer.h"
#include "../log.h"
#include "../video/videosystem.h"
#include "../workqueue.h"

#include <switch.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <malloc.h>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <vector>
#include <SDL3/SDL.h>
#include <sys/stat.h>
#include <unistd.h>

// libnx starts every thread on the core its creator is bound to (core 0) and leaves it there. The decoders, the loader
// and the sound would then share one core with the game: let the system move them over the three that games may use.
extern "C" Result __real_threadCreate(Thread*, ThreadFunc, void*, void*, size_t, int, int);
extern "C" Result __wrap_threadCreate(Thread* t, ThreadFunc entry, void* arg, void* stack, size_t size, int prio,
                                      int cpu) {
  static std::atomic<unsigned> next{0};
  if (!stack && size < 0x40000) size = 0x40000;  // (the decoders keep large tables on the stack)
  const Result rc = __real_threadCreate(t, entry, arg, stack, size, prio, cpu);
  if (R_SUCCEEDED(rc) && cpu < 0) svcSetThreadCoreMask(t->handle, 1 + (int)(next++ % 2), 0x7);
  return rc;
}

namespace Impacto::Nx {

static std::string Home = "sdmc:/switch/sg-pc";

static bool Exists(std::string const& path) {
  struct stat s;
  return stat(path.c_str(), &s) == 0;
}

std::string const& HomeDir() { return Home; }

void Fail(const char* text) {
  consoleInit(nullptr);
  PadState pad;
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  padInitializeDefault(&pad);
  printf("\n  STEINS;GATE (Steam) for Switch\n\n%s\n\n  Press + to leave.\n", text);
  while (appletMainLoop()) {
    padUpdate(&pad);
    if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
    consoleUpdate(nullptr);
  }
  consoleExit(nullptr);
  exit(0);
}

void Init() {
  Input::CurrentInputDevice = Input::Device::Controller;
  svcSetThreadCoreMask(CUR_THREAD_HANDLE, 0, 0x7);
  char cwd[512];
  if (getcwd(cwd, sizeof cwd) && std::string(cwd).rfind("sdmc:/", 0) == 0) {
    Home = cwd;
    while (Home.size() > 6 && Home.back() == '/') Home.pop_back();
  }
  mkdir((Home + "/save").c_str(), 0777);
  mkdir((Home + "/mods").c_str(), 0777);
  mkdir((Home + "/game").c_str(), 0777);

  if (appletGetAppletType() != AppletType_Application && appletGetAppletType() != AppletType_SystemApplication)
    Fail("  This needs the console's full memory. Hold R while you start\n"
         "  any game, then open sg-pc from the Homebrew Menu that appears.");
  for (const char* name : {"script", "system", "bg", "chara", "bgm", "se", "voice"})
    if (!Exists(Home + "/game/USRDIR/" + name + ".mpk")) {
      static char text[1200];
      snprintf(text, sizeof text,
               "  A file of the game is missing:\n    %s/game/USRDIR/%s.mpk\n\n"
               "  Copy what is inside your Steam folder STEINS;GATE (Game.exe,\n"
               "  USRDIR and the rest) into the folder \"game\".",
               Home.c_str(), name);
      Fail(text);
    }

  // the engine's own files are inside the program
  if (R_FAILED(romfsInit()) || chdir("romfs:/") != 0) Fail("  The program file is damaged: copy sg-pc.nro again.");
  appletLockExit();  // closing the game from HOME waits for the last save
  appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);
}

void Resolution(int& width, int& height) {
  const bool docked = appletGetOperationMode() == AppletOperationMode_Console;
  width = docked ? 1920 : 1280;
  height = docked ? 1080 : 720;
}

#ifdef SGPC_TEST_KEYS
// Test builds only: works the controller by the lines "seconds buttons..." of test-keys.txt
static void TestKeys() {
  static std::vector<std::pair<float, std::string>> lines;
  static bool read = false;
  static size_t next = 0;
  if (!read) {
    read = true;
    std::ifstream f(Home + "/test-keys.txt");
    float t;
    for (std::string words; f >> t && std::getline(f, words);) lines.emplace_back(t, words);
  }
  std::string words;
  if (next < lines.size() && SDL_GetTicks() / 1000.0f >= lines[next].first) words = lines[next++].second;
  if (words.find("quit") != words.npos) Game::ShouldQuit = true;
  DebugTools::TestPad(words);
}
#endif

// The processor runs at 1020 MHz for programs. While pictures or a video are being decoded it goes up to 1785 MHz, the
// rate the system itself uses for loading in games, and back again two seconds later.
static void Clock(uint32_t hz) {
  static uint32_t set = 0;
  static uint64_t at = 0;
  static bool usable = true;
  const uint64_t now = SDL_GetTicks();
  if (!usable || (hz == set && now - at < 5000)) return;  // (again now and then: docking resets it)
  if (hz == set && hz == 1020000000) return;
  set = hz, at = now;
  if (hosversionBefore(8, 0, 0)) {
    static const Result ready = pcvInitialize();
    usable = R_SUCCEEDED(ready) && R_SUCCEEDED(pcvSetClockRate(PcvModule_CpuBus, hz));
  } else {
    static ClkrstSession session;
    static const Result ready = [] {
      Result rc = clkrstInitialize();
      return R_FAILED(rc) ? rc : clkrstOpenSession(&session, PcvModuleId_CpuBus, 3);
    }();
    usable = R_SUCCEEDED(ready) && R_SUCCEEDED(clkrstSetClockRate(&session, hz));
  }
  if (!usable) ImpLog(LogLevel::Warning, LogChannel::General, "The processor's speed cannot be changed here\n");
}

void Measure(float dt, uint64_t update, uint64_t render, uint64_t swap) {
  static uint64_t busyAt = 0;
  const uint64_t now = SDL_GetTicks();
  if (WorkQueue::Busy > 0 || (Video::Players[0] && Video::Players[0]->IsPlaying) || dt > 0.021f) busyAt = now;
  Clock(now - busyAt < 2000 ? 1785000000 : 1020000000);

  // what the game was at when a frame took much too long
  static uint32_t draws = 0, copies = 0, blurs = 0, notes = 0;
  if (dt > 0.05f && notes < 12 && now > 15000) {
    notes++;
    ImpLog(LogLevel::Warning, LogChannel::General,
           "Late: {:.0f} ms (game {:.0f}, drawing {:.0f}, screen {:.0f}) at script {} line {}; {} draws, {} copies, {} blurs, {} at work{}\n",
           dt * 1000.0f, update / 1e6, render / 1e6, swap / 1e6, ScrWork[Profile::ScriptVars::SW_SCRIPTID],
           ScrWork[Profile::ScriptVars::SW_LINEID], Cost::Draws - draws, Cost::Captures - copies, Cost::Blurs - blurs,
           (int)WorkQueue::Busy, Video::Players[0] && Video::Players[0]->IsPlaying ? ", a video" : "");
  }
  draws = Cost::Draws, copies = Cost::Captures, blurs = Cost::Blurs;

  static uint64_t frames = 0, slow = 0, u = 0, r = 0, w = 0, worstU = 0, worstR = 0, began = now;
  static float worst = 0;
  frames++, u += update, r += render, w += swap;
  if (dt > 0.021f) slow++;
  worst = std::max(worst, dt);
  worstU = std::max(worstU, update), worstR = std::max(worstR, render);
  if (now - began < 60000) return;
  const struct mallinfo heap = mallinfo();
  u64 total = 0;
  svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
  const u64 used = (u64)heap.uordblks;
  const uint64_t loads = WorkQueue::LoadCount.exchange(0), t = WorkQueue::LoadTime.exchange(0), lw = WorkQueue::LoadWorst.exchange(0);
  ImpLog(LogLevel::Warning, LogChannel::General,
         "Speed: {} frames in {} s, {} late (worst {:.0f} ms); game {:.1f} ms (worst {:.0f}), drawing {:.1f} (worst "
         "{:.0f}), screen {:.1f}; {} pictures, {:.0f} ms each (worst {:.0f}); memory {} of {} MB\n",
         frames, (now - began) / 1000, slow, worst * 1000.0f, (double)u / 1e6 / frames, (double)worstU / 1e6,
         (double)r / 1e6 / frames, (double)worstR / 1e6, (double)w / 1e6 / frames, loads,
         loads ? (double)t / 1e6 / loads : 0.0, (double)lw / 1e6, used >> 20, total >> 20);
  frames = slow = u = r = w = worstU = worstR = 0, worst = 0, began = now, notes = 0;
}

// Everything is saved: the system ends the program where it stands. Taking the graphics, the sound and the threads down
// one by one first is work that can only go wrong ("The software was closed because an error occurred").
void Leave() {
  Clock(1020000000);
  ImpLog(LogLevel::Warning, LogChannel::General, "Closed\n");
  fflush(nullptr);
  appletUnlockExit();  // when HOME asked for it, this is the answer and the program ends here
  svcSleepThread(300000000);
  serviceDispatch(appletGetServiceSession_SelfController(), 0);  // Exit: the player chose it in the game
  svcSleepThread(10000000000);
  svcExitProcess();
}

void Frame(SDL_Window* window) {
#ifdef SGPC_TEST_KEYS
  TestKeys();
#endif
  if (appletGetFocusState() != AppletFocusState_InFocus) {
    // HOME was pressed: save, then stand still without sound until the player is back
    Clock(1020000000);
    SaveSystem::WriteSystemDataNow();
    ALCdevice* device = alcGetContextsDevice(alcGetCurrentContext());
    const auto pause = (LPALCDEVICEPAUSESOFT)alcGetProcAddress(device, "alcDevicePauseSOFT");
    const auto resume = (LPALCDEVICERESUMESOFT)alcGetProcAddress(device, "alcDeviceResumeSOFT");
    if (pause) pause(device);
    while (appletGetFocusState() != AppletFocusState_InFocus) {
      if (!appletMainLoop()) {
        // closed from the HOME menu. The system says so only once: nobody else will hear of it
        Game::ShouldQuit = true;
        return;
      }
      svcSleepThread(50000000);
    }
    if (resume) resume(device);
  }
  int width, height, w = 0, h = 0;
  Resolution(width, height);
  if (window && SDL_GetWindowSize(window, &w, &h) && (w != width || h != height)) SDL_SetWindowSize(window, width, height);
}

}  // namespace Impacto::Nx
