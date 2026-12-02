
#include "runtime/platform.h"

#include <time.h>
#include <errno.h>
#include <signal.h>
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstring>

#if !defined(__aarch64__)
#error "platform_android.cpp: only aarch64 is supported"
#endif

namespace recomp::platform {

uint64_t MonotonicNs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ULL
         + uint64_t(ts.tv_nsec);
}

void SleepUntilNs(uint64_t t) {
    timespec ts{
        time_t(t / 1000000000ULL),
        long(t % 1000000000ULL)
    };

    while (clock_nanosleep(
        CLOCK_MONOTONIC,
        TIMER_ABSTIME,
        &ts,
        nullptr
    ) == EINTR) {}
}

// ---------------------------------------------------------------------------
// Context switching. Android (bionic) has no getcontext/makecontext/
// swapcontext, so we provide a tiny aarch64 replacement (ShimCtx).
// The real ucontext_t is still used below for signal handlers.
// ---------------------------------------------------------------------------
namespace {

struct ShimCtx {
    uint64_t x[12];   // x19..x30  (offset 0)
    uint64_t sp;      //           (offset 96)
    double   d[8];    // d8..d15   (offset 104)
    struct { void* ss_sp; size_t ss_size; } uc_stack;
    ShimCtx* uc_link;
};

static_assert(offsetof(ShimCtx, sp) == 96, "asm offset");
static_assert(offsetof(ShimCtx, d) == 104, "asm offset");

__attribute__((naked, noinline))
void ShimSwapAsm(ShimCtx* /*from*/, ShimCtx* /*to*/) {
    asm volatile(
        "stp x19, x20, [x0, #0]\n"
        "stp x21, x22, [x0, #16]\n"
        "stp x23, x24, [x0, #32]\n"
        "stp x25, x26, [x0, #48]\n"
        "stp x27, x28, [x0, #64]\n"
        "stp x29, x30, [x0, #80]\n"
        "mov x9, sp\n"
        "str x9, [x0, #96]\n"
        "stp d8,  d9,  [x0, #104]\n"
        "stp d10, d11, [x0, #120]\n"
        "stp d12, d13, [x0, #136]\n"
        "stp d14, d15, [x0, #152]\n"
        "ldp x19, x20, [x1, #0]\n"
        "ldp x21, x22, [x1, #16]\n"
        "ldp x23, x24, [x1, #32]\n"
        "ldp x25, x26, [x1, #48]\n"
        "ldp x27, x28, [x1, #64]\n"
        "ldp x29, x30, [x1, #80]\n"
        "ldr x9, [x1, #96]\n"
        "mov sp, x9\n"
        "ldp d8,  d9,  [x1, #104]\n"
        "ldp d10, d11, [x1, #120]\n"
        "ldp d12, d13, [x1, #136]\n"
        "ldp d14, d15, [x1, #152]\n"
        "ret\n"
    );
}

// Called when the entry function returns: go to uc_link, or abort.
void ShimFinish(ShimCtx* link) {
    if (link) {
        ShimCtx dead;
        std::memset(&dead, 0, sizeof dead);
        ShimSwapAsm(&dead, link);
    }
    std::abort();
}

// First code run on a new stack.
// x19 = fn, x20 = uc_link, x21 = ShimFinish
__attribute__((naked, noinline))
void ShimEntry() {
    asm volatile(
        "blr x19\n"
        "mov x0, x20\n"
        "blr x21\n"
        "brk #0\n"
    );
}

int ShimGet(ShimCtx* c) {
    std::memset(c->x, 0, sizeof c->x);
    c->sp = 0;
    return 0;
}

void ShimMake(ShimCtx* c, void (*fn)()) {
    uintptr_t top = (uintptr_t(c->uc_stack.ss_sp) + c->uc_stack.ss_size)
                    & ~uintptr_t(15);
    std::memset(c->x, 0, sizeof c->x);
    c->x[0]  = uint64_t(uintptr_t(fn));                // x19
    c->x[1]  = uint64_t(uintptr_t(c->uc_link));        // x20
    c->x[2]  = uint64_t(uintptr_t(&ShimFinish));       // x21
    c->x[11] = uint64_t(uintptr_t(&ShimEntry));        // x30
    c->sp    = top;
}

void ShimSwap(ShimCtx* from, ShimCtx* to) {
    ShimSwapAsm(from, to);
}

ShimCtx g_caller_ctx, g_stack_ctx;

}  // namespace

void RunOnStack(void* stack, size_t size, void (*fn)()) {
    ShimGet(&g_stack_ctx);
    g_stack_ctx.uc_stack.ss_sp = stack;
    g_stack_ctx.uc_stack.ss_size = size;
    g_stack_ctx.uc_link = &g_caller_ctx;

    ShimMake(&g_stack_ctx, fn);
    ShimSwap(&g_caller_ctx, &g_stack_ctx);
}

struct Coroutine {
    ShimCtx uc;
    void (*fn)(void*) = nullptr;
    void* arg = nullptr;
    bool started = true;
};

namespace {
thread_local Coroutine* t_starting = nullptr;

void CoroutineStart() {
    Coroutine* c = t_starting;
    c->fn(c->arg);
    std::abort();
}
}

Coroutine* NewCoroutine(
    void* stack,
    size_t size,
    void (*fn)(void*),
    void* arg
) {
    auto* c = new Coroutine;

    ShimGet(&c->uc);
    c->uc.uc_stack.ss_sp = stack;
    c->uc.uc_stack.ss_size = size;
    c->uc.uc_link = nullptr;

    ShimMake(&c->uc, CoroutineStart);

    c->fn = fn;
    c->arg = arg;
    c->started = false;

    return c;
}

Coroutine* ThreadCoroutine() {
    auto* c = new Coroutine;
    std::memset(&c->uc, 0, sizeof c->uc);
    return c;
}

void SwitchCoroutine(Coroutine* from, Coroutine* to) {
    if (!to->started) {
        to->started = true;
        t_starting = to;
    }

    ShimSwap(&from->uc, &to->uc);
}

void FreeCoroutine(Coroutine* c) {
    delete c;
}

// ---------------------------------------------------------------------------
// Signal handler helpers: these use the REAL bionic ucontext_t.
// ---------------------------------------------------------------------------
FaultContext ReadFaultContext(const void* context) {
    FaultContext f{};
    const auto* u = static_cast<const ucontext_t*>(context);
    const mcontext_t& m = u->uc_mcontext;

    f.pc = uintptr_t(m.pc);
    f.caller = uintptr_t(m.regs[30]);

    return f;
}

bool RedirectToCall(void* context, void (*fn)()) {
    auto* u = static_cast<ucontext_t*>(context);
    auto& m = u->uc_mcontext;

    m.regs[30] = m.pc + 4;
    m.pc = reinterpret_cast<uintptr_t>(fn);

    return true;
}

}
