#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
solver=$(command -v "${Z3:-z3}") || { echo 'Set Z3 or install z3.' >&2; exit 1; }
mkdir -p build
work=$(mktemp -d build/smt.XXXXXXXX)
echo "SMT results: $work"
# Сверяет ответ Z3 и сохраняет модель, если найден контрпример.
check() {
    local name=$1 before=$2 after=$3 expected=$4 actual
    build/tac-validate "bonus/tac/$before" "bonus/tac/$after" > "$work/$name.smt2"
    "$solver" -smt2 "$work/$name.smt2" > "$work/$name.log"
    read -r actual < "$work/$name.log"
    if [[ $actual != "$expected" ]]; then cat "$work/$name.log" >&2; return 1; fi
    if [[ $actual == sat ]]; then
        build/tac-validate --model "bonus/tac/$before" "bonus/tac/$after" > "$work/$name.model.smt2"
        "$solver" -smt2 "$work/$name.model.smt2" > "$work/$name.model.txt"
        grep -q 'define-fun input0' "$work/$name.model.txt"
    fi
    printf '%s: %s\n' "$name" "$actual"
}
check add_zero add.before identity.after unsat
check mul_one mul.before identity.after unsat
check bad_rule add.before wrong.after sat
