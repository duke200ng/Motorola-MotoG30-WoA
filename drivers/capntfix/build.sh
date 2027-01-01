#!/bin/bash
set -e
cd "$(dirname "$0")"
T=${LLVM_MINGW:?set LLVM_MINGW to the llvm-mingw folder}
CC=$T/bin/aarch64-w64-mingw32-clang
DDK=$T/generic-w64-mingw32/include/ddk
mkdir -p ddk out; cp $DDK/wdm.h ddk/wdm.h; patch -s ddk/wdm.h ../wdm-arm64.patch
$CC -c -O2 -Wall -Wno-unknown-pragmas -Wno-pragma-pack -fno-stack-protector -fno-builtin -ffreestanding -fms-extensions \
    -D_KERNEL_MODE -DNTDDI_VERSION=0x0A00000C -D_WIN32_WINNT=0x0A00 -I. -Iddk -I$DDK capntfix.c -o out/capntfix.o
$T/bin/llvm-nm -u out/capntfix.o | awk '{print $NF}' | sort -u > out/imports.txt
{ echo "LIBRARY ntoskrnl.exe"; echo "EXPORTS"; sed 's/^__imp_//' out/imports.txt | sort -u; } > out/ntoskrnl.def
$T/bin/llvm-dlltool -m arm64 -d out/ntoskrnl.def -l out/libntoskrnl.a
$CC -nostdlib -nostartfiles -Wl,--subsystem,native -Wl,--entry,DriverEntry \
    -Wl,--image-base,0x140000000 -Wl,--dynamicbase -Wl,--nxcompat -Wl,--file-alignment,0x200 -Wl,--section-alignment,0x1000 -Wl,--build-id=none -Wl,-Xlink=-driver -Wl,-Xlink=-tsaware:no -Wl,-Xlink=-release \
    out/capntfix.o out/libntoskrnl.a -o out/capntfix.sys
echo "imports:"; cat out/ntoskrnl.def | tail -n +3 | tr '\n' ' '; echo
ls -l out/capntfix.sys; sha256sum out/capntfix.sys
