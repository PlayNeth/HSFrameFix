#include "common.h"
#include "crashlog.h"
#include "log.h"
#include "helpers.h"

// ---------------------------------------------------------------------------
// Crash log
// ---------------------------------------------------------------------------
// A crash looks like the game closing by itself, and nothing says where it
// was. A first-chance handler writes the first few faults to the log: what,
// where (module + offset), the registers, and the addresses on the stack that
// point into code, nearest first. A fault seen first-chance may still be
// handled, so the log only says where the game was if it then closes.
static volatile LONG g_crashN = 0;

static void Where(char* out, size_t n, DWORD addr) {
    HMODULE m = nullptr;
    char path[MAX_PATH] = "";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)addr, &m) && m && GetModuleFileNameA(m, path, sizeof(path))) {
        const char* name = strrchr(path, '\\');
        snprintf(out, n, "%s+0x%lX", name ? name + 1 : path, (unsigned long)(addr - (DWORD)m));
    } else snprintf(out, n, "0x%08lX", (unsigned long)addr);
}

static LONG CALLBACK CrashSeen(EXCEPTION_POINTERS* x) {
    DWORD code = x->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_STACK_OVERFLOW &&
        code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO &&
        code != EXCEPTION_PRIV_INSTRUCTION && code != EXCEPTION_IN_PAGE_ERROR)
        return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_crashN) > 4) return EXCEPTION_CONTINUE_SEARCH;
    const CONTEXT* c = x->ContextRecord;
    char at[300];
    Where(at, sizeof(at), (DWORD)x->ExceptionRecord->ExceptionAddress);
    if (code == EXCEPTION_ACCESS_VIOLATION && x->ExceptionRecord->NumberParameters >= 2)
        Logf("fault: access violation at %s, %s 0x%08lX (if the game closes now, this is where)\n", at,
             x->ExceptionRecord->ExceptionInformation[0] == 1 ? "writing" :
             x->ExceptionRecord->ExceptionInformation[0] == 8 ? "running" : "reading",
             (unsigned long)x->ExceptionRecord->ExceptionInformation[1]);
    else Logf("fault: 0x%08lX at %s (if the game closes now, this is where)\n", (unsigned long)code, at);
    Logf("  eax %08lX ebx %08lX ecx %08lX edx %08lX esi %08lX edi %08lX ebp %08lX esp %08lX thread %lu\n",
         c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp, GetCurrentThreadId());
    if (code == EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;     // (no room to walk it)
    // the stack's words that point into a module's code, nearest first
    char line[1024]; int len = 0, found = 0;
    const DWORD* sp = (const DWORD*)c->Esp;
    for (int i = 0; i < 400 && found < 14; i++) {
        if (IsBadReadPtr(sp + i, 4)) break;
        DWORD v = sp[i];
        MEMORY_BASIC_INFORMATION mi;
        if (v < 0x10000 || !VirtualQuery((void*)v, &mi, sizeof(mi)) || mi.Type != MEM_IMAGE ||
            !(mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            continue;
        char w[300]; Where(w, sizeof(w), v);
        len += snprintf(line + len, sizeof(line) - len, "%s%s", found ? ", " : "", w);
        found++;
        if (len > 900) break;
    }
    if (found) Logf("  stack: %s\n", line);
    return EXCEPTION_CONTINUE_SEARCH;
}

void InstallCrashLog() {
    const char* cmd = GetCommandLineA();
    const char* args = cmd;                      // past the exe's name (quoted or not)
    if (*args == '"') { args++; while (*args && *args != '"') args++; if (*args) args++; }
    else while (*args && *args != ' ') args++;
    while (*args == ' ') args++;
    Logf("command line: %.150s\n", *args ? args : "(no arguments)");
    Logf("crash log: %s\n", AddVectoredExceptionHandler(1, CrashSeen) ? "on" : "could not be set up");
}
