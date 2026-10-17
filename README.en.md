# byte_stream

[Simplified Chinese](README.md) | **English**

A header-only C++17 binary protocol codec with no third-party runtime dependencies, targeting
Windows/Linux and embedded Linux. Supports both byte orders, nonstandard integer widths,
compact integers, standard containers, and custom types through macros, ADL, or codecs.

## Integration

Add `include` to your header search path, or use CMake 3.16+:

```cmake
add_subdirectory(byte_stream)
target_link_libraries(your_target PRIVATE byte_stream::byte_stream)
```

| Header | Purpose |
| --- | --- |
| `byte_stream/byte_stream.hpp` | Owning `stream`, containers and custom types; errors reported as exceptions |
| `byte_stream/byte_io.hpp` | Non-owning, allocation-free `byte_reader` / `byte_writer` / `byte_view`; supports disabled exceptions |
| `byte_stream/byte_stream_utils.hpp` | Independent byte escaping and unescaping utilities |

## Basic I/O

```cpp
#include "byte_stream/byte_stream.hpp"
#include <cstdint>

int main() {
    byte_stream::stream s;
    s.set<uint16_t>(0x1234);
    s.set<uint32_t>(0xA1B2C3, 3);
    const auto sequence = s.get<uint16_t>();
    const auto tag = s.get<uint32_t>(3);
    return sequence == 0x1234 && tag == 0xA1B2C3 ? 0 : 1;
}
```

The default is little-endian; the example produces `34 12 c3 b2 a1`. Use `stream(endian::big)` or
`set_endian()` for big-endian. Switching affects subsequent operations only.
`n` means bytes for integers/enums and elements for arrays/containers.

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
For a length-prefixed field, use these APIs and supply a decoding limit:

```cpp
#include "byte_stream/byte_stream.hpp"
#include <vector>

int main() {
    byte_stream::stream s;
    std::vector<uint16_t> values{1, 2, 3}, decoded;
    s.set_with_size(values);
    s.get_to_with_size(decoded, 1024);
    return decoded == values ? 0 : 1;
}
```

Sequential containers, `optional`, smart pointers, `pair`, `tuple`, and `variant` are supported.
Dynamic containers inside a `variant` must use `length_prefixed<Container, MaxCount>`.
See [DESIGN.md](DESIGN.md#wire-format) (Chinese) for each type's binary encoding.

## Custom types and packed structures

Place the macro in the type's namespace. It encodes fields in order and handles both ordinary
structures and packed scalar/C scalar array members:

```cpp
#include "byte_stream/byte_stream.hpp"
#include <cstdint>

#pragma pack(push, 1)
struct SampleRecord {
    uint8_t tag{};
    uint32_t sequence{};
    float reading{};
    uint8_t bytes[32]{};
};
#pragma pack(pop)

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

Scalar writes take values, and scalar reads return values for assignment, avoiding ordinary references
to packed scalar members. `reading` is an ordinary floating-point field;
`bytes` uses all 32 bytes by default, giving a 41-byte encoded record.
Handwritten codecs should process packed multibyte C arrays as indexed scalar values, or use macros.
Nested objects, `std::array`, and standard containers must still satisfy their own alignment requirements;
see the [alignment contract](DESIGN.md#packed-alignment) (Chinese).

## Errors, ownership, and allocation-free I/O

`stream` owns its buffer. I/O errors throw `byte_stream_error`; use `code()` for the error category.
Allocation failures follow standard container behavior. Failed composite reads/writes may leave partial
results. Use `set_atomic`, `get_atomic<T>`, `get_to_atomic`, or `get_to_with_size_atomic` for rollback;
atomic destination reads require default construction and `noexcept` swapping.

For fixed buffers, use `byte_io.hpp`: operations are `noexcept` and return `byte_stream_errc`, with `ok`
indicating success. The caller owns the storage; `byte_reader::read(T&)` requires an aligned destination.
See the [fixed-buffer example](examples/fixed_buffer.cpp).

## Examples and development

- [Basic I/O](examples/basic.cpp), [handwritten protocol](examples/custom_protocol.cpp), [macros](examples/macro_generated.cpp), [packed payload](examples/packed_record.cpp).
- [Behavior and binary encoding format](DESIGN.md) (Chinese): ownership, failure semantics, allocation, alignment, and encoding rules.
- [Contributing](CONTRIBUTING.md) (Chinese): builds, tests, benchmarks, and change requirements.

## Design references

The custom type extension interface in this project draws on the design of [nlohmann/json](https://github.com/nlohmann/json),
including ADL-based lookup of conversion functions and intrusive and non-intrusive macros that generate conversion functions.

[MIT license](LICENSE).
