// Controllers as NSW-Home itself sees them: what each well-known pad's HID
// reports mean, which pads are connected, who is player 1 to 4, and the
// identifier the emulators (through SDL) give each pad.
//
// Stands alone (no app.h, no windows.h), so the test tool links it without the
// rest of the app and the other platforms compile it unchanged. The part that
// talks to devices is pads_win.cpp; it only feeds this module.
//
// Nothing is ever sent to a Sony pad, so a DualSense or DualShock 4 on
// Bluetooth stays in the short report it starts with unless another program
// has switched it; that report has every button the menu needs but no battery.
//
// Thread-safe: the device thread feeds, the UI thread reads.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pads {

// Generic: any other HID joystick or game pad Windows lists (read through the
// pad's own report description; see "other pads" below). Last, so the
// numbers of the others stay what they were.
enum class Kind { Xbox, DualSense, DualShock4, SwitchPro, JoyConL, JoyConR, JoyConPair, Keyboard, Generic };
enum class Link { Usb, Bluetooth, XInput, None };

// Buttons by where they sit, as on the console's own pad: East is the console's
// A, South its B, North its X, West its Y.
enum : uint32_t {
    kUp = 1 << 0, kDown = 1 << 1, kLeft = 1 << 2, kRight = 1 << 3,
    kSouth = 1 << 4, kEast = 1 << 5, kWest = 1 << 6, kNorth = 1 << 7,
    kL = 1 << 8, kR = 1 << 9, kZL = 1 << 10, kZR = 1 << 11,
    kPlus = 1 << 12, kMinus = 1 << 13, kHome = 1 << 14, kCapture = 1 << 15,
    kSL = 1 << 16, kSR = 1 << 17,
    kLS = 1 << 18, kRS = 1 << 19, // the sticks pressed in
};

struct State {
    uint32_t buttons = 0;
    float lx = 0, ly = 0; // left stick, -1..1, up is positive
    float rx = 0, ry = 0; // right stick; stays 0 where the report has none (`right` false)
    float lt = 0, rt = 0; // how far ZL and ZR are pressed, 0..1; only where the pad measures it (`analog`)
    bool right = false, analog = false;
    int battery = -1;     // percent, -1 when the report does not carry it
    bool charging = false;
};

// Which pad a USB/Bluetooth vendor and product number is; false for anything
// that is not one of the pads read here (any other HID joystick is a Generic pad).
bool Known(uint16_t vendor, uint16_t product, Kind& kind);

// One input report exactly as Windows hands it over (first byte = report
// number). False when it is not a state report of that pad; `out` is then
// left alone. A single Joy-Con is reported as held upright (its own arrows or
// letters); Sideways() turns that into the sideways hold.
bool Parse(Kind kind, Link link, const uint8_t* report, size_t size, State& out);
State Sideways(Kind joyCon, const State& upright);

// ---- what SDL calls a pad ---------------------------------------------------

// SDL's 16-byte joystick GUID for a pad its HIDAPI drivers handle, as SDL 2.26
// to 2.32 on Windows build it (SDL_CreateJoystickGUID, SDL_hidapijoystick.c):
// bus, CRC-16 of the name, vendor, 0, product, 0, version (each 16 bits, low
// byte first), 'h', 0. The bus is always 3 (USB) there, Bluetooth included.
// `version` is what HidD_GetAttributes reports. `name` is the name SDL ends up
// with ("DualSense Wireless Controller"); nullptr leaves the CRC zero.
void SdlGuid(uint16_t vendor, uint16_t product, uint16_t version, const char* name, uint8_t out[16]);
uint16_t SdlCrc16(const char* text);
// The name SDL's driver gives the pad, nullptr when it depends on strings read
// from the device (the Nintendo pads).
const char* SdlName(Kind kind, uint16_t product);
// Ryujinx's id for the pad ("0-56570003-054c-0000-e60c-000000016800"): an index
// among pads with the same GUID, then the GUID printed the way .NET prints one.
std::string RyujinxId(const uint8_t guid[16], int index);
// The yuzu family's: 32 hex digits with the CRC cleared.
std::string YuzuGuid(const uint8_t guid[16]);

// ---- the pads that are connected ------------------------------------------------

struct DeviceInfo {
    Kind kind = Kind::Xbox;
    Link link = Link::Usb;
    uint16_t vendor = 0, product = 0, version = 0;
    // Stable identity: the pad's own address where it can be read without
    // disturbing it (always on Bluetooth), else the port it is plugged into.
    std::string id;
};

// Device layer -> here. `handle` is whatever names the device to the caller.
void Arrive(uint64_t handle, const DeviceInfo& info);
void Remove(uint64_t handle);
void Feed(uint64_t handle, const uint8_t* report, size_t size);
// XInput slots are polled by the app (it had them before any of this).
void SetXInput(int slot, bool present, uint16_t buttons, float lx, float ly);
// An XInput slot's battery in percent (XInputGetBatteryInformation, or what
// another front end's pad library says); -1 for a wired pad or an unknown level.
void SetXInputBattery(int slot, int percent);
// The rest of a slot's state, for the pages that show a pad live.
void SetXInputMore(int slot, float rx, float ry, float lt, float rt);

// A pad as the player thinks of it: two Joy-Con used together are one.
struct Pad {
    Kind kind = Kind::Xbox;
    Link link = Link::None;
    std::string id;
    int player = 0;                 // 1..4, 0 = has no number
    int battery = -1, battery2 = -1; // battery2: the right Joy-Con of a pair
    bool charging = false;
    // What the emulators need to find it; see padcfg.h.
    uint16_t vendor = 0, product = 0, version = 0;
    int sameIndex = 0; // how many pads with the same vendor/product/version come before it
    // Generic pads only: the name the pad gives itself, the key its mapping is
    // kept under (ModelKey) and where that mapping came from (MapFrom).
    std::string name, mapKey;
    int mapFrom = 0;
};
// Connected pads in player order, then the keyboard (always present).
std::vector<Pad> List();

// The pad in hand: the one a button last went down on (the sticks do not
// count; of an XInput slot, only a press that is not the echo of a pad read
// here, and not its arrows, which cannot be told from an echo). Its identity
// as List() gives it, "" when there is none: nothing was pressed yet, the pad
// has gone, or a key of the keyboard was pressed since (KeyboardUsed, called
// by the front end for every key that goes down).
std::string Active();
void KeyboardUsed();
// The players of a game that is about to start: List() with the pad in hand
// as player 1 and everybody else behind it in the order they had. The same as
// List() when no pad is in hand. The remembered order is not changed.
std::vector<Pad> ListForGame();

// The remembered order: identities, first = player 1 ("keyboard" may be one).
// A connected pad that is not in it comes after those that are, in the order
// they were connected. The keyboard is player 1 while no pad is connected and
// has no number otherwise, unless the order names it.
void SetOrder(const std::vector<std::string>& ids);
std::vector<std::string> Order();
std::string JoinOrder(const std::vector<std::string>& ids);
std::vector<std::string> SplitOrder(const std::string& text);

// The order screen: while listening, a pad on which L and R go down together
// (SL and SR on a single Joy-Con; L on a left and R on a right Joy-Con makes
// them a pair) is queued. TakeChord hands out the next one's identity.
void Listen(bool on);
bool TakeChord(std::string& id);
// Some pad is holding L or R (so an L or R press did not come from the keyboard).
bool HoldingShoulder();

// What the menu gets each frame: all pads merged into one XInput-style button
// word (so the app's existing handling stays as it is), with the face buttons
// already turned so that the console's A is the app's A on a Nintendo pad
// whatever `swapAB` says. A pad that also shows up as an XInput slot (wrapped
// by another program) acts once: the slot's press is dropped when it follows
// a press on a pad read here within a tenth of a second.
struct Menu {
    uint16_t buttons = 0; // XINPUT_GAMEPAD_* bits; 0x0400 = HOME
    float lx = 0, ly = 0;
    bool capture = false; // a capture button went down since the last call
};
Menu Poll(bool swapAB);

// ---- the menu's buttons, and which of them does what ----------------------------
//
// A pad's buttons under the names the menu's pages use, after the turn Poll
// describes (so "A" is the button that confirms on that pad before any
// remapping, wherever it sits). The first kActions of them are also the
// menu's actions, each on the button of the same name unless remapped.
enum : uint32_t {
    mUp = 1 << 0, mDown = 1 << 1, mLeft = 1 << 2, mRight = 1 << 3,
    mA = 1 << 4, mB = 1 << 5, mX = 1 << 6, mY = 1 << 7,
    mPlus = 1 << 8, mMinus = 1 << 9, mL = 1 << 10, mR = 1 << 11,
    mHome = 1 << 12, mCapture = 1 << 13,
    mZL = 1 << 14, mZR = 1 << 15, mLS = 1 << 16, mRS = 1 << 17,
};
constexpr int kActions = 14, kMenuButtons = 18;
constexpr int kConfirm = 4, kBack = 5; // the actions on mA and mB
uint32_t MenuButtons(const State& held, bool nintendo, bool swapAB);

// The remapping: for each action, the number (bit position) of the menu
// button it is on. Poll applies it to every pad, XInput ones included; the
// keyboard is not touched by it, so the menu can always be driven from there.
// Confirm and back may only sit on a button every pad has (A B X Y L R +),
// and no two actions share a button.
bool RemapValid(const int map[kActions]);
// Puts `action` on `button`. The action that was there takes the button this
// one leaves. False, with `map` untouched, when that would break a rule above.
bool RemapAssign(int map[kActions], int action, int button);
void SetRemap(const int map[kActions]); // an invalid one is ignored
void GetRemap(int map[kActions]);
std::string RemapText(const int map[kActions]); // "0,1,2,..." for the configuration
bool RemapParse(const std::string& text, int map[kActions]);

// ---- pages that read the pads themselves ----------------------------------------

// Every pad as List() gives them (the keyboard left out), with what it holds
// right now: `st` as the player holds the pad, `menu` the same buttons under
// the menu's names. A press shorter than a frame shows in the call after it.
struct Live {
    Pad pad;
    State st;
    uint32_t menu = 0;
};
std::vector<Live> Snapshot(bool swapAB);
// A page that puts every button under test calls this each frame it is on
// screen: for the next quarter of a second Poll hands the menu nothing, and
// what is still held when that ends does not count as a press.
void Hush();
// HOME was held for a second (once per hold); never while hushed.
bool TakeHomeHold();

// A Switch Pro Controller on a cable only talks after being told to (the one
// thing ever written to a pad; pads_win.cpp). Off, the console's default:
// it is not told, and such a pad is read over Bluetooth only.
void SetProWired(bool on);
bool ProWired();
// Whether this build reads pads itself at all (Windows only so far).
bool Reads();

// The device layer (pads_win.cpp; empty on the other platforms, whose own
// front ends keep reading pads their way). Start is safe to call twice.
void Start();
void Stop();
// For the test tool: every HID joystick or game pad Windows lists right now
// and what this module makes of it, one line each.
std::vector<std::string> Probe();

// ---- other pads: any HID joystick or game pad -------------------------------------
//
// A pad that is none of the above (and not an XInput device) is read from
// what its own report description says it has: numbered buttons, values
// (X, Y, Z, Rx, Ry, Rz, sliders...) and a hat. Nothing is ever written to it.
// What each of those is on the console's pad comes from a mapping kept per
// model of pad (ModelKey): the user's own when there is one, else a built-in
// one for the pads known to need it (the HORIPAD for Nintendo Switch and its
// kind), else a guess from the usual order of buttons, which the
// Controllers page offers to correct. That mapping only says where a pad's
// buttons sit; what the menu does with them is the remapping above, which
// applies on top for every pad.

// HID usages of the values a pad can report (generic desktop page), and the
// two of the simulation page that some pads use as triggers.
enum : uint16_t {
    uX = 0x30, uY = 0x31, uZ = 0x32, uRx = 0x33, uRy = 0x34, uRz = 0x35, uSlider = 0x36, uDial = 0x37, uWheel = 0x38,
    uHat = 0x39, uAccel = 0x2C4, uBrake = 0x2C5,
};
constexpr int kMaxValues = 12, kMaxButtons = 32;

struct GenericCaps {
    int buttons = 0;              // buttons 1..n (HID button usages), at most kMaxButtons
    std::vector<uint16_t> values; // usages, in increasing order (the hat is not one of them)
    bool hat = false;
};
struct GenericInput {
    uint32_t buttons = 0;           // bit i: button i+1
    float values[kMaxValues] = {};  // as caps.values; -1..1 over the value's whole range, as the pad sends it
    int hat = -1;                   // 0 = up, then clockwise in eighths; -1 centred
};

// Where each of the console's pad buttons and sticks is on a pad of that model.
enum : int { aLX, aLY, aRX, aRY, aLT, aRT, kMapAxes };
constexpr int kMapButtons = 20; // one per bit of kUp..kRS
struct PadMap {
    int8_t button[kMapButtons]; // the pad's button (0-based) for each bit; -1 none
    int8_t axis[kMapAxes];      // index into caps.values; -1 none
    bool invert[kMapAxes];      // the stick's Y axes are inverted on almost every pad (HID's Y grows downwards)
    bool hatDpad = true;        // the hat is the direction pad (besides any buttons given to it)
    int deadzone = 12;          // percent, 0..40
    bool nintendo = false;      // the letters are where the console has them (A on the right): MenuButtons' `nintendo`
    PadMap();
};
enum MapFrom : int { kMapSaved = 1, kMapBuiltIn = 2, kMapGuess = 3 };

// The key a model's mapping is kept under: "hid:<vendor>:<product>:<version>-<hash of its caps>".
std::string ModelKey(uint16_t vendor, uint16_t product, uint16_t version, const GenericCaps& caps);
// Whether such a device is a pad at all: some keyboards and mice also call
// part of themselves a joystick. A pad has at least four buttons and either
// two values or a hat.
bool LooksLikePad(const GenericCaps& caps);
// The mapping a model has before the user changes it, and where it came from.
PadMap DefaultMap(uint16_t vendor, uint16_t product, const GenericCaps& caps, int& from);
// No source used twice, the confirming and cancelling buttons (East, South) set,
// every index within the pad's caps (`caps` nullptr: within the limits only).
bool MapValid(const PadMap& map, const GenericCaps* caps = nullptr);
std::string MapText(const PadMap& map); // "v1;e=b2,s=b1,...;lx=a0,ly=a1~;hat=1;dz=12;n=1"
bool MapParse(const std::string& text, PadMap& map);
// What a pad holds under a mapping. `mask`: buttons not counted (held when
// the pad came, until they are let go).
State ApplyMap(const PadMap& map, const GenericCaps& caps, const GenericInput& in, uint32_t mask = 0);

// The user's mappings (from the configuration, and from the Controllers page).
// SetMap with an invalid map is ignored; ResetMap goes back to DefaultMap.
void SetMap(const std::string& key, const PadMap& map);
bool GetMap(const std::string& key, PadMap& map); // false: the model has none of the user's
void ResetMap(const std::string& key);
std::vector<std::string> MapKeys();
// The models the user asked to leave alone ("this is not a pad").
void SetIgnored(const std::vector<std::string>& keys);
std::vector<std::string> Ignored();

// Device layer -> here. False (and nothing added) when it does not look like a pad.
// A pad that is added is listed only from the first time a button goes down on
// it (that press is not handed to the menu): some keyboard receivers also
// call part of themselves a game pad and never press anything.
bool ArriveGeneric(uint64_t handle, const DeviceInfo& info, const GenericCaps& caps, const std::string& name);
void FeedGeneric(uint64_t handle, const GenericInput& in);
// Device paths of XInput devices carry "IG_": those are read through XInput only.
bool IsXInputPath(const std::wstring& path);
// Whether a device that is none of the known pads may be read as a generic
// one. Not Nintendo's (Joy-Con grip, the NSO pads: they need words of their
// own and would read as garbage) nor Microsoft's (Xbox pads, XInput's even
// when their path does not say so, e.g. on Bluetooth through xinputhid).
bool GenericAllowed(uint16_t vendor, uint16_t product);
// The VID_xxxx&PID_xxxx of a device path; false if it has none.
bool PathVidPid(const std::wstring& path, uint16_t& vendor, uint16_t& product);

// Every generic pad as it is, for the configuration page (ignored ones too).
struct RawPad {
    std::string id, key, name;
    uint16_t vendor = 0, product = 0, version = 0;
    Link link = Link::Usb;
    GenericCaps caps;
    GenericInput in;
    PadMap map;
    int from = 0;
    bool ignored = false;
    bool active = false; // a button has gone down on it (before that it is not listed: see ArriveGeneric)
    int player = 0;
};
std::vector<RawPad> RawSnapshot();

// Test states: replaces the connected pads by made-up ones ("ds5 pro jc xbox",
// each optionally followed by ":<battery>"; generic ones: "hori" a HORIPAD
// for Nintendo Switch, "gen" an unknown 12-button pad with two sticks, "hat"
// an unknown 8-button pad with a hat and one stick); DebugChord presses L+R
// on the n-th of them.
void DebugFake(const std::string& spec);
bool DebugFaking();
void DebugChord(int index);
// Puts the n-th made-up pad (XInput ones after the others) in this state.
void DebugHold(int index, const State& held);
// Puts the n-th made-up generic pad's raw inputs in this state.
void DebugFeedGeneric(int index, const GenericInput& in);

} // namespace pads
