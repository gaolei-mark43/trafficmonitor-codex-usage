#include "CodexUsageReader.h"
#include "PluginInterface.h"

#include <Windows.h>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
void Expect(const bool condition, const char* message)
{
    if (!condition)
    {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}

bool Near(const double left, const double right)
{
    return std::fabs(left - right) < 0.001;
}
} // namespace

int main(const int argc, char** argv)
{
    using namespace codex_usage;
    constexpr std::int64_t now = 1'900'000'000;

    RateLimitEvent new_schema;
    const std::string new_schema_line =
        R"({"timestamp":"2026-07-21T02:33:57.545Z","type":"event_msg","payload":{"type":"token_count","rate_limits":{"primary":{"used_percent":81.0,"window_minutes":10080,"resets_at":1900500000},"secondary":null}}})";
    Expect(ParseRateLimitEvent(new_schema_line, new_schema), "new schema parses");
    UsageSnapshot current = SelectCurrentUsage({ new_schema }, now);
    Expect(!current.five_hours.available, "new schema does not mislabel 7d as 5h");
    Expect(current.seven_days.available && Near(current.seven_days.used_percent, 81.0), "10080 minutes maps to 7d");

    RateLimitEvent old_schema;
    const std::string old_schema_line =
        R"({"timestamp":"2026-07-10T00:00:00.000Z","type":"event_msg","payload":{"type":"token_count","rate_limits":{"primary":{"used_percent":22.0,"window_minutes":300,"reset_at":1900001000},"secondary":{"used_percent":30.0,"window_minutes":10080,"reset_at":1900400000}}}})";
    Expect(ParseRateLimitEvent(old_schema_line, old_schema), "old schema parses");
    UsageSnapshot old = SelectCurrentUsage({ old_schema }, now);
    Expect(old.five_hours.available && Near(old.five_hours.used_percent, 22.0), "300 minutes maps to 5h");
    Expect(old.seven_days.available && Near(old.seven_days.used_percent, 30.0), "secondary 10080 maps to 7d");

    RateLimitEvent expired;
    const std::string expired_line =
        R"({"timestamp":"2026-07-01T00:00:00.000Z","type":"event_msg","payload":{"type":"token_count","rate_limits":{"primary":{"used_percent":99.0,"window_minutes":300,"reset_at":1899999999}}}})";
    Expect(ParseRateLimitEvent(expired_line, expired), "expired schema parses");
    UsageSnapshot no_stale_fill = SelectCurrentUsage({ expired, new_schema }, now);
    Expect(!no_stale_fill.five_hours.available, "expired 5h is not used as fallback");

    RateLimitEvent remaining;
    const std::string remaining_line =
        R"({"timestamp":"2026-07-21T03:00:00.000Z","type":"event_msg","payload":{"type":"token_count","rate_limits":{"primary":{"remaining_percent":19.0,"window_minutes":10080,"reset_at":1900500000}}}})";
    Expect(ParseRateLimitEvent(remaining_line, remaining), "remaining schema parses");
    Expect(Near(remaining.metrics.front().used_percent, 81.0), "remaining percent converts to used percent");

    RateLimitEvent rejected;
    const std::string embedded_text =
        R"({"timestamp":"2026-07-21T03:00:00.000Z","type":"response_item","payload":{"type":"message","text":"rate_limits primary window_minutes"}})";
    Expect(!ParseRateLimitEvent(embedded_text, rejected), "non-token-count content is rejected");

    std::cout << "All Codex usage reader tests passed.\n";
    if (argc > 1 && std::string(argv[1]) == "--live")
    {
        const UsageSnapshot live = ReadCurrentUsage();
        std::cout << "Live parsed events: " << live.parsed_events << '\n';
        std::cout << "Live 5h available: " << (live.five_hours.available ? "yes" : "no") << '\n';
        if (live.five_hours.available)
            std::cout << "Live 5h used: " << live.five_hours.used_percent << "%\n";
        std::cout << "Live 7d available: " << (live.seven_days.available ? "yes" : "no") << '\n';
        if (live.seven_days.available)
            std::cout << "Live 7d used: " << live.seven_days.used_percent << "%\n";
        if (!live.error.empty())
            std::wcerr << L"Live reader note: " << live.error << L'\n';
    }
    if (argc > 2 && std::string(argv[1]) == "--plugin")
    {
        const std::string dll_path_utf8(argv[2]);
        const int wide_length = MultiByteToWideChar(CP_UTF8, 0, dll_path_utf8.c_str(), -1, nullptr, 0);
        Expect(wide_length > 1, "plugin path converts to UTF-16");
        std::wstring dll_path(static_cast<std::size_t>(wide_length), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, dll_path_utf8.c_str(), -1, dll_path.data(), wide_length);
        dll_path.resize(static_cast<std::size_t>(wide_length - 1));
        const HMODULE module = LoadLibraryW(dll_path.c_str());
        Expect(module != nullptr, "plugin DLL loads");
        using GetPlugin = ITMPlugin* (*)();
        const auto get_plugin = reinterpret_cast<GetPlugin>(GetProcAddress(module, "TMPluginGetInstance"));
        Expect(get_plugin != nullptr, "TMPluginGetInstance is exported");
        ITMPlugin* plugin = get_plugin();
        Expect(plugin != nullptr && plugin->GetAPIVersion() == 7, "plugin API version is 7");
        plugin->DataRequired();
        Expect(plugin->GetItem(0) != nullptr && plugin->GetItem(1) != nullptr && plugin->GetItem(2) == nullptr, "plugin exposes exactly two items");
        std::wcout << L"Plugin C5H: " << plugin->GetItem(0)->GetItemValueText() << L'\n';
        std::wcout << L"Plugin C7D: " << plugin->GetItem(1)->GetItemValueText() << L'\n';
    }
    return 0;
}
