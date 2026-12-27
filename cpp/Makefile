CXX      ?= c++
CXXFLAGS ?= -std=c++20 -O3 -Wall -Wextra -Wpedantic

.PHONY: all test run-example clean

all: test_impermanent example

test_impermanent: test_impermanent.cpp impermanent.hpp
	$(CXX) $(CXXFLAGS) $< -o $@

example: example.cpp impermanent.hpp
	$(CXX) $(CXXFLAGS) $< -o $@

test: test_impermanent
	./test_impermanent

run-example: example
	./example

clean:
	rm -f test_impermanent example
