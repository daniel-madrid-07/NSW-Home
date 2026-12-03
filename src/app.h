// Shared state and the interfaces between the modules:
//   data.cpp  settings, emulator detection, game library
//   ui.cpp    screens and drawing
//   main.cpp  window, input, emulator process control
#pragma once
#include <windows.h>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "gfx.h"
#include "pads.h"

std::wstring Widen(const std::string& s);
std::string Narrow(const std::wstring& s);

// ---- data -----------------------------------------------------------------

struct EmuDef {
    const char* id;
    const wchar_t* label;
    std::vector<const wchar_t*> exes;
    const wchar_t* argsFmt; // one %s = quoted game path
    const wchar_t* dataDir; // folder name under %APPDATA%
    const wchar_t* keysSub; // subfolder holding prod.keys
    const wchar_t* profileFmt; // optional, one %s = quoted user name; goes before argsFmt
    // Class-name prefix of the child window the emulator only shows while a
    // game is actually rendering; nullptr when there is no such signal.
    // With a leading '>': a window of that class at least three levels below
    // the main window (see GameRendering).
    const wchar_t* readyChild;
    // 'r': Ryujinx and its forks (Config.json, Profiles.json, data in
    // "portable" beside the program or the shared Ryujinx folder).
    // 'y': the yuzu family (qt-config.ini, profiles.dat, data in "user"
    // beside the program or a folder of its own name).
    char family;
};
// The kinds of emulator NSW-Home knows. What is configured are installs (see
// "installs" in data.cpp): the first of a kind under the kind's id, any other
// under an id of its own ("eden.2", "custom.1") with a description made at run
// time. FindEmu gives either; a pointer it returned stays valid for the run.
extern const std::vector<EmuDef> kEmus;
const EmuDef* FindEmu(const std::string& id);
// Every description there is, configured or not: the table in its order, each
// kind followed by its further installs, then the programs added by hand.
std::vector<const EmuDef*> EmuDefs();
// The kind an install behaves as: "eden" for "eden.2"; for a program added by
// hand, the emulator it was said to be based on ("yuzu", "ryujinx").
std::string EmuKind(const std::string& id);
// A program the table does not know, added by hand.
bool EmuIsCustom(const std::string& id);
// What an install is called in the menu (the kind's name until it is given
// another); empty for an id nothing answers to.
std::wstring EmuName(const std::string& id);
// The configured installs in the order the lists of choices show them: the
// kinds by their ids (the order such a list always had with one install of
// each), a kind's further installs after its first, programs added by hand last.
std::vector<std::string> ConfiguredEmus();
// The emulator used where the default one is not configured (any more): the
// first configured one in the order of EmuDefs. A start, the pages of the
// emulator's settings and the lists all take this one. "" when there is none.
std::string FallbackEmu();
// Some install of that kind is configured (programs added by hand not counted).
bool EmuKindConfigured(const std::string& kind);
// The id of the configured install whose program is that file; "" if none.
std::string EmulatorWithExe(const std::wstring& exe);
// Whether that install opens a compressed dump of kind `packed`, or a NUP or NX
// container (Game::packed): 1 yes, 0 no, -1 not known (then a start is tried: the
// emulator says so itself).
int EmuOpensPacked(const std::string& id, int packed);
// The names of the emulators of the table that do ("Lichii"), for a message.
std::wstring PackedOpeners(int packed);

struct Played {
    std::string last; // ISO 8601 UTC
    uint64_t seconds = 0;
};

// A player. `id` is the user's own 128-bit ID (hex): play time and the picture
// are kept under it, and so is the profile NSW-Home makes for the user in an
// emulator. `name` may be empty: a user who chose no nickname. `emu` names, per
// emulator id, the profile of the emulator's own that this user stands for
// (see "which of an emulator's profiles a user is" in data.cpp for the rule).
struct User {
    std::string id;
    std::wstring name;
    std::map<std::string, std::string> emu;
    // Twelve decimal digits, made with the user and never changed; shown as
    // NH-1234-5678-9012. Kept and shown only: nothing of it goes to an emulator.
    std::string friendCode;
};

// A game that is an ordinary program of this system (a native port), added by
// the user one by one. `id` is "pc:" and a number made from the program's path.
struct PcGame {
    std::string id;
    std::wstring exe, name;
    std::wstring args; // extra words for its command line, put after the program's quoted path as typed (SetPcGameArgs)
    // A Microsoft Store (packaged) app or game: its Application User Model ID
    // ("<package family>!<app>"); `exe` is then "shell:AppsFolder\<aumid>". Windows only.
    std::wstring aumid;
    // What made its picture (PcIconFile; see art::MakeProgramTile): "steam:<appid>",
    // "epic:<catalog id>", "icon", "store"; "icon-retry" / "retry" when a store's
    // picture could not be fetched and is to be tried again. Empty: not known
    // (a picture made before this was kept, or none yet).
    std::string art;
    // How it starts when it is an Epic Games Launcher game: "epic" through the
    // launcher, "direct" its program itself; empty: as its manifest says it needs.
    std::string launcher;
};

// A group of software (issue #23), as the console has them since 14.0: a name
// and references to games, in the order they were added. A game can be in
// several groups and stays in the main list; a member the library does not
// have (a folder that is offline) is kept, and only not shown.
struct Group {
    std::string id, created;
    std::wstring name;
    std::vector<std::string> members; // game ids
};
constexpr int kMaxGroups = 100, kMaxGroupTitles = 200, kGroupNameMax = 20;
constexpr int kGroupSeqMax = 1000000000; // group id numbers stay below this

struct Config {
    bool dark = false;
    bool clock24 = false;
    bool sounds = true;
    bool swapAB = false; // confirm with the right face button, like the console
    bool fullscreen = true;
    int monitor = -1; // index left to right; -1 = primary
    int menuStyle = 1; // 1 = first console, 2 = second console
    // "Identical" mode: every page lists everything the console lists, whether
    // or not it can do anything on a PC. Off: only what works here is shown.
    bool identical = true;
    // The first-start assistant has been completed (or skipped) once.
    bool setupDone = false;
    // The question about sharing with friends has been answered once at a
    // start (either way), or the user already shared: it never comes up by
    // itself again.
    bool friendsAsked = false;
    // The system-wide key that takes a picture of the game while one is in
    // front: "PrintScreen", "F9", "Ctrl+F9", "Pause", "Insert", "ScrollLock",
    // a letter or a digit, with any of Ctrl+ Alt+ Shift+ before it. Empty: none.
    std::string captureKey = "PrintScreen";
    // Console options that have no equivalent on a PC but are remembered as the
    // console would ("sound.mute_on_unplug" -> "on"), and emulator settings
    // chosen while a game was open, waiting to be written ("ryu.<key>").
    std::map<std::string, std::string> console;
    std::vector<std::wstring> gameDirs;
    std::map<std::string, std::wstring> emulators; // id -> exe path
    std::string defaultEmu;
    std::map<std::string, std::string> perGame; // game id -> emulator id
    // Extra words for an emulator's command line, typed by the user (see
    // EmuLaunchArgs): per install (emulator id -> words) and per game (game id
    // -> words, used instead of the install's). Never empty strings.
    std::map<std::string, std::wstring> emuArgs, gameArgs;
    std::map<std::string, Played> played; // key: "<user id>/<game id>"
    // The latest sessions whose time is in `played` (see PlayBegin), so that
    // none is added twice. Oldest first.
    std::vector<std::string> playFolded;
    std::vector<User> users; // never empty after LoadConfig
    int currentUser = 0;
    std::vector<PcGame> pcGames;
    // The user's own console firmware (the folder holding its .nca entries) and
    // the folder holding prod.keys: where the user keeps them, not copies. Used
    // when no emulator supplies them (see KeysDir, FirmwareDir).
    std::wstring ownFirmware, ownKeys;
    std::wstring title; // the window's name (taskbar, Alt+Tab); empty: "NSW-Home"
    // All Software's order (issue #23): 0 last played, 1 total play time,
    // 2 title, 3 publisher. HOME's row keeps its own order.
    int allSort = 0;
    std::vector<Group> groups; // in the order they were made
    int groupSeq = 1;          // the next group's id number; ids are never reused
};
extern Config cfg;

// Game::packed of an unpacked game: a folder in a game folder that holds a dump taken out of
// its .nsp / .xci (ScanLibrary finds them).
//   kLooseExefs      the code as the emulators load it (main, main.npdm, rtld, sdk, subsdk*), in
//                    the folder or in its exefs\, and no RomFS beside it; `file` is that "main"
//   kLooseRomfsFile  the same with the RomFS as one file (*.romfs, *.istorage) beside main
//   kLooseRomfsDir   the same with the RomFS as a folder (romfs\)
//   kLooseNcas       a folder of the NCAs themselves; `file` is the program NCA
enum { kLooseExefs = 5, kLooseRomfsFile = 6, kLooseRomfsDir = 7, kLooseNcas = 8 };
inline bool IsLoose(int packed) { return packed >= kLooseExefs && packed <= kLooseNcas; }

struct Game {
    std::string id; // title ID, "file:<path>" when it could not be read, or a PcGame's id
    bool pc = false; // a program of this system: started directly, no emulator (`file` is the program)
    std::wstring args; // pc: see PcGame
    std::wstring aumid; // pc: a Store app's (see PcGame); `file` is then "shell:AppsFolder\<aumid>"
    std::string titleId;
    std::wstring name, publisher, version, file;
    // The newest update of the game found as a file of its own in the game folders (issue #30):
    // the version the game runs as. Empty when there is none; `version` is the dump's own.
    std::wstring updateVersion;
    // The title and publisher in every language the dump has them in (`lang`: the dump's own
    // number for the language); `name` and `publisher` are the menu language's pick of these.
    // Empty for a game that was not read and for a PC game.
    struct Names {
        int lang;
        std::wstring name, publisher;
    };
    std::vector<Names> names;
    uint64_t size = 0;
    std::string last; // most recent session by anyone
    uint64_t seconds = 0;
    std::string ryuLast; // what Ryujinx itself recorded before users existed
    uint64_t ryuSeconds = 0;
    std::string error;
    // A compressed dump (.nsz, .xcz, or .ncz entries inside): 0 no; 1 yes, by blocks or in a
    // way that could not be told; 2 yes, with at least one single-stream ("solid") entry.
    // 3 and 4: not a compressed dump but a container of a decrypted one, NUP (.nup) and NX
    // (.nx), read by nupnx.h without keys; the game's updates and DLC are inside it.
    // 5 to 8 (kLooseExefs...): not a file but a folder, an unpacked game (see kLooseExefs).
    // Not every emulator opens these: see EmuOpensPacked.
    int packed = 0;
    gfx::Img icon;
};

std::wstring DataDir();
std::wstring KeysDir();
// Installed console firmware (system contents), or empty when there is none.
std::wstring FirmwareDir();
// The user's own firmware folder and key file, for an install with no emulator
// to supply them. Each takes what a picker returned (for the keys: prod.keys
// itself or the folder holding it; for the firmware: the folder of .nca
// entries or one above it), remembers where it is and saves; an empty path
// forgets it. Return "" or NO_FIRMWARE / KEYS_INVALID.
std::string SetOwnFirmware(const std::wstring& folder);
std::string SetOwnKeys(const std::wstring& fileOrFolder);
// Whether what KeysDir / FirmwareDir return are the user's own (not an emulator's).
bool UsingOwnKeys();
bool UsingOwnFirmware();
// PC games. PcGameId: the id the program at `exe` has or would have.
// AddPcGame returns "" or PC_EXISTS / PC_MISSING; an empty name gives the file's.
// PcIconFile: where its picture is kept (a PNG; missing when it has none).
// Removing one forgets it and its picture; the program is never touched.
std::string PcGameId(const std::wstring& exe);
std::string AddPcGame(const std::wstring& exe, const std::wstring& name);
std::wstring PcIconFile(const std::string& id);
void RenamePcGame(const std::string& id, const std::wstring& name);
// The words put after the program's quoted path when it starts, as typed.
void SetPcGameArgs(const std::string& id, const std::wstring& args);
// Records what made its picture (PcGame::art) / how it starts (PcGame::launcher).
void SetPcGameArt(const std::string& id, const std::string& how);
void SetPcGameLauncher(const std::string& id, const std::string& launcher);
void RemovePcGame(const std::string& id);
// Any game's picture of the user's choosing ("Cambiar imagen"), kept in the
// data folder's icons (never in the game's files or an emulator's): a 256-pixel
// square JPEG, framed as chosen (gfx::PicFrame). It is shown instead of the
// game's own wherever the game's picture is. SetGameImageFramed returns "" or
// IO; RestoreGameImage goes back to the game's own.
std::wstring UserIconFile(const std::string& id);
bool HasUserImage(const std::string& id);
std::string SetGameImageFramed(const std::string& id, const std::wstring& imageFile, const gfx::PicFrame& frame);
void RestoreGameImage(const std::string& id);
// A title as two names of one game compare: lower case, letters and digits only
// ("Cuphead™" and "cuphead" are one).
std::wstring NormGameTitle(const std::wstring& title);
// A Microsoft Store app or game as a PC game, by its AUMID (see PcGame::aumid).
// Returns "" or PC_EXISTS / PC_MISSING (an AUMID that is not one).
std::string AddStoreGame(const std::wstring& aumid, const std::wstring& name);
// Turns off the emulator's own start-up windows (log console, update check)
// and makes it open at (screenX, screenY), i.e. behind the launch screen, so
// nothing of it shows before the game does.
// `titleId`: the game about to start, when it is known (its controller
// settings may be a file of its own; see PadsForGame).
void PrepareEmulator(const std::string& emuId, int screenX, int screenY, const std::string& titleId = {},
                     const std::wstring& gameFile = {});
// The yuzu family opens its window where it last closed it, and a program that
// is always ended never records that: this writes the place into its window
// file (only that entry; backup kept), so the window opens under the launch
// screen. x, y and screenWidth are that screen's origin and width as the
// emulator's toolkit counts them (width divided by the screen's scale);
// screenNumber is the toolkit's number for the screen.
void PlaceEmulatorWindow(const std::string& emuId, int x, int y, int screenWidth, int screenNumber);
void LoadConfig();
void SaveConfig();
// A running game's time, kept on disk while it runs so that it survives
// NSW-Home being ended without warning (see data.cpp). PlayBegin when the game
// starts (its clock starts too); PlayCheckpoint writes the time so far at once,
// from any thread (the system is ending NSW-Home); PlayEnd adds `seconds` to
// cfg.played and saves the config, PlayDrop ends a session that is not counted.
// FoldLeftPlay, at start after LoadConfig: adds what the sessions of programs
// that ended without that left behind; returns how many, `seconds` their sum.
void PlayBegin(const std::string& user, const std::string& game);
void PlayCheckpoint();
void PlayEnd(const std::string& user, const std::string& game, uint64_t seconds);
void PlayDrop();
int FoldLeftPlay(uint64_t* seconds = nullptr);
// Tests: a clock of their own (ms) instead of the system's, with no thread
// writing the record; PlayTick writes it when it is due. PlayElapsedMs: the
// running session's time so far by that clock.
void PlayTestClock(uint64_t (*now)());
void PlayTick();
uint64_t PlayElapsedMs();
// The menu's language as the firmware's code ("USen", "EUes"...): the chosen one, or what a
// config without one stands for.
std::string MenuLanguage();
// Blocking; meant for a worker thread. Does not touch `cfg` except to read it.
// Titles, publishers and icons are the ones the console would show in the menu's language.
std::vector<Game> ScanLibrary();
// Gives every game the title and publisher of the menu's language as it is now, from what the
// last search read (no file is opened), and puts the list back in order. Icons stay as they
// are: a new search brings those. False when no game has a title that depends on the language.
bool RetitleGames(std::vector<Game>& list);
// The latest search was made for another language than the menu's.
bool LibraryLanguageStale();
// The picture a game in `all` (the library) shows, or "": the user's own
// (UserIconFile); a console game's icon; for a PC game, the icon of a console
// game of the same title (ConsoleTwin), else its own picture (PcIconFile).
std::wstring GameIconFile(const Game& g, const std::vector<Game>& all);
const Game* ConsoleTwin(const Game& pc, const std::vector<Game>& all);
// A console game's icon as its dump has it (never the user's own picture), or "".
std::wstring DumpIconFile(const Game& g);
User& CurUser();
std::wstring AvatarPath(const std::string& userId);
// One user's history with a game.
Played UserPlayed(int user, const Game& g);
// User management. Each returns "" or an error code (NAME_TAKEN, LAST_USER, IO).
// Changes are mirrored into Ryujinx's profile list.
std::string AddUser(const std::wstring& name);
std::string RenameUser(int idx, const std::wstring& name);
std::string SetUserImage(int idx, const std::wstring& imageFile);
// The picture framed as the user chose (see gfx::PicFrame). The file itself is
// never changed: a copy is kept in the avatars folder (AvatarSource) with the
// framing (AvatarFrameOf), so it can be framed again later. SetUserImage is
// this with the picture as it comes, cropped to fill.
std::string SetUserImageFramed(int idx, const std::wstring& imageFile, const gfx::PicFrame& frame);
// The kept original of the user's picture; empty when there is none (a disc,
// a profile's picture, or one set before originals were kept).
std::wstring AvatarSource(const std::string& userId);
// How the kept original was last framed. False when it never was.
bool AvatarFrameOf(const std::string& userId, gfx::PicFrame& f);
std::string RemoveUser(int idx);
// The emulators' own profiles that no user stands for yet: what "add a user"
// offers beside making a new one. `emus` lists the emulators that have it.
struct FreeProfile {
    std::string id;
    std::wstring name, emus;
};
std::vector<FreeProfile> FreeProfiles();
// Every profile in that emulator's own list, in its order (`emus` unused).
std::vector<FreeProfile> EmuProfileList(const std::string& emuId);
// Makes one of them a user (with its name and picture). "" or an error code.
std::string AdoptProfile(const std::string& profileId);
// One list of profiles of the configured emulators' (those that keep theirs
// in one file count once), as user `idx` stands in it.
struct ProfileStore {
    std::string emu;    // the first emulator that has the list
    std::wstring emus;  // the names of all that have it
    std::string linked; // the profile of the emulator's own the user stands for; empty: the one NSW-Home keeps for them
    bool found = false; // ... and whether the list still has it,
    std::wstring name;  // and its name there
    bool own = true;    // the user's own can be chosen: nobody else is the profile with the user's id, nor does the user stand for that very one
    std::vector<FreeProfile> free; // the list's profiles the user may be: those no other user is (`emus` unused)
};
std::vector<ProfileStore> ProfileStores(int idx);
// Makes user `idx` stand for that profile of the emulator's own (and of the
// emulators that share its list), or, with an empty id, be the user's own
// profile there again. Only the configuration changes for a profile of the
// emulator's; the user's own is mirrored as for any user. "" or an error code:
// PROFILE_TAKEN (another user is that profile), NO_PROFILE (the list has no such one), IO.
std::string LinkUserProfile(int idx, const std::string& emuId, const std::string& profileId);
// The id of the profile the user is in that emulator: the one the user stands
// for there, or the one with the user's own id. Its saves are the user's.
std::string UserProfileId(const User& u, const std::string& emuId);
// The name of the emulator's own profile user `idx` stands for there; empty
// when the user has none of the emulator's (NSW-Home keeps one for them).
std::wstring AdoptedProfileName(int idx, const std::string& emuId);
// Ready-made profile pictures: a coloured disc with the user's initial.
// AvatarColour(i) is 0xRRGGBB; SetUserDisc makes user idx's picture from colour i.
int AvatarColours();
uint32_t AvatarColour(int i);
std::string SetUserDisc(int idx, int colour);
// Every picture there is, newest first: NSW-Home's own captures and what the
// emulators saved in their own folders.
std::vector<std::wstring> ListScreenshots();
// NSW-Home's own captures: <data>\captures, one JPEG each, named
// "YYYYMMDD-HHMMSS-cc_<tag>.jpg" (local time to the hundredth of a second,
// then the game). CaptureTag is the game's library id made safe for a file
// name: letters, digits, '.' and '-' as they are, any other byte as %XX; an
// id that would come out longer than 80 characters is "~" and 16 hex digits
// (its FNV-1a hash) instead, which still tells the games of the library apart.
std::wstring CaptureDir();
std::string CaptureTag(const std::string& gameId);
// A new file name in CaptureDir for a picture of that game, taken now.
std::wstring NewCaptureFile(const std::string& gameId);
// The tag in the name of one of NSW-Home's own captures; "" for any other file.
std::string CaptureTagOf(const std::wstring& file);
// Deletes one of NSW-Home's own captures (and nothing else: a file anywhere
// but in CaptureDir is refused). True when it is gone.
bool DeleteCapture(const std::wstring& file);
// First-start assistant. FindEmulators looks for the known emulators in the
// usual places (slow: it walks folders) and adds what it finds to cfg without
// saving. FindEmulatorIn takes a folder or a program file and returns the id
// of the emulator found there ("" if none) and its executable.
void FindEmulators();
std::string FindEmulatorIn(const std::wstring& where, std::wstring& exe);
// Makes the program, an emulator of that kind (or an install's id), the
// emulator games start with, takes over the game folders (when there are none
// yet), makes the first user the profile it was using, and saves. Returns the
// id it is configured under: the kind's own, or a further install's when the
// kind already has a working one elsewhere.
std::string AdoptEmulator(const std::string& kind, const std::wstring& exe);
// Copies the user's own key file to where the emulator expects it.
// Returns "" or an error code (KEYS_INVALID, IO).
// `emuId`: the emulator that gets them; empty for the one games start with.
std::string InstallKeys(const std::wstring& file, const std::string& emuId = {});
// Several emulators can be set up at once; each is told apart by what the
// program really is, not by its file name (three are called Ryujinx).
// IdentifyEmulator: the id of the emulator this program file is, "" if none.
std::string IdentifyEmulator(const std::wstring& exe);
struct EmuStatus {
    bool found = false;     // the program is still where the configuration says
    bool ownFolder = false; // keeps its data beside the program, shared with nothing
    bool chosenFolder = false; // its data folder is one the user pointed at
    bool keys = false, firmware = false;
    std::wstring dataDir, version;
    std::string sharedWith;   // another configured emulator using the same data folder (same saves)
    std::string keysFrom;     // a configured emulator that has the keys this one lacks
    std::string firmwareFrom; // one of the same family that has the firmware this one lacks
};
EmuStatus EmuInfo(const std::string& id);
// Adds the program as the emulator it really is (default if there was none)
// and saves. Returns the id it has from now on, "" if the file is not a known
// emulator: the kind's own id when that is free (or its program is gone); the
// id it already had when the same file is added again; otherwise a new id
// beside the install there is, with a name made for it ("Eden (nightly)" when
// its path says so, else "Eden (2)").
std::string AddEmulator(const std::wstring& exe);
// A program the table does not know, as one based on yuzu ('y') or on Ryujinx
// ('r'). `dataDir`: its data folder when the user pointed at one (empty: the
// usual places, see CustomDataGuess). Returns "" and the new id, or PC_MISSING
// (no such file), EMU_EXISTS (already configured), NOT_DATA (see EmuDataFolderOk).
std::string AddCustomEmulator(const std::wstring& exe, char family, const std::wstring& name, const std::wstring& dataDir,
                              std::string& id);
// Where such a program would keep its data: beside itself ("user" /
// "portable") when that folder is there, else in the user's profile (the
// shared Ryujinx folder; for the yuzu family a folder named after the program).
// False when that folder does not exist yet, so there is something to ask.
bool CustomDataGuess(const std::wstring& exe, char family, std::wstring& dir);
// The folder holds what an emulator of that family keeps in its data folder.
bool EmuDataFolderOk(const std::wstring& dir, char family);
// The data folder of a program added by hand (empty: back to the usual
// places). "" or NOT_DATA / IO.
std::string SetEmulatorData(const std::string& id, const std::wstring& dataDir);
// Points a configured install at another program file (a newer release
// unpacked elsewhere): it keeps its id, its name, the games that chose it and
// its place as the default. "" or PC_MISSING (no such file) / EMU_EXISTS
// (another install is that program) / NOT_SAME (an install of a known emulator
// only takes a program of that emulator; one added by hand, none the table knows).
std::string SetEmulatorProgram(const std::string& id, const std::wstring& exe);
// A new name for an install (an empty one changes nothing). Saves.
void RenameEmulator(const std::string& id, const std::wstring& name);
// Forgets an install: games that named it go back to the default, which moves
// on when this was it. Nothing of the emulator is touched. Saves.
void RemoveEmulator(const std::string& id);
// Copies keys / installed firmware from the emulator EmuInfo names.
// Return "" or an error code (NO_KEYS, NO_FIRMWARE, KEYS_INVALID, IO).
std::string GiveKeys(const std::string& toId);
std::string GiveFirmware(const std::string& toId);
// Everything after the program on the command line that starts `gameFile`
// (the game `gameId`) for the current user, with the words the user typed for
// the install or the game (cfg.emuArgs, cfg.gameArgs) put in before the game.
std::wstring EmuLaunchArgs(const std::string& emuId, const std::wstring& gameFile, const std::string& gameId = {});
// Those typed words as they go in: without what NSW-Home already puts there.
std::wstring EmuExtraArgs(const std::string& emuId, const std::string& gameId, const EmuDef& def, bool namesUser);
// Typed command-line words, tidied: tabs and line breaks as spaces, no spaces around.
std::wstring TrimArgs(std::wstring s);
// The settings file of the emulator games start with. A test run pointed at
// its own data folder uses the copy in <data>/<emulator id> when there is one.
std::wstring EmuConfigPath();
// "" when that file is a Ryujinx-family Config.json (ryucfg); otherwise the
// id of the yuzu-family emulator whose qt-config.ini it is (yuzucfg).
std::string EmuConfigKind();
// Where the emulator keeps save data and screenshots; empty when missing.
std::wstring SaveDataDir();
std::wstring ScreenshotDir();
// Free and total bytes of the disk holding `path`; false if unknown.
bool DiskSpace(const std::wstring& path, uint64_t& free, uint64_t& total);
std::string NowIso();
// Controllers (pads.h is the interface to the pads themselves). The players'
// order is kept in the configuration ("pads.order") and handed to the
// emulator's own settings by PrepareEmulator; see padcfg.h for what is written.
// For a game, the pad it was started with comes first (pads::ListForGame)
// unless the configuration has "pads.follow" = "off".
void PadOrderLoad(); // once; later calls do nothing
void PadOrderSave(const std::vector<std::string>& ids);
// The players whose pad the emulator games start with has no entry for (to
// be set up there once), and that emulator's name. False when its settings
// cannot be read.
bool PadsUnknown(std::vector<int>& players, std::wstring& emulator);
// The controller part of PrepareEmulator on its own: that emulator's settings
// (each install has its own; "" = the emulator games start with) are given
// the players a game started now would have.
void PadsForGame(const std::string& emuId, const std::string& titleId);

// ---- app (main.cpp) -------------------------------------------------------

enum class Btn { Up, Down, Left, Right, A, B, X, Y, Plus, Minus, L, R, Home };
enum class Sfx {
    Move, Ok, Back, Bump, Launch, Error, Home,
    MoveGame, Resume, Dialog, UserMove, UserPick, Settings, Album, Pads, UserPage, Sleep,
    Capture,
    Count
};

extern std::vector<Game> games;
extern std::string runningId; // game currently open in an emulator, or empty
extern bool scanning;

void PlaySfx(Sfx s);
// Returns an error code ("" on success): NO_EMULATOR, EMULATOR_MISSING, SPAWN.
std::string LaunchGame(const std::string& id);
void ResumeGame();
// The same after the quick settings over the game (issue #31): the menu was never
// shown, so it has no going of its own to draw; the game's picture comes straight back.
void ResumeGameQuiet();
// The quick settings over the live game (issue #31): `draw` (layout units) is drawn for
// the layout rectangle x, y, w, h into a window of its own just over the menu's window,
// over the game's live picture, this frame. Elsewhere (other systems) simply drawn.
void DrawOverGame(float x, float y, float w, float h, void (*draw)());
// The panel over the live game went to the menu (sleep): the menu takes the screen as
// for HOME, the game paused.
void QuickOverGameToMenu();
// The emulator is starting behind the launch screen and is not shown yet.
bool LaunchCovering();
// The running emulator's picture is drawn in our window (the game viewer).
bool ViewerOn();
// Show the game's picture now, without waiting for it to settle. (The
// emulator's own window is never shown.)
void RevealGame();
bool DropLaunchScreen(); // Home on the launch screen: show the game once its window is up
void CloseGame();
void RescanAsync();
void SetFullscreen(bool on);
// Monitors are numbered left to right. ApplyMonitor moves the menu to cfg.monitor.
int MonitorCount();
void ApplyMonitor();
void QuitApp();
// Gives the window the name in cfg.title.
void ApplyTitle();
std::wstring PickFolder();
std::wstring PickExe();
std::wstring PickImage();
std::wstring PickKeys();
void RevealFile(const std::wstring& file);
// Opens a folder in the system's file manager. False when it cannot be done
// (no such folder, no file manager); an offscreen run opens nothing and says true.
bool OpenFolder(const std::wstring& dir);
// Opens an address in the default browser. False when it cannot be done.
bool OpenUrl(const std::wstring& url);
// The text the system clipboard holds (empty when it holds none).
std::wstring ClipboardText();
// Puts text on the system clipboard. False when it cannot be done; an
// offscreen run leaves the clipboard alone and says true.
bool CopyToClipboard(const std::wstring& text);
// Starts OBS Studio (or brings the one already open forward): 1 done,
// 0 not installed, -1 installed but it could not be started. An offscreen
// run starts nothing and says 1.
int OpenObs();
// Starts a program the user chose (GameChat's own choice) with the words
// typed for its command line, from its own folder: 1 done, 0 the program is
// not there, -1 it could not be started. An offscreen run checks that it is
// there, starts nothing and logs "would run: ...".
int OpenProgram(const std::wstring& exe, const std::wstring& args);
// The capture button: saves a picture of the game that is in front (what the
// game is showing, at the size it is shown) to CaptureDir, with the capture
// sound and a notice in the corner of the screen once the file is there.
// Returns at once; false when there is nothing to capture (no game in front:
// the menu itself is never captured) or a capture is still being written.
// Windows only so far; elsewhere it always returns false.
bool RequestCapture();
// What a program file says about itself: its name (product name, else file
// description; left alone when it has neither) and, written to `iconPng` when
// that is not empty, its own icon at the largest size it carries. Windows
// only: elsewhere nothing is found and false is returned.
bool ProgramInfo(const std::wstring& exe, std::wstring& name, const std::wstring& iconPng);
// The installed Microsoft Store (packaged) apps, read only from the Start menu's
// app list (shell:AppsFolder): name, AUMID, the package's largest square logo
// file (may be empty) and whether it looks like a game (an Xbox/GDK game: a
// MicrosoftGame.config in its package, installed under XboxGames, or the Xbox
// game capabilities in its manifest). Games first, then by name. Windows only:
// elsewhere empty. NSWHOME_FAKESTORE=<file> (tests): the list is read from that
// file instead, one app per line: aumid<TAB>name<TAB>logo<TAB>0|1.
struct StoreApp {
    std::wstring aumid, name, logo;
    bool game = false;
};
std::vector<StoreApp> ListStoreApps();
bool StoreAppsSupported();
// The app is installed for this user (its package is registered; with
// NSWHOME_FAKESTORE: it is in that list). Read only.
bool StoreAppInstalled(const std::wstring& aumid);
// Writes a Store app's picture as a square PNG at `iconPng` (its logo, scaled to
// at most 256 and put on the tiles' dark ground; else the shell's own image of
// it). False when there is none.
bool StoreAppIcon(const StoreApp& app, const std::wstring& iconPng);
// Gamepad slots currently connected (XInput 0-3).
std::vector<bool> ConnectedPads();
// Their batteries in percent, -1 for a wired pad or an unknown level.
std::vector<int> PadBatteries();

// ---- ui (ui.cpp) ----------------------------------------------------------

namespace ui {
void Init();
// Opens the first-start assistant if it has never been completed. Only a real
// start calls this, so it is also what lets the question about sharing with
// friends come up once HOME is on screen (cfg.friendsAsked).
void FirstStart();
void OnButton(Btn b);
// True while OnButton is handling a press produced by a held direction
// repeating, as opposed to a fresh press. The console reacts differently to
// the two (pushing against the end of a row only bounces when held).
extern bool heldRepeat;
// The left button (or a finger): `click` true is the press, false a move
// (held or not); OnMouseUp is the release. A press on a list and a move drag
// the list; a press that did not move is a click on release. Layout units.
void OnMouse(float x, float y, bool click);
void OnMouseUp(float x, float y);
void OnWheel(float delta);
// The mouse has left the window: the menu's own pointer goes.
void OnMouseLeave();
// True when the menu draws its own pointer (the second console's style): the
// platform's is then hidden over the window.
bool DrawsPointer();
// The smallest height, in pixels, the menu's pointer may have (the platform's
// pointer size at the window's DPI).
void SetPointerFloor(float px);
void Draw(double t, float dt);
// True while something is moving, so the main loop keeps rendering.
bool Animating();
// The program's version ("0.3.2").
const wchar_t* Version();
void OnLibraryChanged();
void OnGameExit(const std::string& id, bool quick);
// Tests (--shotseq STATE): the screen, the focused tile, the running game and the game order.
std::string DebugState();
void OnHomePressed();
// The quick settings panel over the running game (issue #31; main.cpp, GameHomeStep):
// whether a HOME hold in a game brings it (the second style), opening it over a still
// of the game's picture (a file; empty: black), and whether it is up.
bool QuickOverGameWanted();
// `live`: the game goes on behind the panel, its live picture in the menu's window, and
// the panel is drawn through DrawOverGame (not over the still, which is then unused).
void OpenQuickOverGame(const std::wstring& still, bool live = false);
bool QuickOverGameOn();
bool QuickOverGameLive();
// Tests (--shotseq QUICK): the panel as a HOME hold on HOME brings it.
void DebugQuick();

// The running game has started to draw: the loading mark fades out (12 frames)
// before the game's window is shown.
void OnGameReady();
// The game was resumed from the menu (the game viewer): the menu goes from
// over its picture in a few frames, still drawn while MenuLeaving.
void OnResumed();
bool MenuLeaving();
// The game's picture's opacity in the game viewer while the menu comes or
// goes over it (back to HOME, resumed), or -1 when the viewer times it.
float ViewerShare();
// The notice shown over the game after a capture, drawn with its top left
// corner at (0, 0); `ok` false for the one that says it could not be saved.
// NoticeSize is its size in layout units.
void DrawCaptureNotice(bool ok);
void CaptureNoticeSize(bool ok, float& w, float& h);
// A message the emulator put up, shown as a dialog of ours with these buttons;
// `done` gets the number of the one chosen (B chooses the first).
void OnEmulatorDialog(const std::wstring& text, const std::vector<std::wstring>& buttons, std::function<void(int)> done);
// The emulator took that message away by itself.
void CloseEmulatorDialog();
// What a game's software keyboard asks for, as read from the emulator's window.
struct EmuTextAsk {
    std::wstring header, sub, guide, text; // its two lines, the grey hint, the text already there
    size_t minLen = 0, maxLen = 0;         // 0: no limit given
    bool numeric = false;                  // digits only
};
// A game opened its software keyboard: NSW-Home's own text entry with what it
// asked for. `done(true, text)` when confirmed, `done(false, {})` when backed
// out of (Esc or B). Closed without either by CloseEmulatorDialog.
void OnEmulatorText(const EmuTextAsk& ask, std::function<void(bool ok, const std::wstring& text)> done);
// Debug: jump to a named screen for --shot.
void DebugGoto(const std::wstring& name);
// Text entry is open: the keyboard types instead of navigating.
bool WantsText();
void OnChar(wchar_t c, bool repeat = false); // repeat: sent again by a key held down
// The mouse moved recently, so the pointer should be visible.
bool MouseActive();
// The pointer is over text that a click copies (a friend code): the shell
// shows the hand there.
bool MouseWantsHand();
} // namespace ui
