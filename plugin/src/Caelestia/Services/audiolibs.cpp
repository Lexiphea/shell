#include "audiolibs.hpp"

#include <qdebug.h>

#include <dlfcn.h>

#include <optional>

namespace caelestia::shell::services::audiolibs {

namespace {

// Never closed: ffmpeg and SDL don't support being unloaded. Try the soname first so standard distros pick up updates;
// fall back to the build-time resolved path for environments without a global library search path (e.g. Nix)
void* openLib(const char* soname, const char* fallbackPath) {
    void* lib = dlopen(soname, RTLD_LAZY | RTLD_LOCAL);
    if (!lib && fallbackPath && fallbackPath[0] != '\0')
        lib = dlopen(fallbackPath, RTLD_LAZY | RTLD_LOCAL);
    if (!lib)
        qWarning() << "Unable to load" << soname << "-" << dlerror();
    return lib;
}

template <typename T> bool resolve(void* lib, T& fn, const char* name) {
    fn = reinterpret_cast<T>(dlsym(lib, name));
    if (!fn)
        qWarning() << "Unable to resolve" << name;
    return fn != nullptr;
}

} // namespace

const Aubio* aubio() {
    static const std::optional<Aubio> s_lib = []() -> std::optional<Aubio> {
        void* lib = openLib(CAELESTIA_AUBIO_SONAME, CAELESTIA_AUBIO_PATH);
        Aubio a{};
        if (lib && resolve(lib, a.newTempo, "new_aubio_tempo") && resolve(lib, a.delTempo, "del_aubio_tempo") &&
            resolve(lib, a.tempoDo, "aubio_tempo_do") && resolve(lib, a.tempoGetBpm, "aubio_tempo_get_bpm") &&
            resolve(lib, a.newFvec, "new_fvec") && resolve(lib, a.delFvec, "del_fvec"))
            return a;
        return std::nullopt;
    }();
    return s_lib ? &*s_lib : nullptr;
}

const Cava* cava() {
    static const std::optional<Cava> s_lib = []() -> std::optional<Cava> {
        void* lib = openLib(CAELESTIA_CAVA_SONAME, CAELESTIA_CAVA_PATH);
        Cava c{};
        // dlsym on cava's handle also searches its dependencies, which include FFTW
        if (lib && resolve(lib, c.init, "cava_init") && resolve(lib, c.execute, "cava_execute") &&
            resolve(lib, c.destroy, "cava_destroy") &&
            resolve(lib, c.importWisdom, "fftw_import_wisdom_from_filename") &&
            resolve(lib, c.exportWisdom, "fftw_export_wisdom_to_filename"))
            return c;
        return std::nullopt;
    }();
    return s_lib ? &*s_lib : nullptr;
}

} // namespace caelestia::shell::services::audiolibs
