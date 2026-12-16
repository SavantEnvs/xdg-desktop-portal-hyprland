// Fuzzes hyprland-file-picker's shell-glob matcher. Patterns come from the requesting
// application's FileChooser filters, text from file names on disk.
// Input: byte 0 = case-sensitive flag, then <pattern>\0<text>.
#include "Glob.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 1)
        return -1;
    const bool             caseSensitive = data[0] & 1;
    const std::string_view rest(reinterpret_cast<const char*>(data + 1), size - 1);
    const auto             nul     = rest.find('\0');
    const auto             pattern = rest.substr(0, nul);
    const auto             text    = nul == std::string_view::npos ? std::string_view{} : rest.substr(nul + 1);
    (void)globMatch(pattern, text, caseSensitive);
    return 0;
}
