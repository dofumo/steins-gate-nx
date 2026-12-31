#include "impacto.h"
#include <SDL3/SDL_main.h>

#include <ranges>
#include <fmt/format.h>
#include <fmt/ranges.h>

#ifdef EMSCRIPTEN
#include <emscripten.h>
#endif

#include "log.h"
#include "game.h"
#include "mem.h"
#include <fmt/format.h>
#include "renderer/renderer.h"
#include "util.h"

#include "profile/profile.h"
#include "profile/game.h"
#include "profile/basepaths.h"
#include "vm/vm.h"
#include "data/savesystem.h"
#include "renderer/renderer.h"
#include "userconfig.h"
#include "io/physicalfilestream.h"
#include "io/filemeta.h"

#ifndef IMPACTO_DISABLE_IMGUI
#include "overlay/updater.h"
#include "overlay/notification/toastnotification.h"
#endif

#ifdef __SWITCH__
#include "nx/nx.h"
#endif

using namespace Impacto;

static uint64_t t;
static float TickDeltaTime() {
  // TODO: Better FPS lock
  uint64_t t2 = SDL_GetPerformanceCounter();
  float dt = (float)(t2 - t) / (float)SDL_GetPerformanceFrequency();
  t = t2;
  // a frame of a 60 Hz screen, measured a little short or long
  if (std::abs(dt - 1.0f / 60.0f) < 0.0025f) dt = 1.0f / 60.0f;
  return std::min(dt, 1.0f);
}

void GameLoop() {
#ifdef __SWITCH__
  Nx::Frame(Window->SDLWindow);
#endif
  float dt = TickDeltaTime();
#ifdef __SWITCH__
  const uint64_t began = SDL_GetTicksNS();
  Game::Update(dt);
  const uint64_t updated = SDL_GetTicksNS();
  Game::Render();
  Nx::Measure(dt, updated - began, SDL_GetTicksNS() - updated - Game::SwapTime, Game::SwapTime);
#else
  static const bool trace = getenv("SGPC_TRACE") != nullptr;
  const uint64_t began = SDL_GetTicksNS();
  Game::Update(dt);
  const uint64_t updated = SDL_GetTicksNS();
  Game::Render();
  if (trace) {
    const uint64_t ended = SDL_GetTicksNS();
    if (static const bool diff = getenv("SGPC_DIFF") != nullptr; diff) {
      static std::vector<int> was(ScrWork.begin(), ScrWork.end());
      static std::vector<bool> flags(7000);
      std::string line;
      for (int i = 2380; i < 7900; i++)
        if (ScrWork[i] != was[i]) {
          line += fmt::format(" W{}={}", i, ScrWork[i]);
          was[i] = ScrWork[i];
        }
      for (int i = 1200; i < 2700; i++)
        if (GetFlag(i) != flags[i]) {
          line += fmt::format(" F{}={:d}", i, GetFlag(i));
          flags[i] = GetFlag(i);
        }
      if (!line.empty()) fprintf(stderr, "DIFF %.3f%s\n", began / 1e9, line.c_str());
    }
    static int n = 0;
    static uint64_t sumU = 0, sumR = 0;
    sumU += updated - began, sumR += ended - updated - Game::SwapTime;
    if (++n == 60) {
      fprintf(stderr, "%8.3f AVERAGE update %.1f render %.1f swap %.1f; per frame: draws %.1f copies %.1f blurs %.1f of %.1f\n", began / 1e9, sumU / 6e7, sumR / 6e7, Game::SwapTime / 1e6, Cost::Draws / 60.0, Cost::Captures / 60.0, Cost::Blurs / 60.0, Cost::BlurSteps / 60.0);
      Cost::Draws = Cost::Captures = Cost::Blurs = Cost::BlurSteps = 0;
      n = 0, sumU = sumR = 0;
    }
    if (ended - began > 40000000)
      fprintf(stderr, "%8.3f FRAME update %.0f render %.0f\n", began / 1e9, (updated - began) / 1e6, (ended - updated) / 1e6);
  }
#endif
}

void LauncherLoop() {
  float dt = TickDeltaTime();
  Game::LauncherUpdate(dt);
  Game::LauncherRender();
}

#ifdef EMSCRIPTEN
extern "C" void EMSCRIPTEN_KEEPALIVE StartGame() {
  t = SDL_GetPerformanceCounter();
  emscripten_set_main_loop(GameLoop, -1, 0);
}
#endif

template <typename T>
concept is_arg_handler =
    std::invocable<T> || std::invocable<T, std::string_view>;

static void HandleArguments(std::vector<std::string_view> args) {
  for (size_t i = 0; i < args.size(); ++i) {
    std::string_view arg = args[i];

    auto handleArgInput = [&](std::ranges::range auto supportedArgs,
                              is_arg_handler auto action) {
      if (std::find(std::begin(supportedArgs), std::end(supportedArgs), arg) !=
          std::end(supportedArgs)) {
        if constexpr (std::invocable<decltype(action), std::string_view>) {
          if (++i >= args.size()) {
            ImpLog(LogLevel::Fatal, LogChannel::General,
                   "Invalid number of arguments");
            exit(1);
          }
          std::string_view input = args[i];
          if (input[0] == '-') {
            ImpLog(LogLevel::Fatal, LogChannel::General,
                   "Missing parameter for {}", arg);
            exit(1);
          }
          action(input);
        } else if constexpr (std::invocable<decltype(action)>) {
          action();
        }
        return true;
      }
      return false;
    };
    using std::literals::string_view_literals::operator""sv;
    constexpr auto make_handler =
        [](is_arg_handler auto fn,
           std::convertible_to<std::string_view> auto... strs) {
          return std::pair{std::to_array<std::string_view>({strs...}), fn};
        };

    const auto argHandlers = std::tuple{
        make_handler(
            [&](std::string_view input) {
              Impacto::UserConfig::CommonSettings.LogFile = std::string(input);
              Impacto::UserConfig::CommonSettings.LoggingToFile = true;
              LogInitFile();
            },
            "-lf", "--logfile"),
        make_handler(
            [&](std::string_view input) {
              std::optional<Impacto::LogChannel> logChannelOpt =
                  StringToChannel(input);
              if (!logChannelOpt) {
                ImpLog(LogLevel::Fatal, LogChannel::General,
                       "Invalid log channel \"{}\", expected one of {}, All!\n",
                       input,
                       fmt::join(magic_enum::enum_names<Impacto::LogChannel>(),
                                 ", "));
                exit(1);
              };
              auto& logChannels =
                  Impacto::UserConfig::CommonSettings.LogChannels;
              if (!Impacto::UserConfig::OverrideLogChannels) {
                logChannels = {};
                Impacto::UserConfig::OverrideLogChannels = true;
              }
              if (*logChannelOpt == LogChannel::None) {
                logChannels = *logChannelOpt;
              } else {
                logChannels |= *logChannelOpt;
              }
            },
            "-lc", "--logchannel"),
        make_handler(
            [&](std::string_view input) {
              auto logLevelOpt =
                  magic_enum::enum_cast<Impacto::LogLevel>(input);
              if (!logLevelOpt) {
                ImpLog(LogLevel::Fatal, LogChannel::General,
                       "Invalid log level \"{}\", expected one of {}!\n", input,
                       magic_enum::enum_names<Impacto::LogLevel>());
                exit(1);
              }
              Impacto::UserConfig::CommonSettings.LogLvl = *logLevelOpt;
            },
            "-ll", "--loglevel"),

        make_handler(
            [&](std::string_view input) {
              UserConfig::SetActiveGame(std::string(input));
            },
            "-g", "--game"),
        make_handler(
            [&](std::string_view input) {
              UserConfig::PatchProfileOverride = input;
            },
            "-p", "--patch"),
        make_handler(
            [&](std::string_view input) { Profile::BasePathsPath = input; },
            "-bp", "--basepathspath"),
        make_handler(
            [&](std::string_view input) {
              Profile::GameDefinitionsPath = input;
            },
            "-gc", "--gamedefinitionspath"),
        make_handler(
            [&](std::string_view input) { UserConfig::UserConfigPath = input; },
            "-uc", "--userconfigpath"),
    };

    std::apply(
        [&](auto&&... h) {
          return ((handleArgInput(h.first, h.second)) || ...);
        },
        argHandlers);
  }
};

#ifndef IMPACTO_DISABLE_IMGUI
static void CheckForUpdates() {
  if (!magic_enum::enum_flags_test(
          UserConfig::CommonSettings.EnabledNotifications,
          Overlay::NotificationType::Updates)) {
    return;
  }

  std::thread([]() {
    Overlay::CheckUpdateProcess checkUpdateProcess;
    checkUpdateProcess.StartCheckUpdate();

    std::optional<Overlay::CheckUpdateProcess::UpdateCheckResult> result;
    while (!result.has_value()) {
      SDL_Delay(100);
      result = checkUpdateProcess.CheckUpdateStatus();
    }

    if (*result ==
        Overlay::CheckUpdateProcess::UpdateCheckResult::UpdatesAvailable) {
      Overlay::ToastNotificationHandlerInst.Push(
          std::make_unique<Overlay::TextToastNotification>(
              "There is an update available.", Overlay::OverlayTab::About));
    }
  }).detach();
}

static void ShowOverlayHint() {
  if (!magic_enum::enum_flags_test(
          UserConfig::CommonSettings.EnabledNotifications,
          Overlay::NotificationType::Hints)) {
    return;
  }

  Overlay::ToastNotificationHandlerInst.Push(
      std::make_unique<Overlay::TextToastNotification>(
          std::array<std::string_view, 2>{
              "Press Shift+0, L3, or tap with three fingers",
              "to open the Impacto overlay."},
          Overlay::OverlayTab::Settings));
}
#endif

int main(int argc, char* argv[]) {
#ifdef EMSCRIPTEN
  EM_ASM(OnGameLoadStart(););
#endif
#ifdef _WIN32
  if (AttachConsole(ATTACH_PARENT_PROCESS)) {
    FILE* fDummy;
    freopen_s(&fDummy, "CONOUT$", "w", stdout);
    freopen_s(&fDummy, "CONOUT$", "w", stderr);
    freopen_s(&fDummy, "CONIN$", "r", stdin);
  }
#endif

#if defined(__ANDROID__)
  if (const char* const basePath = SDL_GetAndroidInternalStoragePath())
    std::filesystem::current_path(basePath);
#elif !defined(__SWITCH__)
  // On Switch SDL_GetBasePath is "romfs:/" which we obviously don't want.
  // Homebrew loader correctly sets cwd to the nro directory so it's useless
  // anyway.
  if (const char* const basePath = SDL_GetBasePath())
    std::filesystem::current_path(basePath);
#endif

#ifdef __SWITCH__
  Nx::Init();
  UserConfig::UserConfigPath = Nx::HomeDir() + "/settings.toml";
  UserConfig::SetActiveGame("sg-pc");
#endif

  std::string profilePath;
  LogInit();

  std::vector<std::string_view> arguments;
  for (int i = 1; i < argc; ++i) {
    arguments.push_back(argv[i]);
  }

  HandleArguments(arguments);
  if (arguments.empty() && Io::PathExists("args.txt") == IoError_OK) {
    Io::Stream* stream;
    IoError err = Io::PhysicalFileStream::Create("args.txt", &stream);
    if (err == IoError_OK) {
      std::string fileContents(stream->Meta.Size, '\0');
      stream->Read(fileContents.data(), stream->Meta.Size);
      arguments.clear();
      for (auto&& part : std::views::split(fileContents, ' ')) {
        arguments.emplace_back(
            std::string_view(&*part.begin(), std::ranges::distance(part)));
      }
      HandleArguments(arguments);
      delete stream;
    }
  }

#ifdef EMSCRIPTEN
  // Emscripten's EGL requests a window framebuffer with antialiasing by default
  // (as WebGL does)
  // Emscripten's SDL port fails to change this even with MSAA set to 0 in the
  // context parameters
  EM_ASM(EGL.antialias = false;);
#endif
  try {
    Profile::Init();
    Profile::Configure();
#ifdef __SWITCH__
    Nx::Resolution(UserConfig::CommonSettings.ResolutionWidth, UserConfig::CommonSettings.ResolutionHeight);
#endif
    Vm::VitaTestDialect = Io::PathExists(Profile::BasePaths::RootGamedataDir + "/test-vita.txt") == IoError_OK;
    Game::Init();

#ifdef EMSCRIPTEN
    EM_ASM(OnGameLoaded(););
#else
    t = SDL_GetPerformanceCounter();

    while (!Game::ShouldQuit && UserConfig::GetActiveGame().empty()) {
      LauncherLoop();
    }

    if (!Game::ShouldQuit) {
      Game::InitGameProfile();

#ifndef IMPACTO_DISABLE_IMGUI
      // The toast notifications need the overlay profile (font, background),
      // which is only configured for games with the Overlay feature
      if (+Profile::Game::GameFeatures & +GameFeature::Overlay) {
        ShowOverlayHint();
        CheckForUpdates();
      }
#endif
    }
    t = SDL_GetPerformanceCounter();
    while (!Game::ShouldQuit) {
      GameLoop();
    }

    SaveSystem::FinishQueued();
    SaveSystem::WriteSystemDataNow();
    ImpLog(LogLevel::Info, LogChannel::General, "Bye!\n");

#ifdef __SWITCH__
    UserConfig::WriteUserConfig();
    Nx::Leave();
#endif
    Game::Shutdown();
#endif
  } catch (std::exception const& e) {
    ImpLog(LogLevel::Fatal, LogChannel::General,
           "Fatal error occured: {}, exiting!\n", e.what());
    exit(1);
  } catch (...) {
    ImpLog(LogLevel::Fatal, LogChannel::General,
           "Unknown error occured, exiting!\n");
    exit(1);
  }
  return 0;
}
