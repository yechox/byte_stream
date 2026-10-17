#include "benchmark_support.hpp"
#include "byte_stream/byte_stream.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace bench {
namespace {
template <size_t N>
struct aligned_record {
    uint8_t tag{};
    uint32_t sequence{};
    float reading{};
    uint8_t bytes[N]{};
    uint64_t checksum(size_t i) const { return uint64_t{sequence} + static_cast<uint64_t>(reading) + tag + bytes[i % N]; }
    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE(aligned_record, tag, sequence, reading, bytes)
};
#pragma pack(push, 1)
template <size_t N>
struct packed_record {
    uint8_t tag{};
    uint32_t sequence{};
    float reading{};
    uint8_t bytes[N]{};
    uint64_t checksum(size_t i) const { return uint64_t{sequence} + static_cast<uint64_t>(reading) + tag + bytes[i % N]; }
    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE(packed_record, tag, sequence, reading, bytes)
};
struct packed_words {
    uint8_t tag{};
    uint32_t words[32]{};
    uint64_t checksum(size_t i) const { return uint64_t{tag} + words[i % 32]; }
    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE(packed_words, tag, words)
};
#pragma pack(pop)

template <typename T>
void measure_records(const std::string& name, const std::vector<T>& records,
    size_t wire_size, byte_stream::endian order) {
    byte_stream::stream s(order);
    s.reserve(records.size() * wire_size);
    const auto write = measure([&] {
        s.clear();
        for (const auto& record : records) s.set(record);
        return static_cast<uint64_t>(s.size()) + s[s.size() - 1];
    });
    print_rate(name + " write", records.size(), write);
    T decoded{};
    const auto read = measure([&] {
        s.reset_position();
        uint64_t checksum = 0;
        for (size_t i = 0; i < records.size(); ++i) {
            s.get_to(decoded);
            checksum += decoded.checksum(i);
        }
        return checksum + s.position();
    });
    print_rate(name + " read", records.size(), read);
}

template <size_t N>
void measure_sample_records() {
    constexpr size_t count = 50'000;
    std::vector<aligned_record<N>> aligned(count);
    std::vector<packed_record<N>> packed(count);
    for (size_t i = 0; i < count; ++i) {
        aligned[i].tag = packed[i].tag = static_cast<uint8_t>(i);
        aligned[i].sequence = packed[i].sequence = static_cast<uint32_t>(i);
        aligned[i].reading = packed[i].reading = 1.5f;
        for (size_t j = 0; j < N; ++j)
            aligned[i].bytes[j] = packed[i].bytes[j] = static_cast<uint8_t>(i + j);
    }
    for (auto order : {byte_stream::endian::little, byte_stream::endian::big}) {
        const std::string suffix = std::to_string(N) + (order == byte_stream::endian::little ? " LE" : " BE");
        measure_records("aligned sample " + suffix, aligned, 9 + N, order);
        measure_records("packed sample " + suffix, packed, 9 + N, order);
    }
}
} // namespace

void benchmark_packed_records() {
    measure_sample_records<32>();
    measure_sample_records<1024>();
    std::vector<packed_words> records(50'000);
    for (size_t i = 0; i < records.size(); ++i) {
        records[i].tag = static_cast<uint8_t>(i);
        for (size_t j = 0; j < 32; ++j) records[i].words[j] = static_cast<uint32_t>(i + j);
    }
    measure_records("packed u32 array LE", records, 129, byte_stream::endian::little);
    measure_records("packed u32 array BE", records, 129, byte_stream::endian::big);
}
} // namespace bench
