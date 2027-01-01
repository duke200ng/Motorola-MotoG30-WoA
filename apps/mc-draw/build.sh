#!/bin/bash
set -e
K="/c/Program Files (x86)/Windows Kits/10/bin/10.0.28000.0/x64"; : > sh.h
c() {
  "$K/dxc.exe" -nologo -T $3_6_0 -E $2 $4 -Fh o.h -Vn $1_l t.hlsl >/dev/null; cat o.h >> sh.h
  "$K/fxc.exe" -nologo -T $3_5_1 -E $2 $4 -Fh o.h -Vn $1_c t.hlsl >/dev/null; cat o.h >> sh.h; }
export MSYS2_ARG_CONV_EXCL='*'
c vs_terrain vs_terrain vs; c vs_tri vs_tri vs; c ps_skycopy ps_skycopy ps; c ps_skymake ps_skymake ps
c ps_solid_s ps_terrain ps; c ps_solid_f ps_terrain ps "-DFULL=1"
c ps_cut_s ps_terrain ps "-DCUTOUT=0.5"; c ps_cut_f ps_terrain ps "-DCUTOUT=0.5 -DFULL=1"
c ps_sea_s ps_terrain ps "-DCUTOUT=0.1"; c ps_sea_f ps_terrain ps "-DCUTOUT=0.1 -DFULL=1"; c ps_sea_m ps_terrain ps "-DCUTOUT=0.1 -DFULL=1 -DWATERMASK=1"
grep -c "\[\] = " sh.h
V='C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Tools\MSVC\14.44.35207'; I='C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0'; L='C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0'
export INCLUDE="$V\\include;$I\\ucrt;$I\\um;$I\\shared"
for a in x64 arm64; do
 ( export LIB="$V\\lib\\$a;$L\\ucrt\\$a;$L\\um\\$a"; mkdir -p $a; "$(cygpath -u "$V")/bin/Hostx64/$a/cl.exe" -nologo -O2 -MT -EHsc -std:c++17 -D_CRT_SECURE_NO_WARNINGS -Fo$a\\ -Fe$a\\mc-draw.exe main.cpp d3d12.lib dxgi.lib dxguid.lib user32.lib gdi32.lib opengl32.lib > $a.log 2>&1 || { cat $a.log; exit 1; } )
done; ls -la */mc-draw.exe
