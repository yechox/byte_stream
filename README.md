# byte_stream

**简体中文** | [English](README.en.md)

[![CI](https://github.com/yechox/byte_stream/actions/workflows/ci.yml/badge.svg)](https://github.com/yechox/byte_stream/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/yechox/byte_stream)](https://github.com/yechox/byte_stream/releases)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C)](https://en.cppreference.com/w/cpp/17)
![Header Only](https://img.shields.io/badge/header--only-yes-brightgreen)
[![License](https://img.shields.io/github/license/yechox/byte_stream)](LICENSE)

`byte_stream` 是仅头文件的 C++17 二进制协议编解码库，无第三方运行时依赖。适用于 Windows、Linux 和嵌入式 Linux 上的设备通信、串口报文和二进制文件解析。

- **控制字节布局**。指定大小端、整数宽度和字段顺序，也可用 compact 编码变长整数。
- **复用 C++ 类型**。支持标准容器，可通过宏、ADL 或 codec 适配已有结构体。
- **选择内存和错误处理方式**。动态缓冲区提供可回滚的原子读写，固定缓冲区支持零分配和禁用异常。

[版本记录](CHANGELOG.md) · [接入](#接入) · [快速入门](#快速入门) · [速查](#常用操作速查) · [容器](#容器) · [自定义类型](#自定义类型) · [固定缓冲区](#固定缓冲区) · [错误处理](#错误处理) · [字节工具](#字节工具)

## 接入

从 [Releases](https://github.com/yechox/byte_stream/releases) 下载 `byte_stream-<版本>.zip` 或 `byte_stream-<版本>.tar.gz`，解压后将 `include` 加入头文件搜索路径。两个附件都只包含头文件和 `LICENSE`。

如需使用 CMake 3.16+ 的 `add_subdirectory`，请将完整源码放在 `byte_stream/` 子目录中，在创建应用目标 `your_target` 后添加以下配置。

```cmake
add_subdirectory(byte_stream)
target_link_libraries(your_target PRIVATE byte_stream::byte_stream)
```

## 选择接口

| 头文件 | 用途 |
| --- | --- |
| `byte_stream/byte_stream.hpp` | 持有 buffer 的 `stream`，支持容器和自定义类型，以异常报告错误 |
| `byte_stream/byte_io.hpp` | `byte_reader` / `byte_writer` 借用固定存储，零分配，返回错误码，支持禁用异常。适用于标量、compact、原始字节和视图 |
| `byte_stream/byte_stream_utils.hpp` | 独立的数据转义和反转义工具 |

固定缓冲区或禁用异常的项目可以直接从 [fixed_buffer.cpp](examples/fixed_buffer.cpp) 开始。下面用 `stream` 演示读写。

## 快速入门

这条 6 字节报文包含三个字段，偏移量从 0 开始。

| 偏移 | 字段 | 类型 | 小端字节 | 大端字节 |
| --- | --- | --- | --- | --- |
| 0 | 版本 | `uint8_t` | `01` | `01` |
| 1 | 序列号 | `uint16_t` | `34 12` | `12 34` |
| 3 | 设备 ID | `uint32_t` | `c3 b2 a1` | `a1 b2 c3` |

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

| 写入 | 小端字节 | 读取 |
| --- | --- | --- |
| `s.set(values)` | `34 12 78 56` | `s.get_to(decoded, 2)` |
| `s.set_with_size(values)` | `02 34 12 78 56` | `s.get_to_with_size(decoded, 1024)` |

处理外部输入时，按协议设置元素数量上限，并校验版本号和字段取值。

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

### 精确解析

从连续数据流逐个读取对象时用 `get<T>()`。如果报文只能包含一个对象，使用 `parse<T>()` 拒绝截断或尾随字节。下面的设备 ID 只占 3 字节，结构体填充不会写入报文。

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

## 固定缓冲区

[这个示例](examples/fixed_buffer.cpp)使用栈上数组，`writer.view()` 只覆盖已写入的字节。标量读写为 `noexcept`，成功返回 `ok`，失败不推进该次操作的游标，也不修改标量读取目标。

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

## 错误处理

`stream` 通过 `byte_stream_error`（继承 `std::runtime_error`）报告编解码错误。用 `code()` 判断类别，`what()` 获取说明。标准库分配异常和自定义 codec 的异常可以直接传播。

### 捕获截断输入

[原子读取示例](examples/atomic_read.cpp)中的 `02` 表示两个 `uint16_t`，但后面只有一个。示例捕获预期错误后，检查游标仍为 0、目标仍为 `{42}`。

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

### 常见错误码

| [错误码](include/byte_stream/byte_stream_types.hpp) | 含义 |
| --- | --- |
| `insufficient_data` | 输入不足 |
| `insufficient_space` | 输出空间不足 |
| `invalid_size` | 字段宽度或长度无效 |
| `invalid_value` | 字段值无效 |
| `missing_element_count` | 未提供动态容器元素数量 |
| `non_canonical_encoding` | 编码形式不规范 |

严格布尔字段用 `get<bool>()` 检查 `00` 和 `01`。`stream` 的 `get_compact<bool>()` 将非零值视为真。

### 失败后保留哪些状态

| 操作 | 复合编解码失败时 |
| --- | --- |
| `set` | 可能已追加部分字段 |
| `set_atomic`、`set_with_size` | 恢复原长度，无法撤销对旧字节的改写 |
| `get`、`get_to` | 可能已推进游标或修改目标 |
| `get_atomic<T>` | 恢复游标 |
| `get_to_with_size` | 恢复游标，逐元素解码可能已修改目标 |
| `get_to_atomic`、`get_to_with_size_atomic` | 游标和目标均不变 |

原子操作用于失败回滚。同一流的并发访问仍需外部同步。目标原子读取需要默认构造和 `noexcept` 交换，临时对象可能增加分配。直接传入的标准容器保留分配器，自定义包装类型须保证成员可安全交换。

## 缓冲区与生命周期

- `stream` 持有存储。重新分配后应重新获取 `data()` 和视图。`take_buffer()` 转移所有权，清空源流并重置位置，保留字节序。
- `byte_view`、`byte_reader` 和 `byte_writer` 借用存储。使用期间须保持存储有效且地址稳定。`read(T&)` 的目标须自然对齐。

## 字节工具

`stream::from_hex("01 34 12")` 返回字节向量，可传给 `stream` 构造函数。`s.to_hex(true)` 转换整个缓冲区。

[转义示例](examples/escape_bytes.cpp)将 `01 c0 02 db 03` 编为 `01 db dc 02 db dd 03`，再使用相同规则还原。反转义遇到未知或不完整的转义序列会抛出 `byte_stream_error`。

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

## 示例与开发

- [基础读写](examples/basic.cpp)、[手写协议](examples/custom_protocol.cpp)、[类型宏](examples/macro_generated.cpp)。
- [行为与二进制编码格式约定](DESIGN.md)：所有权、失败语义、分配、对齐和编码规则。
- [贡献指南](CONTRIBUTING.md)：构建、测试、benchmark 和修改要求。
- [单元测试](tests/)、[模糊测试](fuzz/)、[性能基准](benchmarks/)与[回退比较工具](benchmarks/compare.py)。

## 设计参考

本项目的自定义类型扩展接口参考了 [nlohmann/json](https://github.com/nlohmann/json) 的设计思路，包括通过 ADL 查找转换函数，以及使用侵入式和非侵入式宏生成转换函数。

## 许可证

本项目采用 [MIT 许可证](LICENSE)。
