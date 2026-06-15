#include "DeepseekUsageConfig.h"

#include <Windows.h>

#include <algorithm>
#include <optional>
#include <string>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {

std::wstring JoinPath(const std::wstring& base, const std::wstring& child) {
    std::wstring result = base;
    if (!result.empty() && result.back() != L'\\' && result.back() != L'/') {
        result.push_back(L'\\');
    }
    result += child;
    return result;
}

std::optional<std::wstring> ReadEnv(const wchar_t* name) {
    const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
    if (size == 0) {
        return std::nullopt;
    }

    std::wstring value(size - 1, L'\0');
    GetEnvironmentVariableW(name, value.data(), size);
    return value;
}

std::wstring Trim(std::wstring value) {
    const auto first = std::find_if_not(value.begin(), value.end(), iswspace);
    const auto last = std::find_if_not(value.rbegin(), value.rend(), iswspace).base();
    if (first >= last) {
        return {};
    }
    return std::wstring(first, last);
}

void SetIfKeyMatches(const std::wstring& line, const wchar_t* key, std::wstring* target) {
    const std::wstring prefix = std::wstring(key) + L"=";
    if (line.rfind(prefix, 0) == 0) {
        *target = Trim(line.substr(prefix.size()));
    }
}

void SetIntIfKeyMatches(const std::wstring& line, const wchar_t* key, int* target) {
    std::wstring value;
    SetIfKeyMatches(line, key, &value);
    if (!value.empty()) {
        try {
            *target = std::stoi(value);
        } catch (...) {
        }
    }
}

std::wstring Utf8ToWideLocal(const std::string& input) {
    if (input.empty()) {
        return {};
    }

    const int size = MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
    if (size <= 0) {
        return {};
    }

    std::wstring output(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), output.data(), size);
    return output;
}

std::string WideToUtf8(const std::wstring& input) {
    if (input.empty()) {
        return {};
    }

    const int size = WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return {};
    }

    std::string output(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), output.data(), size, nullptr, nullptr);
    return output;
}

std::optional<std::string> LoadFileUtf8(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        return std::nullopt;
    }

    std::string contents(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    const BOOL ok = contents.empty() || ReadFile(file, contents.data(), static_cast<DWORD>(contents.size()), &read, nullptr);
    CloseHandle(file);
    if (!ok || read != contents.size()) {
        return std::nullopt;
    }
    return contents;
}

bool SaveFileUtf8(const std::wstring& path, const std::string& contents, std::wstring* errorMessage) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        if (errorMessage != nullptr) {
            *errorMessage = L"cannot open config for writing";
        }
        return false;
    }

    DWORD written = 0;
    const BOOL ok = contents.empty() || WriteFile(file, contents.data(), static_cast<DWORD>(contents.size()), &written, nullptr);
    CloseHandle(file);
    if (!ok || written != contents.size()) {
        if (errorMessage != nullptr) {
            *errorMessage = L"cannot write config";
        }
        return false;
    }
    return true;
}

}  // namespace

std::wstring ResolveDeepseekConfigPath() {
    if (auto path = ReadEnv(L"DEEPSEEK_USAGE_CONFIG"); path.has_value() && !path->empty()) {
        return *path;
    }

    wchar_t modulePath[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(reinterpret_cast<HMODULE>(&__ImageBase), modulePath, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        std::wstring path(modulePath, length);
        const size_t slash = path.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            return JoinPath(path.substr(0, slash), L"DeepseekUsage.ini");
        }
    }
    return L"DeepseekUsage.ini";
}

DeepseekConfig LoadDeepseekConfig() {
    DeepseekConfig config;
    if (auto apiKey = ReadEnv(L"DEEPSEEK_API_KEY"); apiKey.has_value()) {
        config.apiKey = *apiKey;
    }
    if (auto usageToken = ReadEnv(L"DEEPSEEK_USAGE_TOKEN"); usageToken.has_value()) {
        config.usageToken = *usageToken;
    }
    std::optional<std::string> configText = LoadFileUtf8(ResolveDeepseekConfigPath());
    if (configText.has_value()) {
        const std::wstring wide = Utf8ToWideLocal(*configText);
        size_t start = 0;
        while (start < wide.size()) {
            size_t end = wide.find_first_of(L"\r\n", start);
            if (end == std::wstring::npos) {
                end = wide.size();
            }
            const std::wstring line = Trim(wide.substr(start, end - start));
            SetIfKeyMatches(line, L"api_key", &config.apiKey);
            SetIfKeyMatches(line, L"usage_token", &config.usageToken);
            SetIntIfKeyMatches(line, L"refresh_interval_seconds", &config.refreshIntervalSeconds);
            start = end + 1;
        }
    }

    config.refreshIntervalSeconds = NormalizeRefreshIntervalSeconds(config.refreshIntervalSeconds);
    return config;
}

bool SaveDeepseekConfig(const DeepseekConfig& config, std::wstring* errorMessage) {
    std::wstring text;
    text += L"api_key=" + config.apiKey + L"\n";
    text += L"usage_token=" + config.usageToken + L"\n";
    text += L"refresh_interval_seconds=" + std::to_wstring(NormalizeRefreshIntervalSeconds(config.refreshIntervalSeconds)) + L"\n";
    return SaveFileUtf8(ResolveDeepseekConfigPath(), WideToUtf8(text), errorMessage);
}

int NormalizeRefreshIntervalSeconds(int seconds) {
    if (seconds < 30) {
        return 30;
    }
    if (seconds > 86400) {
        return 86400;
    }
    return seconds;
}
