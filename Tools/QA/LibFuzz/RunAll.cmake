# Runs every LibFuzz driver (DRIVERS is a |-separated list), prints their
# output, and fails if any driver fails or crashes. Known findings print KNOWN
# and do not fail.
string(REPLACE "|" ";" drivers "${DRIVERS}")
set(failed "")
foreach(d IN LISTS drivers)
  execute_process(COMMAND "${d}" RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 50)
  message("${out}${err}")
  if(NOT rc EQUAL 0)
    list(APPEND failed "${d} (exit ${rc})")
  endif()
endforeach()
if(failed)
  message(FATAL_ERROR "qa_libfuzz: failing drivers: ${failed}")
endif()
message("qa_libfuzz: all drivers passed (KNOWN lines are filed findings)")
