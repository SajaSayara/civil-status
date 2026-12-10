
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
- System V IPC support

## Build

    make

## Run Tests

    make test

## Run Supervisor with Mock Workers

    make run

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

Other team members should implement:

- run_generator()
- run_counter()
- run_graphics()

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

Member 1 infrastructure is implemented.

Mock workers are provided exclusively for testing
the supervisor and process manager.

Actual family generation, baby registration, and
graphics must be integrated with the other members'
implementations.

Full overload testing, registration file consistency,
and partial registration recovery remain integration
tasks.
