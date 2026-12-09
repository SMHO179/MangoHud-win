#pragma once

#include <cstddef>
#include <windows.h>

namespace mh {

// Replaces one vtable slot in-place. Restores the original on destruction.
class VTableHook {
public:
    VTableHook() noexcept = default;
    ~VTableHook();

    bool install(void* object, std::size_t slot, void* detour) noexcept;
    void uninstall() noexcept;

    bool installed() const noexcept { return original_ != nullptr; }
    void* original() const noexcept { return original_; }

private:
    void** slot_address_ = nullptr;
    void* original_ = nullptr;
    DWORD old_protect_ = PAGE_READONLY;
};

// Patches the import address table of every loaded module for one function.
class IATHook {
public:
    IATHook() noexcept = default;
    ~IATHook();

    static void** findIatSlot(HMODULE module, const char* dll, const char* function) noexcept;
    bool installGlobal(const char* dll, const char* function, void* detour, void** original) noexcept;
    void uninstall() noexcept;

    // Re-applies every active global patch to a module loaded after attach.
    static void refreshAll(HMODULE module) noexcept;

private:
    struct Slot {
        void** address = nullptr;
        void* original = nullptr;
    };

    bool installOnModule(HMODULE module) noexcept;

    static constexpr std::size_t kMaxSlots = 128;
    Slot slots_[kMaxSlots]{};
    std::size_t count_ = 0;
    char dll_[32]{};
    char function_[64]{};
    void* detour_ = nullptr;
    void** original_ = nullptr;
    bool registered_ = false;
};

} // namespace mh
