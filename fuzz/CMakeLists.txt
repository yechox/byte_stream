if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR MSVC)
    message(FATAL_ERROR "BYTE_STREAM_BUILD_FUZZERS requires clang++ with libFuzzer")
endif()

foreach(target fuzz_stream fuzz_byte_io)
    add_executable(${target} ${target}.cpp)
    target_link_libraries(${target} PRIVATE byte_stream::byte_stream)
    byte_stream_configure_development_target(${target})
    target_compile_options(${target} PRIVATE -fsanitize=fuzzer,address,undefined
        -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    target_link_options(${target} PRIVATE -fsanitize=fuzzer,address,undefined)
endforeach()
