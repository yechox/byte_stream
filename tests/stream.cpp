#include "test_helpers.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

TEST(ByteStreamTest, ConstructsFilledBuffer) {
    using byte_stream::stream;
    static_assert(!std::is_convertible_v<size_t, stream>);
    const stream zeros(172);
    EXPECT_EQ(zeros.buffer(), std::vector<uint8_t>(172, 0));
    EXPECT_EQ(zeros.position(), 0u);
    EXPECT_EQ(zeros.get_endian(), byte_stream::endian::little);
    const stream filled(172, 0xAB);
    EXPECT_EQ(filled.buffer(), std::vector<uint8_t>(172, 0xAB));
    EXPECT_EQ(filled.position(), 0u);
    EXPECT_EQ(filled.get_endian(), byte_stream::endian::little);
    EXPECT_TRUE(stream(0).empty());
    EXPECT_TRUE(stream(size_t{0}, 0xFF).empty());
    EXPECT_TRUE(stream(nullptr, 0).empty());
    const uint8_t raw[]{0x12, 0x34};
    EXPECT_EQ(stream(raw, sizeof(raw)).buffer(), (std::vector<uint8_t>{0x12, 0x34}));
}

TEST(ByteStreamTest, ResizePreservesPrefixAndOnlyFillsNewBytes) {
    byte_stream::stream stream(byte_stream::endian::big);
    stream.reserve(256);
    stream.set<uint16_t>(0x1234);
    ASSERT_TRUE(stream.seek(1));
    const auto* data = stream.data();
    const auto capacity = stream.buffer().capacity();
    struct step {
        size_t size;
        uint8_t fill;
        std::vector<uint8_t> expected;
    };
    const step steps[] = {
        {4, 0, {0x12, 0x34, 0, 0}},
        {6, 0xAB, {0x12, 0x34, 0, 0, 0xAB, 0xAB}},
        {6, 0xFF, {0x12, 0x34, 0, 0, 0xAB, 0xAB}},
    };
    for (const auto& item : steps) {
        SCOPED_TRACE(item.size);
        stream.resize(item.size, item.fill);
        EXPECT_EQ(stream.buffer(), item.expected);
        EXPECT_EQ(stream.position(), 1u);
        EXPECT_EQ(stream.get_endian(), byte_stream::endian::big);
        EXPECT_EQ(stream.data(), data);
        EXPECT_EQ(stream.buffer().capacity(), capacity);
    }
    stream.clear();
    stream.resize(172);
    EXPECT_EQ(stream.buffer(), std::vector<uint8_t>(172, 0));
    EXPECT_EQ(stream.position(), 0u);
    EXPECT_EQ(stream.data(), data);
}

TEST(ByteStreamTest, ResizeClampsCursorAndPreservesCapacity) {
    byte_stream::stream stream(8, 0xAB);
    stream.set_endian(byte_stream::endian::big);
    const auto capacity = stream.buffer().capacity();
    ASSERT_TRUE(stream.seek(3));
    struct step {
        size_t size;
        size_t position;
        uint8_t expected_fill;
    };
    const step steps[] = {
        {5, 3, 0xAB},
        {3, 3, 0xAB},
        {2, 2, 0xAB},
        {0, 0, 0},
        {8, 0, 0},
    };
    for (const auto& item : steps) {
        SCOPED_TRACE(item.size);
        stream.resize(item.size);
        EXPECT_EQ(stream.position(), item.position);
        EXPECT_EQ(stream.remaining(), item.size - item.position);
        EXPECT_EQ(stream.eof(), item.size == item.position);
        EXPECT_EQ(stream.empty(), item.size == 0);
        EXPECT_EQ(stream.buffer(), std::vector<uint8_t>(item.size, item.expected_fill));
        EXPECT_EQ(stream.buffer().capacity(), capacity);
        EXPECT_EQ(stream.get_endian(), byte_stream::endian::big);
    }
}

TEST(ByteStreamTest, ResizeGrowthAndOverflowPreserveState) {
    byte_stream::stream stream(4, 0xAB);
    stream.set_endian(byte_stream::endian::big);
    ASSERT_TRUE(stream.seek(2));
    const auto larger_size = stream.buffer().capacity() + 17;
    stream.resize(larger_size, 0xCD);
    std::vector<uint8_t> expected(larger_size, 0xCD);
    std::fill_n(expected.begin(), 4, 0xAB);
    EXPECT_EQ(stream.buffer(), expected);
    EXPECT_EQ(stream.position(), 2u);
    const auto capacity = stream.buffer().capacity();
    const auto too_large = (std::numeric_limits<size_t>::max)();
    expect_byte_stream_error([&] { stream.resize(too_large); },
        byte_stream::byte_stream_errc::size_overflow);
    EXPECT_EQ(stream.buffer(), expected);
    EXPECT_EQ(stream.position(), 2u);
    EXPECT_EQ(stream.get_endian(), byte_stream::endian::big);
    EXPECT_EQ(stream.buffer().capacity(), capacity);
    expect_byte_stream_error([&] { byte_stream::stream oversized(too_large); },
        byte_stream::byte_stream_errc::size_overflow);
}

TEST(ByteStreamTest, ConstructsEmptyStreamWithExplicitEndian) {
    using byte_stream::endian;
    using byte_stream::stream;
    static_assert(!std::is_convertible_v<endian, stream>);
    static_assert(std::is_nothrow_constructible_v<stream, endian>);
    EXPECT_EQ(stream{}.get_endian(), endian::little);
    for (const auto order : { endian::little, endian::big }) {
        stream bs(order);
        EXPECT_TRUE(bs.empty());
        EXPECT_EQ(bs.position(), 0u);
        EXPECT_EQ(bs.get_endian(), order);
    }
}

TEST(ByteStreamTest, ObjectAssignmentReplacesDataAndReusesCapacity) {
    using byte_stream::endian;
    for (const auto order : { endian::little, endian::big }) {
        byte_stream::stream bs(order);
        bs.reserve(64);
        bs.set<uint32_t>(0xFFFFFFFF);
        ASSERT_TRUE(bs.seek(2));
        const auto capacity = bs.buffer().capacity();
        EXPECT_EQ(&(bs = uint16_t{0x1234}), &bs);
        const std::vector<uint8_t> expected = order == endian::big
            ? std::vector<uint8_t>{0x12, 0x34} : std::vector<uint8_t>{0x34, 0x12};
        EXPECT_EQ(bs.buffer(), expected);
        EXPECT_EQ(bs.buffer().capacity(), capacity);
        EXPECT_EQ(bs.position(), 0u);
        EXPECT_EQ(bs.get_endian(), order);
        EXPECT_EQ(bs.get<uint16_t>(), 0x1234);
        bs.set<uint16_t>(0x5678);
        EXPECT_EQ(bs.position(), 2u);
        uint16_t decoded{};
        decoded = bs.get<uint16_t>();
        EXPECT_EQ(decoded, 0x5678);
        EXPECT_TRUE(bs.eof());
    }
}

TEST(ByteStreamTest, EndianSwitchOnlyAffectsSubsequentOperations) {
    using byte_stream::endian;
    byte_stream::stream bs(endian::big);
    bs.set<uint16_t>(0x1234);
    EXPECT_EQ(bs.get<uint16_t>(), 0x1234);
    const auto bytes = bs.buffer();
    bs.set_endian(endian::little);
    EXPECT_EQ(bs.buffer(), bytes);
    EXPECT_EQ(bs.position(), 2u);
    bs.set<uint16_t>(0x5678);
    EXPECT_EQ(bs.buffer(), (std::vector<uint8_t>{0x12, 0x34, 0x78, 0x56}));
    EXPECT_EQ(bs.get<uint16_t>(), 0x5678);
    bs.reset_position();
    EXPECT_EQ(bs.get<uint16_t>(), 0x3412);
}

TEST(ByteStreamTest, StreamTransfersPreserveCompleteState) {
    using byte_stream::endian;
    using byte_stream::stream;
    static_assert(std::is_nothrow_move_constructible_v<stream>);
    static_assert(std::is_nothrow_move_assignable_v<stream>);
    stream source(endian::big);
    source.set<uint32_t>(0x12345678);
    ASSERT_TRUE(source.seek(2));
    const auto bytes = source.buffer();
    const auto check = [&](const stream& bs) {
        EXPECT_EQ(bs.buffer(), bytes);
        EXPECT_EQ(bs.position(), 2u);
        EXPECT_EQ(bs.get_endian(), endian::big);
    };
    stream copied(source);
    check(copied);
    stream assigned;
    assigned = source;
    check(assigned);
    const stream& const_source = source;
    assigned = const_source;
    check(assigned);
    stream moved(std::move(copied));
    check(moved);
    assigned = std::move(moved);
    check(assigned);
    check(source);
    stream& alias = source;
    source = alias;
    check(source);
    struct derived_stream : stream { using stream::stream; };
    derived_stream derived(endian::big);
    derived.set<uint32_t>(0x12345678);
    ASSERT_TRUE(derived.seek(2));
    assigned = derived;
    check(assigned);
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

TEST(ByteStreamTest, ClearsAndAppendsBuffers) {
    const std::vector<uint8_t> prefix{ 0x01, 0x02 };
    const std::vector<uint8_t> suffix{ 0x03, 0x04 };

    byte_stream::stream stream(prefix);
    stream.reserve(16);
    stream.append(suffix);

    EXPECT_EQ(stream.to_hex(true), "01 02 03 04");
    EXPECT_EQ(stream.data(), stream.buffer().data());

    stream.append(stream);
    EXPECT_EQ(stream.to_hex(true), "01 02 03 04 01 02 03 04");

    stream.set(stream.buffer(), 4);
    EXPECT_EQ(stream.to_hex(true), "01 02 03 04 01 02 03 04 01 02 03 04");

    stream.clear();
    EXPECT_TRUE(stream.empty());
    EXPECT_EQ(stream.position(), 0U);
}

TEST(ByteStreamTest, ConcatenationUsesCompleteBuffersAndPreservesLeftState) {
    byte_stream::stream left(std::vector<uint8_t>{ 0x01, 0x02 });
    byte_stream::stream right(std::vector<uint8_t>{ 0x03, 0x04 });
    left.set_endian(byte_stream::endian::big);
    ASSERT_TRUE(left.seek(1));
    ASSERT_TRUE(right.seek(2));

    const auto combined = left + right;

    EXPECT_EQ(combined.buffer(), (std::vector<uint8_t>{ 0x01, 0x02, 0x03, 0x04 }));
    EXPECT_EQ(combined.position(), 1U);
    EXPECT_EQ(combined.get_endian(), byte_stream::endian::big);
    EXPECT_EQ(right.position(), 2U);

    left += right;
    EXPECT_EQ(left.buffer(), combined.buffer());
    EXPECT_EQ(left.position(), 1U);
    EXPECT_EQ(left.get_endian(), byte_stream::endian::big);

    left += left;
    EXPECT_EQ(left.buffer(),
        (std::vector<uint8_t>{ 0x01, 0x02, 0x03, 0x04, 0x01, 0x02, 0x03, 0x04 }));
    EXPECT_EQ(left.position(), 1U);
}

TEST(ByteStreamTest, ProvidesReadOnlyIndexedAndRangeAccessToCompleteBuffer) {
    byte_stream::stream stream(std::vector<uint8_t>{ 0x10, 0x20, 0x30 });
    ASSERT_TRUE(stream.seek(2));

    static_assert(std::is_same_v<decltype(*stream.begin()), const uint8_t&>,
        "stream iterators must not permit buffer mutation");
    static_assert(std::is_same_v<decltype(stream[0]), const uint8_t&>,
        "indexed access must not permit buffer mutation");

    EXPECT_EQ(stream[0], 0x10);
    EXPECT_EQ(stream.at(2), 0x30);

    std::vector<uint8_t> visited;
    for (uint8_t byte : stream) {
        visited.push_back(byte);
    }
    EXPECT_EQ(visited, stream.buffer());
    EXPECT_EQ(stream.begin(), stream.cbegin());
    EXPECT_EQ(stream.end(), stream.cend());
    EXPECT_EQ(stream.position(), 2U);

    expect_byte_stream_error([&] { (void)stream.at(stream.size()); },
        byte_stream::byte_stream_errc::invalid_size);
    EXPECT_EQ(stream.position(), 2U);

    const byte_stream::stream empty;
    EXPECT_EQ(empty.begin(), empty.end());
}

TEST(ByteStreamTest, TransfersBufferOwnershipWithoutCopying) {
    byte_stream::stream stream;
    stream.set<uint16_t>(0x1234);
    const auto* original_data = stream.data();

    auto bytes = stream.take_buffer();

    EXPECT_EQ(bytes, (std::vector<uint8_t>{ 0x34, 0x12 }));
    EXPECT_EQ(bytes.data(), original_data);
    EXPECT_TRUE(stream.empty());
    EXPECT_EQ(stream.position(), 0U);
    EXPECT_EQ(stream.get_endian(), byte_stream::endian::little);
}

TEST(ByteStreamTest, SeekHandlesEndAndRejectsPastEndWithoutMoving) {
    byte_stream::stream stream(std::vector<uint8_t>{ 0x01, 0x02 });

    EXPECT_TRUE(stream.seek(stream.size()));
    EXPECT_TRUE(stream.eof());
    EXPECT_EQ(stream.position(), 2U);

    EXPECT_FALSE(stream.seek(stream.size() + 1));
    EXPECT_EQ(stream.position(), 2U);

    EXPECT_TRUE(stream.seek(1));
    EXPECT_EQ(stream.get<uint8_t>(), 0x02);
    EXPECT_TRUE(stream.eof());
}
