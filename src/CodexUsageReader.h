#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace codex_usage
{
enum class WindowKind
{
    FiveHours,
    SevenDays,
};

struct ParsedMetric
{
    int window_minutes{};
    double used_percent{};
    std::int64_t reset_at{};
};

struct RateLimitEvent
{
    std::string timestamp;
    std::vector<ParsedMetric> metrics;
};

struct UsageMetric
{
    bool available{};
    double used_percent{};
    std::int64_t reset_at{};
    std::string event_timestamp;
};

struct UsageSnapshot
{
    UsageMetric five_hours;
    UsageMetric seven_days;
    std::wstring source_directory;
    std::wstring error;
    std::size_t parsed_events{};
    std::int64_t refreshed_at{};
};

bool ParseRateLimitEvent(const std::string& line, RateLimitEvent& event);
UsageSnapshot SelectCurrentUsage(const std::vector<RateLimitEvent>& events, std::int64_t now_unix_seconds);
UsageSnapshot ReadCurrentUsage();
} // namespace codex_usage

