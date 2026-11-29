// The friends pages of the user page: "Lista de amigos", a friend's profile,
// "Buscar por clave de amigo" with its number pad and the request it sends,
// "Solicitudes de amistad recibidas" / "enviadas", and the switch that turns
// sharing on and off. Included by ui.cpp inside its namespace (the pages are
// drawn with that file's helpers and the user page's own rows); what goes
// over the network is in friends.h.
//
// None of this was captured on the console with friends or requests in it
// (the owner's list was not recorded, his request lists were empty, and the
// search pages need a connection to Nintendo), so the layout here is
// NSW-Home's, built from the page's own parts: the rows and headings of
// "Ajustes de usuario", the friend list's cards, the disc and name of the
// picture chooser, the box cursor, the dialogs. A friend's history is laid
// out as the rows of the user's own, which were measured, each game with its
// picture (see "the pictures of friends' games" below).

enum class FSub { None, Pad, Found, Profile, Received, Sent, Asker, Asked };
FSub fSub = FSub::None;
std::wstring fPad;             // the digits typed so far
int fPadSel = 0;               // the key under the cursor: 1-9, then delete, 0, accept
friends::Card fFound;          // whose card the search found
std::string fProfile;          // the code of the friend whose profile is open
int fSavedRow = 0;             // the page's focus, put back when the profile closes
bool fSavedIn = false;
float fSavedScroll = 0;
double fLookAt = -1;           // when the "searching" box came up
double fRefreshAt = -10;       // when "Actualizar" was last pressed
bool fInited = false;
bool fListValid = false;
unsigned fListVersion = 0;
std::string fListOwner;
std::vector<friends::Friend> fList;
// Friends' profile pictures, by the name friends::Friend::pic gives them, and
// the icons of their games, by the name friends::FriendIcon::pic gives. The
// bytes are the ones the friends module holds in memory (friends::PictureOf:
// whole, and checked there before they were kept); nothing is read from the
// disk or the network here. They are someone else's bytes all the same, so
// they are decoded by the strict path alone (Img::jpegOnly: the JPEG decoder,
// square, gfx::kStrictSide pixels at most), and one that does not decode is
// the disc. Only one picture is decoded for the first time in any frame
// (fPicDecodes counts them; FriendsFrame starts the count again).
std::map<std::string, Img> fPics;
int fPicDecodes = 0;
// The request lists: the card under the cursor, the scroll, the request open.
int fReqSel = 0;
float fReqScroll = 0;
Glide fReqGlide;
std::string fReqCode;
int fReqBtn = 0;               // on a received request's card: 0 Aceptar, 1 Rechazar

// The friend code is made from the user's identity (friends.h): whatever
// code the user was given before is replaced by it, once.
void FriendsSyncCodes() {
    if (userTest) return; // a --shot run keeps the codes of the data folder's config
    bool changed = false;
    for (User& user : cfg.users) {
        const std::string code = friends::OwnCode(user.id);
        if (friends::ValidCode(code) && code != user.friendCode) {
            user.friendCode = code;
            changed = true;
        }
    }
    if (changed) SaveConfig();
}

void FriendsEnsure() {
    if (fInited) return;
    fInited = true;
    // A --shot / --shotseq run stays off the network and off the disk.
    friends::Init(Narrow(DataDir()), userTest);
    FriendsSyncCodes();
}

std::wstring FriendCodeText(const std::string& code) {
    const std::wstring d = Widen(code);
    return d.size() != 12 ? std::wstring(L"—") : L"NH-" + d.substr(0, 4) + L"-" + d.substr(4, 4) + L"-" + d.substr(8);
}

// Text that came from someone else's status: one line, no control characters.
std::wstring FriendText(const std::string& utf8, size_t maxChars) {
    std::wstring w = Widen(utf8), out;
    for (wchar_t c : w)
        if (c >= 32 && c != 0x7F && out.size() < maxChars) out += c;
    lang::Ignore(out); // their words, not the menu's: never translated or reported
    return out;
}
// A game someone else named: the title this library has for it when the game
// is here too (their menu may be in another language), else their words.
std::wstring FriendGame(const std::string& titleId, const std::string& theirs) {
    if (titleId.size() == 16)
        for (const auto& g : games) {
            if (g.pc || g.titleId.size() != 16 || g.name.empty()) continue;
            bool same = true;
            for (size_t i = 0; i < 16 && same; i++)
                same = tolower(static_cast<unsigned char>(g.titleId[i])) == tolower(static_cast<unsigned char>(titleId[i]));
            if (!same) continue;
            lang::Ignore(g.name);
            return g.name;
        }
    return FriendText(theirs, 60);
}
std::wstring NickText(const std::string& nick) {
    std::wstring n = FriendText(nick, 20);
    return n.empty() ? std::wstring(L"Usuario") : n;
}
std::wstring FriendNick(const friends::Friend& f) {
    return NickText(f.st.nick); // from their request until a status is read
}

// A user's friends, the ones who are there first, then by when they last were.
const std::vector<friends::Friend>& FriendsOf(int u) {
    FriendsEnsure();
    const std::string& owner = cfg.users[u].id;
    unsigned v = friends::Version();
    if (!fListValid || v != fListVersion || owner != fListOwner) {
        fList = friends::List(owner);
        const int64_t t = friends::UnixNow();
        std::stable_sort(fList.begin(), fList.end(), [t](const friends::Friend& a, const friends::Friend& b) {
            bool ao = friends::Online(a, t), bo = friends::Online(b, t);
            if (ao != bo) return ao;
            if (ao) return a.st.state > b.st.state; // playing before in the menu
            return a.seen > b.seen;
        });
        fListValid = true;
        fListVersion = v;
        fListOwner = owner;
        // A picture no friend of this list is shown with any more, and an
        // icon no status of theirs lists any more, is let go of.
        for (auto it = fPics.begin(); it != fPics.end();) {
            bool shown = false;
            for (const auto& f : fList) {
                shown = shown || f.pic == it->first;
                // (And the icons of the games their status lists.)
                for (const auto& icon : f.icons) shown = shown || icon.pic == it->first;
            }
            if (shown) {
                ++it;
            } else {
                it->second.reset();
                it = fPics.erase(it);
            }
        }
    }
    return fList;
}

bool FriendsSharing(int u) {
    FriendsEnsure();
    return friends::Sharing(cfg.users[u].id);
}

// With sharing off nothing is read any more, so nobody is shown as present
// on the strength of what was last known.
int FriendsOnline(int u) {
    if (!FriendsSharing(u)) return 0;
    int n = 0;
    const int64_t t = friends::UnixNow();
    for (const auto& f : FriendsOf(u)) n += friends::Online(f, t) ? 1 : 0;
    return n;
}

void FriendsNoteDisc(int u, int colour) {
    FriendsEnsure();
    friends::SetColour(cfg.users[u].id, colour);
}

// Test runs ("friends-trace:<state>"): one line in <data>\friends_trace.txt
// for everything the pages tell the friends module about consent and about
// the user's own picture, so that a run without a window can be checked; the
// picture handed over is written beside it (friends_trace.jpg).
// "friends-tracet:<state>" also has the picture made on a thread of its own,
// as outside a test run.
bool fTrace = false, fTraceThread = false;
void FriendsTrace(const std::string& what, const std::string& owner) {
    if (!fTrace) return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, (DataDir() + L"\\friends_trace.txt").c_str(), L"ab") || !f) return;
    fprintf(f, "%s: sharing=%d terms=%d switch=%d wanted=%d\n", what.c_str(), friends::Sharing(owner) ? 1 : 0, friends::Terms(owner),
            friends::PictureOn(owner) ? 1 : 0, friends::PictureWanted(owner) ? 1 : 0);
    fclose(f);
}

// ---- the user's own picture, for their friends --------------------------------
// A user who shows their picture to friends (friends::PictureWanted: sharing,
// agreed to the text that names the picture, the switch on) has a small copy
// of it made and handed to the friends module, which does the rest
// (friends::SetPicture). For any other user nothing here runs at all: no copy
// is made and the module is handed nothing.
//
// The copy is made again from the pixels of the picture file every time
// (never the file's own bytes: a picture taken over from an emulator is
// whatever that emulator kept), kFSendSide pixels a side, at the first of
// kFSendQuality that fits what the module sends; none fits, or the file cannot
// be read: no picture, friends see the disc. A picture that is one of the
// ready-made discs is not sent as a picture: its colour is (TellDisc).
//
// Once after every start, and again whenever the picture changes (a path
// that changes one user's calls RefreshAvatar; Reset and an import, which
// change them all without it, FriendsFilesChanging) or the user begins to
// show it. A user who stops showing it has it taken away from the module. The
// reading and the encoding are done away from the drawing, one user at a
// time; a test run does them on the spot, to stay the same from run to run.

constexpr int kFSendSide = 128;
const int kFSendQuality[] = {75, 65, 55, 45, 35};

struct FSend {
    unsigned serial = 1; // goes up whenever the picture file may have changed
    unsigned given = 0;  // the `serial` of what the module was last handed in this run (0: nothing yet)
};
std::map<std::string, FSend> fSend; // by user id

// One copy being made: what its thread is given, and what it answers.
struct FEncode {
    std::string owner;
    std::wstring file;             // the user's picture
    std::wstring folder, original; // where an original is kept beside it, and how its name begins
    std::vector<uint32_t> palette; // the colours of the ready-made discs, 0xRRGGBB
    unsigned serial = 0;           // the user's `serial` when it began
    std::mutex reading;            // held while the picture file is open
    std::atomic<bool> stop{false}; // the picture is changing: the result will not be used
    std::atomic<bool> done{false};
    std::atomic<bool> failed{false}; // the work could not be done: no picture
    int disc = -1;                 // the picture is the ready-made disc of this colour
    std::string jpeg;              // the copy, as friends::SetPicture takes it; empty: none
};
std::shared_ptr<FEncode> fEncode;
// The icons of a user's games are being made (FriendsIconsFrame, further
// down): no profile picture is begun meanwhile, one thread at a time.
bool fSendBusy = false;

// Whether a picture is one of the ready-made discs (a flat colour with the
// initial in the middle, in white), told from its pixels: the flag kept with
// the user is not set by every path that makes one. Eight points round the
// edge, all within ten of the same colour of the palette (or of the grey a
// user without a name gets); and then the whole of it: more than half is that
// colour, and next to nothing (kDiscOther in a thousand) is anything but that
// colour, white, or what lies between the two where they meet. A picture with
// a flat ground in a colour of the palette (an emulator's own: a figure in
// the middle) fails the second part and stays a picture. The colour's index,
// or -1 for a picture.
constexpr int kDiscFlat = 16, kDiscOff = 56, kDiscOther = 15;
int TellDisc(const std::vector<uint8_t>& rgbPixels, int side, const std::vector<uint32_t>& palette) {
    if (side < 16 || rgbPixels.size() != static_cast<size_t>(side) * side * 3) return -1;
    const int a = 3, m = side / 2, z = side - 4;
    const int at[8][2] = {{a, a}, {m, a}, {z, a}, {a, m}, {z, m}, {a, z}, {m, z}, {z, z}};
    for (size_t c = 0; c <= palette.size(); c++) {
        const uint32_t colour = c < palette.size() ? palette[c] : 0x8C8C8C;
        int ground[3], toWhite[3], length = 0;
        for (int k = 0; k < 3; k++) {
            ground[k] = static_cast<int>((colour >> (16 - 8 * k)) & 255);
            toWhite[k] = 255 - ground[k];
            length += toWhite[k] * toWhite[k];
        }
        bool all = true;
        for (const auto& p : at) {
            const uint8_t* px = &rgbPixels[(static_cast<size_t>(p[1]) * side + p[0]) * 3];
            for (int k = 0; k < 3; k++) all = all && abs(static_cast<int>(px[k]) - ground[k]) <= 10;
        }
        if (!all) continue;
        // Every pixel against the line from the colour to white.
        size_t flat = 0, other = 0;
        const size_t count = static_cast<size_t>(side) * side;
        for (size_t i = 0; i < count; i++) {
            const uint8_t* px = &rgbPixels[i * 3];
            int from[3], along = 0, apart = 0, off = 0;
            for (int k = 0; k < 3; k++) {
                from[k] = static_cast<int>(px[k]) - ground[k];
                along += from[k] * toWhite[k];
                apart = (std::max)(apart, abs(from[k]));
            }
            along = (std::max)(0, (std::min)(along, length));
            for (int k = 0; k < 3; k++) off = (std::max)(off, abs(from[k] - (length ? toWhite[k] * along / length : 0)));
            flat += apart <= kDiscFlat ? 1 : 0;
            other += off > kDiscOff ? 1 : 0;
        }
        if (flat * 2 < count || other * 1000 > count * kDiscOther) return -1;
        // (The nameless grey has no place in the palette: the palette's own grey stands for it.)
        return c < palette.size() ? static_cast<int>(c) : static_cast<int>(palette.size()) - 1;
    }
    return -1;
}

// The thread's work. It uses nothing but what it was given: gfx::MakeThumbJpeg
// may be called from any thread, friends::PictureCanon only looks at bytes,
// pchost::List only reads the names in a folder.
void FriendsEncodeWork(FEncode& j) {
    // An original kept beside the picture (data.cpp, AvatarSource): it was
    // made from an image, and is never taken for a disc.
    bool kept = false;
    for (const pchost::Entry& e : pchost::List(j.folder))
        kept = kept || (!e.dir && e.name.size() > j.original.size() && !_wcsnicmp(e.name.c_str(), j.original.c_str(), j.original.size()) &&
                        (e.name.size() < 4 || _wcsicmp(e.name.c_str() + e.name.size() - 4, L".tmp")));
    for (int quality : kFSendQuality) {
        std::vector<uint8_t> out, pixels;
        {
            std::lock_guard<std::mutex> lk(j.reading);
            if (j.stop || !gfx::MakeThumbJpeg(j.file, kFSendSide, quality, 0x000000, out, &pixels)) return;
        }
        if (!kept && !j.palette.empty()) {
            j.disc = TellDisc(pixels, kFSendSide, j.palette);
            if (j.disc >= 0) return;
        }
        std::string canon;
        if (friends::PictureCanon(std::string(out.begin(), out.end()), canon) && canon.size() <= friends::kPicSendBytes) {
            j.jpeg = std::move(canon);
            return;
        }
    }
}

// The user's picture file is about to be written, or just was (RefreshAvatar).
// A copy being made of it at this moment is given up, and its file let go of
// before this returns (the reading takes a few thousandths of a second), so
// that the file can be written.
void FriendsPictureChanged(const std::string& userId) {
    fSend[userId].serial++;
    if (fEncode && fEncode->owner == userId) {
        fEncode->stop = true;
        std::lock_guard<std::mutex> lk(fEncode->reading);
    }
    Touch();
}

// A thread's work that cannot be done (no memory for a picture's pixels, a
// file that cannot be read whole) is work with no result: the user has no
// picture to show. Nothing a thread throws gets past here.
template <class Job, class Work>
void FriendsWorkSafely(const std::shared_ptr<Job>& j, Work work) {
    try {
        work(*j);
    } catch (...) {
        j->failed = true;
    }
    j->done = true;
}
// The work on a thread of its own; on the spot when a test run wants the same
// result every time, and when no thread can be started.
template <class Job, class Work>
void FriendsWorkStart(const std::shared_ptr<Job>& j, Work work, bool onTheSpot) {
    auto run = [j, work] { FriendsWorkSafely(j, work); };
    if (!onTheSpot) {
        try {
            std::thread(run).detach();
            return;
        } catch (...) {
        }
    }
    run();
}

// Once a frame: takes the copy that was being made, and starts the next.
void FriendsSendFrame() {
    // A user who does not show a picture (any more): what the module was
    // handed is taken away from it. It holds no picture of such a user, so
    // the one of before cannot begin to go out when the user shows it again,
    // before the one of then has been made and handed over.
    for (const User& user : cfg.users) {
        FSend& s = fSend[user.id];
        if (friends::PictureWanted(user.id)) continue;
        if (s.given) {
            friends::SetPicture(user.id, std::string());
            FriendsTrace("taken back: the picture handed over before", user.id);
        }
        s.given = 0; // handed over again if the user shows it later
    }
    if (fEncode) {
        if (!fEncode->done) {
            Touch(); // drawn again until it is there
            return;
        }
        const std::shared_ptr<FEncode> j = std::move(fEncode);
        fEncode.reset();
        bool user = false;
        for (const User& one : cfg.users) user = user || one.id == j->owner;
        FSend& s = fSend[j->owner];
        // Still that picture, still that user, still shown to friends: else
        // nothing is handed over (and it is made again if it is ever wanted).
        if (user && !j->stop && s.serial == j->serial && friends::PictureWanted(j->owner)) {
            if (j->failed) {
                friends::SetPicture(j->owner, std::string());
                FriendsTrace("handed over: no picture (it could not be made)", j->owner);
            } else if (j->disc >= 0) {
                friends::SetColour(j->owner, j->disc);
                friends::SetPicture(j->owner, std::string());
                FriendsTrace("handed over: disc of colour " + std::to_string(j->disc), j->owner);
            } else if (!j->jpeg.empty() && friends::SetPicture(j->owner, j->jpeg)) {
                friends::SetColour(j->owner, -1);
                FriendsTrace("handed over: picture of " + std::to_string(j->jpeg.size()) + " bytes", j->owner);
                FILE* f = nullptr;
                if (fTrace && !_wfopen_s(&f, (DataDir() + L"\\friends_trace.jpg").c_str(), L"wb") && f) {
                    fwrite(j->jpeg.data(), 1, j->jpeg.size(), f);
                    fclose(f);
                }
            } else {
                friends::SetPicture(j->owner, std::string());
                FriendsTrace("handed over: no picture (it could not be made)", j->owner);
            }
            s.given = s.serial;
        }
    }
    if (fSendBusy) return;
    for (const User& user : cfg.users) {
        FSend& s = fSend[user.id];
        if (!friends::PictureWanted(user.id)) continue;
        if (s.given == s.serial) continue;
        auto j = std::make_shared<FEncode>();
        j->owner = user.id;
        j->file = AvatarPath(user.id);
        j->folder = DataDir() + L"\\avatars";
        j->original = Widen(user.id) + L".src.";
        for (int i = 0; i < AvatarColours(); i++) j->palette.push_back(AvatarColour(i));
        j->serial = s.serial;
        fEncode = j;
        FriendsWorkStart(j, FriendsEncodeWork, userTest && !fTraceThread);
        Touch();
        return;
    }
}

// The request lists, newest first.
std::vector<friends::Request> FriendsRequests(int u, bool received) {
    FriendsEnsure();
    if (u < 0 || u >= static_cast<int>(cfg.users.size())) return {};
    std::vector<friends::Request> list = received ? friends::Received(cfg.users[u].id) : friends::Outgoing(cfg.users[u].id);
    std::stable_sort(list.begin(), list.end(), [](const friends::Request& a, const friends::Request& b) { return a.at > b.at; });
    return list;
}
int FriendsWaiting(int u) {
    return static_cast<int>(FriendsRequests(u, true).size());
}
// The value of the two request rows: how many there are (nothing for none).
std::wstring FriendsRequestsValue(int u, bool received) {
    size_t n = FriendsRequests(u, received).size();
    return n ? std::to_wstring(n) : std::wstring();
}
// The grey line under "Añadir un amigo" while requests wait, as "En línea: 2" under the list.
std::wstring FriendsRequestsSub(int u) {
    int n = FriendsWaiting(u);
    return n ? L"Solicitudes: " + std::to_wstring(n) : std::wstring();
}

// HOME: a user with requests waiting gets a small dot at the top right of
// the picture (where the console puts its own mark), in the accent colour.
void FriendsMarkUser(int u, float cx, float cy, float r) {
    if (u < 0 || u >= static_cast<int>(cfg.users.size()) || FriendsWaiting(u) == 0) return;
    Theme T = Th();
    const float d = r * 0.72f, dot = (std::max)(5.0f, r * 0.2f);
    Circle(cx + d, cy - d, dot + 2.5f, T.bg);
    Circle(cx + d, cy - d, dot, T.accent);
}

// "Hace 23 horas", as the console's own list words it.
std::wstring FriendAgo(int64_t s) {
    if (s < 60) return L"Hace un momento";
    int64_t m = s / 60, h = m / 60, d = h / 24;
    if (m < 60) return L"Hace " + std::to_wstring(m) + (m == 1 ? L" minuto" : L" minutos");
    if (h < 24) return L"Hace " + std::to_wstring(h) + (h == 1 ? L" hora" : L" horas");
    return L"Hace " + std::to_wstring(d) + (d == 1 ? L" día" : L" días");
}

struct FLine {
    std::wstring a, b;
    bool online = false;
};
FLine FriendLine(const friends::Friend& f, bool reading = true) {
    const int64_t t = friends::UnixNow();
    if (!f.known) return {L"Desconectado", L"", false};
    if (reading && friends::Online(f, t)) {
        if (f.st.state == friends::Playing) return {L"Jugando a", FriendGame(f.st.gameId, f.st.game), true};
        return {L"En el menú", L"", true};
    }
    return {L"Desconectado", FriendAgo((std::max)(int64_t{0}, t - f.seen)), false};
}
std::wstring FriendLineJoined(const friends::Friend& f) {
    FLine l = FriendLine(f);
    if (l.b.empty()) return l.a;
    return l.online ? l.a + L" " + l.b : l.a + L" · " + l.b;
}

// Someone who is not a friend (yet) is the disc of the colour they chose with
// their initial, or one picked by their code when they use a picture: no
// picture goes to whoever only has the code (a friend's does: DrawFriendDisc).
void DrawPersonDisc(const std::string& code, const std::string& nick, int colour, float cx, float cy, float r) {
    int c = colour;
    if (c < 0) {
        c = 0;
        for (char ch : code) c = c * 7 + (ch - '0');
    }
    DrawDisc(cx, cy, r, rgb(AvatarColour((std::max)(0, c) % AvatarColours())), InitialOf(NickText(nick)));
}
// The picture by that name, ready to be drawn, or null: the module holds no
// bytes by it, or it would have to be decoded now and another picture already
// was in this frame (it gets its turn in the next one).
Img* FriendPicture(const std::string& name) {
    auto it = fPics.find(name);
    if (it == fPics.end()) {
        std::string bytes;
        if (!friends::PictureOf(name, bytes) || bytes.empty()) return nullptr;
        Img im;
        // The module only keeps what passes this; asked again here, so that
        // no decoder on any system is ever given anything else, whatever
        // put the bytes there. One that fails stays in the map with no
        // bytes: it is not looked at again, and is the disc.
        if (friends::PictureCheck(bytes)) {
            im.mem.assign(bytes.begin(), bytes.end());
            im.maxSize = gfx::kStrictSide;
            im.jpegOnly = true;
        }
        it = fPics.emplace(name, std::move(im)).first;
    }
    Img& im = it->second;
    if (im.empty()) return nullptr;
    if (!gfx::Decoded(im)) {
        if (fPicDecodes > 0) {
            Touch();
            return nullptr;
        }
        fPicDecodes++;
    }
    return &im;
}
// A friend: the picture they show their friends, when the module has it (see
// fPics), in the place and at the size of the disc; the disc otherwise, and
// while the picture waits its turn to be decoded.
void DrawFriendDisc(const friends::Friend& f, float cx, float cy, float r) {
    if (!f.pic.empty()) {
        if (Img* im = FriendPicture(f.pic)) {
            Image(*im, cx - r, cy - r, r * 2, r * 2, 1, 1);
            if (!im->failed) return;
        }
    }
    DrawPersonDisc(f.code, f.st.nick, f.st.colour, cx, cy, r);
}

// ---- the pictures of friends' games ---------------------------------------------
// A game a friend's status names is shown with a picture when there is one,
// looked for in this order:
//   1. The user's own library: the same game (the same title ID) is drawn
//      with the user's own picture of it, whole and sharp, and nothing is
//      asked of anyone.
//   2. The small icon the friend's PC sends (friends::Friend::icons), once
//      the friends module holds it: its bytes from friends::PictureOf, through
//      the same strict path as a friend's profile picture (FriendPicture).
//      Only what is on screen, or about to be, is asked for (FriendsWantFrame).
//   3. Neither: no picture (a history row shows a plain square in its place).
// Only games with a console title ID have one: a title ID is what says that
// two PCs mean the same game, and a friend's PC sends no other icon.

const friends::Friend* FriendByCode(int u, const std::string& code);
int UserSectionIndex(const char* id);

bool FriendTitleId(const std::string& id) {
    if (id.size() != 16) return false;
    for (char c : id)
        if (!isxdigit(static_cast<unsigned char>(c))) return false;
    return true;
}
std::string FriendLowerId(std::string id) {
    for (char& c : id) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return id;
}
// The same title ID, in whichever case each is written (nothing is copied:
// this is asked of every game of the library, for every game drawn).
bool FriendSameId(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (tolower(static_cast<unsigned char>(a[i])) != tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

// The user's own game with that title ID, when its picture can be shown.
Game* FriendGameMine(const std::string& titleId) {
    if (!FriendTitleId(titleId)) return nullptr;
    for (Game& g : games)
        if (!g.pc && FriendSameId(g.titleId, titleId)) return g.icon.empty() || g.icon.failed ? nullptr : &g;
    return nullptr;
}

// The icon the friend's status announces for that game, or null.
const friends::FriendIcon* FriendIconOf(const friends::Friend& f, const std::string& titleId) {
    if (!FriendTitleId(titleId)) return nullptr;
    const std::string id = FriendLowerId(titleId);
    for (const friends::FriendIcon& icon : f.icons)
        if (icon.id == id) return &icon;
    return nullptr;
}

// The picture to draw for a game of that friend's status, or null for none
// (yet: an icon that has arrived waits its turn to be decoded like a profile
// picture, one a frame).
Img* FriendGameImage(const friends::Friend& f, const std::string& titleId) {
    if (Game* mine = FriendGameMine(titleId)) return &mine->icon;
    const friends::FriendIcon* icon = FriendIconOf(f, titleId);
    if (!icon || !icon->ready) return nullptr;
    Img* im = FriendPicture(icon->pic);
    return im && !im->failed ? im : nullptr;
}

// A row of a friend's history: the game's picture, square, or the plain
// square that stands for a game with none.
void DrawFriendGameArt(const friends::Friend& f, const std::string& titleId, float x, float y, float size) {
    if (Img* im = FriendGameImage(f, titleId)) {
        Image(*im, x, y, size, size);
        if (!im->failed) return;
    }
    Theme T = Th();
    Rect(x, y, size, size, T.tile);
    // The outline of a picture, small, in the middle: nothing to show here.
    const float s = size * 0.36f, cx = x + size / 2, cy = y + size / 2;
    RRectStroke(cx - s / 2, cy - s / 2, s, s, s * 0.14f, alpha(T.sub, 0.55f), (std::max)(1.0f, size * 0.02f));
    Circle(cx - s * 0.2f, cy - s * 0.18f, s * 0.09f, alpha(T.sub, 0.55f));
}

// The friend list's card of someone who is playing: the game's picture,
// small, over the lower right of the disc, rimmed in the card's own colour as
// the mark for waiting requests is. Nothing when there is no picture.
//
// The user's own picture of the game is far larger than the badge, and drawn
// that small it comes out grainy: the badge has a small decode of the same
// file, of its own (fBadges, by the file; kFBadgeSide pixels, which is the
// badge on a screen twice as large as the console's). They are let go of
// when the library has been read again, and before the files change
// (FriendsFilesChanging). The first decode takes its turn with the pictures
// of friends (fPicDecodes); until then the badge is drawn from the large one.
constexpr int kFBadgeSide = 96;
std::map<std::wstring, Img> fBadges;
const Game* fBadgesOf = nullptr; // the library they are of: its list, and how long it is
size_t fBadgesCount = 0;
void FriendsDropBadges() {
    for (auto& kv : fBadges) kv.second.reset();
    fBadges.clear();
}
Img* FriendBadgeImage(const friends::Friend& f) {
    Game* mine = FriendGameMine(f.st.gameId);
    if (!mine || mine->icon.path.empty()) return FriendGameImage(f, f.st.gameId);
    if (fBadgesOf != games.data() || fBadgesCount != games.size()) {
        FriendsDropBadges();
        fBadgesOf = games.data();
        fBadgesCount = games.size();
    }
    Img& own = fBadges[mine->icon.path];
    if (own.empty()) {
        own.path = mine->icon.path;
        own.maxSize = kFBadgeSide;
    }
    if (own.failed) return &mine->icon;
    if (!gfx::Decoded(own)) {
        if (fPicDecodes > 0) {
            Touch();
            return &mine->icon;
        }
        fPicDecodes++;
    }
    return &own;
}
void DrawFriendGameBadge(const friends::Friend& f, float cx, float cy, Color ground) {
    Img* im = FriendBadgeImage(f);
    if (!im) return;
    const float size = Px(48), rim = 2.5f, x = cx - size / 2, y = cy - size / 2;
    RRect(x - rim, y - rim, size + 2 * rim, size + 2 * rim, Px(6) + rim, ground);
    Image(*im, x, y, size, size, 1, 0, Px(6));
}

// What the friends module is asked to fetch (friends::WantPictures): the icons
// of friends' games that are on screen or about to be, that the user has no
// picture of their own for, the most wanted first.
//   - A friend's profile is open: the games of that history, from the top;
//     then what the list behind it shows.
//   - The list is on screen: the game each friend there is playing, in the
//     list's order; then the history of the friend under the cursor, whose
//     profile one press opens.
//   - Neither: nothing.
// Icons the module already holds stay in the list while they are on screen:
// what is asked for is the last to go when the module makes room. Worked out
// again when the list is rebuilt (FriendsOf) and whenever what is on screen
// changes; a user who does not share is shown nobody as playing and asks for
// nothing.
std::string fWantOwner, fWantKey;
void FriendsWantFrame() {
    const bool page = S2() && !stack.empty() && stack.back() == Scr::User && uSub == USub::None && pageUser >= 0 &&
                      pageUser < static_cast<int>(cfg.users.size());
    const bool profile = page && fSub == FSub::Profile;
    const bool list = page && fSub == FSub::None && UserSectionIndex("friends") == userShown;
    const std::string owner = profile || list ? cfg.users[pageUser].id : std::string();
    if (owner.empty() && fWantOwner.empty()) return;
    if (owner != fWantOwner) {
        if (!fWantOwner.empty()) friends::WantPictures(fWantOwner, {}); // nothing of theirs is on screen any more
        fWantOwner = owner;
        fWantKey.clear();
        if (owner.empty()) return;
    }
    const auto& all = FriendsOf(pageUser);
    const int focus = list && userInRows && userRow >= 0 && userRow < static_cast<int>(all.size()) ? userRow : -1;
    const bool sharing = friends::Sharing(owner);
    const std::string key = std::to_string(fListVersion) + (profile ? "p" + fProfile : "l" + std::to_string(focus)) + (sharing ? "s" : "") +
                            "/" + std::to_string(games.size()) + "/" + std::to_string(reinterpret_cast<uintptr_t>(games.data()));
    if (key == fWantKey) return;
    fWantKey = key;
    std::vector<std::pair<std::string, std::string>> want;
    auto ask = [&](const friends::Friend& f, const std::string& titleId) {
        const friends::FriendIcon* icon = FriendIconOf(f, titleId);
        if (!icon || FriendGameMine(titleId)) return;
        const auto one = std::make_pair(f.code, icon->pic);
        if (std::find(want.begin(), want.end(), one) == want.end()) want.push_back(one);
    };
    auto history = [&](const friends::Friend& f) {
        for (const auto& g : f.st.games) ask(f, g.id);
    };
    auto playing = [&] {
        const int64_t t = friends::UnixNow();
        for (const auto& f : all)
            if (f.known && friends::Online(f, t) && f.st.state == friends::Playing) ask(f, f.st.gameId);
    };
    if (sharing) {
        if (profile) {
            if (const friends::Friend* f = FriendByCode(pageUser, fProfile)) history(*f);
            playing();
        } else {
            playing();
            if (focus >= 0) history(all[focus]);
        }
    }
    friends::WantPictures(owner, want);
    if (fTrace) {
        std::string said;
        for (const auto& w : want) said += " " + w.first.substr(w.first.size() > 2 ? w.first.size() - 2 : 0) + ":" + w.second.substr(0, 8);
        FriendsTrace("icons asked for (" + std::string(profile ? "a profile" : "the list") + "): " + std::to_string(want.size()) + said, owner);
    }
}

// ---- the icons of the user's own games, for their friends -----------------------
// A user who shares (nothing more is asked: what they play is what sharing
// shows their friends) has small copies made of the pictures of the games
// they played last, and handed to the friends module (friends::SetIcons),
// which chooses the ones that go out and does the rest. For a user who does
// not share nothing here runs: no copy is made, the module is handed nothing.
//
// Only games with a console title ID. The picture of a program of this PC may
// be any image its user chose, so it never leaves the PC: such a program is
// passed over before its picture's file is even named (FriendsIconGames), and
// so is a game file whose title ID could not be read.
//
// Up to kFIconGames games, the one being played first, then in the order they
// were last played. Each copy is made from the pixels of the picture's file
// (never the file's own bytes), at the first size and quality of kFIconTry
// that fits what the module sends; none fits, or the file cannot be read:
// that game has no icon. Once after every start, and again whenever those
// games or their order change (the history, a picture that was not there) or
// the library has been read again (a game's picture is written again when
// its file changed). All of one user's are made in one go, away from the
// drawing, and never while a profile picture is being made (one thread at a
// time); a test run makes them on the spot, to stay the same from run to run.

constexpr size_t kFIconGames = 12; // as many as the module holds
struct FIconTry {
    int side, quality;
};
const FIconTry kFIconTry[] = {{112, 70}, {112, 60}, {112, 50}, {112, 40}, {96, 50}, {96, 40}};
constexpr uint32_t kFIconMatte = 0x2D2D2D; // under a picture's transparent parts

// One user's icons being made: what the thread is given, and what it answers.
struct FIcons {
    struct One {
        std::string id;    // title ID, small letters
        std::wstring file; // the game's picture
        std::string jpeg;  // the copy, as friends::SetIcons takes it; empty: none
    };
    std::string owner;
    std::string made;                // what they were made from (FriendsIconsOf)
    std::vector<One> games;          // in the order to hand over
    std::vector<std::wstring> passed; // for the trace: the programs passed over for having no console title ID
    std::mutex reading;              // held while a picture's file is open
    std::atomic<bool> stop{false};   // the files are about to change: the result will not be used
    std::atomic<bool> done{false};
    std::atomic<bool> failed{false}; // (never set by this work, which keeps what goes wrong to the game it went wrong for)
};
std::shared_ptr<FIcons> fIcons;
std::map<std::string, std::string> fIconsGiven; // by user id: the `made` of what the module was last handed in this run
std::vector<std::string> fIconsSaid;            // (test runs: the users whose not sharing was written down)

// The games whose icons a user's friends may get, the most wanted first.
std::vector<FIcons::One> FriendsIconGames(int u, std::vector<std::wstring>* passed) {
    std::vector<FIcons::One> out;
    auto take = [&](const Game& g) {
        if (g.pc || !FriendTitleId(g.titleId)) {
            if (passed) passed->push_back(g.name);
            return;
        }
        if (g.icon.path.empty() || out.size() >= kFIconGames) return;
        const std::string id = FriendLowerId(g.titleId);
        for (const auto& have : out)
            if (have.id == id) return;
        out.push_back({id, g.icon.path, std::string()});
    };
    if (u == cfg.currentUser && !runningId.empty())
        if (const Game* g = FindGame(runningId)) take(*g);
    for (const auto& e : UserHistory(u)) take(*e.second);
    return out;
}
// What tells one set of them from another: the games, their order and their
// files, and the library they are of (it is a new list after every reading).
std::string FriendsIconsOf(const std::vector<FIcons::One>& list) {
    std::string made = std::to_string(reinterpret_cast<uintptr_t>(games.data())) + "/" + std::to_string(games.size());
    for (const auto& g : list) made += "|" + g.id + "=" + Narrow(g.file);
    return made;
}

// The thread's work. As FriendsEncodeWork, it uses nothing but what it was
// given. A picture that cannot be worked on at all (no memory for it) leaves
// that game without an icon, and the others are still made.
void FriendsIconsWork(FIcons& j) {
    for (auto& g : j.games) try {
            for (const FIconTry& t : kFIconTry) {
                std::vector<uint8_t> out;
                {
                    std::lock_guard<std::mutex> lk(j.reading);
                    if (j.stop) return;
                    if (!gfx::MakeThumbJpeg(g.file, t.side, t.quality, kFIconMatte, out)) break;
                }
                std::string canon;
                if (friends::PictureCanon(std::string(out.begin(), out.end()), canon) && canon.size() <= friends::kIconSendBytes) {
                    g.jpeg = std::move(canon);
                    break;
                }
            }
        } catch (...) {
            g.jpeg.clear();
        }
}

// Once a frame: takes the icons that were being made; `tick` (once a second):
// looks whether some user's have to be made, and starts on the first.
void FriendsIconsFrame(bool tick) {
    if (fIcons) {
        if (!fIcons->done) {
            Touch(); // drawn again until they are there
            return;
        }
        const std::shared_ptr<FIcons> j = std::move(fIcons);
        fIcons.reset();
        fSendBusy = false;
        bool user = false;
        for (const User& one : cfg.users) user = user || one.id == j->owner;
        // Still that user, still sharing, and not given up half way: else
        // nothing is handed over (and they are made again: at once when they
        // were given up, when the user shares otherwise).
        if (user && !j->stop && friends::Sharing(j->owner)) {
            std::vector<friends::IconOut> list;
            std::string said;
            for (const auto& g : j->games) {
                if (g.jpeg.empty() || !FriendTitleId(g.id)) continue;
                list.push_back({g.id, g.jpeg});
                said += " " + g.id + ":" + std::to_string(g.jpeg.size());
                FILE* f = nullptr;
                if (fTrace && !_wfopen_s(&f, (DataDir() + L"\\friends_trace_icon_" + Widen(g.id) + L".jpg").c_str(), L"wb") && f) {
                    fwrite(g.jpeg.data(), 1, g.jpeg.size(), f);
                    fclose(f);
                }
            }
            const int taken = friends::SetIcons(j->owner, list);
            fIconsGiven[j->owner] = j->made;
            if (fTrace) {
                std::string passed;
                for (const auto& name : j->passed) passed += (passed.empty() ? "" : ", ") + Narrow(name);
                FriendsTrace("icons handed over: " + std::to_string(list.size()) + " of " + std::to_string(j->games.size()) + " games (the module took " +
                                 std::to_string(taken) + "):" + said + "; passed over for having no console title ID: " +
                                 (passed.empty() ? "none" : passed),
                             j->owner);
            }
        }
    }
    if (!tick || fEncode || scanning || cfg.users.empty()) return;
    for (int i = 0; i < static_cast<int>(cfg.users.size()); i++) {
        const std::string& id = cfg.users[i].id;
        if (!friends::Sharing(id)) {
            fIconsGiven.erase(id); // handed over again if the user shares later
            if (fTrace && std::find(fIconsSaid.begin(), fIconsSaid.end(), id) == fIconsSaid.end()) {
                fIconsSaid.push_back(id);
                FriendsTrace("icons: the user does not share, none made and none handed over", id);
            }
            continue;
        }
        auto j = std::make_shared<FIcons>();
        j->owner = id;
        j->games = FriendsIconGames(i, fTrace ? &j->passed : nullptr);
        j->made = FriendsIconsOf(j->games);
        const auto given = fIconsGiven.find(id);
        if (given != fIconsGiven.end() && given->second == j->made) continue;
        fIcons = j;
        fSendBusy = true;
        FriendsWorkStart(j, FriendsIconsWork, (userTest && !fTraceThread) || j->games.empty()); // (nothing to make: no thread for it)
        Touch();
        return;
    }
}

// The files of pictures are about to be removed or written over, all of them
// (Reset, an import): no thread of this page has one open when this returns,
// what the threads were making is not used, and every user's picture is made
// again from what is there afterwards (FriendsFilesChanged, when it is).
std::vector<std::string> fUsersBefore;
void FriendsFilesChanging() {
    fUsersBefore.clear();
    for (const User& user : cfg.users) {
        fUsersBefore.push_back(user.id);
        FriendsPictureChanged(user.id);
    }
    if (fIcons) {
        fIcons->stop = true;
        std::lock_guard<std::mutex> lk(fIcons->reading);
    }
    FriendsDropBadges();
}
// And the settings have been read again after it: the users may be others.
// The pictures of those there now are marked once more (the files are the
// new ones only now); one who is gone has no picture and no icons left with
// the friends module.
void FriendsFilesChanged() {
    for (const User& user : cfg.users) FriendsPictureChanged(user.id);
    for (const std::string& id : fUsersBefore) {
        bool still = false;
        for (const User& user : cfg.users) still = still || user.id == id;
        if (still) continue;
        friends::SetPicture(id, std::string());
        friends::SetIcons(id, {});
        fSend.erase(id);
        fIconsGiven.erase(id);
    }
    fUsersBefore.clear();
}
// A user is about to be removed: their picture's file is let go of, and the
// friends module is left with no picture of theirs and their switch off.
// (What the module keeps of a user stays in friends.dat, and an emulator's
// profile taken over again later is the same user again: whoever that is
// turns the switch on knowingly, it is not found on.)
void FriendsUserGoing(const std::string& userId) {
    FriendsEnsure();
    FriendsPictureChanged(userId);
    friends::SetPictureOn(userId, false);
    friends::SetPicture(userId, std::string());
    FriendsTrace("user removed: switch off, no picture", userId);
}

const friends::Friend* FriendByCode(int u, const std::string& code) {
    for (const auto& f : FriendsOf(u))
        if (f.code == code) return &f;
    return nullptr;
}

int UserSectionIndex(const char* id) {
    const std::vector<USection> secs = UserSections();
    for (int i = 0; i < static_cast<int>(secs.size()); i++)
        if (secs[i].id == id) return i;
    return -1;
}

void FriendsCloseSub() {
    if (fSub == FSub::Profile) {
        userRow = fSavedRow;
        userInRows = fSavedIn;
        userScroll = fSavedScroll;
        userGlide = Glide();
    }
    fSub = FSub::None;
}

// ---- consent, the switch ----------------------------------------------------

// What agreeing to share means; the same words wherever the question comes up.
std::wstring FriendsConsentText() {
    return L"Quienes tengan tu clave de amigo podrán ver tu apodo\ny el color de tu icono, y enviarte solicitudes de amistad.\n\n"
           L"Solo los amigos que aceptes verán tu imagen de perfil,\na qué juegas, tu tiempo de juego y si estás conectado.\n\n"
           L"Se comparte a través de una red pública entre pares,\nque puede ver tu dirección IP.";
}

// The user agreed to that text, wherever it was shown: sharing is on, under
// the terms that name the profile picture (friends::kTermsVersion), and the
// picture's own switch is on, since the text they agreed to says friends will
// see it. (Sharing last: nothing goes out under terms older than these.)
void FriendsAccept(const std::string& owner) {
    friends::SetTerms(owner, friends::kTermsVersion);
    friends::SetPictureOn(owner, true);
    friends::SetSharing(owner, true);
    FriendsTrace("accepted the text", owner);
}

// Said once, before anything of the user's leaves the PC; `then` runs if they agree.
void FriendsConsent(int u, std::function<void()> then) {
    if (FriendsSharing(u)) {
        then();
        return;
    }
    Ask(FriendsConsentText(), {L"Ahora no", L"Aceptar"}, [u, then](int b) {
        if (b != 1 || u >= static_cast<int>(cfg.users.size())) return;
        FriendsAccept(cfg.users[u].id);
        then();
    });
    dlg.sel = 0; // agreeing to send something off the PC is never the button a stray press lands on
}

void FriendsToggleSharing(int u) {
    if (!FriendsSharing(u)) {
        FriendsConsent(u, [] {});
        return;
    }
    Ask(L"¿Quieres dejar de compartir tu actividad?\n\nTus amigos te verán sin conexión, nadie podrá encontrarte\n"
        L"con tu clave ni enviarte solicitudes, y el estado de tus\namigos dejará de actualizarse.",
        {L"Cancelar", L"Desactivar"}, [u](int b) {
            if (b == 1 && u < static_cast<int>(cfg.users.size())) friends::SetSharing(cfg.users[u].id, false);
        });
}

// ---- the picture: its switch, and the question for who agreed before it ------
// Someone who turned sharing on before pictures went to friends agreed to a
// text that named the nickname, the disc's colour and the activity, and no
// picture (friends::Terms below kTermsVersion). Everything they had goes on
// as it was; the picture stays on the PC until they are asked, once, with a
// short box: when one of the two friends sections of their page is on screen
// (after half a second of it, "Ahora no" focused, deaf at first like the
// question at a start). Either answer is remembered as having seen the terms
// of now, and the box never comes back; only "Compartir" turns the picture's
// switch on. A box taken away unanswered (HOME) is no answer: it comes back
// in another run, and until then the switch row asks the same question.
// A user who does not share is not asked: turning sharing on shows the whole
// text, which names the picture.

bool fTermsArmed = false;            // a real start (ui::FirstStart ran), or a test state that asks for the box
std::vector<std::string> fTermsSeen; // the users the box came up for in this run
double fTermsCalm = -1;              // since when a friends section has been all there is

bool FriendsPictureShown(int u) {
    FriendsEnsure();
    const std::string& id = cfg.users[u].id;
    return friends::PictureOn(id) && friends::Terms(id) >= friends::kTermsVersion;
}

void FriendsPictureQuestion(int u) {
    const std::string id = cfg.users[u].id;
    Ask(L"Ahora puedes mostrar tu imagen de perfil a tus amigos.\nSolo la verán los amigos que aceptes.\n\n¿Quieres compartirla?",
        {L"Ahora no", L"Compartir"}, [id](int b) {
            bool user = false;
            for (const User& one : cfg.users) user = user || one.id == id;
            if (!user) return;
            friends::SetTerms(id, friends::kTermsVersion); // answered, either way
            if (b == 1) friends::SetPictureOn(id, true);
            FriendsTrace(b == 1 ? "picture question: Compartir" : "picture question: Ahora no", id);
        });
    dlg.sel = 0; // as in FriendsConsent
}

// The row "Mostrar mi imagen a mis amigos" (there only while the user shares).
void FriendsTogglePicture(int u) {
    if (!FriendsSharing(u)) return;
    const std::string id = cfg.users[u].id;
    if (friends::Terms(id) < friends::kTermsVersion) {
        FriendsPictureQuestion(u); // never agreed to showing it: asked first
        return;
    }
    friends::SetPictureOn(id, !friends::PictureOn(id));
    FriendsTrace("picture switch pressed", id);
}

void FriendsTermsFrame() {
    if (!fTermsArmed) return;
    const int u = pageUser;
    const bool calm = !stack.empty() && stack.back() == Scr::User && uSub == USub::None && fSub == FSub::None && !dlg.open &&
                      !entry.open && !picker.open && !trans.on && fade <= 0 && u >= 0 && u < static_cast<int>(cfg.users.size()) &&
                      userShown >= 0 && (UserSectionIndex("friends") == userShown || UserSectionIndex("add_friend") == userShown);
    if (!calm || now < fTermsCalm) {
        fTermsCalm = -1;
        return;
    }
    const std::string id = cfg.users[u].id;
    if (!friends::Sharing(id) || friends::Terms(id) >= friends::kTermsVersion) return;
    for (const std::string& seen : fTermsSeen)
        if (seen == id) return;
    if (fTermsCalm < 0) fTermsCalm = now;
    if (now - fTermsCalm < 0.5) { // the page arrives first
        Touch();
        return;
    }
    fTermsSeen.push_back(id);
    FriendsPictureQuestion(u);
    dlg.deafUntil = now + 0.7; // it came up by itself: a press meant for the page is no answer
}

// ---- the question at a start ------------------------------------------------
// The first time NSW-Home is started for real and HOME is on screen (the
// first-start assistant done or left, the password given), the current user
// is asked once whether to share with friends: the consent box, "Ahora no"
// focused. Any answer is remembered in the settings (cfg.friendsAsked) and
// the question never comes back by itself; an install from before this
// question gets it at its next start. A user who already shares is not asked.
// The box takes no A or B for its first kFStartDeaf seconds: it comes up by
// itself, and a press meant for HOME must not count as "Ahora no" for good.
// With several users nothing is asked: the box does not say whose activity
// would be shared, so each of them turns it on from their own page.
// A box taken away unanswered (HOME, a game ending, the program closed) is
// not an answer: it is asked again at the next start, not in this one.
// Sharing can always be turned on later from "Añadir un amigo".
// Only the menu style that has the friends pages asks (S2): in the other one
// there would be no page to see the code on, to add a friend from or to stop
// sharing from. Nothing is remembered there, so the question comes once that
// style is chosen, in the same run or at a later start.

bool fStartArmed = false; // a real start (ui::FirstStart ran); never an offscreen run unless a test state arms it
bool fStartShown = false; // raised, or found unnecessary, in this run
double fStartCalm = -1;   // since when HOME has been all there is
constexpr double kFStartDeaf = 0.7;

void FriendsStartAgain() {
    fStartShown = false;
    fStartCalm = -1;
}

void FriendsStartFrame() {
    if (!fStartArmed || fStartShown || cfg.friendsAsked) return;
    if (!S2()) { // no friends pages in this style: not asked, and not marked as asked
        fStartCalm = -1;
        return;
    }
    const bool calm = stack.size() == 1 && stack.back() == Scr::Home && !dlg.open && !entry.open && !picker.open && !trans.on &&
                      fade <= 0 && runningId.empty() && pressAt < 0 && !pcLocked && !cfg.users.empty();
    if (!calm || now < fStartCalm) {
        fStartCalm = -1;
        return;
    }
    if (fStartCalm < 0) fStartCalm = now;
    if (now - fStartCalm < 0.5) { // HOME arrives first
        Touch();
        return;
    }
    const int u = (std::max)(0, (std::min)(cfg.currentUser, static_cast<int>(cfg.users.size()) - 1));
    const std::string id = cfg.users[u].id;
    fStartShown = true;
    if (cfg.users.size() > 1) return; // not asked, and not marked as asked
    if (FriendsSharing(u)) {
        cfg.friendsAsked = true;
        SaveConfig();
        return;
    }
    Ask(FriendsConsentText(), {L"Ahora no", L"Aceptar"}, [id](int b) {
        cfg.friendsAsked = true; // answered, either way
        SaveConfig();
        if (b != 1) return;
        for (const User& user : cfg.users)
            if (user.id == id) {
                FriendsAccept(id); // the same as agreeing anywhere else
                break;
            }
    });
    dlg.sel = 0; // as in FriendsConsent
    dlg.deafUntil = now + kFStartDeaf;
}

// ---- searching by code ------------------------------------------------------------

void FriendsSearch(int u) {
    FriendsConsent(u, [] {
        fPad.clear();
        fPadSel = 0;
        fSub = FSub::Pad;
    });
}

void FriendLookup() {
    const int u = pageUser;
    const std::string code = Narrow(fPad);
    if (!friends::ValidCode(code)) return;
    for (const auto& user : cfg.users)
        if (user.friendCode == code) {
            Info(L"Esa clave de amigo es de un usuario de esta consola.");
            return;
        }
    if (const friends::Friend* f = FriendByCode(u, code)) {
        Info(FriendNick(*f) + L" ya está en tu lista de amigos.");
        return;
    }
    friends::StartLookup(code);
    fLookAt = now;
    Ask(L"Buscando...", {L"Cancelar"}, [](int) {
        friends::CancelLookup();
        fLookAt = -1;
    });
    dlg.busy = true;
}

// The search's answer, once the box has been up for a second (an answer that
// came at once would otherwise flash it).
void FriendLookupPoll() {
    if (fLookAt < 0) return;
    Touch();
    if (!dlg.open || !dlg.busy || stack.back() != Scr::User) {
        // The box was closed from outside (HOME): nobody is waiting any more.
        friends::CancelLookup();
        fLookAt = -1;
        return;
    }
    if (now - fLookAt < 1.0) return;
    friends::Card c;
    friends::Look l = friends::LookupState(&c);
    if (l == friends::Look::Busy) return;
    fLookAt = -1;
    dlg.open = false;
    friends::CancelLookup();
    if (l == friends::Look::Found) {
        fFound = c;
        fSub = FSub::Found;
        PlaySfx(Sfx::Ok);
    } else if (l == friends::Look::NoNetwork) {
        Info(L"No se ha podido establecer la conexión.\n\nComprueba la conexión a internet e inténtalo de nuevo.");
    } else if (l == friends::Look::Unverified) {
        Info(L"No se ha podido comprobar quién tiene esta clave de amigo.\n\n"
             L"Puede que otra persona esté escribiendo en su lugar.\nInténtalo de nuevo más tarde.");
    } else {
        Info(L"No se ha encontrado ningún usuario con esa clave de amigo.\n\n"
             L"Comprueba la clave. Tu amigo debe usar NSW-Home\ny haber aceptado compartir su actividad.");
    }
}

// One key of the pad pressed, whatever pressed it (the pointer, A on a pad,
// the keyboard): keys 0-8 are "1" to "9", 9 erases, 10 is "0", 11 accepts.
// Every press makes exactly one sound, as on the password pad (LockKey): the
// click for a digit taken, the way-back sound for a digit erased, and the
// thud when the key can do nothing (pad full, pad empty, code incomplete).
// A key held down on the keyboard (`repeat`) thuds once when it can do no
// more, not thirty times a second until it is let go.
void FriendPadKey(int key, bool repeat = false) {
    static bool thudded = false; // the held key has had its thud
    if (!repeat) thudded = false;
    bool done = true;
    if (key == 9) {
        done = !fPad.empty();
        if (done) {
            fPad.pop_back();
            PlaySfx(Sfx::Back);
        }
    } else if (key == 11) {
        done = fPad.size() == 12;
        if (done) {
            PlaySfx(Sfx::Ok);
            FriendLookup();
        }
    } else {
        done = fPad.size() < 12;
        if (done) {
            fPad += static_cast<wchar_t>(key == 10 ? L'0' : L'1' + key);
            PlaySfx(Sfx::Ok);
        }
    }
    if (done || (repeat && thudded)) return;
    PlaySfx(Sfx::Bump);
    thudded = true;
}

// The keyboard types into the pad directly.
bool FriendPadOpen() {
    return fSub == FSub::Pad && uSub == USub::None && !stack.empty() && stack.back() == Scr::User && !dlg.open;
}
bool FriendPadChar(wchar_t c, bool repeat) {
    if (!FriendPadOpen()) return false;
    if (c >= L'0' && c <= L'9') {
        FriendPadKey(c == L'0' ? 10 : c - L'1', repeat);
    } else if (c == L'\b') {
        FriendPadKey(9, repeat);
    } else if (c == L'\r') {
        if (!repeat) FriendPadKey(11); // Enter held down accepts once
    } else if (c == 27) {
        PlaySfx(Sfx::Back);
        fSub = FSub::None;
    }
    return true;
}

constexpr float kFPadKeyW = 150, kFPadKeyH = 58, kFPadGap = 10, kFPadX = (1280 - 3 * kFPadKeyW - 2 * kFPadGap) / 2, kFPadY = 312;

void DrawFriendPad() {
    Theme T = Th();
    UserHeader(pageUser, L"Buscar por clave de amigo");
    Text(L"Introduce la clave de amigo de 12 cifras.", 0, 150, W, 36, 21.6f, T.text, Center);
    // The field: every character in a place of its own, so that the code
    // does not shift as it is typed.
    const float fw = 520, fh = 70, fx = (W - fw) / 2, fy = 208, cell = 22;
    RRect(fx, fy, fw, fh, 8, T.focusBg);
    std::wstring shown = L"NH-";
    for (size_t i = 0; i < 12; i++) {
        if (i && i % 4 == 0) shown += L'-';
        shown += i < fPad.size() ? fPad[i] : L'_';
    }
    float tx = W / 2 - cell * static_cast<float>(shown.size()) / 2;
    for (size_t i = 0; i < shown.size(); i++) {
        bool typed = shown[i] != L'_';
        Text(std::wstring(1, shown[i]), tx + cell * static_cast<float>(i), fy, cell, fh, 31, typed ? T.text : T.sub, Center);
    }
    static const wchar_t* const labels[12] = {L"1", L"2", L"3", L"4", L"5", L"6", L"7", L"8", L"9", L"Borrar", L"0", L"Aceptar"};
    for (int i = 0; i < 12; i++) {
        float x = kFPadX + (i % 3) * (kFPadKeyW + kFPadGap), y = kFPadY + (i / 3) * (kFPadKeyH + kFPadGap);
        bool word = i == 9 || i == 11, dim = (i == 11 && fPad.size() < 12) || (i == 9 && fPad.empty());
        RRect(x, y, kFPadKeyW, kFPadKeyH, 6, S2() ? T.focusBg : T.btn);
        Text(labels[i], x, y, kFPadKeyW, kFPadKeyH, word ? 20.0f : 27.0f, dim ? T.sub : T.text, Center);
        if (i == fPadSel) {
            CursorFill(S2() ? T.focusBg : T.btn);
            Cursor(x, y, kFPadKeyW, kFPadKeyH, 6);
        }
        AddHit(x, y, kFPadKeyW, kFPadKeyH, [i] {
            fPadSel = i;
            FriendPadKey(i);
        });
    }
    Footer({{L"B", fPad.empty() ? L"Atrás" : L"Borrar", Btn::B}, {L"+", L"Aceptar", Btn::Plus}, {L"A", L"Confirmar", Btn::A}});
    Touch();
}

void FriendPadButton(Btn b) {
    int col = fPadSel % 3, row = fPadSel / 3, to = fPadSel;
    if (b == Btn::Left && col > 0) to--;
    else if (b == Btn::Right && col < 2) to++;
    else if (b == Btn::Up && row > 0) to -= 3;
    else if (b == Btn::Down && row < 3) to += 3;
    if (to != fPadSel) {
        fPadSel = to;
        PlaySfx(Sfx::Move);
    } else if (b == Btn::Left || b == Btn::Right || b == Btn::Up || b == Btn::Down) {
        PlaySfx(Sfx::Bump);
        BumpCursor(b == Btn::Left ? -1.0f : b == Btn::Right ? 1.0f : 0.0f, b == Btn::Up ? -1.0f : b == Btn::Down ? 1.0f : 0.0f);
    } else if (b == Btn::A) {
        FriendPadKey(fPadSel);
    } else if (b == Btn::Plus) {
        FriendPadKey(11);
    } else if (b == Btn::B) {
        if (fPad.empty()) {
            PlaySfx(Sfx::Back);
            fSub = FSub::None;
        } else {
            FriendPadKey(9);
        }
    }
}

// A person's card in the middle of the page: whom a request is about.
void DrawPersonCard(const friends::Card& c, const std::wstring& line) {
    Theme T = Th();
    Circle(W / 2, 236, 86, T.avRing);
    DrawPersonDisc(c.code, c.nick, c.colour, W / 2, 236, 80);
    Text(NickText(c.nick), 0, 338, W, 46, 32, T.text, Center);
    CodeText(FriendCodeText(c.code), FriendCodeText(c.code), 0, 388, W, 30, 19.5f, T.sub, Center);
    if (!line.empty()) Text(line, 140, 418, W - 280, 30, kUNote, T.sub, Center);
}

// Buttons in a row under the card; `sel` is the focused one.
void DrawCardButtons(const std::vector<std::wstring>& labels, int sel, float w) {
    Theme T = Th();
    const float gap = 20, h = 62, ry = 476;
    const float total = static_cast<float>(labels.size()) * w + static_cast<float>(labels.size() - 1) * gap;
    for (size_t i = 0; i < labels.size(); i++) {
        const float x = (W - total) / 2 + static_cast<float>(i) * (w + gap);
        RRect(x, ry, w, h, 8, S2() ? T.focusBg : T.btn);
        Text(labels[i], x, ry, w, h, 22.5f, T.text, Center);
        if (static_cast<int>(i) == sel) {
            CursorFill(S2() ? T.focusBg : T.btn);
            Cursor(x, ry, w, h, 8);
        }
        const int k = static_cast<int>(i);
        AddHit(x, ry, w, h, [k] {
            fReqBtn = k;
            OnButtonImpl(Btn::A);
        });
    }
}

// Who the code belongs to: what anyone with the code may see (nickname and
// disc), and the request.
void DrawFriendFound() {
    Theme T = Th();
    UserHeader(pageUser, L"Añadir un amigo");
    DrawPersonCard(fFound, L"");
    DrawCardButtons({L"Enviar solicitud de amistad"}, 0, 420);
    Text(L"La solicitud puede tardar un par de minutos en llegar.", 0, 556, W, 30, kUNote, T.sub, Center);
    Footer({{L"B", L"Atrás", Btn::B}, {L"A", L"Confirmar", Btn::A}});
}

void FriendsGoSection(const char* id) {
    int i = UserSectionIndex(id);
    if (i >= 0) {
        UserGoSection(i);
        userShown = i;
    }
}

void FriendFoundButton(Btn b) {
    if (b == Btn::A) {
        PlaySfx(Sfx::Ok);
        const std::wstring nick = NickText(fFound.nick);
        friends::Sent r = pageUser < static_cast<int>(cfg.users.size()) ? friends::SendRequest(cfg.users[pageUser].id, fFound)
                                                                         : friends::Sent::Failed;
        fSub = FSub::None;
        switch (r) {
        case friends::Sent::Sent:
            Info(L"Se ha enviado una solicitud de amistad a " + nick + L".\n\n"
                 L"Puede tardar un par de minutos en llegar. Cuando la acepte,\naparecerá en tu lista de amigos.");
            break;
        case friends::Sent::Already: Info(L"Ya has enviado una solicitud de amistad a " + nick + L"."); break;
        case friends::Sent::Friends: Info(nick + L" ya está en tu lista de amigos."); break;
        case friends::Sent::Accepted:
            // They had asked first: sending is accepting.
            FriendsGoSection("friends");
            Info(nick + L" ya te había enviado una solicitud de amistad.\n\nAhora " + nick + L" y tú sois amigos.");
            break;
        case friends::Sent::Failed: Info(L"No se ha podido enviar la solicitud de amistad."); break;
        }
    } else if (b == Btn::B) {
        PlaySfx(Sfx::Back);
        fSub = FSub::Pad;
    }
}

// ---- the request lists ------------------------------------------------------------

constexpr int kRCols = 5;
constexpr float kRCardW = 200, kRCardH = 186, kRTop = 104, kRBottom = 586;

void FriendsOpenRequests(int u, bool received) {
    pageUser = u;
    fSub = received ? FSub::Received : FSub::Sent;
    fReqSel = 0;
    fReqScroll = 0;
    fReqGlide = Glide();
}
void FriendsOpenReceived(int u) {
    FriendsOpenRequests(u, true);
}
void FriendsOpenSent(int u) {
    FriendsOpenRequests(u, false);
}

const friends::Request* FriendRequestByCode(const std::vector<friends::Request>& list, const std::string& code) {
    for (const auto& r : list)
        if (r.who.code == code) return &r;
    return nullptr;
}

void DrawRequestList(bool received) {
    Theme T = Th();
    UserHeader(pageUser, received ? L"Solicitudes de amistad recibidas" : L"Solicitudes de amistad enviadas");
    const auto list = FriendsRequests(pageUser, received);
    const int n = static_cast<int>(list.size());
    const int64_t t = friends::UnixNow();
    std::vector<std::wstring> notes;
    const bool sharing = FriendsSharing(pageUser);
    if (received) {
        const friends::Trouble tr = friends::Troubles(cfg.users[pageUser].id);
        if (!sharing) notes.push_back(L"Activa «Compartir mi actividad» en «Añadir un amigo» para recibir solicitudes.");
        else notes.push_back(L"Una solicitud puede tardar un par de minutos en llegar.");
        if (tr.inbox)
            notes.push_back(L"Alguien que tiene tu clave de amigo está ocupando el sitio donde llegan tus solicitudes: alguna puede tardar más.");
        if (tr.card) notes.push_back(L"Alguien que tiene tu clave de amigo ha escrito sobre tu ficha pública. NSW-Home la vuelve a escribir.");
    } else {
        notes.push_back(L"Cuando acepten una solicitud, aparecerá en tu lista de amigos. Hasta entonces sigue aquí.");
    }
    if (n == 0) {
        Text(received ? L"No hay ninguna solicitud de amistad." : L"No has enviado ninguna solicitud de amistad.", 0, 300, W, 40, 19.9f,
             T.sub, Center);
    } else {
        fReqSel = (std::max)(0, (std::min)(fReqSel, n - 1));
        const float view = kRBottom - kRTop;
        float target = fReqGlide.t0 < 0 ? fReqScroll : fReqGlide.to;
        const float top = static_cast<float>(fReqSel / kRCols) * kRCardH;
        if (top < target) target = top;
        if (top + kRCardH > target + view) target = top + kRCardH - view;
        GlideTo(fReqGlide, fReqScroll, target);
        const float x0 = (W - kRCols * kRCardW) / 2;
        PushClip(0, kRTop - 6, W, view + 12);
        for (int i = 0; i < n; i++) {
            const friends::Request& r = list[i];
            const float x = x0 + static_cast<float>(i % kRCols) * kRCardW, y = kRTop + static_cast<float>(i / kRCols) * kRCardH - fReqScroll;
            if (y > kRBottom || y + kRCardH < kRTop - 6) continue;
            const bool focused = i == fReqSel;
            const float fx = x + 6, fy = y, fw = kRCardW - 12, fh = kRCardH - 10;
            if (focused) RRect(fx, fy, fw, fh, 10, T.focusBg);
            DrawPersonDisc(r.who.code, r.who.nick, r.who.colour, x + kRCardW / 2, y + 56, 40);
            Text(NickText(r.who.nick), x + 10, y + 104, kRCardW - 20, 30, 19.5f, T.text, Center);
            Text(FriendAgo((std::max)(int64_t{0}, t - r.at)), x + 10, y + 134, kRCardW - 20, 24, 15.6f, T.sub, Center);
            if (focused) {
                CursorFill(T.focusBg);
                Cursor(fx, fy, fw, fh, 10);
            }
            AddHit(fx, fy, fw, fh, [i] {
                bool was = fReqSel == i;
                fReqSel = i;
                if (was) OnButtonImpl(Btn::A);
                else PlaySfx(Sfx::Move);
            });
        }
        PopClip();
    }
    float ny = 600 - 26.0f * static_cast<float>(notes.size() - 1);
    for (const auto& line : notes) {
        Text(line, 60, ny, W - 120, 26, 16.6f, T.sub, Center);
        ny += 26;
    }
    Footer({{L"B", L"Atrás", Btn::B}, {L"A", L"Confirmar", Btn::A}});
}

void RequestListButton(Btn b, bool received) {
    const auto list = FriendsRequests(pageUser, received);
    const int n = static_cast<int>(list.size());
    if (b == Btn::B) {
        PlaySfx(Sfx::Back);
        fSub = FSub::None;
        return;
    }
    if (n == 0) {
        if (b == Btn::A) PlaySfx(Sfx::Bump);
        return;
    }
    fReqSel = (std::max)(0, (std::min)(fReqSel, n - 1));
    const int col = fReqSel % kRCols;
    int to = fReqSel;
    switch (b) {
    case Btn::Left:
        if (col > 0) to--;
        break;
    case Btn::Right:
        if (col < kRCols - 1 && fReqSel + 1 < n) to++;
        break;
    case Btn::Up:
        if (fReqSel >= kRCols) to -= kRCols;
        break;
    case Btn::Down:
        if (fReqSel + kRCols < n) to += kRCols;
        else if (fReqSel / kRCols < (n - 1) / kRCols) to = n - 1;
        break;
    case Btn::A:
        PlaySfx(Sfx::Ok);
        fReqCode = list[fReqSel].who.code;
        fReqBtn = 0;
        fSub = received ? FSub::Asker : FSub::Asked;
        return;
    default: return;
    }
    if (to != fReqSel) {
        fReqSel = to;
        PlaySfx(Sfx::Move);
    } else {
        PlaySfx(Sfx::Bump);
        BumpCursor(b == Btn::Left ? -1.0f : b == Btn::Right ? 1.0f : 0.0f, b == Btn::Up ? -1.0f : b == Btn::Down ? 1.0f : 0.0f);
    }
}

// One request, opened from its list.
void DrawRequestCard(bool received) {
    Theme T = Th();
    const auto list = FriendsRequests(pageUser, received);
    const friends::Request* r = FriendRequestByCode(list, fReqCode);
    if (!r) {
        // Withdrawn (or answered elsewhere) while open: back to the list.
        fSub = received ? FSub::Received : FSub::Sent;
        return;
    }
    UserHeader(pageUser, received ? L"Solicitud de amistad" : L"Solicitud de amistad enviada");
    std::wstring ago = FriendAgo((std::max)(int64_t{0}, friends::UnixNow() - r->at));
    ago[0] = static_cast<wchar_t>(towlower(ago[0]));
    DrawPersonCard(r->who, (received ? L"Recibida " : L"Enviada ") + ago);
    if (received) {
        DrawCardButtons({L"Aceptar", L"Rechazar"}, fReqBtn, 260);
        Text(L"Si la rechazas, no se le avisará.", 0, 556, W, 30, kUNote, T.sub, Center);
    } else {
        DrawCardButtons({L"Cancelar la solicitud"}, 0, 420);
        Text(L"Pendiente de respuesta. Puede que aún no le haya llegado: tarda un par de minutos.", 0, 556, W, 30, kUNote, T.sub, Center);
    }
    Footer({{L"B", L"Atrás", Btn::B}, {L"A", L"Confirmar", Btn::A}});
}

void RequestCardButton(Btn b, bool received) {
    const auto list = FriendsRequests(pageUser, received);
    const friends::Request* r = FriendRequestByCode(list, fReqCode);
    if (b == Btn::B || !r) {
        PlaySfx(Sfx::Back);
        fSub = received ? FSub::Received : FSub::Sent;
        return;
    }
    const std::wstring nick = NickText(r->who.nick);
    const std::string code = r->who.code;
    const int u = pageUser;
    if (received && (b == Btn::Left || b == Btn::Right)) {
        int to = b == Btn::Left ? 0 : 1;
        if (to != fReqBtn) {
            fReqBtn = to;
            PlaySfx(Sfx::Move);
        } else {
            PlaySfx(Sfx::Bump);
            BumpCursor(b == Btn::Left ? -1.0f : 1.0f, 0);
        }
        return;
    }
    if (b != Btn::A) return;
    PlaySfx(Sfx::Ok);
    if (received && fReqBtn == 0) {
        if (u < static_cast<int>(cfg.users.size())) friends::Accept(cfg.users[u].id, code);
        fSub = FSub::Received;
        Info(L"Ahora " + nick + L" y tú sois amigos.");
    } else if (received) {
        Ask(L"¿Quieres rechazar la solicitud de amistad de " + nick + L"?\n\nNo se le avisará: para " + nick + L" seguirá pendiente.",
            {L"Cancelar", L"Rechazar"}, [u, code](int k) {
                if (k != 1 || u >= static_cast<int>(cfg.users.size())) return;
                friends::Decline(cfg.users[u].id, code);
                fSub = FSub::Received;
            });
    } else {
        Ask(L"¿Quieres cancelar la solicitud de amistad\nenviada a " + nick + L"?", {L"Volver", L"Cancelar la solicitud"}, [u, code](int k) {
            if (k != 1 || u >= static_cast<int>(cfg.users.size())) return;
            friends::Withdraw(cfg.users[u].id, code);
            fSub = FSub::Sent;
        });
    }
}

// ---- the list -------------------------------------------------------------------

constexpr int kFCols = 4;        // four cards a row, as the console's list
constexpr float kFCardH = 190;

void FriendOpenProfile(const std::string& code) {
    fProfile = code;
    fSavedRow = userRow;
    fSavedIn = userInRows;
    fSavedScroll = userScroll;
    fSub = FSub::Profile;
    userRow = -1; // the first row that can take the cursor
    userInRows = true;
    userScroll = 0;
    userGlide = Glide();
}

void DrawFriendList(int u, bool live) {
    Theme T = Th();
    const ListLay L = LL();
    const auto& list = FriendsOf(u);
    const int n = static_cast<int>(list.size());
    if (n == 0) {
        DrawUserNotice("friends");
        return;
    }
    const bool sharing = FriendsSharing(u);
    const float cw = L.rowW / kFCols, top0 = L.rowY0 + 10;
    const float view = L.bottom - top0 - 6;
    if (live) {
        userRow = (std::max)(0, (std::min)(userRow, n - 1));
        float target = userGlide.t0 < 0 ? userScroll : userGlide.to;
        if (!userInRows) {
            target = 0;
        } else {
            float top = static_cast<float>(userRow / kFCols) * kFCardH;
            if (top < target) target = top;
            if (top + kFCardH > target + view) target = top + kFCardH - view;
        }
        if (MouseOwns(&userScroll)) target = userScroll;
        GlideTo(userGlide, userScroll, target);
    }
    // Dragged (see the mouse block in ui.cpp), the focus keeps to a line of cards wholly in view.
    const int lines = (n + kFCols - 1) / kFCols;
    const int listDrag = !live ? -1 :
        AddScroll(L.rowX - 14, Px(128), L.rowW + 28, Px(968) - Px(128), ScrollOf(userScroll, lines * kFCardH - view, [n, lines, view](float v) {
            int r = NearestFit(userRow / kFCols, lines, [&](int i) { return i * kFCardH - v >= -0.5f && (i + 1) * kFCardH - v <= view + 0.5f; });
            if (r < 0) return;
            userRow = (std::min)(n - 1, r * kFCols + userRow % kFCols);
            userInRows = true;
        }));
    PushClip(L.rowX - 14, Px(128), L.rowW + 28, Px(968) - Px(128));
    for (int i = 0; i < n; i++) {
        const friends::Friend& f = list[i];
        const float x = L.rowX + static_cast<float>(i % kFCols) * cw, y = top0 + static_cast<float>(i / kFCols) * kFCardH - userScroll;
        if (y > 660 || y + kFCardH < 60) continue;
        const bool focused = live && userInRows && userRow == i;
        const CursorRect frame = {x + 5, y, cw - 10, kFCardH - 10, L.radius};
        const FLine line = FriendLine(f, sharing);
        const float cx = x + cw / 2;
        if (focused) RRect(frame.x, frame.y, frame.w, frame.h, frame.r, T.focusBg);
        DrawFriendDisc(f, cx, y + 56, 40);
        // Present: a ring in the accent colour round the disc.
        if (line.online) CircleStroke(cx, y + 56, 45, T.accent, 2.4f);
        // Playing: the game's picture, small, at the disc's lower right.
        if (line.online && f.st.state == friends::Playing) DrawFriendGameBadge(f, cx + 30, y + 86, focused ? T.focusBg : T.bg);
        Text(FriendNick(f), x + 12, y + 104, cw - 24, 30, 19.5f, T.text, Center);
        Text(line.a, x + 10, y + 132, cw - 20, 24, 15.6f, line.online ? T.accent : T.sub, Center);
        if (!line.b.empty()) Text(line.b, x + 10, y + 153, cw - 20, 24, 15.6f, T.sub, Center);
        if (focused) {
            CursorFill(T.focusBg);
            Cursor(frame.x, frame.y, frame.w, frame.h, frame.r);
        }
        if (live)
            AddHit(frame.x, frame.y, frame.w, frame.h, [i] {
                bool was = userInRows && userRow == i;
                userInRows = true;
                userRow = i;
                if (was) OnButtonImpl(Btn::A);
                else PlaySfx(Sfx::Move);
            });
    }
    PopClip();
    // "Actualizar": the page's ring turns, small, while the friends are read again.
    if (now - fRefreshAt < 1.0 || (now - fRefreshAt < 30 && friends::Refreshing())) {
        float spin = static_cast<float>(fmod(now * 360.0, 360.0));
        CircleStroke(1206, 92, 11, alpha(T.sub, 0.25f), 2.2f);
        Arc(1206, 92, 11, spin, spin + 110, T.sub, 2.2f);
        Touch();
    }
    if (!sharing)
        Text(L"Has dejado de compartir tu actividad: el estado de tus amigos no se actualiza.", L.rowX, L.bottom - 34,
             L.rowW, 30, 16.6f, T.sub, Center);
    const float total = static_cast<float>((n + kFCols - 1) / kFCols) * kFCardH;
    if (total > view) {
        float track = L.bottom - L.top - 16, len = (std::max)(30.0f, track * view / total);
        RRect(L.barX, L.top + 8 + (std::min)(1.0f, userScroll / (std::max)(1.0f, total - view)) * (track - len), 4, len, 2,
              cfg.dark ? rgb(0x5A5A5A) : rgb(0xC6C2C7));
        AddScrollBar(listDrag, L.barX, L.top + 8, track, len, total - view);
    }
}

// The list's own buttons; false: the page's usual handling applies.
bool FriendListButton(Btn b, int u) {
    const int n = static_cast<int>(FriendsOf(u).size());
    if (b == Btn::Y) {
        PlaySfx(Sfx::Ok);
        friends::RefreshNow();
        fRefreshAt = now;
        if (n == 0) userSecAt = now; // the empty page's ring turns again
        Touch();
        return true;
    }
    if (!userInRows) {
        if ((b == Btn::Right || b == Btn::A) && n > 0) {
            userInRows = true;
            userRow = 0;
            PlaySfx(b == Btn::A ? Sfx::Ok : Sfx::Move);
            return true;
        }
        return false;
    }
    if (n == 0) return false;
    userRow = (std::max)(0, (std::min)(userRow, n - 1));
    const int col = userRow % kFCols;
    int to = userRow;
    switch (b) {
    case Btn::Left:
        if (col == 0) return false; // back to the sections
        to--;
        break;
    case Btn::Right:
        if (col < kFCols - 1 && userRow + 1 < n) to++;
        break;
    case Btn::Up:
        if (userRow >= kFCols) to -= kFCols;
        break;
    case Btn::Down:
        if (userRow + kFCols < n) to += kFCols;
        else if (userRow / kFCols < (n - 1) / kFCols) to = n - 1; // a shorter last row
        break;
    case Btn::A:
        PlaySfx(Sfx::Ok);
        FriendOpenProfile(FriendsOf(u)[userRow].code);
        return true;
    default: return false;
    }
    if (to != userRow) {
        userRow = to;
        PlaySfx(Sfx::Move);
    } else {
        PlaySfx(Sfx::Bump);
        BumpCursor(b == Btn::Right ? 1.0f : 0.0f, b == Btn::Up ? -1.0f : b == Btn::Down ? 1.0f : 0.0f);
    }
    return true;
}

// ---- a friend's profile ---------------------------------------------------------

void FriendRemove(int u, const std::string& code) {
    const friends::Friend* f = FriendByCode(u, code);
    if (!f) return;
    const std::wstring nick = FriendNick(*f);
    Ask(L"¿Quieres eliminar a " + nick + L" de tu lista de amigos?\n\nTambién desaparecerás de la suya, y " + nick +
            L" no podrá ver\nnada de lo que compartas a partir de ahora.",
        {L"Cancelar", L"Eliminar"}, [u, code](int b) {
            if (b != 1 || u >= static_cast<int>(cfg.users.size())) return;
            friends::Remove(cfg.users[u].id, code);
            FriendsCloseSub();
            userRow = 0;
        });
}

std::vector<URow> FriendProfileRows(int u, const friends::Friend& f) {
    std::vector<URow> rows;
    auto head = [&](const std::wstring& label) {
        URow r;
        r.kind = URow::Head;
        r.label = label;
        rows.push_back(r);
    };
    head(L"Historial de programas usados");
    const std::wstring nick = FriendNick(f);
    uint64_t most = 0;
    for (const auto& g : f.st.games) most = (std::max)(most, g.seconds);
    // One row a game, laid out as the rows of the user's own history, with
    // the game's picture (DrawFriendGameArt). `f` must outlive the rows.
    for (const auto& g : f.st.games) {
        if (!f.known) break;
        URow r;
        r.kind = URow::Played;
        r.label = FriendGame(g.id, g.name);
        r.value = g.seconds < 60 ? std::wstring(L"menos de 1 min") : PlayTime(g.seconds);
        r.who = &f;
        r.gameId = g.id;
        r.most = most >= 60 && g.seconds == most; // (nothing stands out while all of it is under a minute)
        const std::wstring label = r.label, value = g.seconds < 60 ? std::wstring(L"Menos de 1 min") : PlayTime(g.seconds);
        r.act = [label, value, nick] { Info(label + L"\n\nTiempo de juego de " + nick + L": " + value); };
        rows.push_back(r);
    }
    if (rows.back().kind == URow::Head) {
        URow r;
        r.kind = URow::Para;
        r.lines = {L"Todavía no hay actividad."};
        rows.push_back(r);
    }
    head(L"Amigo");
    URow rm;
    rm.label = L"Eliminar amigo";
    const std::string code = f.code;
    rm.act = [u, code] { FriendRemove(u, code); };
    rows.push_back(rm);
    return rows;
}

void DrawFriendProfile() {
    Theme T = Th();
    const ListLay L = LL();
    const friends::Friend* fp = FriendByCode(pageUser, fProfile);
    if (!fp) {
        FriendsCloseSub();
        return;
    }
    const friends::Friend f = *fp;
    const FLine line = FriendLine(f, FriendsSharing(pageUser));
    // The header of the user page, with the friend's disc where the user's picture is.
    {
        Shifted corner(ScreenL()); // the screen's left edge, however wide
        DrawFriendDisc(f, 107, 48, 27);
        Text(L"Perfil de " + FriendNick(f), 150, 28, 900, 46, 28.6f, T.text);
    }
    HRule(48 + ScreenL(), 1232 + SideRoom(), Px(127), T.line);
    VRule(L.divX, Px(147), Px(948), T.sep);

    // Left: who it is and what they are doing, laid out as the picture chooser's preview.
    const float px = 258, py = 262;
    Circle(px, py, 100, line.online ? T.accent : T.avRing);
    DrawFriendDisc(f, px, py, 94);
    Text(FriendNick(f), px - 190, py + 114, 380, 44, 28, T.text, Center);
    Text(line.a, px - 190, py + 160, 380, 30, 19.5f, line.online ? T.accent : T.sub, Center);
    if (!line.b.empty()) Text(line.b, px - 190, py + 188, 380, 30, 19.5f, line.online ? T.text : T.sub, Center);
    if (f.known)
        Text(L"Tiempo de juego: " + (f.st.total < 60 ? std::wstring(L"menos de 1 min") : PlayTime(f.st.total)), px - 190,
             py + 226, 380, 30, kUNote, T.sub, Center);
    CodeText(L"Clave de amigo: " + FriendCodeText(f.code), FriendCodeText(f.code), px - 190, py + 254, 380, 30, kUNote, T.sub,
             Center);

    std::vector<URow> rows = FriendProfileRows(pageUser, f);
    DrawUserRows(rows, pageUser, true);
    Footer({{L"B", L"Atrás", Btn::B}, {L"A", L"Confirmar", Btn::A}});
    Touch();
}

void FriendProfileButton(Btn b) {
    const friends::Friend* f = FriendByCode(pageUser, fProfile);
    if (!f) {
        FriendsCloseSub();
        return;
    }
    std::vector<URow> rows = FriendProfileRows(pageUser, *f);
    if (b == Btn::Up || b == Btn::Down) {
        int d = b == Btn::Up ? -1 : 1, to = NextURow(rows, userRow, d);
        if (to < 0) {
            PlaySfx(Sfx::Bump);
            BumpCursor(0, static_cast<float>(d));
        } else {
            userRow = to;
            PlaySfx(Sfx::Move);
        }
    } else if (b == Btn::A) {
        if (userRow >= 0 && userRow < static_cast<int>(rows.size()) && rows[userRow].act) {
            PlaySfx(Sfx::Ok);
            rows[userRow].act();
        }
    } else if (b == Btn::B) {
        PlaySfx(Sfx::Back);
        FriendsCloseSub();
    }
}

// ---- hooks ------------------------------------------------------------------------

bool DrawFriendsSub() {
    switch (fSub) {
    case FSub::None: return false;
    case FSub::Pad: DrawFriendPad(); break;
    case FSub::Found: DrawFriendFound(); break;
    case FSub::Profile: DrawFriendProfile(); break;
    case FSub::Received: DrawRequestList(true); break;
    case FSub::Sent: DrawRequestList(false); break;
    case FSub::Asker: DrawRequestCard(true); break;
    case FSub::Asked: DrawRequestCard(false); break;
    }
    return true;
}

// Before the user page's own handling; true: the press was for the friends pages.
bool FriendsButton(Btn b) {
    switch (fSub) {
    case FSub::Pad: FriendPadButton(b); return true;
    case FSub::Found: FriendFoundButton(b); return true;
    case FSub::Profile: FriendProfileButton(b); return true;
    case FSub::Received: RequestListButton(b, true); return true;
    case FSub::Sent: RequestListButton(b, false); return true;
    case FSub::Asker: RequestCardButton(b, true); return true;
    case FSub::Asked: RequestCardButton(b, false); return true;
    case FSub::None: break;
    }
    if (!S2()) return false;
    const std::vector<USection> secs = UserSections();
    if (userSec < 0 || userSec >= static_cast<int>(secs.size()) || secs[userSec].id != "friends") return false;
    return FriendListButton(b, pageUser);
}

// What NSW-Home says about whoever is using it, from what it already knows:
// the current user, the game that is open, the play records. The other users
// of this PC who share are shown signed off.
void FriendsSelf() {
    if (cfg.users.empty() || (scanning && games.empty())) return;
    const int u = (std::max)(0, (std::min)(cfg.currentUser, static_cast<int>(cfg.users.size()) - 1));
    for (int i = 0; i < static_cast<int>(cfg.users.size()); i++) {
        const User& user = cfg.users[i];
        friends::Status st;
        st.nick = Narrow(user.name);
        st.colour = friends::Colour(user.id, i % AvatarColours());
        if (i != u) {
            st.state = friends::SignedOff;
            friends::SetSelf(user.id, st);
            continue;
        }
        if (!runningId.empty()) {
            st.state = friends::Playing;
            if (Game* g = FindGame(runningId)) {
                st.game = Narrow(g->name);
                st.gameId = g->titleId.size() == 16 ? g->titleId : std::string();
            }
        }
        for (const auto& g : games) {
            Played p = UserPlayed(i, g);
            if (!p.seconds) continue;
            st.total += p.seconds;
            st.games.push_back({g.titleId.size() == 16 ? g.titleId : std::string(), Narrow(g.name), p.seconds});
        }
        std::stable_sort(st.games.begin(), st.games.end(), [](const friends::GameTime& a, const friends::GameTime& b) { return a.seconds > b.seconds; });
        friends::SetSelf(user.id, st);
    }
}

// Once a frame.
void FriendsFrame() {
    FriendsEnsure();
    fPicDecodes = 0;
    FriendsSendFrame();
    static double selfAt = -10;
    static unsigned seen = 0;
    const bool tick = now - selfAt >= 1.0 || now < selfAt;
    if (tick) {
        selfAt = now;
        FriendsSyncCodes(); // a user added since has a code made for them
        FriendsSelf();
    }
    FriendsIconsFrame(tick);
    FriendLookupPoll();
    FriendsWantFrame();
    // The friends pages read more often while someone is looking at them.
    bool watching = false;
    if (S2() && !stack.empty() && stack.back() == Scr::User && uSub == USub::None) {
        if (fSub != FSub::None && fSub != FSub::Pad && fSub != FSub::Found) watching = true;
        else if (fSub == FSub::None) watching = UserSectionIndex("friends") == userShown || UserSectionIndex("add_friend") == userShown;
    }
    friends::Watching(watching || NetplayWatching());
    unsigned v = friends::Version();
    if (v != seen || watching) {
        seen = v;
        Touch();
    }
    FriendsStartFrame();
    FriendsTermsFrame();
}

// Test states (--shot / --shotseq): made-up friends, one in each state,
// made-up requests, and a search that answers without any network.
//   friends-list      the list with the cursor on the first card
//   friends-sec       the page with "Lista de amigos" focused
//   friends-empty     the same with no friends
//   friends-profile   a friend's profile (friends-profile:<n> for the n-th card)
//   friends-list-pic  the list, "Prueba A" and "Prueba D" with profile pictures
//                     (the others as always: "Prueba E" uses a picture and has sent none)
//   friends-profile-pic      the profile of a friend with a picture (":<n>" as above)
//   friends-pic-bad   the list, every friend named with a picture that must not be
//                     shown (a PNG, a JPEG that is not square, one cut short, one
//                     too large, a name the module holds nothing by): the discs,
//                     exactly as friends-list. friends-profile-pic-bad: the profile
//   friends-list-icon the list, "Prueba A" playing a game of the user's library (the
//                     user's own picture of it on the card) and "Prueba D", present
//                     for once, playing a game whose icon their PC sent
//   friends-profile-icons    the profile of "Prueba A" with a history of eight games:
//                     three of the user's library (their own pictures; the plain
//                     square on a PC without that many), two with an icon that was
//                     sent, and one each with an icon announced that has not
//                     arrived, with no title ID, and with an icon that is no JPEG
//                     (the plain square for all three); one name too long for its row
//   friends-add       "Añadir un amigo" with the cursor on "Buscar por clave de amigo"
//                     (sharing off: A brings the consent box; friends-add-on: sharing on;
//                     friends-add-nf: the search finds nobody; friends-add-net: no connection;
//                     friends-add-unv: only a card that does not make the code)
//   friends-pad       the number pad, half filled (friends-pad-empty: nothing typed,
//                     the cursor on "1")
//   friends-found     what the search found, with "Enviar solicitud de amistad"
//   friends-consent   the consent box
//   friends-terms     the list of a user who shares since before pictures went to
//                     friends, with the short question about the picture
//                     (friends-terms-wait: it comes up by itself, as in a real run,
//                     once the page has been there for half a second)
//   friends-add-old   "Añadir un amigo" of such a user, the cursor on "Mostrar mi imagen
//                     a mis amigos" (off; nothing comes up by itself: A asks the question)
//   friends-add-pic   the same row of a user who shows the picture (on)
//   friends-off       the list with sharing turned off
//   friends-received  "Solicitudes de amistad recibidas" with three waiting
//                     (friends-received-empty; friends-received-trouble: with both warnings)
//   friends-asker     one received request opened: [Aceptar] [Rechazar]
//   friends-sent      "Solicitudes de amistad enviadas" with two
//   friends-asked     one sent request opened: "Cancelar la solicitud"
//   friends-reqsec    "Añadir un amigo" focused in the sections, requests waiting
//   friends-home      HOME, the first user with requests waiting
//   friends-start     HOME as a real start that was never asked about sharing: the
//                     question comes up by itself half a second in (sharing off)
//                     friends-start-on: the user already shares, so nothing is asked
//                     friends-start:<state>: any other state, armed in the same way,
//                     e.g. friends-start:setup-done+first for the end of the assistant
//   friends-trace:<state>  any of these states, with what the pages then tell the
//                     friends module about consent and the user's picture written
//                     down, a line each, in <data>\friends_trace.txt (FriendsTrace);
//                     friends-tracet:<state>: and the picture made on its own thread
// In all but friends-terms, friends-terms-wait and friends-add-old a user who
// shares has agreed to the terms of now, with the picture's switch off
// (friends-add-pic: on).
#include "friends_testpics.inc"

bool DebugFriends(const std::wstring& name) {
    if (name.rfind(L"friends-", 0) != 0) return false;
    if (name.size() > 2 && (name.compare(name.size() - 2, 2, L"-2") == 0 || name.compare(name.size() - 3, 3, L"-2l") == 0))
        return false; // DebugGoto sets the style and comes back
    if (name.rfind(L"friends-trace:", 0) == 0 || name.rfind(L"friends-tracet:", 0) == 0) {
        fTrace = true;
        fTraceThread = name[13] == L't';
        return DebugFriends(name.substr(fTraceThread ? 15 : 14));
    }
    userTest = true;
    FriendsEnsure();
    const int u = (std::min)(pageUser, static_cast<int>(cfg.users.size()) - 1);
    const std::string owner = cfg.users[u].id;
    const int64_t t = friends::UnixNow();
    auto fake = [&](const char* code, const char* nick, int colour, int state, const char* game, int64_t ago, uint64_t total) {
        friends::Friend f;
        f.code = code;
        f.known = true;
        f.seen = t - ago;
        f.st.nick = nick;
        f.st.colour = colour;
        f.st.state = state;
        f.st.game = game;
        f.st.time = t - ago;
        f.st.total = total;
        f.st.games = {{"", "Aventura de prueba", total * 5 / 8}, {"", "Carreras de ejemplo", total * 2 / 8}, {"", "Puzles inventados", total / 8}};
        return f;
    };
    auto card = [](const char* code, const char* nick, int colour) {
        friends::Card c;
        c.code = code;
        c.nick = nick;
        c.colour = colour;
        return c;
    };
    auto request = [&](const char* code, const char* nick, int colour, int64_t ago) {
        friends::Request r;
        r.who = card(code, nick, colour);
        r.time = r.at = t - ago;
        return r;
    };
    const bool empty = name == L"friends-empty";
    // Pictures: handed to the module under the name their bytes give (as a
    // fetched one is), and the friend said to be shown with that name.
    const bool badPics = name.find(L"-pic-bad") != std::wstring::npos;
    const bool pics = !badPics && (name == L"friends-list-pic" || name.rfind(L"friends-profile-pic", 0) == 0);
    const bool icons = name == L"friends-list-icon" || name.rfind(L"friends-profile-icons", 0) == 0;
    auto shownWith = [](friends::Friend f, const unsigned char* data, size_t size) {
        const std::string bytes(reinterpret_cast<const char*>(data), size), hash = friends::PictureHash(bytes);
        for (unsigned char c : hash) {
            f.pic += "0123456789abcdef"[c >> 4];
            f.pic += "0123456789abcdef"[c & 15];
        }
        friends::TestSetPicture(f.pic, bytes);
        return f;
    };
    if (!empty) {
        friends::Friend a = fake("100000000001", "Prueba A", 1, friends::Playing, "Aventura de prueba", 40, 306000);
        friends::Friend b = fake("100000000002", "Prueba B", 2, friends::InMenu, "", 120, 45000);
        friends::Friend c = fake("100000000003", "Prueba C", 4, friends::SignedOff, "", 3 * 3600, 7300);
        friends::Friend d = fake("100000000004", "Prueba D", 5, friends::Playing, "Carreras de ejemplo", 23 * 3600, 990);
        friends::Friend e = fake("100000000005", "Prueba E", -1, friends::InMenu, "", 12 * 86400, 0);
        if (icons) {
            // What a status with icons looks like once the module has read it:
            // the icon named in the status, its bytes held under that name (or not).
            auto announce = [](friends::Friend& f, const char* id, const unsigned char* data, size_t size, bool held) {
                const std::string bytes(reinterpret_cast<const char*>(data), size);
                friends::IconRef r;
                r.id = id;
                r.hash = friends::PictureHash(bytes);
                r.size = static_cast<uint32_t>(size);
                f.st.icons.push_back(r);
                std::string hex;
                for (unsigned char c : r.hash) {
                    hex += "0123456789abcdef"[c >> 4];
                    hex += "0123456789abcdef"[c & 15];
                }
                if (held) friends::TestSetPicture(hex, bytes);
            };
            std::vector<const Game*> own;
            for (const Game& g : games)
                if (!g.pc && g.titleId.size() == 16 && !g.icon.empty()) own.push_back(&g);
            auto mine = [&](size_t i, const char* name, const char* id, uint64_t seconds) {
                if (i < own.size()) return friends::GameTime{own[i]->titleId, Narrow(own[i]->name), seconds};
                return friends::GameTime{id, name, seconds}; // (a PC with no such game: nobody's picture)
            };
            a.st.games = {mine(0, "Aventura de prueba", "0100eeee00005000", 191250),
                          {"0100AAAA00001000", "Carreras de ejemplo", 76500},
                          {"0100bbbb00002000", "Un juego con un nombre tan largo que no cabe entero en su fila del historial", 20000},
                          mine(1, "Deportes de muestra", "0100eeee00006000", 9000),
                          {"0100cccc00003000", "Puzles inventados", 5400},
                          {"", "Programa del PC", 3000},
                          {"0100dddd00004000", "Icono que no es un JPEG", 800},
                          mine(2, "Plataformas de pega", "0100eeee00007000", 30)};
            a.st.game = a.st.games[0].name;
            a.st.gameId = a.st.games[0].id;
            announce(a, "0100aaaa00001000", kTestIconA, sizeof kTestIconA, true);
            announce(a, "0100bbbb00002000", kTestPicD, sizeof kTestPicD, false);
            announce(a, "0100cccc00003000", kTestIconB, sizeof kTestIconB, true);
            announce(a, "0100dddd00004000", kTestPicPng, sizeof kTestPicPng, true);
            d = fake("100000000004", "Prueba D", 5, friends::Playing, "Carreras de ejemplo", 100, 990);
            d.st.gameId = "0100aaaa00001000";
            d.st.games = {{"0100aaaa00001000", "Carreras de ejemplo", 990}};
            announce(d, "0100aaaa00001000", kTestIconA, sizeof kTestIconA, true);
        } else if (pics) {
            a = shownWith(a, kTestPicA, sizeof kTestPicA);
            d = shownWith(d, kTestPicD, sizeof kTestPicD);
        } else if (badPics) {
            a = shownWith(a, kTestPicPng, sizeof kTestPicPng);
            b = shownWith(b, kTestPicWide, sizeof kTestPicWide);
            c = shownWith(c, kTestPicA, 300); // cut short
            d = shownWith(d, kTestPicLarge, sizeof kTestPicLarge);
            e.pic = "00112233445566778899aabbccddeeff"; // nothing held by this name
        }
        friends::TestAddFriend(owner, a);
        friends::TestAddFriend(owner, b);
        friends::TestAddFriend(owner, c);
        friends::TestAddFriend(owner, d);
        friends::TestAddFriend(owner, e);
        friends::Friend fresh = fake("100000000006", "Prueba F", 6, friends::InMenu, "", 0, 0);
        fresh.known = false; // accepted a moment ago: no status read yet
        friends::TestAddFriend(owner, fresh);
    }
    const bool requests = name.rfind(L"friends-received", 0) == 0 || name == L"friends-asker" || name == L"friends-sent" ||
                          name == L"friends-asked" || name == L"friends-reqsec" || name == L"friends-home" || name.rfind(L"friends-add", 0) == 0;
    if (requests && name != L"friends-received-empty") {
        friends::TestAddReceived(owner, request("200000000001", "Prueba H", 3, 90));
        friends::TestAddReceived(owner, request("200000000002", "Prueba I", 6, 2 * 3600));
        friends::TestAddReceived(owner, request("200000000003", "Prueba J", -1, 3 * 86400));
        friends::TestAddSent(owner, request("300000000001", "Prueba K", 2, 600));
        friends::TestAddSent(owner, request("300000000002", "Prueba L", 5, 26 * 3600));
    }
    const bool start = name.rfind(L"friends-start", 0) == 0;
    const bool on = name != L"friends-add" && name != L"friends-consent" && name != L"friends-off" && (!start || name == L"friends-start-on");
    friends::SetSharing(owner, on);
    const bool oldTerms = name.rfind(L"friends-terms", 0) == 0 || name == L"friends-add-old";
    friends::SetTerms(owner, on && !oldTerms ? friends::kTermsVersion : 1);
    friends::SetPictureOn(owner, name == L"friends-add-pic");
    if (name == L"friends-terms-wait") fTermsArmed = true;
    if (name == L"friends-received-trouble") {
        friends::Trouble tr;
        tr.card = tr.inbox = true;
        friends::TestSetTrouble(owner, tr);
    }
    friends::TestLookup(name == L"friends-add-nf"    ? friends::Look::NotFound
                        : name == L"friends-add-net" ? friends::Look::NoNetwork
                        : name == L"friends-add-unv" ? friends::Look::Unverified
                                                     : friends::Look::Found,
                        card("123412341234", "Prueba G", 3), 0);
    if (start) {
        if (name != L"friends-start" && name != L"friends-start-on" && !(name.size() > 14 && name[13] == L':')) return false;
        cfg.friendsAsked = false;
        fStartArmed = true;
        FriendsStartAgain();
        if (name.size() > 14 && name[13] == L':') DebugGoto(name.substr(14));
        return true; // otherwise HOME, where a test run starts
    }
    if (name == L"friends-home") return true; // HOME is where a test run starts
    OpenUserPage(u);
    auto section = [](const char* id, bool inRows) {
        int i = UserSectionIndex(id);
        if (i < 0) return;
        userSec = userShown = i;
        userInRows = inRows;
        userRow = 0;
        userSecAt = -10;
    };
    auto rowLabelled = [u](const wchar_t* label) {
        std::vector<URow> rows = UserRows("add_friend", u);
        for (int i = 0; i < static_cast<int>(rows.size()); i++)
            if (rows[i].label == label) userRow = i;
    };
    if (name == L"friends-list" || name == L"friends-off" || name == L"friends-list-pic" || name == L"friends-pic-bad" ||
        name == L"friends-list-icon" || name == L"friends-terms" || name == L"friends-terms-wait") {
        section("friends", true);
        if (name == L"friends-terms") FriendsPictureQuestion(u);
    } else if (name == L"friends-sec" || empty) {
        section("friends", false);
    } else if (name.rfind(L"friends-profile", 0) == 0) {
        section("friends", true);
        size_t colon = name.find(L':');
        int i = colon == std::wstring::npos ? 0 : static_cast<int>(wcstol(name.c_str() + colon + 1, nullptr, 10));
        const auto& list = FriendsOf(u);
        userRow = (std::max)(0, (std::min)(i, static_cast<int>(list.size()) - 1));
        FriendOpenProfile(list[userRow].code);
    } else if (name.rfind(L"friends-add", 0) == 0 || name == L"friends-consent") {
        section("add_friend", true);
        rowLabelled(name == L"friends-add-old" || name == L"friends-add-pic" ? L"Mostrar mi imagen a mis amigos" : L"Buscar por clave de amigo");
        if (name == L"friends-consent") FriendsSearch(u);
    } else if (name == L"friends-reqsec") {
        section("add_friend", false);
    } else if (name == L"friends-pad" || name == L"friends-pad-empty") {
        section("add_friend", true);
        fPad = name == L"friends-pad" ? L"1234123" : L"";
        fPadSel = name == L"friends-pad" ? 3 : 0;
        fSub = FSub::Pad;
    } else if (name == L"friends-found") {
        section("add_friend", true);
        rowLabelled(L"Buscar por clave de amigo");
        fPad = L"123412341234";
        fFound = card("123412341234", "Prueba G", 3);
        fSub = FSub::Found;
    } else if (name.rfind(L"friends-received", 0) == 0 || name == L"friends-asker") {
        section("add_friend", true);
        rowLabelled(L"Solicitudes de amistad recibidas");
        FriendsOpenReceived(u);
        if (name == L"friends-asker") {
            fReqCode = FriendsRequests(u, true)[0].who.code;
            fSub = FSub::Asker;
        }
    } else if (name == L"friends-sent" || name == L"friends-asked") {
        section("add_friend", true);
        rowLabelled(L"Solicitudes de amistad enviadas");
        FriendsOpenSent(u);
        if (name == L"friends-asked") {
            fReqCode = FriendsRequests(u, false)[0].who.code;
            fSub = FSub::Asked;
        }
    } else {
        return false;
    }
    return true;
}
