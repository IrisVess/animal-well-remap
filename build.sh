#!/bin/sh
# Builds xinput9_1_0.dll (x64) without the Windows SDK or a C runtime.
# Needs: clang, lld-link, llvm-dlltool (any recent LLVM).
set -e
cd "$(dirname "$0")"
mkdir -p out
llvm-dlltool -m i386:x86-64 -d src/kernel32.def -l out/kernel32.lib
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin \
      -fno-stack-protector -mno-stack-arg-probe -Wall -c src/remap.c -o out/remap.obj
lld-link /dll /Brepro /out:out/xinput9_1_0.dll /entry:DllMain /nodefaultlib \
         /subsystem:windows /machine:x64 out/remap.obj out/kernel32.lib
echo "built out/xinput9_1_0.dll"
