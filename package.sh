#!/usr/bin/env bash
set -euo pipefail
name=$1
version=$2
mkdir -p deps
mkdir "deps/$name-download" "deps/$name"
archive="deps/$name-download/package.zst"
curl -fsSL --retry 2 "https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-$name-$version-any.pkg.tar.zst" -o "$archive"
patterns=('ucrt64/bin/*.dll')
if [[ $name == opencv ]]; then patterns+=('ucrt64/include/*' 'ucrt64/lib/*.dll.a'); fi
node -e 'require("fs").createReadStream(process.argv[1]).pipe(require("zlib").createZstdDecompress()).pipe(process.stdout)' "$archive" | tar -xf - -C "deps/$name" --wildcards "${patterns[@]}"
