# Changelog

**简体中文** | [English](CHANGELOG.en.md)

## [Unreleased]

## [0.1.9]

byte_stream 首次公开发布。这是一个仅头文件的 C++17 二进制协议编解码库，适用于 Windows、Linux 和嵌入式 Linux。

### Added

- 使用持有缓冲区的 `stream` 读写二进制报文，或通过 `byte_reader` 和 `byte_writer` 在固定缓冲区上零分配读写，后者支持禁用异常。
- 支持大小端整数编码、非标准字段宽度和 compact 整数编码。
- 支持标准容器序列化，可通过 ADL、codec 或宏适配自定义类型。
- 支持按自定义规则对字节序列进行转义和反转义。
- 新增可运行示例，演示原子读取如何处理截断输入，以及字节转义与反转义。
