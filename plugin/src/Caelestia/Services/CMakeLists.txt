qml_module(caelestia-services
    URI Caelestia.Services
    SOURCES
        service.cpp
        serviceref.cpp
        beattracker.cpp
        audiolibs.cpp
        audiocollector.cpp
        audioprovider.cpp
        cavaprovider.cpp
        tickingservice.cpp
        sensorslib.cpp
        cpu.cpp
        gpu.cpp
        memory.cpp
        diskinfo.cpp
        storage.cpp
        lyriccandidate.cpp
        lyrics.cpp
        sessionmanager.cpp
        networkusage.cpp
        hyprdevices.cpp
        hyprextras.cpp
    LIBRARIES
        Qt::Concurrent
        Qt::DBus
        Qt::Network
        PkgConfig::Pipewire
        Sensors::Sensors
        caelestia-util
        caelestia-core
        caelestia-config
    DEPENDENCIES
        Caelestia
        Caelestia.Config
)

# aubio and cava are dlopened on first use (see audiolibs.hpp), so only their headers, sonames and resolved paths are
# needed here. The resolved path serves as a fallback when the soname isn't on the default search path (e.g. Nix)
function(lib_info out_soname out_path pattern)
    foreach(lib IN LISTS ARGN)
        if(lib MATCHES "${pattern}")
            get_filename_component(real "${lib}" REALPATH)
            set(${out_path} "${real}" PARENT_SCOPE)
            if(CMAKE_OBJDUMP)
                execute_process(COMMAND "${CMAKE_OBJDUMP}" -p "${lib}" OUTPUT_VARIABLE dump RESULT_VARIABLE rc)
                if(rc EQUAL 0 AND dump MATCHES "SONAME +([^\n]+)")
                    set(${out_soname} "${CMAKE_MATCH_1}" PARENT_SCOPE)
                    return()
                endif()
            endif()
            get_filename_component(name "${real}" NAME)
            set(${out_soname} "${name}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
    message(FATAL_ERROR "Unable to find ${pattern} in ${ARGN}")
endfunction()

lib_info(aubio_soname aubio_path "aubio" ${Aubio_LINK_LIBRARIES})
lib_info(cava_soname cava_path "cava" ${Cava_LINK_LIBRARIES})
message(STATUS "Audio libraries: ${aubio_soname} ${cava_soname}")
target_include_directories(caelestia-services PRIVATE ${Aubio_INCLUDE_DIRS} ${Cava_INCLUDE_DIRS} ${Fftw_INCLUDE_DIRS})
target_compile_definitions(caelestia-services PRIVATE
    CAELESTIA_AUBIO_SONAME="${aubio_soname}"
    CAELESTIA_AUBIO_PATH="${aubio_path}"
    CAELESTIA_CAVA_SONAME="${cava_soname}"
    CAELESTIA_CAVA_PATH="${cava_path}"
)
