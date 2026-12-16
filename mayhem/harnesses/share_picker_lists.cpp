// Fuzzes the hyprland-share-picker list decoders. The portal daemon hands the picker its
// XDPH_{WINDOW,OUTPUT}_SHARING_LIST / XDPH_WORKSPACE_SHARING_LIST_V2/_V3 environment strings,
// built from window titles/classes and workspace names that any Wayland client controls.
// The first byte selects the decoder (as main.cpp selects by env var); the rest is the list.
#include "PickerData.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1)
        return -1;
    const uint8_t          selector = data[0];
    const std::string_view list(reinterpret_cast<const char*>(data + 1), size - 1);
    size_t                 total = 0;

    switch (selector % 4) {
        case 0:
            for (const auto& w : parseWindowList(list)) {
                total += escapeMarkup(w.title).size() + escapeMarkup(w.windowClass).size();
                total += formatSelection(SSelection{.type = SELECTION_WINDOW, .windowID = w.id}, selector & 0x80).size();
            }
            break;
        case 1:
            for (const auto& o : parseOutputList(list)) {
                total += escapeMarkup(o.name).size() + escapeMarkup(o.description).size();
                total += formatSelection(SSelection{.type = SELECTION_OUTPUT, .output = o.name}, selector & 0x80).size();
            }
            break;
        default: {
            const auto workspaces = (selector % 4 == 2) ? parseWorkspaceList(list) : parseWorkspaceListV3(list);
            for (const auto& ws : workspaces) {
                total += escapeMarkup(workspaceLabel(ws)).size();
                total += formatSelection(SSelection{.type = SELECTION_WORKSPACE, .workspaceID = ws.id}, selector & 0x80).size();
            }
            break;
        }
    }
    (void)total;
    return 0;
}
