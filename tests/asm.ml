# x86-64 inline assembly: popcnt, a syscall (write), rdtsc, a pinned register
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
x:u = 0xff00ff
pr as(u "popcnt %1, %0" x)
s = "hi from a syscall\n"
n = as(i:rax "syscall" 1:rax 1:rdi s:rsi 18:rdx "~rcx" "~r11" "~memory")
pr n
t0:u = as(u:rax "rdtsc; shl $32, %%rdx; or %%rdx, %%rax" "~rdx")
t1:u = as(u:rax "rdtsc; shl $32, %%rdx; or %%rdx, %%rax" "~rdx")
pr t1 >= t0 as(i "lea (%1,%2,4), %0" 3 5)
as v "nop"
