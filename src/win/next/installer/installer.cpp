#include <windows.h>

#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <string>

#ifndef MH_VERSION
#define MH_VERSION L"0.1.0"
#endif

namespace {

const wchar_t* uninstall_key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MangoHud-win";
const wchar_t* config_name = L"mangohud.conf";
const wchar_t* example_name = L"mangohud.conf.example";
const wchar_t* dll_name = L"mangohud.dll";
const wchar_t* doc_name = L"README.md";

bool writeResource(WORD id, const std::wstring& path) {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), L"MH_FILE");
    if (!resource)
        return false;
    HGLOBAL loaded = LoadResource(nullptr, resource);
    void* data = loaded ? LockResource(loaded) : nullptr;
    const DWORD size = SizeofResource(nullptr, resource);
    if (!data || size == 0)
        return false;

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, data, size, &written, nullptr) && written == size;
    CloseHandle(file);
    return ok;
}

bool writeResourceIfMissing(WORD id, const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
        return true;
    return writeResource(id, path);
}

bool ensureDirectory(const std::wstring& path) {
    std::wstring current;
    std::size_t position = 0;
    if (path.size() >= 3 && path[1] == L':') {
        current = path.substr(0, 3);
        position = 3;
    }
    while (position <= path.size()) {
        std::size_t next = path.find(L'\\', position);
        if (next == std::wstring::npos)
            next = path.size();
        if (next > current.size()) {
            current = path.substr(0, next);
            if (!CreateDirectoryW(current.c_str(), nullptr)) {
                const DWORD error = GetLastError();
                if (error != ERROR_ALREADY_EXISTS)
                    return false;
            }
        }
        if (next == path.size())
            break;
        position = next + 1;
    }
    return true;
}

bool fileExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool removeFile(const std::wstring& path) {
    return !fileExists(path) || DeleteFileW(path.c_str()) != FALSE;
}

std::wstring join(const std::wstring& directory, const wchar_t* name) {
    return directory + L"\\" + name;
}

std::wstring defaultDirectory() {
    wchar_t buffer[MAX_PATH]{};
    DWORD length = ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\MangoHud-win", buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return L"";
    return buffer;
}

bool normalizeDirectory(std::wstring& directory) {
    wchar_t full[MAX_PATH]{};
    if (!GetFullPathNameW(directory.c_str(), MAX_PATH, full, nullptr))
        return false;
    directory = full;
    if (directory.size() < 4 || directory[1] != L':')
        return false;
    std::wstring lower = directory;
    for (wchar_t& c : lower)
        c = static_cast<wchar_t>(std::towlower(c));
    if (lower.find(L"\\windows\\system32") != std::wstring::npos ||
        lower.find(L"\\windows\\syswow64") != std::wstring::npos) {
        return false;
    }
    return true;
}

bool writeUninstallKey(const std::wstring& directory) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, uninstall_key, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const std::wstring uninstall = L"\"" + join(directory, L"mangohud-installer.exe") + L"\" /uninstall";
    const std::wstring icon = join(directory, dll_name);
    RegSetValueExW(key, L"DisplayName", 0, REG_SZ,
                   reinterpret_cast<const BYTE*>(L"MangoHud-win"),
                   static_cast<DWORD>((std::wcslen(L"MangoHud-win") + 1) * sizeof(wchar_t)));
    RegSetValueExW(key, L"DisplayVersion", 0, REG_SZ, reinterpret_cast<const BYTE*>(MH_VERSION),
                   static_cast<DWORD>((std::wcslen(MH_VERSION) + 1) * sizeof(wchar_t)));
    RegSetValueExW(key, L"Publisher", 0, REG_SZ,
                   reinterpret_cast<const BYTE*>(L"MangoHud-win contributors"),
                   static_cast<DWORD>((std::wcslen(L"MangoHud-win contributors") + 1) *
                                      sizeof(wchar_t)));
    RegSetValueExW(key, L"InstallLocation", 0, REG_SZ,
                   reinterpret_cast<const BYTE*>(directory.c_str()),
                   static_cast<DWORD>((directory.size() + 1) * sizeof(wchar_t)));
    RegSetValueExW(key, L"UninstallString", 0, REG_SZ,
                   reinterpret_cast<const BYTE*>(uninstall.c_str()),
                   static_cast<DWORD>((uninstall.size() + 1) * sizeof(wchar_t)));
    RegSetValueExW(key, L"DisplayIcon", 0, REG_SZ, reinterpret_cast<const BYTE*>(icon.c_str()),
                   static_cast<DWORD>((icon.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return true;
}

bool uninstall(std::wstring& directory) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, uninstall_key, 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        wchar_t buffer[MAX_PATH]{};
        DWORD size = sizeof(buffer);
        if (RegQueryValueExW(key, L"InstallLocation", nullptr, nullptr,
                             reinterpret_cast<BYTE*>(buffer), &size) == ERROR_SUCCESS) {
            directory = buffer;
        }
        RegCloseKey(key);
    }
    if (directory.empty())
        directory = defaultDirectory();
    normalizeDirectory(directory);

    bool ok = removeFile(join(directory, dll_name));
    ok = removeFile(join(directory, example_name)) && ok;
    ok = removeFile(join(directory, doc_name)) && ok;
    ok = removeFile(join(directory, L"mangohud-installer.exe")) && ok;
    // User configuration is deliberately preserved.
    RegDeleteTreeW(HKEY_CURRENT_USER, uninstall_key);
    return ok;
}

bool install(std::wstring directory) {
    if (!normalizeDirectory(directory))
        return false;
    if (!ensureDirectory(directory))
        return false;

    if (!writeResource(1, join(directory, dll_name)))
        return false;
    if (!writeResource(2, join(directory, example_name)))
        return false;
    if (!writeResource(3, join(directory, doc_name)))
        return false;
    if (!writeResourceIfMissing(2, join(directory, config_name))) {
        std::printf("Existing mangohud.conf preserved.\n");
    }

    wchar_t module_path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        const std::wstring destination = join(directory, L"mangohud-installer.exe");
        if (_wcsicmp(module_path, destination.c_str()) != 0)
            CopyFileW(module_path, destination.c_str(), FALSE);
    }
    return writeUninstallKey(directory);
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    bool silent = false;
    bool do_uninstall = false;
    std::wstring directory;

    for (int i = 1; i < argc; ++i) {
        const std::wstring argument = argv[i];
        if (argument == L"/S" || argument == L"/s")
            silent = true;
        else if (argument == L"/uninstall" || argument == L"/U" || argument == L"/u")
            do_uninstall = true;
        else if (argument.rfind(L"/dir=", 0) == 0)
            directory = argument.substr(5);
    }

    if (directory.empty())
        directory = defaultDirectory();

    const bool ok = do_uninstall ? uninstall(directory) : install(directory);
    if (!silent) {
        if (ok) {
            std::printf("MangoHud-win %ls %ls succeeded in %ls\n", MH_VERSION,
                        do_uninstall ? L"uninstall" : L"install",
                        static_cast<const wchar_t*>(directory.c_str()));
        } else {
            std::printf("MangoHud-win %ls failed. Check the target directory and permissions.\n",
                        MH_VERSION);
        }
    }
    return ok ? 0 : 1;
}
