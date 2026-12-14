#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
mkdir -p build
(cd Project && windres --codepage=65001 resource.rc -o ../build/resource.o)
flags=(-std=c++17 -Wall -Wextra -Wpedantic -Werror -O2 -static -finput-charset=UTF-8)
libs=(build/resource.o -lws2_32 -liphlpapi -lcomctl32 -lcomdlg32 -lshell32 -lgdi32 -ldwmapi -lmpr -ladvapi32)
if [[ "${1:-}" == test ]]; then
	g++ "${flags[@]}" Project/tests.cc "${libs[@]}" -o build/tests.exe
	./build/tests.exe
else
	g++ "${flags[@]}" Project/main.cc "${libs[@]}" -mwindows -s -o SyharikDP/SyharikDP.exe
fi
