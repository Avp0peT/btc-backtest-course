CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
PYTHON ?= python3
.PHONY: all test
all: build/btc_backtest
sources := src/main.cpp src/input.cpp src/backtest.cpp
build/btc_backtest: $(sources) src/backtest.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -std=c++17 $(sources) -o $@
test: all
	$(PYTHON) tests/regression.py build/btc_backtest
	$(PYTHON) tests/demo.py build/btc_backtest
