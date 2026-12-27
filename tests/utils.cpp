#include "test_helpers.hpp"
#include "byte_stream/byte_stream_utils.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

TEST(ByteStreamUtilsTest, EscapesAndUnescapesConfiguredBytes) {
    const std::array<byte_stream::byte_stream_utils::byte_escape_rule, 3> rules{ {
        { 0xC0, { 0xDB, 0xDC } },
        { 0xDB, { 0xDB, 0xDD } },
        { 0xAA, { 0x10, 0x20, 0x30 } },
    } };
    const std::vector<uint8_t> raw{ 0x01, 0xC0, 0x02, 0xDB, 0xAA, 0x03 };
    const std::vector<uint8_t> escaped{ 0x01, 0xDB, 0xDC, 0x02,
        0xDB, 0xDD, 0x10, 0x20, 0x30, 0x03 };

    EXPECT_EQ(byte_stream::byte_stream_utils::escape_bytes(raw, rules), escaped);
    EXPECT_EQ(byte_stream::byte_stream_utils::unescape_bytes(escaped, rules), raw);
}

TEST(ByteStreamUtilsTest, EscapesAndUnescapesConfiguredStrings) {
    const std::array<byte_stream::byte_stream_utils::byte_escape_rule, 2> rules{ {
        { 0xC0, { 0xDB, 0xDC } },
        { 0xDB, { 0xDB, 0xDD } },
    } };
    const std::string raw{ static_cast<char>(0x01), static_cast<char>(0xC0),
        static_cast<char>(0xDB), static_cast<char>(0x02) };
    const std::string escaped{ static_cast<char>(0x01), static_cast<char>(0xDB),
        static_cast<char>(0xDC), static_cast<char>(0xDB), static_cast<char>(0xDD),
        static_cast<char>(0x02) };

    EXPECT_EQ(byte_stream::byte_stream_utils::escape_string(raw, rules), escaped);
    EXPECT_EQ(byte_stream::byte_stream_utils::unescape_string(escaped, rules), raw);
}

TEST(ByteStreamUtilsTest, EscapesAndUnescapesFramePayloadOnly) {
    const std::array<byte_stream::byte_stream_utils::byte_escape_rule, 2> rules{ {
        { 0xC0, { 0xDB, 0xDC } },
        { 0xDB, { 0xDB, 0xDD } },
    } };
    const std::vector<uint8_t> logical_frame{ 0xC0, 0x01, 0xC0, 0xDB, 0x02, 0xC0 };
    const std::vector<uint8_t> wire_frame{ 0xC0, 0x01, 0xDB, 0xDC, 0xDB, 0xDD, 0x02, 0xC0 };

    EXPECT_EQ(byte_stream::byte_stream_utils::escape_frame_payload(logical_frame, 1, 1, rules), wire_frame);
    EXPECT_EQ(byte_stream::byte_stream_utils::unescape_frame_payload(wire_frame, 1, 1, rules), logical_frame);

    auto stream = byte_stream::byte_stream_utils::make_unescaped_frame_stream(wire_frame, 1, 1, rules);
    EXPECT_EQ(stream.get<uint8_t>(), 0xC0);
    EXPECT_EQ(stream.get<uint8_t>(), 0x01);
    EXPECT_EQ(stream.get<uint8_t>(), 0xC0);
    EXPECT_EQ(stream.get<uint8_t>(), 0xDB);
    EXPECT_EQ(stream.get<uint8_t>(), 0x02);
    EXPECT_EQ(stream.get<uint8_t>(), 0xC0);
    EXPECT_TRUE(stream.eof());
}

TEST(ByteStreamUtilsTest, RejectsInvalidEscapeSequences) {
    const std::array<byte_stream::byte_stream_utils::byte_escape_rule, 2> rules{ {
        { 0xC0, { 0xDB, 0xDC } },
        { 0xDB, { 0xDB, 0xDD } },
    } };

    expect_byte_stream_error(
        [&] { byte_stream::byte_stream_utils::unescape_bytes({ 0x01, 0xDB }, rules); },
        byte_stream::byte_stream_errc::invalid_size);

    expect_byte_stream_error(
        [&] { byte_stream::byte_stream_utils::unescape_bytes({ 0xDB, 0x00 }, rules); },
        byte_stream::byte_stream_errc::invalid_size);

    expect_byte_stream_error(
        [] {
            const std::array<byte_stream::byte_stream_utils::byte_escape_rule, 1> rules{ {
                { 0xC0, {} },
            } };
            byte_stream::byte_stream_utils::escape_bytes({ 0xC0 }, rules);
        },
        byte_stream::byte_stream_errc::invalid_size);

    expect_byte_stream_error(
        [&] { byte_stream::byte_stream_utils::unescape_frame_payload({ 0xC0 }, 1, 1, rules); },
        byte_stream::byte_stream_errc::invalid_size);
}

TEST(HexConversion, FormatsCompleteBufferWithoutChangingState) {
    byte_stream::stream stream(std::vector<uint8_t>{0x00, 0x09, 0xab, 0xef, 0xff});
    ASSERT_TRUE(stream.seek(2));
    stream.set_endian(byte_stream::endian::big);
    EXPECT_EQ(stream.to_hex(), "0009abefff");
    EXPECT_EQ(stream.to_hex(true), "00 09 ab ef ff");
    EXPECT_EQ(stream.to_hex(false, true), "0009ABEFFF");
    EXPECT_EQ(stream.to_hex(true, true), "00 09 AB EF FF");
    EXPECT_EQ(stream.position(), 2U);
    EXPECT_EQ(stream.get_endian(), byte_stream::endian::big);
    EXPECT_EQ(byte_stream::stream::to_hex(stream.buffer(), true, true), stream.to_hex(true, true));
    EXPECT_EQ(byte_stream::stream{}.to_hex(), "");
    EXPECT_EQ(byte_stream::stream::to_hex({}, true, true), "");
    EXPECT_EQ(byte_stream::stream::to_hex(std::vector<uint8_t>{0xab}, true), "ab");
}

TEST(HexConversion, AcceptsMixedCaseAndAllAsciiWhitespace) {
    const std::vector<uint8_t> expected{0x00, 0xab, 0xcd, 0xef};
    EXPECT_EQ(byte_stream::stream::from_hex("00aBcDeF"), expected);
    EXPECT_EQ(byte_stream::stream::from_hex(" \t00 aB\ncD\reF\f\v"), expected);
    EXPECT_EQ(byte_stream::stream::from_hex("A B"), (std::vector<uint8_t>{0xab}));
    EXPECT_TRUE(byte_stream::stream::from_hex({}).empty());
    EXPECT_TRUE(byte_stream::stream::from_hex(" \t\n\r\f\v").empty());
    const char text[] = {'x', 'A', 'b', 'y'};
    EXPECT_EQ(byte_stream::stream::from_hex(std::string_view(text + 1, 2)),
        (std::vector<uint8_t>{0xab}));
}

TEST(HexConversion, RejectsMalformedTextWithInvalidValue) {
    for (const auto* text : {"0", " ab c ", "GG", "0x12", "12:34", "12,34", "+1", "-1"}) {
        expect_byte_stream_error([&] { (void)byte_stream::stream::from_hex(text); },
            byte_stream::byte_stream_errc::invalid_value);
    }
    const char nul[] = {'0', '0', '\0', '0'};
    expect_byte_stream_error([&] {
        (void)byte_stream::stream::from_hex(std::string_view(nul, sizeof(nul)));
    }, byte_stream::byte_stream_errc::invalid_value);
    // Exhaust all single-byte characters, including negative char values.
    for (unsigned value = 0; value < 256; ++value) {
        const bool hex = (value >= '0' && value <= '9') ||
            (value >= 'a' && value <= 'f') || (value >= 'A' && value <= 'F');
        const bool space = value == ' ' || (value >= '\t' && value <= '\r');
        if (hex || space) continue;
        const std::string text(2, static_cast<char>(value));
        expect_byte_stream_error([&] { (void)byte_stream::stream::from_hex(text); },
            byte_stream::byte_stream_errc::invalid_value);
    }
}

TEST(HexConversion, RoundTripsEveryByteInEveryOutputFormat) {
    std::vector<uint8_t> bytes;
    for (unsigned value = 0; value < 256; ++value) {
        bytes.push_back(static_cast<uint8_t>(value));
    }
    for (bool spaces : {false, true}) {
        for (bool uppercase : {false, true}) {
            const auto text = byte_stream::stream::to_hex(bytes, spaces, uppercase);
            EXPECT_EQ(text.size(), spaces ? 767U : 512U);
            EXPECT_EQ(byte_stream::stream::from_hex(text), bytes);
        }
    }
}
