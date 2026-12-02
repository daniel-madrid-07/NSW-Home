// Pictures for games that bring none of their own: a PC program added by hand
// gets the square tile a console game has, from what the store it came from
// keeps of it (Steam's library cache, Epic's catalog), from the store's public
// image servers when that is not on this PC, and from the program's own icon
// as the last resort. Custom programs may also search SteamGridDB using the
// user's optional local API key. Nothing of a store's is ever written: its
// folders are only read. Everything here may run on any thread (nothing of the
// drawing's or of `cfg` is touched) and blocks: it is meant for a worker.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace art {

// A program in a Steam library (<library>\steamapps\common\<installdir>\...):
// its app id from the library's appmanifest_<appid>.acf, and the Steam install
// whose appcache holds its pictures (the manifest's LauncherPath, the library
// itself, the registry's or the usual places). False when it is not one.
struct SteamApp {
    std::string appid;
    std::wstring name, library, steam;
};
bool SteamAppOf(const std::wstring& exe, SteamApp& out);
// Steam's own copy of one of the app's library pictures ("library_600x900.jpg",
// "header.jpg", "library_hero.jpg", "logo.png") in either layout of its cache
// (librarycache\<appid>\[<hash>\]<file>, or librarycache\<appid>_<file>), or "".
std::wstring SteamCached(const SteamApp& app, const std::string& file);
// Where Steam's image server keeps it (NSWHOME_STEAMCDN replaces the server's
// address, for the tests: a file:// folder).
std::string SteamImageUrl(const std::string& appid, const std::string& file);

// A program installed by the Epic Games Launcher: the manifest (the *.item files
// of Data\Manifests under %ProgramData%\Epic\EpicGamesLauncher) whose
// InstallLocation holds it. `requiresAuth`: the manifest says the game needs the launcher to start.
struct EpicApp {
    std::string ns, catalogItemId, appName;
    std::wstring name, installDir;
    bool requiresAuth = false;
};
bool EpicAppOf(const std::wstring& exe, EpicApp& out);
// The launcher's address that starts it (com.epicgames.launcher://apps/...).
std::wstring EpicLaunchUrl(const EpicApp& app);
// The game's pictures in the launcher's catalog cache (Data\Catalog\catcache.bin),
// best for a tile first: the tall box, the wide box, the thumbnail.
std::vector<std::string> EpicImageUrls(const EpicApp& app);

struct SteamGridGame {
    std::string id;
    std::wstring name;
};
struct SteamGridImage {
    std::string url;
    std::string thumb;
    std::string id;
    int width = 0, height = 0;
};
// SteamGridDB searches use the user's local API key. Both calls are intended
// for a worker thread and return an error string, or "" with their results.
std::string SteamGridGames(const std::wstring& name, const std::string& apiKey, std::vector<SteamGridGame>& out);
std::string SteamGridImages(const std::string& gameId, const std::string& apiKey, int resolution,
                            std::vector<SteamGridImage>& out);

// Whether a picture may be fetched from there: https on the stores' public image
// servers, or a file:// address. Nothing else is ever asked for.
bool AllowedUrl(const std::string& url);
// One picture into `outFile` (made first under another name, then moved).
// "" or an error: "REFUSED" (not an allowed address), "OFFLINE" (no answer:
// worth another try later), "MISSING" (the server has none), "IO".
std::string Fetch(const std::string& url, const std::wstring& outFile);

// Square tiles, `side` pixels, written as PNG.
//   Cover: the picture whole in the middle (a box, a capsule, a banner), the
//          rest of the square filled with itself, blurred and darkened.
//   Icon:  a program's icon (a shape on nothing) in the middle, on a ground of
//          its own colours.
//   `logo`: drawn over the lower part (a picture with no title on it).
enum class Kind { Cover, Icon };
bool ComposeTile(const std::wstring& image, Kind kind, int side, const std::wstring& outPng, const std::wstring& logo = {});
// The same from pixels in memory (four bytes each, red green blue alpha).
bool ComposeTilePixels(int w, int h, const std::vector<uint8_t>& rgba, Kind kind, int side, std::vector<uint8_t>& out);

// A program's own icon at the largest size it carries, with its transparency
// (Windows; false elsewhere and for a program that has none).
bool ExeIcon(const std::wstring& exe, int& side, std::vector<uint8_t>& rgba);

// The whole search for one program: Steam (cache, then server), Epic (catalog,
// server), its own icon. Writes `outPng` (kTileSide square) when something was
// found. `how`: what made it ("steam:<appid>", "epic:<catalog id>", "icon"),
// with "-retry" after "icon" when a store's picture could not be fetched for
// want of an answer (worth another try once online). `scratch`: a folder of
// NSW-Home's own for the downloads (emptied of them after).
constexpr int kTileSide = 512;
bool MakeProgramTile(const std::wstring& exe, const std::wstring& outPng, const std::wstring& scratch, std::string& how);

} // namespace art
