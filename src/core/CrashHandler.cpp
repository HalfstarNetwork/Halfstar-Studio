#include "CrashHandler.h"

#include <QDir>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <ctime>
#include <string>

namespace halfstar::CrashHandler {

static std::wstring s_dir;

static LONG WINAPI onCrash(EXCEPTION_POINTERS* ep) {
    // Keep this handler simple: the process state may be corrupted.
    wchar_t stamp[32];
    std::time_t t = std::time(nullptr);
    std::tm tmv {};
    localtime_s(&tmv, &t);
    wcsftime(stamp, 32, L"%Y-%m-%d %H-%M-%S", &tmv);
    const std::wstring base = s_dir + L"\\Crash " + stamp;

    // 1) Minidump (for deep debugging)
    HANDLE dump = CreateFileW((base + L".dmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (dump != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei { GetCurrentThreadId(), ep, FALSE };
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump, MiniDumpNormal, &mei, nullptr, nullptr);
        CloseHandle(dump);
    }

    // 2) Human-readable call stack
    FILE* f = nullptr;
    _wfopen_s(&f, (base + L".txt").c_str(), L"w");
    if (f) {
        fprintf(f, "Halfstar Studio %s crashed.\nException code: 0x%08lX at address %p\n\nCall stack:\n",
                HALFSTAR_VERSION, ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
        HANDLE proc = GetCurrentProcess();
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
        SymInitialize(proc, nullptr, TRUE);
        CONTEXT ctx = *ep->ContextRecord;
        STACKFRAME64 frame {};
        frame.AddrPC.Offset = ctx.Rip;    frame.AddrPC.Mode = AddrModeFlat;
        frame.AddrFrame.Offset = ctx.Rbp; frame.AddrFrame.Mode = AddrModeFlat;
        frame.AddrStack.Offset = ctx.Rsp; frame.AddrStack.Mode = AddrModeFlat;
        char symBuf[sizeof(SYMBOL_INFO) + 512];
        for (int i = 0; i < 48; ++i) {
            if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, GetCurrentThread(), &frame, &ctx, nullptr,
                             SymFunctionTableAccess64, SymGetModuleBase64, nullptr) || frame.AddrPC.Offset == 0)
                break;
            auto* sym = reinterpret_cast<SYMBOL_INFO*>(symBuf);
            sym->SizeOfStruct = sizeof(SYMBOL_INFO);
            sym->MaxNameLen = 511;
            DWORD64 disp = 0;
            const char* name = SymFromAddr(proc, frame.AddrPC.Offset, &disp, sym) ? sym->Name : "?";
            IMAGEHLP_LINE64 line { sizeof(IMAGEHLP_LINE64) };
            DWORD ldisp = 0;
            char module[MAX_PATH] = "?";
            HMODULE hm = nullptr;
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(frame.AddrPC.Offset), &hm))
                GetModuleFileNameA(hm, module, MAX_PATH);
            const char* modName = strrchr(module, '\\') ? strrchr(module, '\\') + 1 : module;
            if (SymGetLineFromAddr64(proc, frame.AddrPC.Offset, &ldisp, &line))
                fprintf(f, "#%02d %s!%s  (%s:%lu)\n", i, modName, name, line.FileName, line.LineNumber);
            else
                fprintf(f, "#%02d %s!%s\n", i, modName, name);
        }
        SymCleanup(proc);
        fclose(f);
        // Also print to stderr (visible in CI logs and terminals)
        _wfopen_s(&f, (base + L".txt").c_str(), L"r");
        if (f) {
            char buf[512];
            while (fgets(buf, sizeof(buf), f)) fputs(buf, stderr);
            fclose(f);
        }
    }

    if (!GetEnvironmentVariableW(L"HALFSTAR_NO_CRASH_DIALOG", nullptr, 0)) {
        const std::wstring msg = L"Halfstar Studio crashed and has to close.\n\nA crash report was saved to:\n" + base +
                                 L".txt\n\nPlease attach it to a bug report on GitHub.";
        MessageBoxW(nullptr, msg.c_str(), L"Halfstar Studio", MB_ICONERROR | MB_OK);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

void install(const QString& reportDir) {
    QDir().mkpath(reportDir);
    s_dir = QDir::toNativeSeparators(reportDir).toStdWString();
    SetUnhandledExceptionFilter(onCrash);
}

} // namespace halfstar::CrashHandler

#else

namespace halfstar::CrashHandler {
void install(const QString&) {}
}

#endif
