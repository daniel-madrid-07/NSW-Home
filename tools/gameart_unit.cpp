// The pictures of PC programs (src/gameart.cpp) on this system's paths: made-up Steam and
// Epic trees in a temporary folder, the image server as a file:// folder (NSWHOME_STEAMCDN),
// the tile composer, and the addresses that are refused. No network: an https address is
// only ever checked, never asked for. tools/gameart_test.sh is the full set, on Windows.
//   nswhome_gameart_test <scratch folder>
#include "gameart.h"
#include "gfx.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <vector>

static int fails = 0;
static void Check(bool ok, const char* what) {
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

static std::wstring W(const std::string& s) {
    return std::wstring(s.begin(), s.end());
}

static void Dirs(const std::string& path) {
    for (size_t at = 1; (at = path.find('/', at)) != std::string::npos; at++) mkdir(path.substr(0, at).c_str(), 0755);
    mkdir(path.c_str(), 0755);
}

static void Put(const std::string& file, const std::string& text) {
    Dirs(file.substr(0, file.rfind('/')));
    FILE* f = fopen(file.c_str(), "wb");
    if (!f) return;
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

// A plain picture of one colour, w x h, as PNG.
static void Picture(const std::string& file, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    Dirs(file.substr(0, file.rfind('/')));
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4);
    for (size_t i = 0; i < px.size(); i += 4) px[i] = r, px[i + 1] = g, px[i + 2] = b, px[i + 3] = 255;
    gfx::SavePixelsPng(W(file), w, h, px);
}

static bool Near(const std::vector<uint8_t>& px, int side, int x, int y, int r, int g, int b, int tol = 12) {
    const uint8_t* p = &px[(static_cast<size_t>(y) * side + x) * 4];
    return abs(p[0] - r) <= tol && abs(p[1] - g) <= tol && abs(p[2] - b) <= tol;
}

static bool TileAt(const std::string& png, int x, int y, int r, int g, int b) {
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    return gfx::LoadPixels(W(png), 0, w, h, px) && w == art::kTileSide && h == art::kTileSide && Near(px, w, x, y, r, g, b);
}

int main(int argc, char** argv) {
    const std::string t = argc > 1 ? argv[1] : "/tmp/nswhome_gameart_unit";
    std::string clean = "rm -rf '" + t + "'";
    if (system(clean.c_str()) != 0) return 2;
    Dirs(t);

    printf("composing\n");
    {
        std::vector<uint8_t> tall(200 * 300 * 4, 0), out;
        for (size_t i = 0; i < tall.size(); i += 4) tall[i] = 200, tall[i + 1] = 30, tall[i + 2] = 30, tall[i + 3] = 255;
        Check(art::ComposeTilePixels(200, 300, tall, art::Kind::Cover, 256, out) && out.size() == 256u * 256 * 4, "a square of the size asked");
        Check(Near(out, 256, 128, 128, 200, 30, 30), "the picture whole in the middle");
        Check(Near(out, 256, 8, 128, 124, 19, 19, 30), "the sides: itself, darkened");
        std::vector<uint8_t> icon(64 * 64 * 4, 0);
        for (int y = 16; y < 48; y++)
            for (int x = 16; x < 48; x++) {
                uint8_t* p = &icon[(static_cast<size_t>(y) * 64 + x) * 4];
                p[0] = 30, p[1] = 200, p[2] = 30, p[3] = 255;
            }
        Check(art::ComposeTilePixels(64, 64, icon, art::Kind::Icon, 256, out) && Near(out, 256, 128, 128, 30, 200, 30),
              "an icon in the middle");
        Check(out[3] == 255 && out[0] < 60, "on a dark ground of its own colour, no transparency left");
    }

    printf("Steam\n");
    const std::string steam = t + "/home/.local/share/Steam";
    const std::string apps = steam + "/steamapps";
    Put(steam + "/steam.sh", "");
    Put(apps + "/appmanifest_100.acf",
        "\"AppState\"\n{\n\t\"appid\"\t\t\"100\"\n\t\"name\"\t\t\"Alpha\"\n\t\"installdir\"\t\t\"Alpha Game\"\n}\n");
    Put(apps + "/appmanifest_400.acf", "\"AppState\"\n{\n\t\"appid\"\t\t\"400\"\n\t\"installdir\"\t\t\"Delta\"\n}\n");
    Put(apps + "/common/Alpha Game/alpha.x86_64", "");
    Put(apps + "/common/Delta/bin/delta", "");
    Picture(steam + "/appcache/librarycache/100/library_600x900.png", 60, 90, 200, 30, 30);
    setenv("HOME", (t + "/home").c_str(), 1);
    art::SteamApp a;
    Check(art::SteamAppOf(W(apps + "/common/Alpha Game/alpha.x86_64"), a) && a.appid == "100", "the app id from the manifest");
    std::wstring where = W(steam);
    for (wchar_t& c : where)
        if (c == L'/') c = L'\\'; // (paths are kept the Windows way, as everywhere in the shared code)
    Check(a.steam == where, "Steam found: the library's own folder");
    Check(!art::SteamAppOf(W(t + "/elsewhere/alpha.x86_64"), a), "not in a library: not Steam's");
    // (the cache's real names are .jpg; a PNG stands in, read by its contents)
    Put(steam + "/appcache/librarycache/100/library_600x900.jpg", "");
    rename((steam + "/appcache/librarycache/100/library_600x900.png").c_str(),
           (steam + "/appcache/librarycache/100/library_600x900.jpg").c_str());
    std::string how;
    Check(art::MakeProgramTile(W(apps + "/common/Alpha Game/alpha.x86_64"), W(t + "/alpha.png"), W(t + "/fetch"), how) &&
              how == "steam:100",
          "the tile from the library cache");
    Check(TileAt(t + "/alpha.png", 256, 256, 200, 30, 30), "its picture");
    Picture(t + "/cdn/400/library_600x900.jpg", 60, 90, 230, 200, 20);
    setenv("NSWHOME_STEAMCDN", ("file://" + t + "/cdn").c_str(), 1);
    Check(art::MakeProgramTile(W(apps + "/common/Delta/bin/delta"), W(t + "/delta.png"), W(t + "/fetch"), how) && how == "steam:400",
          "not cached: from the image server");
    Check(TileAt(t + "/delta.png", 256, 256, 230, 200, 20), "its picture");
    unsetenv("NSWHOME_STEAMCDN");

    printf("Epic\n");
    const std::string data = t + "/pd/Epic/EpicGamesLauncher/Data";
    setenv("ProgramData", (t + "/pd").c_str(), 1);
    Put(data + "/Manifests/K.item", "{\"DisplayName\": \"Kappa\", \"InstallLocation\": \"" + t +
                                        "/epic/Kappa\", \"CatalogNamespace\": \"ns1\", \"CatalogItemId\": \"cat1\", "
                                        "\"AppName\": \"KappaApp\", \"bRequiresAuth\": true}");
    Put(t + "/epic/Kappa/Binaries/kappa", "");
    Picture(t + "/img/tall.jpg", 120, 160, 250, 130, 20);
    // base64 of [{"id":"cat1","namespace":"ns1","keyImages":[{"type":"DieselGameBoxTall","url":"file://<t>/img/tall.jpg"}]}]
    const std::string json = "[{\"id\":\"cat1\",\"namespace\":\"ns1\",\"keyImages\":[{\"type\":\"Thumbnail\",\"url\":\"https://x.example/a.jpg\"},"
                             "{\"type\":\"DieselGameBoxTall\",\"url\":\"file://" + t + "/img/tall.jpg\"}]}]";
    static const char* digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string b64;
    for (size_t i = 0; i < json.size(); i += 3) {
        const unsigned v = static_cast<unsigned char>(json[i]) << 16 | (i + 1 < json.size() ? static_cast<unsigned char>(json[i + 1]) << 8 : 0) |
                           (i + 2 < json.size() ? static_cast<unsigned char>(json[i + 2]) : 0);
        b64 += digits[v >> 18 & 63];
        b64 += digits[v >> 12 & 63];
        b64 += i + 1 < json.size() ? digits[v >> 6 & 63] : '=';
        b64 += i + 2 < json.size() ? digits[v & 63] : '=';
    }
    Put(data + "/Catalog/catcache.bin", b64);
    art::EpicApp e;
    Check(art::EpicAppOf(W(t + "/epic/Kappa/Binaries/kappa"), e) && e.appName == "KappaApp" && e.requiresAuth, "the manifest that holds it");
    Check(art::EpicLaunchUrl(e) == L"com.epicgames.launcher://apps/ns1%3Acat1%3AKappaApp?action=launch&silent=true", "the launcher's address");
    const std::vector<std::string> urls = art::EpicImageUrls(e);
    Check(urls.size() == 2 && urls[0].rfind("file://", 0) == 0, "the tall box first, from the catalog");
    Check(art::MakeProgramTile(W(t + "/epic/Kappa/Binaries/kappa"), W(t + "/kappa.png"), W(t + "/fetch"), how) && how == "epic:cat1",
          "the tile from the catalog's picture");
    Check(TileAt(t + "/kappa.png", 256, 256, 250, 130, 20), "its picture");

    printf("addresses\n");
    Check(art::AllowedUrl("https://cdn.cloudflare.steamstatic.com/steam/apps/1/header.jpg"), "Steam's image server");
    Check(art::AllowedUrl("https://cdn1.epicgames.com/offer/x/y.jpg"), "Epic's image server");
    Check(art::AllowedUrl("https://cdn2.steamgriddb.com/grid/cover.png"), "SteamGridDB's image server");
    Check(!art::AllowedUrl("http://cdn1.epicgames.com/x.jpg"), "not plain http");
    Check(!art::AllowedUrl("https://evil.example.com/x.jpg"), "not another host");
    Check(!art::AllowedUrl("https://cdn2.steamgriddb.com.evil.example/x.jpg"), "not a lookalike SteamGridDB host");
    Check(!art::AllowedUrl("https://cdn1.epicgames.com/a'b.jpg"), "not odd characters");
    Check(art::Fetch("https://evil.example.com/x.jpg", W(t + "/x.jpg")) == "REFUSED", "refused before anything is asked");

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
