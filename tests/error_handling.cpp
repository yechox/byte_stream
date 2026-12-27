#include "test_helpers.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace codec_sample {

struct failing_write {
    // Keep failure runtime-dependent: MSVC otherwise diagnoses the assignment
    // operator's return as unreachable after inlining this test codec.
    volatile bool fail{ true };
};

struct oversized_container {
    using value_type = uint8_t;

    const uint8_t* begin() const noexcept { return nullptr; }
    const uint8_t* end() const noexcept { return nullptr; }
    uint8_t* begin() noexcept { return nullptr; }
    uint8_t* end() noexcept { return nullptr; }
    size_t size() const noexcept { return byte_stream::stream::default_size; }
    void clear() noexcept {}
};

} // namespace codec_sample

namespace byte_stream {

template <>
struct byte_stream_codec<codec_sample::failing_write> {
    static void write(stream& stream, const codec_sample::failing_write& value, uint32_t) {
        stream.set<uint8_t>(0xFF);
        if (value.fail) {
            throw byte_stream_error(byte_stream_errc::invalid_value,
                "byte_stream: deliberate codec failure");
        }
    }
};

} // namespace byte_stream

TEST(ByteStreamTest, ObjectAssignmentFailureLeavesEncodedPrefix) {
    byte_stream::stream bs(byte_stream::endian::big);
    bs.set<uint32_t>(0x12345678);
    ASSERT_TRUE(bs.seek(2));
    expect_byte_stream_error([&] { bs = codec_sample::failing_write{}; },
        byte_stream::byte_stream_errc::invalid_value);
    EXPECT_EQ(bs.buffer(), (std::vector<uint8_t>{0xFF}));
    EXPECT_EQ(bs.position(), 0u);
    EXPECT_EQ(bs.get_endian(), byte_stream::endian::big);
    EXPECT_EQ(&(bs = codec_sample::failing_write{ false }), &bs);
    EXPECT_EQ(bs.buffer(), (std::vector<uint8_t>{0xFF}));
    bs = uint16_t{0x1234};
    EXPECT_EQ(bs.get<uint16_t>(), 0x1234);
}

TEST(ByteStreamTest, ReportsInvalidInputClearly) {
    byte_stream::stream stream;

    expect_byte_stream_error([&] { (void)stream.get<uint16_t>(); },
        byte_stream::byte_stream_errc::insufficient_data);
    expect_byte_stream_error([&] { (void)stream.get<std::vector<uint8_t>>(); },
        byte_stream::byte_stream_errc::missing_element_count);
    expect_byte_stream_error([&] { stream.set<uint16_t>(0x1234, 0); },
        byte_stream::byte_stream_errc::invalid_size);
    expect_byte_stream_error([&] { stream.set<uint16_t>(0x1234, 3); },
        byte_stream::byte_stream_errc::invalid_size);
    expect_byte_stream_error([&] { stream.set<float>(1.0f, 3); },
        byte_stream::byte_stream_errc::invalid_size);
    expect_byte_stream_error([&] { stream.append(nullptr, 1); },
        byte_stream::byte_stream_errc::null_pointer);
    EXPECT_NO_THROW(stream.append(nullptr, 0));

    byte_stream::stream compact_overflow(std::vector<uint8_t>{ 0x80, 0x02 });
    expect_byte_stream_error([&] { (void)compact_overflow.get_compact<uint8_t>(); },
        byte_stream::byte_stream_errc::invalid_size);
    EXPECT_EQ(compact_overflow.position(), 0U);

    byte_stream::stream compact_unterminated(std::vector<uint8_t>{
        0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 });
    expect_byte_stream_error([&] { (void)compact_unterminated.get_compact<uint64_t>(); },
        byte_stream::byte_stream_errc::invalid_size);
    EXPECT_EQ(compact_unterminated.position(), 0U);
}

TEST(ByteStreamTest, RejectsNonCanonicalCompactIntegersAndInvalidBooleans) {
    for (const auto& bytes : {
             std::vector<uint8_t>{ 0x80, 0x00 },
             std::vector<uint8_t>{ 0x81, 0x00 } }) {
        byte_stream::stream stream(bytes);
        expect_byte_stream_error([&] { (void)stream.get_compact<uint64_t>(); },
            byte_stream::byte_stream_errc::non_canonical_encoding);
        EXPECT_EQ(stream.position(), 0U);
    }

    byte_stream::stream stream(std::vector<uint8_t>{ 0x02 });
    bool value = true;
    expect_byte_stream_error([&] { value = stream.get<bool>(); },
        byte_stream::byte_stream_errc::invalid_value);
    EXPECT_TRUE(value);
    EXPECT_EQ(stream.position(), 0U);
}

TEST(ByteStreamTest, ReadFailuresKeepPositionAndOutputsStable) {
    byte_stream::stream fixed_width(std::vector<uint8_t>{ 0xAA });
    expect_byte_stream_error([&] { (void)fixed_width.get_atomic<uint16_t>(); },
        byte_stream::byte_stream_errc::insufficient_data);
    EXPECT_EQ(fixed_width.position(), 0U);
    EXPECT_EQ(fixed_width.get<uint8_t>(), 0xAA);

    byte_stream::stream scalar_container(std::vector<uint8_t>{ 0x34 });
    scalar_container.set_endian(byte_stream::endian::little);
    const std::vector<uint16_t> original{ 0xABCD };
    std::vector<uint16_t> decoded = original;

    expect_byte_stream_error([&] { scalar_container.get_to(decoded, 2); },
        byte_stream::byte_stream_errc::insufficient_data);

    EXPECT_EQ(decoded, original);
    EXPECT_EQ(scalar_container.position(), 0U);

    const sample::packet original_packet{
        99, 0x00ABCDEF, sample::kind::beta, { 0x1111, 0x2222 }
    };
    sample::packet decoded_packet = original_packet;
    byte_stream::stream truncated_packet(std::vector<uint8_t>{
        0x07, 0x33, 0x22, 0x11, 0x12, 0x02, 0x02 });
    expect_byte_stream_error([&] { truncated_packet.get_to_atomic(decoded_packet); },
        byte_stream::byte_stream_errc::insufficient_data);
    EXPECT_EQ(decoded_packet, original_packet);
    EXPECT_EQ(truncated_packet.position(), 0U);
}

TEST(ByteStreamTest, WriteFailuresKeepTheExistingBufferUnchanged) {
    byte_stream::stream stream(std::vector<uint8_t>{ 0xAA, 0xBB });
    const auto original = stream.buffer();

    expect_byte_stream_error([&] { stream.set_atomic(codec_sample::failing_write{}); },
        byte_stream::byte_stream_errc::invalid_value);
    EXPECT_EQ(stream.buffer(), original);

    expect_byte_stream_error([&] { stream.set_with_size(codec_sample::oversized_container{}); },
        byte_stream::byte_stream_errc::count_out_of_range);
    EXPECT_EQ(stream.buffer(), original);
}

TEST(ByteStreamTest, RejectsInvalidAliasedAppendRangesAndSizeOverflow) {
    byte_stream::stream stream(std::vector<uint8_t>{ 0x01, 0x02, 0x03 });
    const auto original = stream.buffer();

    expect_byte_stream_error([&] { stream.append(stream.data() + 1, stream.size()); },
        byte_stream::byte_stream_errc::invalid_size);
    EXPECT_EQ(stream.buffer(), original);

    byte_stream::stream cleared;
    cleared.reserve(16);
    const auto* reserved_data = cleared.data();
    expect_byte_stream_error([&] { cleared.append(reserved_data, 1); },
        byte_stream::byte_stream_errc::invalid_size);
    EXPECT_TRUE(cleared.empty());

    const uint8_t byte = 0;
    expect_byte_stream_error(
        [&] { stream.append(&byte, (std::numeric_limits<size_t>::max)()); },
        byte_stream::byte_stream_errc::size_overflow);
    EXPECT_EQ(stream.buffer(), original);
}

namespace {

struct recoverable_record {
    uint8_t fallback{};
};

void from_byte_stream(const byte_stream::stream& input, recoverable_record& record) {
    using field = std::pair<uint8_t, uint32_t>;
    const auto tag = input.get<uint8_t>();
    field output{9, 10};
    try {
        input.get_to_atomic(output);
        FAIL() << "expected truncated field";
    }
    catch (const byte_stream::byte_stream_error& error) {
        EXPECT_EQ(error.code(), byte_stream::byte_stream_errc::insufficient_data);
        EXPECT_EQ(output, (field{9, 10}));
        EXPECT_EQ(input.position(), 1u);
        if (tag == 0) throw;
        record.fallback = input.get<uint8_t>();
    }
}

TEST(ByteStreamTest, CaughtNestedReadRestoresInnerPosition) {
    byte_stream::stream input(std::vector<uint8_t>{1, 42});
    EXPECT_EQ(input.get_atomic<recoverable_record>().fallback, 42);
    EXPECT_EQ(input.position(), 2u);
}

TEST(ByteStreamTest, PropagatedNestedReadRestoresOuterPosition) {
    byte_stream::stream input(std::vector<uint8_t>{0, 42});
    EXPECT_THROW((void)input.get_atomic<recoverable_record>(), byte_stream::byte_stream_error);
    EXPECT_EQ(input.position(), 0u);
}

} // namespace

namespace {

struct codec_failure {};
struct checked_field {
    uint8_t value{};
};

void from_byte_stream(const byte_stream::stream& input, checked_field& field) {
    field.value = input.get<uint8_t>();
    if (field.value == 0xff) throw codec_failure{};
}

void to_byte_stream(byte_stream::stream& output, const checked_field& field) {
    output.set(field.value);
    if (field.value == 0xff) throw codec_failure{};
}

TEST(ByteStreamTest, UserExceptionPreservesAtomicReadAndAllowsRetry) {
    byte_stream::stream input(std::vector<uint8_t>{0, 0xff, 42});
    ASSERT_TRUE(input.seek(1));
    checked_field target{7};
    EXPECT_THROW(input.get_to_atomic(target), codec_failure);
    EXPECT_EQ(input.position(), 1u);
    EXPECT_EQ(target.value, 7);
    EXPECT_THROW((void)input.get_atomic<checked_field>(), codec_failure);
    EXPECT_EQ(input.position(), 1u);
    EXPECT_THROW(input.get_to(target), codec_failure);
    EXPECT_EQ(input.position(), 2u);
    EXPECT_EQ(target.value, 0xff);
    input.get_to_atomic(target);
    EXPECT_EQ(target.value, 42);
    EXPECT_TRUE(input.eof());
}

TEST(ByteStreamTest, SizedReadRestoresCursorOnUserExceptionInSecondElement) {
    byte_stream::stream input(std::vector<uint8_t>{0, 2, 42, 0xff});
    ASSERT_TRUE(input.seek(1));
    std::vector<checked_field> target{{7}};
    EXPECT_THROW(input.get_to_with_size_atomic(target, 2), codec_failure);
    EXPECT_EQ(input.position(), 1u);
    ASSERT_EQ(target.size(), 1u);
    EXPECT_EQ(target.front().value, 7);
    EXPECT_THROW(input.get_to_with_size(target, 2), codec_failure);
    EXPECT_EQ(input.position(), 1u);
    EXPECT_EQ(input.get<uint8_t>(), 2);
}

TEST(ByteStreamTest, UserExceptionRollsBackLengthAndPartiallyWrittenElements) {
    byte_stream::stream output(std::vector<uint8_t>{1, 2});
    ASSERT_TRUE(output.seek(1));
    const std::vector<checked_field> fields{{42}, {0xff}};
    EXPECT_THROW(output.set_with_size(fields), codec_failure);
    EXPECT_EQ(output.buffer(), (std::vector<uint8_t>{1, 2}));
    EXPECT_THROW(output.set_atomic(fields), codec_failure);
    EXPECT_EQ(output.buffer(), (std::vector<uint8_t>{1, 2}));
    EXPECT_EQ(output.position(), 1u);
    output.set(checked_field{3});
    EXPECT_EQ(output.buffer(), (std::vector<uint8_t>{1, 2, 3}));
}

} // namespace
