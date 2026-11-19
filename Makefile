CC = gcc

CFLAGS = -std=c11 -Wall -Wextra -Werror -pedantic

TARGET = ifjcomp

SRCS = $(wildcard src/*.c)

OBJS = $(SRCS:.c=.o)
DEPS = $(SRCS:.c=.d)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(TARGET)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(DEPS)

DOXYFILE = docs/Doxyfile

clean:
	rm -f $(OBJS) $(DEPS) $(TARGET)

# Documentation. Run from the repository root: doxygen resolves INPUT relative
# to docs/Doxyfile but OUTPUT_DIRECTORY relative to the working directory.
docs:
	doxygen $(DOXYFILE)

# Same build, but every undocumented member is an error. Use this to find what
# still needs a comment; docs-strict is not in CI yet, modules are landing.
docs-strict:
	doxygen $(DOXYFILE) EXTRACT_ALL=NO WARN_AS_ERROR=FAIL

docs-clean:
	rm -rf docs/generated

.PHONY: all clean docs docs-strict docs-clean
