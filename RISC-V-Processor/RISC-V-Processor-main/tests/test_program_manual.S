    addi x1, x0, 5
    addi x2, x0, 10
loop:
    beq x1, x2, exit
    add  x4, x1, x2   # delay slot filled manually
    addi x3, x3, 1
    sub  x5, x2, x1
    jal  x0, loop
    addi x3, x3, 1   # delay slot for jal
exit:
    sw   x3, 0(x0)
