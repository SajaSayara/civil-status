
CC = gcc

CFLAGS = -std=gnu11 -Wall -Wextra -g -Iinclude -MMD -MP
LDLIBS = -lm

CONFIG ?= config.txt

CORE = src/config.c src/ipc.c src/data.c \
       src/supervisor.c src/process.c

MOCK = tests/mock_workers.c

TESTS = test_ipc \
        test_concurrency \
        test_family \
        test_shutdown \
        test_messages \
        test_data \
        test_supervisor \
        test_process \
        test_child_failure \
        test_finalize

.RECIPEPREFIX := >

.PHONY: all test run clean

all: civil_status_test

civil_status_test: src/main.c $(CORE) $(MOCK)
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_ipc: tests/test_ipc.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_concurrency: tests/test_concurrency.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_family: tests/test_family.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_shutdown: tests/test_shutdown.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_messages: tests/test_messages.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_data: tests/test_data.c src/config.c src/data.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_supervisor: tests/test_supervisor.c src/config.c src/ipc.c src/supervisor.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_process: tests/test_process.c $(CORE) $(MOCK)
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_child_failure: tests/test_child_failure.c $(CORE) $(MOCK)
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test_finalize: tests/test_finalize.c src/config.c src/ipc.c src/supervisor.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test: $(TESTS)
>@set -e; for t in $(TESTS); do \
    echo ""; \
    echo "Running $$t"; \
    ./$$t "$(CONFIG)"; \
done
>@echo ""
>@echo "ALL TEST SUITES PASSED"

run: civil_status_test
>./civil_status_test "$(CONFIG)"

clean:
>rm -f $(TESTS) civil_status civil_status_test
>rm -f src/*.o src/*.d tests/*.o tests/*.d *.d

# Rebuild when shared headers change
$(TESTS) civil_status_test: $(wildcard include/*.h)

# Compile source files only, excluding header prerequisites
