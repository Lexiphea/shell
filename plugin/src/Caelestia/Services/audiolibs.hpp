#pragma once

#include <aubio/aubio.h>
#include <cava/cavacore.h>
#include <fftw3.h>

// aubio and cava pull in ffmpeg, SDL, OpenCL and more, so they are loaded the first time a visualiser or beat
// tracker starts rather than linked, keeping them out of the shell until something uses them. Both return null if
// the library can't be loaded. Safe to call from any thread.
namespace caelestia::shell::services::audiolibs {

struct Aubio {
    decltype(&new_aubio_tempo) newTempo;
    decltype(&del_aubio_tempo) delTempo;
    decltype(&aubio_tempo_do) tempoDo;
    decltype(&aubio_tempo_get_bpm) tempoGetBpm;
    decltype(&new_fvec) newFvec;
    decltype(&del_fvec) delFvec;
};

struct Cava {
    decltype(&cava_init) init;
    decltype(&cava_execute) execute;
    decltype(&cava_destroy) destroy;
    // From the FFTW cava links against
    decltype(&fftw_import_wisdom_from_filename) importWisdom;
    decltype(&fftw_export_wisdom_to_filename) exportWisdom;
};

[[nodiscard]] const Aubio* aubio();
[[nodiscard]] const Cava* cava();

} // namespace caelestia::shell::services::audiolibs
