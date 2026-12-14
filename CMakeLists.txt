# ZOOM L-8 ADVANCED - Professional Live Audio System
# Fase 1: struttura, C++20, FLTK, configurazione multipiattaforma.
cmake_minimum_required(VERSION 3.24)

project(ZoomL8Advanced
    VERSION 0.1.0
    DESCRIPTION "Sistema audio live per Zoom LiveTrak L-8"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ZL8_BUILD_TESTS "Compila i test funzionali" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# --- FLTK 1.4 (GUI) -----------------------------------------------------------
# Scaricato e compilato insieme al progetto: stessa versione su Windows e Linux.
set(FLTK_BUILD_TEST          OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_EXAMPLES      OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FLUID         OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FLTK_OPTIONS  OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_GL            OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_SHARED_LIBS   OFF CACHE BOOL "" FORCE)
FetchContent_Declare(fltk
    GIT_REPOSITORY https://github.com/fltk/fltk.git
    GIT_TAG        release-1.4.5
    GIT_SHALLOW    TRUE)

# --- nlohmann/json (configurazioni, profili, scene, scalette) ----------------
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    FIND_PACKAGE_ARGS 3.11 CONFIG)

FetchContent_MakeAvailable(fltk nlohmann_json)

# Le dipendenze delle fasi successive (RtAudio, KissFFT, libsndfile) vengono
# aggiunte qui solo nella fase che le usa: vedi docs/PIANO_DI_LAVORO.md.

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
    src/DSPProcessor.cpp
    src/RecordingEngine.cpp
    src/ZoomL8Device.cpp)
target_link_libraries(zl8_core PUBLIC zl8_options nlohmann_json::nlohmann_json)
target_compile_definitions(zl8_core PUBLIC
    ZL8_VERSION_STRING="${PROJECT_VERSION}")

# --- Applicazione -------------------------------------------------------------
add_executable(ZoomL8Advanced
    src/main.cpp
    src/MainWindow.cpp
    src/CustomWidgets.cpp)
target_link_libraries(ZoomL8Advanced PRIVATE zl8_core fltk::fltk)

# Copia config/ e le cartelle dati accanto all'eseguibile.
add_custom_command(TARGET ZoomL8Advanced POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/config $<TARGET_FILE_DIR:ZoomL8Advanced>/config
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ZoomL8Advanced>/Profiles
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ZoomL8Advanced>/Setlists
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:ZoomL8Advanced>/Recordings)

# --- Test ---------------------------------------------------------------------
if(ZL8_BUILD_TESTS)
    enable_testing()
    add_executable(zl8_tests tests/test_main.cpp)
    target_link_libraries(zl8_tests PRIVATE zl8_core)
    add_test(NAME core_tests COMMAND zl8_tests)
    add_test(NAME default_config_valid
             COMMAND zl8_tests --check-config ${CMAKE_CURRENT_SOURCE_DIR}/config/default.json)
endif()
