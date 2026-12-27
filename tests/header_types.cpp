#include "byte_stream/byte_stream_types.hpp"

#include <string_view>

static_assert(byte_stream::endian::little != byte_stream::endian::big);

int main() {
    using namespace byte_stream;
    return std::string_view(to_string(byte_stream_errc::invalid_size)) == "invalid_size" ? 0 : 1;
}
