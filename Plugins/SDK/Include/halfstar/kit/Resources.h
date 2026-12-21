#pragma once
// Halfstar Plugin Kit — files shipped inside a plugin's VST3 bundle.
// Put them in the plugin's Resources/ folder and call halfstar_bundle_resources() in its
// CMakeLists.txt; resourceDir() finds them wherever the bundle is installed.
#include <filesystem>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace halfstar::kit {

// <bundle>.vst3/Contents/Resources
inline std::filesystem::path resourceDir() {
    static const int here = 0; // an address inside this module
#ifdef _WIN32
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&here), &module);
    wchar_t file[2048] = {};
    GetModuleFileNameW(module, file, 2047);
    const std::filesystem::path binary(file);
#else
    Dl_info info {};
    dladdr(&here, &info);
    const std::filesystem::path binary(info.dli_fname ? info.dli_fname : "");
#endif
    return binary.parent_path().parent_path() / "Resources";
}

} // namespace halfstar::kit
