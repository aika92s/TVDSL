#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
compiler=build/funnyc
source=tests/fixture.funny
run=(java -Xverify:all -cp "build:runtime/funny-runtime.jar:$work" FunnyRunner Demo)
count=0

# Учитывает успешную проверку и печатает её имя.
pass() {
    count=$((count + 1))
    printf 'PASS %s\n' "$1"
}

# Сравнивает результат команды с ожидаемым выводом.
expect() {
    local expected=$1 name=$2 actual
    shift 2
    if ! actual=$("$@"); then echo "failed command: $name" >&2; exit 1; fi
    if [[ $actual != "$expected" ]]; then
        printf '%s: expected %s, got %s\n' "$name" "$expected" "$actual" >&2
        exit 1
    fi
    pass "$name"
}

# Сверяет код завершения и текст ожидаемой ошибки.
reject() {
    local expected=$1 name=$2 message=$3 result=0
    shift 3
    "$@" > "$work/stdout" 2> "$work/stderr" || result=$?
    if [[ $result != "$expected" ]] || ! grep -Fq "$message" "$work/stderr"; then
        printf '%s: expected exit %s and %s; got %s\n' "$name" "$expected" "$message" "$result" >&2
        cat "$work/stderr" >&2
        exit 1
    fi
    pass "$name"
}

expect "$work/Demo.class" compile "$compiler" --class Demo --out "$work" "$source"
[[ $(find "$work" -name '*.class' | wc -l) == 1 ]]
javap -s -classpath "$work:runtime/funny-runtime.jar" Demo > "$work/abi"
grep -Fq 'public final class Demo' "$work/abi"
grep -Fq 'public static int class(int);' "$work/abi"
grep -Fq 'descriptor: (I)[I' "$work/abi"
grep -Fq 'descriptor: (LImmutableIntArray;)LImmutableIntArray;' "$work/abi"
pass abi
expect 13 if_while "${run[@]}" doubles 5
expect '[5, 6, 7]' tuple_three "${run[@]}" bundle 5
expect '[5, 6, 7]' copy_immutable "${run[@]}" snap '[5,6,7]'
expect '[42, 0, 0, 17]' grow "${run[@]}" grow
expect '[]' empty_inferred "${run[@]}" empty
expect 13 local_arrays "${run[@]}" arrays
expect 720 recursion "${run[@]}" fact 6
expect 0 verification_annotations "${run[@]}" annotations '[]'
expect 3 short_circuit "${run[@]}" shortcircuit
expect -2147483648 wraparound "${run[@]}" wrap 2147483647
expect -2147483648 minimum_literal "${run[@]}" lowest
expect -2147483648 division_overflow "${run[@]}" divide -2147483648 -1
expect -2 signed_division "${run[@]}" divide -7 3
expect 12 jvm_method_keyword "${run[@]}" class 12
expect 3 cli_no_opt "$compiler" --no-opt --run --class Demo --out "$work" --function shortcircuit "$source"
expect -2147483648 jvm_class_keyword "$compiler" --run --class return --out "$work" --function lowest "$source"
reject 3 divide_zero ArithmeticException "${run[@]}" divide 1 0
reject 3 read_bounds ArrayIndexOutOfBoundsException "${run[@]}" readempty
reject 3 write_negative ArrayIndexOutOfBoundsException "${run[@]}" badwrite

printf '%s\n' 'tiny() returns r:int { r = 1; }' > "$work/tiny.funny"
expect 'IDENT(tiny) OP_LPAREN(() OP_RPAREN()) KW_RETURNS(returns) IDENT(r) OP_COLON(:) KW_INT(int) OP_LBRACE({) IDENT(r) OP_ASSIGN(=) INT(1) OP_SEMI(;) OP_RBRACE(})'     tokens "$compiler" --emit tokens "$work/tiny.funny"
"$compiler" --emit ast "$work/tiny.funny" > "$work/ast"
grep -Fq '"kind": "Assign", "text": "r", "line": 1, "col": 24' "$work/ast"
pass ast_position
"$compiler" --emit typed-ast "$source" > "$work/typed"
grep -Fq '"text": "x"' "$work/typed"
grep -Fq '"type": "int[]", "symbol": "local"' "$work/typed"
pass inferred_ast
"$compiler" --no-opt --emit ir "$source" > "$work/unoptimized"
"$compiler" --emit ir "$source" > "$work/ir"
"$compiler" --emit cfg --function doubles "$source" > "$work/cfg"
grep -Fq 'store a, 3, 17' "$work/ir"
grep -Fq 'digraph' "$work/cfg"
optimized=$(sed -n '/^function rewrite(/,/^$/p' "$work/ir")
unoptimized=$(sed -n '/^function rewrite(/,/^$/p' "$work/unoptimized")
[[ $optimized == *'copy x'* && $optimized != *'add '* && $optimized != *'mul '* ]]
[[ $unoptimized == *'add x, 0'* && $unoptimized == *'mul '* ]]
pass ir_cfg_rewrite

# Проверяет диагностику с позицией и отсутствие class-файла при ошибке.
bad() {
    local name=$1 message=$2 program=$3
    printf '%s\n' "$program" > "$work/$name.funny"
    reject 1 "$name" "error: $message" "$compiler" --out "$work" "$work/$name.funny"
    [[ ! -e $work/$name.class ]]
    grep -Eq '\.funny:[0-9]+:[0-9]+: error:' "$work/stderr"
}
bad syntax "expected ';'" 'f() returns r:int { r = 2 }'
bad unknown "unknown variable" 'f() returns r:int { r = x; }'
bad scalar_param "cannot assign to parameter" 'f(a:int) returns r:int { a = 1; r = a; }'
bad array_param "cannot modify array parameter" 'f(a:int[]) returns r:int { a[0] = 1; r = 0; }'
bad tuple_type "cannot assign value #2" 'f() returns p:int,q:int { p = 1; q = 2; } g() returns r:int uses a:int[] { r,a = f(); }'
bad tuple_arity "tuple assignment has" 'f() returns p:int,q:int { p = 1; q = 2; } g() returns r:int uses x:int,y:int { r,x,y = f(); }'
bad call_arg "argument 1" 'f(a:int[]) returns r:int { r = length(a); } g() returns r:int { r = f(1); }'
bad inference "cannot infer type" 'f() returns r:int uses a { r = 0; }'
bad conflict "type mismatch in assignment" 'f() returns r:int { a = 0; a = array(); r = a; } array() returns b:int[] {}'
bad abi_tuple "JVM int[] tuple requires int" 'f() returns p:int,q:int[] { p = 1; }'
bad strict_name "unexpected character" 'f_name() returns r:int { r = 1; }'
bad strict_formula "expected function or formula name" 'f() => true;'
bad strict_implies "implication is allowed only in conditions" 'f() => true -> false'
expect '' compatibility "$compiler" --course-compat --emit check "$work/strict_name.funny"
printf '%s project checks passed\n' "$count"
