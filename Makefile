CXX ?= c++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wpedantic
TARGET := build/achcpp
TEST_TARGET := build/test_achcpp

LIB_SRCS := src/lexer.cpp src/parser.cpp src/interp.cpp src/codegen.cpp src/explain.cpp src/repl.cpp
MAIN_SRC := src/main.cpp
TEST_SRC := tests/test_achcpp.cpp

.PHONY: all test install clean

all: $(TARGET)

$(TARGET): $(LIB_SRCS) $(MAIN_SRC)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc $^ -o $@

$(TEST_TARGET): $(LIB_SRCS) $(TEST_SRC)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc $^ -o $@

test: $(TEST_TARGET) $(TARGET)
	./$(TEST_TARGET)

install: $(TARGET)
	@mkdir -p $(HOME)/.local/bin
	cp $(TARGET) $(HOME)/.local/bin/achcpp
	chmod +x $(HOME)/.local/bin/achcpp
	@echo "Installed achcpp to $(HOME)/.local/bin/achcpp"

clean:
	rm -rf build
