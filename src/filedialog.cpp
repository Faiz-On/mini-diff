// filedialog.cpp - native "open file" dialog. Kept in its own translation unit
// (paths are returned as UTF-8) because <windows.h> clashes with raylib's names (Rectangle, CloseWindow, ...).
#include <filesystem>
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
namespace fs = std::filesystem;

// The project's test folder: next to the program, or up to three folders above it (it is built in build/).
static std::wstring testFolder() {
    wchar_t exe[4096] = {0};
    GetModuleFileNameW(nullptr, exe, 4095);
    std::error_code ec;
    fs::path dir = fs::path(exe).parent_path();
    for (int up = 0; up <= 3; up++, dir = dir.parent_path())
        if (fs::is_directory(dir / L"test", ec)) return (dir / L"test").wstring();
    return L"";                                        // not found: Windows chooses the folder
}

// Starts in the test folder, and after a file was picked, in that file's folder.
std::string pickFile(const char* title) {
    static std::wstring folder = testFolder();
    std::string result;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        wchar_t wtitle[128] = {0};
        MultiByteToWideChar(CP_UTF8, 0, title, -1, wtitle, 127);
        dialog->SetTitle(wtitle);
        const COMDLG_FILTERSPEC types[] = {
            {L"All files", L"*.*"},
            {L"Text and source", L"*.txt;*.md;*.c;*.cpp;*.h;*.hpp;*.py;*.java;*.js"}};
        dialog->SetFileTypes(2, types);
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR);
        IShellItem* item = nullptr;                    // SetFolder wins over the folder Windows remembers
        if (!folder.empty() && SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            dialog->SetFolder(item);
            item->Release();
        }
        item = nullptr;
        if (SUCCEEDED(dialog->Show(GetActiveWindow())) && SUCCEEDED(dialog->GetResult(&item))) {
            wchar_t* path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                folder = fs::path(path).parent_path().wstring();
                const int n = WideCharToMultiByte(CP_UTF8, 0, path, -1, nullptr, 0, nullptr, nullptr);
                result.resize(n);
                WideCharToMultiByte(CP_UTF8, 0, path, -1, &result[0], n, nullptr, nullptr);
                result.pop_back();                     // the terminating zero
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return result;
}
#else
std::string pickFile(const char*) { return std::string(); }
#endif
