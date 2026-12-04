#include "Actions.h"
#include "Utilities.h"

void CopyBitmapToClipboard(HBITMAP hBitmap)
{
    if (OpenClipboard(g_hMainWnd))
    {
        EmptyClipboard();
        SetClipboardData(CF_BITMAP, hBitmap);
        CloseClipboard();
    }
}

bool SaveBitmapToFile(HBITMAP hBitmap)
{
    WCHAR szFile[MAX_PATH] = { 0 };
    OPENFILENAME ofn = { 0 };
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMainWnd;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile) / sizeof(WCHAR);
    ofn.lpstrFilter = L"PNG Image\0*.png\0";
    ofn.lpstrDefExt = L"png";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (GetSaveFileName(&ofn) == TRUE)
    {
        CLSID pngClsid;
        GetEncoderClsid(L"image/png", &pngClsid);
        std::unique_ptr<Bitmap> bitmap(Bitmap::FromHBITMAP(hBitmap, NULL));
        if (bitmap->Save(ofn.lpstrFile, &pngClsid, NULL) == Ok)
        {
            return true;
        }
    }
    return false;
}

static winrt::Windows::Graphics::Imaging::SoftwareBitmap CreateOcrBitmap(HBITMAP hBitmap)
{
    using namespace winrt::Windows::Graphics::Imaging;
    using winrt::Windows::Media::Ocr::OcrEngine;
    using winrt::Windows::Storage::Streams::Buffer;

    BITMAP bitmap = {};
    if (!GetObjectW(hBitmap, sizeof(bitmap), &bitmap) || bitmap.bmWidth <= 0 || bitmap.bmHeight <= 0)
        throw winrt::hresult_invalid_argument();

    uint32_t maxDimension = OcrEngine::MaxImageDimension();
    uint64_t byteCount = static_cast<uint64_t>(bitmap.bmWidth) * bitmap.bmHeight * 4;
    if (static_cast<uint32_t>(bitmap.bmWidth) > maxDimension ||
        static_cast<uint32_t>(bitmap.bmHeight) > maxDimension || byteCount > UINT32_MAX)
        throw winrt::hresult_invalid_argument();

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = bitmap.bmWidth;
    info.bmiHeader.biHeight = -bitmap.bmHeight; // Request top-down rows for SoftwareBitmap.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    const auto bufferSize = static_cast<uint32_t>(byteCount);
    Buffer pixels(bufferSize);
    auto* pixelData = pixels.data();
    HDC screenDC = winrt::check_pointer(GetDC(NULL));
    int rows = GetDIBits(screenDC, hBitmap, 0, bitmap.bmHeight, pixelData, &info, DIB_RGB_COLORS);
    ReleaseDC(NULL, screenDC);
    if (rows != bitmap.bmHeight)
        throw winrt::hresult_error(E_FAIL);

    pixels.Length(bufferSize);
    return SoftwareBitmap::CreateCopyFromBuffer(pixels, BitmapPixelFormat::Bgra8,
        bitmap.bmWidth, bitmap.bmHeight, BitmapAlphaMode::Ignore);
}

static void PerformOcr_Thread(HBITMAP hBitmap, SnippingMode mode, const std::wstring& language)
{
    using winrt::Windows::Media::Ocr::OcrEngine;
    try
    {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        struct ApartmentCleanup {
            ~ApartmentCleanup() { winrt::uninit_apartment(); }
        } apartment;

        OcrEngine ocrEngine = nullptr;
        if (!language.empty())
        {
            try
            {
                ocrEngine = OcrEngine::TryCreateFromLanguage(winrt::Windows::Globalization::Language(language));
            }
            catch (...)
            {
                // Fall back to the profile language if the selected language is unavailable.
            }
        }

        if (!ocrEngine)
            ocrEngine = OcrEngine::TryCreateFromUserProfileLanguages();
        if (!ocrEngine)
            throw winrt::hresult_error(E_FAIL);

        auto ocrResult = ocrEngine.RecognizeAsync(CreateOcrBitmap(hBitmap)).get();
        if (ocrResult.Text().empty())
        {
            PostMessage(g_hMainWnd, WM_APP_SHOW_NOTIFICATION, NOTIFY_OCR_NOTEXT, 0);
        }
        else
        {
            std::wstringstream ss;
            for (const auto line : ocrResult.Lines())
            {
                ss << line.Text().c_str() << L"\r\n";
            }

            if (mode == SnippingMode::OcrText)
            {
                CopyTextToClipboard(ss.str());
                PostMessage(g_hMainWnd, WM_APP_SHOW_NOTIFICATION, NOTIFY_OCR_SUCCESS, 0);
            }
            else if (mode == SnippingMode::OcrTextSave)
            {
                AppendOcrTextToFile(ss.str());
                PostMessage(g_hMainWnd, WM_APP_SHOW_NOTIFICATION, NOTIFY_OCR_SAVE_SUCCESS, 0);
            }
        }
    }
    catch (...)
    {
        PostMessage(g_hMainWnd, WM_APP_SHOW_NOTIFICATION, NOTIFY_OCR_FAILED, 0);
    }

    DeleteObject(hBitmap);
}

void PerformOcr(HBITMAP hBitmap, SnippingMode mode)
{
    std::thread(PerformOcr_Thread, hBitmap, mode, g_settings.ocrLanguage).detach();
}
