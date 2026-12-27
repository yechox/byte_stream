#include "byte_stream/byte_stream_utils.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

namespace {

using namespace byte_stream;
using errc = byte_stream_errc;

void check_escapes(const std::vector<uint8_t>& bytes) {
    using utils = byte_stream_utils;
    static const std::array<utils::byte_escape_rule, 2> rules{{
        {0xc0, {0xdb, 0xdc}}, {0xdb, {0xdb, 0xdd}}
    }};
    try {
        (void)utils::unescape_bytes(bytes, rules);
    }
    catch (const byte_stream_error& error) {
        if (error.code() != errc::invalid_size) std::abort();
    }
    if (utils::unescape_bytes(utils::escape_bytes(bytes, rules), rules) != bytes)
        std::abort();
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0 || size > 4096) return 0;
    stream input(data, size);
    // The control byte also gives rollback checks a nonzero starting position.
    const auto mode = input.get<uint8_t>();
    if (mode % 4 == 3) {
        check_escapes(input.buffer());
        return 0;
    }

    input.set_endian(mode & 4 ? endian::big : endian::little);
    stream encoded(input.get_endian());
    using elements = std::vector<std::pair<uint16_t, bool>>;
    elements target{{42, true}};
    try {
        switch (mode % 4) {
        case 0: {
            const uint32_t width = 1 + ((mode >> 3) % 8);
            encoded.set(input.get<int64_t>(width), width);
            break;
        }
        case 1:
            encoded.set_compact(input.get_compact<int64_t>());
            break;
        case 2:
            input.get_to_with_size_atomic(target, 256);
            if (target.size() > 256) std::abort();
            encoded.set_with_size(target);
            break;
        }
    }
    catch (const byte_stream_error& error) {
        if (input.position() != 1 || target.size() != 1 ||
            target.front() != elements::value_type{42, true}) std::abort();
        const auto code = error.code();
        if (code == errc::insufficient_data) return 0;
        if (mode % 4 == 2 && (code == errc::invalid_value || code == errc::count_out_of_range))
            return 0;
        if (mode % 4 != 0 && (code == errc::invalid_size || code == errc::non_canonical_encoding))
            return 0;
        std::abort();
    }

    // Only the consumed prefix belongs to this value. Trailing bytes are legal.
    if (input.position() > size || input.position() != 1 + encoded.size() ||
        !std::equal(encoded.begin(), encoded.end(), data + 1)) std::abort();
    return 0;
}
