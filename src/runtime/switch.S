// Transitions between 64-bit host code and 32-bit guest code. See internal.h for the Thread layout.
#define HOST_RSP 0
#define HOST_FS 8
#define TEB 16
#define HOST_CW 24
#define GUEST_CW 26
#define SELECTOR 28
#define BASE_RSP 32
#define TEB_THREAD 0xf70
#define GUEST_CS 0x23

#define R_EAX 0
#define R_ECX 4
#define R_EDX 8
#define R_EBX 12
#define R_ESI 16
#define R_EDI 20
#define R_EBP 24
#define R_ESP 28
#define R_EFLAGS 32
#define R_EIP 36

    .bss
    .globl pc2_has_fsgsbase
    .hidden pc2_has_fsgsbase
pc2_has_fsgsbase: .long 0

    .text

// Guest FS base from the Thread in \t. Clobbers rax.
.macro LOAD_GUEST_FS t
    cmpl $0, pc2_has_fsgsbase(%rip)
    je 1f
    mov TEB(\t), %rax
    wrfsbase %rax
    jmp 2f
1:  mov SELECTOR(\t), %eax
    mov %eax, %fs
2:
.endm

// Host FS base from the Thread in \t. Clobbers rax, rcx, rdi, rsi, r11 on the slow path; \t must not be one of them.
.macro LOAD_HOST_FS t
    cmpl $0, pc2_has_fsgsbase(%rip)
    je 1f
    mov HOST_FS(\t), %rax
    wrfsbase %rax
    jmp 2f
1:  mov $158, %eax            // arch_prctl
    mov $0x1002, %edi         // ARCH_SET_FS
    mov HOST_FS(\t), %rsi
    syscall
2:
.endm

// Loads the guest registers from rsi, with r8d = guest esp after the jump, and far-returns to eip.
.macro JUMP_GUEST
    sub $8, %r8
    mov R_EIP(%rsi), %eax
    mov %eax, (%r8)
    movl $GUEST_CS, 4(%r8)
    mov R_EAX(%rsi), %eax
    mov R_ECX(%rsi), %ecx
    mov R_EDX(%rsi), %edx
    mov R_EBX(%rsi), %ebx
    mov R_EDI(%rsi), %edi
    mov R_EBP(%rsi), %ebp
    mov R_ESI(%rsi), %esi
    mov %r8, %rsp
    lretl
.endm

    .globl pc2_enter
    .hidden pc2_enter
    .type pc2_enter, @function
pc2_enter:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    push HOST_RSP(%rdi)
    push %rsi
    sub $8, %rsp              // keep host_rsp 16-byte aligned
    mov %rsp, HOST_RSP(%rdi)
    fnstcw HOST_CW(%rdi)
    fldcw GUEST_CW(%rdi)
    mov $0x2b, %eax
    mov %eax, %ds
    mov %eax, %es
    LOAD_GUEST_FS %rdi
    mov R_ESP(%rsi), %r8d
    JUMP_GUEST
    .size pc2_enter, .-pc2_enter

    .globl pc2_leave_entry
    .hidden pc2_leave_entry
    .type pc2_leave_entry, @function
pc2_leave_entry:              // 64-bit mode, guest registers live
    mov %esp, %r9d
    mov %fs:TEB_THREAD, %r12
    mov HOST_RSP(%r12), %rsp
    mov 8(%rsp), %r10         // Regs*
    mov %eax, R_EAX(%r10)
    mov %ecx, R_ECX(%r10)
    mov %edx, R_EDX(%r10)
    mov %ebx, R_EBX(%r10)
    mov %esi, R_ESI(%r10)
    mov %edi, R_EDI(%r10)
    mov %ebp, R_EBP(%r10)
    mov %r9d, R_ESP(%r10)
.Lunwind:
    cld
    fnstcw GUEST_CW(%r12)
    fldcw HOST_CW(%r12)
    LOAD_HOST_FS %r12
    add $16, %rsp
    pop HOST_RSP(%r12)
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
    .size pc2_leave_entry, .-pc2_leave_entry

    .globl pc2_abandon
    .hidden pc2_abandon
    .type pc2_abandon, @function
pc2_abandon:                  // host mode; host FS is already loaded, reloading it is harmless
    mov %rdi, %r12
    mov BASE_RSP(%r12), %rsp
    fninit
    fldcw GUEST_CW(%r12)
    jmp .Lunwind
    .size pc2_abandon, .-pc2_abandon

    .globl pc2_thunk_entry
    .hidden pc2_thunk_entry
    .type pc2_thunk_entry, @function
pc2_thunk_entry:              // guest stack: thunk index, return address, arguments...
    mov %esp, %r9d
    mov %fs:TEB_THREAD, %r11
    mov HOST_RSP(%r11), %rsp
    sub $48, %rsp
    mov %eax, R_EAX(%rsp)
    mov %ecx, R_ECX(%rsp)
    mov %edx, R_EDX(%rsp)
    mov %ebx, R_EBX(%rsp)
    mov %esi, R_ESI(%rsp)
    mov %edi, R_EDI(%rsp)
    mov %ebp, R_EBP(%rsp)
    mov 4(%r9), %eax
    mov %eax, R_EIP(%rsp)
    lea 8(%r9), %eax
    mov %eax, R_ESP(%rsp)     // address of the first argument
    mov (%r9), %r13d          // index
    mov %r11, %r12
    cld
    fnstcw GUEST_CW(%r12)
    fldcw HOST_CW(%r12)
    LOAD_HOST_FS %r12
    mov %r12, %rdi
    mov %rsp, %rsi
    mov %r13d, %edx
    call pc2_dispatch         // returns the argument bytes to pop
    mov %rsp, %rsi
    mov R_ESP(%rsi), %r8d
    add %rax, %r8
    fldcw GUEST_CW(%r12)
    LOAD_GUEST_FS %r12
    JUMP_GUEST
    .size pc2_thunk_entry, .-pc2_thunk_entry

    .section .note.GNU-stack,"",@progbits
