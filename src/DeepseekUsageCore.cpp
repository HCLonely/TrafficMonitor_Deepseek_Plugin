#include "DeepseekUsageCore.h"

#include "JsonLite.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <cwchar>
#include <map>
#include <optional>
#include <sstream>

namespace {

std::optional<std::string_view> StringField(const jsonlite::Value& value, const char* key) {
    const jsonlite::Value* node = value.Find(key);
    return node != nullptr ? node->AsString() : std::nullopt;
}

double NumberOrZero(const jsonlite::Value& value) {
    if (auto number = value.AsNumber(); number.has_value()) {
        return *number;
    }
    if (auto text = value.AsString(); text.has_value()) {
        try {
            return std::stod(std::string(*text));
        } catch (...) {
            return 0.0;
        }
    }
    return 0.0;
}

double NumberField(const jsonlite::Value& value, const char* key) {
    const jsonlite::Value* node = value.Find(key);
    return node != nullptr ? NumberOrZero(*node) : 0.0;
}

double NumberFieldAny(const jsonlite::Value& value, std::initializer_list<const char*> keys) {
    for (const char* key : keys) {
        const jsonlite::Value* node = value.Find(key);
        if (node != nullptr) {
            return NumberOrZero(*node);
        }
    }
    return 0.0;
}

int IntFieldAny(const jsonlite::Value& value, std::initializer_list<const char*> keys) {
    return static_cast<int>(std::llround(NumberFieldAny(value, keys)));
}

std::wstring WideField(const jsonlite::Value& value, const char* key) {
    auto text = StringField(value, key);
    return text.has_value() ? Utf8ToWide(std::string(*text)) : std::wstring{};
}

std::wstring Lower(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(), [](wchar_t ch) {
        if (ch >= L'A' && ch <= L'Z') {
            return static_cast<wchar_t>(ch - L'A' + L'a');
        }
        return ch;
    });
    return text;
}

std::wstring ModelKeyFromName(std::wstring name) {
    name = Lower(std::move(name));
    if (name.find(L"flash") != std::wstring::npos) {
        return L"flash";
    }
    if (name.find(L"pro") != std::wstring::npos || name.find(L"reason") != std::wstring::npos) {
        return L"pro";
    }
    return L"flash";
}

bool DateBelongsToMonth(const std::wstring& date, int month, int year) {
    if (date.size() < 7) {
        return true;
    }
    const std::wstring expected = std::to_wstring(year) + L"-" + (month < 10 ? L"0" : L"") + std::to_wstring(month);
    return date.rfind(expected, 0) == 0;
}

DeepseekUsageModel EmptyModel(const wchar_t* key, const wchar_t* name) {
    DeepseekUsageModel model;
    model.key = key;
    model.name = name;
    return model;
}

void EnsureModels(DeepseekUsage& usage) {
    auto hasModel = [&](const wchar_t* key) {
        return std::any_of(usage.models.begin(), usage.models.end(), [&](const DeepseekUsageModel& model) {
            return model.key == key;
        });
    };
    if (!hasModel(L"flash")) {
        usage.models.push_back(EmptyModel(L"flash", L"V4 Flash"));
    }
    if (!hasModel(L"pro")) {
        usage.models.push_back(EmptyModel(L"pro", L"V4 Pro"));
    }
    std::sort(usage.models.begin(), usage.models.end(), [](const DeepseekUsageModel& left, const DeepseekUsageModel& right) {
        return left.key < right.key;
    });
}

DeepseekUsageModel* FindModel(DeepseekUsage& usage, const std::wstring& key) {
    for (DeepseekUsageModel& model : usage.models) {
        if (model.key == key) {
            return &model;
        }
    }
    usage.models.push_back(EmptyModel(key.c_str(), key == L"pro" ? L"V4 Pro" : L"V4 Flash"));
    return &usage.models.back();
}

DeepseekUsageDay* FindDay(std::map<std::wstring, DeepseekUsageDay>& days, const std::wstring& date) {
    DeepseekUsageDay& day = days[date];
    if (day.date.empty()) {
        day.date = date;
    }
    return &day;
}

const jsonlite::Value* UnwrapData(const jsonlite::Value& root) {
    const jsonlite::Value* data = root.Find("data");
    if (data != nullptr && data->IsObject()) {
        return data;
    }
    return &root;
}

const jsonlite::Value* UnwrapBizData(const jsonlite::Value& root) {
    const jsonlite::Value* data = root.Find("data");
    const jsonlite::Value* bizData = data != nullptr ? data->Find("biz_data") : nullptr;
    if (bizData != nullptr) {
        return bizData;
    }
    if (data != nullptr) {
        return data;
    }
    return &root;
}

double UsageCostSum(const jsonlite::Value& modelNode) {
    const jsonlite::Value* usage = modelNode.Find("usage");
    const auto* array = usage != nullptr ? usage->AsArray() : nullptr;
    if (array == nullptr) {
        return 0.0;
    }
    double total = 0.0;
    for (const jsonlite::Value& item : *array) {
        total += NumberField(item, "amount");
    }
    return total;
}

double UsageAmountByType(const jsonlite::Value& modelNode, const char* type) {
    const jsonlite::Value* usage = modelNode.Find("usage");
    const auto* array = usage != nullptr ? usage->AsArray() : nullptr;
    if (array == nullptr) {
        return 0.0;
    }

    double total = 0.0;
    for (const jsonlite::Value& item : *array) {
        const auto itemType = StringField(item, "type");
        if (itemType.has_value() && *itemType == type) {
            total += NumberField(item, "amount");
        }
    }
    return total;
}

void ApplyPlatformCost(const jsonlite::Value& item, DeepseekUsage* usage) {
    const std::wstring key = ModelKeyFromName(WideField(item, "model"));
    DeepseekUsageModel* model = FindModel(*usage, key);
    model->cost += UsageCostSum(item);
}

void ApplyPlatformAmount(const jsonlite::Value& item, DeepseekUsage* usage) {
    const std::wstring key = ModelKeyFromName(WideField(item, "model"));
    DeepseekUsageModel* model = FindModel(*usage, key);
    model->requestCount += static_cast<int>(std::llround(UsageAmountByType(item, "REQUEST")));
    model->cacheHitTokens += UsageAmountByType(item, "PROMPT_CACHE_HIT_TOKEN");
    model->cacheMissTokens += UsageAmountByType(item, "PROMPT_CACHE_MISS_TOKEN");
    model->responseTokens += UsageAmountByType(item, "RESPONSE_TOKEN");
    model->totalTokens += UsageAmountByType(item, "PROMPT_CACHE_HIT_TOKEN")
        + UsageAmountByType(item, "PROMPT_CACHE_MISS_TOKEN")
        + UsageAmountByType(item, "RESPONSE_TOKEN");
}

DeepseekUsageDay* FindDay(std::vector<DeepseekUsageDay>& days, const std::wstring& date) {
    for (DeepseekUsageDay& day : days) {
        if (day.date == date) {
            return &day;
        }
    }
    DeepseekUsageDay day;
    day.date = date;
    days.push_back(std::move(day));
    return &days.back();
}

void ApplyPlatformDayAmount(const jsonlite::Value& item, DeepseekUsageDay* day) {
    const std::wstring key = ModelKeyFromName(WideField(item, "model"));
    const double cacheHit = UsageAmountByType(item, "PROMPT_CACHE_HIT_TOKEN");
    const double cacheMiss = UsageAmountByType(item, "PROMPT_CACHE_MISS_TOKEN");
    const double response = UsageAmountByType(item, "RESPONSE_TOKEN");
    const double total = cacheHit + cacheMiss + response;
    if (key == L"pro") {
        day->proCacheHit += cacheHit;
        day->proCacheMiss += cacheMiss;
        day->proResponse += response;
        day->proTokens += total;
    } else {
        day->flashCacheHit += cacheHit;
        day->flashCacheMiss += cacheMiss;
        day->flashResponse += response;
        day->flashTokens += total;
    }
    day->totalTokens += total;
}

bool ParseFrontendModels(const jsonlite::Value& root, DeepseekUsage* usage) {
    const jsonlite::Value* models = root.Find("models");
    const auto* array = models != nullptr ? models->AsArray() : nullptr;
    if (array == nullptr) {
        return false;
    }

    usage->models.clear();
    for (const jsonlite::Value& item : *array) {
        DeepseekUsageModel model;
        model.key = WideField(item, "key");
        model.name = WideField(item, "name");
        if (model.key.empty()) {
            model.key = ModelKeyFromName(model.name);
        }
        if (model.name.empty()) {
            model.name = model.key == L"pro" ? L"V4 Pro" : L"V4 Flash";
        }
        model.totalTokens = NumberFieldAny(item, {"totalTokens", "total_tokens"});
        model.requestCount = IntFieldAny(item, {"requestCount", "request_count"});
        model.cacheHitTokens = NumberFieldAny(item, {"cacheHitTokens", "cache_hit_tokens"});
        model.cacheMissTokens = NumberFieldAny(item, {"cacheMissTokens", "cache_miss_tokens"});
        model.responseTokens = NumberFieldAny(item, {"responseTokens", "response_tokens", "output_tokens"});
        model.cost = NumberField(item, "cost");
        usage->models.push_back(std::move(model));
    }
    return true;
}

bool ParseFrontendDays(const jsonlite::Value& root, DeepseekUsage* usage) {
    const jsonlite::Value* days = root.Find("days");
    const auto* array = days != nullptr ? days->AsArray() : nullptr;
    if (array == nullptr) {
        return false;
    }

    usage->days.clear();
    for (const jsonlite::Value& item : *array) {
        DeepseekUsageDay day;
        day.date = WideField(item, "date");
        day.flashTokens = NumberField(item, "flashTokens");
        day.flashCacheHit = NumberField(item, "flashCacheHit");
        day.flashCacheMiss = NumberField(item, "flashCacheMiss");
        day.flashResponse = NumberField(item, "flashResponse");
        day.proTokens = NumberField(item, "proTokens");
        day.proCacheHit = NumberField(item, "proCacheHit");
        day.proCacheMiss = NumberField(item, "proCacheMiss");
        day.proResponse = NumberField(item, "proResponse");
        day.totalTokens = NumberField(item, "totalTokens");
        day.totalCost = NumberField(item, "totalCost");
        usage->days.push_back(std::move(day));
    }
    return true;
}

const jsonlite::Value::Array* FindRecordArray(const jsonlite::Value& root) {
    if (const auto* data = root.Find("data"); data != nullptr) {
        if (const auto* array = data->AsArray(); array != nullptr) {
            return array;
        }
    }
    if (const auto* records = root.Find("records"); records != nullptr) {
        if (const auto* array = records->AsArray(); array != nullptr) {
            return array;
        }
    }
    return root.AsArray();
}

bool ParseRecordArray(const jsonlite::Value& root, int month, int year, DeepseekUsage* usage) {
    const auto* records = FindRecordArray(root);
    if (records == nullptr) {
        return false;
    }

    usage->models.clear();
    std::map<std::wstring, DeepseekUsageDay> days;
    for (const jsonlite::Value& item : *records) {
        const std::wstring date = WideField(item, "date");
        if (!DateBelongsToMonth(date, month, year)) {
            continue;
        }

        std::wstring modelName = WideField(item, "model");
        if (modelName.empty()) {
            modelName = WideField(item, "model_name");
        }
        const std::wstring key = ModelKeyFromName(modelName);
        DeepseekUsageModel* model = FindModel(*usage, key);
        model->totalTokens += NumberFieldAny(item, {"totalTokens", "total_tokens", "tokens"});
        model->requestCount += IntFieldAny(item, {"requestCount", "request_count", "requests"});
        model->cacheHitTokens += NumberFieldAny(item, {"cacheHitTokens", "cache_hit_tokens", "cache_hit"});
        model->cacheMissTokens += NumberFieldAny(item, {"cacheMissTokens", "cache_miss_tokens", "cache_miss"});
        model->responseTokens += NumberFieldAny(item, {"responseTokens", "response_tokens", "output_tokens"});
        model->cost += NumberFieldAny(item, {"cost", "amount"});

        if (!date.empty()) {
            DeepseekUsageDay* day = FindDay(days, date);
            const double tokens = NumberFieldAny(item, {"totalTokens", "total_tokens", "tokens"});
            const double cost = NumberFieldAny(item, {"cost", "amount"});
            if (key == L"pro") {
                day->proTokens += tokens;
                day->proCacheHit += NumberFieldAny(item, {"cacheHitTokens", "cache_hit_tokens", "cache_hit"});
                day->proCacheMiss += NumberFieldAny(item, {"cacheMissTokens", "cache_miss_tokens", "cache_miss"});
                day->proResponse += NumberFieldAny(item, {"responseTokens", "response_tokens", "output_tokens"});
            } else {
                day->flashTokens += tokens;
                day->flashCacheHit += NumberFieldAny(item, {"cacheHitTokens", "cache_hit_tokens", "cache_hit"});
                day->flashCacheMiss += NumberFieldAny(item, {"cacheMissTokens", "cache_miss_tokens", "cache_miss"});
                day->flashResponse += NumberFieldAny(item, {"responseTokens", "response_tokens", "output_tokens"});
            }
            day->totalTokens += tokens;
            day->totalCost += cost;
        }
    }

    usage->days.clear();
    for (auto& [_, day] : days) {
        usage->days.push_back(std::move(day));
    }
    usage->monthCost = 0.0;
    for (const DeepseekUsageModel& model : usage->models) {
        usage->monthCost += model.cost;
    }
    return true;
}

}  // namespace

std::wstring Utf8ToWide(const std::string& input) {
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

DeepseekBalance ParseBalanceJson(const std::string& jsonText, std::wstring* errorMessage) {
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    DeepseekBalance balance;
    jsonlite::Parser parser(jsonText);
    std::optional<jsonlite::Value> root = parser.Parse();
    if (!root.has_value()) {
        if (errorMessage != nullptr) {
            *errorMessage = L"balance JSON parse failed: " + Utf8ToWide(parser.Error());
        }
        return balance;
    }

    const auto available = root->Find("is_available");
    if (auto value = available != nullptr ? available->AsBool() : std::nullopt; value.has_value()) {
        balance.isAvailable = *value;
    }

    const jsonlite::Value* infos = root->Find("balance_infos");
    const auto* array = infos != nullptr ? infos->AsArray() : nullptr;
    if (array == nullptr || array->empty()) {
        if (errorMessage != nullptr) {
            *errorMessage = L"balance payload missing balance_infos";
        }
        return balance;
    }

    const jsonlite::Value& first = array->front();
    balance.currency = WideField(first, "currency");
    balance.totalBalance = NumberField(first, "total_balance");
    balance.grantedBalance = NumberField(first, "granted_balance");
    balance.toppedUpBalance = NumberField(first, "topped_up_balance");
    balance.success = true;
    return balance;
}

DeepseekUsage ParseUsageJson(const std::string& jsonText, int month, int year, std::wstring* errorMessage) {
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    DeepseekUsage usage;
    jsonlite::Parser parser(jsonText);
    std::optional<jsonlite::Value> rootValue = parser.Parse();
    if (!rootValue.has_value()) {
        if (errorMessage != nullptr) {
            *errorMessage = L"usage JSON parse failed: " + Utf8ToWide(parser.Error());
        }
        return usage;
    }

    const jsonlite::Value* root = UnwrapData(*rootValue);
    const bool parsedFrontendModels = ParseFrontendModels(*root, &usage);
    const bool parsedFrontendDays = ParseFrontendDays(*root, &usage);
    if (parsedFrontendModels || parsedFrontendDays) {
        usage.monthCost = NumberFieldAny(*root, {"monthCost", "month_cost", "total_cost"});
        if (usage.monthCost == 0.0) {
            for (const DeepseekUsageModel& model : usage.models) {
                usage.monthCost += model.cost;
            }
        }
        EnsureModels(usage);
        usage.success = true;
        return usage;
    }

    if (ParseRecordArray(*rootValue, month, year, &usage)) {
        EnsureModels(usage);
        usage.success = true;
        return usage;
    }

    if (errorMessage != nullptr) {
        *errorMessage = L"usage payload missing models/days or record array";
    }
    return usage;
}

DeepseekUsage ParsePlatformCostJson(const std::string& costJson, int month, int year, std::wstring* errorMessage) {
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    DeepseekUsage usage;
    jsonlite::Parser costParser(costJson);
    std::optional<jsonlite::Value> costRoot = costParser.Parse();
    if (!costRoot.has_value()) {
        if (errorMessage != nullptr) {
            *errorMessage = L"usage cost JSON parse failed: " + Utf8ToWide(costParser.Error());
        }
        return usage;
    }

    const jsonlite::Value* costData = UnwrapBizData(*costRoot);
    const auto* costCurrencyArray = costData->AsArray();
    if (costCurrencyArray == nullptr) {
        if (errorMessage != nullptr) {
            *errorMessage = L"usage cost payload missing data.biz_data";
        }
        return usage;
    }

    for (const jsonlite::Value& currencyNode : *costCurrencyArray) {
        if (WideField(currencyNode, "currency") != L"CNY") {
            continue;
        }
        const jsonlite::Value* total = currencyNode.Find("total");
        const auto* totalArray = total != nullptr ? total->AsArray() : nullptr;
        if (totalArray != nullptr) {
            for (const jsonlite::Value& item : *totalArray) {
                ApplyPlatformCost(item, &usage);
            }
        }
    }

    for (const jsonlite::Value& currencyNode : *costCurrencyArray) {
        if (WideField(currencyNode, "currency") != L"CNY") {
            continue;
        }
        const jsonlite::Value* days = currencyNode.Find("days");
        const auto* costDayArray = days != nullptr ? days->AsArray() : nullptr;
        if (costDayArray == nullptr) {
            continue;
        }
        for (const jsonlite::Value& costDayNode : *costDayArray) {
            const std::wstring date = WideField(costDayNode, "date");
            if (!DateBelongsToMonth(date, month, year)) {
                continue;
            }
            DeepseekUsageDay day;
            day.date = date;
            const jsonlite::Value* data = costDayNode.Find("data");
            const auto* dataArray = data != nullptr ? data->AsArray() : nullptr;
            if (dataArray != nullptr) {
                for (const jsonlite::Value& item : *dataArray) {
                    const double cost = UsageCostSum(item);
                    day.totalCost += cost;
                }
            }
            usage.days.push_back(std::move(day));
        }
    }

    usage.monthCost = 0.0;
    for (const DeepseekUsageModel& model : usage.models) {
        usage.monthCost += model.cost;
    }
    EnsureModels(usage);
    usage.success = true;
    return usage;
}

bool ApplyPlatformAmountJson(DeepseekUsage& usage, const std::string& amountJson, int month, int year, std::wstring* errorMessage) {
    if (errorMessage != nullptr) {
        errorMessage->clear();
    }

    jsonlite::Parser amountParser(amountJson);
    std::optional<jsonlite::Value> amountRoot = amountParser.Parse();
    if (!amountRoot.has_value()) {
        if (errorMessage != nullptr) {
            *errorMessage = L"usage amount JSON parse failed: " + Utf8ToWide(amountParser.Error());
        }
        return false;
    }

    const jsonlite::Value* amountData = UnwrapBizData(*amountRoot);
    std::vector<const jsonlite::Value*> amountGroups;
    if (const auto* amountArray = amountData->AsArray(); amountArray != nullptr) {
        for (const jsonlite::Value& groupNode : *amountArray) {
            amountGroups.push_back(&groupNode);
        }
    } else if (amountData->IsObject()) {
        amountGroups.push_back(amountData);
    }

    if (amountGroups.empty()) {
        if (errorMessage != nullptr) {
            *errorMessage = L"usage amount payload missing data.biz_data";
        }
        return false;
    }

    for (const jsonlite::Value* groupNode : amountGroups) {
        const jsonlite::Value* total = groupNode->Find("total");
        const auto* totalArray = total != nullptr ? total->AsArray() : nullptr;
        if (totalArray != nullptr) {
            for (const jsonlite::Value& item : *totalArray) {
                ApplyPlatformAmount(item, &usage);
            }
        }
    }

    for (const jsonlite::Value* groupNode : amountGroups) {
        const jsonlite::Value* days = groupNode->Find("days");
        const auto* dayArray = days != nullptr ? days->AsArray() : nullptr;
        if (dayArray == nullptr) {
            continue;
        }
        for (const jsonlite::Value& amountDayNode : *dayArray) {
            const std::wstring date = WideField(amountDayNode, "date");
            if (!DateBelongsToMonth(date, month, year)) {
                continue;
            }
            DeepseekUsageDay* day = FindDay(usage.days, date);
            const jsonlite::Value* data = amountDayNode.Find("data");
            const auto* dataArray = data != nullptr ? data->AsArray() : nullptr;
            if (dataArray != nullptr) {
                for (const jsonlite::Value& item : *dataArray) {
                    ApplyPlatformDayAmount(item, day);
                }
            }
        }
    }

    EnsureModels(usage);
    return true;
}

std::wstring FormatMoney(double value, const std::wstring& currency) {
    wchar_t number[64]{};
    std::swprintf(number, std::size(number), L"%.2f", value);
    if (currency == L"USD") {
        return L"$" + std::wstring(number);
    }
    if (currency == L"CNY" || currency.empty()) {
        return L"\u00a5" + std::wstring(number);
    }
    return currency + L" " + std::wstring(number);
}

std::wstring FormatNumber(double value) {
    return std::to_wstring(static_cast<long long>(std::llround(value)));
}

std::wstring FormatTokenAmount(double value) {
    const double rounded = std::llround(value);
    if (rounded < 10000.0) {
        return FormatNumber(rounded) + L" tokens";
    }

    double display = rounded / 10000.0;
    const wchar_t* unit = L"\u4e07 tokens";
    if (rounded >= 100000000.0) {
        display = rounded / 100000000.0;
        unit = L"\u4ebf tokens";
    }

    wchar_t number[32]{};
    std::swprintf(number, std::size(number), L"%.1f", display);
    return std::wstring(number) + unit;
}

std::wstring CurrentLocalDateKey() {
    std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);

    wchar_t buffer[16]{};
    std::swprintf(buffer, std::size(buffer), L"%04d-%02d-%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    return buffer;
}

std::wstring BuildDeepseekTooltip(const DeepseekSnapshot& snapshot) {
    std::wstring text = L"DeepSeek\n";
    if (snapshot.balance.success) {
        text += L"\u4f59\u989d: " + FormatMoney(snapshot.balance.totalBalance, snapshot.balance.currency);
        text += snapshot.balance.isAvailable ? L" (\u53ef\u7528)" : L" (\u4e0d\u53ef\u7528)";
    } else {
        text += L"\u4f59\u989d: --";
        if (!snapshot.balance.errorMessage.empty()) {
            text += L" (" + snapshot.balance.errorMessage + L")";
        }
    }

    text += L"\n";
    if (snapshot.usage.success) {
        const std::wstring today = CurrentLocalDateKey();
        double todayCost = 0.0;
        for (const DeepseekUsageDay& day : snapshot.usage.days) {
            if (day.date == today) {
                todayCost = day.totalCost;
                break;
            }
        }
        text += L"\u4eca\u65e5\u6d88\u8017: " + FormatMoney(todayCost);
        text += L"\n\u672c\u6708\u6d88\u8017: " + FormatMoney(snapshot.usage.monthCost);
        bool hasTokenUsage = false;
        for (const DeepseekUsageModel& model : snapshot.usage.models) {
            std::wstring tokenText;
            if (model.totalTokens > 0.0 || model.cacheHitTokens > 0.0) {
                hasTokenUsage = true;
                tokenText = L", \u603b\u91cf " + FormatTokenAmount(model.totalTokens)
                    + L", \u547d\u4e2d " + FormatTokenAmount(model.cacheHitTokens);
            }
            if (model.key == L"flash") {
                text += L"\nV4 Flash: " + FormatMoney(model.cost) + tokenText;
            } else if (model.key == L"pro") {
                text += L"\nV4 Pro: " + FormatMoney(model.cost) + tokenText;
            }
        }
        if (!hasTokenUsage && !snapshot.usage.errorMessage.empty()) {
            text += L"\nToken\u7528\u91cf: -- (" + snapshot.usage.errorMessage + L")";
        }
    } else {
        text += L"\u7528\u91cf: --";
        if (!snapshot.usage.errorMessage.empty()) {
            text += L" (" + snapshot.usage.errorMessage + L")";
        }
    }
    return text;
}
