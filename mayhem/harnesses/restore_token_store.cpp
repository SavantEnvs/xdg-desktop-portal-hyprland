// Fuzzes the screencopy restore-token store: the persistent token file
// ($XDG_DATA_HOME/xdg-desktop-portal-hyprland/screencopy-tokens) is loaded through hyprutils'
// CKVStateFile and an entry is decoded and validated when an application presents a token.
// Input: <36-byte token><app id>\n<token file contents>. The file is rewritten for every input
// in a per-process scratch directory (under $TMPDIR), so no state carries over between inputs.
#include "shared/RestoreTokenStore.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unistd.h>

static std::filesystem::path g_path;

static void initScratch() {
    const char* tmp  = std::getenv("TMPDIR");
    std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/xdph-tokens-XXXXXX";
    if (!mkdtemp(tmpl.data()))
        std::abort();
    g_path = std::filesystem::path(tmpl) / "store" / "tokens";
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (g_path.empty())
        initScratch();
    const std::string_view input(reinterpret_cast<const char*>(data), size);
    if (input.size() < 36)
        return -1;
    const std::string token{input.substr(0, 36)};
    const auto        rest = input.substr(36);
    const auto        nl   = rest.find('\n');
    if (nl == std::string_view::npos)
        return -1;
    const auto appID    = rest.substr(0, nl);
    const auto contents = rest.substr(nl + 1);

    std::error_code ec;
    std::filesystem::remove_all(g_path.parent_path(), ec);
    std::filesystem::create_directories(g_path.parent_path(), ec);
    {
        std::ofstream out(g_path, std::ios::binary | std::ios::trunc);
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    }

    CRestoreTokenStore store(g_path);
    (void)store.consume(token, appID);
    (void)store.consume(token, appID);

    // round-trip a valid grant through the (possibly fuzz-loaded) store
    const SRestoreData grant{.appID = std::string{appID}, .type = TYPE_OUTPUT, .output = "DP-1", .cursorMode = HIDDEN, .persistMode = 2};
    if (const auto issued = store.issue(grant))
        (void)store.consume(*issued, appID);
    return 0;
}
