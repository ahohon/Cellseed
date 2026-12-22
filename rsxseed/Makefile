CXX ?= c++
CPPFLAGS ?=
CXXFLAGS ?= -O2 -g
LDFLAGS ?=
PYTHON ?= python3
BUILD ?= build
COMMON = -std=c++17 -Wall -Wextra -Wpedantic -Werror
CORE = src/fifo.cpp src/headless.cpp
HEADERS = include/rsxseed/fifo.hpp include/rsxseed/headless.hpp

.PHONY: all test
all: $(BUILD)/rsx-replay

$(BUILD):
	mkdir -p "$@"

$(BUILD)/rsx-replay: src/main.cpp $(CORE) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) -Iinclude $(COMMON) $(CXXFLAGS) src/main.cpp $(CORE) $(LDFLAGS) -o "$@"

$(BUILD)/rsx-tests: tests/test_main.cpp $(CORE) $(HEADERS) | $(BUILD)
	$(CXX) $(CPPFLAGS) -Iinclude $(COMMON) $(CXXFLAGS) tests/test_main.cpp $(CORE) $(LDFLAGS) -o "$@"

test: $(BUILD)/rsx-tests $(BUILD)/rsx-replay
	"$(BUILD)/rsx-tests"
	$(PYTHON) tests/cli_test.py "$(BUILD)/rsx-replay"
