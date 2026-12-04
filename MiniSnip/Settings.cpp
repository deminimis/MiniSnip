#include "Settings.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib")

AppSettings g_settings;

bool IsRunAtStartup()
{
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        WCHAR szPath[MAX_PATH] = { 0 };
        DWORD cbData = sizeof(szPath);
        LSTATUS status = RegQueryValueExW(hKey, L"MiniSnip", NULL, NULL, (LPBYTE)szPath, &cbData);
        RegCloseKey(hKey);
        return (status == ERROR_SUCCESS);
    }
    return false;
}

void SetRunAtStartup(bool enable)
{
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS)
    {
        if (enable)
        {
            WCHAR szPath[MAX_PATH] = { 0 };
            GetModuleFileNameW(NULL, szPath, MAX_PATH);
            RegSetValueExW(hKey, L"MiniSnip", 0, REG_SZ, (BYTE*)szPath, (DWORD)((wcslen(szPath) + 1) * sizeof(WCHAR)));
        }
        else
        {
            RegDeleteValueW(hKey, L"MiniSnip");
        }
        RegCloseKey(hKey);
    }
}

static std::wstring GetSettingsFilePath()
{
    WCHAR szPath[MAX_PATH] = { 0 };
    if (GetModuleFileName(NULL, szPath, MAX_PATH))
    {
        std::wstring exePath(szPath);
        std::wstring iniPath = exePath.substr(0, exePath.find_last_of(L"\\/") + 1) + L"MiniSnip.ini";

        HANDLE hFile = CreateFile(iniPath.c_str(), GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile != INVALID_HANDLE_VALUE)
        {
            CloseHandle(hFile);
            return iniPath;
        }
    }

    // Fallback to AppData
    PWSTR pwszPath = NULL;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &pwszPath)))
    {
        std::wstring appDataPath(pwszPath);
        CoTaskMemFree(pwszPath);
        appDataPath += L"\\MiniSnip";
        CreateDirectory(appDataPath.c_str(), NULL);
        return appDataPath + L"\\MiniSnip.ini";
    }
    return L"MiniSnip.ini";
}

void LoadSettings()
{
    std::wstring path = GetSettingsFilePath();

    WCHAR szLang[64] = { 0 };
    GetPrivateProfileStringW(L"Settings", L"OcrLanguage", L"", szLang, 64, path.c_str());
    g_settings.ocrLanguage = szLang;

    g_settings.hkCopyMod = GetPrivateProfileInt(L"Hotkeys", L"CopyMod", g_settings.hkCopyMod, path.c_str());
    g_settings.hkCopyKey = GetPrivateProfileInt(L"Hotkeys", L"CopyKey", g_settings.hkCopyKey, path.c_str());

    g_settings.hkSaveMod = GetPrivateProfileInt(L"Hotkeys", L"SaveMod", g_settings.hkSaveMod, path.c_str());
    g_settings.hkSaveKey = GetPrivateProfileInt(L"Hotkeys", L"SaveKey", g_settings.hkSaveKey, path.c_str());

    g_settings.hkOcrMod = GetPrivateProfileInt(L"Hotkeys", L"OcrMod", g_settings.hkOcrMod, path.c_str());
    g_settings.hkOcrKey = GetPrivateProfileInt(L"Hotkeys", L"OcrKey", g_settings.hkOcrKey, path.c_str());

    g_settings.hkInteractiveMod = GetPrivateProfileInt(L"Hotkeys", L"InteractiveMod", g_settings.hkInteractiveMod, path.c_str());
    g_settings.hkInteractiveKey = GetPrivateProfileInt(L"Hotkeys", L"InteractiveKey", g_settings.hkInteractiveKey, path.c_str());
}

void SaveSettings()
{
    std::wstring path = GetSettingsFilePath();

    WritePrivateProfileStringW(L"Settings", L"OcrLanguage", g_settings.ocrLanguage.c_str(), path.c_str());

    WritePrivateProfileString(L"Hotkeys", L"CopyMod", std::to_wstring(g_settings.hkCopyMod).c_str(), path.c_str());
    WritePrivateProfileString(L"Hotkeys", L"CopyKey", std::to_wstring(g_settings.hkCopyKey).c_str(), path.c_str());

    WritePrivateProfileString(L"Hotkeys", L"SaveMod", std::to_wstring(g_settings.hkSaveMod).c_str(), path.c_str());
    WritePrivateProfileString(L"Hotkeys", L"SaveKey", std::to_wstring(g_settings.hkSaveKey).c_str(), path.c_str());

    WritePrivateProfileString(L"Hotkeys", L"OcrMod", std::to_wstring(g_settings.hkOcrMod).c_str(), path.c_str());
    WritePrivateProfileString(L"Hotkeys", L"OcrKey", std::to_wstring(g_settings.hkOcrKey).c_str(), path.c_str());

    WritePrivateProfileString(L"Hotkeys", L"InteractiveMod", std::to_wstring(g_settings.hkInteractiveMod).c_str(), path.c_str());
    WritePrivateProfileString(L"Hotkeys", L"InteractiveKey", std::to_wstring(g_settings.hkInteractiveKey).c_str(), path.c_str());
}

static WORD GetHkCombo(DWORD mod)
{
    WORD w = 0;
    if (mod & MOD_CONTROL) w |= HOTKEYF_CONTROL;
    if (mod & MOD_SHIFT)   w |= HOTKEYF_SHIFT;
    if (mod & MOD_ALT)     w |= HOTKEYF_ALT;
    return w;
}

static DWORD GetModFromHk(WORD w)
{
    DWORD mod = 0;
    if (w & HOTKEYF_CONTROL) mod |= MOD_CONTROL;
    if (w & HOTKEYF_SHIFT)   mod |= MOD_SHIFT;
    if (w & HOTKEYF_ALT)     mod |= MOD_ALT;
    return mod;
}

static LRESULT CALLBACK HotkeyFieldProc(HWND field, UINT message, WPARAM wParam, LPARAM lParam,
    UINT_PTR subclassId, DWORD_PTR capturedOnKeyDown)
{
    if (message == WM_NCDESTROY)
    {
        RemoveWindowSubclass(field, HotkeyFieldProc, subclassId);
    }
    else if (message == WM_KILLFOCUS && capturedOnKeyDown)
    {
        SetWindowSubclass(field, HotkeyFieldProc, subclassId, FALSE);
    }

    const bool keyDown = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    const bool keyUp = message == WM_KEYUP || message == WM_SYSKEYUP;
    if (wParam == VK_SNAPSHOT && (keyDown || keyUp))
    {
        // Print Screen can arrive as a key-up with no preceding key-down.
        if (!capturedOnKeyDown)
        {
            WORD modifiers = HOTKEYF_EXT;
            if (GetKeyState(VK_CONTROL) < 0) modifiers |= HOTKEYF_CONTROL;
            if (GetKeyState(VK_SHIFT) < 0) modifiers |= HOTKEYF_SHIFT;
            if (GetKeyState(VK_MENU) < 0) modifiers |= HOTKEYF_ALT;
            SendMessage(field, HKM_SETHOTKEY, MAKEWORD(VK_SNAPSHOT, modifiers), 0);
        }
        SetWindowSubclass(field, HotkeyFieldProc, subclassId, keyDown);
        return 0;
    }
    return DefSubclassProc(field, message, wParam, lParam);
}

static void InitHotkeyField(HWND dialog, int controlId, DWORD key, DWORD modifiers)
{
    HWND field = GetDlgItem(dialog, controlId);
    SetWindowSubclass(field, HotkeyFieldProc, 0, FALSE);
    WORD flags = GetHkCombo(modifiers);
    if (key == VK_SNAPSHOT) flags |= HOTKEYF_EXT;
    SendMessage(field, HKM_SETHOTKEY, MAKEWORD(key, flags), 0);
}

static INT_PTR CALLBACK SettingsDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    static HBRUSH hBrushBg = NULL;
    switch (message)
    {
    case WM_INITDIALOG:
    {
        // Dark title bar
        BOOL value = TRUE;
        DwmSetWindowAttribute(hDlg, 20, &value, sizeof(value));

        // Dark background
        hBrushBg = CreateSolidBrush(RGB(32, 32, 32));

        SetWindowTheme(GetDlgItem(hDlg, IDC_CHECK_STARTUP), L"", L"");

        InitHotkeyField(hDlg, IDC_HOTKEY_COPY, g_settings.hkCopyKey, g_settings.hkCopyMod);
        InitHotkeyField(hDlg, IDC_HOTKEY_SAVE, g_settings.hkSaveKey, g_settings.hkSaveMod);
        InitHotkeyField(hDlg, IDC_HOTKEY_OCR, g_settings.hkOcrKey, g_settings.hkOcrMod);
        InitHotkeyField(hDlg, IDC_HOTKEY_INTERACTIVE, g_settings.hkInteractiveKey, g_settings.hkInteractiveMod);
        CheckDlgButton(hDlg, IDC_CHECK_STARTUP, IsRunAtStartup() ? BST_CHECKED : BST_UNCHECKED);

        // Populate OCR Languages Dropdown
        HWND hCombo = GetDlgItem(hDlg, IDC_COMBO_LANGUAGE);
        SendMessage(hCombo, CB_ADDSTRING, 0, (LPARAM)L"Default (System Profile)");

        auto languages = winrt::Windows::Media::Ocr::OcrEngine::AvailableRecognizerLanguages();
        int selectedIndex = 0;
        int currentIndex = 1;

        for (auto const& lang : languages)
        {
            std::wstring langName = lang.DisplayName().c_str();
            std::wstring langTag = lang.LanguageTag().c_str();
            std::wstring displayText = langName + L" (" + langTag + L")";

            int idx = (int)SendMessage(hCombo, CB_ADDSTRING, 0, (LPARAM)displayText.c_str());
            SendMessage(hCombo, CB_SETITEMDATA, idx, (LPARAM)new std::wstring(langTag));

            if (g_settings.ocrLanguage == langTag)
            {
                selectedIndex = currentIndex;
            }
            currentIndex++;
        }
        SendMessage(hCombo, CB_SETCURSEL, selectedIndex, 0);

        return (INT_PTR)TRUE;
    }
    case WM_CTLCOLORDLG:
        return (INT_PTR)hBrushBg;
    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = (HDC)wParam;
        SetTextColor(hdc, RGB(240, 240, 240)); // White text
        SetBkMode(hdc, TRANSPARENT);
        return (INT_PTR)hBrushBg;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK)
        {
            WORD hkCopy = (WORD)SendDlgItemMessage(hDlg, IDC_HOTKEY_COPY, HKM_GETHOTKEY, 0, 0);
            g_settings.hkCopyKey = LOBYTE(hkCopy);
            g_settings.hkCopyMod = GetModFromHk(HIBYTE(hkCopy));

            WORD hkSave = (WORD)SendDlgItemMessage(hDlg, IDC_HOTKEY_SAVE, HKM_GETHOTKEY, 0, 0);
            g_settings.hkSaveKey = LOBYTE(hkSave);
            g_settings.hkSaveMod = GetModFromHk(HIBYTE(hkSave));

            WORD hkOcr = (WORD)SendDlgItemMessage(hDlg, IDC_HOTKEY_OCR, HKM_GETHOTKEY, 0, 0);
            g_settings.hkOcrKey = LOBYTE(hkOcr);
            g_settings.hkOcrMod = GetModFromHk(HIBYTE(hkOcr));

            WORD hkInteractive = (WORD)SendDlgItemMessage(hDlg, IDC_HOTKEY_INTERACTIVE, HKM_GETHOTKEY, 0, 0);
            g_settings.hkInteractiveKey = LOBYTE(hkInteractive);
            g_settings.hkInteractiveMod = GetModFromHk(HIBYTE(hkInteractive));

            bool runAtStartup = (IsDlgButtonChecked(hDlg, IDC_CHECK_STARTUP) == BST_CHECKED);
            SetRunAtStartup(runAtStartup);

            HWND hCombo = GetDlgItem(hDlg, IDC_COMBO_LANGUAGE);
            int selIdx = (int)SendMessage(hCombo, CB_GETCURSEL, 0, 0);
            if (selIdx > 0)
            {
                std::wstring* pTag = (std::wstring*)SendMessage(hCombo, CB_GETITEMDATA, selIdx, 0);
                if (pTag && pTag != (std::wstring*)CB_ERR) g_settings.ocrLanguage = *pTag;
            }
            else
            {
                g_settings.ocrLanguage = L"";
            }

            SaveSettings();
            EndDialog(hDlg, LOWORD(wParam));
            return (INT_PTR)TRUE;
        }
        else if (LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, LOWORD(wParam));
            return (INT_PTR)TRUE;
        }
        break;
    case WM_DESTROY:
    {
        HWND hCombo = GetDlgItem(hDlg, IDC_COMBO_LANGUAGE);
        int count = (int)SendMessage(hCombo, CB_GETCOUNT, 0, 0);
        for (int i = 1; i < count; i++) 
        {
            std::wstring* pTag = (std::wstring*)SendMessage(hCombo, CB_GETITEMDATA, i, 0);
            if (pTag && pTag != (std::wstring*)CB_ERR) delete pTag;
        }
        if (hBrushBg) DeleteObject(hBrushBg);
        break;
    }
    }
    return (INT_PTR)FALSE;
}

void ShowSettingsDialog(HWND hParent)
{
    if (g_hMainWnd)
    {
        UnregisterHotKey(g_hMainWnd, HOTKEY_ID_SNIP_COPY);
        UnregisterHotKey(g_hMainWnd, HOTKEY_ID_SNIP_SAVE);
        UnregisterHotKey(g_hMainWnd, HOTKEY_ID_SNIP_OCR);
        UnregisterHotKey(g_hMainWnd, HOTKEY_ID_SNIP_INTERACTIVE);
    }

    DialogBox(g_hInstance, MAKEINTRESOURCE(IDD_SETTINGS_DLG), hParent, SettingsDlgProc);

    if (g_hMainWnd)
    {
        PostMessage(g_hMainWnd, WM_APP_UPDATE_HOTKEYS, 0, 0);
    }
}
