CC       := gcc
CXX      := g++

CFLAGS   := -std=c11 -Wall -Wextra -I../include
CXXFLAGS := -std=c++17 -Wall -Wextra -I../include

GTEST_FLAGS := $(shell pkg-config --cflags --libs gtest gtest_main 2>/dev/null || echo "-lgtest -lgtest_main")
LDLIBS := $(GTEST_FLAGS) -lpthread

BIN := run_tests

# Test files written in C++
TEST_SRCS := $(wildcard *.cpp)

# Production files written in C
C_SRCS := $(wildcard ../src/*.c)
# Do not link app entrypoint into test binary; gtest_main provides main().
C_SRCS := $(filter-out ../src/main.c,$(C_SRCS))

# Separate object files
TEST_OBJS := $(patsubst %.cpp,build/%.o,$(TEST_SRCS))
C_OBJS := $(patsubst ../src/%.c,build/%.o,$(C_SRCS))

OBJS := $(TEST_OBJS) $(C_OBJS)
DEPS := $(OBJS:.o=.d)

COVERAGE_FLAGS := --coverage -O0 -g

.PHONY: all test coverage clean

all: $(BIN)

build:
	mkdir -p build

# Compile C production code with gcc
build/%.o: ../src/%.c | build
	$(CC) $(CFLAGS) $(EXTRA_FLAGS) -MMD -MP -c $< -o $@

# Compile GoogleTest C++ files with g++
build/%.o: %.cpp | build
	$(CXX) $(CXXFLAGS) $(EXTRA_FLAGS) -MMD -MP -c $< -o $@

# Link C and C++ objects
$(BIN): $(OBJS)
	$(CXX) $(OBJS) -o $@ $(LDLIBS) $(EXTRA_FLAGS)

-include $(DEPS)

# Run regular unit tests
test: $(BIN)
	./$(BIN)

# Run tests with coverage instrumentation
coverage:
	$(MAKE) clean
	$(MAKE) EXTRA_FLAGS="$(COVERAGE_FLAGS)" test

clean:
	rm -rf build $(BIN)
