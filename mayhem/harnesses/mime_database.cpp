// Fuzzes hyprland-file-picker's shared-mime-info parsers (globs2, aliases, subclasses,
// generic-icons) and the lookups the picker runs on them: typeForName on a file name, isA
// across the alias/subclass graph, iconsForType, and matchesFilter with app-supplied rules.
#include "MimeDatabase.hpp"
#include "PickerOptions.hpp"

#include <fuzzer/FuzzedDataProvider.h>

#include <cstddef>
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    FuzzedDataProvider fdp(data, size);
    CMimeDatabase      db;
    db.parseGlobs(fdp.ConsumeRandomLengthString(4096));
    db.parseAliases(fdp.ConsumeRandomLengthString(2048));
    db.parseSubclasses(fdp.ConsumeRandomLengthString(2048));
    db.parseGenericIcons(fdp.ConsumeRandomLengthString(2048));

    const auto name   = fdp.ConsumeRandomLengthString(256);
    const auto type   = fdp.ConsumeRandomLengthString(128);
    const auto parent = fdp.ConsumeRandomLengthString(128);

    const auto found = db.typeForName(name);
    (void)db.isA(found, parent);
    (void)db.isA(type, parent);
    (void)db.iconsForType(type);
    (void)db.iconsForType(found);

    SFilter filter;
    filter.name       = "fuzz";
    const auto nRules = fdp.ConsumeIntegralInRange<uint8_t>(0, 4);
    for (uint8_t i = 0; i < nRules; i++) {
        const bool mime = fdp.ConsumeBool();
        filter.rules.push_back(SFilterRule{.mime = mime, .pattern = fdp.ConsumeRandomLengthString(64)});
    }
    (void)matchesFilter(filter, name, db);
    return 0;
}
