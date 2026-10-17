# byte_stream

**简体中文** | [English](README.en.md)

仅头文件的 C++17 二进制协议编解码库，无第三方运行时依赖，面向 Windows/Linux 和嵌入式 Linux。
支持大小端、非标准整数宽度、compact 整数、标准容器，以及宏/ADL/codec 自定义类型。

## 接入

将 `include` 加入头文件搜索路径，或使用 CMake 3.16+：

```cmake
add_subdirectory(byte_stream)
target_link_libraries(your_target PRIVATE byte_stream::byte_stream)
```

| 头文件 | 用途 |
| --- | --- |
| `byte_stream/byte_stream.hpp` | 持有 buffer 的 `stream`，支持容器和自定义类型，以异常报告错误 |
| `byte_stream/byte_io.hpp` | 非持有、零分配的 `byte_reader` / `byte_writer` / `byte_view`，支持禁用异常 |
| `byte_stream/byte_stream_utils.hpp` | 独立的数据转义和反转义工具 |

## 基本读写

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

默认小端，上例字节为 `34 12 c3 b2 a1`。用 `stream(endian::big)` 或 `set_endian()` 选择大端；
切换只影响后续操作。`n` 对整数/枚举表示字节数，对数组/容器表示元素数量。

| 操作 | 用法 |
| --- | --- |
| 追加、替换内容 | `s.set(value)`、`s = value`；替换后读取位置归零，保留字节序 |
| 读取标量 | `value = s.get<T>()`；整数、枚举、布尔和浮点数不使用 `get_to` |
| 原地读取复合对象 | `s.get_to(object)`；动态容器另传元素数量 |
| 精确解析 | `stream::parse<T>(bytes, endian)`；拒绝截断输入和尾随字节 |
| compact 整数 | `s.set_compact(value)`、`s.get_compact<T>()` |
| 预留和调整 buffer | `s.reserve(capacity)`、`s.resize(size, fill = 0)`、`s.clear()` |
| 创建填充 buffer | `stream(size_t{172}, 0)`；创建 172 个零字节 |
| 字节访问 | `s.buffer()`、`s.data()`、只读下标/迭代器；`s.take_buffer()` 转移所有权 |
| 读取位置 | `s.position()`、`s.seek(pos)`、`s.reset_position()`、`s.remaining()` |
| 十六进制 | `s.to_hex(true)`、`stream::from_hex("01 ab")`；转换完整 buffer |

## 容器

`set(container)` 不隐式写入长度，动态容器使用 `get_to(container, count)` 读取。
C 数组和 `std::array` 默认读写完整长度，也可指定前 N 个元素。
自带长度的字段使用下面的接口，并给解码指定上限：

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

支持顺序容器、`optional`、智能指针、`pair`、`tuple` 和 `variant`。
`variant` 中的动态容器必须用 `length_prefixed<Container, MaxCount>` 包装；
各类型的字节规则集中在 [DESIGN.md](DESIGN.md#wire-format)。

## 自定义类型与 packed 结构体

宏放在类型所在命名空间，按字段顺序编码；同一宏支持普通结构体和 packed 标量/C 标量数组：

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

宏支持 1～64 个字段，`(member, n)` 可指定宽度或数量。私有成员可在类内使用
`BYTE_STREAM_DEFINE_TYPE_INTRUSIVE`；两类宏均提供 `_ONLY_SERIALIZE` / `_ONLY_DESERIALIZE` 形式。
直接用 MSVC 编译时需要 `/Zc:preprocessor`，CMake target 已设置。

需要手写协议时，用下面的 ADL 函数替换宏（也可特化 `byte_stream_codec<T>`）：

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

标量按值写入、通过返回值赋值读取，不把 packed 成员传为普通标量引用。
`reading` 是普通浮点字段；`bytes` 默认读写全部 32 字节，整条记录编码为 41 字节。
多字节 packed C 数组在手写代码中应逐元素按值处理，或交给宏。
嵌套对象、`std::array` 和标准容器仍须满足自身对齐要求；详见 [对齐契约](DESIGN.md#packed-alignment)。

## 错误、所有权与零分配

`stream` 拥有 buffer，读写错误抛出 `byte_stream_error`，用 `code()` 获取错误类别；分配失败遵循标准容器行为。
普通复合读写失败可能留下部分结果。需要回滚时使用 `set_atomic`、`get_atomic<T>`、
`get_to_atomic` 或 `get_to_with_size_atomic`；目标原子读取要求默认构造和 `noexcept` 交换。

固定 buffer 场景使用 `byte_io.hpp`：操作为 `noexcept`，返回 `byte_stream_errc`，`ok` 表示成功。
调用者维护存储生命周期，`byte_reader::read(T&)` 的目标须自然对齐；见 [固定 buffer 示例](examples/fixed_buffer.cpp)。

## 示例与开发

- [基础读写](examples/basic.cpp)、[手写协议](examples/custom_protocol.cpp)、[类型宏](examples/macro_generated.cpp)、[packed 示例](examples/packed_record.cpp)。
- [行为与二进制编码格式约定](DESIGN.md)：所有权、失败语义、分配、对齐和编码规则。
- [贡献指南](CONTRIBUTING.md)：构建、测试、benchmark 和修改要求。

## 设计参考
本项目的自定义类型扩展接口参考了 [nlohmann/json](https://github.com/nlohmann/json) 的设计思路，包括通过 ADL 查找转换函数，以及使用侵入式和非侵入式宏生成转换函数。

[MIT 许可证](LICENSE)。
