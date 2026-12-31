#pragma once

#include "workqueue.h"

namespace Impacto {

// If you're looking for IRenderable3D loading, it's inside that class itself...
// I'm so sorry

enum class LoadStatus { Unloaded, Loading, Loaded };

template <typename T, typename LoadResult, typename... LoadArgs>
class Loadable {
 public:
  LoadStatus Status = LoadStatus::Unloaded;

  bool LoadAsync(LoadArgs... args) {
    if (Status == LoadStatus::Loading) {
      // cannot currently cancel a load
      return false;
    }
    Unload();
    // what has been made ready in advance is there at once
    if constexpr (requires(T& t) { t.LoadNow(args...); }) {
      if (static_cast<T*>(this)->LoadNow(args...)) {
        Status = LoadStatus::Loaded;
        return true;
      }
    }
    NextLoadArgs = std::make_tuple(args...);
    Status = LoadStatus::Loading;
    WorkQueue::Push(static_cast<T*>(this), &LoadWorker, &OnLoaded);
    return true;
  }

  void Unload() {
    if (Status == LoadStatus::Loaded) {
      static_cast<T*>(this)->UnloadSync();
      Status = LoadStatus::Unloaded;
    }
  }

 protected:
  LoadResult LoadSync(LoadArgs... args);
  void UnloadSync();
  void MainThreadOnLoad(LoadResult result);

 private:
  std::tuple<LoadArgs...> NextLoadArgs;
  LoadResult LastLoadResult;

  static void LoadWorker(void* ptr) {
    T* loadable = (T*)ptr;
    const uint64_t began = SDL_GetTicksNS();
    loadable->LastLoadResult = std::apply(
        &T::LoadSync,
        std::tuple_cat(std::make_tuple(loadable), loadable->NextLoadArgs));
    WorkQueue::CountLoad(SDL_GetTicksNS() - began);
    static const bool trace = getenv("SGPC_TRACE") != nullptr;
    if (trace) fprintf(stderr, "%8.3f LOADED %s in %.0f ms\n", SDL_GetTicksNS() / 1e9, typeid(T).name(), (double)(SDL_GetTicksNS() - began) / 1e6);
  }

  static void OnLoaded(void* ptr) {
    T* loadable = (T*)ptr;
    static const bool trace = getenv("SGPC_TRACE") != nullptr;
    const uint64_t began = SDL_GetTicksNS();
    loadable->MainThreadOnLoad(loadable->LastLoadResult);
    if (trace) fprintf(stderr, "%8.3f UPLOADED %s in %.0f ms\n", SDL_GetTicksNS() / 1e9, typeid(T).name(), (double)(SDL_GetTicksNS() - began) / 1e6);
    loadable->Status = LoadStatus::Loaded;
  }
};

}  // namespace Impacto