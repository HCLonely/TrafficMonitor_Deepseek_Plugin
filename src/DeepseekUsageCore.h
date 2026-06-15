#pragma once

#include <string>
#include <vector>

struct DeepseekBalance {
    bool success = false;
    bool isAvailable = false;
    std::wstring currency;
    double totalBalance = 0.0;
    double grantedBalance = 0.0;
    double toppedUpBalance = 0.0;
    std::wstring errorMessage;
};

struct DeepseekUsageModel {
    std::wstring key;
    std::wstring name;
    double totalTokens = 0.0;
    int requestCount = 0;
    double cacheHitTokens = 0.0;
    double cacheMissTokens = 0.0;
    double responseTokens = 0.0;
    double cost = 0.0;
};

struct DeepseekUsageDay {
    std::wstring date;
    double flashTokens = 0.0;
    double flashCacheHit = 0.0;
    double flashCacheMiss = 0.0;
    double flashResponse = 0.0;
    double proTokens = 0.0;
    double proCacheHit = 0.0;
    double proCacheMiss = 0.0;
    double proResponse = 0.0;
    double totalTokens = 0.0;
    double totalCost = 0.0;
};

struct DeepseekUsage {
    bool success = false;
    std::vector<DeepseekUsageModel> models;
    std::vector<DeepseekUsageDay> days;
    double monthCost = 0.0;
    std::wstring errorMessage;
};

struct DeepseekSnapshot {
    DeepseekBalance balance;
    DeepseekUsage usage;
};

std::wstring Utf8ToWide(const std::string& input);
DeepseekBalance ParseBalanceJson(const std::string& jsonText, std::wstring* errorMessage);
DeepseekUsage ParseUsageJson(const std::string& jsonText, int month, int year, std::wstring* errorMessage);
DeepseekUsage ParsePlatformCostJson(const std::string& costJson, int month, int year, std::wstring* errorMessage);
bool ApplyPlatformAmountJson(DeepseekUsage& usage, const std::string& amountJson, int month, int year, std::wstring* errorMessage);
std::wstring FormatMoney(double value, const std::wstring& currency = L"CNY");
std::wstring FormatNumber(double value);
std::wstring FormatTokenAmount(double value);
std::wstring CurrentLocalDateKey();
std::wstring BuildDeepseekTooltip(const DeepseekSnapshot& snapshot);
