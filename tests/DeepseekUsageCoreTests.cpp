#include "DeepseekUsageCore.h"
#include "DeepseekUsageConfig.h"
#include "DeepseekUsageVersion.h"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

void AssertTrue(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void AssertEqual(const std::wstring& actual, const std::wstring& expected, const char* message) {
    if (actual != expected) {
        std::wcerr << message << L": expected [" << expected << L"], got [" << actual << L"]\n";
        std::exit(1);
    }
}

void AssertNear(double actual, double expected, const char* message) {
    const double diff = actual > expected ? actual - expected : expected - actual;
    if (diff > 0.0001) {
        std::cerr << message << ": expected " << expected << ", got " << actual << '\n';
        std::exit(1);
    }
}

void ParsesOfficialBalanceResponse() {
    const std::string json = R"json({
        "is_available": true,
        "balance_infos": [
            {
                "currency": "CNY",
                "total_balance": "110.00",
                "granted_balance": "10.00",
                "topped_up_balance": "100.00"
            }
        ]
    })json";

    std::wstring error;
    const DeepseekBalance balance = ParseBalanceJson(json, &error);

    AssertTrue(balance.success, "balance should parse");
    AssertTrue(balance.isAvailable, "balance availability");
    AssertEqual(balance.currency, L"CNY", "balance currency");
    AssertNear(balance.totalBalance, 110.0, "total balance");
    AssertNear(balance.grantedBalance, 10.0, "granted balance");
    AssertNear(balance.toppedUpBalance, 100.0, "topped up balance");
}

void ParsesFrontendUsageShape() {
    const std::string json = R"json({
        "models": [
            {"key":"flash","name":"V4 Flash","totalTokens":1000,"requestCount":2,"cacheHitTokens":100,"cacheMissTokens":200,"responseTokens":700,"cost":0.12},
            {"key":"pro","name":"V4 Pro","totalTokens":2000,"requestCount":3,"cacheHitTokens":300,"cacheMissTokens":400,"responseTokens":1300,"cost":1.50}
        ],
        "days": [
            {"date":"2026-06-15","flashTokens":1000,"flashCacheHit":100,"flashCacheMiss":200,"flashResponse":700,"proTokens":2000,"proCacheHit":300,"proCacheMiss":400,"proResponse":1300,"totalTokens":3000,"totalCost":1.62}
        ],
        "monthCost": 1.62
    })json";

    std::wstring error;
    const DeepseekUsage usage = ParseUsageJson(json, 6, 2026, &error);

    AssertTrue(usage.success, "usage should parse");
    AssertNear(usage.monthCost, 1.62, "month cost");
    AssertTrue(usage.models.size() == 2, "two usage models");
    AssertNear(usage.models[0].cost, 0.12, "flash cost");
    AssertNear(usage.models[1].cost, 1.50, "pro cost");
    AssertTrue(usage.days.size() == 1, "one usage day");
    AssertNear(usage.days[0].totalCost, 1.62, "day total cost");
}

void AggregatesRecordArrayUsageShape() {
    const std::string json = R"json({
        "data": [
            {"date":"2026-06-01","model":"deepseek-v4-flash","total_tokens":100,"request_count":1,"cache_hit_tokens":10,"cache_miss_tokens":20,"response_tokens":70,"cost":0.02},
            {"date":"2026-06-01","model":"deepseek-v4-pro","total_tokens":300,"request_count":2,"cache_hit_tokens":30,"cache_miss_tokens":40,"response_tokens":230,"cost":0.50},
            {"date":"2026-05-31","model":"deepseek-v4-pro","total_tokens":999,"request_count":9,"cost":9.99}
        ]
    })json";

    std::wstring error;
    const DeepseekUsage usage = ParseUsageJson(json, 6, 2026, &error);

    AssertTrue(usage.success, "record-array usage should parse");
    AssertNear(usage.monthCost, 0.52, "record month cost filters requested month");
    AssertNear(usage.models[0].cost, 0.02, "record flash cost");
    AssertNear(usage.models[1].cost, 0.50, "record pro cost");
    AssertTrue(usage.days.size() == 1, "record day count");
    AssertNear(usage.days[0].totalTokens, 400.0, "record total tokens");
}

void ParsesDeepseekPlatformCostShape() {
    const std::string costJson = R"json({
        "code": 0,
        "data": {
            "biz_data": [
                {
                    "currency": "CNY",
                    "total": [
                        {
                            "model": "deepseek-v4-flash",
                            "usage": [
                                {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "0.01"},
                                {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "0.02"},
                                {"type": "RESPONSE_TOKEN", "amount": "0.09"}
                            ]
                        },
                        {
                            "model": "deepseek-v4-pro",
                            "usage": [
                                {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "0.30"},
                                {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "0.40"},
                                {"type": "RESPONSE_TOKEN", "amount": "0.80"}
                            ]
                        }
                    ],
                    "days": [
                        {
                            "date": "2026-06-15",
                            "data": [
                                {
                                    "model": "deepseek-v4-flash",
                                    "usage": [
                                        {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "0.01"},
                                        {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "0.02"},
                                        {"type": "RESPONSE_TOKEN", "amount": "0.09"}
                                    ]
                                },
                                {
                                    "model": "deepseek-v4-pro",
                                    "usage": [
                                        {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "0.30"},
                                        {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "0.40"},
                                        {"type": "RESPONSE_TOKEN", "amount": "0.80"}
                                    ]
                                }
                            ]
                        }
                    ]
                }
            ]
        }
    })json";

    std::wstring error;
    const DeepseekUsage usage = ParsePlatformCostJson(costJson, 6, 2026, &error);

    AssertTrue(usage.success, "platform cost should parse");
    AssertNear(usage.monthCost, 1.62, "platform month cost");
    AssertNear(usage.models[0].totalTokens, 0.0, "platform flash tokens are not requested");
    AssertNear(usage.models[0].requestCount, 0.0, "platform flash requests are not requested");
    AssertNear(usage.models[0].cost, 0.12, "platform flash cost");
    AssertNear(usage.models[1].totalTokens, 0.0, "platform pro tokens are not requested");
    AssertNear(usage.models[1].requestCount, 0.0, "platform pro requests are not requested");
    AssertNear(usage.models[1].cost, 1.50, "platform pro cost");
    AssertTrue(usage.days.size() == 1, "platform day count");
    AssertNear(usage.days[0].totalTokens, 0.0, "platform day tokens are not requested");
    AssertNear(usage.days[0].totalCost, 1.62, "platform day cost");
}

void TooltipShowsMoneyOnlyForUsage() {
    DeepseekSnapshot snapshot;
    snapshot.balance.success = true;
    snapshot.balance.isAvailable = true;
    snapshot.balance.currency = L"CNY";
    snapshot.balance.totalBalance = 9.0;
    snapshot.usage.success = true;
    snapshot.usage.monthCost = 1.62;
    snapshot.usage.models.push_back({L"flash", L"V4 Flash", 0.0, 0, 0.0, 0.0, 0.0, 0.12});
    snapshot.usage.models.push_back({L"pro", L"V4 Pro", 0.0, 0, 0.0, 0.0, 0.0, 1.50});

    const std::wstring tooltip = BuildDeepseekTooltip(snapshot);

    AssertTrue(tooltip.find(L"tokens") == std::wstring::npos, "tooltip should not show token usage");
    AssertTrue(tooltip.find(L"Flash: \u00a50.12") != std::wstring::npos, "tooltip should show flash cost");
    AssertTrue(tooltip.find(L"Pro: \u00a51.50") != std::wstring::npos, "tooltip should show pro cost");
}

void FormatsMoneyText() {
    AssertEqual(FormatMoney(12.345, L"CNY"), L"\u00a512.35", "CNY money");
    AssertEqual(FormatMoney(2.0, L"USD"), L"$2.00", "USD money");
    AssertEqual(FormatNumber(12345.4), L"12345", "plain number");
}

void NormalizesRefreshInterval() {
    AssertTrue(NormalizeRefreshIntervalSeconds(5) == 30, "refresh interval minimum");
    AssertTrue(NormalizeRefreshIntervalSeconds(300) == 300, "refresh interval normal value");
    AssertTrue(NormalizeRefreshIntervalSeconds(90000) == 86400, "refresh interval maximum");
}

void HasGeneratedVersion() {
    AssertTrue(std::wstring(DEEPSEEK_USAGE_VERSION_WIDE).size() > 0, "generated version should not be empty");
}

}  // namespace

int main() {
    ParsesOfficialBalanceResponse();
    ParsesFrontendUsageShape();
    AggregatesRecordArrayUsageShape();
    ParsesDeepseekPlatformCostShape();
    TooltipShowsMoneyOnlyForUsage();
    FormatsMoneyText();
    NormalizesRefreshInterval();
    HasGeneratedVersion();
    return 0;
}
