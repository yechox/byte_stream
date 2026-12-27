# Changelog

[Simplified Chinese](CHANGELOG.md) | **English**

## [Unreleased]

## [0.1.9]

Initial public release of byte_stream, a header-only C++17 binary protocol library for Windows, Linux, and embedded Linux.

### Added

- Read and write binary messages with an owning `stream` or use `byte_reader` and `byte_writer` for allocation-free I/O with fixed buffers and exceptions disabled.
- Encode integers in either byte order, including nonstandard field widths and compact encodings.
- Serialize standard containers and adapt custom types using ADL, codecs, or macros.
- Escape and unescape byte sequences with configurable rules.
- Added runnable examples for handling truncated input with atomic reads and for escaping and unescaping bytes.
