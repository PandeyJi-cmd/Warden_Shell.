CXX      := g++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -g -Iinclude 
SRC      := $(wildcard src/*.cpp)
OBJ      := $(SRC:src/%.cpp=build/%.o)
WARDEN_SRC := $(wildcard src/warden/*.cpp)
WARDEN_OBJ := $(WARDEN_SRC:src/%.cpp=build/%.o)
DEP      := $(OBJ:.o=.d) $(WARDEN_OBJ:.o=.d)
BIN      := wsh warden
LDLIBS   := -lreadline

all: $(BIN)

wsh : $(OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)

warden : $(WARDEN_OBJ)
	$(CXX) $^ -o $@ $(LDLIBS)


build/%.o: src/%.cpp 
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS)  -MMD -MP -c $< -o $@

clean:
	rm -rf build $(BIN)

-include $(DEP)
.PHONY: all clean