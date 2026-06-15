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
    const std::string amountJson = R"json({
        "code": 0,
        "data": {
            "biz_data": [
                {
                    "total": [
                        {
                            "model": "deepseek-v4-flash",
                            "usage": [
                                {"type": "REQUEST", "amount": "2"},
                                {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "10"},
                                {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "20"},
                                {"type": "RESPONSE_TOKEN", "amount": "70"}
                            ]
                        },
                        {
                            "model": "deepseek-v4-pro",
                            "usage": [
                                {"type": "REQUEST", "amount": "3"},
                                {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "30"},
                                {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "40"},
                                {"type": "RESPONSE_TOKEN", "amount": "130"}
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
                                        {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "10"},
                                        {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "20"},
                                        {"type": "RESPONSE_TOKEN", "amount": "70"}
                                    ]
                                },
                                {
                                    "model": "deepseek-v4-pro",
                                    "usage": [
                                        {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "30"},
                                        {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "40"},
                                        {"type": "RESPONSE_TOKEN", "amount": "130"}
                                    ]
                                }
                            ]
                        }
                    ]
                }
            ]
        }
    })json";

    DeepseekUsage usage = ParsePlatformCostJson(costJson, 6, 2026, &error);
    AssertTrue(ApplyPlatformAmountJson(usage, amountJson, 6, 2026, &error), "platform amount should parse");

    AssertTrue(usage.success, "platform cost should parse");
    AssertNear(usage.monthCost, 1.62, "platform month cost");
    AssertNear(usage.models[0].totalTokens, 100.0, "platform flash tokens");
    AssertNear(usage.models[0].requestCount, 2.0, "platform flash requests");
    AssertNear(usage.models[0].cacheHitTokens, 10.0, "platform flash cache hits");
    AssertNear(usage.models[0].cost, 0.12, "platform flash cost");
    AssertNear(usage.models[1].totalTokens, 200.0, "platform pro tokens");
    AssertNear(usage.models[1].requestCount, 3.0, "platform pro requests");
    AssertNear(usage.models[1].cacheHitTokens, 30.0, "platform pro cache hits");
    AssertNear(usage.models[1].cost, 1.50, "platform pro cost");
    AssertTrue(usage.days.size() == 1, "platform day count");
    AssertNear(usage.days[0].totalTokens, 300.0, "platform day tokens");
    AssertNear(usage.days[0].totalCost, 1.62, "platform day cost");
}

void ParsesDeepseekPlatformAmountObjectShape() {
    const std::string costJson = R"json({
        "code": 0,
        "data": {
            "biz_data": [
                {
                    "currency": "CNY",
                    "total": [
                        {"model": "deepseek-v4-flash", "usage": [{"type": "RESPONSE_TOKEN", "amount": "0.12"}]},
                        {"model": "deepseek-v4-pro", "usage": [{"type": "RESPONSE_TOKEN", "amount": "1.50"}]}
                    ]
                }
            ]
        }
    })json";
    const std::string amountJson = R"json({
        "code": 0,
        "data": {
            "biz_data": {
                "total": [
                    {
                        "model": "deepseek-v4-flash",
                        "usage": [
                            {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "11"},
                            {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "22"},
                            {"type": "RESPONSE_TOKEN", "amount": "77"}
                        ]
                    },
                    {
                        "model": "deepseek-v4-pro",
                        "usage": [
                            {"type": "PROMPT_CACHE_HIT_TOKEN", "amount": "33"},
                            {"type": "PROMPT_CACHE_MISS_TOKEN", "amount": "44"},
                            {"type": "RESPONSE_TOKEN", "amount": "143"}
                        ]
                    }
                ]
            }
        }
    })json";

    std::wstring error;
    DeepseekUsage usage = ParsePlatformCostJson(costJson, 6, 2026, &error);

    AssertTrue(ApplyPlatformAmountJson(usage, amountJson, 6, 2026, &error), "platform amount object should parse");
    AssertNear(usage.models[0].totalTokens, 110.0, "object flash tokens");
    AssertNear(usage.models[0].cacheHitTokens, 11.0, "object flash cache hits");
    AssertNear(usage.models[1].totalTokens, 220.0, "object pro tokens");
    AssertNear(usage.models[1].cacheHitTokens, 33.0, "object pro cache hits");
}

void TooltipShowsMoneyAndTokenTotals() {
    DeepseekSnapshot snapshot;
    snapshot.balance.success = true;
    snapshot.balance.isAvailable = true;
    snapshot.balance.currency = L"CNY";
    snapshot.balance.totalBalance = 9.0;
    snapshot.usage.success = true;
    snapshot.usage.monthCost = 1.62;
    snapshot.usage.models.push_back({L"flash", L"V4 Flash", 123456.0, 2, 12345.0, 20.0, 70.0, 0.12});
    snapshot.usage.models.push_back({L"pro", L"V4 Pro", 9876543.0, 3, 345678.0, 40.0, 130.0, 1.50});

    const std::wstring tooltip = BuildDeepseekTooltip(snapshot);

    AssertTrue(tooltip.find(L"Flash: \u00a50.12") != std::wstring::npos, "tooltip should show flash cost");
    AssertTrue(tooltip.find(L"Pro: \u00a51.50") != std::wstring::npos, "tooltip should show pro cost");
    AssertTrue(tooltip.find(L"\u4eca\u65e5\u6d88\u8017") == std::wstring::npos, "tooltip should use compact daily label");
    AssertTrue(tooltip.find(L"\u672c\u6708\u6d88\u8017") == std::wstring::npos, "tooltip should use compact monthly label");
    AssertTrue(tooltip.find(L"\u65e5: ") != std::wstring::npos, "tooltip should show compact daily cost");
    AssertTrue(tooltip.find(L"\u6708: ") != std::wstring::npos, "tooltip should show compact monthly cost");
    AssertTrue(tooltip.find(L"\u603b\u91cf 12.3\u4e07 tokens") != std::wstring::npos, "tooltip should abbreviate flash token total");
    AssertTrue(tooltip.find(L"\u547d\u4e2d 34.6\u4e07 tokens") != std::wstring::npos, "tooltip should abbreviate pro cache hits");
}

void TooltipShowsTokenErrorWhenAmountFails() {
    DeepseekSnapshot snapshot;
    snapshot.balance.success = true;
    snapshot.balance.isAvailable = true;
    snapshot.balance.currency = L"CNY";
    snapshot.balance.totalBalance = 9.0;
    snapshot.usage.success = true;
    snapshot.usage.monthCost = 1.62;
    snapshot.usage.errorMessage = L"platform.deepseek.com/api/v0/usage/amount returned HTTP 422";
    snapshot.usage.models.push_back({L"flash", L"V4 Flash", 0.0, 0, 0.0, 0.0, 0.0, 0.12});
    snapshot.usage.models.push_back({L"pro", L"V4 Pro", 0.0, 0, 0.0, 0.0, 0.0, 1.50});

    const std::wstring tooltip = BuildDeepseekTooltip(snapshot);

    AssertTrue(tooltip.find(L"Token\u7528\u91cf: --") != std::wstring::npos, "tooltip should show token usage error label");
    AssertTrue(tooltip.find(L"HTTP 422") != std::wstring::npos, "tooltip should show amount failure reason");
}

void FormatsMoneyText() {
    AssertEqual(FormatMoney(12.345, L"CNY"), L"\u00a512.35", "CNY money");
    AssertEqual(FormatMoney(2.0, L"USD"), L"$2.00", "USD money");
    AssertEqual(FormatNumber(12345.4), L"12345", "plain number");
    AssertEqual(FormatTokenAmount(999), L"999 tokens", "small token amount");
    AssertEqual(FormatTokenAmount(12345), L"1.2\u4e07 tokens", "wan token amount");
    AssertEqual(FormatTokenAmount(123456789), L"1.2\u4ebf tokens", "yi token amount");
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
    ParsesDeepseekPlatformAmountObjectShape();
    TooltipShowsMoneyAndTokenTotals();
    TooltipShowsTokenErrorWhenAmountFails();
    FormatsMoneyText();
    NormalizesRefreshInterval();
    HasGeneratedVersion();
    return 0;
}
