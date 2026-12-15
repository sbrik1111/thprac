#pragma once
// Practice-tool files shared by the original EoSD and UFO modules
// (thprac_practice_tools.h) and the New Classic module (th06nc/runtime.cpp):
// %APPDATA%\thprac, the pause-menu options and per-section clear rates.
// Win32 and the standard library only.
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace THPrac::PracticeTools {

// %APPDATA%\thprac\<name>, creating the directory if needed.
inline std::wstring DataPath(const wchar_t* name)
{
    wchar_t appdata[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return {};
    std::wstring dir = std::wstring(appdata) + L"\\thprac";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\" + name;
}

// ---- Pause-menu options: "name value" lines in %APPDATA%\thprac\<file> ----
// Bool is bool, or std::atomic<bool> for options read on another thread.
template <class Bool = bool>
struct BoolOption {
    const char* name;
    Bool* value;
};
template <class Bool, size_t N>
void LoadOptions(const wchar_t* file, const BoolOption<Bool> (&options)[N])
{
    auto path = DataPath(file);
    FILE* f = nullptr;
    if (path.empty() || _wfopen_s(&f, path.c_str(), L"r") || !f)
        return;
    char name[64];
    int value;
    while (fscanf_s(f, "%63s %d", name, unsigned(sizeof(name)), &value) == 2)
        for (auto& o : options)
            if (!strcmp(name, o.name))
                *o.value = value != 0;
    fclose(f);
}
template <class Bool, size_t N>
void SaveOptions(const wchar_t* file, const BoolOption<Bool> (&options)[N])
{
    auto path = DataPath(file);
    FILE* f = nullptr;
    if (path.empty() || _wfopen_s(&f, path.c_str(), L"w") || !f)
        return;
    for (auto& o : options)
        fprintf(f, "%s %d\n", o.name, *o.value ? 1 : 0);
    fclose(f);
}

// ---- Per-section no-miss/no-bomb clear rate ----
// Session counts last for this game process; totals persist in %APPDATA%\thprac\<file>.
class ClearRates {
    struct Rate {
        uint32_t clears = 0, attempts = 0;
    };
    std::map<std::string, std::pair<Rate, Rate>> rates; // session, total
    bool loaded = false;
    std::string key;
    bool attemptCounted = false;
    std::atomic<uint32_t> shownRate[4] {};

    void Load()
    {
        loaded = true;
        auto path = DataPath(file);
        FILE* f = nullptr;
        if (path.empty() || _wfopen_s(&f, path.c_str(), L"r") || !f)
            return;
        char name[128];
        unsigned clears, attempts;
        while (fscanf_s(f, "%127s %u %u", name, unsigned(sizeof(name)), &clears, &attempts) == 3)
            rates[name].second = { clears, attempts };
        fclose(f);
    }
    void Save()
    {
        auto path = DataPath(file);
        if (path.empty())
            return;
        auto tmp = path + L".tmp";
        FILE* f = nullptr;
        if (_wfopen_s(&f, tmp.c_str(), L"w") || !f)
            return;
        for (auto& [name, rate] : rates)
            if (rate.second.attempts)
                fprintf(f, "%s %u %u\n", name.c_str(), rate.second.clears, rate.second.attempts);
        if (fclose(f) == 0)
            MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    void Show()
    {
        auto& rate = rates[key];
        shownRate[0] = rate.first.clears;
        shownRate[1] = rate.first.attempts;
        shownRate[2] = rate.second.clears;
        shownRate[3] = rate.second.attempts;
        shown = true;
    }

public:
    const wchar_t* file; // in %APPDATA%\thprac; set before the first Begin
    // The tracker shows the rate of the current section. The tracker may be
    // drawn on another thread: it reads only shown and Get.
    std::atomic<bool> shown = false;
    explicit ClearRates(const wchar_t* file = nullptr)
        : file(file)
    {
    }
    // A practice attempt of the section named key begins.
    void Begin(std::string name)
    {
        if (!loaded)
            Load();
        key = std::move(name);
        attemptCounted = false;
        Show();
    }
    // An attempt counts once; a clear counts for the attempt.
    void Count(bool clear)
    {
        if (!clear) {
            if (attemptCounted)
                return;
            attemptCounted = true;
        }
        auto& rate = rates[key];
        if (clear) {
            ++rate.first.clears;
            ++rate.second.clears;
        } else {
            ++rate.first.attempts;
            ++rate.second.attempts;
        }
        Save();
        Show();
    }
    // Session clears, session attempts, total clears, total attempts.
    bool Get(uint32_t rate[4]) const
    {
        if (!shown)
            return false;
        for (int i = 0; i < 4; ++i)
            rate[i] = shownRate[i];
        return true;
    }
};

inline bool ReadWholeFile(const char* path, std::vector<uint8_t>& out, size_t limit)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size {};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart <= int64_t(limit);
    DWORD got = 0;
    if (ok) {
        out.resize(size_t(size.QuadPart));
        ok = ReadFile(f, out.data(), DWORD(out.size()), &got, nullptr) && got == out.size();
    }
    CloseHandle(f);
    return ok;
}

}
