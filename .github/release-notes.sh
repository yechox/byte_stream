#!/usr/bin/env bash
set -euo pipefail

tag=${1:?Expected a release tag such as v0.1.9}
version=${tag#v}
docs="${GITHUB_SERVER_URL:-https://github.com}/${GITHUB_REPOSITORY:-yechox/byte_stream}/blob/$tag"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

for file in CHANGELOG.en.md CHANGELOG.md; do
  awk -v heading="[$version]" -v outline="$tmp/$file.headings" '
    /^## / {
      print $2 > outline
      selected = ($2 == heading)
      if (selected) matches++
      next
    }
    /^### / { print > outline }
    selected {
      if (NF && !/^#/) content = 1
      print
    }
    END {
      if (matches != 1 || !content) {
        print "Expected one nonempty section for " heading " in " FILENAME > "/dev/stderr"
        exit 1
      }
    }
  ' "$file" > "$tmp/$file"
done
diff -u "$tmp/CHANGELOG.en.md.headings" "$tmp/CHANGELOG.md.headings" >&2

echo '## English'
cat "$tmp/CHANGELOG.en.md"
echo
echo '## 简体中文'
cat "$tmp/CHANGELOG.md"
cat <<EOF

## Installation / 安装

Download and extract \`byte_stream-$version.zip\` or \`byte_stream-$version.tar.gz\`.
Add the extracted \`include\` directory to your C++17 header search path.
For CMake's \`add_subdirectory\`, use the full source tree.

下载并解压上述任一附件，将 \`include\` 加入 C++17 头文件搜索路径。
如需使用 CMake 的 \`add_subdirectory\`，请下载完整源码。

## Documentation / 文档

[English]($docs/README.en.md) · [简体中文]($docs/README.md) · [Changelog]($docs/CHANGELOG.en.md) · [版本记录]($docs/CHANGELOG.md)
EOF
