    addi x1, x0, 5
    addi x2, x0, 10
loop:
    beq x1, x2, exit
    addi x3, x3, 1
    add  x4, x1, x2
    sub  x5, x2, x1
    jal  x0, loop
    nop
exit:
    sw   x3, 0(x0)
