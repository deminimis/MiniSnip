#include "Snipping.h"
#include "Actions.h"
#include "Utilities.h"
#include <uxtheme.h>

HBITMAP g_hScreenshot = NULL;
HBITMAP g_hCroppedBitmap = NULL;
POINT g_startPoint = { 0, 0 };
POINT g_endPoint = { 0, 0 };
bool g_isSelecting = false;
std::vector<HWND> g_hOverlayWnds;
SnippingMode g_currentMode = SnippingMode::Interactive;

static HMONITOR g_hModeTextMonitor = NULL;
static constexpr int selectionPenWidth = 2;

BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdcMonitor, LPRECT lprcMonitor, LPARAM dwData);

bool RegisterSnippingOverlayClass()
{
    WNDCLASS wcOverlay = { };
    wcOverlay.lpfnWndProc = OverlayWndProc;
    wcOverlay.hInstance = g_hInstance;
    wcOverlay.lpszClassName = OVERLAY_WND_CLASS;
    wcOverlay.hCursor = LoadCursor(NULL, IDC_CROSS);
    wcOverlay.style = CS_DBLCLKS;
    return RegisterClass(&wcOverlay) != 0;
}

static void CloseAllOverlays()
{
    for (HWND hwnd : g_hOverlayWnds)
    {
        if (IsWindow(hwnd)) DestroyWindow(hwnd);
    }
    g_hOverlayWnds.clear();

    if (g_hScreenshot)
    {
        DeleteObject(g_hScreenshot);
        g_hScreenshot = NULL;
    }
    g_isSelecting = false;
}

void StartSnipping(SnippingMode mode)
{
    if (!g_hOverlayWnds.empty()) return;
    if (g_hActionToolbarWnd) DestroyWindow(g_hActionToolbarWnd);

    g_currentMode = mode;
    g_hScreenshot = TakeFullscreenScreenshot();
    if (!g_hScreenshot) return;

    POINT cursor = {};
    GetCursorPos(&cursor);
    g_hModeTextMonitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    EnumDisplayMonitors(NULL, NULL, MonitorEnumProc, 0);
}

BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC hdcMonitor, LPRECT lprcMonitor, LPARAM dwData)
{
    int x = lprcMonitor->left;
    int y = lprcMonitor->top;
    int w = lprcMonitor->right - lprcMonitor->left;
    int h = lprcMonitor->bottom - lprcMonitor->top;

    HWND hOverlay = CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        OVERLAY_WND_CLASS,
        L"Snipping Overlay",
        WS_POPUP,
        x, y, w, h,
        NULL,
        NULL,
        g_hInstance,
        NULL
    );

    if (hOverlay)
    {
        SetLayeredWindowAttributes(hOverlay, 0, 255, LWA_ALPHA);
        ShowWindow(hOverlay, SW_SHOW);
        g_hOverlayWnds.push_back(hOverlay);
    }
    return TRUE;
}

static void UpdateModeTextMonitor(POINT cursor)
{
    HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
    if (monitor == g_hModeTextMonitor) return;

    HMONITOR previousMonitor = g_hModeTextMonitor;
    g_hModeTextMonitor = monitor;
    for (HWND overlay : g_hOverlayWnds)
    {
        HMONITOR overlayMonitor = MonitorFromWindow(overlay, MONITOR_DEFAULTTONEAREST);
        if (overlayMonitor == previousMonitor || overlayMonitor == monitor)
        {
            InvalidateRect(overlay, NULL, FALSE);
        }
    }
}

static void InvalidateSelectionBorder(RECT selection)
{
    if (IsRectEmpty(&selection)) return;

    // Pad each edge to cover the full width of the GDI pen.
    const int pad = selectionPenWidth;
    const RECT edges[] = {
        { selection.left - pad, selection.top - pad, selection.right + pad, selection.top + pad },
        { selection.left - pad, selection.bottom - pad, selection.right + pad, selection.bottom + pad },
        { selection.left - pad, selection.top - pad, selection.left + pad, selection.bottom + pad },
        { selection.right - pad, selection.top - pad, selection.right + pad, selection.bottom + pad }
    };

    for (HWND overlay : g_hOverlayWnds)
    {
        RECT overlayRect;
        GetWindowRect(overlay, &overlayRect);
        for (const RECT& edge : edges)
        {
            RECT dirty;
            if (IntersectRect(&dirty, &edge, &overlayRect))
            {
                OffsetRect(&dirty, -overlayRect.left, -overlayRect.top);
                InvalidateRect(overlay, &dirty, FALSE);
            }
        }
    }
}

LRESULT CALLBACK OverlayWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps = {};
        HDC windowDC = BeginPaint(hWnd, &ps);
        if (!windowDC || IsRectEmpty(&ps.rcPaint))
        {
            EndPaint(hWnd, &ps);
            break;
        }

        HDC hdc = NULL;
        HPAINTBUFFER buffer = BeginBufferedPaint(windowDC, &ps.rcPaint, BPBF_COMPATIBLEBITMAP, NULL, &hdc);
        if (!buffer) hdc = windowDC;

        RECT rcWnd;
        GetWindowRect(hWnd, &rcWnd);

        HDC hdcMem = CreateCompatibleDC(hdc);
        HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, g_hScreenshot);

        int virtualScreenX = GetSystemMetrics(SM_XVIRTUALSCREEN);
        int virtualScreenY = GetSystemMetrics(SM_YVIRTUALSCREEN);

        int sourceX = rcWnd.left - virtualScreenX;
        int sourceY = rcWnd.top - virtualScreenY;

        const RECT& dirty = ps.rcPaint;
        BitBlt(hdc, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top,
            hdcMem, sourceX + dirty.left, sourceY + dirty.top, SRCCOPY);

        SelectObject(hdcMem, hOldBitmap);
        DeleteDC(hdcMem);

        if (MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST) == g_hModeTextMonitor)
        {
            std::wstring modeTextStr;

            if (g_currentMode == SnippingMode::CopyImage) modeTextStr = LoadLocString(IDS_OVERLAY_MODE_COPY);
            else if (g_currentMode == SnippingMode::SaveImage) modeTextStr = LoadLocString(IDS_OVERLAY_MODE_SAVE);
            else if (g_currentMode == SnippingMode::OcrText) modeTextStr = LoadLocString(IDS_OVERLAY_MODE_OCR);
            else modeTextStr = LoadLocString(IDS_OVERLAY_MODE_DEFAULT);

            const WCHAR* modeText = modeTextStr.c_str();

            UINT dpi = GetDpiForWindow(hWnd);
            int fontSize = MulDiv(24, dpi, 96);
            HFONT hFont = CreateFont(fontSize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Arial");
            HGDIOBJ hOldFont = SelectObject(hdc, hFont);

            SetBkMode(hdc, TRANSPARENT);

            SIZE textSize;
            GetTextExtentPoint32(hdc, modeText, (int)wcslen(modeText), &textSize);

            RECT rcClient;
            GetClientRect(hWnd, &rcClient);
            int x = (rcClient.right - textSize.cx) / 2;
            int y = MulDiv(20, dpi, 96);

            SetTextColor(hdc, RGB(0, 0, 0));
            TextOut(hdc, x + 1, y + 1, modeText, (int)wcslen(modeText));

            SetTextColor(hdc, RGB(255, 255, 0));
            TextOut(hdc, x, y, modeText, (int)wcslen(modeText));

            SelectObject(hdc, hOldFont);
            DeleteObject(hFont);
        }

        RECT selection = GetSelectionRect();
        if (g_isSelecting && !IsRectEmpty(&selection))
        {
            HPEN hPen = CreatePen(PS_SOLID, selectionPenWidth, RGB(255, 0, 0));
            HGDIOBJ hOldPen = SelectObject(hdc, hPen);
            HGDIOBJ hOldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));

            OffsetRect(&selection, -rcWnd.left, -rcWnd.top);
            Rectangle(hdc, selection.left, selection.top, selection.right, selection.bottom);

            SelectObject(hdc, hOldPen);
            SelectObject(hdc, hOldBrush);
            DeleteObject(hPen);
        }

        if (buffer) EndBufferedPaint(buffer, TRUE);
        EndPaint(hWnd, &ps);
    }
    break;

    case WM_LBUTTONDOWN:
    {
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        ClientToScreen(hWnd, &pt);

        UpdateModeTextMonitor(pt);
        if (g_isSelecting) InvalidateSelectionBorder(GetSelectionRect());
        g_startPoint = pt;
        g_endPoint = g_startPoint;
        g_isSelecting = true;
        SetCapture(hWnd);
    }
    break;

    case WM_MOUSEMOVE:
    {
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        ClientToScreen(hWnd, &pt);
        UpdateModeTextMonitor(pt);
        if (g_isSelecting && (pt.x != g_endPoint.x || pt.y != g_endPoint.y))
        {
            InvalidateSelectionBorder(GetSelectionRect());
            g_endPoint = pt;
            InvalidateSelectionBorder(GetSelectionRect());
        }
    }
    break;

    case WM_LBUTTONUP:
    {
        g_isSelecting = false;
        ReleaseCapture();

        RECT selectionRect = GetSelectionRect();
        HBITMAP hCroppedBitmap = CreateCroppedBitmap(g_hScreenshot, selectionRect);

        CloseAllOverlays();

        if (hCroppedBitmap)
        {
            if (g_currentMode == SnippingMode::Interactive)
            {
                g_hCroppedBitmap = hCroppedBitmap;
                RECT* pSnipRect = new RECT(selectionRect);
                PostMessage(g_hMainWnd, WM_APP_SHOW_ACTION_TOOLBAR, 0, (LPARAM)pSnipRect);
            }
            else
            {
                if (g_currentMode == SnippingMode::CopyImage)
                {
                    CopyBitmapToClipboard(hCroppedBitmap);
                    PostMessage(g_hMainWnd, WM_APP_SHOW_NOTIFICATION, NOTIFY_COPY_SUCCESS, 0);
                    DeleteObject(hCroppedBitmap);
                }
                else if (g_currentMode == SnippingMode::SaveImage)
                {
                    if (SaveBitmapToFile(hCroppedBitmap))
                    {
                        PostMessage(g_hMainWnd, WM_APP_SHOW_NOTIFICATION, NOTIFY_SAVE_SUCCESS, 0);
                    }
                    DeleteObject(hCroppedBitmap);
                }
                else if (g_currentMode == SnippingMode::OcrText)
                {
                    PerformOcr(hCroppedBitmap, SnippingMode::OcrText);
                }
            }
        }
    }
    break;

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
        {
            CloseAllOverlays();
            if (g_hActionToolbarWnd) DestroyWindow(g_hActionToolbarWnd);
        }
        break;

    case WM_RBUTTONDOWN:
        CloseAllOverlays();
        if (g_hActionToolbarWnd) DestroyWindow(g_hActionToolbarWnd);
        break;

    default:
        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }
    return 0;
}

HBITMAP TakeFullscreenScreenshot()
{
    int screenWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    int screenX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int screenY = GetSystemMetrics(SM_YVIRTUALSCREEN);

    HDC hdcScreen = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hBitmap = CreateCompatibleBitmap(hdcScreen, screenWidth, screenHeight);
    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);

    BitBlt(hdcMem, 0, 0, screenWidth, screenHeight, hdcScreen, screenX, screenY, SRCCOPY);

    SelectObject(hdcMem, hOldBitmap);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdcScreen);
    return hBitmap;
}

RECT GetSelectionRect()
{
    RECT rc = { 0 };
    rc.left = min(g_startPoint.x, g_endPoint.x);
    rc.top = min(g_startPoint.y, g_endPoint.y);
    rc.right = max(g_startPoint.x, g_endPoint.x);
    rc.bottom = max(g_startPoint.y, g_endPoint.y);
    return rc;
}

HBITMAP CreateCroppedBitmap(HBITMAP hSrcBitmap, RECT rcCrop)
{
    int width = rcCrop.right - rcCrop.left;
    int height = rcCrop.bottom - rcCrop.top;

    if (width <= 0 || height <= 0) return NULL;

    int virtualX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int virtualY = GetSystemMetrics(SM_YVIRTUALSCREEN);

    HDC hdcSrc = CreateCompatibleDC(NULL);
    HBITMAP hOldSrcBitmap = (HBITMAP)SelectObject(hdcSrc, hSrcBitmap);

    HDC hdcDest = CreateCompatibleDC(NULL);
    HBITMAP hDestBitmap = CreateCompatibleBitmap(hdcSrc, width, height);
    HBITMAP hOldDestBitmap = (HBITMAP)SelectObject(hdcDest, hDestBitmap);

    BitBlt(hdcDest, 0, 0, width, height, hdcSrc, rcCrop.left - virtualX, rcCrop.top - virtualY, SRCCOPY);

    SelectObject(hdcSrc, hOldSrcBitmap);
    SelectObject(hdcDest, hOldDestBitmap);
    DeleteDC(hdcSrc);
    DeleteDC(hdcDest);

    return hDestBitmap;
}
