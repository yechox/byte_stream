# byte_stream

[Simplified Chinese](README.md) | **English**

[![CI](https://github.com/yechox/byte_stream/actions/workflows/ci.yml/badge.svg)](https://github.com/yechox/byte_stream/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/yechox/byte_stream)](https://github.com/yechox/byte_stream/releases)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C)](https://en.cppreference.com/w/cpp/17)
![Header Only](https://img.shields.io/badge/header--only-yes-brightgreen)
[![License](https://img.shields.io/github/license/yechox/byte_stream)](LICENSE)

`byte_stream` is a header-only C++17 binary protocol library with no third-party runtime dependencies. Use it for device communication, serial messages, and binary files on Windows, Linux, and embedded Linux.

- **Control the wire format.** Choose byte order, integer widths, field order, and compact integer encoding.
- **Reuse C++ types.** Encode standard containers and adapt existing structs with macros, ADL, or codecs.
- **Choose storage and error handling.** Use atomic operations for rollback on a dynamic buffer or use fixed storage without allocations or exceptions.

[Changelog](CHANGELOG.en.md) · [Integration](#integration) · [Quick start](#quick-start) · [Reference](#quick-reference) · [Containers](#containers) · [Custom types](#custom-types) · [Fixed buffers](#fixed-buffers) · [Errors](#error-handling) · [Byte utilities](#byte-utilities)

## Integration

Download `byte_stream-<version>.zip` or `byte_stream-<version>.tar.gz` from [Releases](https://github.com/yechox/byte_stream/releases), extract it, and add `include` to your header search path. Both archives contain only the headers and `LICENSE`.

To use `add_subdirectory` with CMake 3.16+, place the full source tree in a `byte_stream/` subdirectory and add the following after defining your application target `your_target`.

```cmake
add_subdirectory(byte_stream)
target_link_libraries(your_target PRIVATE byte_stream::byte_stream)
```

## Choose an interface

| Header | Purpose |
| --- | --- |
| `byte_stream/byte_stream.hpp` | Owning `stream`, containers and custom types; errors reported as exceptions |
| `byte_stream/byte_io.hpp` | `byte_reader` / `byte_writer` borrow fixed storage and return error codes. Use scalars, compact integers, raw bytes and views without allocations or exceptions |
| `byte_stream/byte_stream_utils.hpp` | Independent byte escaping and unescaping utilities |

For fixed buffers or builds without exceptions, start with [fixed_buffer.cpp](examples/fixed_buffer.cpp). The walkthrough below uses `stream`.

## Quick start

This 6-byte message carries three fields. Offsets start at zero.

| Offset | Field | Type | Little-endian bytes | Big-endian bytes |
| --- | --- | --- | --- | --- |
| 0 | Version | `uint8_t` | `01` | `01` |
| 1 | Sequence | `uint16_t` | `34 12` | `12 34` |
| 3 | Device ID | `uint32_t` | `c3 b2 a1` | `a1 b2 c3` |

From the repository root, build and run [basic.cpp](examples/basic.cpp) with GCC.

```bash
g++ -std=c++17 -Iinclude examples/basic.cpp -o basic
./basic
```

```text
encoded: 01 34 12 c3 b2 a1
version=0x1 sequence=0x1234 device_id=0xa1b2c3
```

The message contains a version, a sequence number, and a device ID, in that order. Here is the core of the example.

```cpp
#include "byte_stream/byte_stream.hpp"
#include <cstdint>

int main() {
    byte_stream::stream s;
    s.set<uint8_t>(0x01);
    s.set<uint16_t>(0x1234);
    s.set<uint32_t>(0xA1B2C3, 3);

    const auto version = s.get<uint8_t>();
    const auto sequence = s.get<uint16_t>();
    const auto device_id = s.get<uint32_t>(3);
    return version == 1 && sequence == 0x1234 && device_id == 0xA1B2C3 ? 0 : 1;
}
```

- **Field width**. The device ID fits in a `uint32_t` but occupies 3 bytes on the wire. Pass `3` on both write and read. The default little-endian order encodes `0xA1B2C3` as `c3 b2 a1`.
- **Read position**. Appending with `set` leaves the read position at 0. The three calls to `get` advance it to 1, 3, and 6. Call `s.reset_position()` to read the message again.
- **Big-endian protocols**. Declare `byte_stream::stream s(byte_stream::endian::big);` to produce `01 12 34 a1 b2 c3`. Calling `s.set_endian(byte_stream::endian::big)` midway affects subsequent operations only.

## Quick reference

For integers and enums, `n` counts bytes. For arrays and containers, it counts elements.

| Operation | Usage |
| --- | --- |
| Append or replace contents | `s.set(value)`, `s = value`; replacement resets the read position and preserves byte order |
| Read a scalar | `value = s.get<T>()`; integers, enums, booleans and floats do not use `get_to` |
| Read a composite object in place | `s.get_to(object)`; dynamic containers also require an element count |
| Parse exactly one value | `stream::parse<T>(bytes, endian)`; rejects truncated input and trailing bytes |
| Compact integers | `s.set_compact(value)`, `s.get_compact<T>()` |
| Manage buffer capacity/size | `s.reserve(capacity)`, `s.resize(size, fill = 0)`, `s.clear()` |
| Create a filled buffer | `stream(size_t{172}, 0)` creates 172 zero bytes |
| Access bytes | `s.buffer()`, `s.data()`, read-only indexing/iteration; `s.take_buffer()` transfers ownership |
| Read position | `s.position()`, `s.seek(pos)`, `s.reset_position()`, `s.remaining()` |
| Hex conversion | `s.to_hex(true)`, `stream::from_hex("01 ab")`; operates on the complete buffer |

## Containers

`set(container)` does not add a length; read dynamic containers with `get_to(container, count)`.
C arrays and `std::array` use their full extent by default, or an explicit count for the first N elements.
The length-prefixed example below encodes to `02 34 12 78 56`. The prefix `02` counts two elements.
The decoding limit of `1024` also counts elements.

```cpp
#include "byte_stream/byte_stream.hpp"
#include <vector>

int main() {
    byte_stream::stream s;
    std::vector<uint16_t> values{0x1234, 0x5678}, decoded;
    s.set_with_size(values);
    s.get_to_with_size(decoded, 1024);
    return decoded == values ? 0 : 1;
}
```

| Write | Little-endian bytes | Read |
| --- | --- | --- |
| `s.set(values)` | `34 12 78 56` | `s.get_to(decoded, 2)` |
| `s.set_with_size(values)` | `02 34 12 78 56` | `s.get_to_with_size(decoded, 1024)` |

For external input, set a protocol-specific element limit and validate versions and field values.

Sequential containers, `optional`, smart pointers, `pair`, `tuple`, and `variant` are supported.
Dynamic containers inside a `variant` must use `length_prefixed<Container, MaxCount>`.
See [DESIGN.md](DESIGN.md#wire-format) (Chinese) for each type's binary encoding.

## Custom types

Place the macro in the same namespace as the type. List the fields in the order they appear on the wire.

```cpp
#include "byte_stream/byte_stream.hpp"
#include <cstdint>

struct SampleRecord {
    uint8_t tag{};
    uint32_t sequence{};
    float reading{};
    uint8_t bytes[32]{};
};

BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE(SampleRecord, tag, sequence, reading, bytes)

int main() {
    SampleRecord p{};
    p.sequence = 42;
    byte_stream::stream s;
    s.set(p);
    const auto decoded = s.get<SampleRecord>();
    return decoded.sequence == 42 && s.size() == 41 ? 0 : 1;
}
```

Macros accept 1–64 fields; `(member, n)` specifies a width or count. Use
`BYTE_STREAM_DEFINE_TYPE_INTRUSIVE` inside the class for private members.
Both forms have `_ONLY_SERIALIZE` / `_ONLY_DESERIALIZE` variants.
Direct MSVC builds require `/Zc:preprocessor`; the CMake target sets it automatically.

For a handwritten protocol, replace the macro with these ADL functions
(or specialize `byte_stream_codec<T>`):

```cpp
void to_byte_stream(byte_stream::stream& s, const SampleRecord& p) {
    s.set(p.tag);
    s.set(p.sequence);
    s.set(p.reading);
    s.set(p.bytes);
}

void from_byte_stream(const byte_stream::stream& s, SampleRecord& p) {
    p.tag = s.get<uint8_t>();
    p.sequence = s.get<uint32_t>();
    p.reading = s.get<float>();
    s.get_to(p.bytes);
}
```

Both versions encode the same 41 bytes. The first three fields occupy 1, 4, and 4 bytes, and the array contributes all 32 bytes.

### Exact parsing

Use `get<T>()` for successive objects. For a single complete message, `parse<T>()` rejects truncation and trailing bytes. The device ID below takes three bytes on the wire. Struct padding is omitted.

```cpp
#include "byte_stream/byte_stream.hpp"
#include <cstdint>

struct SensorPacket {
    uint8_t version{};
    uint32_t device_id{};
    uint16_t temperature{};
    uint16_t humidity{};
};

BYTE_STREAM_DEFINE_TYPE_NON_INTRUSIVE(
    SensorPacket, version, (device_id, 3), temperature, humidity)

int main() {
    byte_stream::stream s;
    s.set(SensorPacket{1, 0xA1B2C3, 230, 650});
    const auto p = byte_stream::stream::parse<SensorPacket>(s.buffer());
    return s.size() == 8 && p.version == 1 && p.device_id == 0xA1B2C3 &&
           p.temperature == 230 && p.humidity == 650 ? 0 : 1;
}
```

## Fixed buffers

[This example](examples/fixed_buffer.cpp) uses a local array. `writer.view()` covers only the written bytes. Scalar operations are `noexcept` and return `ok` on success. A failed operation leaves its cursor and scalar destination unchanged.

```cpp
#include "byte_stream/byte_io.hpp"

#include <array>
#include <cstdint>

int main() {
    std::array<uint8_t, 32> storage{};
    byte_stream::byte_writer writer(storage.data(), storage.size());
    if (writer.write<uint16_t>(0x1234) != byte_stream::byte_stream_errc::ok ||
        writer.write<uint32_t>(0x00A1B2C3, 3) != byte_stream::byte_stream_errc::ok) {
        return 1;
    }

    byte_stream::byte_reader reader(writer.view());
    uint16_t sequence = 0;
    uint32_t device_id = 0;
    if (reader.read(sequence) != byte_stream::byte_stream_errc::ok ||
        reader.read(device_id, 3) != byte_stream::byte_stream_errc::ok) {
        return 2;
    }
    return sequence == 0x1234 && device_id == 0x00A1B2C3 ? 0 : 3;
}
```

## Error handling

`stream` reports codec errors with `byte_stream_error`, derived from `std::runtime_error`. Branch on `code()` and use `what()` for diagnostics. Allocation failures and exceptions from custom codecs can propagate directly.

### Handling truncated input

In the [atomic read example](examples/atomic_read.cpp), `02` announces two `uint16_t` values but only one follows. After catching the expected error, the example checks that the position is still 0 and the destination still holds `{42}`.

```cpp
#include "byte_stream/byte_stream.hpp"

#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    using namespace byte_stream;
    stream s(stream::from_hex("02 34 12"));
    std::vector<std::uint16_t> values{42};

    try {
        s.get_to_with_size_atomic(values, 1024);
    } catch (const byte_stream_error& e) {
        if (e.code() != byte_stream_errc::insufficient_data) {
            std::cerr << e.what() << '\n';
            return 1;
        }
        return s.position() == 0 && values == std::vector<std::uint16_t>{42} ? 0 : 2;
    }
    return 3;
}
```

### Common error codes

| [Code](include/byte_stream/byte_stream_types.hpp) | Meaning |
| --- | --- |
| `insufficient_data` | Too few input bytes |
| `insufficient_space` | Too little output space |
| `invalid_size` | Invalid width or length |
| `invalid_value` | Invalid field value |
| `missing_element_count` | Missing dynamic container count |
| `non_canonical_encoding` | Noncanonical encoding |

Use `get<bool>()` to enforce `00` or `01`. On `stream`, `get_compact<bool>()` treats any nonzero value as true.

### State after failure

| Operation | On composite codec failure |
| --- | --- |
| `set` | Some fields may have been appended |
| `set_atomic`, `set_with_size` | Restores length only, leaving any edits to old bytes intact |
| `get`, `get_to` | Cursor may advance or destination may change |
| `get_atomic<T>` | Restores cursor |
| `get_to_with_size` | Restores cursor, but element reads may have changed the destination |
| `get_to_atomic`, `get_to_with_size_atomic` | Cursor and destination remain unchanged |

Atomic operations provide rollback. Concurrent access to one stream still requires external synchronization. Atomic destination reads require default construction and `noexcept` swap. Temporaries may allocate. Standard containers passed directly retain their allocator. Custom wrappers must ensure their members can be swapped safely.

## Buffer lifetime

- `stream` owns its storage. Refresh pointers and views after reallocation. `take_buffer()` transfers ownership, empties the stream and resets its position while retaining byte order.
- `byte_view`, `byte_reader` and `byte_writer` borrow storage. Keep it alive at a stable address. The destination of `read(T&)` must be naturally aligned.

## Byte utilities

`stream::from_hex("01 34 12")` returns a byte vector you can pass to the `stream` constructor. `s.to_hex(true)` formats the entire buffer.

The [escaping example](examples/escape_bytes.cpp) encodes `01 c0 02 db 03` as `01 db dc 02 db dd 03` and decodes it with the same rules. Unknown or incomplete escape sequences throw `byte_stream_error`.

```cpp
#include "byte_stream/byte_stream_utils.hpp"

#include <array>
#include <cstdint>
#include <vector>

int main() {
    using utils = byte_stream::byte_stream_utils;
    const std::array<utils::byte_escape_rule, 2> rules{ {
        { 0xC0, { 0xDB, 0xDC } },
        { 0xDB, { 0xDB, 0xDD } },
    } };
    const std::vector<std::uint8_t> data{0x01, 0xC0, 0x02, 0xDB, 0x03};
    const auto encoded = utils::escape_bytes(data, rules);
    const std::vector<std::uint8_t> expected{0x01, 0xDB, 0xDC, 0x02, 0xDB, 0xDD, 0x03};
    return encoded == expected && utils::unescape_bytes(encoded, rules) == data ? 0 : 1;
}
```

## Examples and development

- [Basic I/O](examples/basic.cpp), [handwritten protocol](examples/custom_protocol.cpp), [macros](examples/macro_generated.cpp).
- [Behavior and binary encoding format](DESIGN.md) (Chinese): ownership, failure semantics, allocation, alignment, and encoding rules.
- [Contributing](CONTRIBUTING.md) (Chinese): builds, tests, benchmarks, and change requirements.
- [Unit tests](tests/), [fuzz targets](fuzz/), [benchmarks](benchmarks/) and [performance comparison](benchmarks/compare.py).

## Design references

The custom type extension interface in this project draws on the design of [nlohmann/json](https://github.com/nlohmann/json),
including ADL-based lookup of conversion functions and intrusive and non-intrusive macros that generate conversion functions.

## License

This project is licensed under the [MIT License](LICENSE).
