#include "DeepseekUsageFetcher.h"
#include "DeepseekUsageVersion.h"

#include "PluginInterface.h"

#include <Windows.h>

#include <array>
#include <chrono>
#include <cwchar>
#include <mutex>
#include <string>
#include <thread>

namespace {

constexpr int kEditApiKey = 1001;
constexpr int kEditUsageToken = 1002;
constexpr int kEditRefresh = 1003;
constexpr int kButtonOk = IDOK;
constexpr int kButtonCancel = IDCANCEL;

struct OptionsDialogState {
    DeepseekConfig config;
    bool done = false;
    bool changed = false;
};

std::wstring GetWindowTextString(HWND hwnd) {
    const int length = GetWindowTextLengthW(hwnd);
    std::wstring text(static_cast<size_t>(length + 1), L'\0');
    if (length > 0) {
        GetWindowTextW(hwnd, text.data(), static_cast<int>(text.size()));
    }
    text.resize(static_cast<size_t>(length));
    return text;
}

void AddLabel(HWND parent, const wchar_t* text, int x, int y, int w, int h) {
    CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, h, parent, nullptr, nullptr, nullptr);
}

HWND AddEdit(HWND parent, int id, const std::wstring& text, int x, int y, int w, int h, DWORD extraStyle = 0) {
    return CreateWindowExW(
        WS_EX_CLIENTEDGE,
        L"EDIT",
        text.c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | extraStyle,
        x,
        y,
        w,
        h,
        parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        nullptr,
        nullptr);
}

void SetDialogFont(HWND hwnd, HFONT font) {
    if (font == nullptr) {
        return;
    }
    EnumChildWindows(hwnd, [](HWND child, LPARAM lparam) -> BOOL {
        SendMessageW(child, WM_SETFONT, lparam, TRUE);
        return TRUE;
    }, reinterpret_cast<LPARAM>(font));
}

void SaveOptionsFromWindow(HWND hwnd, OptionsDialogState* state) {
    DeepseekConfig next = state->config;
    next.apiKey = GetWindowTextString(GetDlgItem(hwnd, kEditApiKey));
    next.usageToken = GetWindowTextString(GetDlgItem(hwnd, kEditUsageToken));
    next.refreshIntervalSeconds = NormalizeRefreshIntervalSeconds(
        static_cast<int>(GetDlgItemInt(hwnd, kEditRefresh, nullptr, FALSE)));

    std::wstring error;
    if (!SaveDeepseekConfig(next, &error)) {
        MessageBoxW(hwnd, error.empty() ? L"\u4fdd\u5b58\u914d\u7f6e\u5931\u8d25" : error.c_str(), L"Deepseek Usage", MB_ICONERROR | MB_OK);
        return;
    }

    state->config = next;
    state->changed = true;
    state->done = true;
    DestroyWindow(hwnd);
}

LRESULT CALLBACK OptionsWndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* state = reinterpret_cast<OptionsDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (message) {
        case WM_CREATE: {
            auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
            state = reinterpret_cast<OptionsDialogState*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));

            AddLabel(hwnd, L"API Key:", 16, 18, 90, 20);
            AddEdit(hwnd, kEditApiKey, state->config.apiKey, 112, 14, 360, 24, ES_PASSWORD);
            AddLabel(hwnd, L"Usage Token:", 16, 50, 90, 20);
            AddEdit(hwnd, kEditUsageToken, state->config.usageToken, 112, 46, 360, 24, ES_PASSWORD);
            AddLabel(hwnd, L"\u5237\u65b0\u95f4\u9694(\u79d2):", 16, 82, 90, 20);
            AddEdit(hwnd, kEditRefresh, std::to_wstring(state->config.refreshIntervalSeconds), 112, 78, 90, 24, ES_NUMBER);
            CreateWindowExW(0, L"BUTTON", L"\u786e\u5b9a", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                304, 124, 78, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kButtonOk)), nullptr, nullptr);
            CreateWindowExW(0, L"BUTTON", L"\u53d6\u6d88", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                394, 124, 78, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kButtonCancel)), nullptr, nullptr);

            SetDialogFont(hwnd, reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT)));
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wparam) == kButtonOk && state != nullptr) {
                SaveOptionsFromWindow(hwnd, state);
                return 0;
            }
            if (LOWORD(wparam) == kButtonCancel && state != nullptr) {
                state->done = true;
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            if (state != nullptr) {
                state->done = true;
            }
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (state != nullptr) {
                state->done = true;
            }
            return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

bool ShowOptionsWindow(HWND parent, DeepseekConfig* config) {
    constexpr const wchar_t* className = L"DeepseekUsageOptionsWindow";
    WNDCLASSW wc{};
    wc.lpfnWndProc = OptionsWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = className;
    RegisterClassW(&wc);

    OptionsDialogState state;
    state.config = *config;

    if (parent != nullptr) {
        EnableWindow(parent, FALSE);
    }
    HWND hwnd = CreateWindowExW(
        WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE,
        className,
        L"Deepseek Usage \u8bbe\u7f6e",
        WS_CAPTION | WS_SYSMENU | WS_POPUP,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        506,
        205,
        parent,
        nullptr,
        GetModuleHandleW(nullptr),
        &state);
    if (hwnd == nullptr) {
        if (parent != nullptr) {
            EnableWindow(parent, TRUE);
        }
        return false;
    }

    RECT rc{};
    GetWindowRect(hwnd, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    SetWindowPos(hwnd, nullptr, work.left + ((work.right - work.left) - width) / 2,
        work.top + ((work.bottom - work.top) - height) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg{};
    while (!state.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (parent != nullptr) {
        EnableWindow(parent, TRUE);
        SetActiveWindow(parent);
    }
    if (state.changed) {
        *config = state.config;
    }
    return state.changed;
}

enum class Metric {
    TodayCost,
    MonthCost,
    FlashCost,
    ProCost,
    Balance,
};

class DeepseekUsageItem final : public IPluginItem {
public:
    DeepseekUsageItem(Metric metric, const wchar_t* name, const wchar_t* id, const wchar_t* label, const wchar_t* sample)
        : metric_(metric), name_(name), id_(id), label_(label), sample_(sample) {}

    const wchar_t* GetItemName() const override { return name_; }
    const wchar_t* GetItemId() const override { return id_; }
    const wchar_t* GetItemLableText() const override { return label_; }
    const wchar_t* GetItemValueText() const override { return valueText_.c_str(); }
    const wchar_t* GetItemValueSampleText() const override { return sample_; }

    void SetSnapshot(const DeepseekSnapshot& snapshot) {
        valueText_ = L"--";
        switch (metric_) {
            case Metric::TodayCost:
                if (snapshot.usage.success) {
                    const std::wstring today = CurrentLocalDateKey();
                    double cost = 0.0;
                    for (const DeepseekUsageDay& day : snapshot.usage.days) {
                        if (day.date == today) {
                            cost = day.totalCost;
                            break;
                        }
                    }
                    valueText_ = FormatMoney(cost);
                }
                break;
            case Metric::MonthCost:
                if (snapshot.usage.success) {
                    valueText_ = FormatMoney(snapshot.usage.monthCost);
                }
                break;
            case Metric::FlashCost:
                SetModelCost(snapshot.usage, L"flash");
                break;
            case Metric::ProCost:
                SetModelCost(snapshot.usage, L"pro");
                break;
            case Metric::Balance:
                if (snapshot.balance.success) {
                    valueText_ = FormatMoney(snapshot.balance.totalBalance, snapshot.balance.currency);
                }
                break;
        }
    }

private:
    void SetModelCost(const DeepseekUsage& usage, const wchar_t* key) {
        if (!usage.success) {
            return;
        }
        for (const DeepseekUsageModel& model : usage.models) {
            if (model.key == key) {
                valueText_ = FormatMoney(model.cost);
                return;
            }
        }
    }

    Metric metric_;
    const wchar_t* name_;
    const wchar_t* id_;
    const wchar_t* label_;
    const wchar_t* sample_;
    std::wstring valueText_ = L"--";
};

class DeepseekUsagePlugin final : public ITMPlugin {
public:
    static DeepseekUsagePlugin& Instance() {
        static DeepseekUsagePlugin plugin;
        return plugin;
    }

    IPluginItem* GetItem(int index) override {
        if (index < 0 || index >= static_cast<int>(items_.size())) {
            return nullptr;
        }
        return items_[static_cast<size_t>(index)];
    }

    void DataRequired() override {
        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (fetchInProgress_) {
                return;
            }
            if (lastFetch_.time_since_epoch().count() != 0 && now - lastFetch_ < std::chrono::seconds(refreshIntervalSeconds_)) {
                return;
            }
            fetchInProgress_ = true;
            lastFetch_ = now;
        }

        std::thread([this]() {
            DeepseekSnapshot snapshot = fetcher_.Fetch();
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_ = std::move(snapshot);
            for (DeepseekUsageItem* item : items_) {
                item->SetSnapshot(snapshot_);
            }
            tooltip_ = BuildDeepseekTooltip(snapshot_);
            fetchInProgress_ = false;
        }).detach();
    }

    OptionReturn ShowOptionsDialog(void* hParent) override {
        DeepseekConfig config = LoadDeepseekConfig();
        const bool changed = ShowOptionsWindow(reinterpret_cast<HWND>(hParent), &config);
        if (changed) {
            std::lock_guard<std::mutex> lock(mutex_);
            refreshIntervalSeconds_ = config.refreshIntervalSeconds;
            lastFetch_ = {};
            tooltip_ = L"DeepSeek Usage: waiting for data";
            return OR_OPTION_CHANGED;
        }
        return OR_OPTION_UNCHANGED;
    }

    const wchar_t* GetInfo(PluginInfoIndex index) override {
        switch (index) {
            case TMI_NAME:
                return L"Deepseek Usage";
            case TMI_DESCRIPTION:
                return L"Shows DeepSeek daily, monthly, Flash, Pro usage cost and account balance.";
            case TMI_AUTHOR:
                return L"Codex";
            case TMI_COPYRIGHT:
                return L"MIT";
            case TMI_VERSION:
                return DEEPSEEK_USAGE_VERSION_WIDE;
            case TMI_URL:
                return L"https://api-docs.deepseek.com/api/get-user-balance/";
            default:
                return L"";
        }
    }

    const wchar_t* GetTooltipInfo() override {
        std::lock_guard<std::mutex> lock(mutex_);
        return tooltip_.c_str();
    }

private:
    DeepseekUsagePlugin() = default;

    DeepseekUsageFetcher fetcher_;
    DeepseekUsageItem todayItem_{Metric::TodayCost, L"DeepSeek Daily Cost", L"DeepseekUsageDailyCost", L"\u65e5\u6d88\u8017: ", L"\u00a5888.88"};
    DeepseekUsageItem monthItem_{Metric::MonthCost, L"DeepSeek Monthly Cost", L"DeepseekUsageMonthlyCost", L"\u6708\u6d88\u8017: ", L"\u00a58888.88"};
    DeepseekUsageItem flashItem_{Metric::FlashCost, L"DeepSeek Flash Cost", L"DeepseekUsageFlashCost", L"Flash: ", L"\u00a5888.88"};
    DeepseekUsageItem proItem_{Metric::ProCost, L"DeepSeek Pro Cost", L"DeepseekUsageProCost", L"Pro: ", L"\u00a5888.88"};
    DeepseekUsageItem balanceItem_{Metric::Balance, L"DeepSeek Balance", L"DeepseekUsageBalance", L"\u4f59\u989d: ", L"\u00a58888.88"};
    std::array<DeepseekUsageItem*, 5> items_{&todayItem_, &monthItem_, &flashItem_, &proItem_, &balanceItem_};
    mutable std::mutex mutex_;
    DeepseekSnapshot snapshot_;
    std::wstring tooltip_ = L"DeepSeek Usage: waiting for data";
    bool fetchInProgress_ = false;
    std::chrono::steady_clock::time_point lastFetch_{};
    int refreshIntervalSeconds_ = LoadDeepseekConfig().refreshIntervalSeconds;
};

}  // namespace

extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance() {
    return &DeepseekUsagePlugin::Instance();
}
