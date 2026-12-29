// Asks Windows for icons and previews the way Explorer does.
//   chirami_test icon FILE PNG [PERCENT]   saves the icon and checks that it is partly orange and partly blue
//   chirami_test none FILE             fails when the file gets a 3D icon
//   chirami_test icons FOLDER SECONDS  gets every .glb icon in a folder, several at once
//   chirami_test level PROGRAM         prints the rights of a running program
//   chirami_test screen PNG            waits until the sample is visible on the screen, and takes a picture
//   chirami_test plain COMMAND         runs a command with the rights of a normal program
//   chirami_test user NAME PASSWORD COMMAND   runs a command as another local user
//   chirami_test preview FILE PNG [SECONDS]  opens the preview pane handler in its real host and takes a picture
#include <windows.h>
#include <aclapi.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <propsys.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <string>
#include <thread>
#include <tlhelp32.h>
#include <vector>
#include <wincodec.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

static const CLSID previewClass{0x4c1d5c0b, 0x0f0e, 0x4f63, {0x9c, 0x52, 0x6d, 0x2b, 0x6c, 0x3a, 0x7e, 0x12}};

static bool save(HBITMAP bitmap, const wchar_t* path, WICBitmapAlphaChannelOption alpha) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmap> image;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
           SUCCEEDED(factory->CreateBitmapFromHBITMAP(bitmap, nullptr, alpha, &image)) && SUCCEEDED(factory->CreateStream(&stream)) &&
           SUCCEEDED(stream->InitializeFromFilename(path, GENERIC_WRITE)) &&
           SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
           SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
           SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->WriteSource(image.Get(), nullptr)) && SUCCEEDED(frame->Commit()) &&
           SUCCEEDED(encoder->Commit());
}

/// The sample is an orange character in a blue box.
static bool colorful(HBITMAP bitmap, int wanted) {
    BITMAP info{};
    GetObjectW(bitmap, sizeof(info), &info);
    std::vector<BYTE> pixels(size_t(info.bmWidth) * info.bmHeight * 4);
    BITMAPINFO layout{};
    layout.bmiHeader = {sizeof(BITMAPINFOHEADER), info.bmWidth, -info.bmHeight, 1, 32, BI_RGB};
    HDC dc = GetDC(nullptr);
    GetDIBits(dc, bitmap, 0, info.bmHeight, pixels.data(), &layout, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    int orange = 0, blue = 0, total = info.bmWidth * info.bmHeight;
    for (size_t i = 0; i < pixels.size(); i += 4) {
        if (pixels[i + 2] > pixels[i] + 64) orange++;
        if (pixels[i] > pixels[i + 2] + 64) blue++;
    }
    printf("size %ldx%ld orange %d%% blue %d%%\n", info.bmWidth, info.bmHeight, orange * 100 / total, blue * 100 / total);
    return orange * 100 / total >= wanted && blue * 100 / total >= wanted;
}

static HRESULT icon(const std::wstring& path, int side, HBITMAP* bitmap) {
    ComPtr<IShellItemImageFactory> factory;
    HRESULT hr = SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory));
    return FAILED(hr) ? hr : factory->GetImage({side, side}, SIIGBF_THUMBNAILONLY, bitmap);
}

static int preview(const std::wstring& path, const wchar_t* png, int seconds) {
    ComPtr<IPreviewHandler> handler;
    HRESULT hr = CoCreateInstance(previewClass, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&handler));
    printf("handler 0x%08lX\n", static_cast<unsigned long>(hr));
    if (FAILED(hr)) return 1;
    ComPtr<IInitializeWithStream> initialize;
    ComPtr<IStream> stream;
    hr = handler.As(&initialize);
    if (SUCCEEDED(hr)) hr = SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_WRITE, 0, FALSE, nullptr, &stream);
    if (SUCCEEDED(hr)) hr = initialize->Initialize(stream.Get(), STGM_READ);
    HWND window = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"test", WS_POPUP | WS_VISIBLE, 0, 0, 900, 650, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    RECT area{0, 0, 900, 650};
    if (SUCCEEDED(hr)) hr = handler->SetWindow(window, &area);
    if (SUCCEEDED(hr)) hr = handler->DoPreview();
    printf("preview 0x%08lX\n", static_cast<unsigned long>(hr));
    bool good = false;
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (SUCCEEDED(hr) && !good && std::chrono::steady_clock::now() < end) {
        for (ULONGLONG until = GetTickCount64() + 2000; GetTickCount64() < until; Sleep(10)) {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        }
        HDC screen = GetDC(nullptr), memory = CreateCompatibleDC(screen);
        HBITMAP shot = CreateCompatibleBitmap(screen, 900, 650);
        HGDIOBJ old = SelectObject(memory, shot);
        BitBlt(memory, 0, 0, 900, 650, screen, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        good = colorful(shot, 2);
        if (!good) { // another window may be in front
            old = SelectObject(memory, shot);
            PrintWindow(window, memory, PW_RENDERFULLCONTENT);
            SelectObject(memory, old);
            good = colorful(shot, 2);
        }
        save(shot, png, WICBitmapIgnoreAlpha);
        DeleteObject(shot);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
    }
    handler->Unload();
    DestroyWindow(window);
    return good ? 0 : 1;
}

/// Runs a command as the current user, with the rights of a normal program.
static int runPlain(std::wstring command) {
    HANDLE own = nullptr, plain = nullptr;
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_MANDATORY_LABEL_AUTHORITY;
    PSID medium = nullptr;
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &own) || !CreateRestrictedToken(own, LUA_TOKEN, 0, nullptr, 0, nullptr, 0, nullptr, &plain) ||
        !AllocateAndInitializeSid(&authority, 1, SECURITY_MANDATORY_MEDIUM_RID, 0, 0, 0, 0, 0, 0, 0, &medium)) return 90;
    TOKEN_MANDATORY_LABEL label{{medium, SE_GROUP_INTEGRITY}};
    // An administrator's new objects belong to the administrators group. Give them to the user, as in a normal sign-in
    BYTE buffer[256];
    DWORD size = 0;
    PACL acl = nullptr;
    if (!GetTokenInformation(plain, TokenUser, buffer, sizeof(buffer), &size)) return 93;
    PSID user = reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid;
    EXPLICIT_ACCESSW access[2]{};
    BYTE system[SECURITY_MAX_SID_SIZE];
    DWORD length = sizeof(system);
    CreateWellKnownSid(WinLocalSystemSid, nullptr, system, &length);
    access[0] = {GENERIC_ALL, GRANT_ACCESS, NO_INHERITANCE, {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_USER, static_cast<LPWSTR>(user)}};
    access[1] = {GENERIC_ALL, GRANT_ACCESS, NO_INHERITANCE, {nullptr, NO_MULTIPLE_TRUSTEE, TRUSTEE_IS_SID, TRUSTEE_IS_USER, reinterpret_cast<LPWSTR>(system)}};
    SetEntriesInAclW(2, access, nullptr, &acl);
    TOKEN_OWNER owner{user};
    TOKEN_DEFAULT_DACL defaults{acl};
    if (!acl || !SetTokenInformation(plain, TokenOwner, &owner, sizeof(owner)) ||
        !SetTokenInformation(plain, TokenDefaultDacl, &defaults, sizeof(defaults) + acl->AclSize)) return 94;
    if (!SetTokenInformation(plain, TokenIntegrityLevel, &label, sizeof(label) + GetLengthSid(medium)) ||
        !CreateProcessAsUserW(plain, nullptr, command.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &process)) {
        printf("cannot start: %lu\n", GetLastError());
        return 91;
    }
    if (WaitForSingleObject(process.hProcess, 180'000) != WAIT_OBJECT_0) {
        printf("timeout\n");
        TerminateProcess(process.hProcess, 99);
        return 99;
    }
    DWORD code = 92;
    GetExitCodeProcess(process.hProcess, &code);
    return static_cast<int>(code);
}

/// Lets the test user draw on this desktop. Only for throwaway test machines.
static void openDesktop() {
    SECURITY_DESCRIPTOR open;
    InitializeSecurityDescriptor(&open, SECURITY_DESCRIPTOR_REVISION);
    SetSecurityDescriptorDacl(&open, TRUE, nullptr, FALSE);
    SECURITY_INFORMATION what = DACL_SECURITY_INFORMATION;
    SetUserObjectSecurity(GetProcessWindowStation(), &what, &open);
    SetUserObjectSecurity(GetThreadDesktop(GetCurrentThreadId()), &what, &open);
}

static int runAsUser(const wchar_t* name, const wchar_t* password, std::wstring command) {
    openDesktop();
    wchar_t folder[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, folder);
    STARTUPINFOW startup{sizeof(startup)};
    startup.lpDesktop = const_cast<wchar_t*>(L"winsta0\\default");
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process{};
    if (!CreateProcessWithLogonW(name, L".", password, LOGON_WITH_PROFILE, nullptr, command.data(), CREATE_NO_WINDOW, nullptr, folder, &startup, &process)) {
        printf("cannot start: %lu\n", GetLastError());
        return 91;
    }
    if (WaitForSingleObject(process.hProcess, 180'000) != WAIT_OBJECT_0) {
        printf("timeout\n");
        TerminateProcess(process.hProcess, 99);
        return 99;
    }
    DWORD code = 92;
    GetExitCodeProcess(process.hProcess, &code);
    return static_cast<int>(code);
}

/// Takes pictures of the whole screen until the sample shows up in it.
static int screen(const wchar_t* png, int seconds) {
    bool good = false;
    for (int waited = 0; waited < seconds && !good; waited += 3) {
        Sleep(3000);
        int width = GetSystemMetrics(SM_CXSCREEN), height = GetSystemMetrics(SM_CYSCREEN);
        HDC display = GetDC(nullptr), memory = CreateCompatibleDC(display);
        HBITMAP shot = CreateCompatibleBitmap(display, width, height);
        HGDIOBJ old = SelectObject(memory, shot);
        BitBlt(memory, 0, 0, width, height, display, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        good = colorful(shot, 1);
        save(shot, png, WICBitmapIgnoreAlpha);
        DeleteObject(shot);
        DeleteDC(memory);
        ReleaseDC(nullptr, display);
    }
    return good ? 0 : 1;
}

/// Prints the rights of every process with this name: 4096 is low, 8192 is a normal user, 12288 is administrator.
static int level(const wchar_t* name) {
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL more = Process32FirstW(list, &entry); more; more = Process32NextW(list, &entry)) {
        if (_wcsicmp(entry.szExeFile, name)) continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID), token = nullptr;
        BYTE buffer[128];
        DWORD size = 0;
        if (process && OpenProcessToken(process, TOKEN_QUERY, &token) && GetTokenInformation(token, TokenIntegrityLevel, buffer, sizeof(buffer), &size))
            printf("level %ls %lu\n", name, *GetSidSubAuthority(reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer)->Label.Sid, 0));
        if (token) CloseHandle(token);
        if (process) CloseHandle(process);
    }
    CloseHandle(list);
    return 0;
}

int wmain(int count, wchar_t** args) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (count == 3 && !wcscmp(args[1], L"plain")) return runPlain(args[2]);
    if (count == 5 && !wcscmp(args[1], L"user")) return runAsUser(args[2], args[3], args[4]);
    if (count < 3 || FAILED(OleInitialize(nullptr))) return 2;
    std::wstring mode = args[1], path = std::filesystem::absolute(args[2]).wstring();
    if (mode == L"preview" && count > 3) return preview(path, args[3], count > 4 ? _wtoi(args[4]) : 40);
    if (mode == L"level") return level(args[2]);
    if (mode == L"screen") return screen(args[2], 45);
    if (mode == L"icons" && count > 3) {
        std::vector<std::wstring> files;
        for (const auto& entry : std::filesystem::directory_iterator(path)) if (entry.path().extension() == L".glb") files.push_back(entry.path());
        auto start = std::chrono::steady_clock::now();
        std::atomic<size_t> next = 0, missing = 0;
        std::vector<std::thread> workers;
        for (int i = 0; i < 4; i++) workers.emplace_back([&] {
            (void)CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            for (size_t n; (n = next++) < files.size();) {
                HBITMAP bitmap = nullptr;
                if (FAILED(icon(files[n], 256, &bitmap))) missing++;
                DeleteObject(bitmap);
            }
            CoUninitialize();
        });
        for (auto& worker : workers) worker.join();
        double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        printf("SPEED %zu files in %.2fs, missing %zu\n", files.size(), seconds, missing.load());
        return missing == 0 && !files.empty() && seconds <= _wtof(args[3]) ? 0 : 1;
    }
    HBITMAP bitmap = nullptr;
    HRESULT hr = icon(path, 256, &bitmap);
    printf("icon 0x%08lX\n", static_cast<unsigned long>(hr));
    if (mode == L"none") return FAILED(hr) ? 0 : 1;
    if (FAILED(hr) || count < 4) return 1;
    save(bitmap, args[3], WICBitmapUsePremultipliedAlpha);
    return colorful(bitmap, count > 4 ? _wtoi(args[4]) : 10) ? 0 : 1;
}
