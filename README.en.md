# byte_stream

[Simplified Chinese](README.md) | **English**

A header-only C++17 binary protocol codec with no third-party runtime dependencies, targeting
Windows/Linux and embedded Linux. Supports both byte orders, nonstandard integer widths,
compact integers, standard containers, and custom types through macros, ADL, or codecs.

[Changelog](CHANGELOG.en.md)

## Choose an interface

| Header | Purpose |
| --- | --- |
| `byte_stream/byte_stream.hpp` | Owning `stream`, containers and custom types; errors reported as exceptions |
| `byte_stream/byte_io.hpp` | Non-owning, allocation-free `byte_reader` / `byte_writer` / `byte_view`; supports disabled exceptions |
| `byte_stream/byte_stream_utils.hpp` | Independent byte escaping and unescaping utilities |

For fixed buffers or builds without exceptions, start with [fixed_buffer.cpp](examples/fixed_buffer.cpp). The walkthrough below uses `stream`.

## Integration

Download `byte_stream-<version>.zip` or `byte_stream-<version>.tar.gz` from [Releases](https://github.com/yechox/byte_stream/releases), extract it, and add `include` to your header search path. Both archives contain only the headers and `LICENSE`.

To use `add_subdirectory` with CMake 3.16+, place the full source tree in a `byte_stream/` subdirectory and add the following after defining your application target `your_target`.

```cmake
add_subdirectory(byte_stream)
target_link_libraries(your_target PRIVATE byte_stream::byte_stream)
```

## Encode and decode a 6-byte message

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

## Errors, ownership, and allocation-free I/O

`stream` owns its buffer. I/O errors throw `byte_stream_error`; use `code()` for the error category.
`get_to_with_size` restores the read position on failure. Element-wise decoding can leave partial results even in a `std::vector`.
Allocation failures follow standard container behavior. Failed composite reads/writes may leave partial
results. Use `set_atomic`, `get_atomic<T>`, `get_to_atomic`, or `get_to_with_size_atomic` for rollback;
atomic destination reads require default construction and `noexcept` swapping.
Standard containers passed directly retain their allocators. Custom wrappers must ensure that their
members can safely swap with the corresponding members of the temporary object.

Use `get<bool>()` for strict boolean fields. For compatibility, `get_compact<bool>()` treats nonzero compact uint8 values as true.
For fixed buffers, use `byte_io.hpp`: operations are `noexcept` and return `byte_stream_errc`, with `ok`
indicating success. The caller owns the storage; `byte_reader::read(T&)` requires an aligned destination.
See the [fixed-buffer example](examples/fixed_buffer.cpp).

## Examples and development

- [Basic I/O](examples/basic.cpp), [handwritten protocol](examples/custom_protocol.cpp), [macros](examples/macro_generated.cpp).
- [Behavior and binary encoding format](DESIGN.md) (Chinese): ownership, failure semantics, allocation, alignment, and encoding rules.
- [Contributing](CONTRIBUTING.md) (Chinese): builds, tests, benchmarks, and change requirements.

## Design references

The custom type extension interface in this project draws on the design of [nlohmann/json](https://github.com/nlohmann/json),
including ADL-based lookup of conversion functions and intrusive and non-intrusive macros that generate conversion functions.

## License

This project is licensed under the [MIT License](LICENSE).
