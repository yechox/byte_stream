# byte_stream

**简体中文** | [English](README.en.md)

仅头文件的 C++17 二进制协议编解码库，无第三方运行时依赖，面向 Windows/Linux 和嵌入式 Linux。
支持大小端、非标准整数宽度、compact 整数、标准容器，以及宏/ADL/codec 自定义类型。

[版本记录](CHANGELOG.md)

## 选择接口

| 头文件 | 用途 |
| --- | --- |
| `byte_stream/byte_stream.hpp` | 持有 buffer 的 `stream`，支持容器和自定义类型，以异常报告错误 |
| `byte_stream/byte_io.hpp` | 非持有、零分配的 `byte_reader` / `byte_writer` / `byte_view`，支持禁用异常 |
| `byte_stream/byte_stream_utils.hpp` | 独立的数据转义和反转义工具 |

固定缓冲区或禁用异常的项目可以直接从 [fixed_buffer.cpp](examples/fixed_buffer.cpp) 开始。下面用 `stream` 演示读写。

## 接入

从 [Releases](https://github.com/yechox/byte_stream/releases) 下载 `byte_stream-<版本>.zip` 或 `byte_stream-<版本>.tar.gz`，解压后将 `include` 加入头文件搜索路径。两个附件都只包含头文件和 `LICENSE`。

如需使用 CMake 3.16+ 的 `add_subdirectory`，请将完整源码放在 `byte_stream/` 子目录中，在创建应用目标 `your_target` 后添加以下配置。

```cmake
add_subdirectory(byte_stream)
target_link_libraries(your_target PRIVATE byte_stream::byte_stream)
```

## 读写一条 6 字节报文

在仓库根目录用 GCC 编译并运行 [basic.cpp](examples/basic.cpp)。

```bash
g++ -std=c++17 -Iinclude examples/basic.cpp -o basic
./basic
```

```text
encoded: 01 34 12 c3 b2 a1
version=0x1 sequence=0x1234 device_id=0xa1b2c3
```

报文按顺序写入版本号、序列号和设备 ID。下面的简化版用返回值检查解码结果。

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

- **字段宽度**。设备 ID 用 `uint32_t` 保存，协议只占 3 字节，所以读写两端都传 `3`。默认小端，`0xA1B2C3` 编码为 `c3 b2 a1`。
- **读取位置**。`set` 追加字节，读取位置仍为 0。三次 `get` 后位置依次为 1、3、6。要重读整条报文，调用 `s.reset_position()`。
- **大端协议**。将声明改为 `byte_stream::stream s(byte_stream::endian::big);`，结果为 `01 12 34 a1 b2 c3`。中途调用 `s.set_endian(byte_stream::endian::big)` 只影响后续操作。

## 常用操作速查

宽度参数 `n` 对整数和枚举表示字节数，对数组和容器表示元素个数。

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
下面的字段自带长度，编码为 `02 34 12 78 56`。开头的 `02` 表示两个元素，解码上限 `1024` 也按元素计数。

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

支持顺序容器、`optional`、智能指针、`pair`、`tuple` 和 `variant`。
`variant` 中的动态容器必须用 `length_prefixed<Container, MaxCount>` 包装；
各类型的字节规则集中在 [DESIGN.md](DESIGN.md#wire-format)。

## 自定义类型

将宏放在类型所在的命名空间，按协议规定的顺序列出字段。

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

两种写法的编码结果相同。前三个字段分别占 1、4、4 字节，数组默认写入全部 32 字节，共 41 字节。

## 错误、所有权与零分配

`stream` 拥有 buffer，读写错误抛出 `byte_stream_error`，用 `code()` 获取错误类别；分配失败遵循标准容器行为。
`get_to_with_size` 失败会恢复读取位置。逐元素解码时，即使目标是 `std::vector`，也可能已写入部分元素。
普通复合读写失败可能留下部分结果。需要回滚时使用 `set_atomic`、`get_atomic<T>`、
`get_to_atomic` 或 `get_to_with_size_atomic`；目标原子读取要求默认构造和 `noexcept` 交换。
直接传入的标准容器保留其分配器。自定义包装类型须自行保证成员能与临时对象的对应成员安全交换。

严格布尔字段应使用 `get<bool>()`。兼容接口 `get_compact<bool>()` 将非零的 compact 字节值视为真。
固定 buffer 场景使用 `byte_io.hpp`：操作为 `noexcept`，返回 `byte_stream_errc`，`ok` 表示成功。
调用者维护存储生命周期，`byte_reader::read(T&)` 的目标须自然对齐；见 [固定 buffer 示例](examples/fixed_buffer.cpp)。

## 示例与开发

- [基础读写](examples/basic.cpp)、[手写协议](examples/custom_protocol.cpp)、[类型宏](examples/macro_generated.cpp)。
- [行为与二进制编码格式约定](DESIGN.md)：所有权、失败语义、分配、对齐和编码规则。
- [贡献指南](CONTRIBUTING.md)：构建、测试、benchmark 和修改要求。

## 设计参考

本项目的自定义类型扩展接口参考了 [nlohmann/json](https://github.com/nlohmann/json) 的设计思路，包括通过 ADL 查找转换函数，以及使用侵入式和非侵入式宏生成转换函数。

## 许可证

本项目采用 [MIT 许可证](LICENSE)。
