#include "test_helpers.hpp"
#include "byte_stream/byte_io.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace {

using namespace byte_stream;
using bytes = std::vector<uint8_t>;
using errc = byte_stream_errc;

// Reverse the literal for big endian. Neither reader consumes the writer's output.
template <typename T>
void check_fixed(T value, T expected, bytes wire) {
    const auto width = static_cast<uint32_t>(wire.size());
    for (auto order : {endian::little, endian::big}) {
        SCOPED_TRACE(::testing::PrintToString(wire));
        stream output(order);
        output.set(value, width);
        EXPECT_EQ(output.buffer(), wire);
        bytes storage(width);
        byte_writer writer(storage.data(), storage.size(), order);
        ASSERT_EQ(writer.write(value, width), errc::ok);
        EXPECT_EQ(writer.size(), width);
        EXPECT_EQ(storage, wire);

        stream input(wire);
        input.set_endian(order);
        const T decoded = input.get<T>(width);
        EXPECT_EQ(input.position(), width);
        byte_reader reader(wire.data(), wire.size(), order);
        T fixed{};
        ASSERT_EQ(reader.read(fixed, width), errc::ok);
        EXPECT_EQ(reader.position(), width);
        // Compare representations to distinguish signed zeros and NaN payloads.
        EXPECT_EQ(std::memcmp(&decoded, &expected, sizeof(T)), 0);
        EXPECT_EQ(std::memcmp(&fixed, &expected, sizeof(T)), 0);
        std::reverse(wire.begin(), wire.end());
    }
}

TEST(WireFormat, UnsignedWidthsKeepLowBytes) {
    constexpr uint64_t value = 0x0123456789abcdefULL;
    check_fixed<uint64_t>(value, 0xef, {0xef});
    check_fixed<uint64_t>(value, 0xcdef, {0xef, 0xcd});
    check_fixed<uint32_t>(0xffa1b2c3, 0xa1b2c3, {0xc3, 0xb2, 0xa1});
    check_fixed<uint64_t>(value, 0x89abcdef, {0xef, 0xcd, 0xab, 0x89});
    check_fixed<uint64_t>(value, 0x6789abcdefULL, {0xef, 0xcd, 0xab, 0x89, 0x67});
    check_fixed<uint64_t>(value, 0x456789abcdefULL, {0xef, 0xcd, 0xab, 0x89, 0x67, 0x45});
    check_fixed<uint64_t>(value, 0x23456789abcdefULL, {0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23});
    check_fixed(value, value, {0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01});
}

TEST(WireFormat, SignedWidthsExtendTheWireSignBit) {
    check_fixed<int16_t>(-2, -2, {0xfe});
    check_fixed<int32_t>(8388607, 8388607, {0xff, 0xff, 0x7f});
    check_fixed<int32_t>(8388608, -8388608, {0, 0, 0x80});
    check_fixed<int64_t>(-549755813888LL, -549755813888LL, {0, 0, 0, 0, 0x80});
    check_fixed<int64_t>(-2, -2, {0xfe, 0xff, 0xff, 0xff, 0xff, 0xff});
    check_fixed<int64_t>(-36028797018963968LL, -36028797018963968LL, {0, 0, 0, 0, 0, 0, 0x80});
}

TEST(WireFormat, UnknownEnumValueKeepsUnderlyingBytes) {
    const auto unknown = static_cast<sample::kind>(0xbeef);
    check_fixed(unknown, unknown, {0xef, 0xbe});
}

TEST(WireFormat, FloatingPointPreservesSpecialBits) {
    check_fixed(0.0f, 0.0f, {0, 0, 0, 0});
    check_fixed(-0.0f, -0.0f, {0, 0, 0, 0x80});
    const auto tiny = std::numeric_limits<float>::denorm_min();
    check_fixed(tiny, tiny, {1, 0, 0, 0});
    const auto inf = std::numeric_limits<double>::infinity();
    check_fixed(inf, inf, {0, 0, 0, 0, 0, 0, 0xf0, 0x7f});
    check_fixed(-inf, -inf, {0, 0, 0, 0, 0, 0, 0xf0, 0xff});
    const uint64_t bits = 0x7ff8000000001234ULL;
    double payload{};
    std::memcpy(&payload, &bits, sizeof(bits));
    check_fixed(payload, payload, {0x34, 0x12, 0, 0, 0, 0, 0xf8, 0x7f});
}

template <typename T>
void check_compact(T value, const bytes& wire) {
    for (auto order : {endian::little, endian::big}) {
        SCOPED_TRACE(::testing::PrintToString(wire));
        stream output(order);
        output.set_compact(value);
        EXPECT_EQ(output.buffer(), wire);
        bytes storage(wire.size());
        byte_writer writer(storage.data(), storage.size(), order);
        ASSERT_EQ(writer.write_compact(value), errc::ok);
        EXPECT_EQ(writer.size(), wire.size());
        EXPECT_EQ(storage, wire);

        stream input(wire);
        input.set_endian(order);
        EXPECT_EQ(input.get_compact<T>(), value);
        EXPECT_TRUE(input.eof());
        byte_reader reader(wire.data(), wire.size(), order);
        T decoded{};
        ASSERT_EQ(reader.read_compact(decoded), errc::ok);
        EXPECT_EQ(decoded, value);
        EXPECT_TRUE(reader.eof());
    }
}

TEST(WireFormat, CompactGroupBoundariesAndZigZag) {
    check_compact<uint32_t>(127, {0x7f});
    check_compact<uint32_t>(128, {0x80, 1});
    check_compact<uint32_t>(16383, {0xff, 0x7f});
    check_compact<uint32_t>(16384, {0x80, 0x80, 1});
    check_compact<uint32_t>(UINT32_MAX, {0xff, 0xff, 0xff, 0xff, 0x0f});
    check_compact<int32_t>(-64, {0x7f});
    check_compact<int32_t>(64, {0x80, 1});
    const bytes largest{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 1};
    check_compact<uint64_t>(UINT64_MAX, largest);
    check_compact<int64_t>(INT64_MIN, largest);
}

template <typename T>
void reject_compact(const bytes& wire, errc error) {
    SCOPED_TRACE(::testing::PrintToString(wire));
    stream input(wire);
    ASSERT_TRUE(input.seek(1));
    expect_byte_stream_error([&] { (void)input.get_compact<T>(); }, error);
    EXPECT_EQ(input.position(), 1u);
    byte_reader reader(wire.data(), wire.size());
    ASSERT_TRUE(reader.seek(1));
    T target{42};
    EXPECT_EQ(reader.read_compact(target), error);
    EXPECT_EQ(target, 42);
    EXPECT_EQ(reader.position(), 1u);
}

TEST(WireFormat, CompactFailuresLeaveSentinelAndPositionIntact) {
    reject_compact<uint64_t>({0, 0x80}, errc::insufficient_data);
    reject_compact<uint64_t>({0, 0x81, 0}, errc::non_canonical_encoding);
    reject_compact<int8_t>({0, 0x80, 2}, errc::invalid_size);
    reject_compact<uint64_t>({0, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 2},
        errc::invalid_size);
    reject_compact<uint64_t>({0, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80},
        errc::invalid_size);
}

TEST(WireFormat, CompactBoolCompatibilityIsDistinctFromStrictBool) {
    stream input(bytes{2});
    expect_byte_stream_error([&] { (void)input.get<bool>(); }, errc::invalid_value);
    EXPECT_EQ(input.position(), 0u);
    EXPECT_TRUE(input.get_compact<bool>());
    EXPECT_TRUE(input.eof());
}

TEST(WireFormat, BigEndianContainerCountIsInElements) {
    const bytes wire{0x12, 0x34, 0x56, 0x78, 2, 0x12, 0x34, 0x56, 0x78};
    const std::vector<uint16_t> words{0x1234, 0x5678};
    stream output(endian::big);
    output.set(words);
    output.set_with_size(words);
    EXPECT_EQ(output.buffer(), wire);
    stream input(wire);
    input.set_endian(endian::big);
    EXPECT_EQ(input.get<std::vector<uint16_t>>(2), words);
    std::vector<uint16_t> sized;
    input.get_to_with_size(sized, 2);
    EXPECT_EQ(sized, words);
    EXPECT_TRUE(input.eof());
}

TEST(WireFormat, OptionalAndVariantTagsPrecedePayload) {
    using choice = std::variant<std::monostate, uint16_t>;
    using maybe = std::optional<choice>;
    const bytes wire{0, 1, 0, 1, 1, 0x34, 0x12};
    const maybe empty_choice{choice{}};
    const maybe number{choice{uint16_t{0x1234}}};
    stream output;
    output.set(maybe{});
    output.set(empty_choice);
    output.set(number);
    EXPECT_EQ(output.buffer(), wire);
    stream input(wire);
    EXPECT_FALSE(input.get<maybe>());
    EXPECT_EQ(input.get<maybe>(), empty_choice);
    EXPECT_EQ(input.get<maybe>(), number);
    EXPECT_TRUE(input.eof());
}

TEST(WireFormat, SmartPointersAddNoTag) {
    const bytes wire{0x34, 0x12, 0x56};
    stream output;
    output.set(std::make_unique<uint16_t>(0x1234));
    output.set(std::make_shared<uint8_t>(0x56));
    EXPECT_EQ(output.buffer(), wire);
    stream input(wire);
    const auto first = input.get<std::unique_ptr<uint16_t>>();
    const auto second = input.get<std::shared_ptr<uint8_t>>();
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_EQ(*first, 0x1234);
    EXPECT_EQ(*second, 0x56);
    EXPECT_TRUE(input.eof());
}

TEST(WireFormat, BigEndianPacketKeepsFieldOrderAndListCount) {
    const bytes wire{7, 0xa1, 0xb2, 0xc3, 0x12, 2, 1, 2, 3, 4};
    const sample::packet packet{7, 0xa1b2c3, sample::kind::alpha, {0x0102, 0x0304}};
    stream output(endian::big);
    output.set(packet);
    EXPECT_EQ(output.buffer(), wire);
    stream input(wire);
    input.set_endian(endian::big);
    EXPECT_EQ(input.get<sample::packet>(), packet);
    EXPECT_TRUE(input.eof());
}

} // namespace
