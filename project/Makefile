CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pedantic
CPPFLAGS += -I../lexer/src -I../parser/src -I../sema/src -I../ir/src \
            -DFUNNY_TOKENS='"$(abspath ../lexer/data/tokens.txt)"' \
            -DFUNNY_RUNTIME='"$(abspath runtime/funny-runtime.jar)"' \
            -DFUNNY_RUNNER='"$(abspath build)"'

REUSED := ../lexer/src/funnylex.cpp ../parser/src/ast.cpp ../ir/src/ir.cpp ../ir/src/analysis.cpp ../ir/src/optimizer.cpp
LAYERS := build/parser.cpp build/sema.cpp build/generator.cpp
COMPILER := src/main.cpp src/frontend.cpp src/jvm.cpp src/tools.cpp $(REUSED) $(LAYERS)
HEADERS := $(wildcard src/*.hpp ../lexer/src/*.hpp ../parser/src/*.hpp ../sema/src/*.hpp ../ir/src/*.hpp)

all: build/funnyc build/FunnyRunner.class build/tac-validate

build/parser.cpp: ../parser/src/parser.cpp patches/parser.patch
	@mkdir -p build
	patch --quiet -o $@ $< patches/parser.patch

build/sema.cpp: ../sema/src/sema.cpp patches/sema.patch
	@mkdir -p build
	patch --quiet -o $@ $< patches/sema.patch

build/generator.cpp: ../ir/src/generator.cpp patches/generator.patch
	@mkdir -p build
	patch --quiet -o $@ $< patches/generator.patch

build/funnyc: $(COMPILER) $(HEADERS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMPILER) -o $@

build/FunnyRunner.class: runtime/FunnyRunner.java runtime/funny-runtime.jar
	@mkdir -p build
	javac --release 8 -cp runtime/funny-runtime.jar -d build $<

build/tac-validate: src/tac_validate.cpp src/tools.cpp src/tools.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) src/tac_validate.cpp src/tools.cpp -o $@

test: build/funnyc build/FunnyRunner.class
	bash tests/test.sh

test-course: build/funnyc build/FunnyRunner.class
	bash tests/course.sh "$(COURSE)"

test-bonus: build/tac-validate
	bash bonus/check_smt.sh
	bash bonus/check_spin.sh

clean:
	rm -rf build

.PHONY: all test test-course test-bonus clean
