; task_switch.s - the actual stack swap that makes multitasking work.
;
; void context_switch(uint32_t* old_esp_out, uint32_t new_esp);
;
; Saves the callee-saved registers (the ones cdecl says we must preserve)
; onto the current stack, stashes the resulting ESP into *old_esp_out, then
; loads ESP from new_esp and pops that task's own previously-saved
; registers before returning.
;
; The "returning" part is the trick: `ret` pops whatever is sitting where
; the new stack's saved registers leave it. For a task that's run before,
; that's the return address into its own earlier call to context_switch,
; so execution resumes exactly where that task left off. For a brand new
; task (see task_create in task.c), that slot is fabricated to hold the
; address of a startup trampoline instead - so the very first "return"
; actually launches the task.

global context_switch

section .text
context_switch:
    push ebp
    push ebx
    push esi
    push edi

    mov eax, [esp + 20]   ; old_esp_out (arg 1)
    mov [eax], esp

    mov esp, [esp + 24]   ; new_esp (arg 2)

    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

section .note.GNU-stack noalloc noexec nowrite progbits
