#include "DeepseekUsageFetcher.h"

#include <Windows.h>
#include <winhttp.h>

#include <ctime>

namespace {

void CurrentMonthYear(int* month, int* year) {
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    *month = local.tm_mon + 1;
    *year = local.tm_year + 1900;
}

std::wstring MonthQuery(int month, int year) {
    wchar_t buffer[64]{};
    std::swprintf(buffer, std::size(buffer), L"?month=%d&year=%04d", month, year);
    return buffer;
}

}  // namespace

DeepseekSnapshot DeepseekUsageFetcher::Fetch() const {
    DeepseekSnapshot snapshot;
    const DeepseekConfig config = LoadDeepseekConfig();

    std::wstring error;
    if (config.apiKey.empty()) {
        snapshot.balance.errorMessage = L"missing DEEPSEEK_API_KEY or api_key in DeepseekUsage.ini";
    } else if (std::optional<std::string> json = FetchBalanceJson(config, &error); json.has_value()) {
        snapshot.balance = ParseBalanceJson(*json, &error);
        if (!snapshot.balance.success) {
            snapshot.balance.errorMessage = error;
        }
    } else {
        snapshot.balance.errorMessage = error;
    }

    int month = 0;
    int year = 0;
    CurrentMonthYear(&month, &year);
    if (config.usageToken.empty()) {
        snapshot.usage.errorMessage = L"missing DEEPSEEK_USAGE_TOKEN or usage_token in DeepseekUsage.ini";
    } else if (std::optional<std::string> costJson = FetchUsageCostJson(config, month, year, &error); costJson.has_value()) {
        snapshot.usage = ParsePlatformCostJson(*costJson, month, year, &error);
        if (!snapshot.usage.success) {
            snapshot.usage.errorMessage = error;
        } else if (std::optional<std::string> amountJson = FetchUsageAmountJson(config, month, year, &error); amountJson.has_value()) {
            std::wstring amountError;
            if (!ApplyPlatformAmountJson(snapshot.usage, *amountJson, month, year, &amountError)) {
                snapshot.usage.errorMessage = amountError;
            }
        } else {
            snapshot.usage.errorMessage = error;
        }
    } else {
        snapshot.usage.errorMessage = error;
    }

    return snapshot;
}

std::optional<std::string> DeepseekUsageFetcher::HttpGetJson(const std::wstring& host,
                                                             const std::wstring& path,
                                                             const std::vector<std::wstring>& headers,
                                                             std::wstring* errorMessage) const {
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    HINTERNET session = WinHttpOpen(L"TrafficMonitorDeepseekUsage/0.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = L"WinHttpOpen failed";
        }
        return std::nullopt;
    }

    std::optional<std::string> responseBody;
    HINTERNET connect = nullptr;
    HINTERNET request = nullptr;
    DWORD statusCode = 0;
    do {
        connect = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (connect == nullptr) {
            if (errorMessage != nullptr) {
                *errorMessage = L"WinHttpConnect failed";
            }
            break;
        }

        request = WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (request == nullptr) {
            if (errorMessage != nullptr) {
                *errorMessage = L"WinHttpOpenRequest failed";
            }
            break;
        }

        for (const std::wstring& header : headers) {
            if (!WinHttpAddRequestHeaders(request, header.c_str(), static_cast<DWORD>(-1L), WINHTTP_ADDREQ_FLAG_ADD)) {
                if (errorMessage != nullptr) {
                    *errorMessage = L"WinHttpAddRequestHeaders failed";
                }
                break;
            }
        }
        if (errorMessage != nullptr && !errorMessage->empty()) {
            break;
        }

        constexpr DWORD timeout = 15000;
        WinHttpSetTimeouts(request, timeout, timeout, timeout, timeout);

        if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
            if (errorMessage != nullptr) {
                *errorMessage = L"WinHttpSendRequest failed";
            }
            break;
        }

        if (!WinHttpReceiveResponse(request, nullptr)) {
            if (errorMessage != nullptr) {
                *errorMessage = L"WinHttpReceiveResponse failed";
            }
            break;
        }

        DWORD statusCodeSize = sizeof(statusCode);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusCodeSize, WINHTTP_NO_HEADER_INDEX);

        std::string body;
        for (;;) {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request, &available)) {
                if (errorMessage != nullptr) {
                    *errorMessage = L"WinHttpQueryDataAvailable failed";
                }
                break;
            }
            if (available == 0) {
                responseBody = std::move(body);
                break;
            }

            std::string chunk(static_cast<size_t>(available), '\0');
            DWORD downloaded = 0;
            if (!WinHttpReadData(request, chunk.data(), available, &downloaded)) {
                if (errorMessage != nullptr) {
                    *errorMessage = L"WinHttpReadData failed";
                }
                break;
            }
            chunk.resize(downloaded);
            body.append(chunk);
        }
    } while (false);

    if (request != nullptr) {
        WinHttpCloseHandle(request);
    }
    if (connect != nullptr) {
        WinHttpCloseHandle(connect);
    }
    WinHttpCloseHandle(session);

    if (responseBody.has_value() && statusCode != 200) {
        if (errorMessage != nullptr) {
            std::string excerpt = *responseBody;
            if (excerpt.size() > 300) {
                excerpt.resize(300);
            }
            *errorMessage = host + path + L" returned HTTP " + std::to_wstring(statusCode);
            if (!excerpt.empty()) {
                *errorMessage += L": " + Utf8ToWide(excerpt);
            }
        }
        return std::nullopt;
    }

    return responseBody;
}

std::optional<std::string> DeepseekUsageFetcher::FetchBalanceJson(const DeepseekConfig& config, std::wstring* errorMessage) const {
    return HttpGetJson(
        L"api.deepseek.com",
        L"/user/balance",
        {L"Authorization: Bearer " + config.apiKey},
        errorMessage);
}

std::optional<std::string> DeepseekUsageFetcher::FetchUsageCostJson(const DeepseekConfig& config,
                                                                    int month,
                                                                    int year,
                                                                    std::wstring* errorMessage) const {
    std::wstring path = L"/api/v0/usage/cost";
    path += MonthQuery(month, year);
    return HttpGetJson(
        L"platform.deepseek.com",
        path,
        {L"Authorization: Bearer " + config.usageToken},
        errorMessage);
}

std::optional<std::string> DeepseekUsageFetcher::FetchUsageAmountJson(const DeepseekConfig& config,
                                                                      int month,
                                                                      int year,
                                                                      std::wstring* errorMessage) const {
    std::wstring path = L"/api/v0/usage/amount";
    path += MonthQuery(month, year);
    return HttpGetJson(
        L"platform.deepseek.com",
        path,
        {L"Authorization: Bearer " + config.usageToken},
        errorMessage);
}
