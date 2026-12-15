# Genera zl8_gitinfo.h con commit e branch dei sorgenti (per la verifica degli
# aggiornamenti). Eseguito a ogni compilazione; il file cambia solo se cambia
# il contenuto, quindi non provoca ricompilazioni inutili.
# Uso: cmake -DSRC=<sorgenti> -DOUT=<file .h> -P GitInfo.cmake
set(sha "")
set(branch "")
set(dirty 0)
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${SRC}/.git")
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SRC}" rev-parse HEAD
                    OUTPUT_VARIABLE sha OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SRC}" rev-parse --abbrev-ref HEAD
                    OUTPUT_VARIABLE branch OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SRC}" status --porcelain --untracked-files=no
                    OUTPUT_VARIABLE changes OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT "${changes}" STREQUAL "")
        set(dirty 1)
    endif()
endif()
set(content "// Generato da cmake/GitInfo.cmake: non modificare.
#pragma once
#define ZL8_GIT_COMMIT \"${sha}\"
#define ZL8_GIT_BRANCH \"${branch}\"
#define ZL8_GIT_DIRTY ${dirty}
")
set(old "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" old)
endif()
if(NOT "${old}" STREQUAL "${content}")
    file(WRITE "${OUT}" "${content}")
endif()
