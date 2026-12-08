#!/bin/sh
# Builds build/dinput8.dll on Linux with clang-cl, lld-link and Wine's headers and import libraries
# (no Visual Studio needed). The launcher still needs build.bat.
set -e
cd "$(dirname "$0")"
S=tools/wine-build O=build W=${WINE_LIBDIR:-/usr/lib/wine/i386-windows} I=${WINE_INCDIR:-/usr/include/wine}
mkdir -p $O
CL="clang-cl --target=i686-pc-windows-msvc /nologo /O2 /GS- -Wno-everything /imsvc $I/msvcrt /imsvc $I/windows"
$CL /EHsc /FI$S/shim.h /c src/dllmain.cpp /Fo$O/dllmain.obj
$CL /c $S/crtstub.c /Fo$O/crtstub.obj
llvm-rc /I $S/inc /I $I/windows /I $I/msvcrt /FO $O/dinput8.res src/dinput8.rc
# EspNoop: clang's inline asm does not add the leading underscore MSVC does.
lld-link /nologo /dll /machine:x86 /nodefaultlib /safeseh:no /entry:DllMainCRTStartup /out:$O/dinput8.dll \
    /def:src/dinput8.def $O/dllmain.obj $O/crtstub.obj $O/dinput8.res /alternatename:EspNoop=_EspNoop \
    /libpath:$W libwinecrt0.a libucrtbase.a libkernel32.a libuser32.a libntdll.a libcompiler-rt.a
echo "built $O/dinput8.dll"
