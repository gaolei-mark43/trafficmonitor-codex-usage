#include "CodexUsageReader.h"

#include <Windows.h>
#include <share.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <limits>
#include <string_view>
#include <system_error>
#include <vector>

namespace codex_usage
{
namespace
{
constexpr std::uintmax_t kMaximumSessionFileBytes = 64ULL * 1024ULL * 1024ULL;
constexpr int kFiveHourMinutes = 5 * 60;
constexpr int kSevenDayMinutes = 7 * 24 * 60;
constexpr std::int64_t kResetClockToleranceSeconds = 10 * 60;

void SkipWhitespace(const std::string_view text, std::size_t& position)
{
    while (position < text.size())
    {
        const char value = text[position];
        if (value != ' ' && value != '\t' && value != '\r' && value != '\n')
            break;
        ++position;
    }
}

bool ParseJsonString(const std::string_view text, std::size_t& position, std::string& value)
{
    SkipWhitespace(text, position);
    if (position >= text.size() || text[position] != '"')
        return false;

    ++position;
    value.clear();
    while (position < text.size())
    {
        const char current = text[position++];
        if (current == '"')
            return true;
        if (current != '\\')
        {
            value.push_back(current);
            continue;
        }

        if (position >= text.size())
            return false;
        const char escaped = text[position++];
        switch (escaped)
        {
        case '"': value.push_back('"'); break;
        case '\\': value.push_back('\\'); break;
        case '/': value.push_back('/'); break;
        case 'b': value.push_back('\b'); break;
        case 'f': value.push_back('\f'); break;
        case 'n': value.push_back('\n'); break;
        case 'r': value.push_back('\r'); break;
        case 't': value.push_back('\t'); break;
        case 'u':
            if (position + 4 > text.size())
                return false;
            position += 4;
            value.push_back('?');
            break;
        default:
            return false;
        }
    }
    return false;
}

bool SkipJsonValue(const std::string_view text, std::size_t& position);

bool SkipJsonObject(const std::string_view text, std::size_t& position)
{
    if (position >= text.size() || text[position] != '{')
        return false;
    ++position;
    SkipWhitespace(text, position);
    if (position < text.size() && text[position] == '}')
    {
        ++position;
        return true;
    }

    while (position < text.size())
    {
        std::string ignored_key;
        if (!ParseJsonString(text, position, ignored_key))
            return false;
        SkipWhitespace(text, position);
        if (position >= text.size() || text[position++] != ':')
            return false;
        if (!SkipJsonValue(text, position))
            return false;
        SkipWhitespace(text, position);
        if (position >= text.size())
            return false;
        if (text[position] == '}')
        {
            ++position;
            return true;
        }
        if (text[position++] != ',')
            return false;
    }
    return false;
}

bool SkipJsonArray(const std::string_view text, std::size_t& position)
{
    if (position >= text.size() || text[position] != '[')
        return false;
    ++position;
    SkipWhitespace(text, position);
    if (position < text.size() && text[position] == ']')
    {
        ++position;
        return true;
    }

    while (position < text.size())
    {
        if (!SkipJsonValue(text, position))
            return false;
        SkipWhitespace(text, position);
        if (position >= text.size())
            return false;
        if (text[position] == ']')
        {
            ++position;
            return true;
        }
        if (text[position++] != ',')
            return false;
    }
    return false;
}

bool SkipJsonValue(const std::string_view text, std::size_t& position)
{
    SkipWhitespace(text, position);
    if (position >= text.size())
        return false;
    if (text[position] == '{')
        return SkipJsonObject(text, position);
    if (text[position] == '[')
        return SkipJsonArray(text, position);
    if (text[position] == '"')
    {
        std::string ignored;
        return ParseJsonString(text, position, ignored);
    }

    const std::size_t start = position;
    while (position < text.size())
    {
        const char value = text[position];
        if (value == ',' || value == '}' || value == ']' || value == ' ' || value == '\t' || value == '\r' || value == '\n')
            break;
        ++position;
    }
    return position > start;
}

bool TryGetObjectMember(const std::string_view object, const std::string_view requested_key, std::string_view& value)
{
    std::size_t position{};
    SkipWhitespace(object, position);
    if (position >= object.size() || object[position++] != '{')
        return false;

    while (position < object.size())
    {
        SkipWhitespace(object, position);
        if (position < object.size() && object[position] == '}')
            return false;

        std::string key;
        if (!ParseJsonString(object, position, key))
            return false;
        SkipWhitespace(object, position);
        if (position >= object.size() || object[position++] != ':')
            return false;
        SkipWhitespace(object, position);
        const std::size_t value_start = position;
        if (!SkipJsonValue(object, position))
            return false;
        if (key == requested_key)
        {
            value = object.substr(value_start, position - value_start);
            return true;
        }

        SkipWhitespace(object, position);
        if (position >= object.size() || object[position] == '}')
            return false;
        if (object[position++] != ',')
            return false;
    }
    return false;
}

bool TryGetString(const std::string_view object, const std::string_view key, std::string& value)
{
    std::string_view member;
    if (!TryGetObjectMember(object, key, member))
        return false;
    std::size_t position{};
    return ParseJsonString(member, position, value);
}

bool TryGetDouble(const std::string_view object, const std::string_view key, double& value)
{
    std::string_view member;
    if (!TryGetObjectMember(object, key, member))
        return false;
    const std::string number(member);
    char* end{};
    errno = 0;
    value = std::strtod(number.c_str(), &end);
    if (errno != 0 || end == number.c_str() || !std::isfinite(value))
        return false;
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')
        ++end;
    return *end == '\0';
}

bool TryGetInt64(const std::string_view object, const std::string_view key, std::int64_t& value)
{
    std::string_view member;
    if (!TryGetObjectMember(object, key, member))
        return false;
    const std::string number(member);
    char* end{};
    errno = 0;
    const long long parsed = std::strtoll(number.c_str(), &end, 10);
    if (errno != 0 || end == number.c_str())
        return false;
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')
        ++end;
    if (*end != '\0')
        return false;
    value = static_cast<std::int64_t>(parsed);
    return true;
}

bool ParseMetricObject(const std::string_view object, ParsedMetric& metric)
{
    std::int64_t window_minutes{};
    if (!TryGetInt64(object, "window_minutes", window_minutes) || window_minutes <= 0 || window_minutes > std::numeric_limits<int>::max())
        return false;

    double used_percent{};
    double remaining_percent{};
    if (TryGetDouble(object, "used_percent", used_percent))
    {
        // Already expressed as used percentage.
    }
    else if (TryGetDouble(object, "remaining_percent", remaining_percent))
    {
        used_percent = 100.0 - remaining_percent;
    }
    else
    {
        return false;
    }

    std::int64_t reset_at{};
    if (!TryGetInt64(object, "reset_at", reset_at) && !TryGetInt64(object, "resets_at", reset_at))
        return false;
    if (used_percent < 0.0 || used_percent > 100.0 || reset_at <= 0)
        return false;

    metric.window_minutes = static_cast<int>(window_minutes);
    metric.used_percent = used_percent;
    metric.reset_at = reset_at;
    return true;
}

std::wstring GetEnvironmentValue(const wchar_t* name)
{
    const DWORD required = GetEnvironmentVariableW(name, nullptr, 0);
    if (required <= 1)
        return {};
    std::wstring value(required, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), required);
    if (written == 0 || written >= required)
        return {};
    value.resize(written);
    return value;
}

std::filesystem::path GetSessionsDirectory()
{
    std::wstring codex_home = GetEnvironmentValue(L"CODEX_HOME");
    if (codex_home.empty())
    {
        const std::wstring user_profile = GetEnvironmentValue(L"USERPROFILE");
        if (user_profile.empty())
            return {};
        codex_home = (std::filesystem::path(user_profile) / L".codex").wstring();
    }
    return std::filesystem::path(codex_home) / L"sessions";
}

void ParseSessionFile(const std::filesystem::path& path, std::vector<RateLimitEvent>& events)
{
    FILE* file{};
    file = _wfsopen(path.c_str(), L"rb", _SH_DENYNO);
    if (file == nullptr)
        return;

    std::string line;
    char buffer[8192];
    while (std::fgets(buffer, static_cast<int>(sizeof(buffer)), file) != nullptr)
    {
        line.append(buffer);
        if (!line.empty() && line.back() != '\n' && !std::feof(file))
            continue;

        while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
            line.pop_back();
        if (line.find("\"rate_limits\"") != std::string::npos)
        {
            RateLimitEvent event;
            if (ParseRateLimitEvent(line, event))
                events.push_back(std::move(event));
        }
        line.clear();
    }

    if (!line.empty() && line.find("\"rate_limits\"") != std::string::npos)
    {
        RateLimitEvent event;
        if (ParseRateLimitEvent(line, event))
            events.push_back(std::move(event));
    }
    std::fclose(file);
}

void ConsiderMetric(const ParsedMetric& candidate, const std::string& event_timestamp, const std::int64_t now, UsageMetric& selected)
{
    if (candidate.reset_at <= now)
        return;
    const std::int64_t maximum_horizon = static_cast<std::int64_t>(candidate.window_minutes) * 60 + kResetClockToleranceSeconds;
    if (candidate.reset_at - now > maximum_horizon)
        return;
    if (event_timestamp.empty())
        return;

    if (!selected.available || event_timestamp > selected.event_timestamp ||
        (event_timestamp == selected.event_timestamp && candidate.reset_at > selected.reset_at))
    {
        selected.available = true;
        selected.used_percent = candidate.used_percent;
        selected.reset_at = candidate.reset_at;
        selected.event_timestamp = event_timestamp;
    }
}
} // namespace

bool ParseRateLimitEvent(const std::string& line, RateLimitEvent& event)
{
    const std::string_view root(line);
    std::string root_type;
    if (!TryGetString(root, "type", root_type) || root_type != "event_msg")
        return false;

    std::string_view payload;
    if (!TryGetObjectMember(root, "payload", payload))
        return false;
    std::string payload_type;
    if (!TryGetString(payload, "type", payload_type) || payload_type != "token_count")
        return false;

    std::string_view rate_limits;
    if (!TryGetObjectMember(payload, "rate_limits", rate_limits))
        return false;

    RateLimitEvent parsed;
    TryGetString(root, "timestamp", parsed.timestamp);
    for (const std::string_view key : { std::string_view("primary"), std::string_view("secondary") })
    {
        std::string_view metric_object;
        if (!TryGetObjectMember(rate_limits, key, metric_object))
            continue;
        ParsedMetric metric;
        if (ParseMetricObject(metric_object, metric))
            parsed.metrics.push_back(metric);
    }

    if (parsed.metrics.empty())
        return false;
    event = std::move(parsed);
    return true;
}

UsageSnapshot SelectCurrentUsage(const std::vector<RateLimitEvent>& events, const std::int64_t now_unix_seconds)
{
    UsageSnapshot snapshot;
    snapshot.parsed_events = events.size();
    snapshot.refreshed_at = now_unix_seconds;

    for (const RateLimitEvent& event : events)
    {
        for (const ParsedMetric& metric : event.metrics)
        {
            if (metric.window_minutes == kFiveHourMinutes)
                ConsiderMetric(metric, event.timestamp, now_unix_seconds, snapshot.five_hours);
            else if (metric.window_minutes == kSevenDayMinutes)
                ConsiderMetric(metric, event.timestamp, now_unix_seconds, snapshot.seven_days);
        }
    }

    if (!snapshot.five_hours.available && !snapshot.seven_days.available)
        snapshot.error = L"No active 5h or 7d Codex rate-limit window was found";
    return snapshot;
}

UsageSnapshot ReadCurrentUsage()
{
    const std::filesystem::path sessions_directory = GetSessionsDirectory();
    const auto now = static_cast<std::int64_t>(std::time(nullptr));
    if (sessions_directory.empty())
    {
        UsageSnapshot snapshot;
        snapshot.error = L"CODEX_HOME and USERPROFILE are unavailable";
        snapshot.refreshed_at = now;
        return snapshot;
    }

    std::error_code error_code;
    if (!std::filesystem::is_directory(sessions_directory, error_code))
    {
        UsageSnapshot snapshot;
        snapshot.source_directory = sessions_directory.wstring();
        snapshot.error = L"Codex sessions directory was not found";
        snapshot.refreshed_at = now;
        return snapshot;
    }

    std::vector<RateLimitEvent> events;
    std::filesystem::recursive_directory_iterator iterator(
        sessions_directory,
        std::filesystem::directory_options::skip_permission_denied,
        error_code);
    const std::filesystem::recursive_directory_iterator end;
    for (; iterator != end; iterator.increment(error_code))
    {
        if (error_code)
        {
            error_code.clear();
            continue;
        }
        if (!iterator->is_regular_file(error_code) || iterator->path().extension() != L".jsonl")
            continue;
        const std::uintmax_t file_size = iterator->file_size(error_code);
        if (error_code || file_size > kMaximumSessionFileBytes)
        {
            error_code.clear();
            continue;
        }
        ParseSessionFile(iterator->path(), events);
    }

    UsageSnapshot snapshot = SelectCurrentUsage(events, now);
    snapshot.source_directory = sessions_directory.wstring();
    if (events.empty())
        snapshot.error = L"No Codex rate-limit events were found";
    return snapshot;
}
} // namespace codex_usage
