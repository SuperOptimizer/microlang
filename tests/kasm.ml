# inline PTX in a kernel: as T "template" operands
# only x86-64 (its asm, or kernels: the CUDA run time is for x86-64 Linux)
gpu k o:*u32 =
  ? ix < 64:
    l = as(u32 "mov.u32 %0, %%laneid;")
    o[ix] = as(u32 "add.u32 %0, %1, %2;" l 100:u32)
o = gm u32 64
go k 2 32 o
sync
pr o[0] o[5] o[37]
