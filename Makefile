
CC = gcc

CFLAGS = -std=gnu11 -Wall -Wextra -g -Iinclude -MMD -MP
LDLIBS = -lm

CONFIG ?= config.txt

CORE = src/config.c src/ipc.c src/data.c \
       src/supervisor.c src/process.c

MOCK = tests/mock_workers.c

WORKERS = src/generator.c src/counter.c src/registration.c \
          src/validation.c src/storage.c src/worker_utils.c
GRAPHICS_SRC ?= src/graphics_stub.c
GRAPHICS_LIBS ?=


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

all: civil_status

civil_status: src/main.c $(CORE) $(WORKERS) $(GRAPHICS_SRC)
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS) $(GRAPHICS_LIBS)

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

test: $(TESTS) test-workers
>@set -e; for t in $(TESTS); do \
    echo ""; \
    echo "Running $$t"; \
    ./$$t "$(CONFIG)"; \
done
>@echo ""
>@echo "ALL TEST SUITES PASSED"

run: civil_status
>./civil_status "$(CONFIG)"

.PHONY: run-mock test-workers
run-mock: civil_status_test
>./civil_status_test "$(CONFIG)"

test_workers: tests/test_workers.c $(CORE) $(WORKERS) src/graphics_stub.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

test-workers: civil_status test_workers
>./test_workers "$(CONFIG)"
>python3 tests/test_workers_integration.py

clean:
>rm -f $(TESTS) test_workers civil_status civil_status_test
>rm -f src/*.o src/*.d tests/*.o tests/*.d *.d

# Rebuild when shared headers change
$(TESTS) test_workers civil_status civil_status_test: $(wildcard include/*.h)

# Compile source files only, excluding header prerequisites
