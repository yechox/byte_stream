add_executable(byte_stream_basic basic.cpp)
target_link_libraries(byte_stream_basic PRIVATE byte_stream::byte_stream)
byte_stream_configure_development_target(byte_stream_basic)

add_executable(byte_stream_custom_protocol custom_protocol.cpp)
target_link_libraries(byte_stream_custom_protocol PRIVATE byte_stream::byte_stream)
byte_stream_configure_development_target(byte_stream_custom_protocol)

add_executable(byte_stream_macro_generated macro_generated.cpp)
target_link_libraries(byte_stream_macro_generated PRIVATE byte_stream::byte_stream)
byte_stream_configure_development_target(byte_stream_macro_generated)

add_executable(byte_stream_fixed_buffer fixed_buffer.cpp)
target_link_libraries(byte_stream_fixed_buffer PRIVATE byte_stream::byte_stream)
byte_stream_configure_development_target(byte_stream_fixed_buffer)

add_executable(byte_stream_packed_record packed_record.cpp)
target_link_libraries(byte_stream_packed_record PRIVATE byte_stream::byte_stream)
byte_stream_configure_development_target(byte_stream_packed_record)

foreach(example atomic_read escape_bytes)
    add_executable(byte_stream_${example} ${example}.cpp)
    target_link_libraries(byte_stream_${example} PRIVATE byte_stream::byte_stream)
    byte_stream_configure_development_target(byte_stream_${example})
endforeach()

if(BYTE_STREAM_BUILD_TESTS)
    add_test(NAME example_basic COMMAND ${CMAKE_COMMAND}
        -DPROGRAM=$<TARGET_FILE:byte_stream_basic> -P ${CMAKE_CURRENT_SOURCE_DIR}/check_basic.cmake)
    foreach(example custom_protocol macro_generated fixed_buffer packed_record atomic_read escape_bytes)
        add_test(NAME example_${example} COMMAND byte_stream_${example})
    endforeach()
endif()
