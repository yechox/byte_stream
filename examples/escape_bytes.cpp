#include "byte_stream/byte_stream_utils.hpp"

#include <array>
#include <cstdint>
#include <vector>

int main() {
    using utils = byte_stream::byte_stream_utils;
    const std::array<utils::byte_escape_rule, 2> rules{ {
        { 0xC0, { 0xDB, 0xDC } },
        { 0xDB, { 0xDB, 0xDD } },
    } };
    const std::vector<std::uint8_t> data{0x01, 0xC0, 0x02, 0xDB, 0x03};
    const auto encoded = utils::escape_bytes(data, rules);
    const std::vector<std::uint8_t> expected{0x01, 0xDB, 0xDC, 0x02, 0xDB, 0xDD, 0x03};
    return encoded == expected && utils::unescape_bytes(encoded, rules) == data ? 0 : 1;
}
