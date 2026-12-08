bits 64
default rel

section .text

global nova_context_switch

; void nova_context_switch(uint64_t **old_stack, uint64_t *new_stack)
; Save the SysV AMD64 callee-saved registers and swap stack pointers.
nova_context_switch:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15

    mov [rdi], rsp
    mov rsp, rsi

    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret

section .note.GNU-stack noalloc noexec nowrite progbits
