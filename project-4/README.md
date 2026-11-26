# Project 4 - Developing a Multithreaded Library Book Reservation System in C

**Environment:** C on Linux, built with `gcc` against POSIX threads (`pthread.h`). No external libraries - only `stdio.h`, `stdlib.h`, `unistd.h`, and `time.h` from the standard library.

## 1. C source file

[index.c](index.c)

## 2. Build instructions

```bash
cd project-4
gcc -o reservation_system index.c -pthread
./reservation_system
```

## 3. Simulation parameters

- Reservation queue (circular buffer): capacity **5**.
- Fixed number of reservations processed before the program terminates: **15**.
- Producer (student) takes **1 second** to submit each reservation.
- Consumer (library staff) takes **3 seconds** to process each reservation.
- Monitoring thread reports system statistics every **4 seconds**.
- A book is available if its `book_id` is **even**, unavailable if **odd**.

## 4. Execution evidence

![execution evidence 1](screenshots/project-4-execution-0.png)

![execution evidence 2](screenshots/project-4-execution-1.png)

The screenshots show, in order:
1. `./reservation_system` running with the producer submitting reservations, the queue filling up and the producer waiting ("queue full, reservation N is waiting for space"), the consumer picking up and processing each reservation, and approve/reject decisions being printed.
2. The monitoring thread's periodic reports (submitted/processed/approved/rejected/queue size), continuing until all 15 reservations are processed, followed by the final report and clean program termination.

## How the implementation satisfies each requirement

**How shared memory is protected** - the reservation queue (`queue`, `queue_front`, `queue_rear`, `queue_count`) and the statistics (`total_submitted`, `total_processed`, `total_approved`, `total_rejected`, `all_done`) are all global variables shared between the producer, consumer, and monitor threads. A single `pthread_mutex_t shared_mutex` guards all of them, since every thread that touches the queue also touches the statistics in the same critical section - using one mutex avoids the risk of a thread holding one lock while needing another (no lock-ordering/deadlock risk).

**How mutex locking and unlocking are applied** - every read or write of the shared state is wrapped in `pthread_mutex_lock(&shared_mutex)` / `pthread_mutex_unlock(&shared_mutex)`. The producer locks once per reservation to check the queue, insert the item, and signal; the consumer locks once to remove an item (unlocking before `sleep(CONSUME_DELAY)` so the 3-second "processing" delay does not block the producer from submitting), then locks again afterwards to record the approve/reject outcome; the monitor locks once per report to read a consistent snapshot of all counters and the queue size.

**How condition variables coordinate thread execution** - two condition variables are used: `queue_not_full` (signalled by the consumer after removing an item) and `queue_not_empty` (signalled by the producer after inserting an item). A thread that cannot proceed calls `pthread_cond_wait()`, which atomically releases the mutex and blocks, then re-acquires the mutex automatically once woken - so no thread busy-waits or holds the lock while idle.

**How full and empty queue situations are handled** - the producer wraps its check in `while(queue_count == QUEUE_CAPACITY) pthread_cond_wait(&queue_not_full, &shared_mutex);` before inserting, printing "queue full, ... is waiting for space" each time it blocks. The consumer wraps its check in `while(queue_count == 0) pthread_cond_wait(&queue_not_empty, &shared_mutex);` before removing, printing "queue empty, waiting for a reservation request". Both use `while` rather than `if` so a spurious wakeup re-checks the condition instead of proceeding incorrectly.

**How reservation requests are approved or rejected** - after the consumer removes a request and simulates processing time, `int approved = (request.book_id % 2 == 0);` determines the outcome: an even `book_id` means the book is available (`total_approved` incremented, "APPROVED" printed), an odd `book_id` means it is not (`total_rejected` incremented, "REJECTED" printed). `total_processed` is incremented in the same locked section regardless of outcome.

**How the monitoring thread safely accesses shared information** - `monitor_reservations` sleeps `MONITOR_INTERVAL` seconds, then locks `shared_mutex` before reading `total_submitted`, `total_processed`, `total_approved`, `total_rejected`, and `queue_count` together, so the printed line is always a consistent snapshot rather than a mix of values from before and after a producer/consumer update. It also reads the `all_done` flag inside the same locked section to decide whether to loop again.

**How the application terminates all threads safely** - the producer and consumer each run a fixed loop of `TOTAL_RESERVATIONS` iterations, so they return naturally once all 15 reservations are submitted/processed. The consumer sets `all_done = 1` (under the mutex) right after processing the 15th reservation; the monitor's loop condition checks this flag after each sleep and exits once it is set. `main()` calls `pthread_join()` on all three threads so it waits for every thread to actually finish before printing the final report and calling `pthread_mutex_destroy()` / `pthread_cond_destroy()` to release the synchronisation resources cleanly.
