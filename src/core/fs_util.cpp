#include "core/fs_util.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

std::string FsGetExePath() {
#ifdef _WIN32
    char module_fn[MAX_PATH] = {};
    if (::GetModuleFileNameA(nullptr, module_fn, MAX_PATH - 1) == 0) {
        return "";
    }
    return std::filesystem::path(module_fn).lexically_normal().string();
#else
    char module_fn[4096] = {};
    ssize_t len = ::readlink("/proc/self/exe", module_fn, sizeof(module_fn) - 1);
    if (len <= 0) {
        return "";
    }
    module_fn[len] = '\0';
    return std::filesystem::path(module_fn).lexically_normal().string();
#endif
}

std::string FsGetExeDirectory() {
    const std::string exe_path = FsGetExePath();
    if (exe_path.empty()) {
        return "";
    }
    return std::filesystem::path(exe_path).parent_path().string();
}
