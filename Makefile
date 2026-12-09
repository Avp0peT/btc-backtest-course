CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow
PYTHON ?= python3
.PHONY: all test
all: build/btc_backtest
build/btc_backtest: src/main.cpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) -std=c++17 $< -o $@
test: all
	$(PYTHON) tests/regression.py build/btc_backtest
	$(PYTHON) tests/demo.py build/btc_backtest
