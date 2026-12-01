
#include "runtime/platform.h"
#include <time.h>
#include <errno.h>
#include <cstdlib>
#include <cstring>
#include <ucontext.h>

namespace recomp::platform {

uint64_t MonotonicNs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ULL + uint64_t(ts.tv_nsec);
}

void SleepUntilNs(uint64_t t) {
    timespec ts{time_t(t / 1000000000ULL), long(t % 1000000000ULL)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {}
}

void RunOnStack(void*, size_t, void (*fn)()) { fn(); }

struct Coroutine {
    void (*fn)(void*) = nullptr;
    void* arg = nullptr;
    bool started = false;
};

Coroutine* NewCoroutine(void*, size_t, void (*fn)(void*), void* arg) {
    auto* c = new Coroutine;
    c->fn = fn;
    c->arg = arg;
    return c;
}

Coroutine* ThreadCoroutine() { return new Coroutine; }

void SwitchCoroutine(Coroutine*, Coroutine* to) {
    if (to && !to->started && to->fn) {
        to->started = true;
        to->fn(to->arg);
    }
    std::abort();
}

void FreeCoroutine(Coroutine* c) { delete c; }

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
#include "runtime/platform.h"
#include <time.h>
#include <errno.h>
#include <cstdlib>
#include <cstring>
#include <ucontext.h>

namespace recomp::platform {

uint64_t MonotonicNs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ULL + uint64_t(ts.tv_nsec);
}

void SleepUntilNs(uint64_t t) {
    timespec ts{time_t(t / 1000000000ULL), long(t % 1000000000ULL)};
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) == EINTR) {}
}

void RunOnStack(void*, size_t, void (*fn)()) { fn(); }

struct Coroutine {
    void (*fn)(void*) = nullptr;
    void* arg = nullptr;
    bool started = false;
};

Coroutine* NewCoroutine(void*, size_t, void (*fn)(void*), void* arg) {
    auto* c = new Coroutine;
    c->fn = fn;
    c->arg = arg;
    return c;
}

Coroutine* ThreadCoroutine() { return new Coroutine; }

void SwitchCoroutine(Coroutine*, Coroutine* to) {
    if (to && !to->started && to->fn) {
        to->started = true;
        to->fn(to->arg);
    }
    std::abort();
}

void FreeCoroutine(Coroutine* c) { delete c; }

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
