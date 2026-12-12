
CC = gcc

CFLAGS = -std=gnu11 -Wall -Wextra -g -Iinclude -MMD -MP
CFLAGS += -Igraphics
LDLIBS = -lm

CONFIG ?= config.txt

CORE = src/config.c src/ipc.c src/data.c \
       src/supervisor.c src/process.c

MOCK = tests/mock_workers.c

WORKERS = src/generator.c src/counter.c src/registration.c \
          src/validation.c src/storage.c src/worker_utils.c

GRAPHICS_SRC ?= graphics/graphics.c \
                graphics/ui_components.c \
                graphics/dashboard.c \
                graphics/live_data.c \
                graphics/office_icons.c \
                graphics/animation.c \
                graphics/activity_log.c \
                graphics/controls.c \
                graphics/summary.c \
                graphics/settings.c

GRAPHICS_LIBS ?= -lglut -lGL -lGLU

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

.PHONY: all test run clean run-mock run-headless test-workers

# Default graphical application
all: civil_status

# Production build with OpenGL
civil_status: src/main.c $(CORE) $(WORKERS) $(GRAPHICS_SRC)
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS) $(GRAPHICS_LIBS)

# Build with mock workers
civil_status_test: src/main.c $(CORE) $(MOCK) tests/mock_gui.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Headless build with real workers
civil_status_headless: src/main.c $(CORE) $(WORKERS) src/graphics_stub.c tests/mock_gui.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# IPC tests
test_ipc: tests/test_ipc.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Concurrency tests
test_concurrency: tests/test_concurrency.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Family lifecycle tests
test_family: tests/test_family.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Shutdown tests
test_shutdown: tests/test_shutdown.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Message queue tests
test_messages: tests/test_messages.c src/config.c src/ipc.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Dataset tests
test_data: tests/test_data.c src/config.c src/data.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Supervisor tests
test_supervisor: tests/test_supervisor.c src/config.c src/ipc.c src/supervisor.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Process manager tests
test_process: tests/test_process.c $(CORE) $(MOCK)
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Child failure tests
test_child_failure: tests/test_child_failure.c $(CORE) $(MOCK)
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Finalization tests
test_finalize: tests/test_finalize.c src/config.c src/ipc.c src/supervisor.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Worker unit tests
test_workers: tests/test_workers.c $(CORE) $(WORKERS) src/graphics_stub.c
>$(CC) $(CFLAGS) $(filter %.c,$^) -o $@ $(LDLIBS)

# Worker unit and integration tests
test-workers: civil_status_headless test_workers
>./test_workers "$(CONFIG)"
>python3 tests/test_workers_integration.py

# Run all test suites
test: $(TESTS) test-workers
>@set -e; for t in $(TESTS); do \
    echo ""; \
    echo "Running $$t"; \
    ./$$t "$(CONFIG)"; \
done
>@echo ""
>@echo "ALL TEST SUITES PASSED"

# Run the graphical simulation
run: civil_status
>./civil_status "$(CONFIG)"

# Run with mock workers
run-mock: civil_status_test
>./civil_status_test "$(CONFIG)"

# Run without a graphical interface
run-headless: civil_status_headless
>./civil_status_headless "$(CONFIG)"

# Remove generated build files
clean:
>rm -f $(TESTS) test_workers
>rm -f civil_status civil_status_test civil_status_headless
>rm -f src/*.o src/*.d
>rm -f tests/*.o tests/*.d
>rm -f graphics/*.o graphics/*.d
>rm -f *.d

# Rebuild when shared headers change
$(TESTS) test_workers civil_status civil_status_test civil_status_headless: $(wildcard include/*.h)

# Rebuild when graphics headers change
civil_status civil_status_test civil_status_headless: $(wildcard graphics/*.h)
