#include "mh_hook.h"

#include <cstring>
#include <tlhelp32.h>

namespace mh {

VTableHook::~VTableHook() {
    uninstall();
}

bool VTableHook::install(void* object, std::size_t slot, void* detour) noexcept {
    if (!object || !detour || original_)
        return false;

    void** vtable = *reinterpret_cast<void***>(object);
    if (!vtable)
        return false;

    void** address = &vtable[slot];
    DWORD old_protect = 0;
    if (!VirtualProtect(address, sizeof(void*), PAGE_READWRITE, &old_protect))
        return false;

    void* original = *address;
    *address = detour;

    DWORD ignored = 0;
    VirtualProtect(address, sizeof(void*), old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), address, sizeof(void*));

    slot_address_ = address;
    original_ = original;
    old_protect_ = old_protect;
    return true;
}

void VTableHook::uninstall() noexcept {
    if (!original_ || !slot_address_)
        return;
    DWORD ignored = 0;
    VirtualProtect(slot_address_, sizeof(void*), PAGE_READWRITE, &ignored);
    *slot_address_ = original_;
    VirtualProtect(slot_address_, sizeof(void*), old_protect_, &ignored);
    slot_address_ = nullptr;
    original_ = nullptr;
}

IATHook::~IATHook() {
    uninstall();
}

void** IATHook::findIatSlot(HMODULE module, const char* dll, const char* function) noexcept {
    if (!module || !dll || !function)
        return nullptr;

    BYTE* base = reinterpret_cast<BYTE*>(module);
    IMAGE_DOS_HEADER* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return nullptr;

    IMAGE_NT_HEADERS* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return nullptr;

    const IMAGE_DATA_DIRECTORY& directory =
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (directory.VirtualAddress == 0 || directory.Size == 0)
        return nullptr;

    IMAGE_IMPORT_DESCRIPTOR* descriptor =
        reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
    for (; descriptor->Name != 0 && descriptor->FirstThunk != 0; ++descriptor) {
        const char* name = reinterpret_cast<const char*>(base + descriptor->Name);
        if (_stricmp(name, dll) != 0)
            continue;

        const DWORD thunk_rva = descriptor->OriginalFirstThunk ? descriptor->OriginalFirstThunk
                                                               : descriptor->FirstThunk;
        IMAGE_THUNK_DATA* thunks = reinterpret_cast<IMAGE_THUNK_DATA*>(base + thunk_rva);
        IMAGE_THUNK_DATA* iat = reinterpret_cast<IMAGE_THUNK_DATA*>(base + descriptor->FirstThunk);
        for (; thunks->u1.AddressOfData != 0; ++thunks, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL(thunks->u1.Ordinal))
                continue;
            IMAGE_IMPORT_BY_NAME* by_name =
                reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + thunks->u1.AddressOfData);
            if (_stricmp(by_name->Name, function) == 0)
                return reinterpret_cast<void**>(&iat->u1.Function);
        }
    }
    return nullptr;
}

namespace {

constexpr std::size_t kMaxRegisteredHooks = 16;
IATHook* registered_hooks[kMaxRegisteredHooks]{};
std::size_t registered_count = 0;

void registerHook(IATHook* hook) noexcept {
    if (!hook || registered_count >= kMaxRegisteredHooks)
        return;
    for (std::size_t i = 0; i < registered_count; ++i) {
        if (registered_hooks[i] == hook)
            return;
    }
    registered_hooks[registered_count++] = hook;
}

IATHook load_hooks[4];
void* load_originals[4]{};
bool load_hooks_installed = false;
bool inside_load_hook = false;

HMODULE loadModule(HMODULE result) noexcept {
    if (result && !inside_load_hook) {
        inside_load_hook = true;
        IATHook::refreshAll(result);
        inside_load_hook = false;
    }
    return result;
}

HMODULE WINAPI hkLoadLibraryA(LPCSTR name) noexcept {
    const auto original = reinterpret_cast<HMODULE(WINAPI*)(LPCSTR)>(load_originals[0]);
    return original ? loadModule(original(name)) : nullptr;
}

HMODULE WINAPI hkLoadLibraryW(LPCWSTR name) noexcept {
    const auto original = reinterpret_cast<HMODULE(WINAPI*)(LPCWSTR)>(load_originals[1]);
    return original ? loadModule(original(name)) : nullptr;
}

HMODULE WINAPI hkLoadLibraryExA(LPCSTR name, HANDLE file, DWORD flags) noexcept {
    const auto original =
        reinterpret_cast<HMODULE(WINAPI*)(LPCSTR, HANDLE, DWORD)>(load_originals[2]);
    return original ? loadModule(original(name, file, flags)) : nullptr;
}

HMODULE WINAPI hkLoadLibraryExW(LPCWSTR name, HANDLE file, DWORD flags) noexcept {
    const auto original =
        reinterpret_cast<HMODULE(WINAPI*)(LPCWSTR, HANDLE, DWORD)>(load_originals[3]);
    return original ? loadModule(original(name, file, flags)) : nullptr;
}

void ensureLoadHooks() noexcept {
    if (load_hooks_installed)
        return;
    load_hooks_installed = true; // Set first to avoid recursion.
    load_hooks[0].installGlobal("kernel32.dll", "LoadLibraryA",
                                reinterpret_cast<void*>(&hkLoadLibraryA), &load_originals[0]);
    load_hooks[1].installGlobal("kernel32.dll", "LoadLibraryW",
                                reinterpret_cast<void*>(&hkLoadLibraryW), &load_originals[1]);
    load_hooks[2].installGlobal("kernel32.dll", "LoadLibraryExA",
                                reinterpret_cast<void*>(&hkLoadLibraryExA), &load_originals[2]);
    load_hooks[3].installGlobal("kernel32.dll", "LoadLibraryExW",
                                reinterpret_cast<void*>(&hkLoadLibraryExW), &load_originals[3]);

    HMODULE kernel = GetModuleHandleA("kernel32.dll");
    if (!load_originals[0] && kernel)
        load_originals[0] = reinterpret_cast<void*>(GetProcAddress(kernel, "LoadLibraryA"));
    if (!load_originals[1] && kernel)
        load_originals[1] = reinterpret_cast<void*>(GetProcAddress(kernel, "LoadLibraryW"));
    if (!load_originals[2] && kernel)
        load_originals[2] = reinterpret_cast<void*>(GetProcAddress(kernel, "LoadLibraryExA"));
    if (!load_originals[3] && kernel)
        load_originals[3] = reinterpret_cast<void*>(GetProcAddress(kernel, "LoadLibraryExW"));
}

} // namespace

bool IATHook::installOnModule(HMODULE module) noexcept {
    if (count_ >= kMaxSlots)
        return false;
    void** slot = findIatSlot(module, dll_, function_);
    if (!slot)
        return false;
    for (std::size_t i = 0; i < count_; ++i) {
        if (slots_[i].address == slot)
            return false;
    }

    DWORD old_protect = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old_protect))
        return false;
    void* saved = *slot;
    *slot = detour_;
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), old_protect, &ignored);

    slots_[count_++] = Slot{slot, saved};
    if (original_ && !*original_)
        *original_ = saved;
    return true;
}

void IATHook::refreshAll(HMODULE module) noexcept {
    for (std::size_t i = 0; i < registered_count; ++i) {
        if (registered_hooks[i]->registered_)
            registered_hooks[i]->installOnModule(module);
    }
}

bool IATHook::installGlobal(const char* dll, const char* function, void* detour,
                            void** original) noexcept {
    if (count_ != 0 || !dll || !function || !detour)
        return false;
    ensureLoadHooks();

    std::strncpy(dll_, dll, sizeof(dll_) - 1);
    std::strncpy(function_, function, sizeof(function_) - 1);
    detour_ = detour;
    original_ = original;
    registerHook(this);
    registered_ = true;

    HANDLE snapshot = CreateToolhelp32Snapshot(
        TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;

    MODULEENTRY32 module{};
    module.dwSize = sizeof(module);
    for (BOOL more = Module32First(snapshot, &module); more; more = Module32Next(snapshot, &module)) {
        installOnModule(reinterpret_cast<HMODULE>(module.modBaseAddr));
    }
    CloseHandle(snapshot);
    return count_ != 0;
}

void IATHook::uninstall() noexcept {
    for (std::size_t i = 0; i < count_; ++i) {
        // A patched module may have been unloaded; never write to stale memory.
        MEMORY_BASIC_INFORMATION information{};
        if (VirtualQuery(slots_[i].address, &information, sizeof(information)) == 0 ||
            information.State != MEM_COMMIT) {
            slots_[i] = Slot{};
            continue;
        }
        DWORD ignored = 0;
        VirtualProtect(slots_[i].address, sizeof(void*), PAGE_READWRITE, &ignored);
        *slots_[i].address = slots_[i].original;
        VirtualProtect(slots_[i].address, sizeof(void*), PAGE_READONLY, &ignored);
        slots_[i] = Slot{};
    }
    count_ = 0;
    registered_ = false;
    original_ = nullptr;
    detour_ = nullptr;
}

} // namespace mh
