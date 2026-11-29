// Nintendo Switch dump metadata reader (.nsp, .xci best-effort, and their compressed forms
// .nsz and .xcz: the same containers, in which the big NCAs are stored as zstd-compressed .ncz).
// Reads title name, publisher, display version, title ID and icon using the
// user's own prod.keys / title.keys. Only positional reads; a call touches a few
// hundred KB of the dump.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nsw {

struct Title {
    std::string titleId;                    // 16 lowercase hex chars
    std::wstring name, publisher, version;  // version = NACP display version
    std::vector<uint8_t> icon;              // JPEG, may be empty
    // Every language the dump has a title in, in NACP order (`name` and `publisher` above are
    // the one picked from these), and which languages it has an icon for; `iconLang` is the
    // language of `icon`, -1 when there is none.
    struct Names {
        int lang;
        std::wstring name, publisher;
    };
    std::vector<Names> all;
    std::vector<int> iconLangs;
    int iconLang = -1;
    // What PackedKind says of the dump; 3 and 4 for the two containers of decrypted dumps, which
    // nupnx.h reads (nupnx::kNup, nupnx::kNx).
    int packed = 0;
};

// A file name that is a dump's: .nsp, .xci, .nsz, .xcz, .nup, .nx, in any case. The one list of
// the file types NSW-Home looks for. The last two are read by nupnx.h, not here, and only count
// when the file's first bytes say so (nupnx::Sniff): ".nx" is other things' extension too.
bool IsDumpName(const std::wstring& name);
// The compressed ones of those: .nsz and .xcz.
bool IsPackedName(const std::wstring& name);
// Whether the dump holds compressed NCAs (.ncz entries), and of which kind: 0 none (or the file
// cannot be read), 1 compressed by blocks, or in a way that cannot be told, 2 at least one is a
// single zstd stream ("solid", what the nsz tool writes for an .nsz unless told otherwise).
// Emulators differ in which they open. Needs no keys and decompresses nothing: per .ncz it reads
// the 16 bytes that begin its section table and the 8 that follow the table. Never throws.
int PackedKind(const std::wstring& file);

// NACP index of a language by its name ("AmericanEnglish", "Spanish"...), -1 if unknown.
int LanguageIndex(const char* name);
// The order in which the console looks for a title when its system language is `index`: that
// language first, then its own list of the others. Empty for an index out of range.
std::vector<int> LanguageOrder(int index);
// The first language of `order` that is in `available`, else the lowest of `available`; -1 when
// that is empty. The rule ReadTitle follows for the title and for the icon.
int PickLanguage(const std::vector<int>& order, const std::vector<int>& available);

// keysDir holds prod.keys/title.keys. languages = NACP language indices in preference order
// (0 AmericanEnglish, 1 BritishEnglish, 2 Japanese, 3 French, 4 German, 5 LatinAmericanSpanish,
//  6 Spanish, 7 CanadianFrench, 8 Italian, 9 Dutch, 10 Portuguese, 11 Russian, 12 Korean,
//  13 TraditionalChinese, 14 SimplifiedChinese, 15 BrazilianPortuguese).
// Falls back to the first non-empty entry / first icon present.
// Returns false and fills err on failure. Never throws. Error codes:
//   NO_KEYS, MISSING_KEY, NO_TITLE_KEY, FILE_ERROR, BAD_FORMAT, BAD_NCA,
//   NO_CONTROL_NCA, NO_NACP, UNSUPPORTED, CRYPTO, INTERNAL
bool ReadTitle(const std::wstring& file, const std::wstring& keysDir, const std::vector<int>& languages,
               Title& out, std::string& err);

// Unpacked games (a dump taken out of its .nsp / .xci).
// ReadTitleFiles: a folder of loose NCAs, given as its files (the .nca ones and the .tik
// tickets beside them): reads the title as ReadTitle does from a container, and names the
// program NCA (the file an emulator is given) in `program`; same error codes.
bool ReadTitleFiles(const std::vector<std::wstring>& files, const std::wstring& keysDir,
                    const std::vector<int>& languages, Title& out, std::wstring& program, std::string& err);
// A control.nacp as such a dump has it in the clear: fills name, publisher, version and all as
// ReadTitle does. False (and `out` untouched) when it is shorter than a NACP.
bool ReadNacp(const uint8_t* data, size_t size, const std::vector<int>& languages, Title& out);
// The program id a main.npdm gives (its ACI0 part), 16 lowercase hex chars; "" when the bytes
// are not one or the id is 0.
std::string NpdmTitleId(const uint8_t* data, size_t size);
// The NACP name of a language ("AmericanEnglish"...: icon_<name>.dat), null out of range.
const char* LanguageName(int index);

}  // namespace nsw
