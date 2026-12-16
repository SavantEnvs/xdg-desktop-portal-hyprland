// Fuzzes hyprland-file-picker's ~/.config/user-dirs.dirs parser (parseUserDirs).
#include "Places.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string_view input(reinterpret_cast<const char*>(data), size);
    size_t                 total = 0;
    for (const auto& [key, path] : parseUserDirs(input, "/home/fuzz"))
        total += key.size() + path.string().size();
    (void)total;
    return 0;
}
