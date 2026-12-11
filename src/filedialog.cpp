// filedialog.cpp - native "open file" dialog. Kept in its own translation unit
// because <windows.h> clashes with raylib's names (Rectangle, CloseWindow, ...).
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
std::string pickFile(const char* title) {
    char buf[MAX_PATH] = {0};
    OPENFILENAMEA ofn;
    ZeroMemory(&ofn, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = "All files\0*.*\0Text and source\0*.txt;*.md;*.c;*.cpp;*.h;*.hpp;*.py;*.java;*.js\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameA(&ofn) ? std::string(buf) : std::string();
}
#else
std::string pickFile(const char*) { return std::string(); }
#endif
