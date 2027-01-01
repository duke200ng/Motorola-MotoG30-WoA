#!/bin/bash
V='C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Tools\MSVC\14.44.35207'; I='C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0'; L='C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0'
export MSYS2_ARG_CONV_EXCL='*' INCLUDE="$V\\include;$I\\ucrt;$I\\um;$I\\shared;$I\\winrt" LIB="$V\\lib\\x64;$L\\ucrt\\x64;$L\\um\\x64"
mkdir -p t; "$(cygpath -u "$V")/bin/Hostx64/x64/cl.exe" -nologo -O2 -MT -EHsc -std:c++17 -D_CRT_SECURE_NO_WARNINGS -Fot\\ -Fet\\trec.exe trec.cpp d3d12.lib dxgi.lib dxguid.lib user32.lib gdi32.lib > t.log 2>&1; grep "error" t.log | head
