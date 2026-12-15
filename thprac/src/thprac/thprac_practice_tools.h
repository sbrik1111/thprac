#pragma once
// Practice tools shared by the original EoSD (thprac_th06_tools.inl) and UFO
// (thprac_th12_tools.inl) modules: the AutoMiss replay folder and its list on
// the replay screen, and the HUD notices; with thprac_practice_store.h, the
// options and clear-rate files. Each game keeps what touches its own memory.
#include "thprac_games.h"
#include "thprac_practice_store.h"
#include "thprac_utils.h"
#include <algorithm>
#include <string>
#include <vector>

namespace THPrac::PracticeTools {

// ---- AutoMiss: practice replays saved at each confirmed miss ----
// Kept outside the native slots in replay/thprac_automiss and listed from the replay menu.
constexpr char AUTOMISS_DIR[] = "replay/thprac_automiss";
constexpr size_t AUTOMISS_KEEP = 100;
struct AutoMissInfo {
    int stage, section, difficulty, shot, frame;
    char date[24];
};
struct AutoMissFile {
    std::string path, name; // name: the file name in AUTOMISS_DIR
    AutoMissInfo info;
};
// Reads a replay's stage, section, difficulty, shot and frame; false if it is unreadable.
using AutoMissReader = bool (*)(const char* path, AutoMissInfo& info);

// Newest first. Entries need a readable replay to be listed.
inline std::vector<AutoMissFile> ScanAutoMiss(AutoMissReader read)
{
    std::vector<std::pair<uint64_t, AutoMissFile>> found;
    WIN32_FIND_DATAA data {};
    HANDLE find = FindFirstFileA((std::string(AUTOMISS_DIR) + "/*.rpy").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            AutoMissFile file {};
            file.name = data.cFileName;
            file.path = std::string(AUTOMISS_DIR) + "/" + data.cFileName;
            if (!read(file.path.c_str(), file.info))
                continue;
            SYSTEMTIME utc, local;
            FileTimeToSystemTime(&data.ftLastWriteTime, &utc);
            SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local);
            sprintf_s(file.info.date, "%04d-%02d-%02d %02d:%02d:%02d", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute, local.wSecond);
            found.push_back({ uint64_t(data.ftLastWriteTime.dwHighDateTime) << 32 | data.ftLastWriteTime.dwLowDateTime, file });
        } while (FindNextFileA(find, &data));
        FindClose(find);
    }
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<AutoMissFile> files;
    for (auto& f : found)
        files.push_back(std::move(f.second));
    return files;
}

// The result of the last AutoMiss save, shown for 3 seconds.
inline ULONGLONG saveNoticeUntil = 0;
inline bool saveNoticeOk = false;

// Saves the attempt through write (the replay being recorded, written to
// path), with thprac's practice parameters, and keeps the newest AUTOMISS_KEEP.
inline void SaveAutoMiss(bool (*write)(const char* path), const std::string& param, AutoMissReader read)
{
    CreateDirectoryA("replay", nullptr);
    CreateDirectoryA(AUTOMISS_DIR, nullptr);
    SYSTEMTIME now;
    GetLocalTime(&now);
    char path[MAX_PATH];
    sprintf_s(path, "%s/AM_%04d%02d%02d_%02d%02d%02d_%03d.rpy", AUTOMISS_DIR, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    bool saved = write(path);
    if (saved) {
        ReplaySaveParam(mb_to_utf16(path, 932).c_str(), param);
        auto files = ScanAutoMiss(read);
        for (size_t i = AUTOMISS_KEEP; i < files.size(); ++i)
            DeleteFileA(files[i].path.c_str());
    }
    saveNoticeOk = saved;
    saveNoticeUntil = GetTickCount64() + 3000;
}

constexpr ImGuiWindowFlags PASSIVE = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
constexpr th_glossary_t DIFFICULTY_NAMES[] = { TH_TRACKER_EASY, TH_TRACKER_NORMAL, TH_TRACKER_HARD, TH_TRACKER_LUNATIC, TH_TRACKER_EXTRA };

// The AutoMiss list on the replay screen: Shift opens it; each row has a
// delete button to its right, and Z on it asks once more, then deletes.
class AutoMissList {
public:
    std::vector<AutoMissFile> files;
    bool open = false, hint = false;
    bool confirm = false;
    int selected = 0, column = 0;

    void Load(AutoMissReader read)
    {
        files = ScanAutoMiss(read);
        selected = std::clamp(selected, 0, std::max(0, int(files.size()) - 1));
    }
    void Close() { open = hint = false; }

    // Menu input this frame: held-with-repeat for up/down, presses for the rest.
    struct Keys {
        bool up, down, left, right, toggle, cancel, accept;
    };
    enum class Result { Native, Handled, Launched };
    // The replay screen is shown: open, move, launch or delete. Native: the
    // list is closed and the key belongs to the replay screen.
    template <class Launch>
    Result Input(const Keys& k, AutoMissReader read, Launch launch)
    {
        hint = !open;
        if (!open) {
            if (!k.toggle)
                return Result::Native;
            selected = 0;
            Load(read);
            open = true;
            hint = confirm = false;
            column = 0;
            return Result::Handled;
        }
        int count = int(files.size());
        if (count && k.up) {
            selected = (selected + count - 1) % count;
            confirm = false;
        }
        if (count && k.down) {
            selected = (selected + 1) % count;
            confirm = false;
        }
        if (count && k.right)
            column = 1;
        if (k.left || !count) {
            column = 0;
            confirm = false;
        }
        if (k.cancel || k.toggle) { // Cancel the confirmation, or close.
            if (confirm)
                confirm = false;
            else
                open = false;
            return Result::Handled;
        }
        if (count && k.accept) {
            if (!column) {
                if (launch(files[selected])) {
                    Close();
                    return Result::Launched;
                }
            } else if (!confirm)
                confirm = true;
            else {
                // Reload, so the list stays right if the file could not be deleted.
                DeleteFileA(files[selected].path.c_str());
                Load(read);
                confirm = false;
            }
        }
        return Result::Handled;
    }

    // typeSample: the widest difficulty-and-shot text, for the column width.
    void Draw(std::string (*sectionLabel)(const AutoMissInfo&), const char* (*shotName)(int shot), const char* typeSample) const
    {
        auto display = ImGui::GetIO().DisplaySize;
        if (!open) {
            if (hint) {
                ImGui::SetNextWindowPos({ display.x * 0.5f, display.y - 10.0f }, ImGuiCond_Always, { 0.5f, 1.0f });
                ImGui::SetNextWindowBgAlpha(0.75f);
                if (ImGui::Begin("##prac_automiss_hint", nullptr, PASSIVE | ImGuiWindowFlags_AlwaysAutoResize))
                    ImGui::TextUnformatted(S(TH06NC_AUTOMISS_HINT));
                ImGui::End();
            }
            return;
        }
        int deleteState = !column ? 0 : confirm ? 2 : 1;
        auto keys = S(deleteState == 2 ? TH06NC_AUTOMISS_DELETE_CONFIRM : deleteState == 1 ? TH06NC_AUTOMISS_DELETE_KEYS : TH06NC_AUTOMISS_KEYS);
        const float width = std::min(display.x - 20.0f, 620.0f);
        ImGui::SetNextWindowPos({ display.x * 0.5f, display.y * 0.5f }, ImGuiCond_Always, { 0.5f, 0.5f });
        ImGui::SetNextWindowSize({ width, 0.0f });
        ImGui::SetNextWindowBgAlpha(0.9f);
        ImGui::Begin("##prac_automiss", nullptr, PASSIVE);
        ImGui::TextUnformatted(S(TH06NC_AUTOMISS_TITLE));
        ImGui::SameLine(width - ImGui::CalcTextSize(keys).x - 16.0f);
        if (deleteState == 2)
            ImGui::TextColored({ 1, 0.4f, 0.4f, 1 }, "%s", keys);
        else
            ImGui::TextDisabled("%s", keys);
        ImGui::Separator();
        if (files.empty())
            ImGui::TextUnformatted(S(TH06NC_AUTOMISS_EMPTY));
        constexpr int ROWS = 12;
        int first = std::clamp(selected - ROWS / 2, 0, std::max(0, int(files.size()) - ROWS));
        auto deleteLabel = S(TH06NC_AUTOMISS_DELETE), sureLabel = S(TH06NC_AUTOMISS_DELETE_SURE);
        const auto& style = ImGui::GetStyle();
        float buttonWidth = std::max(ImGui::CalcTextSize(deleteLabel).x, ImGui::CalcTextSize(sureLabel).x) + style.FramePadding.x * 2;
        if (!files.empty() && ImGui::BeginTable("##prac_automiss_rows", 5)) {
            ImGui::TableSetupColumn("##date", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("0000-00-00 00:00:00").x);
            ImGui::TableSetupColumn("##stage", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize((std::string(S(TH_STAGE)) + " 0").c_str()).x);
            ImGui::TableSetupColumn("##section");
            ImGui::TableSetupColumn("##type", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize(typeSample).x + 8.0f);
            ImGui::TableSetupColumn("##delete", ImGuiTableColumnFlags_WidthFixed, buttonWidth);
            for (int i = first; i < std::min(int(files.size()), first + ROWS); ++i) {
                const auto& e = files[i].info;
                ImGui::TableNextRow();
                // While the delete button is selected, dim the row so the button stands out.
                if (i == selected)
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32({ 0.26f, 0.59f, 0.98f, deleteState ? 0.25f : 0.6f }));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(e.date);
                ImGui::TableNextColumn();
                ImGui::Text("%s %d", S(TH_STAGE), e.stage);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(sectionLabel(e).c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%s (%s)", S(DIFFICULTY_NAMES[e.stage == 7 ? 4 : std::clamp(e.difficulty, 0, 3)]), shotName(e.shot));
                ImGui::TableNextColumn();
                bool focused = i == selected && deleteState;
                ImVec4 color = focused ? ImVec4 { 0.85f, 0.2f, 0.2f, deleteState == 2 ? 1.0f : 0.8f } : ImVec4 { 0.4f, 0.4f, 0.4f, 0.35f };
                ImGui::PushStyleColor(ImGuiCol_Button, color);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, color);
                ImGui::PushStyleColor(ImGuiCol_Text, focused ? ImVec4 { 1, 1, 1, 1 } : style.Colors[ImGuiCol_TextDisabled]);
                ImGui::PushID(i);
                ImGui::Button(focused && deleteState == 2 ? sureLabel : deleteLabel, { buttonWidth, 0 });
                ImGui::PopID();
                ImGui::PopStyleColor(4);
            }
            ImGui::EndTable();
        }
        if (files.size() > size_t(ROWS))
            ImGui::TextDisabled("%d / %d", selected + 1, int(files.size()));
        ImGui::End();
    }
};

// ---- Replay speed keys while playing live from a replay ----
// OpenInputLagPatch slows a replay down on the focus button (Shift) and speeds
// it up on Skip (Ctrl, and the shot button in EoSD) for as long as the replay
// flag is set, which it stays while playing live from a replay. Meanwhile its
// replay speed keys move to S (slow) and Q (fast). Its per-game "replay speed
// key" function reads the game's input; while moved, the address it reads is
// pointed at a word thprac fills from S and Q instead (4 bytes of
// OpenInputLagPatch's code, changed back afterwards). If that function is not
// the known code, the keys stay where they are and OpenInputLagPatch's API is
// used instead: Shift and Ctrl are set to the current speed, and S and Q set
// the game speed to the replay slow and fast rates while held.
// (vpatch gets the same keys by a patch of its own; see thprac_th06.cpp.)
class OilpReplayKeys {
public:
    struct Site {
        const uint8_t* code; // the function's code, with the original input address
        size_t size;
        size_t address;      // offset of the 4-byte input address in it
        bool call;           // the address is a function returning the input word
        uint32_t slowBit, fastBit;
    };
    // EoSD 1.02h: mov eax, 0x41d820 (input poll); call eax; test al, 4 (focus) /
    // and eax, 0x101 (shot, skip).
    static constexpr uint8_t Th06Code[] = {
        0x83, 0x3d, 0xa4, 0x6e, 0x6c, 0x00, 0x02, 0x75, 0x29, 0x83, 0x3d, 0xbc, 0xbc, 0x69, 0x00, 0x00,
        0x74, 0x20, 0xb8, 0x20, 0xd8, 0x41, 0x00, 0xff, 0xd0, 0x0f, 0xb7, 0xc0, 0xa8, 0x04, 0x74, 0x06,
        0xb8, 0x02, 0x00, 0x00, 0x00, 0xc3, 0x25, 0x01, 0x01, 0x00, 0x00, 0xf7, 0xd8, 0x1b, 0xc0, 0xf7,
        0xd8, 0xc3, 0x33, 0xc0, 0xc3,
    };
    static constexpr Site Th06 { Th06Code, sizeof(Th06Code), 0x13, true, 0x4, 0x100 };
    // UFO 1.00b: mov eax, [0x4d48b8] (input); test al, 8 (focus) / and eax, 0x201
    // (shot, skip).
    static constexpr uint8_t Th12Code[] = {
        0xa1, 0xc8, 0x22, 0x4c, 0x00, 0x85, 0xc0, 0x74, 0x21, 0x83, 0x78, 0x10, 0x01, 0x75, 0x1b, 0xa1,
        0xb8, 0x48, 0x4d, 0x00, 0xa8, 0x08, 0x74, 0x06, 0xb8, 0x02, 0x00, 0x00, 0x00, 0xc3, 0x25, 0x01,
        0x02, 0x00, 0x00, 0xf7, 0xd8, 0x1b, 0xc0, 0xf7, 0xd8, 0xc3, 0x33, 0xc0, 0xc3,
    };
    static constexpr Site Th12 { Th12Code, sizeof(Th12Code), 0x10, false, 0x8, 0x200 };

    explicit OilpReplayKeys(const Site& site)
        : site(site)
    {
    }

    // Once per rendered frame: want is whether the keys are moved now.
    void Update(bool want)
    {
        if (!want && !patched && !moved)
            return;
        if (!Load())
            return;
        if (want) {
            keys = (Gui::KeyboardInputGetRaw('S') ? site.slowBit : 0) | (Gui::KeyboardInputGetRaw('Q') ? site.fastBit : 0);
            if (patched || Patch(true)) {
                patched = true;
                return;
            }
        } else if (patched) {
            Patch(false);
            patched = false;
        }
        UpdateApi(want);
    }

private:
    using SetFn = bool(__stdcall*)(int);
    using GetFn = int(__stdcall*)();
    const Site& site;
    HMODULE oilp = nullptr;
    SetFn setSkip = nullptr, setSlow = nullptr, setGame = nullptr;
    GetFn getSkip = nullptr, getSlow = nullptr, getGame = nullptr;
    uint8_t* found = nullptr; // the input address in OpenInputLagPatch's code
    bool searched = false, patched = false;
    // API fallback.
    bool moved = false;
    int skip = 0, slow = 0;    // configured replay rates, restored afterwards
    int pressed = 0, game = 0; // S (1) or Q (2) held: the game speed it replaced
    int neutral = -1;          // rate Shift and Ctrl are set to now

    static inline uint32_t keys = 0;
    static uint32_t __cdecl Keys() { return keys; }

    bool Load()
    {
        if (!oilp) {
            oilp = GetModuleHandleW(L"openinputlagpatch.dll");
            if (!oilp)
                return false;
            setSkip = (SetFn)(void*)GetProcAddress(oilp, "oilp_set_replay_skip_fps");
            setSlow = (SetFn)(void*)GetProcAddress(oilp, "oilp_set_replay_slow_fps");
            setGame = (SetFn)(void*)GetProcAddress(oilp, "oilp_set_game_fps");
            getSkip = (GetFn)(void*)GetProcAddress(oilp, "oilp_get_replay_skip_fps");
            getSlow = (GetFn)(void*)GetProcAddress(oilp, "oilp_get_replay_slow_fps");
            getGame = (GetFn)(void*)GetProcAddress(oilp, "oilp_get_game_fps");
        }
        return true;
    }
    // Finds the function in OpenInputLagPatch's executable sections, once.
    uint8_t* Find()
    {
        if (searched)
            return found;
        searched = true;
        __try {
            auto base = (uint8_t*)oilp;
            auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
            auto sec = IMAGE_FIRST_SECTION(nt);
            uint8_t* hit = nullptr;
            int hits = 0;
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
                if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec->Misc.VirtualSize < site.size)
                    continue;
                auto code = base + sec->VirtualAddress;
                for (size_t at = 0; at + site.size <= sec->Misc.VirtualSize; at++)
                    if (code[at] == site.code[0] && !memcmp(code + at, site.code, site.size))
                        hit = code + at, hits++;
            }
            if (hits == 1)
                found = hit + site.address;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            found = nullptr;
        }
        return found;
    }
    bool Patch(bool on)
    {
        auto at = Find();
        if (!at)
            return false;
        uint32_t original;
        memcpy(&original, site.code + site.address, 4);
        uint32_t value = on ? (site.call ? (uint32_t)(uintptr_t)&Keys : (uint32_t)(uintptr_t)&keys) : original;
        DWORD protect;
        if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &protect))
            return false;
        memcpy(at, &value, 4);
        VirtualProtect(at, 4, protect, &protect);
        FlushInstructionCache(GetCurrentProcess(), at, 4);
        return true;
    }
    void UpdateApi(bool want)
    {
        if ((!want && !moved) || !(setSkip && setSlow && getSkip && getSlow))
            return;
        bool speed = setGame && getGame;
        if (want && !moved) {
            skip = getSkip();
            slow = getSlow();
            pressed = 0;
            neutral = -1;
            moved = true;
        }
        int key = !want || !speed ? 0 : Gui::KeyboardInputGetRaw('S') ? 1 : Gui::KeyboardInputGetRaw('Q') ? 2 : 0;
        if (key != pressed) {
            if (pressed)
                setGame(game);
            if (key) {
                game = getGame();
                setGame(key == 1 ? slow : skip);
            }
            pressed = key;
        }
        if (!want) {
            setSkip(skip);
            setSlow(slow);
            moved = false;
            return;
        }
        // Shift and Ctrl keep the current speed, also after a change in the
        // game speed option.
        int now = speed ? getGame() : 60;
        if (now != neutral) {
            setSkip(now);
            setSlow(now);
            neutral = now;
        }
    }
};

// ---- HUD notices ----
// What the in-game notices show this frame.
struct NoticeState {
    bool scanning;  // searching the replay for the next miss: cover the screen
    bool reversing, atOldest; // rewinding a replay
    bool takenOver;
    ULONGLONG noMissUntil;
};
// notice: the bottom left of the notice above the tracker; saved: the bottom
// right of the AutoMiss save result.
inline void DrawNotices(const NoticeState& s, ImVec2 notice, ImVec2 saved)
{
    auto& io = ImGui::GetIO();
    if (s.scanning) {
        ImGui::SetNextWindowPos({ 0, 0 });
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::SetNextWindowBgAlpha(1.0f);
        ImGui::Begin("##prac_scan_cover", nullptr, PASSIVE);
        ImGui::End();
    }
    auto show = [&](const char* id, ImVec4 color, const char* text) {
        ImGui::SetNextWindowPos(notice, ImGuiCond_Always, { 0.0f, 1.0f });
        ImGui::SetNextWindowBgAlpha(0.75f);
        if (ImGui::Begin(id, nullptr, PASSIVE | ImGuiWindowFlags_AlwaysAutoResize))
            ImGui::TextColored(color, "%s", text);
        ImGui::End();
    };
    if (s.reversing)
        show("##prac_rewind", { 1, 1, 0, 1 }, S(s.atOldest ? TH06NC_REPLAY_REWIND_START : TH06NC_REPLAY_REWINDING));
    else if (s.takenOver)
        show("##prac_takeover", { 0, 1, 0, 1 }, S(TH06NC_TAKEOVER_ACTIVE));
    else if (GetTickCount64() < s.noMissUntil)
        show("##prac_no_next_miss", { 1, 1, 0, 1 }, S(TH06NC_NO_NEXT_MISS));
    if (GetTickCount64() < saveNoticeUntil) {
        ImGui::SetNextWindowPos(saved, ImGuiCond_Always, { 1.0f, 1.0f });
        ImGui::SetNextWindowBgAlpha(0.75f);
        if (ImGui::Begin("##prac_replay_saved", nullptr, PASSIVE | ImGuiWindowFlags_AlwaysAutoResize)) {
            if (saveNoticeOk)
                ImGui::TextColored({ 0, 1, 0, 1 }, "%s (AutoMiss)", S(TH06NC_AUTO_SAVED));
            else
                ImGui::TextColored({ 1, 0.4f, 0.4f, 1 }, "%s", S(TH06NC_AUTO_SAVE_FAILED));
        }
        ImGui::End();
    }
}

}
