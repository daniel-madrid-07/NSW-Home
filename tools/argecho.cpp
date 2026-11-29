// A stand-in program for tools/launchargs_test.sh: says exactly what it was started with.
//   argecho.exe [anything]      appends to the file named by ARGECHO_OUT, in UTF-8: the whole
//                               command line as Windows gave it ("line: ..."), then each argv
//                               element of the C runtime, one per line as "arg <n>: [<text>]".
//   argecho.exe --spawn <file>  starts the command line written in <file> (UTF-8, one line) the
//                               way NSW-Home starts a game: CreateProcessW with the program (the
//                               line's first word, unquoted) and the whole line, and waits for it.
// No window, nothing else read or written.
#include <windows.h>
#include <cstdio>
#include <string>

static std::string Utf8(const std::wstring& s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n, nullptr, nullptr);
    return out;
}

static std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], n);
    return out;
}

int wmain(int argc, wchar_t** argv) {
    if (argc == 3 && !wcscmp(argv[1], L"--spawn")) {
        FILE* f = nullptr;
        if (_wfopen_s(&f, argv[2], L"rb") || !f) return 2;
        std::string text;
        char buf[4096];
        size_t got;
        while ((got = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, got);
        fclose(f);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
        if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF) text.erase(0, 3);
        std::wstring cmd = Wide(text), exe;
        if (!cmd.empty() && cmd[0] == L'"') exe = cmd.substr(1, cmd.find(L'"', 1) - 1);
        else exe = cmd.substr(0, cmd.find(L' '));
        STARTUPINFOW si = {sizeof(si)};
        PROCESS_INFORMATION pi = {};
        if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
            return 3;
        WaitForSingleObject(pi.hProcess, 10000);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return static_cast<int>(code);
    }
    wchar_t out[MAX_PATH * 2];
    if (!GetEnvironmentVariableW(L"ARGECHO_OUT", out, MAX_PATH * 2)) return 4;
    FILE* f = nullptr;
    if (_wfopen_s(&f, out, L"ab") || !f) return 5;
    std::string text = "line: " + Utf8(GetCommandLineW()) + "\n";
    for (int i = 0; i < argc; i++) text += "arg " + std::to_string(i) + ": [" + Utf8(argv[i]) + "]\n";
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
    return 0;
}
