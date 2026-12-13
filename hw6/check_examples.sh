#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
temp_dir=$(mktemp -d)
trap 'rm -rf -- "$temp_dir"' EXIT

awk '
    /^~~~funny$/ { if (seen++) print ""; code = 1; next }
    /^~~~$/ && code { code = 0; next }
    code { print }
' hw6/REPORT_HW6.md > "$temp_dir/report.fn"
diff -u hw6/examples.fn "$temp_dir/report.fn"

"${CXX:-g++}" -std=c++17 -O2 -Wall -Wextra -pedantic \
    -Ilexer/src -Iparser/src -Isema/src -Iir/src \
    hw6/check_examples.cpp lexer/src/funnylex.cpp parser/src/ast.cpp \
    parser/src/parser.cpp sema/src/sema.cpp ir/src/ir.cpp \
    ir/src/generator.cpp ir/src/interpreter.cpp -o "$temp_dir/check"

"$temp_dir/check" hw6/examples.fn
