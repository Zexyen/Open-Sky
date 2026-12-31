// One executable for Nexus, Nine Breaker and Last Raven: the disc it's given decides which one runs, and without one
// the launcher asks.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "games.h"
#include "ps2host/disc.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"

namespace open_sky {

const std::vector<const Game*>& Games() {
    static const std::vector<const Game*> games = {
#ifdef OPEN_SKY_HAS_ACNX
        &kNexusEvolution, &kNexusRevolution,
#endif
#ifdef OPEN_SKY_HAS_ACNB
        &kNineBreaker,
#endif
#ifdef OPEN_SKY_HAS_ACLR
        &kLastRaven,
#endif
    };
    return games;
}

const Game* GameOnDisc(const std::string& image, std::string* problem) {
    ps2host::Disc disc;
    if (!disc.Open(image)) {
        *problem = "can't be read as a disc image";
        return nullptr;
    }
    *problem = "isn't a disc of a game in this build";
    for (const Game* game : Games()) {
        std::string why;
        if (disc.VerifyBootExecutable(game->executable, game->sha256, &why)) return game;
        // the right game but a dump that doesn't match says more than "not a disc of ours"
        if (disc.VerifyBootExecutable(game->executable, "", nullptr)) *problem = "doesn't match: " + why;
    }
    return nullptr;
}

void Activate(const Game& game, const std::string& data) {
    ps2host::SetGameTitle(game.title);
    ps2host::SetGameIdentity(game.title, OPEN_SKY_VERSION, game.executable, game.sha256, data);
    ps2host::RegisterFunctions(game.functions, game.function_count);
    ps2host::RegisterOverlays(game.overlays, game.overlay_count);
    game.register_overrides();
    std::fprintf(stderr, "[open-sky] %s\n", game.title);
}

}  // namespace open_sky

namespace {

std::filesystem::path DataFolder() {
    const char* xdg = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");
    std::filesystem::path base = xdg && *xdg ? std::filesystem::path(xdg)
                                 : home      ? std::filesystem::path(home) / ".local" / "share"
                                             : std::filesystem::current_path();
    return base / "open-sky";
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv, argv + argc);
    std::string image;
    for (std::size_t i = 1; i + 1 < args.size(); ++i)
        if (args[i] == "--disc") image = args[i + 1];
    if (image.empty() && args.size() > 1) {
        std::fprintf(stderr,
                     "Open Sky %s\nusage: open-sky                                      the launcher\n"
                     "       open-sky --disc <your disc image> [options]\n\nGames in this build:\n",
                     OPEN_SKY_VERSION);
        for (const open_sky::Game* game : open_sky::Games())
            std::fprintf(stderr, "  %s  %s\n", game->executable, game->title);
        return 2;
    }

    const open_sky::Game* game = nullptr;
    if (!image.empty()) {
        std::string problem;
        game = open_sky::GameOnDisc(image, &problem);
        if (!game) {
            std::fprintf(stderr, "[open-sky] %s %s\n", image.c_str(), problem.c_str());
            return 65;
        }
    }

    const std::filesystem::path data = DataFolder();
    std::error_code error;
    std::filesystem::create_directories(data, error);
    ps2host::LoadSettings((data / "pc_settings.ini").string());
    open_sky::AddSettingsPanel();
    // the launcher or just a disc means someone wants to play
    const bool play = !game || args.size() == 3;
    if (game) {
        open_sky::Activate(*game, data.string());
    } else {
        const std::string program = std::filesystem::read_symlink("/proc/self/exe", error).parent_path().string();
        if (const char* folder = std::getenv("OPEN_SKY_DUMP_SCREENS"))
            return open_sky::DumpLauncher(folder, data.string(), program) && open_sky::DumpSettingsPanel(folder) ? 0 : 1;
        ps2host::SetGameTitle("Open Sky");
        ps2host::SetGameIdentity("Open Sky", OPEN_SKY_VERSION, "", "", data.string(), program);
        ps2host::SetCustomLauncher({&open_sky::RunLauncher});
        args.push_back("--launcher");
    }
    if (play)
        args.insert(args.end(), {"--memcard", (data / "memcard").string(), "--window", "--audio", "--timeout", "315360000"});
    // The engine can draw without a graphics card, but far too slowly to play. --gpu-shadow still compares the two.
    if (std::none_of(args.begin(), args.end(), [](const std::string& arg) { return arg.rfind("--gpu", 0) == 0; }))
        args.push_back("--gpu");
    ps2host::SetGpuRequired(true);
    std::vector<char*> pointers;
    for (std::string& arg : args) pointers.push_back(arg.data());
    pointers.push_back(nullptr);
    return ps2host::Main(int(args.size()), pointers.data());
}
