// Fuzzes hyprland-share-picker's region selector result parsing (parseRegion) against an
// output list decoded from the same input (parseOutputList), then formats the selection the
// picker writes to stdout. Input: <output list>\n<region result>.
#include "PickerData.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string_view input(reinterpret_cast<const char*>(data), size);
    const auto             nl = input.find('\n');
    if (nl == std::string_view::npos)
        return -1;

    const auto outputs   = parseOutputList(input.substr(0, nl));
    const auto selection = parseRegion(input.substr(nl + 1), outputs);
    if (selection) {
        (void)formatSelection(*selection, true);
        (void)formatSelection(*selection, false);
    }
    return 0;
}
