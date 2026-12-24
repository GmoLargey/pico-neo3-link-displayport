#!/bin/bash
# Builds the Linux driver and runs the offline tests. Run from the project root on Linux (or in WSL): needs g++ 13 or newer.
set -e; mkdir -p build/linux; F="-std=c++20 -O2 -Wall -Wno-unknown-pragmas -Wno-misleading-indentation -Wno-parentheses -DNOMINMAX"
g++ $F -shared -fPIC -fvisibility=hidden -static-libstdc++ -static-libgcc -Wl,--no-undefined -Wl,--version-script=src/driver/driver.map -s -o build/linux/driver_n3ldp.so src/driver/driver.cpp -pthread -ldl
if [ -f src/tests/unit.cpp ]; then g++ $F -o build/linux/unit src/tests/unit.cpp -pthread -ldl; build/linux/unit; fi
echo built
