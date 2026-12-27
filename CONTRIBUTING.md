# 贡献指南

用法见 [README](README.md)，API 行为与二进制编码格式约定见 [DESIGN](DESIGN.md)。

## 设计与编码

优先级：运行时性能、体积和最小依赖、API 清晰度、安全性和正确性、向后兼容性。
性能优先不允许未定义行为，也不允许省略必要边界和溢出检查。

- 保持 C++17、GCC 9.x、常见 Clang/MSVC 和嵌入式工具链可用；不兼容变更须明确讨论并接受。
- 核心库无第三方运行时依赖；依赖提案须说明标准库为何不足、替代方案、可选开关，以及交叉编译、编译时间、体积和许可证影响。
- 优先编译期分发、可内联小函数和连续访问；避免隐藏分配、虚函数、类型擦除、无关抽象、临时拷贝和反复扩容。
- 热路径不使用日志、iostream、格式化、regex 或 std::function。public header 保持轻量，细节放 detail 命名空间。
- 用 memcpy 搬运对象与字节，避免 strict-aliasing 违规和未对齐引用/访问；端序转换集中实现，平台优化保留可移植回退。
- 外部输入默认不可信；检查截断、长度上限、size 溢出、offset/seek、目标大小和协议特定值。不得凭猜测移除检查。
- 新的底层错误接口优先错误码、bool 或轻量 result，正确使用 noexcept/nodiscard；持有型 stream 保留异常契约。
- 自定义类型优先 ADL、traits 和编译期约束，支持类外适配，不要求继承或虚函数；宏仅用于既有扩展和必要兼容。
- 修改前识别受影响契约和热路径；buffer 变更检查所有权、view 生命周期、容量、游标、逻辑长度及失败状态。不要混入无关重命名或格式化。

## 构建与测试

CMake 3.21+ 可使用 [CMakePresets.json](CMakePresets.json)。代码变更运行 strict、release；
内存访问或输入校验变更另运行 sanitizers：

```bash
cmake --preset strict
cmake --build --preset strict
ctest --preset strict
cmake --preset release
cmake --build --preset release
ctest --preset release
cmake --preset sanitizers
cmake --build --preset sanitizers
ctest --preset sanitizers
```

strict 将告警视为错误；sanitizers 为 GCC/Clang 启用 ASan/UBSan；另有 dev 和 coverage preset。
CMake 3.16～3.20 使用显式配置，例如：

```bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
(cd build/release && ctest --output-on-failure)
```

显式 strict 配置使用 Debug 并加 `-DBYTE_STREAM_ENABLE_WARNINGS=ON -DBYTE_STREAM_WARNINGS_AS_ERRORS=ON`；
sanitizers 使用 Debug 并加 `-DBYTE_STREAM_ENABLE_SANITIZERS=ON -DBYTE_STREAM_BUILD_BENCHMARKS=OFF`。
Windows 多配置生成器手动构建加 `--config Release`，ctest 加 `-C Release`（Debug 同理）；preset 已设置 configuration。

`BYTE_STREAM_BUILD_TESTS`、`BYTE_STREAM_BUILD_EXAMPLES`、`BYTE_STREAM_BUILD_BENCHMARKS` 在顶层项目默认 ON，
作为子项目默认 OFF。GoogleTest 固定源码随仓库提供，只用于测试，无需网络或系统安装，不传递到消费者。
新增功能/修复补充针对性测试，覆盖往返、边界、大小端、嵌套、容量不足和失败后状态；解码变更补充畸形输入或属性测试。
不要因失败删除测试；必要的旧断言变更必须解释原因。

## 解码模糊测试

`BYTE_STREAM_BUILD_FUZZERS` 默认关闭。使用带 libFuzzer、ASan 和 UBSan 的 clang++，
以下命令从仓库根目录构建两个独立目标，并将语料和失败样本留在构建目录。

```bash
CXX=clang++ cmake -S . -B build/fuzz -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DBYTE_STREAM_BUILD_FUZZERS=ON -DBYTE_STREAM_BUILD_TESTS=OFF \
  -DBYTE_STREAM_BUILD_EXAMPLES=OFF -DBYTE_STREAM_BUILD_BENCHMARKS=OFF
cmake --build build/fuzz
cd build/fuzz
mkdir -p stream-corpus io-corpus
./fuzz/fuzz_stream stream-corpus -max_len=4096 -max_total_time=30 -timeout=3 -rss_limit_mb=512
./fuzz/fuzz_byte_io io-corpus -max_len=4096 -max_total_time=30 -timeout=3 -rss_limit_mb=512
```

两个入口将首字节用作控制字段，跳过空输入和超过 4096 字节的输入。
`fuzz_stream` 检查整数、compact、最多 256 个复合元素的原子读取及转义工具。
`fuzz_byte_io` 检查视图、读取失败后的游标和目标，以及容量恰好足够和少一个字节的写入。
语料目录可以为空。复现时用对应目标直接读取失败文件，例如
`./fuzz/fuzz_stream ./crash-实际哈希 -runs=1`。确认问题后将最小输入加入确定性回归测试。

## Benchmark

热路径修改前后必须运行两组 Release benchmark；新增热路径同时补充用例：

```bash
./build/release/benchmarks/byte_stream_performance --csv > baseline.csv
./build/release/benchmarks/byte_stream_coverage_benchmark
# 修改并重新构建后：
./build/release/benchmarks/byte_stream_performance --csv > current.csv
./build/release/benchmarks/byte_stream_coverage_benchmark
python3 benchmarks/compare.py baseline.csv current.csv --max-regression-percent 5
```

performance 每项预热一次、采样七次，报告中位数/范围；coverage 覆盖边界场景，不提供稳定阈值。
compare.py 要求同名指标集合一致；新增指标应单独报告，再比较共同指标。
比较器报告指标数量和每项变化。退出码 `0` 表示所有回退均未超过阈值（含相等），`1` 表示至少一项超过阈值，
`2` 表示输入或参数无效。仅表头、缺失值、空名、重复名、非正或非有限耗时以及指标集合差异均不能通过。
运行 `python3 benchmarks/test_compare.py` 验证这些边界。用 `python3 benchmarks/compare.py baseline.csv baseline.csv`
检查采样文件可读性，自比较不能评估性能变化。CI 的 benchmark-smoke 制品包含原始 CSV、coverage 输出、
环境与编译命令，保留 14 天。本地评审也应将这些信息与测量结果一起保存，避免向 CSV 写入额外说明行。

Windows 多配置输出通常位于 `build/release/benchmarks/Release/*.exe`。

同机、同编译器/选项/频率策略下多次采样，报告主机、构建类型、中位数或区间。
计时外准备数据和可复用容量；循环内不输出日志，消费结果防止优化消除。独立 workload 放独立翻译单元。
覆盖标量、容器、自定义/嵌套/packed 类型、大小 payload、空/最大长度、大小端、重复读取/parse 和输入不足。
共享 runner 的结果只作 smoke 参考，不凭单次噪声或无数据声称更快。
回退必须列出指标、前后数据、接受原因、考虑过的替代实现及后续空间；结果放在提交/PR 说明中，无需另建一次性报告文档。

## 文档与完成检查

- 使用/API 示例维护在中英文 README，保持内容同步及语言切换链接；详细行为和编码规则只在 DESIGN 维护。
- 字节变化同步修改 DESIGN 与黄金向量，开发流程维护在本文；示例优先链接 examples 中的可编译源码。
- 纯文档修改检查相对链接、命令与配置一致性，以及 `git diff --check`，无需构建和 benchmark。
- 完成说明列出变更文件、主要行为、public API 与二进制编码格式的影响、测试、benchmark、回退与取舍、已知风险；未运行的验证明确标注“未运行”。

## CI 验证

覆盖率报告在推送到 `master` 或提交以 `master` 为目标的 PR 时生成。
ARM 交叉编译和 benchmark 冒烟测试在推送到 `master` 或手动运行 CI 时执行。

CI 从构建目录运行 `cmake -DCONFIG=Release -P ../../cmake/run-tests.cmake`（以 build/release 为例）。
脚本检查发现的数量、GoogleTest 和独立测试，再执行整套 CTest。空目录、仅有示例和测试失败均返回非零。
测试和示例同时启用时会运行五个示例，basic 的两行输出必须与 README 一致。
Linux 调试作业以全局 `-DCMAKE_CXX_FLAGS=-D_GLIBCXX_DEBUG` 构建测试和 GoogleTest，避免混用不同容器 ABI。
用 `cmake -S cmake/consumer-smoke -B build/consumer` 配置独立消费者，构建后运行 consumer，检查默认接入。
LCOV 采集时仅包含 `include/` 下的头文件，以避开测试宏生成的函数行号冲突。
使用 `geninfo_unexecuted_blocks=1` 将 gcov 标记为未执行的代码块按零次命中统计。
Coverage 作业在摘要和 HTML 报告中展示 include 下的行、分支覆盖率，报告保留 14 天。

## 发布

推送与 CMake 版本匹配的标签（如 `v0.1.9`）会触发发布工作流。完整源码构建和测试通过后，
工作流将标签提交中的 `include/` 和 `LICENSE` 打包为 ZIP 和 tar.gz，并生成 `SHA256SUMS`。
发布前会解压两种附件，核对文件清单和内容，并使用解压后的头文件编译运行 basic 和禁用异常的 fixed_buffer 示例。

平时将面向用户的变更同步写入[中文变更记录](CHANGELOG.md)和[英文变更记录](CHANGELOG.en.md)
的 `## [Unreleased]` 下。发布前将本次内容移入独立版本节，例如 `## [0.1.9]`，可在标题后追加
` - YYYY-MM-DD`。预发布标签 `v0.2.0-rc.1` 对应 `## [0.2.0-rc.1]`。两份文件保持相同的版本和
英文三级分类标题（如 `### Added`、`### Fixed`）及顺序。注明适用的 API、编码兼容性和迁移信息。
将两份版本记录与 CMake 版本一起提交后再打标签。

工作流检查两份记录的标题结构。当前版本缺失、重复、只有标题或没有正文时停止发布。
可用 `bash .github/release-notes.sh v0.1.9` 在仓库根目录预览。发布说明先英文后中文，
附双语安装说明和该标签的文档链接。重新运行发布工作流会覆盖 GitHub Release 正文，包括网页上的手动编辑。
