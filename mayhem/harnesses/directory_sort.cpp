// Fuzzes hyprland-file-picker's handling of directory entry names: natural-order sorting
// (sortEntries / naturalCompare) and Dolphin-style type-ahead search (CQuickSearch,
// findQuickSearchMatch). Input: a query line, then one file name per line; a name prefixed
// with '/' is a directory, a leading '.' makes it hidden as the picker does.
// '\b' in the query is a backspace. A fixed clock keeps results independent of host speed.
#include "Directory.hpp"
#include "QuickSearch.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string_view input(reinterpret_cast<const char*>(data), size);
    const auto       nl = input.find('\n');
    if (nl == std::string_view::npos)
        return -1;
    const auto query = input.substr(0, nl);
    input.remove_prefix(nl + 1);

    std::vector<SFileEntry> entries;
    while (!input.empty() && entries.size() < 256) {
        const auto       pos  = input.find('\n');
        std::string_view name = input.substr(0, pos);
        input.remove_prefix(pos == std::string_view::npos ? input.size() : pos + 1);
        SFileEntry entry;
        if (name.starts_with('/')) {
            entry.directory = true;
            name.remove_prefix(1);
        }
        entry.hidden = name.starts_with('.');
        entry.name   = std::string{name};
        entries.push_back(std::move(entry));
    }

    for (size_t i = 0; i + 1 < entries.size(); i++)
        (void)naturalCompare(entries[i].name, entries[i + 1].name);
    sortEntries(entries, "/nonexistent", SSortOrder{.key = SORT_NAME, .descending = query.size() % 2 == 1});

    (void)findQuickSearchMatch(entries, query, query.size());
    CQuickSearch                          search;
    const CQuickSearch::Clock::time_point now{};
    std::optional<size_t>                 current;
    for (size_t i = 0; i < query.size(); i++) {
        if (query[i] == '\b')
            current = search.backspace(entries, current, now);
        else
            current = search.type(query.substr(i, 1), entries, current, now);
    }
    (void)search.query();
    return 0;
}
