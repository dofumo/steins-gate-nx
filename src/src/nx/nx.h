#pragma once
#include <string>
#include <SDL3/SDL_video.h>

namespace Impacto::Nx {
void Init();                    // folders, checks, and the engine's own files; call first
void Resolution(int& width, int& height);  // 1080p in the dock, 720p in the hand
[[noreturn]] void Leave();  // when everything is saved
void Frame(SDL_Window* window);           // once a frame: follows the console in and out of the dock
void Measure(float dt, uint64_t update, uint64_t render, uint64_t swap);  // speed notes for log.txt
std::string const& HomeDir();  // the folder the program is in, e.g. sdmc:/switch/sg-pc
[[noreturn]] void Fail(const char* text);
}  // namespace Impacto::Nx
