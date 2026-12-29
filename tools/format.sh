#!/bin/bash
# Formats all C, C++, C#, Java and shader code by .clang-format. "check" only says what is not formatted yet. Run from the project root in Git Bash; needs clang-format 20 or newer.
CF=$(command -v clang-format || echo "/c/Program Files/LLVM/bin/clang-format.exe")
FILES=$(find src tools -type f \( -name '*.cpp' -o -name '*.c' -o -name '*.h' -o -name '*.hlsl' -o -name '*.cs' -o -name '*.java' \))
if [ "$1" = check ]; then "$CF" --dry-run -Werror $FILES && echo "all formatted"; else "$CF" -i $FILES && echo formatted; fi
