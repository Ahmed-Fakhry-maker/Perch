#pragma once
#include "windows_util.h"

namespace dayapp {
// A DLL from System32, loaded only when a feature needs it, so Perch starts on editions without it.
class SystemLibrary {
    HMODULE module_;
public:
    explicit SystemLibrary(const wchar_t* name) : module_(LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {}
    ~SystemLibrary() { if (module_) FreeLibrary(module_); }
    SystemLibrary(const SystemLibrary&) = delete;
    SystemLibrary& operator=(const SystemLibrary&) = delete;
    explicit operator bool() const { return module_ != nullptr; }
    template <class F> F get(const char* name) const { return module_ ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(module_, name))) : nullptr; }
};
}
