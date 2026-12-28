# Проект Funny → JVM

Проект собирает модуль Funny в один JVM-класс. Компилятор и генератор SMT-LIB написаны на C++17. Для финальной генерации байт-кода используется `javac`, для запуска — JVM. См. [ТЗ](https://github.com/nsu-fit/TVDSL/blob/e9d655cf2449f9468d0e8b8103290ff4e3b86406/project/project_spec.md) и [отчёт](REPORT_PROJECT.md).

## Сборка и запуск

Зависимости основной части — C++17-компилятор, GNU Make, GNU Patch, Bash и JDK 9 или новее. Генерируемые классы совместимы с Java 8. Для Linux/macOS используется разделитель classpath `:`.

Из корня репозитория:

```sh
make -C project
project/build/funnyc --help
project/build/funnyc --class Example --out project/build/demo \
  --run --function fact project/tests/fixture.funny -- 6
```

Команда сохраняет `Example.class` и печатает `720`. Для компиляции без запуска опустите `--run`. По умолчанию для запуска выбирается функция `main`. Аргументы передаются после `--`, а массивы — в виде `'[4, 8, 9]'`. Вывод результата — целое число либо список элементов. Коды завершения `funnyc` — `0` при успехе, `1` при ошибке в Funny, `2` при ошибке параметров или инструментов и `3` при исключении в вызванном методе.

Рантайм курса находится в `runtime/funny-runtime.jar`. Его нужно добавлять в classpath при вызове классов из собственного Java-кода. `--runtime JAR` позволяет указать другое расположение этого же JAR.

## Промежуточные представления

```sh
project/build/funnyc --emit tokens project/tests/fixture.funny
project/build/funnyc --emit ast project/tests/fixture.funny
project/build/funnyc --emit typed-ast project/tests/fixture.funny
project/build/funnyc --emit ir project/tests/fixture.funny
project/build/funnyc --emit cfg --function doubles project/tests/fixture.funny
project/build/funnyc --no-opt --emit ir project/tests/fixture.funny
```

`tokens` печатает лексемы HW1, `ast` и `typed-ast` печатают JSON, `ir` выводит текстовый TAC, `cfg` выдаёт Graphviz DOT. `--emit check` проверяет синтаксис, семантику и соответствие ABI. `--course-compat` принимает три синтаксических расширения, которые встречаются в примерах курса. Они перечислены в отчёте.

## Тесты

```sh
make -C project test
git clone --depth 1 https://github.com/nsu-fit/TVDSL.git /tmp/tvdsl-reference
make -C project test-course COURSE=/tmp/tvdsl-reference
make -C project test-bonus
```

Для последней команды нужны Z3, Spin и C-компилятор. Путь к исполняемому файлу можно передать в `Z3` и `SPIN`, например `SPIN=/path/to/spin Z3=/path/to/z3 make -C project test-bonus`. Скрипты печатают каталоги с SMT-LIB, моделью Z3, логами Spin и трассой. `make -C project clean` удаляет сгенерированные файлы и логи из `project/build`.

## Показ проекта

Из корня репозитория соберите компилятор, получите класс и покажите его в JVM.

```sh
make -C project
project/build/funnyc --class Demo --out project/build/demo project/tests/fixture.funny
javap -s -classpath project/build/demo:project/runtime/funny-runtime.jar Demo
java -Xverify:all -cp project/build:project/build/demo:project/runtime/funny-runtime.jar FunnyRunner Demo grow
java -Xverify:all -cp project/build:project/build/demo:project/runtime/funny-runtime.jar FunnyRunner Demo bundle 5
java -Xverify:all -cp project/build:project/build/demo:project/runtime/funny-runtime.jar FunnyRunner Demo divide 1 0
```

| Что показать | Ожидаемый результат |
|---|---|
| Генерация класса и ABI | `public final class Demo`, у `bundle` дескриптор `(I)[I`, у `grow` — `()LImmutableIntArray;` |
| Расширение массива | `grow()` возвращает `[42, 0, 0, 17]` |
| Кортежное присваивание | `bundle(5)` возвращает `[5, 6, 7]` |
| Исключение JVM | `divide(1, 0)` печатает `ArithmeticException` и возвращает код `3` |

Сравните TAC функции `rewrite(x)` до и после оптимизации, затем запустите проверки.

```sh
project/build/funnyc --no-opt --emit ir project/tests/fixture.funny | sed -n '/^function rewrite(/,/^$/p'
project/build/funnyc --emit ir project/tests/fixture.funny | sed -n '/^function rewrite(/,/^$/p'
make -C project test
make -C project test-bonus
```

В первом выводе есть `add x, 0` и `mul`, во втором — копирование `x` в результат. Z3 выдаёт `unsat` для двух корректных замен и `sat` для контрольной ошибочной. Spin выдаёт `errors=0` по трём свойствам и `errors=1` для модели с испорченным адресом возврата.

## Проверка своих блоков TAC

Для проверки своей пары прямолинейных блоков используются операции `mov dst src`, `add dst lhs rhs`, `mul dst lhs rhs` и заключительный `return src`. Операнды — регистры либо знаковые 32-битные константы, комментарии начинаются с `#`. Регистры, прочитанные до первого присваивания в блоке, считаются общими по имени входами. Генератор сравнивает результат `return` для всех входов.

```sh
project/build/tac-validate project/bonus/tac/add.before \
  project/bonus/tac/identity.after | z3 -in
```

Если Z3 отвечает `sat`, флаг `--model` добавляет запрос модели для получения контрпримера.
