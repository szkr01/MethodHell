CXX ?= g++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic
SOURCES := src/main.cpp src/parser.cpp src/compiler.cpp
HEADERS := $(wildcard src/*.hpp)
.PHONY: all test test-examples clean
all: build/hellc
build/hellc: $(SOURCES) $(HEADERS)
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(SOURCES) -o $@
test: build/hellc test-examples
	python3 tests/test.py build/hellc
test-examples: build/hellc
	python3 tests/test_examples.py build/hellc
clean:
	rm -rf build
