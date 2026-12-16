// Fuzzes hyprland-file-picker's command line (parsePickerOptions). The portal builds these
// arguments from the requesting application's FileChooser title, labels, filters and choices.
// Input: NUL-separated arguments. Parsed options are then rendered the way the UI does
// (stripMnemonics, escapeMarkup) and a result built from them is formatted (formatPickerResult).
#include "PickerOptions.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::string_view              input(reinterpret_cast<const char*>(data), size);
    std::vector<std::string_view> args;
    while (true) {
        const auto pos = input.find('\0');
        args.push_back(input.substr(0, pos));
        if (pos == std::string_view::npos)
            break;
        input.remove_prefix(pos + 1);
    }

    const auto options = parsePickerOptions(args);
    if (!options)
        return 0;

    (void)escapeMarkup(stripMnemonics(options->title));
    (void)escapeMarkup(stripMnemonics(options->acceptLabel));
    SPickerResult result;
    result.paths.push_back(options->folder / options->name);
    result.paths.push_back(options->folder);
    if (!options->filters.empty())
        result.filter = options->currentFilter;
    for (const auto& filter : options->filters)
        (void)escapeMarkup(stripMnemonics(filter.name));
    for (const auto& choice : options->choices) {
        (void)escapeMarkup(stripMnemonics(choice.label));
        for (const auto& opt : choice.options)
            (void)escapeMarkup(stripMnemonics(opt));
        result.choices.push_back(choice.initial);
    }
    (void)formatPickerResult(result);
    (void)pathToURI(options->folder);
    return 0;
}
