#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
spin=$(command -v "${SPIN:-spin}") || { echo 'Set SPIN or install spin.' >&2; exit 1; }
case $spin in /*) ;; *) spin="$PWD/$spin";; esac
mkdir -p build
work=$(mktemp -d build/spin.XXXXXXXX)
echo "Spin results: $work"

# Проверяет LTL-свойства в выбранном режиме модели и сохраняет трассу нарушения.
check() (
    local mode=$1 errors=$2
    shift 2
    mkdir "$work/$mode"
    cp bonus/stack.pml "$work/$mode/"
    cd "$work/$mode"
    "$spin" "$@" -a stack.pml > generate.log
    "${CC:-cc}" -o pan pan.c > compile.log 2>&1 || { cat compile.log >&2; exit 1; }
    local claims=(bounded_depth valid_frame_index matching_returns)
    if [[ $errors == 1 ]]; then claims=(matching_returns); fi
    for claim in "${claims[@]}"; do
        ./pan -w16 -a -N "$claim" > "$claim.log"
        grep -Eq "errors:[[:space:]]+$errors$" "$claim.log"
        if [[ $errors == 0 ]] && grep -q 'Search not completed' "$claim.log"; then return 1; fi
        printf '%s/%s: errors=%s\n' "$mode" "$claim" "$errors"
    done
    if [[ $errors == 1 ]]; then
        "$spin" "$@" -t -p -g stack.pml > matching_returns.trace.txt
        grep -q 'bad_return = 1' matching_returns.trace.txt
        ! grep -q 'transition failed' matching_returns.trace.txt
    fi
)
check correct 0
check wrong_return 1 -DBAD_RETURN
