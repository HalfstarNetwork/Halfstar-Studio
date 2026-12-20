/*
 * Single-file installer stub (Windows, no Qt).
 *
 * The packed installer is:  [this stub][payload.zip][u64 payload size][8-byte magic "HSSETUP1"]
 * At startup the stub reads its own executable, extracts the zip into a temporary
 * folder, runs "Halfstar Setup.exe" from it, waits, then removes the folder.
 */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "miniz.h"

static const char kMagic[8] = { 'H', 'S', 'S', 'E', 'T', 'U', 'P', '1' };

static void fail(const wchar_t* msg) {
    MessageBoxW(NULL, msg, L"Halfstar Studio Setup", MB_ICONERROR | MB_OK);
}

static unsigned char* readSelf(size_t* outSize) {
    wchar_t path[MAX_PATH * 4];
    if (!GetModuleFileNameW(NULL, path, MAX_PATH * 4)) return NULL;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size;
    GetFileSizeEx(f, &size);
    unsigned char* data = (unsigned char*)malloc((size_t)size.QuadPart);
    DWORD read = 0;
    size_t total = 0;
    while (data && total < (size_t)size.QuadPart) {
        DWORD chunk = (DWORD)min((size_t)size.QuadPart - total, (size_t)(64u << 20));
        if (!ReadFile(f, data + total, chunk, &read, NULL) || read == 0) { free(data); data = NULL; break; }
        total += read;
    }
    CloseHandle(f);
    *outSize = total;
    return data;
}

static int writeFileW(const wchar_t* path, const void* data, size_t size) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD written = 0;
    BOOL ok = WriteFile(f, data, (DWORD)size, &written, NULL) && written == size;
    CloseHandle(f);
    return ok;
}

static void removeTree(const wchar_t* dir) {
    /* SHFileOperation needs a double-NUL-terminated string */
    wchar_t buf[MAX_PATH * 4 + 2] = { 0 };
    wcsncpy(buf, dir, MAX_PATH * 4);
    SHFILEOPSTRUCTW op = { 0 };
    op.wFunc = FO_DELETE;
    op.pFrom = buf;
    op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)inst; (void)prev; (void)cmd; (void)show;
    size_t size = 0;
    unsigned char* self = readSelf(&size);
    if (!self || size < 16 || memcmp(self + size - 8, kMagic, 8) != 0) {
        fail(L"This installer is damaged. Please download it again.");
        return 1;
    }
    uint64_t payloadSize = 0;
    memcpy(&payloadSize, self + size - 16, 8);
    if (payloadSize == 0 || payloadSize > size - 16) {
        fail(L"This installer is damaged. Please download it again.");
        return 1;
    }
    const unsigned char* payload = self + size - 16 - payloadSize;

    wchar_t temp[MAX_PATH], dir[MAX_PATH * 2];
    GetTempPathW(MAX_PATH, temp);
    swprintf(dir, MAX_PATH * 2, L"%sHalfstarSetup-%lu", temp, (unsigned long)GetTickCount());
    SHCreateDirectoryExW(NULL, dir, NULL);

    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_mem(&zip, payload, (size_t)payloadSize, 0)) {
        fail(L"This installer is damaged. Please download it again.");
        return 1;
    }
    int ok = 1;
    mz_uint count = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < count && ok; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) { ok = 0; break; }
        if (strstr(st.m_filename, "..")) continue; /* never write outside the folder */
        wchar_t rel[MAX_PATH * 2], full[MAX_PATH * 4];
        MultiByteToWideChar(CP_UTF8, 0, st.m_filename, -1, rel, MAX_PATH * 2);
        for (wchar_t* p = rel; *p; ++p) if (*p == L'/') *p = L'\\';
        swprintf(full, MAX_PATH * 4, L"%s\\%s", dir, rel);
        if (mz_zip_reader_is_file_a_directory(&zip, i)) { SHCreateDirectoryExW(NULL, full, NULL); continue; }
        wchar_t parent[MAX_PATH * 4];
        wcscpy(parent, full);
        wchar_t* slash = wcsrchr(parent, L'\\');
        if (slash) { *slash = 0; SHCreateDirectoryExW(NULL, parent, NULL); }
        size_t outSize = 0;
        void* data = mz_zip_reader_extract_to_heap(&zip, i, &outSize, 0);
        ok = data && writeFileW(full, data, outSize);
        mz_free(data);
    }
    mz_zip_reader_end(&zip);
    free(self);
    if (!ok) {
        fail(L"Could not unpack the installer. Is the disk full?");
        removeTree(dir);
        return 1;
    }

    wchar_t exe[MAX_PATH * 4], cmdline[MAX_PATH * 4 + 4];
    swprintf(exe, MAX_PATH * 4, L"%s\\Halfstar Setup.exe", dir);
    swprintf(cmdline, MAX_PATH * 4 + 4, L"\"%s\"", exe);
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmdline, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        fail(L"Could not start the installer.");
        removeTree(dir);
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    removeTree(dir);
    return (int)code;
}
