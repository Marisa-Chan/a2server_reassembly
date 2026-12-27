#pragma once

#include <functional>

namespace tangar_crash {

// Install the top-level unhandled SEH exception filter and CRT/C++ fatal
// handlers (idempotent; safe to call across repeated map reloads).
void SetExceptionFilter();

// Reserve extra stack space on the calling thread so stack-overflow faults
// still have room to log to host.log and write a minidump.
void EnsureThreadStackGuarantee();

// Configure whether this process is running in multi-tenant / all-in-one mode.
// Controls minidump and process-wide crash/host log placement (<exe_dir>\logs\).
void SetMultiTenantMode(bool enabled);

// Register an optional callback invoked during crash handling (inside an SEH
// guard) to attempt emergency character saves across all active tenants.
void SetEmergencySaveAllCallback(std::function<void()> cb);

// Set/get the current thread's teardown/lifecycle phase breadcrumb, printed in
// crash and diagnostic dumps if a fault occurs mid-operation.
void SetCrashPhase(const char* phase);
const char* GetCrashPhase();

class ScopedCrashPhase {
public:
    explicit ScopedCrashPhase(const char* phase) : prev_(GetCrashPhase()) {
        SetCrashPhase(phase);
    }

    ~ScopedCrashPhase() {
        SetCrashPhase(this->prev_);
    }

    ScopedCrashPhase(const ScopedCrashPhase&) = delete;
    ScopedCrashPhase& operator=(const ScopedCrashPhase&) = delete;

private:
    const char* prev_;
};

// Append a timestamped lifecycle/shutdown diagnostic line to <logs_dir>/host.log.
// Thread-safe and safe to call from any thread (with or without g_Director).
void LogHostEvent(const char* format, ...);

// Write a minidump + stack trace for the current thread without terminating
// the process - for non-crash failures (e.g. suppressed MFC error boxes or
// caught top-level thread C++ exceptions).
void WriteDiagnostic(const char* reason);

} // namespace tangar_crash
