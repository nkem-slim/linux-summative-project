# Project 5 - Developing a Concurrent TCP-Based University Event Registration System

**Environment:** C on Linux, built with `gcc` against POSIX threads (`pthread.h`) and BSD sockets (`sys/socket.h`, `netinet/in.h`, `arpa/inet.h`). No external libraries.

## 1. Source files

- [server.c](server.c)
- [client.c](client.c)

## 2. Build instructions

```bash
cd project-5
gcc -o server server.c -pthread
gcc -o client client.c
```

## 3. Running the demo (multiple terminals)

Terminal 1:
```bash
./server
```

Terminals 2-6+ (at least 5, to demonstrate simultaneous connections):
```bash
./client
```

Each client prompts for a student ID (valid: `S1001`-`S1006`), authenticates, displays the event list, and lets the student register for an event ID (`101`, `102`, `103`) or type `EXIT` to leave.

## 4. System data

Valid student IDs: `S1001`, `S1002`, `S1003`, `S1004`, `S1005`, `S1006` (any other ID is rejected).

| Event ID | Event name            | Capacity |
|----------|------------------------|----------|
| 101      | AI Workshop            | 5        |
| 102      | Cybersecurity Seminar  | 4        |
| 103      | Research Conference    | 6        |

## 5. Wire protocol

A simple `\n`-terminated line protocol over TCP:

- Client sends its student ID as the first line.
- Server replies `AUTH_OK` or `AUTH_FAIL`.
- Server sends the event list between `EVENTS_BEGIN`/`EVENTS_END` markers, one `event_id|event_name|registered_count|capacity` line per event, followed by the prompt line.
- Client sends an event ID (or `EXIT`).
- Server replies `REG_OK|id|name`, `REG_DUPLICATE|id|name`, `REG_FULL|id|name`, or `REG_INVALID`, then loops back to resending the event list - until the client sends `EXIT`, at which point the server sends `BYE` and closes.

## 6. Execution evidence

![execution evidence 1](screenshots/project-5-execution-0.png)

![execution evidence 2](screenshots/project-5-execution-1.png)

The screenshots show, in order:
1. The server accepting multiple simultaneous client connections (active client count increasing), each student authenticating, the event list being displayed with live registered/capacity counts, a duplicate registration attempt for the same event correctly rejected (`REG_DUPLICATE`), and successive students registering for the same event with the registered count increasing one at a time.
2. Several client terminals running side by side, each independently authenticating, viewing the event list, and registering - demonstrating that multiple sessions are served concurrently without interfering with each other.

## How the implementation satisfies each requirement

**TCP communication between the client and server** - the server creates a TCP socket, binds it to port 9000, and `listen()`s for connections; the client `connect()`s to that port. Both sides use `read_line()`/`send_line()` helpers that frame messages as `\n`-terminated lines, since TCP is a byte stream and a single `recv()` is not guaranteed to return a whole message - `read_line()` reads one byte at a time until it sees `\n`, which is simple and correct regardless of how the underlying packets are split.

**Student authentication** - the server keeps a fixed array `valid_student_ids[]`. The first line a client sends after connecting is treated as its student ID; `find_student_index()` does a linear search and returns the matching index or `-1`. A match replies `AUTH_OK` and proceeds; no match replies `AUTH_FAIL` and the connection is closed immediately (`goto disconnect`), so an unauthenticated client never reaches the event list or registration logic.

**The concurrency approach used** - the server is thread-per-client: `main()`'s `accept()` loop spawns a new `pthread_create(&tid, NULL, handle_client, client_fd)` for every incoming connection and immediately `pthread_detach()`s it, so the accept loop is never blocked by a slow or long-lived client and the server can serve many students at once (demonstrated with 5+ simultaneous `./client` instances in the screenshots).

**Shared resource protection** - the event table (`events[]`, specifically `registered_count`) and the registration record (`registered_students[][]`) are global state shared by every client thread. A single `pthread_mutex_t data_mutex` protects both together, since a registration decision always needs to check one and then update the other - using one mutex for the pair avoids any lock-ordering issues between threads. A second `pthread_mutex_t clients_mutex` separately protects the `connected_clients` counter used for the connection-count log messages.

**Event capacity management** - a registration request is only accepted if `events[event_index].registered_count < events[event_index].capacity`, checked while `data_mutex` is held. Because the check and the subsequent `registered_count++` happen inside the *same* critical section (lock acquired once, before the check, released only after the counter is updated), two students racing for the last remaining place cannot both pass the check: whichever thread acquires the mutex second will see the already-incremented `registered_count` and correctly receive `REG_FULL` instead of over-booking the event.

**Prevention of duplicate registrations** - `registered_students[student_index][event_index]` is a flag checked in the same locked section before capacity is checked. If a student has already registered for that event the server immediately replies `REG_DUPLICATE` without touching the capacity counter, so repeated attempts can never double-count a single student against an event's capacity.

**Handling of unexpected client disconnections** - every `read_line()` call checks for a return value `<= 0` (socket closed or error). If a client's connection drops at any point - while sending its ID, or mid-registration-loop - the server logs "disconnected unexpectedly", jumps to the `disconnect:` label, closes the socket, decrements `connected_clients`, and the thread exits cleanly. No event registration state is left inconsistent, since the student's connection dropping does not undo a registration it had already completed, and any partially-typed request that never reached the server simply never gets processed.

**Code documentation** - every shared data structure, mutex, and non-obvious step (locking rationale, the atomic check-then-register sequence, line framing, graceful termination) has an explanatory comment directly above it in both `server.c` and `client.c`.
