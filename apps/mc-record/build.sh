#!/bin/bash
V='C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Tools\MSVC\14.44.35207'; I='C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0'; L='C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0'
export MSYS2_ARG_CONV_EXCL='*' INCLUDE="$V\\include;$I\\ucrt;$I\\um;$I\\shared"
for a in x64 arm64; do export LIB="$V\\lib\\$a;$L\\ucrt\\$a;$L\\um\\$a"; mkdir -p $a; "$(cygpath -u "$V")/bin/Hostx64/$a/cl.exe" -nologo -O2 -MT -EHsc -std:c++17 -D_CRT_SECURE_NO_WARNINGS -LD -Fo$a\\ -Fe$a\\mcrec.dll mcrec.cpp user32.lib -link -DEF:mcrec.def > $a.log 2>&1; grep -i "error\|warning" $a.log | head -20; done; ls -la */mcrec.dll
