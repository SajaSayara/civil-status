
# Civil Status Department Simulation

Real-Time Applications and Systems - Project 2

## Member 1 - Core Infrastructure

This module provides the core infrastructure,
IPC mechanisms, configuration management,
and process supervision for the simulation.

## Implemented Features

- Dynamic configuration parsing and validation.
- Poisson and uniform arrival configuration.
- Weighted and range-based birth distribution.
- Dynamic shared memory allocation.
- System V message queues.
- Binary and counting semaphores.
- Automatic and fixed family capacity.
- Family slot allocation and reuse.
- Unique ticket generation.
- Stale message protection.
- Waiting timeout management.
- Safe message sending and receiving.
- Dynamic dataset loading.
- Dynamic process creation.
- Supervisor and termination conditions.
- Unexpected child failure detection.
- Graceful shutdown and IPC cleanup.
- Shared state invariant checking.

## Project Structure

    civil-status/
    ├── include/
    │   ├── common.h
    │   ├── config.h
    │   ├── ipc.h
    │   ├── data.h
    │   ├── supervisor.h
    │   ├── process.h
    │   └── workers.h
    ├── src/
    │   ├── main.c
    │   ├── config.c
    │   ├── ipc.c
    │   ├── data.c
    │   ├── supervisor.c
    │   └── process.c
    ├── data/
    │   ├── first_name.txt
    │   ├── last_name.txt
    │   └── hospital.txt
    ├── tests/
    ├── output/
    ├── config.txt
    ├── Makefile
    └── README.md

## Requirements

- Linux or WSL
- GCC
- GNU Make
- Python 3 (integration tests only)
- System V IPC support

## Build

    make

## Run Tests

    make test

## Run real generator and counters (headless)

    make run

## Run Supervisor with Mock Workers

    make run-mock

## Configuration

All simulation parameters are defined in config.txt.

Changing the number of counters, arrival rate,
waiting time, birth distribution, or capacity
does not require recompiling the program.

Arrival rates are expressed in families per minute.
Simulation durations are expressed in seconds.
IPC retry and polling intervals are in milliseconds.

## IPC Architecture

Shared memory stores family information, baby data,
counter states, and simulation statistics.

Message queues transfer only family slot indices
and unique ticket numbers.

SEM_STATE protects shared simulation data.
SEM_FILE protects the registration output file.
SEM_FREE_SLOTS tracks available family slots.

## Family Lifecycle

    FREE -> RESERVED -> WAITING -> IN_SERVICE
                                      |
                                  REGISTERED
                                      |
                                     FREE

Waiting families may expire and become UNHAPPY.
Failed requests are released safely and counted
separately from unhappy families.

## Integration Interfaces

Worker entry points:

- run_generator(): implemented by Member 2.
- run_counter(): implemented by Member 3.
- run_graphics(): temporary headless stub; Member 4 supplies the OpenGL worker.

Function signatures are defined in include/workers.h.

The generator should use:

- ipc_reserve_family()
- ipc_publish_family()
- ipc_send_request_safe()

Counters should use:

- ipc_receive_request_safe()
- ipc_claim_family()
- ipc_release_family()

Workers must periodically check the shared running
flag while holding SEM_STATE.

Do not hold SEM_STATE during sleeping, message queue
operations, or file I/O.

Do not acquire SEM_STATE and SEM_FILE simultaneously.

Only the supervisor should remove IPC resources.

All workers must detach from shared memory before exit.

Counters must reconcile unfinished registrations
before exiting. The supervisor reports unfinished
IN_SERVICE families as an error.

## Termination Conditions

The supervisor monitors:

1. Maximum simulation duration.
2. Maximum number of registered babies.
3. Maximum number of unhappy families.
4. Maximum registrations per counter.

External signals and unexpected child failures
also initiate shutdown.

## Testing

The test suite covers:

- IPC communication
- Concurrent shared memory updates
- Family lifecycle management
- Stale messages
- Timeout handling
- Capacity stalls
- Safe messaging
- Dataset loading
- Termination conditions
- Process creation and monitoring
- Unexpected child failure
- Shutdown reconciliation

## Integration Status

Member 1 infrastructure and Members 2–3 workers are integrated.
Mock workers remain exclusively for the original core tests and run-mock.
The real build uses a temporary graphics stub; OpenGL integration remains
Member 4's responsibility.

## Members 2–3: implementation and testing

- `src/generator.c`: Poisson/exponential or uniform interarrival delays,
  weighted/range family sizes, valid random records, shared-memory publication
  and request delivery through the core IPC API.
- `src/worker_utils.c`: independent random seeds and interruptible delays.
- `src/counter.c`: receives FIFO queue messages, atomically claims families,
  invokes registration, rests for the configured interval, and returns to IDLE.
- `src/validation.c`: validates family fields, gender-specific name indices,
  IDs, calendar dates (including leap years), and time fields.
- `src/registration.c`: simulates service per baby, allocates unique IDs
  under SEM_STATE, writes the family, and updates counts after successful storage.
- `src/storage.c`: creates output directories, resets the output once per run,
  serializes file appends under SEM_FILE and rolls back recoverable write errors.

Run the original ten suites and worker tests with `make test`. Run just the
new unit and end-to-end tests with `make test-workers`. Python 3 is used only
for the end-to-end tests, not the C simulation itself. Run `make run` for the
configured simulation, or `make run CONFIG=config.demo.txt` for a short demo.
The output file is reset at the start of each run: copy it first to keep results.
Use a separate output path for every simultaneous simulation instance, and
never use the input dataset paths as output paths.

Output is tab-separated text, one baby per line (no header): registration ID,
family ticket, counter ID, first name, last name, gender, ISO birth date,
birth time, father ID, mother ID, hospital. File order is completion order,
not necessarily numeric ID order. Siblings share the ticket, parent IDs,
last name, birth date and hospital.

### Integration decisions and limits

- The generator produces valid dates, rather than day zero or impossible dates;
  invalid dates are explicitly tested. A family with any invalid baby is rejected.
- A family is committed as a batch after simulating service for all babies.
  Shutdown before commit cancels the family; if writing has started, accounting
  is completed. IDs are unique, but may have gaps on failed writes.
- Existing supervisor timeout and atomic claim functions are reused. FIFO
  message delivery is preserved; simultaneous counters can begin or finish in
  a different order due to process scheduling. Full capacity backpressures arrivals.
- Existing supervisor thresholds use >= and polling; simultaneous completions
  can exceed the threshold before shutdown. No core process or IPC ABI changes.
- Dataset loading accepts minimum counts and assumes an even first-name list
  with male names in the first half and female names in the second half.
- SEM_STATE and SEM_FILE are never held together. No sleep or file I/O under
  SEM_STATE. Normal shutdown and recoverable write failures are handled;
  atomic recovery from SIGKILL, power loss, failed rollback or blocked disk I/O
  is not guaranteed. The core supervisor reports unfinished service as an error.
- Member 4 can link a real graphics worker with, for example,
  `make clean && make GRAPHICS_SRC=src/graphics.c GRAPHICS_LIBS="-lglut -lGL"`
  (adjust sources/libraries for that implementation). Keep `workers.h` signatures
  and shared state locking conventions. The integration tests expect the stub.
