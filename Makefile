CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O3 -march=native -Wall -Wextra
LDLIBS   := -lpthread
LIB      := $(filter-out src/main.cpp src/experiments.cpp,$(wildcard src/*.cpp))
OBJ      := $(LIB:src/%.cpp=build/%.o)

all: build/bjsim

build/%.o: src/%.cpp $(wildcard src/*.hpp) src/basic_table.inc | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/bjsim: $(OBJ) build/main.o build/experiments.o
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)
build/tests: tests/test_main.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) -Isrc $^ -o $@ $(LDLIBS)
build:
	mkdir -p build

# `make -j3 test` runs the unit tests and the two Monte Carlo cross-checks side by side.
test: test-unit test-mc test-counter
test-unit: build/tests
	./build/tests unit
test-mc: build/tests
	./build/tests mc
test-counter: build/tests
	./build/tests counter
clean:
	rm -rf build
.PHONY: all test test-unit test-mc test-counter clean
