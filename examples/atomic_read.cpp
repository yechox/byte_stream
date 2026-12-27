#include "byte_stream/byte_stream.hpp"

#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    using namespace byte_stream;
    stream s(stream::from_hex("02 34 12"));
    std::vector<std::uint16_t> values{42};

    try {
        s.get_to_with_size_atomic(values, 1024);
    } catch (const byte_stream_error& e) {
        if (e.code() != byte_stream_errc::insufficient_data) {
            std::cerr << e.what() << '\n';
            return 1;
        }
        return s.position() == 0 && values == std::vector<std::uint16_t>{42} ? 0 : 2;
    }
    return 3;
}
