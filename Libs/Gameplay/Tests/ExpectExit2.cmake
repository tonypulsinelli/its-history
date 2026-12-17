# Runs EXE with ARGS (a ;-list) and passes only if it exits with code 2 and
# prints MATCH on stderr. Used for the sim run's argument checks (QA-LF-GPL).
execute_process(COMMAND ${EXE} ${ARGS} RESULT_VARIABLE rc ERROR_VARIABLE err OUTPUT_QUIET TIMEOUT 10)
if (NOT rc STREQUAL "2")
  message(FATAL_ERROR "expected exit 2, got '${rc}' for ${ARGS}: ${err}")
endif()
if (NOT err MATCHES "${MATCH}")
  message(FATAL_ERROR "stderr '${err}' doesn't match '${MATCH}'")
endif()
