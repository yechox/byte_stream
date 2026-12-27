#include "byte_stream/byte_stream.hpp"

#include <gtest/gtest.h>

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
