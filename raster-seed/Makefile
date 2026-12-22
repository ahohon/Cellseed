CXX ?= c++
CPPFLAGS ?=
CXXFLAGS ?= -O2 -g
LDFLAGS ?=
PYTHON ?= python3
BUILD ?= build
COMMON = -std=c++20 -Wall -Wextra -Wpedantic -Werror
HEADER = include/raster_seed/raster.hpp

.PHONY: all test
all: $(BUILD)/raster-demo

$(BUILD):
	mkdir -p "$@"

$(BUILD)/raster-demo: src/main.cpp src/raster.cpp $(HEADER) | $(BUILD)
	$(CXX) $(CPPFLAGS) -Iinclude $(COMMON) $(CXXFLAGS) src/main.cpp src/raster.cpp $(LDFLAGS) -o "$@"

$(BUILD)/raster-tests: tests/test_main.cpp src/raster.cpp $(HEADER) | $(BUILD)
	$(CXX) $(CPPFLAGS) -Iinclude $(COMMON) $(CXXFLAGS) tests/test_main.cpp src/raster.cpp $(LDFLAGS) -o "$@"

test: $(BUILD)/raster-tests $(BUILD)/raster-demo
	"$(BUILD)/raster-tests"
	$(PYTHON) tests/cli_test.py "$(BUILD)/raster-demo"
