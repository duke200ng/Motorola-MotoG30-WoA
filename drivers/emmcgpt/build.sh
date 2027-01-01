#!/bin/bash
set -e
cd "$(dirname "$0")"
T=${LLVM_MINGW:?set LLVM_MINGW to the llvm-mingw folder}
CC=$T/bin/aarch64-w64-mingw32-clang
DDK=$T/generic-w64-mingw32/include/ddk
mkdir -p ddk; cp $DDK/wdm.h ddk/wdm.h; patch -s ddk/wdm.h ../wdm-arm64.patch
mkdir -p out
$CC -fsyntax-only -Wno-pragma-pack -Wno-unknown-pragmas -D_KERNEL_MODE -DNTDDI_VERSION=0x0A00000C -D_WIN32_WINNT=0x0A00 -Iddk -I$DDK layout_check.c
$CC -c -O2 -Wall -Wno-unknown-pragmas -Wno-pragma-pack -fno-stack-protector -fno-builtin -ffreestanding \
    -D_KERNEL_MODE -DNTDDI_VERSION=0x0A00000C -D_WIN32_WINNT=0x0A00 -Iddk -I$DDK emmcgpt.c -o out/emmcgpt.o
$T/bin/llvm-nm -u out/emmcgpt.o | awk '{print $NF}' | sort -u > out/imports.txt
{ echo "LIBRARY ntoskrnl.exe"; echo "EXPORTS"; sed 's/^__imp_//' out/imports.txt | sort -u; } > out/ntoskrnl.def
$T/bin/llvm-dlltool -m arm64 -d out/ntoskrnl.def -l out/libntoskrnl.a
$CC -nostdlib -nostartfiles -Wl,--subsystem,native -Wl,--entry,DriverEntry \
    -Wl,--image-base,0x140000000 -Wl,--dynamicbase -Wl,--nxcompat -Wl,--file-alignment,0x200 -Wl,--section-alignment,0x1000 -Wl,--build-id=none -Wl,-Xlink=-driver -Wl,-Xlink=-release \
    out/emmcgpt.o out/libntoskrnl.a -o out/emmcgpt.sys
echo "imports:"; cat out/ntoskrnl.def | tail -n +3 | tr '\n' ' '; echo
ls -l out/emmcgpt.sys; sha256sum out/emmcgpt.sys
