#include "byte_stream/byte_stream.hpp"

#include <gtest/gtest.h>
#include <list>
#include <limits>
#include <memory_resource>
#include <unordered_set>

namespace {

class tracking_resource final : public std::pmr::memory_resource {
public:
    std::unordered_set<void*> live;
    bool reject = false;
    size_t allocation_limit = (std::numeric_limits<size_t>::max)();

private:
    void* do_allocate(size_t bytes, size_t alignment) override {
        if (reject || live.size() >= allocation_limit) {
            throw std::bad_alloc();
        }
        auto* ptr = std::pmr::new_delete_resource()->allocate(bytes, alignment);
        live.insert(ptr);
        return ptr;
    }

    void do_deallocate(void* ptr, size_t bytes, size_t alignment) override {
        EXPECT_EQ(live.erase(ptr), 1u);
        std::pmr::new_delete_resource()->deallocate(ptr, bytes, alignment);
    }

    bool do_is_equal(const memory_resource& other) const noexcept override {
        return this == &other;
    }
};

template <typename T>
struct pool_allocator {
    using value_type = T;
    std::pmr::memory_resource* resource = std::pmr::get_default_resource();

    pool_allocator() = default;
    explicit pool_allocator(std::pmr::memory_resource* pool) : resource(pool) {}

    template <typename U>
    pool_allocator(const pool_allocator<U>& other) noexcept : resource(other.resource) {}

    T* allocate(size_t count) {
        return std::pmr::polymorphic_allocator<T>(resource).allocate(count);
    }

    void deallocate(T* ptr, size_t count) noexcept {
        std::pmr::polymorphic_allocator<T>(resource).deallocate(ptr, count);
    }

    template <typename U>
    bool operator==(const pool_allocator<U>& other) const noexcept {
        return resource == other.resource;
    }

    template <typename U>
    bool operator!=(const pool_allocator<U>& other) const noexcept {
        return !(*this == other);
    }
};

TEST(AtomicAllocator, PmrRead) {
    tracking_resource pool;
    {
        std::pmr::vector<uint8_t> output({7, 8}, &pool);
        byte_stream::stream input(std::vector<uint8_t>{42});
        input.get_to_atomic(output, 1);
        ASSERT_EQ(output.size(), 1u);
        EXPECT_EQ(output.front(), 42);
        EXPECT_EQ(input.position(), 1u);
        EXPECT_EQ(output.get_allocator().resource(), &pool);
        EXPECT_EQ(pool.live.count(output.data()), 1u);
    }
    EXPECT_TRUE(pool.live.empty());
}

TEST(AtomicAllocator, NonPropagatingSizedRead) {
    tracking_resource pool;
    {
        std::vector<uint8_t, pool_allocator<uint8_t>> output({7, 8}, pool_allocator<uint8_t>(&pool));
        byte_stream::stream input(std::vector<uint8_t>{1, 42});
        input.get_to_with_size_atomic(output, 1);
        ASSERT_EQ(output.size(), 1u);
        EXPECT_EQ(output.front(), 42);
        EXPECT_EQ(input.position(), 2u);
        EXPECT_EQ(output.get_allocator().resource, &pool);
        EXPECT_EQ(pool.live.count(output.data()), 1u);
    }
    EXPECT_TRUE(pool.live.empty());
}

TEST(AtomicAllocator, FailurePreservesDestinationAndPosition) {
    for (bool sized : {false, true}) {
        tracking_resource pool;
        std::pmr::vector<uint8_t> output({7, 8}, &pool);
        const auto* storage = output.data();
        byte_stream::stream input(std::vector<uint8_t>{0, 2, 42});
        const size_t start = sized ? 1u : 2u;
        ASSERT_TRUE(input.seek(start));
        const auto read = [&] {
            if (sized) {
                input.get_to_with_size_atomic(output, 2);
            }
            else {
                input.get_to_atomic(output, 2);
            }
        };
        const auto check_unchanged = [&] {
            EXPECT_EQ(input.position(), start);
            EXPECT_EQ(output.get_allocator().resource(), &pool);
            EXPECT_EQ(output.data(), storage);
            EXPECT_EQ(output, (std::pmr::vector<uint8_t>{7, 8}));
        };

        try {
            read();
            FAIL() << "expected truncated input";
        }
        catch (const byte_stream::byte_stream_error& error) {
            EXPECT_EQ(error.code(), byte_stream::byte_stream_errc::insufficient_data);
        }
        check_unchanged();

        input.set(uint8_t{43});
        pool.reject = true;
        EXPECT_THROW(read(), std::bad_alloc);
        check_unchanged();
        pool.reject = false;
        read();
        EXPECT_EQ(output, (std::pmr::vector<uint8_t>{42, 43}));
        EXPECT_EQ(input.position(), input.size());
    }
}

TEST(AtomicAllocator, PartialListAllocationIsReleasedBeforeRetry) {
    tracking_resource pool;
    {
        std::pmr::list<uint8_t> output({7}, &pool);
        const auto original = pool.live;
        // Allow the temporary list to allocate before rejecting a later node.
        pool.allocation_limit = original.size() + 2;
        byte_stream::stream input(std::vector<uint8_t>{0, 4, 1, 2, 3, 4});
        ASSERT_TRUE(input.seek(1));
        EXPECT_THROW(input.get_to_with_size_atomic(output, 4), std::bad_alloc);
        EXPECT_EQ(pool.live, original);
        EXPECT_EQ(input.position(), 1u);
        ASSERT_EQ(output.size(), 1u);
        EXPECT_EQ(output.front(), 7);
        EXPECT_EQ(output.get_allocator().resource(), &pool);

        pool.allocation_limit = (std::numeric_limits<size_t>::max)();
        input.get_to_with_size_atomic(output, 4);
        EXPECT_EQ(output, (std::pmr::list<uint8_t>{1, 2, 3, 4}));
        EXPECT_TRUE(input.eof());
    }
    EXPECT_TRUE(pool.live.empty());
}

} // namespace
