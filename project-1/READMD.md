# Explanation for the project 1 outputs with screenshots

### Part B - Q1: Architecture, ELF Type, Entry Point

![readelf -h output](screenshots/readelf-h.png)

**Architecture:** Advanced Micro Devices X86-64 (x86-64 / AMD64).

**ELF Type:** DYN (Position-Independent Executable). GCC builds PIE binaries by default, so the kernel loads this file at a randomized base address (ASLR); every address in the headers is an offset, not a final runtime address.

**Entry point:** 0x10e0. This is NOT main() - it is _start, the small startup routine linked in from crt1.o. _start sets up the initial stack/registers and calls __libc_start_main(), which in turn calls main().


### Part B - Q2: Section Purposes

### Screenshots (I split it into two because the output could not contain in 1 screenshot)
![readelf -S output](screenshots/readelf-S-0.png)
![readelf -S output](screenshots/readelf-S-1.png)

**.text** (addr 0x10e0, size 0x545) - holds the actual compiled machine instructions: _start, main(), create_transaction(), process_transactions(), print_report(), and the startup/library glue code. Flags AX = allocated + executable.

**.data** (addr 0x4000, size 0x18) - holds initialized global/static variables whose value is not zero, e.g. our global `starting_balance = 100000.00`. Flags WA = writable + allocated, stored in the file.

**.bss** (addr 0x4018, size 0x8) - reserved space for uninitialized/zero-initialized global or static variables. Type NOBITS means it takes no actual space in the file on disk, the loader just zero-fills this memory at runtime. (Our program has no zero-initialized globals, so this is small/unused space from the C runtime itself.)

**.plt** (addr 0x1020, size 0x10) + **.plt.sec** (addr 0x1090, size 0x50)
- Procedure Linkage Table. Small stub routines used to call functions that live in shared libraries (printf, malloc, free). Each external call first jumps through a .plt stub.

**.got** (addr 0x3f98, size 0x68) - Global Offset Table. Holds the real runtime addresses of external functions/variables, filled in by the dynamic linker (ld.so) either at load time or on first call (lazy binding). The .plt stub jumps through the matching .got entry to reach the real function.


### Part B - Q3: Static vs Dynamic Linking

![file and readelf -d output](screenshots/readelf-d.png)

The executable is **dynamically linked**.

Evidence:
- `file program` reports "dynamically linked, interpreter /lib64/ld-linux-x86-64.so.2" - a statically linked binary would have no interpreter line at all.
- `readelf -d program` shows a Dynamic section with a `NEEDED` entry for `libc.so.6`, meaning the program depends on the C standard library being resolved at load time by the dynamic linker (ld.so), rather than having libc's code copied into the executable itself.
- Entries like `PLTGOT`, `JMPREL`, and `RELA` are only present in dynamically linked binaries - they tell ld.so how to patch the .got table with real addresses for functions like printf() and malloc() which live inside libc.so.6.
- `FLAGS_1: NOW PIE` confirms it is also a Position-Independent Executable (matches the DYN type from Q1) with BIND_NOW, meaning all symbols are resolved immediately at program startup rather than lazily on first call.


### Part B - Q4: Reconstructing main() and the Three Functions

## Full disassembly can be found here: [objdump-d.txt](objdump-d.txt)

The binary is stripped, so objdump shows no function names - only addresses. Each function body starts right after an `endbr64` instruction. By tracing register usage, calls, and constants, the four functions can be matched back to the source as follows.

----

**Function at 0x11c9 - 0x132c = create_transaction()**
\`\`\`
call   10d0 <malloc@plt>        # malloc(0x3c) = malloc(60) = 5 * sizeof(Transaction)
movl   $0x1 ... $0x5            # local ids[] = {1,2,3,4,5}
movss  0x20d4(%rip),%xmm0 ...   # local amounts[] loaded from .rodata floats
movl   $0x1 / $0x0 ...          # local types[] = {1,0,1,0,1} (DEPOSIT=1, WITHDRAWAL=0)
cmpl   $0x4,-0x6c(%rbp)
jle    1285                     # loop i = 0..4, copies id/amount/type into malloc'd array
\`\`\`
Reconstructed: allocates memory for 5 transactions, fills them with sample id/amount/type values in a loop, returns the pointer.

----

**Function at 0x132d - 0x143c = process_transactions()**
\`\`\`
mov %rdi,-0x18(%rbp)   # param 1: Transaction *transactions
mov %rsi,-0x20(%rbp)   # param 2: double *total_deposits
mov %rdx,-0x28(%rbp)   # param 3: double *total_withdrawals
mov %rcx,-0x30(%rbp)   # param 4: double *final_balance
pxor %xmm0,%xmm0 ; movsd %xmm0,(...)   # *total_deposits = 0, *total_withdrawals = 0
mov 0x8(%rax),%eax
cmp $0x1,%eax
jne 13ca                # if (transaction_type == DEPOSIT) ... else ...
addsd ...                # accumulate amount into total_deposits or total_withdrawals
addsd / subsd ...        # *final_balance = starting_balance + deposits - withdrawals
\`\`\`
Reconstructed: loops through all 5 transactions, separates deposits from withdrawals with a conditional, totals them, and computes final balance.

----

**Function at 0x143d - 0x159a = print_report()**
\`\`\`
call 10a0 <puts@plt>     # puts("Transaction Report Display"), puts("---...")
cmp $0x1,%eax ; jne 14b4  # picks "Deposit" vs "Withdrawal" label per transaction
call 10c0 <printf@plt>   # printf("ID: %d, Amount: %.2f, Type: %s\n", ...)
call 10a0 <puts@plt>     # separator line
call 10c0 <printf@plt>   # x3: Total Deposits / Total Withdrawals / Final balance
\`\`\`
Reconstructed: prints each transaction's id/amount/type, then prints the totals and final balance.

----

**Function at 0x159b - 0x1624 = main()**
\`\`\`
call 11c9 <...>          # transactions = create_transaction()
call 132d <...>          # process_transactions(transactions, &deposits, &withdrawals, &balance)
call 143d <...>          # print_report(transactions, deposits, withdrawals, balance)
call 1090 <free@plt>     # free(transactions)
mov $0x0,%eax ; ret       # return 0
\`\`\`
Reconstructed: calls the three functions in sequence, frees the memory, and returns 0.


### Part B - Q5: One Conditional Branch and One Loop

**Loop — inside create_transaction(), addresses 0x1305-0x130d**
\`\`\`
1305:  83 45 94 01             addl   $0x1,-0x6c(%rbp)     # i++
1309:  83 7d 94 04             cmpl   $0x4,-0x6c(%rbp)     # compare i to 4
130d:  0f 8e 72 ff ff ff       jle    1285                 # if i <= 4, jump back to 1285 (loop body)
\`\`\`
The local variable at `-0x6c(%rbp)` is the loop counter `i`. It is incremented by 1, then compared against `4`. `jle` ("jump if less or equal") jumps back to address `0x1285`, the top of the loop body, as long as `i <= 4`. Since the counter starts at 0 (set earlier with `movl $0x0,-0x6c(%rbp)`), this executes the loop body for i = 0,1,2,3,4 - exactly 5 iterations. This is the compiled form of:
\`\`\`c
for (i = 0; i < NUM_TRANSACTIONS; i++)
\`\`\`
(the compiler rewrote `i < 5` as `i <= 4`, an equivalent, slightly cheaper comparison for signed integers).

**Conditional branch — inside process_transactions(), addresses 0x1386-0x138c**
\`\`\`
1386:  8b 40 08                mov    0x8(%rax),%eax       # load transaction_type (struct offset 8)
1389:  83 f8 01                cmp    $0x1,%eax            # compare to 1 (DEPOSIT)
138c:  75 3c                   jne    13ca                 # if not equal, jump to the withdrawal branch
\`\`\`
`%rax` holds the address of the current `Transaction` element. `0x8(%rax)` reads the `transaction_type` field (offset 8 because `id` and `amount` each take 4 bytes before it). It is compared against `1`, the integer value of the enum constant `DEPOSIT`. `jne` ("jump if not equal") skips to address `0x13ca` - the `else` branch that adds to `total_withdrawals` - whenever the type is `WITHDRAWAL` (0). If the comparison is equal, execution falls through to the next instructions, which add the amount to `total_deposits`. This is the compiled form of:
\`\`\`c
if (transactions[i].transaction_type == DEPOSIT) {
    *total_deposits += transactions[i].amount;
} else {
    *total_withdrawals += transactions[i].amount;
}
\`\`\`


### Part B - Q6: How printf() and malloc() Are Reached via Dynamic Linking

printf() and malloc() are not compiled into this executable - they live inside `libc.so.6` (confirmed by the `NEEDED` entry in `readelf -d`, Q3).
The compiler/linker instead generates small stub routines for each external function, and the dynamic linker (`ld-linux-x86-64.so.2`, the interpreter from Q3) fills in their real addresses.

**Call sites in .text:**
\`\`\`
11e9:  e8 e2 fe ff ff   call   10d0 <malloc@plt>
151f:  e8 9c fb ff ff   call   10c0 <printf@plt>
\`\`\`
Instead of calling `libc` directly, `create_transaction()` and `print_report()` call a local stub at `0x10d0` / `0x10c0` in the `.plt.sec` section.

**The stubs themselves:**
\`\`\`
00000000000010c0 <printf@plt>:
    10c0:  f3 0f 1e fa   endbr64
    10c4:  ff 25 fe 2e 00 00   jmp *0x2efe(%rip)   # 3fc8 (GOT entry)

00000000000010d0 <malloc@plt>:
    10d0:  f3 0f 1e fa   endbr64
    10d4:  ff 25 f6 2e 00 00   jmp *0x2ef6(%rip)   # 3fd0 (GOT entry)
\`\`\`
Each stub does one thing: jump indirectly through its own slot in the Global Offset Table (`.got`, base `0x3f98` per `readelf -d`'s `PLTGOT`
entry). That GOT slot holds the real, resolved address of `printf`/`malloc` inside `libc.so.6` once mapped into memory.

**Who fills in the GOT:** `readelf -d` showed:
\`\`\`
(FLAGS)      BIND_NOW
(FLAGS_1)    Flags: NOW PIE
\`\`\`
`BIND_NOW` means this binary uses *eager* binding (also called full RELRO): the dynamic linker resolves every GOT entry for every external symbol immediately at program startup, before `main()` runs - using the relocation entries listed under `JMPREL`/`RELA` in the dynamic section.
This is why each `.plt.sec` stub is just a direct `jmp` through the GOT, with no fallback call to a lazy-resolver routine.

(Without `BIND_NOW`, GCC's default is *lazy* binding: the first call to a function like `printf` would jump to a resolver in `.plt[0]`, which calls into `ld.so` to look up the symbol and patch the GOT entry; every call after that first one jumps straight to the resolved address. The older-style stubs with `push $n; jmp 1020` seen in the plain `.plt` section at `0x1020` are the lazy-binding form - unused at runtime here because `BIND_NOW` forces eager resolution instead.)

In short: `.text` -> `.plt.sec` stub -> `.got` entry -> real function in `libc.so.6`, with the address in `.got` supplied by `ld.so` using the relocation metadata (`JMPREL`, `RELA`, `PLTGOT`) from the dynamic section.


### Part C: Dynamic Analysis Using strace

  Full output: [strace-output.txt](strace-output.txt)

  **Q1/Q2 - Syscalls observed, classified by category:**

  | Syscall | Category | Purpose |
  |---|---|---|
  | `execve("./program", ...)` | Program startup | Loads and starts the program image |
  | `openat(... "/usr/lib/.../libc.so.6" ...)` | Program startup | Opens the shared C library to load it |
  | `mmap(NULL, 2231696, PROT_READ, ...)` | Program startup | Maps libc.so.6's code/data into memory |
  | `arch_prctl(ARCH_SET_FS, ...)` | Program startup | Sets up thread-local storage before `main()` runs |
  | `brk(0x5f4390635000)` | Memory management | Extends the heap - backs our `malloc()` call |
  | `mmap(NULL, 8192, ...MAP_ANONYMOUS...)` | Memory management | Anonymous memory used internally by the dynamic linker/libc |
  | `write(1, "Transaction Report Display\n", 27)` | Input/output | Terminal output produced by `puts()`/`printf()` |
  | `write(1, "Total Deposits: 7950.50\n", 24)` | Input/output | Terminal output produced by `printf()` |
  | `exit_group(0)` | Program termination | Terminates the process after `main()` returns |

  (Also present: `openat`/`read`/`fstat`/`close` on `/etc/ld.so.cache` and
  `libc.so.6` - all part of program startup / dynamic linking.)

**Q3 - How malloc() and printf() relate to the syscalls observed:**

Neither `malloc()` nor `printf()` is itself a syscall - both are library functions in `libc` that wrap syscalls:

- `malloc()` asks glibc's allocator for memory. For a small request like ours (`malloc(60)` in `create_transaction()`), glibc typically already has enough space in its heap arena after the initial setup, but here we can see it grow the heap with:
  \`\`\`
  brk(NULL)                 = 0x5f4390614000   # query current break
  brk(0x5f4390635000)       = 0x5f4390635000   # extend heap for our malloc(60)
  \`\`\`
  (Larger allocations instead use `mmap()`; small ones use `brk`/`sbrk`.)

- `printf()`/`puts()` format text into an internal stdio buffer and only trigger an actual syscall when that buffer is flushed - one `write()` per call here, since each of our print statements ends with `\n` and stdout is line-buffered. Example:
  \`\`\`
  write(1, "Total Deposits: 7950.50\n", 24) = 24
  \`\`\`
  This is the direct result of our `printf("Total Deposits: %.2f\n", total_deposits);` call in `print_report()`.

**Q4 - Syscall associated with program termination:**
\`\`\`
exit_group(0)                           = ?
+++ exited with 0 +++
\`\`\`


### Part C: Dynamic Analysis Using strace

Full output: [strace-output.txt](strace-output.txt)


**Q1 - At least five distinct syscalls observed during execution:**
- execve
- brk
- mmap
- openat
- write
- exit_group

**Q2 - Classification of system calls observed into categories:**
- Program startup: execve, openat (opens libc.so.6), mmap (maps libc into memory), arch_prctl (sets up thread-local storage before main())
- Memory management: brk (extends the heap - backs our malloc() call), mmap (anonymous memory used internally by the dynamic linker/libc)
- Input/output: write (terminal output produced by printf()/puts())
- Program termination: exit_group (ends the process after main() returns)


**Q3 - How malloc() and printf() relate to the syscalls observed:**

Neither `malloc()` nor `printf()` is itself a syscall - both are library functions in `libc` that wrap syscalls:

- `malloc()` asks glibc's allocator for memory. For a small request like ours (`malloc(60)` in `create_transaction()`), glibc typically already has enough space in its heap arena after the initial setup, but here we can see it grow the heap with:
  \`\`\`
  brk(NULL)                 = 0x5f4390614000   # query current break
  brk(0x5f4390635000)       = 0x5f4390635000   # extend heap for our malloc(60)
  \`\`\`
  (Larger allocations instead use `mmap()`; small ones use `brk`/`sbrk`.)

- `printf()`/`puts()` format text into an internal stdio buffer and only trigger an actual syscall when that buffer is flushed - one `write()` per call here, since each of our print statements ends with `\n` and stdout is line-buffered. Example:
  \`\`\`
  write(1, "Total Deposits: 7950.50\n", 24) = 24
  \`\`\`
  This is the direct result of our `printf("Total Deposits: %.2f\n", total_deposits);` call in `print_report()`.

**Q4 - Syscall associated with program termination:**
\`\`\`
exit_group(0)                           = ?
+++ exited with 0 +++
\`\`\`
`exit_group()` is called once `main()` returns 0. It terminates the entire process (all threads, though this program is single-threaded) and
reports exit status 0 back to the shell, matching our `return 0;` in `main()`.
`exit_group()` is called once `main()` returns 0. It terminates the entire process (all threads, though this program is single-threaded) and reports exit status 0 back to the shell, matching our `return 0;` in `main()`.


### Part D: Debugging and Memory Inspection Using `gdb`

Compiled with: `gcc -Wall -O0 -g -fno-inline -o program_debug program.c`

**Q1 - Breakpoints at _start, main(), and one user-defined function:**
\`\`\`
(gdb) break _start
Breakpoint 1 at 0x10e0
(gdb) break main
Breakpoint 2 at 0x15a7: file program.c, line 89.
(gdb) break create_transaction
Breakpoint 3 at 0x11d5: file program.c, line 26.
(gdb) run
Breakpoint 1.2, 0x00007ffff7fe32c0 in _start () from /lib64/ld-linux-x86-64.so.2
\`\`\`
`break _start` matched the symbol in two places: `1.1` in `program_debug` itself, and `1.2` in the dynamic linker `/lib64/ld-linux-x86-64.so.2`.
Since this is a dynamically linked executable, the kernel transfers control to the interpreter's `_start` first (to load shared libraries), so `1.2` is hit before our own program's entry point:
\`\`\`
(gdb) continue
Breakpoint 1.1, 0x00005555555550e0 in _start ()
\`\`\`


Helpful screenshot for the above: ![obj dump output](screenshots/obj-dump.png)


**Q2 - Call stack during execution:**
\`\`\`
(gdb) continue
Breakpoint 2, main () at program.c:89
(gdb) bt
#0  main () at program.c:89

(gdb) continue
Breakpoint 3, create_transaction () at program.c:26
(gdb) bt
#0  create_transaction () at program.c:26
#1  0x00005555555555bb in main () at program.c:90
\`\`\`
At `main()`, the stack has a single frame. Once `create_transaction()` is called, `bt` shows two frames: frame `#0` (the current function, `create_transaction`) and frame `#1` (its caller, `main`, with the return address `0x5555555555bb` into `main` at line 90 — the call site).

**Q3 - Inspecting global, heap, and local memory:**

Global variable:
\`\`\`
(gdb) print starting_balance
$1 = 100000
\`\`\`

Local (stack) variables inside `create_transaction()`:
\`\`\`
(gdb) print ids
$2 = {1, 2, 3, 4, 5}
(gdb) print i
$3 = 0
\`\`\`

Dynamically allocated (heap) transaction records, inspected after `create_transaction()` returns and `main()` stores the pointer:
\`\`\`
(gdb) finish
Value returned is $4 = (Transaction *) 0x555555559010
(gdb) print transactions[0]
$5 = {id = 1, amount = 700, transaction_type = DEPOSIT}
(gdb) print transactions[1]
$6 = {id = 2, amount = 12500.5, transaction_type = WITHDRAWAL}
(gdb) print transactions[2]
$7 = {id = 3, amount = 2500, transaction_type = DEPOSIT}
(gdb) print transactions[3]
$8 = {id = 4, amount = 7500, transaction_type = WITHDRAWAL}
(gdb) print transactions[4]
$9 = {id = 5, amount = 4750.5, transaction_type = DEPOSIT}
\`\`\`

**Q4 - Differences between stack, heap, and global memory:**

- **Global memory** - `starting_balance` is allocated once, for the entire lifetime of the program, in the `.data` section (Part B, Q2).
  It is accessible from any function without being passed as a parameter, which is why `print starting_balance` worked from inside `create_transaction()` with no special setup.

- **Stack memory** - `ids`, `amounts`, `types`, and `i` are local variables inside `create_transaction()`. They live in that function's stack frame, are created when the function is entered and destroyed the moment it returns (`finish` dropped us back into `main`'s frame, after which those variables are no longer in scope). Each nested call adds a new frame on top (seen in the `bt` output: frame `#0` on top of frame `#1`).

- **Heap memory** - the `Transaction` array returned by `create_transaction()` was allocated with `malloc()` at runtime, at address `0x555555559010` — a region separate from both the stack and
the global `.data`/`.bss` sections. Unlike stack memory, it survives after `create_transaction()` returns (its pointer is still valid in `main()`, letting us read `transactions[0..4]`), and it must be explicitly released with `free()`, which our `main()` does before returning.
