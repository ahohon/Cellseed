.SUFFIXES:
CXX ?= g++
WINCXX ?= x86_64-w64-mingw32-clang++
FLAGS = -std=c++17 -O2 -Wall -Wextra -Wpedantic
.PHONY: test win
test: .out/model-test .out/homebrew-test
	./.out/model-test
	./.out/homebrew-test
win: .out/CellseedMenu.exe
.out:
	mkdir -p .out
.out/model-test: tests/model_test.cpp src/model.hpp src/homebrew.hpp | .out
	$(CXX) $(FLAGS) $< -o $@
.out/CellseedMenu.exe: src/menu.cpp src/model.hpp src/homebrew.hpp src/scene.inc | .out
	$(WINCXX) $(FLAGS) -static -s -Wl,--no-insert-timestamp -mwindows -municode src/menu.cpp -o $@ -luser32 -lgdi32 -lcomdlg32

.out/homebrew-test: tests/homebrew_test.cpp src/homebrew.hpp | .out
	$(CXX) $(FLAGS) $< -o $@
