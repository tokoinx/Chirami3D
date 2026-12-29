// Shared by the parts of Chirami3D.dll.
#pragma once
#include <windows.h>
#include <shlwapi.h>
#include <string>
#include <vector>

// {4C1D5C0B-0F0E-4F63-9C52-6D2B6C3A7E11}: Explorer icons
inline constexpr CLSID CLSID_ChiramiThumbnail{0x4c1d5c0b, 0x0f0e, 0x4f63, {0x9c, 0x52, 0x6d, 0x2b, 0x6c, 0x3a, 0x7e, 0x11}};
// {4C1D5C0B-0F0E-4F63-9C52-6D2B6C3A7E12}: preview pane
inline constexpr CLSID CLSID_ChiramiPreview{0x4c1d5c0b, 0x0f0e, 0x4f63, {0x9c, 0x52, 0x6d, 0x2b, 0x6c, 0x3a, 0x7e, 0x12}};

extern HINSTANCE g_module;
extern long g_objects; // keeps the DLL loaded while anything is alive

HRESULT createThumbnail(REFIID iid, void** out);
HRESULT createPreview(REFIID iid, void** out);

/// The folder that holds this DLL and the viewer files.
std::wstring moduleFolder();
/// Reads a whole stream, or fails when it is larger than `limit`.
HRESULT readAll(IStream* stream, ULONGLONG limit, std::vector<BYTE>& bytes);
HRESULT readFile(const std::wstring& path, std::vector<BYTE>& bytes);
