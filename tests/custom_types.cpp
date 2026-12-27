#include "test_helpers.hpp"

#include <array>
#include <cstdint>
#include <list>
#include <string>
#include <vector>

namespace sample {

struct envelope {
    uint16_t sequence{};
    packet payload;
    std::array<uint8_t, 2> checksum{};
};

bool operator==(const envelope& lhs, const envelope& rhs) {
    return lhs.sequence == rhs.sequence &&
        lhs.payload == rhs.payload &&
        lhs.checksum == rhs.checksum;
}

void to_byte_stream(byte_stream::stream& stream, const envelope& value) {
    stream.set(value.sequence);
    stream.set(value.payload);
    stream.set(value.checksum);
}

void from_byte_stream(const byte_stream::stream& stream, envelope& value) {
    value.sequence = stream.get<uint16_t>();
    stream.get_to(value.payload);
    stream.get_to(value.checksum);
}

} // namespace sample

namespace macro_sample {

struct public_header {
    uint8_t version{};
    uint16_t sequence{};
    uint32_t device_id{};
    std::array<uint8_t, 3> tag{};
};

bool operator==(const public_header& lhs, const public_header& rhs) {
    return lhs.version == rhs.version &&
        lhs.sequence == rhs.sequence &&
        lhs.device_id == rhs.device_id &&
        lhs.tag == rhs.tag;
}

BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE(public_header, version, sequence, (device_id, 3), tag)

struct public_serialize_only_header {
    uint8_t id{};
    uint32_t device_id{};
};

BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE_ONLY_SERIALIZE(public_serialize_only_header, id, (device_id, 3))

struct public_deserialize_only_header {
    uint8_t id{};
    uint32_t device_id{};
};

BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE_ONLY_DESERIALIZE(public_deserialize_only_header, id, (device_id, 3))

class private_header {
public:
    private_header() = default;

    private_header(uint8_t channel, uint32_t device_id, std::array<uint16_t, 2> words)
        : channel_(channel),
          device_id_(device_id),
          words_(words) {
    }

    bool operator==(const private_header& other) const {
        return channel_ == other.channel_ &&
            device_id_ == other.device_id_ &&
            words_ == other.words_;
    }

private:
    uint8_t channel_{};
    uint32_t device_id_{};
    std::array<uint16_t, 2> words_{};

    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE(private_header, channel_, (device_id_, 3), words_)
};

class private_serialize_only_header {
public:
    private_serialize_only_header(uint8_t id, uint32_t device_id)
        : id_(id),
          device_id_(device_id) {
    }

private:
    uint8_t id_{};
    uint32_t device_id_{};

    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE_ONLY_SERIALIZE(private_serialize_only_header, id_, (device_id_, 3))
};

class private_deserialize_only_header {
public:
    uint8_t id() const noexcept { return id_; }
    uint32_t device_id() const noexcept { return device_id_; }

private:
    uint8_t id_{};
    uint32_t device_id_{};

    BYTE_STREAM_DEFINE_TYPE_INTRUSIVE_ONLY_DESERIALIZE(private_deserialize_only_header, id_, (device_id_, 3))
};

} // namespace macro_sample

namespace codec_sample {

struct frame_id {
    uint8_t channel{};
    uint32_t value{};
};

bool operator==(const frame_id& lhs, const frame_id& rhs) {
    return lhs.channel == rhs.channel && lhs.value == rhs.value;
}

} // namespace codec_sample

namespace byte_stream {

template <>
struct byte_stream_codec<codec_sample::frame_id> {
    static void write(stream& stream, const codec_sample::frame_id& value, uint32_t) {
        stream.set(value.channel);
        stream.set(value.value, 3);
    }

    static void read(const stream& stream, codec_sample::frame_id& value, uint32_t) {
        value.channel = stream.get<uint8_t>();
        value.value = stream.get<uint32_t>(3);
    }
};

} // namespace byte_stream

TEST(ByteStreamTest, ObjectAssignmentUsesCustomAndContainerCodecs) {
    using byte_stream::endian;
    byte_stream::stream bs(endian::big);
    const sample::envelope value{0x1234, {7, 0xA1B2C3, sample::kind::alpha, {0x5678}}, {0xAB, 0xCD}};
    bs = value;
    EXPECT_EQ(bs.buffer(), (std::vector<uint8_t>{
        0x12, 0x34, 7, 0xA1, 0xB2, 0xC3, 0x12, 1, 0x56, 0x78, 0xAB, 0xCD}));
    EXPECT_EQ(bs.get<sample::envelope>(), value);
    const std::vector<uint8_t> bytes{1, 2, 3};
    bs = bytes;
    EXPECT_EQ(bs.buffer(), bytes);
    bs = std::vector<uint8_t>{4, 5};
    EXPECT_EQ(bs.buffer(), (std::vector<uint8_t>{4, 5}));
    EXPECT_EQ(bs.get_endian(), endian::big);
    const uint16_t array[]{0x1234, 0x5678};
    bs = array;
    EXPECT_EQ(bs.buffer(), (std::vector<uint8_t>{0x12, 0x34, 0x56, 0x78}));
    bs = std::vector<uint8_t>{};
    EXPECT_TRUE(bs.empty());
    EXPECT_EQ(bs.position(), 0u);
    EXPECT_EQ(bs.get_endian(), endian::big);
}

TEST(ByteStreamTest, UsesAdlForCustomProtocolTypes) {
    const sample::packet expected{
        7,
        0x00112233,
        sample::kind::alpha,
        { 0x0102, 0x0304 }
    };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(expected);

    EXPECT_EQ(stream.to_hex(true), "07 33 22 11 12 02 02 01 04 03");

    sample::packet decoded;
    stream.get_to(decoded);
    EXPECT_EQ(decoded, expected);

    byte_stream::stream default_stream;
    default_stream.set(expected);
    EXPECT_EQ(byte_stream::stream::parse<sample::packet>(default_stream.buffer()), expected);

    byte_stream::stream const_stream(stream.buffer());
    const_stream.set_endian(byte_stream::endian::little);
    sample::packet decoded_from_const_stream;
    const_stream.get_to_atomic(decoded_from_const_stream);
    EXPECT_EQ(decoded_from_const_stream, expected);
}

TEST(ByteStreamTest, ParseConsumesExactlyOneObjectFromVectorsAndStrings) {
    const std::vector<uint8_t> encoded{ 0x34, 0x12 };
    EXPECT_EQ(byte_stream::stream::parse<uint16_t>(encoded), 0x1234);

    const std::string encoded_string{ static_cast<char>(0x34), static_cast<char>(0x12) };
    EXPECT_EQ(byte_stream::stream::parse<uint16_t>(encoded_string), 0x1234);

    expect_byte_stream_error(
        [] { (void)byte_stream::stream::parse<uint16_t>(std::vector<uint8_t>{ 0x34, 0x12, 0x00 }); },
        byte_stream::byte_stream_errc::trailing_data);
    expect_byte_stream_error(
        [] {
            (void)byte_stream::stream::parse<uint16_t>(
                std::string{ static_cast<char>(0x34), static_cast<char>(0x12), '\0' });
        },
        byte_stream::byte_stream_errc::trailing_data);
}

TEST(ByteStreamTest, ParsesRawBytesAndExplicitBigEndian) {
    const std::array<uint8_t, 2> encoded{ 0x12, 0x34 };
    EXPECT_EQ(byte_stream::stream::parse<uint16_t>(
                  encoded.data(), encoded.size(), byte_stream::endian::big),
        0x1234);
    EXPECT_EQ(byte_stream::stream::parse<uint16_t>(
                  std::vector<uint8_t>{ encoded.begin(), encoded.end() }, byte_stream::endian::big),
        0x1234);
}

TEST(ByteStreamTest, WritesAndReadsNestedStructs) {
    const sample::envelope expected{
        0x1234,
        {
            7,
            0x00112233,
            sample::kind::alpha,
            { 0x0102, 0x0304 },
        },
        { 0xAA, 0x55 },
    };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(expected);

    EXPECT_EQ(stream.to_hex(true), "34 12 07 33 22 11 12 02 02 01 04 03 aa 55");

    sample::envelope decoded;
    stream.get_to(decoded);
    EXPECT_EQ(decoded, expected);
}

TEST(ByteStreamTest, SupportsExternalCodecSpecialization) {
    const codec_sample::frame_id expected{ 0x12, 0x00A1B2C3 };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(expected);

    EXPECT_EQ(stream.to_hex(true), "12 c3 b2 a1");

    codec_sample::frame_id decoded;
    stream.get_to(decoded);
    EXPECT_EQ(decoded, expected);
}

TEST(ByteStreamTest, MacroDefinesNonIntrusiveCustomProtocolTypes) {
    const macro_sample::public_header expected{
        2,
        0x1234,
        0x00112233,
        { 0xAA, 0xBB, 0xCC }
    };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(expected);

    EXPECT_EQ(stream.to_hex(true), "02 34 12 33 22 11 aa bb cc");

    macro_sample::public_header decoded;
    stream.get_to(decoded);
    EXPECT_EQ(decoded, expected);
}

TEST(ByteStreamTest, MacroDefinesIntrusiveCustomProtocolTypes) {
    const macro_sample::private_header expected{
        9,
        0x00112233,
        { 0x3344, 0x5566 }
    };

    byte_stream::stream stream;
    stream.set_endian(byte_stream::endian::little);
    stream.set(expected);

    EXPECT_EQ(stream.to_hex(true), "09 33 22 11 44 33 66 55");

    macro_sample::private_header decoded;
    stream.get_to(decoded);
    EXPECT_EQ(decoded, expected);
}

TEST(ByteStreamTest, MacroDefinesOneWayCustomProtocolTypes) {
    byte_stream::stream public_out;
    public_out.set_endian(byte_stream::endian::little);
    public_out.set(macro_sample::public_serialize_only_header{ 5, 0x00112233 });
    EXPECT_EQ(public_out.to_hex(true), "05 33 22 11");

    byte_stream::stream public_in(std::vector<uint8_t>{ 6, 0x66, 0x55, 0x44 });
    public_in.set_endian(byte_stream::endian::little);
    macro_sample::public_deserialize_only_header public_decoded;
    public_in.get_to(public_decoded);
    EXPECT_EQ(public_decoded.id, 6);
    EXPECT_EQ(public_decoded.device_id, 0x00445566);

    byte_stream::stream private_out;
    private_out.set_endian(byte_stream::endian::little);
    private_out.set(macro_sample::private_serialize_only_header{ 7, 0x00778899 });
    EXPECT_EQ(private_out.to_hex(true), "07 99 88 77");

    byte_stream::stream private_in(std::vector<uint8_t>{ 8, 0xCC, 0xBB, 0xAA });
    private_in.set_endian(byte_stream::endian::little);
    macro_sample::private_deserialize_only_header private_decoded;
    private_in.get_to(private_decoded);
    EXPECT_EQ(private_decoded.id(), 8);
    EXPECT_EQ(private_decoded.device_id(), 0x00AABBCC);
}
