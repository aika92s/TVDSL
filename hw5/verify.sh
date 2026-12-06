#!/bin/sh
set -eu

lab_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
spin=$(command -v "${SPIN:-spin}") || { echo 'Spin is required.' >&2; exit 1; }
compiler=$(command -v "${CC:-cc}") || { echo 'A C compiler is required.' >&2; exit 1; }

# Resolve relative executable paths before switching to the run directory.
case "$spin" in /*) ;; *) spin="$(pwd)/$spin" ;; esac
case "$compiler" in /*) ;; *) compiler="$(pwd)/$compiler" ;; esac

export LC_ALL=C
mkdir -p "$lab_dir/build"
run_dir=$(mktemp -d "$lab_dir/build/run.XXXXXXXX")
printf 'Results: %s\n' "$run_dir"
{
    "$spin" -V
    "$compiler" --version
} > "$run_dir/versions.txt"

prepare() {
    mkdir "$1"
    cp "$lab_dir/peterson.pml" "$lab_dir/properties.pml" "$1/"
}

compile() {
    if ! "$compiler" "$@" -o pan pan.c > compile.log 2>&1; then
        cat compile.log >&2
        return 1
    fi
}

run_case() {
    expected=$1
    name=$2
    claim=$3
    shift 3

    if ! ./pan -N "$claim" -w16 "$@" > "$name.log" 2>&1; then
        cat "$name.log" >&2
        return 1
    fi

    if ! grep -Eq "errors:[[:space:]]+$expected$" "$name.log" ||
       grep -Eq 'max search depth too small|VECTORSZ is too small' "$name.log" ||
       { [ "$expected" -eq 0 ] && grep -q 'Search not completed' "$name.log"; }; then
        cat "$name.log" >&2
        return 1
    fi

    if [ "$expected" -eq 1 ]; then
        mv peterson.pml.trail "$name.trail"
        "$spin" ${model_flag:+"$model_flag"} -t -k "$name.trail" -p -g peterson.pml > "$name.trace.txt" 2>&1
        if grep -Eq 'transition failed|could not find|cannot find' "$name.trace.txt"; then
            cat "$name.trace.txt" >&2
            return 1
        fi
    fi
    printf '%-26s expected=%s ' "$name" "$expected"
    awk '/errors:/ {print "actual=" $NF}' "$name.log"
}

prepare "$run_dir/baseline"
(
    cd "$run_dir/baseline"
    model_flag=
    "$spin" -a peterson.pml > spin.log
    compile -DNOREDUCE
    for claim in mutual_exclusion intent_held waiting_yields; do
        run_case 0 "$claim" "$claim" -a
    done
    for claim in response_p0 response_p1; do
        run_case 1 "${claim}_unfair" "$claim" -a
        run_case 0 "${claim}_fair" "$claim" -a -f
    done
)

prepare "$run_dir/broken_turn"
(
    cd "$run_dir/broken_turn"
    model_flag=-DBROKEN_TURN
    "$spin" "$model_flag" -a peterson.pml > spin.log
    compile -DBFS -DNOREDUCE
    run_case 1 mutual_exclusion_broken mutual_exclusion
)
