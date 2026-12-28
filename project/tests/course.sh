#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
course=${1:-}
if [[ ! -d $course/project/examples ]]; then
    echo 'Usage: make test-course COURSE=/absolute/path/to/teacher/TVDSL' >&2
    exit 2
fi
root="$course/project/examples"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
compiler=build/funnyc
count=0

# Компилирует и запускает пример курса, затем сверяет результат.
case_valid() {
    local path=$1 expected=$2 function=$3 actual
    shift 3
    actual=$("$compiler" --course-compat --run --class CourseCase --out "$work" --function "$function" "$root/$path" -- "$@")
    if [[ $actual != "$expected" ]]; then
        printf '%s: expected %s, got %s\n' "$path" "$expected" "$actual" >&2
        exit 1
    fi
    printf 'PASS %s → %s\n' "$path" "$actual"
    count=$((count+1))
}

# Проверяет, что компилятор отклоняет пример с ожидаемой диагностикой.
case_invalid() {
    local path=$1 message=${2:-error:} result=0
    "$compiler" --course-compat --emit check "$root/$path" > "$work/stdout" 2> "$work/stderr" || result=$?
    if [[ $result != 1 ]] || ! grep -Fq "$message" "$work/stderr"; then
        printf 'Expected diagnostic for %s\n' "$path" >&2
        cat "$work/stderr" >&2
        exit 1
    fi
    printf 'PASS %s → diagnostic\n' "$path"
    count=$((count+1))
}

for file in "$root"/step*/bad*.funny; do
    case_invalid "${file#"$root"/}"
done
case_valid step01/good_basic.funny 7 main
case_valid step01/good_parentheses.funny -3 main
case_valid step01/good_precedence.funny 3 main
case_valid step01/good_unary.funny 1 main
case_valid step02/good_calls_single.funny 5 main
case_valid step02/good_nested_calls.funny 8 main
case_valid step03/good_chain_multi.funny 9 main
case_valid step03/good_multi_return.funny 1 main
case_valid step04/good_if_basic.funny 8 abs -8
case_valid step04/good_nested_if.funny 3 choose 3 2
case_valid step05/good_while_basic.funny 10 sum 5
case_invalid step05/good_while_nested.funny 'cannot assign to parameter'
case_valid step06/good_array_head.funny 4 head '[4,5]'
case_valid step06/good_arrays_read_copy.funny 4 head '[4,5]'
case_valid step07/good_array_update_nested.funny '[1, 3, 10]' setdiag '[8,9,10]'
case_valid step07/good_array_update_sugar.funny '[42, 9]' setfirst '[8,9]'
case_valid step07/growarray.funny '[42, 0, 0, 17]' growarray
case_valid step08/good_length_bounds.funny 9 getlast '[4,8,9]'
case_valid step08/good_length_sum.funny 13 sum2 '[4,8,9]'
case_valid step09/good_requires_ensures.funny 6 incpos 5
case_valid step10/good_invariant_sum.funny 10 sum 5
case_valid step11/good_assert_assume.funny 4 safe_div 8 2
case_valid step12/good_formulas_sorted.funny 1 check_sorted '[1,2,7]'
case_valid step13/good_recursion_fact.funny 120 fact 5
case_valid step14/good_minmax_normalize.funny '[1, 9, 1]' normalize '[9,5,1]'
case_valid step14/sqrt.funny 4 main 20
case_invalid step14/reverse.funny 'already declared by an enclosing quantifier'
# Переименование вложенной переменной снимает конфликт имён без изменения вычислений.
sed 's/forall(j: int | not(i <= j and j <= n - 1 - i) or m\[j\] == arr\[j\])/forall(k: int | not(i <= k and k <= n - 1 - i) or m[k] == arr[k])/' \
    "$root/step14/reverse.funny" > "$work/reverse.funny"
expected='[5, 4, 3, 2, 1]'
actual=$("$compiler" --course-compat --run --class FixedReverse --out "$work" "$work/reverse.funny" -- '[1,2,3,4,5]' 5)
[[ $actual == "$expected" ]]
pass_count=$((count+1))
printf 'PASS reverse.funny с переименованием → %s\n' "$actual"
printf '%s course checks passed\n' "$pass_count"
