# Project 2 - Assembly-Based Sensor Data Validation and Analysis

**Environment:** NASM 3.01 on Linux x86-64. The program uses raw Linux syscalls (`open`, `read`, `write`, `close`, `exit`) directly - no C library, no linking against libc.

## 1. Assembly source file

[sensor_readings.asm](sensor_readings.asm)

## 2. Build instructions

```bash
nasm -f elf64 -o sensor_readings.o sensor_readings.asm
ld -o sensor_readings sensor_readings.o
./sensor_readings
```

Note: (The `implicit DEFAULT ABS is deprecated` warning from NASM 3.x is harmless - it's just a newer, stricter notice about absolute vs. RIP-relative addressing defaults, and does not affect correctness.)

## 3. Test input file

[sensor_readings.txt](sensor_readings.txt):
```
25
30
invalid
18
42
-5
105

99
```

This single file is deliberately built to exercise every validation path required:
- **Valid measurements (0-100):** 25, 30, 18, 42, 99
- **Non-numeric / invalid text:** `invalid`
- **Out-of-range negative:** `-5`
- **Out-of-range positive:** `105`
- **Empty line:** the blank line between `105` and `99`

Expected output:
```
Total records: 9
Valid measurements: 5
Invalid measurements: 4
Sum of valid measurements: 214
Minimum measurement: 18
Maximum measurement: 99
```

## 4. Execution evidence

![execution evidence](screenshots/project-2-execuion.png)

The screenshot shows, in order:
1. `nasm` + `ld` building the program successfully.
2. `./sensor_readings` run against `sensor_readings.txt`, producing the exact expected output above - proving valid, invalid, and empty records are all handled correctly.
3. The file temporarily renamed away (`mv sensor_readings.txt sensor_readings.txt.bak`) and the program run again, printing `Error: could not open sensor_readings.txt` and exiting - proving the file-open error path works.
4. The file restored (`mv sensor_readings.txt.bak sensor_readings.txt`) and the program re-run, producing the same correct output again.

## How the implementation satisfies each requirement

**File handling** - `_start` opens the file with the `open` syscall and checks for a negative return value (`.open_error`). The file is read in a loop via the `read` syscall into a 64KB buffer until EOF (`rax == 0`) or the buffer is full, with a check for a negative return value on each call (`.read_error`). The file descriptor is closed with `close` as soon as reading finishes, before any processing begins.

**Memory traversal and record extraction** - `.scan_lines` walks the buffer one byte at a time looking for `0x0A` (`'\n'`). Each line is passed to `validate_line` as a `[start, end)` pointer pair. Before that, `.process_line` trims a trailing `0x0D` (`'\r'`) if present, so both Unix (LF) and Windows (CRLF) line endings are handled identically. A zero-length `[start, end)` range is treated as an empty line. `.check_last_line` handles the case where the file doesn't end with a trailing newline, so the final line is never silently dropped.

**Numeric validation and processing** - `validate_line` converts the ASCII digits of each record into an integer by walking the characters and computing `value = value * 10 + digit` (`imul`/`add`), after first checking for and consuming an optional leading `-`. Any non-digit character encountered aborts the record as invalid. Once converted, the value is range-checked against 0-100 inclusive; anything outside that range (including negative values) is rejected. `total_records`, `valid_count`, and `invalid_count` are tracked in dedicated registers (`r8`, `r9`, `r10`) and updated on every call.

**Control flow and arithmetic** - the buffer scan and the per-character digit loop are both implemented with explicit compare/jump pairs (`cmp`/`jl`/`jg`/`jge`/`jne`/`je`). Conditional branches distinguish digit vs. non-digit characters, in-range vs. out-of-range values, and first-valid-measurement vs. subsequent measurements (for seeding `min`/`max`). Arithmetic instructions (`imul`, `add`, `sub`, `div`, `neg`) handle ASCII-to-integer conversion, sum accumulation, and min/max comparisons.

**Output and program termination** - the six result lines are printed with a small set of reusable helpers (`print_string`, `print_number`, `print_newline`).
If no valid measurements were found (`valid_count == 0`), `Minimum`/`Maximum` print `N/A` instead of a number. The program exits cleanly via the `exit` syscall with status 0 on success, or status 1 after printing an error message if the file could not be opened or read.

**Code documentation** - every instruction block in `sensor_readings.asm` has an inline comment explaining what it does (file I/O, line/record extraction, digit
conversion, range validation, statistics updates, and printing).

## Debugging note (for the report)

During testing, `Sum of valid measurements` initially printed `582` instead of the correct `214`, while every other statistic (total, valid, invalid, min, max) was correct. The cause: the sum accumulator was originally held in `r11`, but the x86-64 `syscall` instruction always clobbers `rcx` and `r11` as a side effect (the kernel uses them internally to save the return address and flags for `sysret`). By the time the program printed the `Sum` line, it had already issued several `write` syscalls for the `Total`/`Valid`/`Invalid` lines, each of which destroyed `r11`'s contents - leaving behind a leftover `RFLAGS` value (`0x246` = `582`) instead of the real sum. The fix was to move the sum accumulator to `rbp`, a register that `syscall` does not touch, while leaving `r8`-`r10`, `r12`, `r13` untouched since they are unaffected by `syscall` and were already reading correctly.
