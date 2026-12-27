#include "test_helpers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

TEST(ByteStreamTest, WritesAndReadsLittleEndianIntegers) {
    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set<uint16_t>(0x1234);
    stream.set<uint32_t>(0x00A1B2C3, 3);
    stream.set<uint64_t>(0x0001020304050607, 7);

    EXPECT_EQ(stream.to_hex(true), "34 12 c3 b2 a1 07 06 05 04 03 02 01");
    EXPECT_EQ(stream.size(), 12U);
    EXPECT_EQ(stream.position(), 0U);

    EXPECT_EQ(stream.get<uint16_t>(), 0x1234);
    EXPECT_EQ(stream.get<uint32_t>(3), 0x00A1B2C3);
    EXPECT_EQ(stream.get<uint64_t>(7), 0x0001020304050607);
    EXPECT_TRUE(stream.eof());
    EXPECT_EQ(stream.remaining(), 0U);

    stream.reset_position();
    EXPECT_EQ(stream.position(), 0U);
    EXPECT_FALSE(stream.seek(stream.size() + 1));
}

TEST(ByteStreamTest, UsesCanonicalLittleEndianByDefault) {
    byte_stream::stream stream;
    stream.set<uint16_t>(0x1234);
    stream.set<uint32_t>(0x00A1B2C3, 3);
    stream.set<float>(1.5f);

    EXPECT_EQ(stream.get_endian(), byte_stream::endian::little);
    EXPECT_EQ(stream.to_hex(true), "34 12 c3 b2 a1 00 00 c0 3f");
    EXPECT_EQ(stream.get<uint16_t>(), 0x1234);
    EXPECT_EQ(stream.get<uint32_t>(3), 0x00A1B2C3);
    EXPECT_FLOAT_EQ(stream.get<float>(), 1.5f);
}

TEST(ByteStreamTest, WritesAndReadsBigEndianFloatingPointValues) {
    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::big);
    stream.set<uint16_t>(0x1234);
    stream.set<uint32_t>(0x00A1B2C3, 3);
    stream.set<float>(1.5f, 4);

    EXPECT_EQ(stream.to_hex(true), "12 34 a1 b2 c3 3f c0 00 00");
    EXPECT_EQ(stream.get<uint16_t>(), 0x1234);
    EXPECT_EQ(stream.get<uint32_t>(3), 0x00A1B2C3);
    EXPECT_FLOAT_EQ(stream.get<float>(4), 1.5f);
}

TEST(ByteStreamTest, PreservesFloatingPointSpecialValues) {
    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::big);
    stream.set(std::numeric_limits<float>::quiet_NaN());
    stream.set(std::numeric_limits<float>::infinity());
    stream.set(-std::numeric_limits<double>::infinity());

    EXPECT_TRUE(std::isnan(stream.get<float>()));

    const auto positive_inf = stream.get<float>();
    EXPECT_TRUE(std::isinf(positive_inf));
    EXPECT_FALSE(std::signbit(positive_inf));

    const auto negative_inf = stream.get<double>();
    EXPECT_TRUE(std::isinf(negative_inf));
    EXPECT_TRUE(std::signbit(negative_inf));
}

TEST(ByteStreamTest, BulkScalarContainersRespectEndian) {
    const std::vector<uint16_t> words{ 0x1234, 0xABCD };
    const std::array<uint32_t, 2> dwords{ 0x01020304, 0xA1B2C3D4 };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::big);
    stream.set(words);
    stream.set(dwords);

    EXPECT_EQ(stream.to_hex(true), "12 34 ab cd 01 02 03 04 a1 b2 c3 d4");

    std::vector<uint16_t> decoded_words;
    std::array<uint32_t, 2> decoded_dwords{};
    stream.get_to(decoded_words, static_cast<uint32_t>(words.size()));
    stream.get_to(decoded_dwords);

    EXPECT_EQ(decoded_words, words);
    EXPECT_EQ(decoded_dwords, dwords);
}

TEST(ByteStreamTest, SignExtendsPartialSignedIntegers) {
    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set<int16_t>(-2, 1);
    stream.set<int32_t>(-32768, 2);

    EXPECT_EQ(stream.to_hex(true), "fe 00 80");
    EXPECT_EQ(stream.get<int16_t>(1), -2);
    EXPECT_EQ(stream.get<int32_t>(2), -32768);
}

TEST(ByteStreamTest, SupportsBooleansAndEnums) {
    byte_stream::stream stream;
    stream.set(true);
    stream.set(false);
    stream.set(sample::kind::alpha, 1);
    stream.set(sample::kind::beta);

    EXPECT_EQ(stream.to_hex(true), "01 00 12 34 12");
    EXPECT_TRUE(stream.get<bool>());
    EXPECT_FALSE(stream.get<bool>());
    EXPECT_EQ(stream.get<sample::kind>(1), sample::kind::alpha);
    EXPECT_EQ(stream.get<sample::kind>(), sample::kind::beta);
}

TEST(ByteStreamTest, SupportsFixedWidthIntegersAndStdByte) {
    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set<int8_t>(-1);
    stream.set<uint8_t>(0x80);
    stream.set(std::byte{ 0xAB });
    stream.set<int16_t>(-2);

    EXPECT_EQ(stream.to_hex(true), "ff 80 ab fe ff");
    EXPECT_EQ(stream.get<int8_t>(), -1);
    EXPECT_EQ(stream.get<uint8_t>(), 0x80);
    EXPECT_EQ(stream.get<std::byte>(), std::byte{ 0xAB });
    EXPECT_EQ(stream.get<int16_t>(), -2);
}

TEST(ByteStreamTest, SupportsCompactIntegersAndEnums) {
    byte_stream::stream stream;
    stream.set_compact<uint64_t>(0);
    stream.set_compact<uint64_t>(127);
    stream.set_compact<uint64_t>(128);
    stream.set_compact<uint64_t>(300);
    stream.set_compact<int32_t>(-1);
    stream.set_compact<int32_t>(-64);
    stream.set_compact<int32_t>(64);
    stream.set_compact(sample::kind::beta);

    EXPECT_EQ(stream.to_hex(true), "00 7f 80 01 ac 02 01 7f 80 01 b4 24");
    EXPECT_EQ(stream.get_compact<uint64_t>(), 0U);
    EXPECT_EQ(stream.get_compact<uint64_t>(), 127U);
    EXPECT_EQ(stream.get_compact<uint64_t>(), 128U);
    EXPECT_EQ(stream.get_compact<uint64_t>(), 300U);
    EXPECT_EQ(stream.get_compact<int32_t>(), -1);
    EXPECT_EQ(stream.get_compact<int32_t>(), -64);
    EXPECT_EQ(stream.get_compact<int32_t>(), 64);
    EXPECT_EQ(stream.get_compact<sample::kind>(), sample::kind::beta);
}

TEST(ByteStreamTest, WritesAndReadsContainerElements) {
    const std::vector<uint16_t> values{ 0x1111, 0x2222, 0x3333 };

    byte_stream::stream stream;
    stream.set(values, 2);

    std::vector<uint16_t> decoded;
    stream.get_to(decoded, 2);

    EXPECT_EQ(decoded, (std::vector<uint16_t>{ 0x1111, 0x2222 }));

    byte_stream::stream short_stream;
    expect_byte_stream_error([&] { short_stream.set(values, 4); },
        byte_stream::byte_stream_errc::container_too_small);
}

TEST(ByteStreamTest, HandlesEmptyContainersWithoutConsumingBytes) {
    const std::vector<uint8_t> bytes;
    const std::vector<uint16_t> words;
    const std::list<uint32_t> items;

    byte_stream::stream stream;
    stream.set(bytes);
    stream.set(words);
    stream.set(items);
    EXPECT_TRUE(stream.empty());

    std::vector<uint8_t> decoded_bytes{ 0xAA };
    std::vector<uint16_t> decoded_words{ 0x1234 };
    std::list<uint32_t> decoded_items{ 0xDEADBEEFu };

    stream.get_to(decoded_bytes, 0);
    stream.get_to(decoded_words, 0);
    stream.get_to(decoded_items, 0);

    EXPECT_TRUE(decoded_bytes.empty());
    EXPECT_TRUE(decoded_words.empty());
    EXPECT_TRUE(decoded_items.empty());
    EXPECT_EQ(stream.position(), 0U);
}

TEST(ByteStreamTest, WritesAndReadsCompactSizePrefixedContainers) {
    const std::vector<uint16_t> values{ 0x1234, 0x5678, 0x9ABC };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set_with_size(values);

    EXPECT_EQ(stream.to_hex(true), "03 34 12 78 56 bc 9a");

    std::vector<uint16_t> decoded;
    stream.get_to_with_size(decoded, 4);
    EXPECT_EQ(decoded, values);

    byte_stream::stream atomic_stream(stream.buffer());
    std::vector<uint16_t> atomic_decoded;
    atomic_stream.get_to_with_size_atomic(atomic_decoded, 4);
    EXPECT_EQ(atomic_decoded, values);

    byte_stream::stream limited(stream.buffer());
    limited.set_endian(byte_stream::endian::little);
    expect_byte_stream_error([&] { limited.get_to_with_size(decoded, 2); },
        byte_stream::byte_stream_errc::count_out_of_range);
}

TEST(ByteStreamTest, RejectsTruncatedLengthPrefixedScalarContainersBeforeResize) {
    byte_stream::stream stream(std::vector<uint8_t>{ 0x02, 0x34 });
    stream.set_endian(byte_stream::endian::little);

    const std::vector<uint16_t> original{ 0xABCD };
    std::vector<uint16_t> decoded = original;

    expect_byte_stream_error([&] { stream.get_to_with_size(decoded, 2); },
        byte_stream::byte_stream_errc::insufficient_data);

    EXPECT_EQ(decoded, original);
    EXPECT_EQ(stream.position(), 0U);
}

TEST(ByteStreamTest, WritesAndReadsRawByteContainers) {
    const std::vector<uint8_t> payload{ 0x00, 0xC0, 0xDB, 0xFF };
    const std::string text{ "wire" };

    byte_stream::stream stream;
    stream.set(payload);
    stream.set(text);

    EXPECT_EQ(stream.to_hex(true), "00 c0 db ff 77 69 72 65");

    std::vector<uint8_t> decoded_payload;
    std::string decoded_text;
    stream.get_to(decoded_payload, static_cast<uint32_t>(payload.size()));
    stream.get_to(decoded_text, static_cast<uint32_t>(text.size()));

    EXPECT_EQ(decoded_payload, payload);
    EXPECT_EQ(decoded_text, text);
}

TEST(ByteStreamTest, WritesAndReadsFixedArrays) {
    const std::array<uint16_t, 3> std_array{ 0x1111, 0x2222, 0x3333 };
    const uint8_t c_array[3]{ 0xAA, 0xBB, 0xCC };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(std_array);
    stream.set(c_array, 2);

    EXPECT_EQ(stream.to_hex(true), "11 11 22 22 33 33 aa bb");

    std::array<uint16_t, 3> decoded_std_array{};
    uint8_t decoded_c_array[3]{};
    stream.get_to(decoded_std_array);
    stream.get_to(decoded_c_array, 2);

    EXPECT_EQ(decoded_std_array, std_array);
    EXPECT_EQ(decoded_c_array[0], 0xAA);
    EXPECT_EQ(decoded_c_array[1], 0xBB);
    EXPECT_EQ(decoded_c_array[2], 0x00);

    expect_byte_stream_error([&] { stream.set(std_array, 4); },
        byte_stream::byte_stream_errc::count_out_of_range);
    expect_byte_stream_error([&] { stream.get_to(decoded_c_array, 4); },
        byte_stream::byte_stream_errc::count_out_of_range);
}

TEST(ByteStreamTest, WritesAndReadsOptionalValues) {
    const std::optional<uint16_t> present{ 0x1234 };
    const std::optional<uint16_t> absent;

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(present);
    stream.set(absent);

    EXPECT_EQ(stream.to_hex(true), "01 34 12 00");

    std::optional<uint16_t> decoded_present;
    std::optional<uint16_t> decoded_absent{ 0xFFFF };
    stream.get_to(decoded_present);
    stream.get_to(decoded_absent);

    ASSERT_TRUE(decoded_present.has_value());
    EXPECT_EQ(*decoded_present, 0x1234);
    EXPECT_FALSE(decoded_absent.has_value());
}

TEST(ByteStreamTest, WritesAndReadsSmartPointers) {
    auto unique_value = std::make_unique<uint16_t>(0x1234);
    auto shared_value = std::make_shared<uint32_t>(0x00A1B2C3);

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(unique_value);
    stream.set(shared_value, 3);

    EXPECT_EQ(stream.to_hex(true), "34 12 c3 b2 a1");

    std::unique_ptr<uint16_t> decoded_unique;
    std::shared_ptr<uint32_t> decoded_shared;
    stream.get_to(decoded_unique);
    stream.get_to(decoded_shared, 3);

    ASSERT_NE(decoded_unique, nullptr);
    ASSERT_NE(decoded_shared, nullptr);
    EXPECT_EQ(*decoded_unique, 0x1234);
    EXPECT_EQ(*decoded_shared, 0x00A1B2C3);

    const std::unique_ptr<uint16_t> null_unique;
    expect_byte_stream_error([&] { stream.set(null_unique); },
        byte_stream::byte_stream_errc::null_pointer);
}

TEST(ByteStreamTest, WritesAndReadsPairsAndTuples) {
    const std::pair<uint8_t, uint16_t> pair_value{ 0x12, 0x3456 };
    const std::tuple<uint8_t, uint16_t, std::byte> tuple_value{ 0x78, 0x9ABC, std::byte{ 0xDE } };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(pair_value);
    stream.set(tuple_value);

    EXPECT_EQ(stream.to_hex(true), "12 56 34 78 bc 9a de");

    std::pair<uint8_t, uint16_t> decoded_pair;
    std::tuple<uint8_t, uint16_t, std::byte> decoded_tuple;
    stream.get_to(decoded_pair);
    stream.get_to(decoded_tuple);

    EXPECT_EQ(decoded_pair, pair_value);
    EXPECT_EQ(decoded_tuple, tuple_value);
}

TEST(ByteStreamTest, WritesAndReadsVariantsWithCanonicalIndexes) {
    using text_type = byte_stream::length_prefixed<std::string, 32>;
    using value_type = std::variant<std::monostate, uint16_t, text_type>;

    byte_stream::stream stream;
    stream.set(value_type{ std::monostate{} });
    stream.set(value_type{ uint16_t{ 0x1234 } });
    stream.set(value_type{ text_type{ std::string{ "wire" } } });

    EXPECT_EQ(stream.to_hex(true), "00 01 34 12 02 04 77 69 72 65");
    EXPECT_TRUE(std::holds_alternative<std::monostate>(stream.get<value_type>()));
    EXPECT_EQ(std::get<uint16_t>(stream.get<value_type>()), 0x1234);
    EXPECT_EQ(std::get<text_type>(stream.get<value_type>()).value, "wire");
}

TEST(ByteStreamTest, RejectsInvalidAndTruncatedVariantsAtomically) {
    using text_type = byte_stream::length_prefixed<std::string, 32>;
    using value_type = std::variant<std::monostate, uint16_t, text_type>;

    byte_stream::stream invalid_index(std::vector<uint8_t>{ 0x03 });
    expect_byte_stream_error([&] { (void)invalid_index.get_atomic<value_type>(); },
        byte_stream::byte_stream_errc::invalid_value);
    EXPECT_EQ(invalid_index.position(), 0U);

    byte_stream::stream truncated(std::vector<uint8_t>{ 0x02, 0x04, 'w' });
    value_type decoded{ uint16_t{ 0xCAFE } };
    expect_byte_stream_error([&] { truncated.get_to_atomic(decoded); },
        byte_stream::byte_stream_errc::insufficient_data);
    EXPECT_EQ(std::get<uint16_t>(decoded), 0xCAFE);
    EXPECT_EQ(truncated.position(), 0U);
}

TEST(ByteStreamTest, LengthPrefixedValuesComposeIdenticallyInsideVariants) {
    using text_type = byte_stream::length_prefixed<std::string, 8>;
    const text_type text{ std::string{ "wire" } };

    byte_stream::stream standalone;
    standalone.set(text);
    EXPECT_EQ(standalone.to_hex(true), "04 77 69 72 65");

    using value_type = std::variant<uint16_t, text_type>;
    byte_stream::stream variant_stream;
    variant_stream.set(value_type{ text });
    ASSERT_EQ(variant_stream.buffer().front(), 0x01);
    EXPECT_TRUE(std::equal(
        standalone.buffer().begin(),
        standalone.buffer().end(),
        variant_stream.buffer().begin() + 1));

    const auto decoded = variant_stream.get<value_type>();
    EXPECT_EQ(std::get<text_type>(decoded), text);

    byte_stream::stream oversized;
    expect_byte_stream_error(
        [&] { oversized.set(text_type{ std::string(9, 'x') }); },
        byte_stream::byte_stream_errc::count_out_of_range);
    EXPECT_TRUE(oversized.empty());
}

TEST(ByteStreamTest, BulkTruncationPreservesDestinationAtNonzeroPosition) {
    for (auto order : { byte_stream::endian::little, byte_stream::endian::big }) {
        auto check = [order](const char* hex, const auto& original) {
            byte_stream::stream s(byte_stream::stream::from_hex(hex));
            s.set_endian(order);
            ASSERT_TRUE(s.seek(1));
            auto value = original;
            expect_byte_stream_error([&] { s.get_to_with_size(value, 2); },
                byte_stream::byte_stream_errc::insufficient_data);
            EXPECT_EQ(s.position(), 1U);
            EXPECT_EQ(value, original);
        };
        check("ff 02 01", std::vector<uint8_t>{ 9 });
        check("ff 02 01 00 02", std::vector<uint16_t>{ 999 });
    }
}

TEST(ByteStreamTest, SizeLimitIsInclusiveAndCheckedBeforeMutation) {
    byte_stream::stream s(byte_stream::stream::from_hex("ff 00 02 01 02 03"));
    ASSERT_TRUE(s.seek(1));
    std::vector<uint8_t> value{ 9 };
    s.get_to_with_size(value, 0);
    EXPECT_TRUE(value.empty());
    EXPECT_EQ(s.position(), 2U);
    s.get_to_with_size(value, 2);
    const std::vector<uint8_t> expected{ 1, 2 };
    EXPECT_EQ(value, expected);
    EXPECT_EQ(s.position(), 5U);
    expect_byte_stream_error([&] { s.get_to_with_size(value, 2); },
        byte_stream::byte_stream_errc::count_out_of_range);
    EXPECT_EQ(value, expected);
    EXPECT_EQ(s.position(), 5U);
}

TEST(ByteStreamTest, CompositeTruncationRespectsEachReadGuarantee) {
    using bytes = std::vector<std::pair<uint8_t, uint8_t>>;
    const bytes original{ { 9, 9 } };
    auto value = original;
    byte_stream::stream s(byte_stream::stream::from_hex("ff 02 01 02 03"));
    constexpr auto insufficient = byte_stream::byte_stream_errc::insufficient_data;
    ASSERT_TRUE(s.seek(1));
    expect_byte_stream_error([&] { s.get_to_with_size_atomic(value, 2); }, insufficient);
    EXPECT_EQ(s.position(), 1U);
    EXPECT_EQ(value, original);

    expect_byte_stream_error([&] { s.get_to_with_size(value, 2); }, insufficient);
    EXPECT_EQ(s.position(), 1U);

    ASSERT_TRUE(s.seek(2));
    value = original;
    expect_byte_stream_error([&] { s.get_to_atomic(value, 2); }, insufficient);
    EXPECT_EQ(s.position(), 2U);
    EXPECT_EQ(value, original);
    expect_byte_stream_error([&] { s.get_to(value, 2); }, insufficient);
    // Ordinary element-wise reads do not guarantee rollback of either state.
}

TEST(ByteStreamTest, InvalidCompositeBooleanRestoresSizePrefixedCursor) {
    byte_stream::stream s(byte_stream::stream::from_hex("ff 02 07 01 08 02"));
    ASSERT_TRUE(s.seek(1));
    std::vector<std::pair<uint8_t, bool>> value;
    expect_byte_stream_error([&] { s.get_to_with_size(value, 2); },
        byte_stream::byte_stream_errc::invalid_value);
    EXPECT_EQ(s.position(), 1U);
}

TEST(ByteStreamTest, FixedScalarArrayPrefixesRespectDestinationExtent) {
    for (auto order : {byte_stream::endian::little, byte_stream::endian::big}) {
        byte_stream::stream input(order);
        input.set<uint16_t>(0x1234);
        input.set<uint16_t>(0xABCD);
        input.set<uint16_t>(0x5678);
        input.set<uint16_t>(0xFFFF);

        auto check = [&](auto& words) {
            input.reset_position();
            input.get_to(words, 2);
            EXPECT_EQ(input.position(), 4U);
            EXPECT_EQ(words[0], 0x1234);
            EXPECT_EQ(words[1], 0xABCD);
            EXPECT_EQ(words[2], 42);

            input.reset_position();
            expect_byte_stream_error([&] { input.get_to(words, 4); },
                byte_stream::byte_stream_errc::count_out_of_range);
            EXPECT_EQ(input.position(), 0U);
            EXPECT_EQ(words[2], 42);
        };
        uint16_t raw[3]{0, 0, 42};
        std::array<uint16_t, 3> fixed{0, 0, 42};
        check(raw);
        check(fixed);
    }
}
