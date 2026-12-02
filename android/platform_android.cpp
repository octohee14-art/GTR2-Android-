
#include "runtime/platform.h"

#include <time.h>
#include <errno.h>
#include <cstdlib>
#include <ucontext.h>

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

namespace {
ucontext_t g_caller_ctx, g_stack_ctx;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

void RunOnStack(void* stack, size_t size, void (*fn)()) {
    getcontext(&g_stack_ctx);
    g_stack_ctx.uc_stack.ss_sp = stack;
    g_stack_ctx.uc_stack.ss_size = size;
    g_stack_ctx.uc_link = &g_caller_ctx;

    makecontext(&g_stack_ctx, fn, 0);
    swapcontext(&g_caller_ctx, &g_stack_ctx);
}

struct Coroutine {
    ucontext_t uc;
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

    getcontext(&c->uc);
    c->uc.uc_stack.ss_sp = stack;
    c->uc.uc_stack.ss_size = size;
    c->uc.uc_link = nullptr;

    makecontext(&c->uc, CoroutineStart, 0);

    c->fn = fn;
    c->arg = arg;
    c->started = false;

    return c;
}

Coroutine* ThreadCoroutine() {
    return new Coroutine;
}

void SwitchCoroutine(Coroutine* from, Coroutine* to) {
    if (!to->started) {
        to->started = true;
        t_starting = to;
    }

    swapcontext(&from->uc, &to->uc);
}

void FreeCoroutine(Coroutine* c) {
    delete c;
}

#pragma clang diagnostic pop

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
