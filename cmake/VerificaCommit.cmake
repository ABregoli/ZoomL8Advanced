# Controlla che la libreria appena scaricata sia al commit previsto.
# Uso (nella cartella dei sorgenti della libreria): cmake -DATTESO=<sha> -P VerificaCommit.cmake
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
                OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rc)
if(NOT rc EQUAL 0 OR NOT commit STREQUAL ATTESO)
    message(FATAL_ERROR "Libreria scaricata diversa da quella verificata: commit '${commit}', atteso '${ATTESO}'. "
                        "Compilazione interrotta per sicurezza.")
endif()
