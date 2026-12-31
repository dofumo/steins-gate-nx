#pragma once

#include <atomic>
#include <SDL3/SDL.h>

namespace Impacto {
namespace WorkQueue {
using WorkProc = auto (*)(void* data) -> void;
using WorkCompletionCallbackProc = auto (*)(void* data) -> void;

void Init();
// Push work onto the background thread. worker(data) will be called on the
// background thread in FIFO fashion. Completion will be posted onto SDL's event
// queue.
// how long the pictures took to load, for the log
void CountLoad(uint64_t nanoseconds);
extern std::atomic<int> Busy;  // pictures being read
extern std::atomic<uint64_t> LoadTime, LoadWorst, LoadCount;

void Push(void* data, WorkProc worker,
          WorkCompletionCallbackProc completionCallback);
// Call this in the event loop to perform work completion callbacks on the main
// thread at the start of every frame. Returns true if event was handled, false
// if not.
bool HandleEvent(SDL_Event* evt);

// Stops all the worker threads.
void StopWorkQueue();
}  // namespace WorkQueue
}  // namespace Impacto