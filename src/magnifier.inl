// ClientManager 模組：放大鏡與取色模式
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ===========================================================================
//  放大鏡：即時放大滑鼠指標附近的區域
//  * 以 GDI 從螢幕擷取「指標為中心」的 擷取範圍 x 擷取範圍 像素，再用 GDI+ 放大成 視窗大小 = 擷取範圍 x 倍率 的方形視窗
//  * 視窗是逐像素透明的分層視窗，滑鼠穿透、不搶焦點，並用 SetWindowDisplayAffinity 排除在擷取之外 (不會擷取到自己)
//  * 位置：出現在「滑鼠朝向所在螢幕中心」的那一側 (水平 / 垂直各自判斷)，碰到螢幕邊界時翻到另一側
//  * 只有啟用時才有視窗與計時器；畫面沒有變化 (滑鼠沒動、像素沒變) 時不重繪，不佔 CPU
//  * 只在 UI 執行緒使用
// ===========================================================================
static const int kMagMinRange = 10, kMagMaxRange = 200;
static const int kMagMinZoom10 = 15, kMagMaxZoom10 = 160;   // 倍率以 10 倍的整數儲存：1.5x ~ 16x
static const int kMagZoomPresets[] = { 15, 20, 25, 30, 40, 50, 60, 80, 100, 120, 160 };
static const int kMagZoomPresetCount = (int)(sizeof(kMagZoomPresets) / sizeof(kMagZoomPresets[0]));
static const int kMagFpsPresets[] = { 5, 10, 15, 30, 60 };
static const int kMagFpsPresetCount = (int)(sizeof(kMagFpsPresets) / sizeof(kMagFpsPresets[0]));

struct MagCfg {
    bool master;           // 總開關
    int range;             // 擷取範圍 (邊長，像素)
    int zoom10;            // 放大倍率 x 10
    int smooth;            // 0 = 最近鄰 (無模糊)，1 = 平滑
    int gap;               // 與滑鼠的距離 (像素)
    int fps;               // 更新頻率 (每秒幾次)
    bool cross;            // 中心十字準線
    unsigned crossColor;   // 0xRRGGBB
    int crossWidth;        // 十字準線粗細 (像素)
    bool info;             // 顯示指標座標與色碼
    int maxSize;           // 視窗大小上限 (像素，設定檔)
    bool layered;          // 擷取時包含分層視窗 (設定檔)
    bool avoid;            // 距離小於擷取範圍的一半時自動拉開，避免擷取到放大鏡視窗 (設定檔)
    bool pick;             // 顯示座標與色碼時，按滑鼠中鍵進入取色模式
    bool fgOnly;           // 僅在遊戲視窗於前景時顯示
};
static MagCfg g_mag = { false, 50, 40, 0, 24, 15, false, 0xFF0000u, 1, false, 600, false, true, true, false };

// 視窗大小 = 擷取範圍 x 倍率，不可超過上限：超過時縮小擷取範圍 (倍率不變)
static int MagEffRange() {
    int lim = g_mag.maxSize * 10 / std::max(1, g_mag.zoom10);
    return std::max(5, std::min(g_mag.range, lim));
}

static int MagWinSize() {
    return std::max(8, (MagEffRange() * g_mag.zoom10 + 5) / 10);
}

// 實際與滑鼠的距離：開啟 MagAvoidOverlap 時，距離小於擷取範圍的一半就自動拉開，讓擷取範圍不包含放大鏡視窗
static int MagEffGap() {
    int gap = g_mag.gap;
    if (g_mag.avoid) gap = std::max(gap, MagEffRange() / 2 + 1);
    return gap;
}

static std::wstring MagZoomNum(int z10) {   // 設定檔的格式：4 / 1.5
    wchar_t b[24];
    if (z10 % 10 == 0) wsprintfW(b, L"%d", z10 / 10);
    else wsprintfW(b, L"%d.%d", z10 / 10, z10 % 10);
    return b;
}

static std::wstring MagZoomText(int z10) {   // 顯示用：4x / 1.5x
    return MagZoomNum(z10) + L"x";
}

static int MagParseZoom(const wchar_t* s, int def) {   // 接受 4、1.5、2,5；只取小數第一位
    int ip = 0, frac = 0;
    bool any = false;
    while (*s == L' ') ++s;
    while (*s >= L'0' && *s <= L'9') {
        ip = std::min(1000, ip * 10 + (*s - L'0'));
        any = true;
        ++s;
    }
    if (*s == L'.' || *s == L',') {
        ++s;
        if (*s >= L'0' && *s <= L'9') {
            frac = *s - L'0';
            any = true;
        }
    }
    if (!any) return def;
    return std::max(kMagMinZoom10, std::min(kMagMaxZoom10, ip * 10 + frac));
}

static void MagLoadSettings() {
    g_mag.master = IniBool(L"MagMaster", 0);
    g_mag.range = IniInt(L"MagRange", 50, kMagMinRange, kMagMaxRange);
    wchar_t zb[32];
    zb[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"MagZoom", L"4", zb, 32, g_iniPath.c_str());
    g_mag.zoom10 = MagParseZoom(zb, 40);
    g_mag.smooth = IniInt(L"MagSmooth", 0, 0, 1);
    g_mag.gap = IniInt(L"MagGap", 24, 0, 200);
    g_mag.fps = IniInt(L"MagFps", 15, 5, 60);
    g_mag.cross = IniBool(L"MagCross", 0);
    g_mag.crossColor = IniColor(L"MagCrossColor", 0xFF0000u);
    g_mag.crossWidth = IniInt(L"MagCrossWidth", 1, 1, 5);
    g_mag.info = IniBool(L"MagInfo", 0);
    g_mag.maxSize = IniInt(L"MagMaxSize", 600, 100, 1200);
    g_mag.layered = IniBool(L"MagCaptureLayered", 0);
    g_mag.avoid = IniBool(L"MagAvoidOverlap", 1);
    g_mag.pick = IniBool(L"MagPickMode", 1);
    g_mag.fgOnly = IniBool(L"MagFgOnly", 0);
}

static void MagSaveAll() {
    SaveInt(L"MagMaster", g_mag.master ? 1 : 0);
    SaveInt(L"MagRange", g_mag.range);
    SaveString(L"MagZoom", MagZoomNum(g_mag.zoom10));
    SaveInt(L"MagSmooth", g_mag.smooth);
    SaveInt(L"MagGap", g_mag.gap);
    SaveInt(L"MagFps", g_mag.fps);
    SaveInt(L"MagCross", g_mag.cross ? 1 : 0);
    SaveString(L"MagCrossColor", Hex6(g_mag.crossColor));
    SaveInt(L"MagCrossWidth", g_mag.crossWidth);
    SaveInt(L"MagInfo", g_mag.info ? 1 : 0);
    SaveInt(L"MagAvoidOverlap", g_mag.avoid ? 1 : 0);
    SaveInt(L"MagPickMode", g_mag.pick ? 1 : 0);
    SaveInt(L"MagFgOnly", g_mag.fgOnly ? 1 : 0);
}

// 設定檔裡還沒有的項目補上完整的預設值 (已經有的不動，保留使用者加的註解)
static void MagSaveMissing() {
    if (!IniHasS(L"Settings", L"MagMaster")) SaveInt(L"MagMaster", g_mag.master ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagRange")) SaveInt(L"MagRange", g_mag.range);
    if (!IniHasS(L"Settings", L"MagZoom")) SaveString(L"MagZoom", MagZoomNum(g_mag.zoom10));
    if (!IniHasS(L"Settings", L"MagSmooth")) SaveInt(L"MagSmooth", g_mag.smooth);
    if (!IniHasS(L"Settings", L"MagGap")) SaveInt(L"MagGap", g_mag.gap);
    if (!IniHasS(L"Settings", L"MagFps")) SaveInt(L"MagFps", g_mag.fps);
    if (!IniHasS(L"Settings", L"MagCross")) SaveInt(L"MagCross", g_mag.cross ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagCrossColor")) SaveString(L"MagCrossColor", Hex6(g_mag.crossColor));
    if (!IniHasS(L"Settings", L"MagCrossWidth")) SaveInt(L"MagCrossWidth", g_mag.crossWidth);
    if (!IniHasS(L"Settings", L"MagInfo")) SaveInt(L"MagInfo", g_mag.info ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagMaxSize")) SaveInt(L"MagMaxSize", g_mag.maxSize);
    if (!IniHasS(L"Settings", L"MagCaptureLayered")) SaveInt(L"MagCaptureLayered", g_mag.layered ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagAvoidOverlap")) SaveInt(L"MagAvoidOverlap", g_mag.avoid ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagPickMode")) SaveInt(L"MagPickMode", g_mag.pick ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagFgOnly")) SaveInt(L"MagFgOnly", g_mag.fgOnly ? 1 : 0);
}

// ---- 執行階段 ----
static HWND g_magHwnd = NULL;
static bool g_magClassReg = false, g_magAffOk = false, g_magDirty = true, g_magHaveLast = false, g_magShown = false;
static HDC g_magDc = NULL;          // 放大鏡視窗的畫面 (32bpp 預乘 Alpha DIB)
static HBITMAP g_magDib = NULL;
static HGDIOBJ g_magOld = NULL;
static void* g_magBits = NULL;
static int g_magDibW = 0;
static HDC g_magCapDc = NULL;       // 螢幕擷取 (範圍 x 範圍)
static HBITMAP g_magCapDib = NULL;
static HGDIOBJ g_magCapOld = NULL;
static void* g_magCapBits = NULL;
static int g_magCapN = 0;
static std::vector<unsigned> g_magPrev;   // 上一次擷取的像素：沒有變化就不重繪
static POINT g_magLast = { 0, 0 };
static unsigned g_magTick = 0;
static HWND g_magInfoHwnd = NULL;   // 座標 / 色碼的小視窗 (放大鏡視窗外側)
static bool g_magInfoShown = false, g_magInfoAffOk = false;
static HDC g_magInfoDc = NULL;
static HBITMAP g_magInfoDib = NULL;
static HGDIOBJ g_magInfoOld = NULL;
static void* g_magInfoBits = NULL;
static int g_magInfoDibW = 0, g_magInfoDibH = 0;
static int g_magInfoFp = 0, g_magInfoW = 0, g_magInfoH = 0;   // 字體大小與能容納所有文字的固定大小

// ---- 取色模式 (按滑鼠中鍵進入)：放大鏡與輔助視窗固定，輔助視窗可點擊 RGB / HEX 複製 ----
#define WM_MAG_PICKTOGGLE (WM_APP + 30)   // 中鍵勾點通知：進入 / 結束取色模式
static std::wstring g_magInfoTitle;                       // 量過寬度的標題文字 (語言改變時重新量)
static bool g_magPick = false;                            // 取色模式中
static int g_magPickHover = 0;                            // 滑鼠所在：0 = 無，1 = RGB，2 = HEX，3 = X 按鈕
static RECT g_magPickRgbRc = { 0, 0, 0, 0 }, g_magPickHexRc = { 0, 0, 0, 0 }, g_magPickCloseRc = { 0, 0, 0, 0 };   // 輔助視窗內的範圍 (視窗座標)
static POINT g_magRenPt = { 0, 0 }, g_magRenSq = { 0, 0 }, g_magInfoPos = { 0, 0 };   // 最後一次繪製的資料 (指標、放大鏡位置、輔助視窗位置)，取色模式用它重繪
static int g_magRenW = 0, g_magRenR = 0, g_magRenG = 0, g_magRenB = 0, g_magInfoCurH = 0;
static HHOOK g_magPickHook = NULL;                        // 偵測滑鼠中鍵的全域滑鼠勾點 (只在需要時安裝)
static bool g_magPickEatUp = false;                       // 進入 / 結束取色模式的那次中鍵按下被吃掉，放開也要吃掉
static HWND g_magTipHwnd = NULL;                          // 「已複製」提示小視窗

// 排除在擷取之外 (Windows 10 2004 以上)；較舊的系統退而求其次，只讓視窗在擷取畫面中變黑
static bool MagSetAffinity(HWND h) {
    typedef BOOL (WINAPI* pfnSetWDA)(HWND, DWORD);
    static pfnSetWDA fn = (pfnSetWDA)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowDisplayAffinity");
    if (!fn) return false;
    if (fn(h, 0x00000011)) return true;   // WDA_EXCLUDEFROMCAPTURE
    return fn(h, 0x00000001) != FALSE;    // WDA_MONITOR
}

static void MagInfoFreeDib() {
    if (g_magInfoDc) {
        if (g_magInfoDib) {
            SelectObject(g_magInfoDc, g_magInfoOld);
            DeleteObject(g_magInfoDib);
        }
        DeleteDC(g_magInfoDc);
    }
    g_magInfoDc = NULL;
    g_magInfoDib = NULL;
    g_magInfoOld = NULL;
    g_magInfoBits = NULL;
    g_magInfoDibW = 0;
    g_magInfoDibH = 0;
}

static void MagFreeDibs() {
    MagInfoFreeDib();
    if (g_magDc) {
        if (g_magDib) {
            SelectObject(g_magDc, g_magOld);
            DeleteObject(g_magDib);
        }
        DeleteDC(g_magDc);
    }
    g_magDc = NULL;
    g_magDib = NULL;
    g_magOld = NULL;
    g_magBits = NULL;
    g_magDibW = 0;
    if (g_magCapDc) {
        if (g_magCapDib) {
            SelectObject(g_magCapDc, g_magCapOld);
            DeleteObject(g_magCapDib);
        }
        DeleteDC(g_magCapDc);
    }
    g_magCapDc = NULL;
    g_magCapDib = NULL;
    g_magCapOld = NULL;
    g_magCapBits = NULL;
    g_magCapN = 0;
    std::vector<unsigned>().swap(g_magPrev);
}

static bool MagEnsureCap(int n) {
    if (g_magCapDib && g_magCapN == n) return true;
    if (!g_magCapDc) {
        HDC s = GetDC(NULL);
        g_magCapDc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!g_magCapDc) return false;
    }
    if (g_magCapDib) {
        SelectObject(g_magCapDc, g_magCapOld);
        DeleteObject(g_magCapDib);
        g_magCapDib = NULL;
        g_magCapBits = NULL;
    }
    void* bits = NULL;
    HBITMAP d = CreateDib32(g_magCapDc, n, n, &bits);
    if (!d || !bits) {
        if (d) DeleteObject(d);
        g_magCapN = 0;
        return false;
    }
    g_magCapDib = d;
    g_magCapBits = bits;
    g_magCapOld = SelectObject(g_magCapDc, d);
    g_magCapN = n;
    g_magPrev.clear();
    return true;
}

static bool MagEnsureWinDib(int w) {
    if (g_magDib && g_magDibW == w) return true;
    if (!g_magDc) {
        HDC s = GetDC(NULL);
        g_magDc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!g_magDc) return false;
    }
    if (g_magDib) {
        SelectObject(g_magDc, g_magOld);
        DeleteObject(g_magDib);
        g_magDib = NULL;
        g_magBits = NULL;
    }
    void* bits = NULL;
    HBITMAP d = CreateDib32(g_magDc, w, w, &bits);
    if (!d || !bits) {
        if (d) DeleteObject(d);
        g_magDibW = 0;
        return false;
    }
    g_magDib = d;
    g_magBits = bits;
    g_magOld = SelectObject(g_magDc, d);
    g_magDibW = w;
    return true;
}

// 滑鼠所在螢幕的範圍
static RECT MagMonRect(POINT pt) {
    HMONITOR hm = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT mr;
    if (GetMonitorInfoW(hm, &mi)) {
        mr = mi.rcMonitor;
    } else {
        mr.left = 0;
        mr.top = 0;
        mr.right = GetSystemMetrics(SM_CXSCREEN);
        mr.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    return mr;
}

// 視窗的左上角：出現在滑鼠朝向所在螢幕中心的那一側 (水平 / 垂直各自判斷)；
// 放不下就翻到另一側，兩側都放不下才夾在螢幕範圍內。
// 距離小於擷取範圍的一半時自動拉開 (MagAvoidOverlap)，這樣擷取範圍不會包含放大鏡視窗
static POINT MagPlace(POINT pt, int w) {
    RECT mr = MagMonRect(pt);
    int gap = MagEffGap();
    auto axis = [&](int p, int lo, int hi) -> int {
        int c = (lo + hi) / 2;
        bool toPos = (p < c);                                // 滑鼠在中心的前 / 上方 -> 放大鏡放在後 / 下方 (朝向中心)
        int a = toPos ? p + gap : p - gap - w;               // 優先的位置
        int b = toPos ? p - gap - w : p + gap;               // 另一側
        if (a >= lo && a + w <= hi) return a;
        if (b >= lo && b + w <= hi) return b;
        int v = a;
        if (v + w > hi) v = hi - w;
        if (v < lo) v = lo;
        return v;
    };
    POINT r;
    r.x = axis(pt.x, mr.left, mr.right);
    r.y = axis(pt.y, mr.top, mr.bottom);
    return r;
}

// 座標 / 色碼視窗的左上角：在放大鏡視窗的外側，和放大鏡的位置規則相同 (朝向螢幕中心的上方或下方)，
// 水平置中對齊放大鏡；放不下就翻到另一側
static POINT MagPlaceInfo(POINT pt, POINT sq, int w, int iw, int ih) {
    RECT mr = MagMonRect(pt);
    const int sp = 4;
    bool below = (pt.y < (mr.top + mr.bottom) / 2);
    int yb = sq.y + w + sp, ya = sq.y - sp - ih;
    int y = below ? yb : ya, y2 = below ? ya : yb;
    if (!(y >= mr.top && y + ih <= mr.bottom)) {
        if (y2 >= mr.top && y2 + ih <= mr.bottom) {
            y = y2;
        } else {
            if (y + ih > mr.bottom) y = mr.bottom - ih;
            if (y < mr.top) y = mr.top;
        }
    }
    int x = sq.x + (w - iw) / 2;
    if (x + iw > mr.right) x = mr.right - iw;
    if (x < mr.left) x = mr.left;
    POINT r;
    r.x = x;
    r.y = y;
    return r;
}

// ---- 座標 / 色碼：放大鏡視窗外側的小視窗 (半透明深色背景，寬度固定為能容納所有文字) ----
static bool MagEnsureInfoWindow() {
    if (g_magInfoHwnd) return true;
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerMagnifier", L"ClientManagerMagnifierInfo", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!h) return false;
    g_magInfoHwnd = h;
    g_magInfoShown = false;
    g_magInfoAffOk = MagSetAffinity(h);
    ExcludeFromPeek(h);
    return true;
}

static void MagInfoHide() {
    if (g_magInfoHwnd && g_magInfoShown) {
        ShowWindow(g_magInfoHwnd, SW_HIDE);
        g_magInfoShown = false;
    }
}

static void MagInfoDestroy() {
    if (g_magInfoHwnd) {
        DestroyWindow(g_magInfoHwnd);
        g_magInfoHwnd = NULL;
    }
    g_magInfoShown = false;
    g_magInfoAffOk = false;
    MagInfoFreeDib();
}

static bool MagEnsureInfoDib(int w, int h) {
    if (g_magInfoDib && g_magInfoDibW == w && g_magInfoDibH == h) return true;
    if (!g_magInfoDc) {
        HDC s = GetDC(NULL);
        g_magInfoDc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!g_magInfoDc) return false;
    }
    if (g_magInfoDib) {
        SelectObject(g_magInfoDc, g_magInfoOld);
        DeleteObject(g_magInfoDib);
        g_magInfoDib = NULL;
        g_magInfoBits = NULL;
    }
    void* bits = NULL;
    HBITMAP d = CreateDib32(g_magInfoDc, w, h, &bits);
    if (!d || !bits) {
        if (d) DeleteObject(d);
        g_magInfoDibW = 0;
        g_magInfoDibH = 0;
        return false;
    }
    g_magInfoDib = d;
    g_magInfoBits = bits;
    g_magInfoOld = SelectObject(g_magInfoDc, d);
    g_magInfoDibW = w;
    g_magInfoDibH = h;
    return true;
}

static const int kMagInfoPadX = 8, kMagInfoPadY = 5;

// 座標 / 色碼用等寬字型，數字補空白對齊，這樣不論數值是 0 或 255，每個字的位置都固定
static const wchar_t* MagInfoFace() {
    static const wchar_t* face = NULL;
    if (!face) {
        Gdiplus::FontFamily ff(L"Consolas");
        face = ff.IsAvailable() ? L"Consolas" : L"Courier New";
    }
    return face;
}

// 以最長的可能文字 (負號、5 位數座標、RGB 255,255,255) 與取色模式的標題量出固定的視窗寬度，座標變化時視窗不會忽大忽小
static void MagInfoMetrics(int fp) {
    std::wstring title = T(S_MAG_PICK_TITLE);
    if (g_magInfoFp == fp && g_magInfoW > 0 && g_magInfoTitle == title) return;
    Gdiplus::Bitmap tmp(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics mg(&tmp);
    Gdiplus::Font font(MagInfoFace(), (Gdiplus::REAL)fp, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::StringFormat* sf = Gdiplus::StringFormat::GenericTypographic();
    Gdiplus::RectF r1, r2, r3;
    mg.MeasureString(L"X: -0000  Y: -0000", -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &r1);
    mg.MeasureString(L"RGB 255,255,255 #FFFFFF", -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &r2);
    mg.MeasureString(title.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &r3);
    float w1 = r1.Width, w2 = (float)(fp - 1 + 4) + r2.Width;
    float w3 = r3.Width + 2.0f * (float)(fp + 10);   // 標題置中，兩側各留一個 X 按鈕的位置
    g_magInfoW = (int)(std::max(w1, std::max(w2, w3)) + 0.999f) + kMagInfoPadX * 2;
    g_magInfoH = (fp + 4) * 2 + kMagInfoPadY * 2;
    g_magInfoFp = fp;
    g_magInfoTitle = title;
}

// 取色模式多一行標題 (第一行)，高度多一行；其餘和一般模式相同
static void MagRenderInfo(POINT pt, POINT sq, int w, int pr, int pg, int pb) {
    int fp = std::max(11, MulDiv(13, OverlayDpi(), 96));
    MagInfoMetrics(fp);
    int lh = fp + 4;
    int iw = g_magInfoW, ih = g_magInfoH + (g_magPick ? lh : 0);
    if (!MagEnsureInfoWindow() || !MagEnsureInfoDib(iw, ih)) return;
    {
        Gdiplus::Bitmap target(iw, ih, iw * 4, PixelFormat32bppPARGB, (BYTE*)g_magInfoBits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::GraphicsPath bg;
        TmrRoundRect(bg, 0.0f, 0.0f, (float)iw, (float)ih, 6.0f);
        Gdiplus::SolidBrush bb(Gdiplus::Color(200, 20, 20, 20));
        gfx.FillPath(&bb, &bg);
        Gdiplus::Font font(MagInfoFace(), (Gdiplus::REAL)fp, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const Gdiplus::StringFormat* sf = Gdiplus::StringFormat::GenericTypographic();
        Gdiplus::SolidBrush tb(Gdiplus::Color(255, 255, 255, 255));
        gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        int ty = kMagInfoPadY;
        if (g_magPick) {   // 取色模式的第一行：標題置中，右上角是結束的 X 按鈕
            std::wstring title = T(S_MAG_PICK_TITLE);
            Gdiplus::RectF mt;
            gfx.MeasureString(title.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &mt);
            Gdiplus::SolidBrush tt(Gdiplus::Color(255, 255, 224, 130));
            gfx.DrawString(title.c_str(), -1, &font, Gdiplus::PointF(((float)iw - mt.Width) / 2.0f, (Gdiplus::REAL)ty), sf, &tt);
            int bs = fp + 2;
            g_magPickCloseRc.left = iw - 4 - bs;
            g_magPickCloseRc.top = 3;
            g_magPickCloseRc.right = g_magPickCloseRc.left + bs;
            g_magPickCloseRc.bottom = g_magPickCloseRc.top + bs;
            if (g_magPickHover == 3) {
                Gdiplus::GraphicsPath xb;
                TmrRoundRect(xb, (float)g_magPickCloseRc.left, (float)g_magPickCloseRc.top, (float)bs, (float)bs, 3.0f);
                Gdiplus::SolidBrush xbr(Gdiplus::Color(230, 190, 60, 60));
                gfx.FillPath(&xbr, &xb);
            }
            Gdiplus::Pen xp(Gdiplus::Color(255, 255, 255, 255), 1.5f);
            float m = (float)bs * 0.3f;
            float xl = (float)g_magPickCloseRc.left + m, xr = (float)g_magPickCloseRc.right - m;
            float xt = (float)g_magPickCloseRc.top + m, xbm = (float)g_magPickCloseRc.bottom - m;
            gfx.DrawLine(&xp, xl, xt, xr, xbm);
            gfx.DrawLine(&xp, xr, xt, xl, xbm);
            ty += lh;
        }
        wchar_t l1[64], l2[64];
        wsprintfW(l1, L"X: %d  Y: %d", (int)pt.x, (int)pt.y);
        wsprintfW(l2, L"RGB %3d,%3d,%3d #%02X%02X%02X", pr, pg, pb, pr, pg, pb);
        Gdiplus::RectF m1, m2;
        gfx.MeasureString(l1, -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &m1);
        gfx.MeasureString(l2, -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &m2);
        int ss = fp - 1;
        float x1 = ((float)iw - m1.Width) / 2.0f;                       // 兩行文字都水平置中
        float x2 = ((float)iw - ((float)(ss + 4) + m2.Width)) / 2.0f;   // 第二行：色塊 + 文字一起置中
        int tx2 = (int)(x2 + 0.5f);
        gfx.DrawString(l1, -1, &font, Gdiplus::PointF((Gdiplus::REAL)x1, (Gdiplus::REAL)ty), sf, &tb);
        int sy = ty + lh;
        Gdiplus::SolidBrush swb(Gdiplus::Color(255, (BYTE)pr, (BYTE)pg, (BYTE)pb));
        gfx.FillRectangle(&swb, tx2, sy + 1, ss, ss);
        Gdiplus::Pen swp(Gdiplus::Color(255, 255, 255, 255), 1.0f);
        gfx.DrawRectangle(&swp, tx2, sy + 1, ss - 1, ss - 1);
        gfx.DrawString(l2, -1, &font, Gdiplus::PointF((Gdiplus::REAL)(tx2 + ss + 4), (Gdiplus::REAL)sy), sf, &tb);
        if (g_magPick) {   // 取色模式：RGB 與 HEX 兩段文字的範圍 (等寬字型，每個字一樣寬)，滑鼠移上去時用方框標注
            float adv = m2.Width / (float)lstrlenW(l2);
            float tx = (float)(tx2 + ss + 4);
            auto tok = [&](int c0, int c1) {
                RECT r;
                r.left = (LONG)(tx + adv * (float)c0) - 3;
                r.right = (LONG)(tx + adv * (float)c1 + 0.999f) + 3;
                r.top = sy - 1;
                r.bottom = sy + fp + 3;
                return r;
            };
            g_magPickRgbRc = tok(0, 15);    // "RGB 255,255,255"
            g_magPickHexRc = tok(16, 23);   // "#FFFFFF"
            const RECT* hv = (g_magPickHover == 1) ? &g_magPickRgbRc : (g_magPickHover == 2) ? &g_magPickHexRc : NULL;
            if (hv) {
                Gdiplus::GraphicsPath hp;
                TmrRoundRect(hp, (float)hv->left, (float)hv->top, (float)(hv->right - hv->left), (float)(hv->bottom - hv->top), 3.0f);
                Gdiplus::SolidBrush hf(Gdiplus::Color(40, 255, 255, 255));
                gfx.FillPath(&hf, &hp);
                Gdiplus::Pen hpn(Gdiplus::Color(255, 255, 214, 90), 1.5f);
                gfx.DrawPath(&hpn, &hp);
            }
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT pos = MagPlaceInfo(pt, sq, w, iw, ih);
    g_magInfoPos = pos;
    g_magInfoCurH = ih;
    SIZE size;
    size.cx = iw;
    size.cy = ih;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(g_magInfoHwnd, sdc, &pos, &size, g_magInfoDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    if (!g_magInfoShown) {
        ShowWindow(g_magInfoHwnd, SW_SHOWNA);
        SetWindowPos(g_magInfoHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        g_magInfoShown = true;
    }
    if (!g_magInfoAffOk) g_magInfoAffOk = MagSetAffinity(g_magInfoHwnd);
}

// ---- 取色模式的輔助函式 ----
static void MagPickRedraw() {   // 用固定的資料重繪輔助視窗 (滑鼠移入 / 移出方框時)
    if (g_magPick) MagRenderInfo(g_magRenPt, g_magRenSq, g_magRenW, g_magRenR, g_magRenG, g_magRenB);
}

static int MagPickHit(int x, int y) {   // 1 = RGB，2 = HEX，3 = X 按鈕
    POINT p;
    p.x = x;
    p.y = y;
    if (PtInRect(&g_magPickCloseRc, p)) return 3;
    if (PtInRect(&g_magPickRgbRc, p)) return 1;
    if (PtInRect(&g_magPickHexRc, p)) return 2;
    return 0;
}

static void MagPickTipHide() {
    if (g_magInfoHwnd) KillTimer(g_magInfoHwnd, TIMER_MAG_PICKTIP);
    if (g_magTipHwnd) {
        DestroyWindow(g_magTipHwnd);
        g_magTipHwnd = NULL;
    }
}

// 複製後在被點的方框旁短暫顯示「已複製」(樣式同計時工具分段複製)：放在輔助視窗的外側 (遠離放大鏡的一邊)，
// 水平對齊被複製的那一段；外側放不下就放在輔助視窗的右側 (再放不下放左側)
static void MagPickTipShow(int which) {
    if (!g_magInfoHwnd) return;
    const RECT rc = (which == 1) ? g_magPickRgbRc : g_magPickHexRc;
    int fp = std::max(11, MulDiv(13, OverlayDpi(), 96));
    std::wstring ct = T(S_TMR_LAP_COPIED);
    Gdiplus::Font font(MagInfoFace(), (Gdiplus::REAL)fp, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::StringFormat* sf = Gdiplus::StringFormat::GenericTypographic();
    Gdiplus::RectF mt;
    {
        Gdiplus::Bitmap tmp(1, 1, PixelFormat32bppPARGB);
        Gdiplus::Graphics mg(&tmp);
        mg.MeasureString(ct.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &mt);
    }
    int pw = (int)(mt.Width + 0.999f) + 12, ph = fp + 8;
    RECT mr = MagMonRect(g_magRenPt);
    int iw = g_magInfoW, ih = g_magInfoCurH;
    bool below = g_magInfoPos.y > g_magRenSq.y;   // 輔助視窗在放大鏡下方：外側就是更下方
    int x = g_magInfoPos.x + (rc.left + rc.right) / 2 - pw / 2;
    int y = below ? g_magInfoPos.y + ih + 4 : g_magInfoPos.y - 4 - ph;
    if (x + pw > mr.right) x = mr.right - pw;
    if (x < mr.left) x = mr.left;
    if (y < mr.top || y + ph > mr.bottom) {
        x = g_magInfoPos.x + iw + 4;
        if (x + pw > mr.right) x = g_magInfoPos.x - 4 - pw;
        y = g_magInfoPos.y + rc.top + ((rc.bottom - rc.top) - ph) / 2;
        if (y < mr.top) y = mr.top;
        if (y + ph > mr.bottom) y = mr.bottom - ph;
    }
    if (!g_magTipHwnd) {
        DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
        g_magTipHwnd = CreateWindowExW(ex, L"MabinogiClientManagerMagnifier", L"ClientManagerMagnifierTip", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
        if (!g_magTipHwnd) return;
        MagSetAffinity(g_magTipHwnd);
        ExcludeFromPeek(g_magTipHwnd);
    }
    HDC sdc = GetDC(NULL);
    HDC mdc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = mdc ? CreateDib32(mdc, pw, ph, &bits) : NULL;
    if (dib && bits) {
        HGDIOBJ old = SelectObject(mdc, dib);
        {
            Gdiplus::Bitmap target(pw, ph, pw * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Gdiplus::Graphics gfx(&target);
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::GraphicsPath pp;
            TmrRoundRect(pp, 0.0f, 0.0f, (float)pw, (float)ph, 4.0f);
            Gdiplus::SolidBrush pbg(Gdiplus::Color(240, 35, 85, 50));
            gfx.FillPath(&pbg, &pp);
            gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            Gdiplus::SolidBrush ptx(Gdiplus::Color(255, 170, 255, 170));
            gfx.DrawString(ct.c_str(), -1, &font, Gdiplus::PointF(6.0f, 4.0f), sf, &ptx);
            gfx.Flush(Gdiplus::FlushIntentionSync);
        }
        POINT pos;
        pos.x = x;
        pos.y = y;
        SIZE size;
        size.cx = pw;
        size.cy = ph;
        POINT src;
        src.x = 0;
        src.y = 0;
        BLENDFUNCTION bf;
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = 255;
        bf.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(g_magTipHwnd, sdc, &pos, &size, mdc, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mdc, old);
    }
    if (dib) DeleteObject(dib);
    if (mdc) DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    ShowWindow(g_magTipHwnd, SW_SHOWNA);
    SetWindowPos(g_magTipHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(g_magInfoHwnd, TIMER_MAG_PICKTIP, 1500, NULL);   // 約 1.5 秒後消失；再複製一次會重新計時
}

// 複製：RGB 段複製 rgb(R,G,B) (不含空格)，HEX 段複製 XXXXXX (不含 #)
static void MagPickCopy(int which) {
    wchar_t b[40];
    if (which == 1) wsprintfW(b, L"rgb(%d,%d,%d)", g_magRenR, g_magRenG, g_magRenB);
    else wsprintfW(b, L"%02X%02X%02X", g_magRenR, g_magRenG, g_magRenB);
    CopyTextToClipboard(g_magInfoHwnd, b);
    MagPickTipShow(which);
}

// 繪製：擷取的像素放大 -> 十字準線 -> 座標 / 色碼 -> 深色圓弧外框，再用 UpdateLayeredWindow 更新視窗
static void MagRender(POINT pt, int range, int w) {
    if (!MagEnsureWinDib(w)) return;
    int half = range / 2;
    const unsigned* px = (const unsigned*)g_magCapBits;
    unsigned pv = px[(size_t)half * (size_t)range + (size_t)half];   // 指標所在的像素
    int pr = (int)((pv >> 16) & 0xFF), pg = (int)((pv >> 8) & 0xFF), pb = (int)(pv & 0xFF);
    {
        Gdiplus::Bitmap target(w, w, w * 4, PixelFormat32bppPARGB, (BYTE*)g_magBits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float fw = (float)w;
        float R = std::max(6.0f, std::min(16.0f, fw * 0.1f));       // 外框圓角
        float B = (float)std::max(2, std::min(4, w / 40));           // 外框粗細
        Gdiplus::GraphicsPath outer;
        TmrRoundRect(outer, 0.0f, 0.0f, fw, fw, R);
        gfx.SetClip(&outer);

        {   // 放大的畫面：視窗大小 = 擷取範圍 x 倍率，指標所在的像素位於 (half, half)
            Gdiplus::Bitmap cap(range, range, range * 4, PixelFormat32bppRGB, (BYTE*)g_magCapBits);
            gfx.SetInterpolationMode(g_mag.smooth ? Gdiplus::InterpolationModeHighQualityBicubic : Gdiplus::InterpolationModeNearestNeighbor);
            gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            Gdiplus::ImageAttributes ia;
            ia.SetWrapMode(Gdiplus::WrapModeTileFlipXY);   // 平滑縮放時避免邊緣出現半透明的框
            gfx.DrawImage(&cap, Gdiplus::Rect(0, 0, w, w), 0, 0, range, range, Gdiplus::UnitPixel, &ia);
        }

        if (g_mag.cross) {   // 十字準線：穿過指標所在像素的中心
            int cw = std::max(1, std::min(5, g_mag.crossWidth));
            float cf = ((float)half + 0.5f) * fw / (float)range;
            int c0 = (int)cf - (cw - 1) / 2;
            Gdiplus::SolidBrush cbr(Gdiplus::Color(255, (BYTE)((g_mag.crossColor >> 16) & 0xFF), (BYTE)((g_mag.crossColor >> 8) & 0xFF), (BYTE)(g_mag.crossColor & 0xFF)));
            gfx.FillRectangle(&cbr, c0, 0, cw, w);
            gfx.FillRectangle(&cbr, 0, c0, w, cw);
        }

        {   // 深色圓弧外框
            gfx.ResetClip();
            Gdiplus::GraphicsPath ring;
            TmrRoundRect(ring, B * 0.5f, B * 0.5f, fw - B, fw - B, std::max(1.0f, R - B * 0.5f));
            Gdiplus::Pen pen(Gdiplus::Color(255, 30, 30, 30), B);
            gfx.DrawPath(&pen, &ring);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT pos = MagPlace(pt, w);
    SIZE size;
    size.cx = w;
    size.cy = w;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(g_magHwnd, sdc, &pos, &size, g_magDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    if (!g_magShown) {
        ShowWindow(g_magHwnd, SW_SHOWNA);
        SetWindowPos(g_magHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        g_magShown = true;
    }
    if (!g_magAffOk) g_magAffOk = MagSetAffinity(g_magHwnd);   // 內容更新後再試一次 (建立視窗時可能失敗)
    g_magRenPt = pt;   // 取色模式要用這些資料重繪輔助視窗
    g_magRenSq = pos;
    g_magRenW = w;
    g_magRenR = pr;
    g_magRenG = pg;
    g_magRenB = pb;
    if (g_mag.info) MagRenderInfo(pt, pos, w, pr, pg, pb);
    else MagInfoHide();
}

// 定時更新 (只在啟用時有計時器)：擷取 -> 和上一次比較 -> 有變化才重繪；只有滑鼠移動時只搬移視窗
static void MagPickExit(bool resume);

static void MagTick() {
    if (!g_magHwnd || !g_mag.master) return;
    if (g_mag.fgOnly && !FgOnlyAllows(g_magShown)) {   // 遊戲不在前景：隱藏，不擷取 (中鍵也照常送出)
        if (g_magShown) {
            MagPickExit(false);
            MagInfoDestroy();
            ShowWindow(g_magHwnd, SW_HIDE);
            g_magShown = false;
            g_magHaveLast = false;
            g_magDirty = true;
        }
        return;
    }
    if (g_magShown && (++g_magTick % 60) == 0) {   // 偶爾重新置頂
        SetWindowPos(g_magHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (g_magInfoShown) SetWindowPos(g_magInfoHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (g_magPick) return;   // 取色模式：畫面固定，不擷取也不重繪
    POINT pt;
    if (!GetCursorPos(&pt)) return;
    int range = MagEffRange(), w = MagWinSize();
    if (!MagEnsureCap(range)) return;
    HDC sdc = GetDC(NULL);
    if (!sdc) return;
    int half = range / 2;
    BitBlt(g_magCapDc, 0, 0, range, range, sdc, pt.x - half, pt.y - half, g_mag.layered ? (SRCCOPY | CAPTUREBLT) : SRCCOPY);
    ReleaseDC(NULL, sdc);
    size_t n = (size_t)range * (size_t)range;
    const unsigned* cur = (const unsigned*)g_magCapBits;
    bool changed = (g_magPrev.size() != n) || memcmp(g_magPrev.data(), cur, n * sizeof(unsigned)) != 0;
    bool moved = !g_magHaveLast || pt.x != g_magLast.x || pt.y != g_magLast.y;
    if (!changed && !moved && !g_magDirty) return;
    if (changed) g_magPrev.assign(cur, cur + n);
    g_magLast = pt;
    g_magHaveLast = true;
    bool full = changed || g_magDirty || (g_mag.info && moved) || !g_magShown;
    g_magDirty = false;
    if (full) {
        MagRender(pt, range, w);
    } else {
        POINT pos = MagPlace(pt, w);
        SetWindowPos(g_magHwnd, NULL, pos.x, pos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

static bool MagPickCanStart() {
    return g_mag.master && g_mag.pick && g_mag.info && g_magHwnd && g_magShown && g_magInfoHwnd && g_magInfoShown;
}

// 結束取色模式：輔助視窗恢復穿透；resume = 恢復即時更新 (輔助視窗回到兩行)
static void MagPickExit(bool resume) {
    if (!g_magPick) return;
    g_magPick = false;
    g_magPickHover = 0;
    MagPickTipHide();
    if (g_magInfoHwnd) {
        LONG_PTR ex = GetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE);
        if (!(ex & WS_EX_TRANSPARENT)) SetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT);
    }
    if (resume && g_magHwnd && g_mag.master) {
        g_magDirty = true;
        MagTick();
    }
}

// 進入取色模式：先用目前的指標位置更新一次，再固定放大鏡與輔助視窗；輔助視窗取消穿透 (仍不搶焦點)，多一行標題與 X 按鈕
static void MagPickEnter() {
    if (g_magPick || !MagPickCanStart()) return;
    g_magDirty = true;
    MagTick();
    if (!MagPickCanStart()) return;
    g_magPick = true;
    g_magPickHover = 0;
    LONG_PTR ex = GetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE);
    if (ex & WS_EX_TRANSPARENT) SetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE, ex & ~(LONG_PTR)WS_EX_TRANSPARENT);
    MagPickRedraw();
}

// 全域滑鼠勾點：只看中鍵。要進入 / 結束取色模式的那次中鍵 (按下與放開) 吃掉，不送給遊戲；其他事件立刻放行。
// 勾點裡只通知視窗，實際的繪製在視窗訊息裡做 (避免勾點逾時)
static LRESULT CALLBACK MagPickMouseHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        if (wp == WM_MBUTTONDOWN) {
            DWORD_PTR eat = 0;   // 能不能取色要問介面執行緒 (只有中鍵會走到這裡)
            if (SendMessageTimeoutW(g_hWnd, WM_IN_MAGMID, 0, 0, SMTO_NORMAL, 200, &eat) && eat) {
                g_magPickEatUp = true;
                return 1;
            }
        } else if (wp == WM_MBUTTONUP && g_magPickEatUp) {
            g_magPickEatUp = false;
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

// 中鍵按下 (輸入執行緒詢問)：可以取色時切換取色模式，回傳 true = 吃掉這次按鍵
static bool MagPickMiddle() {
    if (!g_magPick && !MagPickCanStart()) return false;
    if (g_magHwnd) PostMessageW(g_magHwnd, WM_MAG_PICKTOGGLE, 0, 0);
    return true;
}

// 只有「放大鏡啟用 + 顯示座標與色碼 + 中鍵取色」時才安裝勾點，其餘時間不佔資源
static void MagPickHookSync() {
    bool want = g_mag.master && g_mag.pick && g_mag.info && g_magHwnd;
    if (want) {
        InputHook(&g_magPickHook, WH_MOUSE_LL, MagPickMouseHook, true);
    } else if (g_magPickHook) {
        InputHook(&g_magPickHook, WH_MOUSE_LL, MagPickMouseHook, false);
        g_magPickEatUp = false;
    }
}

static LRESULT CALLBACK MagProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    bool pickWnd = (g_magPick && hwnd == g_magInfoHwnd);   // 取色模式中的輔助視窗要能收到滑鼠
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_MAG_FRAME) MagTick();
        else if (wp == TIMER_MAG_PICKTIP) MagPickTipHide();   // 「已複製」提示時間到
        return 0;
    case WM_MAG_PICKTOGGLE:
        if (g_magPick) MagPickExit(true);
        else MagPickEnter();
        return 0;
    case WM_NCHITTEST:
        return pickWnd ? HTCLIENT : HTTRANSPARENT;
    case WM_SETCURSOR:
        if (pickWnd && LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(g_magPickHover ? 32649 : 32512)));   // IDC_HAND / IDC_ARROW
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (pickWnd) {
            TRACKMOUSEEVENT te;
            ZeroMemory(&te, sizeof(te));
            te.cbSize = sizeof(te);
            te.dwFlags = TME_LEAVE;
            te.hwndTrack = hwnd;
            TrackMouseEvent(&te);
            int h = MagPickHit((short)LOWORD(lp), (short)HIWORD(lp));
            if (h != g_magPickHover) {
                g_magPickHover = h;
                MagPickRedraw();
            }
        }
        return 0;
    case WM_MOUSELEAVE:
        if (pickWnd && g_magPickHover) {
            g_magPickHover = 0;
            MagPickRedraw();
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (pickWnd) {
            int h = MagPickHit((short)LOWORD(lp), (short)HIWORD(lp));
            if (h == 3) MagPickExit(true);
            else if (h) MagPickCopy(h);
        }
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool MagEnsureWindow() {
    if (g_magHwnd) return true;
    if (!g_magClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MagProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerMagnifier";
        RegisterClassExW(&wc);
        g_magClassReg = true;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;   // 滑鼠穿透
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerMagnifier", L"ClientManagerMagnifier", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!h) return false;
    g_magHwnd = h;
    g_magShown = false;
    g_magHaveLast = false;
    g_magDirty = true;
    g_magAffOk = MagSetAffinity(h);
    ExcludeFromPeek(h);
    return true;
}

static void MagDestroy() {
    MagPickExit(false);
    if (g_magPickHook) {
        InputHook(&g_magPickHook, WH_MOUSE_LL, MagPickMouseHook, false);
    }
    g_magPickEatUp = false;
    MagInfoDestroy();
    if (g_magHwnd) {
        KillTimer(g_magHwnd, TIMER_MAG_FRAME);
        DestroyWindow(g_magHwnd);
        g_magHwnd = NULL;
    }
    g_magShown = false;
    g_magHaveLast = false;
    g_magDirty = true;
    g_magAffOk = false;
    MagFreeDibs();
}

// 把目前的設定套用到視窗：沒啟用就釋放視窗與所有暫存 (不佔記憶體與 CPU)
static void MagSync() {
    MagPickExit(false);   // 設定有變動：先結束取色模式
    if (!g_mag.master) {
        MagDestroy();
        return;
    }
    if (!ImgEnsureGdip() || !MagEnsureWindow()) return;
    if (!g_mag.info) MagInfoDestroy();   // 沒有要顯示座標 / 色碼：釋放小視窗
    MagPickHookSync();
    g_magDirty = true;
    SetTimer(g_magHwnd, TIMER_MAG_FRAME, (UINT)std::max(16, 1000 / std::max(1, g_mag.fps)), NULL);
    MagTick();
}

static void MagShutdown() {
    MagDestroy();
}

