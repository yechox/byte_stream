#include "byte_stream/byte_stream.hpp"
#include <gtest/gtest.h>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace packed_sample {
#pragma pack(push, 1)
struct SampleRecord {
    uint8_t tag{};
    uint32_t sequence{};
    float reading{};
    uint8_t bytes[32]{};
};

enum class Kind : uint16_t { data = 0x1234 };
struct Fields {
    uint8_t tag{};
    uint32_t number{};
    int32_t negative{};
    Kind kind{};
    bool enabled{};
    float fraction{};
    double precise{};
    uint16_t words[3]{};
    uint32_t matrix[2][2]{};
    Kind kinds[2]{};
    bool flags[2]{};
    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE(Fields, tag, (number, 3), (negative, 3), kind,
        enabled, fraction, precise, (words, 2), matrix, kinds, flags)
};
struct Manual {
    uint8_t tag{};
    uint32_t sequence{};
    float reading{};
    uint8_t bytes[32]{};
};
struct Outer {
    uint8_t prefix{};
    SampleRecord payload{};
};
#pragma pack(pop)

BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE(SampleRecord, tag, sequence, reading, bytes)
BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(Outer, prefix, payload)
BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE_ONLY_DESERIALIZE(Outer, prefix, payload)

void to_byte_stream(byte_stream::stream& s, const Manual& p) {
    s.set(p.tag);
    s.set(p.sequence);
    s.set(p.reading);
    s.set(p.bytes);
}
void from_byte_stream(const byte_stream::stream& s, Manual& p) {
    p.tag = s.get<uint8_t>();
    p.sequence = s.get<uint32_t>();
    p.reading = s.get<float>();
    s.get_to(p.bytes);
}

template <typename T, typename = void>
struct has_get_to : std::false_type {};
template <typename T>
struct has_get_to<T, std::void_t<decltype(std::declval<const byte_stream::stream&>().get_to(
    std::declval<T&>()))>> : std::true_type {};
template <typename T, typename = void>
struct has_get_to_atomic : std::false_type {};
template <typename T>
struct has_get_to_atomic<T, std::void_t<decltype(std::declval<const byte_stream::stream&>().get_to_atomic(
    std::declval<T&>()))>> : std::true_type {};
static_assert(!has_get_to<uint32_t>::value && !has_get_to<bool>::value &&
    !has_get_to<float>::value && !has_get_to<Kind>::value);
static_assert(!has_get_to_atomic<uint16_t>::value);
static_assert(has_get_to<SampleRecord>::value && has_get_to<uint8_t[32]>::value);
static_assert(sizeof(SampleRecord) == 41 && alignof(SampleRecord) == 1);

// Placement construction deliberately exercises every offset, independent of stack layout.
template <typename T, typename Fn>
void at_each_offset(Fn fn) {
    for (size_t offset = 0; offset < 8; ++offset) {
        alignas(8) unsigned char storage[sizeof(T) + 8]{};
        T* value = new (storage + offset) T{};
        fn(*value);
        value->~T();
    }
}

template <typename T>
void check_record() {
    for (auto order : {byte_stream::endian::little, byte_stream::endian::big}) {
        at_each_offset<T>([&](T& p) {
            p.tag = 0x42;
            p.sequence = 0x12345678;
            p.reading = 3;
            for (size_t i = 0; i < 32; ++i) p.bytes[i] = static_cast<uint8_t>(i);
            byte_stream::stream encoded(order);
            encoded.set(p);
            ASSERT_EQ(encoded.size(), 41U);
            const std::vector<uint8_t> header = order == byte_stream::endian::little
                ? std::vector<uint8_t>{0x42, 0x78, 0x56, 0x34, 0x12, 0, 0, 0x40, 0x40}
                : std::vector<uint8_t>{0x42, 0x12, 0x34, 0x56, 0x78, 0x40, 0x40, 0, 0};
            for (size_t i = 0; i < header.size(); ++i) EXPECT_EQ(encoded[i], header[i]);
            at_each_offset<T>([&](T& decoded) {
                encoded.reset_position();
                encoded.get_to(decoded);
                EXPECT_EQ(uint32_t{decoded.sequence}, 0x12345678U);
                EXPECT_EQ(float{decoded.reading}, 3U);
                EXPECT_EQ(decoded.tag, 0x42);
                for (size_t i = 0; i < 32; ++i) EXPECT_EQ(decoded.bytes[i], static_cast<uint8_t>(i));
                EXPECT_TRUE(encoded.eof());
            });
        });
    }
}

TEST(PackedStreamTest, MacroRecordAtEveryOffset) { check_record<SampleRecord>(); }
TEST(PackedStreamTest, HandwrittenRecordAtEveryOffset) { check_record<Manual>(); }

TEST(PackedStreamTest, IntrusiveScalarsAndArraysMatchFieldEncoding) {
    for (auto order : {byte_stream::endian::little, byte_stream::endian::big}) {
        at_each_offset<Fields>([&](Fields& p) {
            p.tag = 7; p.number = 0xABCDEF; p.negative = -123;
            p.kind = Kind::data; p.enabled = true; p.fraction = 1.25f; p.precise = -2.5;
            p.words[0] = 0x1234; p.words[1] = 0xABCD; p.words[2] = 0xFFFF;
            p.matrix[0][0] = 0x12345678; p.matrix[1][1] = 0x87654321;
            p.kinds[0] = Kind::data; p.kinds[1] = Kind::data;
            p.flags[0] = true;
            byte_stream::stream expected(order);
            expected.set(p.tag); expected.set(p.number, 3); expected.set(p.negative, 3);
            expected.set(p.kind); expected.set(p.enabled); expected.set(p.fraction); expected.set(p.precise);
            for (size_t i = 0; i < 2; ++i) expected.set(p.words[i]);
            for (size_t i = 0; i < 2; ++i)
                for (size_t j = 0; j < 2; ++j) expected.set(p.matrix[i][j]);
            for (size_t i = 0; i < 2; ++i) expected.set(p.kinds[i]);
            for (size_t i = 0; i < 2; ++i) expected.set(p.flags[i]);
            byte_stream::stream encoded(order); encoded.set(p);
            EXPECT_EQ(encoded.buffer(), expected.buffer());
            at_each_offset<Fields>([&](Fields& out) {
                out.words[2] = 42;
                encoded.reset_position(); encoded.get_to(out);
                EXPECT_EQ(uint32_t{out.number}, 0xABCDEFU);
                EXPECT_EQ(int32_t{out.negative}, -123);
                EXPECT_EQ(Kind{out.kind}, Kind::data);
                EXPECT_TRUE(out.enabled);
                EXPECT_FLOAT_EQ(float{out.fraction}, 1.25f);
                EXPECT_DOUBLE_EQ(double{out.precise}, -2.5);
                EXPECT_EQ(uint16_t{out.words[0]}, 0x1234);
                EXPECT_EQ(uint16_t{out.words[1]}, 0xABCD);
                EXPECT_EQ(uint16_t{out.words[2]}, 42);
                EXPECT_EQ(uint32_t{out.matrix[0][0]}, 0x12345678U);
                EXPECT_EQ(uint32_t{out.matrix[1][1]}, 0x87654321U);
                EXPECT_EQ(Kind{out.kinds[1]}, Kind::data);
                EXPECT_TRUE(out.flags[0]); EXPECT_FALSE(out.flags[1]);
                EXPECT_TRUE(encoded.eof());
            });
        });
    }
}

TEST(PackedStreamTest, NestedAndArrayOfPackedObjects) {
    alignas(8) Outer records[3]{};
    byte_stream::stream encoded;
    for (size_t i = 0; i < 3; ++i) {
        records[i].prefix = static_cast<uint8_t>(i);
        records[i].payload.sequence = static_cast<uint32_t>(i + 100);
    }
    encoded.set(records);
    Outer decoded[3]{};
    encoded.get_to(decoded);
    for (size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(decoded[i].prefix, i);
        EXPECT_EQ(uint32_t{decoded[i].payload.sequence}, i + 100);
    }
}

TEST(PackedStreamTest, AtomicAndCompactScalarApisUseValues) {
    at_each_offset<SampleRecord>([](SampleRecord& p) {
        p.sequence = 0x12345678;
        byte_stream::stream s;
        s = p.sequence;
        p.sequence = s.get<uint32_t>();
        EXPECT_EQ(uint32_t{p.sequence}, 0x12345678U);
        s.clear(); s.set_atomic(p.sequence);
        p.sequence = s.get_atomic<uint32_t>();
        EXPECT_EQ(uint32_t{p.sequence}, 0x12345678U);
        s.clear(); s.set_compact(p.sequence);
        p.sequence = s.get_compact<uint32_t>();
        EXPECT_EQ(uint32_t{p.sequence}, 0x12345678U);
        s.clear(); s.set<uint8_t>(0);
        EXPECT_THROW(p.sequence = s.get_atomic<uint32_t>(), byte_stream::byte_stream_error);
        EXPECT_EQ(uint32_t{p.sequence}, 0x12345678U);
        EXPECT_EQ(s.position(), 0U);
        EXPECT_THROW(s.set_atomic(p.sequence, 5), byte_stream::byte_stream_error);
        EXPECT_EQ(s.size(), 1U);
    });
}

TEST(PackedStreamTest, AllTruncatedRecordPrefixesFailAtomically) {
    SampleRecord source{}; source.sequence = 0x12345678;
    byte_stream::stream full; full.set(source);
    at_each_offset<SampleRecord>([&](SampleRecord& out) {
        for (size_t n = 0; n < full.size(); ++n) {
            byte_stream::stream short_input(full.data(), n);
            out.sequence = 42; out.bytes[0] = 99;
            EXPECT_THROW(short_input.get_to_atomic(out), byte_stream::byte_stream_error);
            EXPECT_EQ(uint32_t{out.sequence}, 42U);
            EXPECT_EQ(out.bytes[0], 99);
            EXPECT_EQ(short_input.position(), 0U);
        }
    });
}

TEST(PackedStreamTest, TruncatedScalarDoesNotAssignMember) {
    at_each_offset<SampleRecord>([](SampleRecord& out) {
        byte_stream::stream input(std::vector<uint8_t>{0x42, 1, 2});
        out.sequence = 99;
        EXPECT_THROW(input.get_to(out), byte_stream::byte_stream_error);
        EXPECT_EQ(out.tag, 0x42);
        EXPECT_EQ(uint32_t{out.sequence}, 99U);
        EXPECT_EQ(input.position(), 1U);
    });
}
} // namespace packed_sample

namespace packed_sample {
#pragma pack(push, 1)
struct BoundedWords {
    uint8_t count{};
    uint32_t words[2]{};
    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE_ONLY_SERIALIZE(BoundedWords, count, (words, value.count))
    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE_ONLY_DESERIALIZE(BoundedWords, count, (words, value.count))
};
struct Flag {
    uint8_t tag{};
    bool value{};
    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE(Flag, tag, value)
};
#pragma pack(pop)

TEST(PackedStreamTest, ArrayCountsAndTruncationPreserveBounds) {
    at_each_offset<BoundedWords>([](BoundedWords& p) {
        p.words[0] = 0x12345678; p.words[1] = 0xABCDEF01;
        byte_stream::stream s;
        s.set(p); // zero elements: only count is written
        EXPECT_EQ(s.size(), 1U);
        s.get_to(p);
        EXPECT_EQ(uint32_t{p.words[0]}, 0x12345678U);
        p.count = 3;
        EXPECT_THROW(s.set_atomic(p), byte_stream::byte_stream_error);
        EXPECT_EQ(s.size(), 1U);
        byte_stream::stream invalid(std::vector<uint8_t>{3});
        EXPECT_THROW(invalid.get_to(p), byte_stream::byte_stream_error);
        EXPECT_EQ(uint32_t{p.words[0]}, 0x12345678U);
        EXPECT_EQ(uint32_t{p.words[1]}, 0xABCDEF01U);
        // A bulk array validates the entire input before writing any element.
        byte_stream::stream short_input(std::vector<uint8_t>{2, 1, 2, 3, 4});
        EXPECT_THROW(short_input.get_to(p), byte_stream::byte_stream_error);
        EXPECT_EQ(short_input.position(), 1U);
        EXPECT_EQ(uint32_t{p.words[0]}, 0x12345678U);
        EXPECT_EQ(uint32_t{p.words[1]}, 0xABCDEF01U);
    });
}

TEST(PackedStreamTest, InvalidBooleanDoesNotOverwritePackedField) {
    at_each_offset<Flag>([](Flag& p) {
        p.value = true;
        byte_stream::stream s(std::vector<uint8_t>{42, 2});
        EXPECT_THROW(s.get_to(p), byte_stream::byte_stream_error);
        EXPECT_EQ(p.tag, 42);
        EXPECT_TRUE(p.value);
        EXPECT_EQ(s.position(), 1U);
    });
}
} // namespace packed_sample
