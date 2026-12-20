// args.cpp - command-line arguments as UTF-8. On Windows, main()'s argv uses the system code
// page and loses characters outside it, so a file with a Japanese name could not be opened.
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
std::vector<std::string> utf8Args(int, char**) {
    std::vector<std::string> out;
    int n = 0;
    LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n);
    for (int i = 0; w && i < n; i++) {
        int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(len > 0 ? len : 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w[i], -1, &s[0], len, nullptr, nullptr);
        s.pop_back();                                  // the terminating zero
        out.push_back(s);
    }
    if (w) LocalFree(w);
    return out;
}
#else
std::vector<std::string> utf8Args(int argc, char** argv) { return std::vector<std::string>(argv, argv + argc); }
#endif
