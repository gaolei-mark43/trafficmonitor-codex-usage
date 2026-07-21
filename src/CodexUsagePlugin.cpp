#include "PluginInterface.h"
#include "CodexUsageReader.h"

#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <cwchar>
#include <mutex>
#include <string>

namespace
{
using codex_usage::UsageMetric;
using codex_usage::UsageSnapshot;

std::wstring FormatPercent(const double value)
{
    const double clamped = (std::max)(0.0, (std::min)(100.0, value));
    const double whole = std::round(clamped);
    wchar_t buffer[32];
    if (std::fabs(clamped - whole) < 0.05)
        swprintf_s(buffer, L"%.0f%%", whole);
    else
        swprintf_s(buffer, L"%.1f%%", clamped);
    return buffer;
}

std::wstring FormatLocalTime(const std::int64_t unix_seconds)
{
    const std::time_t value = static_cast<std::time_t>(unix_seconds);
    std::tm local{};
    if (localtime_s(&local, &value) != 0)
        return {};
    wchar_t buffer[64];
    if (std::wcsftime(buffer, sizeof(buffer) / sizeof(buffer[0]), L"%Y-%m-%d %H:%M", &local) == 0)
        return {};
    return buffer;
}

std::wstring BuildMetricTooltip(const wchar_t* name, const UsageMetric& metric)
{
    std::wstring result(name);
    result += L": ";
    if (!metric.available)
    {
        result += L"-- (current active data does not expose this window)";
        return result;
    }

    result += FormatPercent(metric.used_percent);
    result += L" used, ";
    result += FormatPercent(100.0 - metric.used_percent);
    result += L" remaining";
    const std::wstring reset = FormatLocalTime(metric.reset_at);
    if (!reset.empty())
    {
        result += L"; resets ";
        result += reset;
    }
    return result;
}

class UsageState
{
public:
    static UsageState& Instance()
    {
        static UsageState instance;
        return instance;
    }

    void RefreshIfNeeded()
    {
        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_has_attempted_refresh && now - m_last_refresh < std::chrono::seconds(30))
                return;
            m_has_attempted_refresh = true;
            m_last_refresh = now;
        }

        UsageSnapshot updated = codex_usage::ReadCurrentUsage();
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot = std::move(updated);
    }

    const wchar_t* ValueText() const
    {
        thread_local std::wstring value;
        std::lock_guard<std::mutex> lock(m_mutex);
        const UsageMetric& metric = m_snapshot.seven_days;
        value = metric.available ? FormatPercent(metric.used_percent) : L"--";
        return value.c_str();
    }

    const wchar_t* TooltipText() const
    {
        thread_local std::wstring tooltip;
        std::lock_guard<std::mutex> lock(m_mutex);
        tooltip = L"Codex usage limits (local)\n";
        tooltip += BuildMetricTooltip(L"7d", m_snapshot.seven_days);
        if (!m_snapshot.error.empty())
        {
            tooltip += L"\n";
            tooltip += m_snapshot.error;
        }
        return tooltip.c_str();
    }

private:
    mutable std::mutex m_mutex;
    UsageSnapshot m_snapshot;
    bool m_has_attempted_refresh{};
    std::chrono::steady_clock::time_point m_last_refresh{};
};

class CodexUsageItem final : public IPluginItem
{
public:
    const wchar_t* GetItemName() const override
    {
        return L"Codex";
    }

    const wchar_t* GetItemId() const override
    {
        return L"LocalCodexUsage7Days";
    }

    const wchar_t* GetItemLableText() const override
    {
        return L"codex";
    }

    const wchar_t* GetItemValueText() const override
    {
        return UsageState::Instance().ValueText();
    }

    const wchar_t* GetItemValueSampleText() const override
    {
        return L"100%";
    }

};

class LocalCodexUsagePlugin final : public ITMPlugin
{
public:
    IPluginItem* GetItem(const int index) override
    {
        return index == 0 ? &m_usage : nullptr;
    }

    void DataRequired() override
    {
        UsageState::Instance().RefreshIfNeeded();
    }

    const wchar_t* GetInfo(const PluginInfoIndex index) override
    {
        switch (index)
        {
        case TMI_NAME: return L"Local Codex Usage";
        case TMI_DESCRIPTION: return L"Reads local Codex rate-limit events and maps windows by window_minutes.";
        case TMI_AUTHOR: return L"Local self-developed plugin";
        case TMI_COPYRIGHT: return L"GPL-3.0-only";
        case TMI_VERSION: return L"0.2.0";
        case TMI_URL: return L"";
        default: return L"";
        }
    }

    const wchar_t* GetTooltipInfo() override
    {
        return UsageState::Instance().TooltipText();
    }

private:
    CodexUsageItem m_usage;
};

LocalCodexUsagePlugin g_plugin;
} // namespace

extern "C" __declspec(dllexport) ITMPlugin* TMPluginGetInstance()
{
    return &g_plugin;
}

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID)
{
    return TRUE;
}
