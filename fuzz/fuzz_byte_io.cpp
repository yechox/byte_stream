#include "byte_stream/byte_io.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using namespace byte_stream;
    using errc = byte_stream_errc;
    if (size == 0 || size > 4096) return 0;
    const auto mode = data[0];
    const auto order = mode & 1 ? endian::big : endian::little;
    byte_reader reader(data, size, order);
    if (!reader.seek(1)) std::abort();

    const size_t count = mode >> 2;
    byte_view view(data, 1);
    const auto status = reader.read_view(count, view);
    if (count > size - 1) {
        if (status != errc::insufficient_data || reader.position() != 1 ||
            view.data() != data || view.size() != 1) std::abort();
    }
    else if (status != errc::ok || reader.position() != count + 1 ||
             view.data() != data + 1 || view.size() != count) std::abort();

    if (!reader.seek(1)) std::abort();
    const bool compact = (mode & 2) != 0;
    const uint32_t width = (mode >> 2) % 10;
    int64_t value = 42;
    const auto result = compact ? reader.read_compact(value) : reader.read(value, width);
    if (!compact) {
        const auto expected = width == 0 || width > 8 ? errc::invalid_size :
            width > size - 1 ? errc::insufficient_data : errc::ok;
        if (result != expected) std::abort();
    }
    if (result != errc::ok) {
        if (value != 42 || reader.position() != 1) std::abort();
        return 0;
    }
    if (reader.position() <= 1 || reader.position() > size) std::abort();
    const size_t consumed = reader.position() - 1;

    // Exercise exact fit and one byte short for every successfully decoded value.
    if (consumed > 10) std::abort();
    for (size_t capacity : {consumed - 1, consumed}) {
        std::array<uint8_t, 11> storage{};
        storage.fill(0xa5);
        const auto before = storage;
        byte_writer writer(storage.data(), capacity + 1, order);
        if (writer.write<uint8_t>(0xa5) != errc::ok) std::abort();
        const auto written = compact ? writer.write_compact(value) : writer.write(value, width);
        if (capacity < consumed) {
            if (written != errc::insufficient_space || writer.position() != 1 ||
                writer.size() != 1 || storage != before) std::abort();
        }
        else if (written != errc::ok || writer.position() != 1 + consumed ||
                 writer.size() != 1 + consumed || storage[0] != 0xa5 ||
                 !std::equal(data + 1, data + 1 + consumed, storage.begin() + 1)) std::abort();
    }
    return 0;
}
