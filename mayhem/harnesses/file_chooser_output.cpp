// Fuzzes the portal daemon's parsing of hyprland-file-picker's stdout ([URI]/[FILTER]/[CHOICE]
// lines) for a FileChooser request whose filters, choices and SaveFiles names come from the
// requesting application (parseFilePickerOutput), plus the file:// URI helpers it relies on.
#include "FileChooserData.hpp"

#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    FuzzedDataProvider  fdp(data, size);
    SFileChooserRequest request;
    request.method        = static_cast<eFileChooserMethod>(fdp.ConsumeIntegralInRange<uint8_t>(0, 2));
    request.multiple      = fdp.ConsumeBool();
    request.directory     = fdp.ConsumeBool();
    request.title         = fdp.ConsumeRandomLengthString(64);
    request.currentName   = fdp.ConsumeRandomLengthString(64);
    request.currentFolder = fdp.ConsumeRandomLengthString(64);

    const auto nFilters = fdp.ConsumeIntegralInRange<uint8_t>(0, 4);
    for (uint8_t i = 0; i < nFilters; i++) {
        SFileChooserFilter filter;
        filter.name       = fdp.ConsumeRandomLengthString(32);
        const auto nRules = fdp.ConsumeIntegralInRange<uint8_t>(0, 3);
        for (uint8_t r = 0; r < nRules; r++) {
            const auto kind = fdp.ConsumeIntegralInRange<uint32_t>(0, 2);
            filter.rules.emplace_back(kind, fdp.ConsumeRandomLengthString(32));
        }
        request.filters.push_back(std::move(filter));
    }
    if (!request.filters.empty() && fdp.ConsumeBool())
        request.currentFilter = request.filters[fdp.ConsumeIntegralInRange<size_t>(0, request.filters.size() - 1)];

    const auto nChoices = fdp.ConsumeIntegralInRange<uint8_t>(0, 3);
    for (uint8_t i = 0; i < nChoices; i++) {
        SFileChooserChoice choice;
        choice.id         = fdp.ConsumeRandomLengthString(16);
        choice.label      = fdp.ConsumeRandomLengthString(16);
        const auto nOpts  = fdp.ConsumeIntegralInRange<uint8_t>(0, 3);
        for (uint8_t o = 0; o < nOpts; o++) {
            auto id = fdp.ConsumeRandomLengthString(16);
            choice.options.emplace_back(std::move(id), fdp.ConsumeRandomLengthString(16));
        }
        choice.initial = fdp.ConsumeRandomLengthString(16);
        request.choices.push_back(std::move(choice));
    }
    const auto nFiles = fdp.ConsumeIntegralInRange<uint8_t>(0, 4);
    for (uint8_t i = 0; i < nFiles; i++)
        request.files.push_back(fdp.ConsumeRandomLengthString(64));

    const uint8_t salt   = fdp.ConsumeIntegral<uint8_t>();
    const auto    output = fdp.ConsumeRemainingBytesAsString();

    // deterministic stand-in for the filesystem: whether a path "exists" depends only on its hash and the salt
    const std::function<bool(const std::filesystem::path&)> exists = [salt](const std::filesystem::path& p) {
        return ((std::hash<std::string>{}(p.string()) ^ salt) & 3) == 0;
    };

    (void)buildFilePickerArgs(request);
    const auto response = parseFilePickerOutput(output, request, exists);
    if (response) {
        for (const auto& uri : response->uris) {
            if (const auto path = fileURIToPath(uri))
                (void)pathToFileURI(*path);
        }
    }
    if (const auto path = fileURIToPath(output))
        (void)pathToFileURI(*path);
    (void)uniqueFilePath("/nonexistent", request.currentName, exists);
    return 0;
}
