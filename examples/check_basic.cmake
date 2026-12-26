execute_process(COMMAND "${PROGRAM}" RESULT_VARIABLE status OUTPUT_VARIABLE actual
    OUTPUT_STRIP_TRAILING_WHITESPACE)
set(expected "encoded: 01 34 12 c3 b2 a1\nversion=0x1 sequence=0x1234 device_id=0xa1b2c3")
if(NOT status STREQUAL "0" OR NOT actual STREQUAL expected)
    message(FATAL_ERROR "Unexpected basic output (exit ${status}): ${actual}")
endif()
