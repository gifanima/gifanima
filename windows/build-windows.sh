#!/usr/bin/env bash
set -euo pipefail

WIN_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(cd "$WIN_DIR/.." && pwd)"
TOOLCHAIN="${LLVM_MINGW:-/home/davi/.gemini/antigravity/brain/ddb3aaf8-0c37-4819-b64d-6e5b65843321/scratch/tools/llvm-mingw/bin}"

CXX="$TOOLCHAIN/x86_64-w64-mingw32-g++"
WINDRES="$TOOLCHAIN/x86_64-w64-mingw32-windres"
OUT="$PROJECT_DIR/gifanima.exe"

if [[ ! -x "$CXX" ]]; then
    echo "llvm-mingw not found at $TOOLCHAIN" >&2
    exit 1
fi

cd "$WIN_DIR"
"$WINDRES" -i gifanima.rc -o gifanima_res.o
"$CXX" -O2 -std=c++17 -Wall -Wextra -municode -mwindows -static -s \
    gifanima_win.cpp gifanima_res.o -o "$OUT" \
    -lgdiplus -lwinhttp -ldwmapi -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lole32 -luuid -ladvapi32 -lmsimg32 -lgdi32 -luser32

ls -lh "$OUT"
file "$OUT"
