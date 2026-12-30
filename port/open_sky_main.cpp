// One executable for Nexus, Nine Breaker and Last Raven: the disc it's given decides which one runs.

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "games.h"
#include "ps2host/disc.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"

namespace {

const std::vector<const open_sky::Game*>& Games() {
    static const std::vector<const open_sky::Game*> games = {
#ifdef OPEN_SKY_HAS_ACNX
        &open_sky::kNexusEvolution, &open_sky::kNexusRevolution,
#endif
#ifdef OPEN_SKY_HAS_ACNB
        &open_sky::kNineBreaker,
#endif
#ifdef OPEN_SKY_HAS_ACLR
        &open_sky::kLastRaven,
#endif
    };
    return games;
}

const open_sky::Game* GameOnDisc(const std::string& image, std::string* problem) {
    ps2host::Disc disc;
    if (!disc.Open(image)) {
        *problem = "can't be read as a disc image";
        return nullptr;
    }
    *problem = "isn't a disc of a game in this build";
    for (const open_sky::Game* game : Games()) {
        std::string why;
        if (disc.VerifyBootExecutable(game->executable, game->sha256, &why)) return game;
        // the right game but a dump that doesn't match says more than "not a disc of ours"
        if (disc.VerifyBootExecutable(game->executable, "", nullptr)) *problem = why;
    }
    return nullptr;
}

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
    if (image.empty()) {
        std::fprintf(stderr, "Open Sky %s\nusage: open-sky --disc <your disc image> [options]\n\nGames in this build:\n",
                     OPEN_SKY_VERSION);
        for (const open_sky::Game* game : Games()) std::fprintf(stderr, "  %s  %s\n", game->executable, game->title);
        return 2;
    }

    std::string problem;
    const open_sky::Game* game = GameOnDisc(image, &problem);
    if (!game) {
        std::fprintf(stderr, "[open-sky] %s %s\n", image.c_str(), problem.c_str());
        return 65;
    }

    const std::filesystem::path data = DataFolder();
    std::error_code error;
    std::filesystem::create_directories(data, error);
    ps2host::LoadSettings((data / "pc_settings.ini").string());
    ps2host::SetGameTitle(game->title);
    ps2host::SetGameIdentity(game->title, OPEN_SKY_VERSION, game->executable, game->sha256, data.string());
    ps2host::RegisterFunctions(game->functions, game->function_count);
    ps2host::RegisterOverlays(game->overlays, game->overlay_count);
    game->register_overrides();
    std::fprintf(stderr, "[open-sky] %s\n", game->title);

    // just a disc means someone wants to play
    if (args.size() == 3)
        args.insert(args.end(), {"--memcard", (data / "memcard").string(), "--window", "--gpu", "--audio",
                                 "--timeout", "315360000"});
    std::vector<char*> pointers;
    for (std::string& arg : args) pointers.push_back(arg.data());
    pointers.push_back(nullptr);
    return ps2host::Main(int(args.size()), pointers.data());
}
