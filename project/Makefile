CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -pedantic
CPPFLAGS += -I../lexer/src -I../parser/src -I../sema/src -I../ir/src \
            -DFUNNY_TOKENS='"$(abspath ../lexer/data/tokens.txt)"' \
            -DFUNNY_RUNTIME='"$(abspath runtime/funny-runtime.jar)"' \
            -DFUNNY_RUNNER='"$(abspath build)"'

REUSED := ../lexer/src/funnylex.cpp ../parser/src/ast.cpp ../parser/src/parser.cpp \
          ../sema/src/sema.cpp ../ir/src/ir.cpp ../ir/src/analysis.cpp \
          ../ir/src/optimizer.cpp ../ir/src/generator.cpp
COMPILER := src/main.cpp src/frontend.cpp src/jvm.cpp src/tools.cpp $(REUSED)
HEADERS := $(wildcard src/*.hpp ../lexer/src/*.hpp ../parser/src/*.hpp ../sema/src/*.hpp ../ir/src/*.hpp)

all: build/funnyc build/FunnyRunner.class build/tac-validate

build:
	mkdir -p $@

build/funnyc: $(COMPILER) $(HEADERS) | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMPILER) -o $@

build/FunnyRunner.class: runtime/FunnyRunner.java runtime/funny-runtime.jar | build
	javac --release 8 -cp runtime/funny-runtime.jar -d build $<

build/tac-validate: src/tac_validate.cpp src/tools.cpp src/tools.hpp | build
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
