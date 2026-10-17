#include "byte_stream/byte_stream.hpp"
#include <cstdint>

#pragma pack(push, 1)
struct SampleRecord {
    uint8_t tag{};
    uint32_t sequence{};
    float reading{};
    uint8_t bytes[32]{};
};
#pragma pack(pop)

// The same macros work for both packed and naturally aligned scalar fields.
BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE(SampleRecord, tag, sequence, reading, bytes)

int main() {
    alignas(8) SampleRecord input{};
    input.tag = 1;
    input.sequence = 0x12345678;
    input.reading = 3;
    input.bytes[0] = 42;

    byte_stream::stream encoded;
    encoded.set(input);
    const auto output = encoded.get<SampleRecord>();

    // Handwritten codecs use value-based scalar writes and assignment-based reads.
    byte_stream::stream scalar;
    scalar.set(input.sequence);
    input.sequence = scalar.get<uint32_t>();
    return encoded.size() == 41 && output.sequence == input.sequence &&
        output.reading == 3 && output.bytes[0] == 42 ? 0 : 1;
}
