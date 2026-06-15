#pragma once

#include <string>

struct DeepseekConfig {
    std::wstring apiKey;
    std::wstring usageToken;
    int refreshIntervalSeconds = 60;
};

std::wstring ResolveDeepseekConfigPath();
DeepseekConfig LoadDeepseekConfig();
bool SaveDeepseekConfig(const DeepseekConfig& config, std::wstring* errorMessage);
int NormalizeRefreshIntervalSeconds(int seconds);
