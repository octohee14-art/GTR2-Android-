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
