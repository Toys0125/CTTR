/*
 * CTTR's fiber switch (0x2063EA) moves the guest stack and executes ret 4.
 * A literal C translation moves only g_esp, then returns down the OLD native
 * stack. Pair every guest descriptor with a Windows fiber so its suspended
 * translated C frames travel with the guest stack.
 *
 * The original CreateFiber (0x20634B) and ConvertThreadToFiber (0x206429)
 * still allocate/initialize the game's own descriptors and guest stacks.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "recomp/gen/recomp_types.h"

extern void sub_002063D7_gen(void);

typedef struct GuestFiberState {
    uint32_t r_ax, r_cx, r_dx, r_sp, r_bx, r_si, r_di;
    uint32_t frame_bp, seh_bp, fs_base, seh_head;
    int direction, fp_top, fp_cmp;
    uint16_t fp_control, fp_cc;
    uint32_t mxcsr;
    double fp_values[8];
    RecompXmm xmm_values[8];
} GuestFiberState;

typedef struct NativeGuestFiber {
    struct NativeGuestFiber *next;
    uint32_t descriptor, tls_block, initial_pc;
    DWORD owner_thread;
    void *native;
    int owns_stack;
    GuestFiberState state;
} NativeGuestFiber;

static SRWLOCK s_fiber_lock = SRWLOCK_INIT;
static NativeGuestFiber *s_fibers;
static RECOMP_TLS NativeGuestFiber *s_current;

static void fiber_fail(const char *reason, uint32_t descriptor)
{
    fprintf(stderr, "[FIBER] fatal: %s; descriptor=%08X thread=%lu "
                    "guest_esp=%08X win32=%lu\n",
            reason, descriptor, (unsigned long)GetCurrentThreadId(),
            g_esp, (unsigned long)GetLastError());
    fflush(stderr);
    /* Continuing would return through another fiber's guest/native frames. */
    TerminateProcess(GetCurrentProcess(), ERROR_INVALID_DATA);
    abort();
}

/* Validate host mappings before touching a descriptor supplied by the title.
 * Avoid IsBadReadPtr: VirtualQuery also lets us reject read-only save frames. */
static void check_guest_memory(uint32_t address, size_t length, int writable)
{
    uintptr_t first, end, cursor;
    if (!address || length > UINT32_MAX ||
        (uint64_t)address + length > UINT64_C(0x100000000))
        fiber_fail("invalid guest address range", address);
    first = (uintptr_t)XBOX_PTR(address);
    end = first + length;
    if (end < first) fiber_fail("host address range overflow", address);
    for (cursor = first; cursor < end;) {
        MEMORY_BASIC_INFORMATION mbi;
        uintptr_t region_end;
        DWORD access;
        if (!VirtualQuery((void *)cursor, &mbi, sizeof(mbi)) ||
            mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            fiber_fail("unmapped guest fiber memory", address);
        access = mbi.Protect & 0xffu;
        if (access != PAGE_READONLY && access != PAGE_READWRITE &&
            access != PAGE_WRITECOPY && access != PAGE_EXECUTE_READ &&
            access != PAGE_EXECUTE_READWRITE && access != PAGE_EXECUTE_WRITECOPY)
            fiber_fail("unreadable guest fiber memory", address);
        if (writable && access != PAGE_READWRITE && access != PAGE_WRITECOPY &&
            access != PAGE_EXECUTE_READWRITE && access != PAGE_EXECUTE_WRITECOPY)
            fiber_fail("read-only guest fiber memory", address);
        region_end = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
        if (region_end <= cursor) fiber_fail("invalid host memory region", address);
        cursor = region_end;
    }
}

static uint32_t current_guest_tls(void)
{
    uint32_t slots, index, block, slot;
    check_guest_memory(g_fs_base, 8, 1);
    check_guest_memory(0x34F2A0u, 4, 0);
    slots = MEM32(g_fs_base + 4);
    index = MEM32(0x34F2A0u);
    /* This is an x86 effective address, including unsigned 32-bit wrap.
     * CTTR's actual TLS index is -45 (0xFFFFFFD3); fs:[4] points past
     * the slots and the negative index reaches the CRT block pointer. */
    slot = slots + index * 4u;
    check_guest_memory(slot, 4, 0);
    block = MEM32(slot);
    check_guest_memory(block, 0x14, 1);
    return block;
}

static void save_guest_state(GuestFiberState *state)
{
    state->r_ax = g_eax; state->r_cx = g_ecx; state->r_dx = g_edx;
    state->r_sp = g_esp; state->r_bx = g_ebx;
    state->r_si = g_esi; state->r_di = g_edi;
    state->frame_bp = g_ebp; state->seh_bp = g_seh_ebp;
    state->fs_base = g_fs_base; state->seh_head = MEM32(g_fs_base);
    state->direction = g_df; state->fp_top = g_fp_top;
    state->fp_cmp = g_fp_cmp; state->fp_control = g_fp_control_word;
    state->fp_cc = g_fp_cc; state->mxcsr = g_mxcsr;
    memcpy(state->fp_values, g_fp_stack, sizeof(state->fp_values));
    state->xmm_values[0] = g_xmm0; state->xmm_values[1] = g_xmm1;
    state->xmm_values[2] = g_xmm2; state->xmm_values[3] = g_xmm3;
    state->xmm_values[4] = g_xmm4; state->xmm_values[5] = g_xmm5;
    state->xmm_values[6] = g_xmm6; state->xmm_values[7] = g_xmm7;
}

static void restore_guest_state(NativeGuestFiber *fiber)
{
    const GuestFiberState *state = &fiber->state;
    if (fiber->owner_thread != GetCurrentThreadId())
        fiber_fail("fiber migration between host threads is unsupported", fiber->descriptor);
    g_fs_base = state->fs_base;
    g_eax = state->r_ax; g_ecx = state->r_cx; g_edx = state->r_dx;
    g_esp = state->r_sp; g_ebx = state->r_bx;
    g_esi = state->r_si; g_edi = state->r_di;
    g_ebp = state->frame_bp; g_seh_ebp = state->seh_bp;
    MEM32(g_fs_base) = state->seh_head;
    g_df = state->direction; g_fp_top = state->fp_top;
    g_fp_cmp = state->fp_cmp; g_fp_control_word = state->fp_control;
    g_fp_cc = state->fp_cc; g_mxcsr = state->mxcsr;
    memcpy(g_fp_stack, state->fp_values, sizeof(state->fp_values));
    g_xmm0 = state->xmm_values[0]; g_xmm1 = state->xmm_values[1];
    g_xmm2 = state->xmm_values[2]; g_xmm3 = state->xmm_values[3];
    g_xmm4 = state->xmm_values[4]; g_xmm5 = state->xmm_values[5];
    g_xmm6 = state->xmm_values[6]; g_xmm7 = state->xmm_values[7];
    MEM32(fiber->tls_block + 0x10) = fiber->descriptor;
    s_current = fiber;
}

static VOID WINAPI native_fiber_start(void *parameter)
{
    NativeGuestFiber *fiber = (NativeGuestFiber *)parameter;
    recomp_func_t entry;
    if (s_current != fiber || GetCurrentFiber() != fiber->native)
        fiber_fail("native fiber entered with inconsistent state", fiber->descriptor);
    entry = recomp_lookup_manual(fiber->initial_pc);
    if (!entry) entry = recomp_lookup(fiber->initial_pc);
    if (!entry) entry = recomp_lookup_kernel(fiber->initial_pc);
    if (!entry) fiber_fail("initial guest resume PC is unresolved", fiber->descriptor);
    /* The guest ret 4 has already consumed the saved PC and dummy argument.
     * Do not push another return address here. CreateFiber's synthesized frame
     * leaves the entry's own return address and callback argument on the stack. */
    entry();
    fiber_fail("guest fiber entry returned (original path bugchecks)", fiber->descriptor);
}

/* Called with s_fiber_lock held exclusively. */
static NativeGuestFiber *find_fiber(uint32_t descriptor)
{
    NativeGuestFiber *fiber;
    for (fiber = s_fibers; fiber; fiber = fiber->next) {
        if (fiber->descriptor != descriptor) continue;
        if (fiber->owner_thread != GetCurrentThreadId())
            fiber_fail("guest descriptor belongs to another host thread", descriptor);
        return fiber;
    }
    return NULL;
}

static NativeGuestFiber *allocate_mapping(uint32_t descriptor, uint32_t tls_block)
{
    NativeGuestFiber *fiber = (NativeGuestFiber *)calloc(1, sizeof(*fiber));
    if (!fiber) fiber_fail("allocating native fiber mapping failed", descriptor);
    fiber->descriptor = descriptor;
    fiber->tls_block = tls_block;
    fiber->owner_thread = GetCurrentThreadId();
    fiber->next = s_fibers;
    s_fibers = fiber;
    return fiber;
}

void sub_002063EA(void)
{
    uint32_t tls_block, source_va, target_va, call_sp, frame;
    NativeGuestFiber *source, *target;

    call_sp = g_esp;
    check_guest_memory(call_sp, 8, 0);
    target_va = MEM32(call_sp + 4);
    tls_block = current_guest_tls();
    source_va = MEM32(tls_block + 0x10);
    check_guest_memory(source_va, 16, 1);
    check_guest_memory(target_va, 16, 1);

    AcquireSRWLockExclusive(&s_fiber_lock);
    source = find_fiber(source_va);
    if (!source) {
        if (s_current) fiber_fail("guest current-fiber slot changed externally", source_va);
        source = allocate_mapping(source_va, tls_block);
        source->native = IsThreadAFiber() ? GetCurrentFiber() :
            ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
        if (!source->native) fiber_fail("ConvertThreadToFiberEx failed", source_va);
        s_current = source;
    }
    if (s_current != source || GetCurrentFiber() != source->native ||
        source->tls_block != tls_block)
        fiber_fail("guest and native current fibers disagree", source_va);

    /* Match the original push ebp/esi/edi/ebx/fs:[0] save frame exactly.
     * Keep descriptor+0xC meaningful to the guest and to bring-up diagnostics. */
    if (call_sp < 20) fiber_fail("guest fiber stack underflow", source_va);
    frame = call_sp - 20;
    check_guest_memory(frame, 28, 1);
    MEM32(frame) = MEM32(g_fs_base);
    MEM32(frame + 4) = g_ebx;
    MEM32(frame + 8) = g_edi;
    MEM32(frame + 12) = g_esi;
    MEM32(frame + 16) = g_seh_ebp;
    MEM32(source_va + 0xC) = frame;

    save_guest_state(&source->state);
    /* On resumption the native call returns, so its guest ret 4 is accounted
     * for here. Native C locals, including generated local EBP, are suspended
     * on the corresponding Windows fiber's stack. */
    source->state.r_sp = call_sp + 8;

    target = find_fiber(target_va);
    if (!target) {
        uint32_t saved_sp = MEM32(target_va + 0xC);
        check_guest_memory(saved_sp, 28, 0);
        target = allocate_mapping(target_va, tls_block);
        target->state = source->state;
        target->state.seh_head = MEM32(saved_sp);
        target->state.r_bx = MEM32(saved_sp + 4);
        target->state.r_di = MEM32(saved_sp + 8);
        target->state.r_si = MEM32(saved_sp + 12);
        target->state.frame_bp = target->state.seh_bp = MEM32(saved_sp + 16);
        target->initial_pc = MEM32(saved_sp + 20);
        target->state.r_sp = saved_sp + 28;
        target->owns_stack = 1;
        target->native = CreateFiberEx(64 * 1024, 4 * 1024 * 1024,
            FIBER_FLAG_FLOAT_SWITCH, native_fiber_start, target);
        if (!target->native) fiber_fail("CreateFiberEx failed", target_va);
    }
    if (target->tls_block != tls_block)
        fiber_fail("guest fiber moved between TLS blocks", target_va);
    ReleaseSRWLockExclusive(&s_fiber_lock);

    restore_guest_state(target);
    if (target != source) SwitchToFiber(target->native);
    /* A later switch restored source's register snapshot before switching back
     * onto this native stack. Returning now resumes its original C caller. */
    if (s_current != source || GetCurrentFiber() != source->native ||
        MEM32(tls_block + 0x10) != source_va)
        fiber_fail("resumed native fiber has inconsistent guest state", source_va);
}

void sub_002063D7(void)
{
    uint32_t descriptor;
    NativeGuestFiber *fiber, **link;
    check_guest_memory(g_esp, 8, 0);
    descriptor = MEM32(g_esp + 4);
    check_guest_memory(descriptor, 16, 0);
    AcquireSRWLockExclusive(&s_fiber_lock);
    fiber = find_fiber(descriptor);
    if (fiber) {
        if (fiber == s_current || fiber->native == GetCurrentFiber())
            fiber_fail("deleting the running guest fiber is unsupported", descriptor);
        if (!fiber->owns_stack)
            fiber_fail("deleting the converted host thread fiber is unsupported", descriptor);
        for (link = &s_fibers; *link != fiber; link = &(*link)->next) {}
        *link = fiber->next;
        DeleteFiber(fiber->native);
        free(fiber);
    }
    ReleaseSRWLockExclusive(&s_fiber_lock);
    /* Preserve the game's MmDeleteKernelStack call and ret 4 ABI cleanup. */
    sub_002063D7_gen();
}
