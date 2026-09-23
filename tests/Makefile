CXX      ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra
GTEST_FLAGS := $(shell pkg-config --cflags --libs gtest gtest_main 2>/dev/null || echo "-lgtest -lgtest_main")
LDLIBS   := $(GTEST_FLAGS) -lpthread

BIN  := run_tests
SRCS := $(wildcard *.cpp)

.PHONY: test coverage clean

test: $(BIN)
	./$(BIN)

$(BIN): $(SRCS)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDLIBS)

# Instrumented run for CI coverage upload. Once src/*.c modules exist and get
# linked in here, this is what makes their coverage show up too — compile
# them with --coverage as well.
coverage: clean
	$(CXX) $(CXXFLAGS) --coverage $(SRCS) -o $(BIN) $(LDLIBS) --coverage
	./$(BIN)

clean:
	rm -f $(BIN) *.gcda *.gcno
