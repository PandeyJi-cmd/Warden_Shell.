CXX      := g++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -g -Iinclude
SRC      := $(wildcard src/*.cpp)
OBJ      := $(SRC:src/%.cpp=build/%.o)
DEP      := $(OBJ:.o=.d)
BIN      := wsh

all: $(BIN)

$(BIN): $(OBJ)
	$(CXX) $(OBJ) -o $@

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS)  -MMD -MP -c $< -o $@

build:
	mkdir -p build

clean:
	rm -rf build $(BIN)

-include $(DEP)
.PHONY: all clean