#pragma once

#include "DeepseekUsageConfig.h"
#include "DeepseekUsageCore.h"

#include <optional>
#include <string>
#include <vector>

class DeepseekUsageFetcher {
public:
    DeepseekSnapshot Fetch() const;

private:
    std::optional<std::string> HttpGetJson(const std::wstring& host,
                                           const std::wstring& path,
                                           const std::vector<std::wstring>& headers,
                                           std::wstring* errorMessage) const;
    std::optional<std::string> FetchBalanceJson(const DeepseekConfig& config, std::wstring* errorMessage) const;
    std::optional<std::string> FetchUsageCostJson(const DeepseekConfig& config, int month, int year, std::wstring* errorMessage) const;
    std::optional<std::string> FetchUsageAmountJson(const DeepseekConfig& config, int month, int year, std::wstring* errorMessage) const;
};
