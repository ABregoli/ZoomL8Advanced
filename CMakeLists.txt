# ZOOM L-8 ADVANCED - Professional Live Audio System
# Fase 1: struttura, C++20, FLTK, configurazione multipiattaforma.
# Fase 2: RtAudio, motore audio, dispositivo L-8, diagnostica.
# Fase 3: mixer. Fase 4: analizzatori FFT (KissFFT). Fase 5: monitor ed EQ.
# Fase 6: anti-Larsen. Fase 7: registrazione WAV (dr_wav).
# Fase 8: basi (dr_wav, dr_flac, dr_mp3, stb_vorbis) e click.
cmake_minimum_required(VERSION 3.24)

project(ZoomL8Advanced
    VERSION 1.3.3
    DESCRIPTION "Sistema audio live per Zoom LiveTrak L-8"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ZL8_BUILD_TESTS "Compila i test funzionali" ON)
# Grafica del secondo monitor disegnata dalla scheda video (OpenGL tramite
# fltk_gl). Se la FLTK usata non ha OpenGL il programma si compila lo stesso e
# il secondo monitor usa il disegno normale (CPU).
option(ZL8_GPU "Grafica accelerata dalla GPU (OpenGL) per il secondo monitor" ON)

# Pacchetto da distribuire (packaging/windows/crea-pacchetto.ps1): il programma
# non dipende dai sorgenti né dalla cartella di compilazione. SETTINGS >
# AGGIORNAMENTI rimanda alle release di GitHub invece di ricompilare; su
# Windows niente finestra di console e runtime C++ incluso nell'eseguibile
# (nessun "Visual C++ Redistributable" da installare).
option(ZL8_PACKAGE "Compila il programma per il pacchetto installabile" OFF)
if(ZL8_PACKAGE AND MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(FLTK_MSVC_RUNTIME_DLL OFF CACHE BOOL "" FORCE)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(WARNING "Build nella cartella dei sorgenti: usa i preset (cartella build/) "
                    "per non mescolare file generati e codice. Vedi README.md.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
# Un tag di git si può spostare su altro codice: dopo il download si controlla
# che ogni libreria sia esattamente al commit verificato. Aggiornando una
# libreria vanno cambiati insieme GIT_TAG e ATTESO.
set(ZL8_VERIFICA_COMMIT ${CMAKE_CURRENT_SOURCE_DIR}/cmake/VerificaCommit.cmake)

# --- FLTK 1.4 (GUI) -----------------------------------------------------------
# Due possibilità:
#  - ZL8_FLTK_DIR vuoto (predefinito): FLTK 1.4.5 scaricata e compilata insieme
#    al progetto, stessa versione su Windows e Linux;
#  - ZL8_FLTK_DIR = cartella di una FLTK già compilata (albero di build o
#    installazione con FLTKConfig.cmake), es. la propria versione personalizzata.
#    Deve essere 1.4.x, statica, con lo stesso runtime (/MD) e la stessa
#    architettura del progetto; con Visual Studio servono Debug e/o Release.
# Impostazioni personali (percorsi della propria macchina) in ZoomL8Local.cmake,
# ignorato da git; in alternativa la variabile d'ambiente ZL8_FLTK_DIR.
include(${CMAKE_CURRENT_SOURCE_DIR}/ZoomL8Local.cmake OPTIONAL)
if(NOT DEFINED ZL8_FLTK_DIR AND DEFINED ENV{ZL8_FLTK_DIR})
    set(ZL8_FLTK_DIR "$ENV{ZL8_FLTK_DIR}" CACHE PATH "FLTK esterna già compilata (vuoto = scarica FLTK 1.4.5)")
endif()
set(ZL8_FLTK_DIR "" CACHE PATH "FLTK esterna già compilata (vuoto = scarica FLTK 1.4.5)")
if(ZL8_FLTK_DIR)
    find_package(FLTK 1.4 CONFIG REQUIRED PATHS "${ZL8_FLTK_DIR}" NO_DEFAULT_PATH)
    if(NOT TARGET fltk::fltk)
        message(FATAL_ERROR "ZL8_FLTK_DIR=${ZL8_FLTK_DIR}: FLTKConfig.cmake trovato ma senza il target fltk::fltk")
    endif()
    # Le FLTK esterne hanno solo Debug e Release: le altre configurazioni usano Release.
    set(CMAKE_MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release Debug)
    set(CMAKE_MAP_IMPORTED_CONFIG_MINSIZEREL Release Debug)
    message(STATUS "FLTK esterna ${FLTK_VERSION} da ${FLTK_DIR}")
else()
    set(FLTK_BUILD_TEST          OFF CACHE BOOL "" FORCE)
    set(FLTK_BUILD_EXAMPLES      OFF CACHE BOOL "" FORCE)
    set(FLTK_BUILD_FLUID         OFF CACHE BOOL "" FORCE)
    set(FLTK_BUILD_FLTK_OPTIONS  OFF CACHE BOOL "" FORCE)
    # OpenGL solo se serve per la grafica GPU e se le intestazioni ci sono (su
    # Linux libgl-dev): senza, FLTK fallirebbe la configurazione (OPENGL_INCLUDE_DIR
    # NOTFOUND) e con lei la compilazione e l'aggiornamento automatico.
    set(ZL8_FLTK_GL OFF)
    if(ZL8_GPU)
        find_package(OpenGL QUIET)
        if(OPENGL_FOUND AND (WIN32 OR APPLE OR OPENGL_INCLUDE_DIR))
            set(ZL8_FLTK_GL ON)
        else()
            message(WARNING "OpenGL non trovato: il secondo monitor userà solo la grafica CPU. "
                            "Per la grafica GPU su Linux installa libgl-dev e libglu1-mesa-dev "
                            "(sudo apt install libgl-dev libglu1-mesa-dev) e ricompila.")
        endif()
    endif()
    set(FLTK_BUILD_GL            ${ZL8_FLTK_GL} CACHE BOOL "" FORCE)
    set(FLTK_BUILD_SHARED_LIBS   OFF CACHE BOOL "" FORCE)
    # Linux: solo X11 (funziona anche nelle sessioni Wayland tramite XWayland),
    # meno dipendenze e lo stesso comportamento su tutte le distribuzioni.
    set(FLTK_BACKEND_WAYLAND     OFF CACHE BOOL "" FORCE)
    # Niente documentazione di FLTK: se Doxygen è installato, FLTK creerebbe il
    # progetto "html" che in Visual Studio fallisce con "convert_doxyfile" (MSB8066).
    set(FLTK_BUILD_HTML_DOCS     OFF CACHE BOOL "" FORCE)
    set(FLTK_BUILD_PDF_DOCS      OFF CACHE BOOL "" FORCE)
    set(FLTK_BUILD_FLUID_DOCS    OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(fltk
        GIT_REPOSITORY https://github.com/fltk/fltk.git
        GIT_TAG        release-1.4.5
        GIT_SHALLOW    TRUE
        PATCH_COMMAND  ${CMAKE_COMMAND} -DATTESO=a9b1113516ffd15fc7602a6d425a317df30f4720 -P ${ZL8_VERIFICA_COMMIT})
endif()

# --- nlohmann/json (configurazioni, profili, scene, scalette) ----------------
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    FIND_PACKAGE_ARGS 3.11 CONFIG)

# --- RtAudio 6 (I/O audio) -----------------------------------------------------
# Si scaricano solo i sorgenti e si compila RtAudio come zl8_rtaudio (più sotto):
# niente progetti extra nella soluzione (rtaudio_uninstall, Continuous,
# Experimental, Nightly..., INSTALL). Windows: ASIO + WASAPI. Linux: ALSA
# sempre; PulseAudio e JACK se i pacchetti di sviluppo sono installati
# (PipeWire li fornisce entrambi tramite compatibilità).
FetchContent_Declare(rtaudio
    GIT_REPOSITORY https://github.com/thestk/rtaudio.git
    GIT_TAG        6.0.1
    GIT_SHALLOW    TRUE
    PATCH_COMMAND  ${CMAKE_COMMAND} -DATTESO=b4f04903312e0e0efffbe77655172e0f060dc085 -P ${ZL8_VERIFICA_COMMIT}
    SOURCE_SUBDIR  zl8-no-cmake)

# --- KissFFT (Fase 4, analizzatori; licenza BSD-3) ---------------------------
# Si scaricano solo i sorgenti (SOURCE_SUBDIR inesistente = niente CMake di
# KissFFT) e si compilano i due file necessari: stessa build su MSVC e GCC.
FetchContent_Declare(kissfft
    GIT_REPOSITORY https://github.com/mborgerding/kissfft.git
    GIT_TAG        131.2.0
    GIT_SHALLOW    TRUE
    PATCH_COMMAND  ${CMAKE_COMMAND} -DATTESO=7bce4153c6bc8aba2db0e889e576f9d00505cbe1 -P ${ZL8_VERIFICA_COMMIT}
    SOURCE_SUBDIR  zl8-no-cmake)

# --- dr_libs (Fase 7-8: file audio; pubblico dominio / MIT-0) ----------------
# Librerie a file singolo: dr_wav scrive i WAV della registrazione (PCM 16/24/32
# e float 32) e legge WAV/AIFF. Scelte al posto di libsndfile perché non
# richiedono pacchetti di sistema né vcpkg: stessa build su VS2022 e Linux
# (vedi docs/PIANO_DI_LAVORO.md, ipotesi H9). Versione fissata per commit.
FetchContent_Declare(dr_libs
    GIT_REPOSITORY https://github.com/mackron/dr_libs.git
    GIT_TAG        dfbebc36e7a17a0f9511798c1bd77d96f0e74413
    SOURCE_SUBDIR  zl8-no-cmake)

# --- stb_vorbis (Fase 8: basi OGG Vorbis; pubblico dominio / MIT) ------------
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        21866938dc8288aec83f31bb02e655a0d3847cd7
    SOURCE_SUBDIR  zl8-no-cmake)

# --- cpp-httplib (controllo remoto via web; licenza MIT, solo header) -------
FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG        v0.70.0
    GIT_SHALLOW    TRUE
    PATCH_COMMAND  ${CMAKE_COMMAND} -DATTESO=1f59c57662156cc07bd7638b68534d90b430dff1 -P ${ZL8_VERIFICA_COMMIT}
    SOURCE_SUBDIR  zl8-no-cmake)

# --- QR Code generator di Nayuki (QR dell'indirizzo per il telefono; MIT) ---
FetchContent_Declare(qrcodegen
    GIT_REPOSITORY https://github.com/nayuki/QR-Code-generator.git
    GIT_TAG        v1.8.0
    GIT_SHALLOW    TRUE
    PATCH_COMMAND  ${CMAKE_COMMAND} -DATTESO=720f62bddb7226106071d4728c292cb1df519ceb -P ${ZL8_VERIFICA_COMMIT}
    SOURCE_SUBDIR  zl8-no-cmake)

# --- pugixml (spartiti MusicXML; licenza MIT) --------------------------------
FetchContent_Declare(pugixml
    GIT_REPOSITORY https://github.com/zeux/pugixml.git
    GIT_TAG        v1.15
    GIT_SHALLOW    TRUE
    PATCH_COMMAND  ${CMAKE_COMMAND} -DATTESO=ee86beb30e4973f5feffe3ce63bfa4fbadf72f38 -P ${ZL8_VERIFICA_COMMIT}
    SOURCE_SUBDIR  zl8-no-cmake)

# --- miniz (spartiti compressi .mxl = zip; licenza MIT) ----------------------
# Archivio della release: miniz.c/miniz.h già uniti in un solo file.
FetchContent_Declare(miniz
    URL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip
    URL_HASH SHA256=ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5
    SOURCE_SUBDIR  zl8-no-cmake)

if(NOT ZL8_FLTK_DIR)
    FetchContent_MakeAvailable(fltk)
endif()
FetchContent_MakeAvailable(nlohmann_json rtaudio kissfft dr_libs stb httplib qrcodegen pugixml miniz)

find_package(Threads REQUIRED)

add_library(zl8_rtaudio STATIC ${rtaudio_SOURCE_DIR}/RtAudio.cpp ${rtaudio_SOURCE_DIR}/RtAudio.h)
target_include_directories(zl8_rtaudio SYSTEM PUBLIC ${rtaudio_SOURCE_DIR})
if(WIN32)
    target_sources(zl8_rtaudio PRIVATE
        ${rtaudio_SOURCE_DIR}/include/asio.cpp
        ${rtaudio_SOURCE_DIR}/include/asiodrivers.cpp
        ${rtaudio_SOURCE_DIR}/include/asiolist.cpp
        ${rtaudio_SOURCE_DIR}/include/iasiothiscallresolver.cpp)
    target_include_directories(zl8_rtaudio PRIVATE ${rtaudio_SOURCE_DIR}/include)
    target_compile_definitions(zl8_rtaudio PRIVATE __WINDOWS_ASIO__ __WINDOWS_WASAPI__)
    if(MSVC)
        target_compile_definitions(zl8_rtaudio PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(zl8_rtaudio PRIVATE /W0)  # codice di terze parti
    endif()
    target_link_libraries(zl8_rtaudio PRIVATE ksuser mfplat mfuuid wmcodecdspuuid winmm ole32)
elseif(APPLE)
    target_compile_definitions(zl8_rtaudio PRIVATE __MACOSX_CORE__)
    target_link_libraries(zl8_rtaudio PRIVATE "-framework CoreAudio" "-framework CoreFoundation")
else()
    find_package(ALSA REQUIRED)
    find_package(PkgConfig QUIET)
    target_compile_definitions(zl8_rtaudio PRIVATE __LINUX_ALSA__ HAVE_GETTIMEOFDAY)
    target_link_libraries(zl8_rtaudio PRIVATE ALSA::ALSA)
    if(PkgConfig_FOUND)
        pkg_check_modules(ZL8_PULSE QUIET IMPORTED_TARGET libpulse-simple)
        pkg_check_modules(ZL8_JACK QUIET IMPORTED_TARGET jack)
    endif()
    if(ZL8_PULSE_FOUND)
        target_compile_definitions(zl8_rtaudio PRIVATE __LINUX_PULSE__)
        target_link_libraries(zl8_rtaudio PRIVATE PkgConfig::ZL8_PULSE)
    endif()
    if(ZL8_JACK_FOUND)
        target_compile_definitions(zl8_rtaudio PRIVATE __UNIX_JACK__)
        target_link_libraries(zl8_rtaudio PRIVATE PkgConfig::ZL8_JACK)
    endif()
    target_compile_options(zl8_rtaudio PRIVATE -w)
endif()
target_link_libraries(zl8_rtaudio PRIVATE Threads::Threads)

add_library(zl8_kissfft STATIC
    ${kissfft_SOURCE_DIR}/kiss_fft.c
    ${kissfft_SOURCE_DIR}/kiss_fftr.c)
target_include_directories(zl8_kissfft SYSTEM PUBLIC ${kissfft_SOURCE_DIR})
target_compile_definitions(zl8_kissfft PUBLIC kiss_fft_scalar=float)
if(MSVC)
    target_compile_definitions(zl8_kissfft PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Implementazioni delle librerie a file singolo, in un file generato nella
# cartella di build (riscritto solo se cambia).
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/zl8_audiofile_impl.c CONTENT
"/* Generato da CMakeLists.txt: implementazioni delle librerie audio a file singolo. */
#define DR_WAV_IMPLEMENTATION
#include <dr_wav.h>
#define DR_FLAC_IMPLEMENTATION
#include <dr_flac.h>
#define DR_MP3_IMPLEMENTATION
#include <dr_mp3.h>
")
add_library(zl8_audiofile STATIC
    ${CMAKE_CURRENT_BINARY_DIR}/zl8_audiofile_impl.c
    ${stb_SOURCE_DIR}/stb_vorbis.c)
target_include_directories(zl8_audiofile SYSTEM PUBLIC ${dr_libs_SOURCE_DIR} ${stb_SOURCE_DIR})
# stb_vorbis.c si compila come implementazione; altrove si include solo
# l'interfaccia (STB_VORBIS_HEADER_ONLY).
if(MSVC)
    target_compile_definitions(zl8_audiofile PRIVATE _CRT_SECURE_NO_WARNINGS)
    set_source_files_properties(${stb_SOURCE_DIR}/stb_vorbis.c PROPERTIES COMPILE_OPTIONS "/wd4244;/wd4245;/wd4456;/wd4457;/wd4701")
else()
    set_source_files_properties(${stb_SOURCE_DIR}/stb_vorbis.c PROPERTIES COMPILE_OPTIONS "-w")
endif()

add_library(zl8_qrcodegen STATIC ${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp ${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.hpp)
target_include_directories(zl8_qrcodegen SYSTEM PUBLIC ${qrcodegen_SOURCE_DIR}/cpp)
target_compile_features(zl8_qrcodegen PUBLIC cxx_std_11)

# Lettura degli spartiti: pugixml (XML) e miniz (.mxl compressi).
add_library(zl8_scorexml STATIC ${pugixml_SOURCE_DIR}/src/pugixml.cpp ${miniz_SOURCE_DIR}/miniz.c)
target_include_directories(zl8_scorexml SYSTEM PUBLIC ${pugixml_SOURCE_DIR}/src ${miniz_SOURCE_DIR})
target_compile_definitions(zl8_scorexml PUBLIC MINIZ_NO_ARCHIVE_WRITING_APIS MINIZ_NO_TIME MINIZ_NO_STDIO)
if(MSVC)
    target_compile_definitions(zl8_scorexml PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(zl8_scorexml PRIVATE /W0)
else()
    target_compile_options(zl8_scorexml PRIVATE -w)
endif()

# Pagine web (controllo remoto e direttore): ogni file HTML diventa un array di
# byte in un file generato (nessun limite di lunghezza delle stringhe di MSVC).
# Modificare una pagina riconfigura CMake da solo.
function(zl8_embed_page html func out)
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${html})
    file(READ ${html} _hex HEX)
    string(LENGTH "${_hex}" _hexlen)
    math(EXPR ZL8_PAGE_BYTES "${_hexlen} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," ZL8_PAGE_ARRAY "${_hex}")
    string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){24})" "\\1\n" ZL8_PAGE_ARRAY "${ZL8_PAGE_ARRAY}")
    set(ZL8_PAGE_FUNC ${func})
    get_filename_component(ZL8_PAGE_NAME ${html} NAME)
    file(CONFIGURE OUTPUT ${out} @ONLY CONTENT
"// Generato da CMakeLists.txt a partire da web/@ZL8_PAGE_NAME@: non modificare.
#include <string_view>
namespace zl8 {
namespace {
const unsigned char kPage[] = {
@ZL8_PAGE_ARRAY@
0};
} // namespace
std::string_view @ZL8_PAGE_FUNC@() { return {reinterpret_cast<const char*>(kPage), @ZL8_PAGE_BYTES@}; }
} // namespace zl8
")
endfunction()
zl8_embed_page(${CMAKE_CURRENT_SOURCE_DIR}/web/remote.html remotePageHtml ${CMAKE_CURRENT_BINARY_DIR}/zl8_remote_page.cpp)
zl8_embed_page(${CMAKE_CURRENT_SOURCE_DIR}/web/direttore.html conductorPageHtml ${CMAKE_CURRENT_BINARY_DIR}/zl8_conductor_page.cpp)

# --- Opzioni comuni di compilazione ------------------------------------------
add_library(zl8_options INTERFACE)
target_include_directories(zl8_options INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(MSVC)
    target_compile_options(zl8_options INTERFACE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_definitions(zl8_options INTERFACE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
    target_compile_options(zl8_options INTERFACE -Wall -Wextra -Wpedantic)
endif()

# --- Nucleo indipendente dalla GUI (motore, DSP, modello, hardware) ----------
add_library(zl8_core STATIC
    src/MixerModel.cpp
    src/AudioEngine.cpp
    src/MixerCatalog.cpp
    src/DSPProcessor.cpp
    src/EffectsProcessor.cpp
    src/RecordingEngine.cpp
    src/ZoomL8Device.cpp
    src/RemoteServer.cpp
    src/ScoreFollower.cpp
    src/Tuner.cpp
    src/SdCard.cpp
    web/remote.html
    web/direttore.html
    ${CMAKE_CURRENT_BINARY_DIR}/zl8_remote_page.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/zl8_conductor_page.cpp)
target_include_directories(zl8_core SYSTEM PRIVATE ${httplib_SOURCE_DIR})
target_link_libraries(zl8_core PUBLIC zl8_options nlohmann_json::nlohmann_json
                               PRIVATE zl8_rtaudio zl8_kissfft zl8_audiofile zl8_scorexml Threads::Threads)
if(WIN32)
    target_link_libraries(zl8_core PRIVATE ws2_32 iphlpapi)
endif()
target_compile_definitions(zl8_core PUBLIC
    ZL8_VERSION_STRING="${PROJECT_VERSION}")

# --- Applicazione -------------------------------------------------------------
add_executable(ZoomL8Advanced
    src/main.cpp
    src/MainWindow.cpp
    src/CustomWidgets.cpp
    src/SecondScreen.cpp
    ui/ZoomL8Panels.fl
    ui/ZoomL8Panels.cxx
    ui/ZoomL8Panels.h)
target_link_libraries(ZoomL8Advanced PRIVATE zl8_core zl8_qrcodegen fltk::fltk)
# Grafica GPU: serve la libreria OpenGL di FLTK (fltk::gl). Le FLTK esterne
# compilate senza OpenGL non l'hanno: in quel caso solo grafica CPU.
if(ZL8_GPU AND TARGET fltk::gl)
    target_link_libraries(ZoomL8Advanced PRIVATE fltk::gl)
    target_compile_definitions(ZoomL8Advanced PRIVATE ZL8_HAVE_GPU=1)
    message(STATUS "Grafica GPU (OpenGL) attiva per il secondo monitor")
elseif(ZL8_GPU AND ZL8_FLTK_DIR)
    message(WARNING "La FLTK usata non ha OpenGL (fltk::gl): il secondo monitor userà solo la grafica CPU. "
                    "Ricompila FLTK con FLTK_BUILD_GL=ON per avere l'elaborazione grafica sulla GPU.")
endif()
target_include_directories(ZoomL8Advanced PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ui)
source_group("Interfaccia FLUID" FILES ui/ZoomL8Panels.fl ui/ZoomL8Panels.cxx ui/ZoomL8Panels.h)
# Parti statiche dell'interfaccia disegnate con FLUID: ZoomL8Panels.cxx/.h sono
# generati da ZoomL8Panels.fl e versionati (FLUID non serve per compilare).
# Con ZL8_FLUID_REGENERATE=ON e un eseguibile fluid disponibile, la build li
# rigenera quando il .fl cambia.
option(ZL8_FLUID_REGENERATE "Rigenera ui/ZoomL8Panels.cxx/.h da ui/ZoomL8Panels.fl con fluid" OFF)
if(ZL8_FLUID_REGENERATE)
    if(TARGET fltk::fluid)
        set(ZL8_FLUID_EXE fltk::fluid)
    else()
        find_program(ZL8_FLUID_EXE NAMES fluid fluid-cmd REQUIRED)
    endif()
    add_custom_command(
        OUTPUT ${CMAKE_CURRENT_SOURCE_DIR}/ui/ZoomL8Panels.cxx ${CMAKE_CURRENT_SOURCE_DIR}/ui/ZoomL8Panels.h
        COMMAND ${ZL8_FLUID_EXE} -c ZoomL8Panels.fl
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ui/ZoomL8Panels.fl
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/ui
        COMMENT "FLUID: rigenerazione di ui/ZoomL8Panels.cxx/.h")
endif()

# Windows: icona e versione nelle proprietà dell'eseguibile.
if(WIN32)
    set(ZL8_ICON ${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/zoom-l8-advanced.ico)
    configure_file(packaging/windows/risorse.rc.in ${CMAKE_CURRENT_BINARY_DIR}/zl8_risorse.rc @ONLY)
    target_sources(ZoomL8Advanced PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/zl8_risorse.rc)
endif()

# Commit e branch compilati (verifica degli aggiornamenti da GitHub).
set(ZL8_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
# Subito alla configurazione (il file esiste prima della prima compilazione),
# poi a ogni compilazione con il target zl8_gitinfo.
execute_process(COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${ZL8_GENERATED_DIR}/zl8_gitinfo.h
                        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/GitInfo.cmake)
add_custom_target(zl8_gitinfo
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${ZL8_GENERATED_DIR}/zl8_gitinfo.h
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/GitInfo.cmake
    BYPRODUCTS ${ZL8_GENERATED_DIR}/zl8_gitinfo.h
    COMMENT "Commit dei sorgenti per la verifica degli aggiornamenti")
add_dependencies(ZoomL8Advanced zl8_gitinfo)
target_include_directories(ZoomL8Advanced PRIVATE ${ZL8_GENERATED_DIR})
if(ZL8_PACKAGE)
    target_compile_definitions(ZoomL8Advanced PRIVATE ZL8_PACKAGED=1 ZL8_SOURCE_DIR="" ZL8_BINARY_DIR=""
        ZL8_BUILD_CONFIG="" ZL8_CMAKE_COMMAND="")
    if(MSVC)  # programma a finestre con la normale main()
        target_link_options(ZoomL8Advanced PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    endif()
else()
    target_compile_definitions(ZoomL8Advanced PRIVATE ZL8_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        # Per ricompilarsi dopo un aggiornamento (SETTINGS > AGGIORNAMENTI).
        ZL8_BINARY_DIR="${CMAKE_BINARY_DIR}"
        ZL8_BUILD_CONFIG="$<CONFIG>"
        ZL8_CMAKE_COMMAND="${CMAKE_COMMAND}")
endif()

# Copia config/ e le cartelle dati accanto all'eseguibile.
add_custom_command(TARGET ZoomL8Advanced POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/config $<TARGET_FILE_DIR:ZoomL8Advanced>/config
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ZoomL8Advanced>/Profiles
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ZoomL8Advanced>/Setlists
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ZoomL8Advanced>/Recordings)

# --- Strumento diagnostico (verifica delle ipotesi sullo L-8) ---------------
add_executable(zl8_diag src/DiagTool.cpp)
target_link_libraries(zl8_diag PRIVATE zl8_core)

# --- Test ---------------------------------------------------------------------
if(ZL8_BUILD_TESTS)
    enable_testing()
    add_executable(zl8_tests tests/test_main.cpp tests/test_remote.cpp tests/test_update.cpp tests/test_effects.cpp tests/test_score.cpp tests/test_tuner.cpp tests/test_sdcard.cpp)
    target_link_libraries(zl8_tests PRIVATE zl8_core zl8_audiofile Threads::Threads)
    # Il test del controllo remoto usa il client HTTP di cpp-httplib.
    target_include_directories(zl8_tests SYSTEM PRIVATE ${httplib_SOURCE_DIR})
    if(WIN32)
        target_link_libraries(zl8_tests PRIVATE ws2_32)
    endif()
    target_compile_definitions(zl8_tests PRIVATE ZL8_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data"
        # Test della ricompilazione automatica: stesso CMake e generatore della build.
        ZL8_TEST_CMAKE="${CMAKE_COMMAND}"
        ZL8_TEST_GENERATOR="${CMAKE_GENERATOR}"
        ZL8_TEST_GENERATOR_PLATFORM="${CMAKE_GENERATOR_PLATFORM}")
    add_test(NAME core_tests COMMAND zl8_tests)
    add_test(NAME diag_demo
             COMMAND zl8_diag --demo --seconds 1 --latency 1 1
                     --report ${CMAKE_CURRENT_BINARY_DIR}/diag_demo_report.json)
    add_test(NAME app_check_demo COMMAND ZoomL8Advanced --demo --check)
    add_test(NAME app_reports_stray_argument COMMAND ZoomL8Advanced -iconic stray --demo --check)
    set_tests_properties(app_reports_stray_argument PROPERTIES PASS_REGULAR_EXPRESSION "sconosciuto ignorato: stray")
    add_test(NAME app_rejects_demo_and_hardware
             COMMAND ZoomL8Advanced --demo --hardware --check)
    set_tests_properties(app_rejects_demo_and_hardware PROPERTIES WILL_FAIL TRUE)
    # I test del programma non devono toccare la cartella globale dell'utente.
    set_tests_properties(app_check_demo app_reports_stray_argument app_rejects_demo_and_hardware
                         PROPERTIES ENVIRONMENT "ZL8_DATA_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_dati_utente")
    add_test(NAME default_config_valid
             COMMAND zl8_tests --check-config ${CMAKE_CURRENT_SOURCE_DIR}/config/default.json)
endif()

# Windows: percorsi e nomi di file in UTF-8 (std::filesystem, fopen, FLTK).
if(MSVC)
    foreach(t ZoomL8Advanced zl8_diag zl8_tests)
        if(TARGET ${t})
            target_sources(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/utf8.manifest)
        endif()
    endforeach()
endif()

# --- Soluzione di Visual Studio ordinata -------------------------------------
# Progetto di avvio = l'applicazione; librerie di terze parti e strumenti in
# cartelle separate (ALL_BUILD, ZERO_CHECK, RUN_TESTS vanno in CMakePredefinedTargets).
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ZoomL8Advanced)
foreach(t zl8_rtaudio zl8_kissfft zl8_audiofile zl8_scorexml zl8_qrcodegen fltk fltk_forms fltk_images fltk_jpeg fltk_png fltk_z uninstall)
    if(TARGET ${t})
        get_target_property(_aliased ${t} ALIASED_TARGET)
        get_target_property(_imported ${t} IMPORTED)
        if(NOT _aliased AND NOT _imported)
            set_target_properties(${t} PROPERTIES FOLDER "Dipendenze")
        endif()
    endif()
endforeach()
foreach(t zl8_gitinfo zl8_diag zl8_tests)
    if(TARGET ${t})
        set_target_properties(${t} PROPERTIES FOLDER "Strumenti")
    endif()
endforeach()

# --- Installazione (Linux) ---------------------------------------------------
# cmake --install <build> --component ZoomL8Advanced [--prefix ~/.local | /usr/local]
# (il componente evita di installare anche header e librerie di FLTK scaricata;
# vedi packaging/linux/install.sh)
#   bin/ZoomL8Advanced, bin/zl8_diag
#   share/zoom-l8-advanced/config/default.json (copiato nei dati utente)
#   share/applications/zoom-l8-advanced.desktop (menu delle applicazioni)
# I dati dell'utente (user.json, Profiles, Setlists, Recordings) stanno in
# ~/.local/share/ZoomL8Advanced (Windows: %APPDATA%\ZoomL8Advanced, vedi globalDataDir).
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(TARGETS ZoomL8Advanced zl8_diag RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT ZoomL8Advanced)
    install(FILES config/default.json DESTINATION ${CMAKE_INSTALL_DATADIR}/zoom-l8-advanced/config
            COMPONENT ZoomL8Advanced)
    # Exec con percorso completo (funziona anche se ~/.local/bin non è nel PATH),
    # calcolato all'installazione: vale anche con cmake --install --prefix.
    install(CODE "
        set(CMAKE_INSTALL_FULL_BINDIR \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}\")
        configure_file(\"${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/zoom-l8-advanced.desktop.in\"
                       \"${CMAKE_CURRENT_BINARY_DIR}/zoom-l8-advanced.desktop\" @ONLY)"
        COMPONENT ZoomL8Advanced)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/zoom-l8-advanced.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
            COMPONENT ZoomL8Advanced)
    install(FILES packaging/linux/zoom-l8-advanced.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
            COMPONENT ZoomL8Advanced)
endif()

# --- Installazione (Windows) -------------------------------------------------
# cmake --install <build> --config Release --component ZoomL8Advanced --prefix <cartella>
# Contenuto dell'installer (packaging/windows/ZoomL8Advanced.iss).
if(WIN32)
    install(TARGETS ZoomL8Advanced zl8_diag RUNTIME DESTINATION . COMPONENT ZoomL8Advanced)
    install(FILES config/default.json DESTINATION config COMPONENT ZoomL8Advanced)
endif()
