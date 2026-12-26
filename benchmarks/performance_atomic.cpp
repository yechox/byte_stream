#include "benchmark_support.hpp"
#include "byte_stream/byte_stream.hpp"

#include <memory_resource>
#include <vector>

namespace bench {
namespace {

template <typename Vector>
void measure_atomic(const char* name, Vector& output) {
    constexpr uint32_t count = 256;
    constexpr size_t rounds = 500000;
    byte_stream::stream input(count, 42);
    const auto result = measure([&] {
        uint64_t checksum = 0;
        for (size_t i = 0; i < rounds; ++i) {
            input.reset_position();
            input.get_to_atomic(output, count);
            checksum += output[i % count];
        }
        return checksum;
    });
    print_throughput(name, rounds * count, result);
}

} // namespace

void benchmark_atomic_reads() {
    std::vector<uint8_t> ordinary;
    // Keep both allocators equal even when benchmarking the old implementation.
    std::pmr::vector<uint8_t> stateful(std::pmr::get_default_resource());
    measure_atomic("atomic vector read", ordinary);
    measure_atomic("atomic PMR vector read", stateful);
}

} // namespace bench
