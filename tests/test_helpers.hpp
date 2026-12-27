#pragma once

#include "byte_stream/byte_stream.hpp"

#include <gtest/gtest.h>
#include <list>
#include <string>

namespace sample {

enum class kind : uint16_t {
    alpha = 0x12,
    beta = 0x1234
};

struct packet {
    uint8_t id{};
    uint32_t device_id{};
    kind type{};
    std::list<uint16_t> values;

    friend void swap(packet& lhs, packet& rhs) noexcept {
        using std::swap;
        swap(lhs.id, rhs.id);
        swap(lhs.device_id, rhs.device_id);
        swap(lhs.type, rhs.type);
        lhs.values.swap(rhs.values);
    }
};

inline bool operator==(const packet& lhs, const packet& rhs) {
    return lhs.id == rhs.id &&
        lhs.device_id == rhs.device_id &&
        lhs.type == rhs.type &&
        lhs.values == rhs.values;
}

inline void to_byte_stream(byte_stream::stream& stream, const packet& value) {
    stream.set(value.id);
    stream.set(value.device_id, 3);
    stream.set(value.type, 1);
    stream.set(static_cast<uint8_t>(value.values.size()));
    stream.set(value.values);
}

inline void from_byte_stream(const byte_stream::stream& stream, packet& value) {
    value.id = stream.get<uint8_t>();
    value.device_id = stream.get<uint32_t>(3);
    value.type = stream.get<sample::kind>(1);

    const auto count = stream.get<uint8_t>();
    stream.get_to(value.values, count);
}

} // namespace sample

template <typename Fn>
void expect_byte_stream_error(Fn&& fn, byte_stream::byte_stream_errc expected_code) {
    try {
        fn();
        FAIL() << "expected byte_stream::byte_stream_error";
    }
    catch (const byte_stream::byte_stream_error& err) {
        EXPECT_EQ(err.code(), expected_code);
        EXPECT_NE(std::string(err.what()).find("byte_stream:"), std::string::npos);
    }
}
