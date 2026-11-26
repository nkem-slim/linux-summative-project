BUFSIZE equ 65536           ; max file size we can read into memory at once
section .data
    filename    db "sensor_readings.txt", 0   ; path to the input file, NUL-terminated
    err_open_msg    db "Error: could not open sensor_readings.txt", 10
    err_open_len    equ $ - err_open_msg
    err_read_msg    db "Enter: could not read sensor_readings.txt", 10
    err_read_len    equ $ - err_read_msg

    s_total     db "Total records: "
    s_total_len     equ $ - s_total
    s_valid     db "Valid measurements: "
    s_valid_len     equ $ - s_valid
    s_invalid     db "Invalid measurements: "
    s_invalid_len     equ $ - s_invalid
    s_sum       db "Sum of valid measurements: "
    s_sum_len       equ $ - s_sum
    s_min       db "Minimum measurement: "
    s_min_len      equ $ - s_min
    s_max       db "Maximum measurement: "
    s_max_len     equ $ - s_max
    s_na      db "N/A"
    s_na_len      equ $ - s_na
    newline     db 10

section .bss
    file_buf    resb BUFSIZE   ; holds the whole file contents
    num_buf    resb 32   ; scratch space for integer -> ASCII conversion

section .text
global _start

_start:
    mov rax, 2    ; syscall number: open
    mov rdi, filename    ; path to the file
    mov rsi, 0    ; flags: O_RDONLY
    mov rdx, 0    ; mode, unused for O_RDONLY
    syscall
    cmp rax, 0
    jl .open_error    ; negative return value = open failed
    mov r15, rax    ; r15 = file descriptor, used until closed

    xor r14, r14    ; r14 = total bytes read so far
.read_loop:
    mov rax, 0    ; syscall number: read
    mov rdi, r15    ; fd
    lea rsi, [file_buf + r14]    ; write right after what we already have
    mov rdx, BUFSIZE
    sub rdx, r14    ; remaining free space in the buffer
    syscall
    cmp rax, 0
    jl .read_error    ; negative return value = read failed
    je .read_done    ; zero bytes returned = end of file
    add r14, rax    ; advance total bytes read
    cmp r14, BUFSIZE
    jl .read_loop    ; keep reading while there is room
.read_done:

    mov rax, 3    ; syscall number: close
    mov rdi, r15
    syscall

    xor r8, r8    ; r8  = total_records
    xor r9, r9    ; r9  = valid_count
    xor r10, r10    ; r10 = invalid_count
    xor rbp, rbp    ; rbp = sum of valid measurements (not r11: syscall clobbers r11)
    xor r12, r12    ; r12 = minimum valid measurement
    xor r13, r13    ; r13 = maximum valid measurement

    lea rbx, [file_buf]    ; rbx = start of the current line
    lea rcx, [file_buf]    ; rcx = scanning cursor
    lea rdx, [file_buf + r14]    ; rdx = one-past-the-end of the data we read

.scan_lines:
    cmp rcx, rdx
    jge .check_last_line    ; reached end of buffer
    movzx eax, byte [rcx]
    cmp al, 10    ; 10 = '\n', end of a line (Unix LF)
    je .process_line
    inc rcx
    jmp .scan_lines

.process_line:
    mov rsi, rcx    ; rsi = line end (exclusive), may still include a CR
    cmp rsi, rbx
    je .line_ready    ; empty line, nothing to trim
    movzx eax, byte [rsi - 1]
    cmp al, 13    ; 13 = '\r', strip it for Windows CRLF endings
    jne .line_ready
    dec rsi
.line_ready:
    call validate_line    ; validates and scores [rbx, rsi)
    inc rcx    ; skip past the '\n'
    mov rbx, rcx    ; next line starts right after it
    jmp .scan_lines

.check_last_line:
    cmp rbx, rdx
    je .print_results    ; nothing left over, nothing to do
    mov rsi, rdx
    call validate_line
    jmp .print_results

.print_results:
    mov rsi, s_total
    mov rdx, s_total_len
    call print_string
    mov rax, r8
    call print_number
    call print_newline

    mov rsi, s_valid
    mov rdx, s_valid_len
    call print_string
    mov rax, r9
    call print_number
    call print_newline

    mov rsi, s_invalid
    mov rdx, s_invalid_len
    call print_string
    mov rax, r10
    call print_number
    call print_newline

    mov rsi, s_sum
    mov rdx, s_sum_len
    call print_string
    mov rax, rbp
    call print_number
    call print_newline

    mov rsi, s_min
    mov rdx, s_min_len
    call print_string
    cmp r9, 0
    je .min_na    ; no valid measurements seen, print N/A instead
    mov rax, r12
    call print_number
    jmp .min_done
.min_na:
    mov rsi, s_na
    mov rdx, s_na_len
    call print_string
.min_done:
    call print_newline

    mov rsi, s_max
    mov rdx, s_max_len
    call print_string
    cmp r9, 0
    je .max_na
    mov rax, r13
    call print_number
    jmp .max_done
.max_na:
    mov rsi, s_na
    mov rdx, s_na_len
    call print_string
.max_done:
    call print_newline

    mov rax, 60    ; syscall number: exit
    mov rdi, 0    ; exit status 0
    syscall

.open_error:
    mov rsi, err_open_msg
    mov rdx, err_open_len
    call print_string
    mov rax, 60
    mov rdi, 1
    syscall

.read_error:
    mov rax, 3    ; close whatever we opened before bailing out
    mov rdi, r15
    syscall
    mov rsi, err_read_msg
    mov rdx, err_read_len
    call print_string
    mov rax, 60
    mov rdi, 1
    syscall


validate_line:
    inc r8    ; one more record seen, valid or not

    cmp rbx, rsi
    je .invalid    ; empty line -> invalid measurement

    mov r14, rbx    ; r14 = cursor walking the characters
    xor rdi, rdi    ; rdi = sign flag, 0 = positive, 1 = negative
    movzx eax, byte [r14]
    cmp al, '-'
    jne .no_sign
    mov rdi, 1    ; record the leading minus sign
    inc r14    ; and skip over it
.no_sign:
    cmp r14, rsi
    je .invalid    ; a lone "-" with no digits -> invalid

    xor r15, r15    ; r15 = accumulated numeric value
.digit_loop:
    cmp r14, rsi
    jge .parsed    ; consumed every character successfully
    movzx eax, byte [r14]
    cmp al, '0'
    jl .invalid
    cmp al, '9'
    jg .invalid    ; non-digit character -> invalid
    sub al, '0'    ; al = digit value 0-9
    imul r15, r15, 10    ; value = value * 10
    add r15, rax    ; value += digit
    inc r14
    jmp .digit_loop

.parsed:
    cmp rdi, 0
    je .check_range
    neg r15    ; apply the sign we saw earlier
.check_range:
    cmp r15, 0
    jl .invalid    ; negative -> outside 0-100
    cmp r15, 100
    jg .invalid    ; above 100 -> outside 0-100

    inc r9    ; valid_count++
    add rbp, r15    ; sum += value
    cmp r9, 1
    jne .not_first_valid
    mov r12, r15    ; first valid value seeds min/max
    mov r13, r15
    ret
.not_first_valid:
    cmp r15, r12
    jge .check_max
    mov r12, r15    ; new minimum
.check_max:
    cmp r15, r13
    jle .done
    mov r13, r15    ; new maximum
.done:
    ret

.invalid:
    inc r10    ; invalid_count++
    ret


print_string:
    push rax
    push rdi
    push rsi
    push rdx
    mov rax, 1    ; syscall number: write
    mov rdi, 1    ; fd = stdout
    syscall
    pop rdx
    pop rsi
    pop rdi
    pop rax
    ret

print_number:
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi

    lea rdi, [num_buf + 31]    ; build the digit string backwards from the end
    xor rcx, rcx    ; rcx = digit count

    cmp rax, 0
    jne .convert
    dec rdi
    mov byte [rdi], '0'    ; special case: value is exactly zero
    inc rcx
    jmp .print_it

.convert:
    mov rbx, 10    ; divisor
.convert_loop:
    cmp rax, 0
    je .print_it
    xor rdx, rdx
    div rbx    ; rax = rax / 10, rdx = rax % 10
    add dl, '0'
    dec rdi
    mov byte [rdi], dl
    inc rcx
    jmp .convert_loop

.print_it:
    mov rsi, rdi    ; rsi = start of the digit string
    mov rdx, rcx    ; rdx = number of digits
    call print_string

    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax
    ret

print_newline:
    push rsi
    push rdx
    mov rsi, newline
    mov rdx, 1
    call print_string
    pop rdx
    pop rsi
    ret
