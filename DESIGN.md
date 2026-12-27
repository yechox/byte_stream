# 行为与二进制编码格式约定

使用示例见 [README](README.md)，开发与验证流程见 [CONTRIBUTING](CONTRIBUTING.md)。
本库负责内存中的字节编解码；schema、压缩、校验和、传输 I/O 和协议版本管理由调用方负责。

## 所有权与流状态

| 对象/操作 | 契约 |
| --- | --- |
| `stream` | 拥有 `vector<uint8_t>`；原始字节和 const 字节 vector 构造复制输入，右值字节 vector 构造转移内存 |
| `buffer()` / `data()` | 非持有视图；写入、扩容、resize、clear、赋值或转移 buffer 都可能使既有视图失效 |
| 下标、`at()`、迭代器 | 只读，访问完整 buffer，与读取位置无关 |
| `take_buffer()` | 不复制地转移内存，源 stream 清空、位置归零，保留字节序 |
| `operator+` / `operator+=` | 拼接完整 buffer，保留左侧位置与字节序，不改变右侧位置 |
| 流复制/移动 | 复制/转移完整 buffer、位置和字节序，不调用对象 codec；移动后源对象有效但内容未指定 |
| `byte_view` / `byte_reader` / `byte_writer` | 不持有存储；调用方保证存储存在且地址稳定；`read_view` 返回输入子区间的零拷贝视图 |

`stream()` 是小端空流；`stream(endian)` 指定字节序，初始读取位置均为 0。
`set` 追加且不改变读取位置，`get` / `get_to` 从当前位置读取，成功后推进已消费字节数。
`set_endian()` 只影响后续编解码，不修改既有字节或位置。`seek()` 拒绝 buffer 范围外的位置。
即使通过 const 引用读取也会改变位置：不同流可并发使用，同一流的并发访问需要外部同步。

`bs = obj` 先 clear 再按当前字节序和默认宽度编码，复用容量；失败时原内容已清除，可能留下新前缀。
对象赋值返回 `stream&`，输入不得引用目标 buffer 或其中元素，自定义 codec 不得改变字节序或读取位置。
需要强失败保证时，在同字节序的独立流中编码，成功后移动赋值。
字节 vector 的对象赋值按容器编码；转移其内存应使用 `bs = stream(std::move(bytes))`，这会继承临时流的状态。
流及其派生类型不参与对象赋值模板。

`stream(size_t count, uint8_t fill = 0)` 创建填充 buffer；`resize(count, fill)` 保留前缀，只填充新增部分。
同长度 resize 不改写数据；缩小时容量保留、位置变为 `min(原位置, count)`；扩展保留位置，必要时分配。
resize 不改变字节序，失败时内容与状态不变；超最大长度报 `size_overflow`，分配失败遵循标准容器行为。
`reserve` 只预留容量；`clear(); resize(count);` 可复用容量并填零。零长度带填充值时用 `stream(size_t{0}, fill)` 避免重载歧义。

`byte_writer` 分别维护游标与逻辑长度：向后 seek 可修补字段而不截断后续字节，不能 seek 到逻辑长度之外。
其 `clear()` 只重置游标和逻辑长度，不修改或释放调用方存储。

## 错误与失败语义

持有型 stream 通过 `byte_stream_error`（继承 `std::runtime_error`）报告错误，`code()` 返回类别，`what()` 返回说明。
错误类别定义在 [byte_stream_types.hpp](include/byte_stream/byte_stream_types.hpp)。内存分配异常按标准库规则传播。
基础 `byte_reader` / `byte_writer` 不分配、操作为 `noexcept`，返回错误码：成功为 `ok`，
容量不足为 `insufficient_space`，输入不足为 `insufficient_data`；失败不改变游标或标量目标。
底层组件只提供标量、compact、原始字节与 view 操作，不提供容器分配或自定义 codec 便利接口。

| stream 操作 | Codec 失败时 |
| --- | --- |
| `set` | 复合 codec 可能已追加前缀 |
| `set_atomic` / `set_with_size` | 恢复原 buffer 长度 |
| `get` / `get_to` | 复合 codec 可能已推进游标或修改目标；返回值读取失败不会执行调用方赋值 |
| `get_atomic<T>` | 恢复游标 |
| `get_to_atomic` / `get_to_with_size_atomic` | 游标和目标保持不变 |
| `get_to_with_size` | 恢复游标；数量超限时目标不变，逐元素解码失败时目标可能已被部分修改 |
| `parse<T>` | 精确解析一个对象，拒绝截断和尾随字节；解析状态为局部状态 |

嵌套调用时，各读取事务独立恢复入口位置。外层 codec 捕获内层异常后可从内层入口继续读取；异常继续传播时外层也会回滚。

目标原子读取要求默认构造和无异常交换，会构造临时对象，可能失去原目标的容量复用优势。
直接传入带分配器的标准容器时，两个目标原子读取接口都用目标的分配器构造空临时容器，
解码成功后再交换，确保新旧存储由兼容的分配器释放。构造或解码失败时原异常继续传播，
入口位置、目标值和分配器保持不变，但不会回滚内存池的分配历史。
库不递归传递成员分配器。自定义包装类型须保证其 ADL `swap` 与临时对象交换时满足所有成员的交换前置条件，
尤其是不可传播的容器分配器必须相等。
原子写入只恢复追加长度，无法撤销对旧数据的改写：自定义 codec 必须通过 stream API 只追加数据。
基础标量、批量读取的连续字节和标量容器（如 `vector<uint16_t>`）在修改目标前检查输入是否完整。
`vector<pair<uint8_t, uint8_t>>` 虽然存储连续，仍需逐元素解码。失败后目标可能已清空或只含部分结果。
`parse<T>` 支持字节 vector、字符串和原始指针加长度，字节序默认小端，也可显式指定。

容量足够时标量/compact 写入不分配；`reserve` 可避免扩容。连续容器读取复用容量，
通用顺序容器按其正常插入行为分配。十六进制与转义工具返回持有型结果，可能分配。
根据外部长度分配前必须设置协议上限，带长度前缀的读取接口要求显式给出最大值。

<a id="packed-alignment"></a>
## 自定义类型与 packed 对齐

ADL、类型宏、`byte_stream_codec<T>` 必须确定字段顺序，使用明确宽度的协议整数，并校验协议特有的
枚举、保留位、版本和计数上限；预留空间足够时避免隐藏分配。通用枚举 codec 保留未知数值。
宏的侵入/非侵入/单向形式均支持 1～64 个字段；`member` 和 `(member, n)` 都计为一个字段。

- 标量 `set`、`set_atomic` 和对象赋值按值传参；读取使用 `value = get<T>(n)`、`get_atomic<T>(n)` 或 `get_compact<T>()`。
- 标量不提供 `get_to` / `get_to_atomic`；`get_compact_to` 已移除。非标量保留原地读取接口。
- 宏通过字节地址和自然对齐的临时标量处理未对齐成员，不先绑定普通成员引用；不会复制整个结构体或为对齐处理分配内存。
- C 标量数组（含多维数组）受支持；字节数组保留批量复制，可批量处理的多字节数组换端序时用 memcpy 搬运元素。
- 截断标量不写回成员；批量数组先检查全部输入，其他复合数组仍可能部分推进。
- 嵌套对象、标准容器、`std::array` 必须满足自身对齐和生命周期要求；`alignof(T) == 1` 的嵌套 packed 类型可使用其安全 codec。
- 手写 codec 不得将 packed 多字节 C 数组绑定到普通数组引用；使用宏或按下标逐元素以值读写。底层 `byte_reader::read(T&)` 目标仍须自然对齐。
- 宏不支持无法取得地址的位域；手写 codec 可按值编码、赋值解码位域。

<a id="wire-format"></a>
## 二进制编码格式约定

字节按调用/字段顺序拼接，不隐式加入字段名、类型标记、padding、schema 或版本。
持有型 stream 与 reader/writer 使用相同的标量和 compact 编码；packed 对齐处理不改变编码字节。
默认 little-endian，可选 big-endian；不提供主机原生字节序模式。端序只影响固定宽度多字节值及其容器。

| 类型/操作 | 编码规则 |
| --- | --- |
| 固定宽度整数 | 默认 `sizeof(T)` 字节；显式 `1 <= n <= sizeof(T)`。无符号取模 `2^(8n)`，有符号取补码低 `8n` 位，短有符号读取进行符号扩展 |
| 普通 C++ 整数 | 使用平台 `sizeof(T)`；可移植协议应选明确宽度的整数类型 |
| `bool` | `false = 00`，`true = 01`；其他值报 `invalid_value` |
| 枚举 / `std::byte` | 枚举按底层整数编码，可指定 n，不验证具名枚举值；`std::byte` 为一个原始字节 |
| `float` / `double` | IEEE 754 位复制后转换端序，保留有符号零、无穷大和 NaN payload；显式 n 必须等于类型宽度，不支持 16 字节 long double |
| compact | 无符号 LEB128：每字节低 7 位为数据，高位为继续标记，低位组在前；有符号先 ZigZag，枚举按底层类型处理；与端序无关 |
| 动态容器 / 字符串 | 按顺序编码元素，不带长度；读取须给 count。连续单字节数据按原始字节复制；字符串不加终止符，不验证或指定文本编码 |
| C 数组 / `std::array<T, N>` | 默认编码 N 个元素，可显式指定较小数量；其他计数字段不会自动裁剪数组 |
| `set_with_size` / `length_prefixed` | compact uint32 数量后跟元素；数量须小于 `2^32 - 1`，读取须有上限；`length_prefixed<Container, MaxCount>` 在读写两侧均检查上限 |
| `optional<T>` | 布尔存在标记，存在时跟随 T |
| `unique_ptr<T>` / `shared_ptr<T>` | 只编码指向的 T，不带空指针标记；写入空指针报错 |
| `pair` / `tuple` | 按成员/索引顺序编码 |
| `variant` | compact uint32 活动索引，随后使用备选类型的常规编码；monostate 无 payload；拒绝非法索引，解码要求备选类型可默认构造 |
| 自定义类型 | 严格遵循 ADL、宏或 codec 指定的字段顺序 |

为兼容已有调用，stream 的 compact bool 按无符号 8 位 compact 解码，零为 false，非零为 true。
固定缓冲区 compact 接口不接受 bool。协议要求严格校验 00 和 01 时请使用普通 bool 读写。

Compact 只接受最短规范编码，拒绝未终止、超过 64 位、超出目标类型范围和过长表示。
复合值内的动态容器不会自动改变编码方式；variant 的动态容器备选项必须显式使用
`length_prefixed<Container, MaxCount>`，其他需要自描述边界的复合值同样应使用此包装。

以下黄金向量的空格仅用于阅读；更多可执行向量见 [独立黄金向量](tests/wire_format.cpp) 和 [序列化测试](tests/serialization.cpp)。

| 操作 | 字节序 | 字节 |
| --- | --- | --- |
| `set<uint32_t>(0xA1B2C3, 3)` | 小端 / 大端 | `c3 b2 a1` / `a1 b2 c3` |
| `set<int16_t>(-2, 1)` | 任意 | `fe` |
| `set<float>(1.5f)` | 小端 / 大端 | `00 00 c0 3f` / `3f c0 00 00` |
| `set_compact<uint32_t>(300)` / `set_compact<int32_t>(-1)` | 任意 | `ac 02` / `01` |
| `set_with_size(vector<uint16_t>{0x1234, 0x5678})` | 小端 | `02 34 12 78 56` |
| `set(optional<uint16_t>{0x1234}); set(nullopt)` | 小端 | `01 34 12 00` |
| `set(variant<monostate, uint16_t>{uint16_t{0x1234}})` | 小端 | `01 34 12` |

规范字节不得静默改变；格式变化须显式选择启用或使用新主版本，并提供迁移说明、黄金向量和前后 benchmark。
畸形输入不受兼容性保证；改变可接受输入或规范输出时必须说明。

## 文本与转义工具

`to_hex(with_spaces = false, uppercase = false)` 转换完整 buffer，不改变位置或端序；静态重载接受字节 vector。
空输入返回空串，分隔空格无首尾空白。`from_hex(string_view)` 返回独立字节 vector，不保留输入视图，
接受混合大小写并忽略 ASCII 空格、制表、换行、回车、换页和垂直制表符；`"A B"` 解码为 `AB`。
空白输入返回空 vector；奇数位、`0x` 前缀、逗号、冒号、NUL 等非十六进制字符报 `invalid_value`，
输出长度溢出报 `size_overflow`。转换与端序无关，先验证/计数再分配，不创建去空白副本。

[byte_stream_utils.hpp](include/byte_stream/byte_stream_utils.hpp) 按调用方规则表转义；替换序列可包含一个或多个字节。
反转义拒绝未知或未完成序列。`unescape_frame_payload` 可跳过帧头尾，`make_unescaped_frame_stream` 可直接构造流。
