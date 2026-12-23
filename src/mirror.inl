// ClientManager 模組：畫面鏡像 (含在畫面上編輯)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ===========================================================================
//  畫面鏡像：把遊戲視窗客戶區裡的「來源區塊」即時複製到螢幕上的「目的位置」，最多 10 組
//  * 最近鄰 / 平滑：GDI BitBlt 擷取螢幕，蓋在來源上的視窗 (含本工具的疊加視窗) 可能一起被拍到；
//    目的視窗會嘗試用 SetWindowDisplayAffinity 排除在擷取之外，但部分環境沒有作用
//  * DWM：由系統把遊戲視窗的一塊合成到目的視窗，只有遊戲畫面
//  * 繪製：GDI+ 縮放到逐像素 Alpha 的分層視窗 (UpdateLayeredWindow)，不透明度用 SourceConstantAlpha
//  * 只有「總開關開啟 + 該組啟用 + 遊戲為前景」時才有計時器、擷取緩衝區與視窗，其餘時間不佔 CPU 與記憶體
//  * 座標：來源以遊戲視窗「客戶區」(不含標題列與邊框) 左上角為原點；目的位置是螢幕絕對座標
//  * 目的視窗只能在「編輯模式」(設定視窗的按鈕) 或輸入座標時移動；編輯模式：綠框 = 來源、藍框 = 目的位置
//  * 獨佔全螢幕 (Direct3D 全螢幕模式) 無法擷取：偵測到就暫停並提示
//  * 只在 UI 執行緒使用
// ===========================================================================
#define WM_SD_MIRCHANGED (WM_APP + 16)   // 畫面鏡像：總開關在視窗外被變更 / 獨佔全螢幕狀態改變，重新載入此頁
#define WM_SD_DYEEDIT (WM_APP + 73)      // 染色小幫手：在畫面上編輯結束 (wp = 1 儲存座標，0 取消)
#define WM_DYEED_END (WM_APP + 74)       // 染色編輯橫幅的按鈕 / Esc：結束編輯 (wp = 1 儲存座標，0 取消)
#define WM_SD_MIREDIT (WM_APP + 17)      // 畫面鏡像：編輯模式結束 (wp = 1 儲存座標，0 取消)
#define WM_MIR_EDITEND (WM_APP + 18)     // 編輯橫幅的按鈕：結束編輯模式 (wp = 1 儲存座標，0 取消)

static const int kMirGroups = 10;
static const int kMirMinZoom100 = 10, kMirMaxZoom100 = 1600;   // 放大比例以 100 倍的整數儲存：0.1x ~ 16x
static const int kMirMaxSide = 8192;                           // 目的端單邊的最大像素數
static const long long kMirMaxPixels = 8LL * 1024 * 1024;      // 目的端的最大像素數 (限制記憶體用量)
static const int kMirZoomPresets[] = { 50, 100, 150, 200, 300, 400, 800 };
static const int kMirZoomPresetCount = (int)(sizeof(kMirZoomPresets) / sizeof(kMirZoomPresets[0]));
static const int kMirFpsPresets[] = { 5, 10, 15, 30, 60 };
static const int kMirFpsPresetCount = (int)(sizeof(kMirFpsPresets) / sizeof(kMirFpsPresets[0]));
static const int kMirOpacityPresets[] = { 100, 90, 80, 70, 60, 50, 40, 30, 20, 10 };
static const int kMirOpacityPresetCount = (int)(sizeof(kMirOpacityPresets) / sizeof(kMirOpacityPresets[0]));

static const int kMirDwm = 2;

struct MirCfg {
    bool enabled;
    std::wstring name;
    int sx, sy, sw, sh;      // 來源：客戶區座標與大小 (像素)
    int refW, refH;          // 儲存來源當下的遊戲客戶區大小 (依比例模式的基準；0 = 未知，視為固定像素)
    int scaleMode;           // 視窗縮放時：0 = 固定像素，1 = 依比例
    int dx, dy;              // 目的端左上角 (螢幕絕對座標，不含邊框)
    int zoom100;             // 放大比例 x 100
    int smooth;              // 縮放演算法：0 = 最近鄰 (無模糊)，1 = 平滑，2 = DWM (系統合成的平滑縮放，kMirDwm)
    bool topmost, through, border, onlyChanged;
    int opacity;             // 5 ~ 100 (%)
    int fps;                 // 1 ~ 60
    int uid;                 // 只存在記憶體：設定視窗開啟期間新增 / 刪除組別後，靠它對回原本的組別
};

static void MirSetDefaults(MirCfg& g) {
    g.uid = ++g_cfgUid;
    g.enabled = true;
    g.name.clear();
    g.sx = 0;
    g.sy = 0;
    g.sw = 100;
    g.sh = 100;
    g.refW = 0;
    g.refH = 0;
    g.scaleMode = 0;
    g.dx = 100;
    g.dy = 100;
    g.zoom100 = 100;
    g.smooth = 0;
    g.topmost = true;
    g.through = true;
    g.border = true;
    g.onlyChanged = true;
    g.opacity = 100;
    g.fps = 30;
}

static bool MirCfgEqual(const MirCfg& a, const MirCfg& b) {
    return a.enabled == b.enabled && a.name == b.name && a.sx == b.sx && a.sy == b.sy && a.sw == b.sw && a.sh == b.sh &&
           a.refW == b.refW && a.refH == b.refH && a.scaleMode == b.scaleMode && a.dx == b.dx && a.dy == b.dy &&
           a.zoom100 == b.zoom100 && a.smooth == b.smooth && a.topmost == b.topmost && a.through == b.through &&
           a.border == b.border && a.onlyChanged == b.onlyChanged && a.opacity == b.opacity && a.fps == b.fps;
}

static bool g_mirMaster = false;
static int g_mirCount = 1;               // 實際有幾組 (1 ~ kMirGroups)
static MirCfg g_mir[kMirGroups];
static CfgStage<MirCfg, kMirGroups> g_mirStage;   // 設定視窗的暫存狀態 (見 stage.inl)

static std::wstring MirSec(int i) { return IniSec(L"Mirror", i); }

static std::wstring MirZoomText(int z100) {   // 200 -> 2、250 -> 2.5、125 -> 1.25
    wchar_t b[32];
    if (z100 % 100 == 0) wsprintfW(b, L"%d", z100 / 100);
    else if (z100 % 10 == 0) wsprintfW(b, L"%d.%d", z100 / 100, (z100 % 100) / 10);
    else wsprintfW(b, L"%d.%02d", z100 / 100, z100 % 100);
    return b;
}

static int MirParseZoom(const wchar_t* s, int def) {   // 接受 4、1.5、2,25；小數只取兩位
    int ip = 0, frac = 0, fd = 0;
    bool any = false;
    while (*s == L' ') ++s;
    while (*s >= L'0' && *s <= L'9') {
        ip = std::min(1000, ip * 10 + (*s - L'0'));
        any = true;
        ++s;
    }
    if (*s == L'.' || *s == L',') {
        ++s;
        while (*s >= L'0' && *s <= L'9' && fd < 2) {
            frac = frac * 10 + (*s - L'0');
            ++fd;
            any = true;
            ++s;
        }
        if (fd == 1) frac *= 10;
    }
    if (!any) return def;
    return std::max(kMirMinZoom100, std::min(kMirMaxZoom100, ip * 100 + frac));
}

static void MirLoadSettings() {
    g_mirMaster = IniBool(L"MirrorMaster", 0);
    g_mirCount = std::max(1, std::min(kMirGroups, (int)GetPrivateProfileIntW(L"Settings", L"MirrorCount", 1, g_iniPath.c_str())));
    for (int i = 0; i < kMirGroups; ++i) MirSetDefaults(g_mir[i]);
    for (int i = 0; i < g_mirCount; ++i) {
        MirCfg& g = g_mir[i];
        std::wstring s = MirSec(i);
        g.enabled = IniIntS(s, L"Enabled", 1, 0, 1) != 0;
        g.name = IniStrS(s, L"Name", 40);
        g.sx = IniIntS(s, L"SrcX", g.sx, 0, 100000);
        g.sy = IniIntS(s, L"SrcY", g.sy, 0, 100000);
        g.sw = IniIntS(s, L"SrcW", g.sw, 1, 7680);
        g.sh = IniIntS(s, L"SrcH", g.sh, 1, 7680);
        g.refW = IniIntS(s, L"RefW", 0, 0, 100000);
        g.refH = IniIntS(s, L"RefH", 0, 0, 100000);
        g.scaleMode = IniIntS(s, L"ResizeMode", 0, 0, 1);
        g.dx = IniIntS(s, L"DestX", g.dx, -100000, 100000);
        g.dy = IniIntS(s, L"DestY", g.dy, -100000, 100000);
        g.zoom100 = MirParseZoom(IniStrS(s, L"Zoom", 16).c_str(), 100);
        g.smooth = IniIntS(s, L"Smooth", 0, 0, 2);
        g.topmost = IniIntS(s, L"Topmost", 1, 0, 1) != 0;
        g.through = IniIntS(s, L"ClickThrough", 1, 0, 1) != 0;
        g.border = IniIntS(s, L"Border", 1, 0, 1) != 0;
        g.opacity = IniIntS(s, L"Opacity", 100, 5, 100);
        g.fps = IniIntS(s, L"Fps", 30, 1, 60);
        g.onlyChanged = IniIntS(s, L"OnlyChanged", 1, 0, 1) != 0;
    }
}

static void MirSaveGroup(int i) {
    const MirCfg& g = g_mir[i];
    std::wstring s = MirSec(i);
    SaveIntS(s, L"Enabled", g.enabled ? 1 : 0);
    SaveStringS(s, L"Name", g.name);
    SaveIntS(s, L"SrcX", g.sx);
    SaveIntS(s, L"SrcY", g.sy);
    SaveIntS(s, L"SrcW", g.sw);
    SaveIntS(s, L"SrcH", g.sh);
    SaveIntS(s, L"RefW", g.refW);
    SaveIntS(s, L"RefH", g.refH);
    SaveIntS(s, L"ResizeMode", g.scaleMode);
    SaveIntS(s, L"DestX", g.dx);
    SaveIntS(s, L"DestY", g.dy);
    SaveStringS(s, L"Zoom", MirZoomText(g.zoom100));
    SaveIntS(s, L"Smooth", g.smooth);
    SaveIntS(s, L"Topmost", g.topmost ? 1 : 0);
    SaveIntS(s, L"ClickThrough", g.through ? 1 : 0);
    SaveIntS(s, L"Border", g.border ? 1 : 0);
    SaveIntS(s, L"Opacity", g.opacity);
    SaveIntS(s, L"Fps", g.fps);
    SaveIntS(s, L"OnlyChanged", g.onlyChanged ? 1 : 0);
}

static void MirSaveAll() {
    SaveInt(L"MirrorMaster", g_mirMaster ? 1 : 0);
    SaveInt(L"MirrorCount", g_mirCount);
    for (int i = 0; i < g_mirCount; ++i) MirSaveGroup(i);
    for (int i = g_mirCount; i < kMirGroups; ++i) {   // 刪除掉的組別：移除設定檔裡多餘的區段
        if (IniHasS(MirSec(i), L"Enabled")) WritePrivateProfileStringW(MirSec(i).c_str(), NULL, NULL, g_iniPath.c_str());
    }
}

// 設定檔裡還沒有的項目補上完整的預設值 (已經有的不動，保留使用者加的註解)
static void MirSaveMissing() {
    if (!IniHasS(L"Settings", L"MirrorMaster")) SaveInt(L"MirrorMaster", g_mirMaster ? 1 : 0);
    if (!IniHasS(L"Settings", L"MirrorCount")) SaveInt(L"MirrorCount", g_mirCount);
    for (int i = 0; i < g_mirCount; ++i) {
        if (!IniHasS(MirSec(i), L"Enabled")) MirSaveGroup(i);
    }
}

// 目的端實際大小 (不含邊框)：來源大小 x 放大比例；單邊與總像素數有上限，超過時等比例縮小
static void MirDestSize(int sw, int sh, int zoom100, int* w, int* h) {
    double z = (double)zoom100 / 100.0;
    double dw = std::max(1.0, (double)sw * z), dh = std::max(1.0, (double)sh * z);
    double lim = 1.0;
    if (dw > (double)kMirMaxSide) lim = std::min(lim, (double)kMirMaxSide / dw);
    if (dh > (double)kMirMaxSide) lim = std::min(lim, (double)kMirMaxSide / dh);
    if (dw * dh * lim * lim > (double)kMirMaxPixels) lim = std::min(lim, sqrt((double)kMirMaxPixels / (dw * dh)));
    *w = std::max(1, (int)(dw * lim + 0.5));
    *h = std::max(1, (int)(dh * lim + 0.5));
}

// 來源在目前客戶區 (cw x ch) 中的範圍 (客戶區座標，可能超出客戶區)：依比例模式把座標與大小乘上 (目前大小 / 基準大小)
static RECT MirIdealSrc(const MirCfg& g, int cw, int ch) {
    RECT r;
    if (g.scaleMode == 1 && g.refW > 0 && g.refH > 0) {
        r.left = (int)floor((double)g.sx * cw / g.refW + 0.5);
        r.top = (int)floor((double)g.sy * ch / g.refH + 0.5);
        int w = std::max(1, (int)floor((double)g.sw * cw / g.refW + 0.5));
        int h = std::max(1, (int)floor((double)g.sh * ch / g.refH + 0.5));
        r.right = r.left + w;
        r.bottom = r.top + h;
    } else {
        r.left = g.sx;
        r.top = g.sy;
        r.right = g.sx + g.sw;
        r.bottom = g.sy + g.sh;
    }
    return r;
}

// ---- 遊戲視窗 / 客戶區 ----
static HWND MirGameWindow() {
    HWND h = g_gameHwnd;
    if (h && IsWindow(h)) return h;
    DWORD gp = g_gamePid;
    return gp ? FindMainWindow(gp) : NULL;
}

// 客戶區 (不含標題列與邊框) 在螢幕上的左上角與大小
static bool MirClient(HWND h, POINT* org, int* cw, int* ch) {
    RECT cr;
    if (!h || !GetClientRect(h, &cr)) return false;
    POINT tl;
    tl.x = 0;
    tl.y = 0;
    if (!ClientToScreen(h, &tl)) return false;
    *org = tl;
    *cw = (int)(cr.right - cr.left);
    *ch = (int)(cr.bottom - cr.top);
    return *cw > 0 && *ch > 0;
}

// 遊戲是否在 Direct3D 獨佔全螢幕 (無法擷取)；無邊框全視窗模式不算
static bool MirIsExclusive(HWND h) {
    return h && IsFullscreenWindow(h) && QueryD3DFullscreenState() == QUNS_RUNNING_D3D_FULL_SCREEN;
}

// ---- 執行階段 ----
struct MirRun {
    HWND hwnd;
    bool shown, affOk, dirty, havePrev;
    HDC capDc;                 // 螢幕擷取 (來源可見範圍)
    HBITMAP capDib;
    HGDIOBJ capOld;
    void* capBits;
    int capW, capH;
    std::vector<unsigned> prev;   // 上一次擷取的像素：沒有變化就不重繪
    HDC winDc;                 // 目的視窗的畫面 (32bpp 預乘 Alpha DIB)
    HBITMAP winDib;
    HGDIOBJ winOld;
    void* winBits;
    int winW, winH;
    double last;               // 上次更新的時間 (毫秒)
    bool dwm;                  // 目的視窗是 DWM thumbnail 用的 (和自己繪製的視窗不能互換，切換演算法時重建)
    HTHUMBNAIL thumb;
    HWND thumbSrc;             // 註冊時的遊戲視窗
    RECT thumbRect, thumbWin;  // 目前設定的來源範圍與視窗位置：沒變就不用更新
    MirRun() : hwnd(NULL), shown(false), affOk(false), dirty(true), havePrev(false), capDc(NULL), capDib(NULL), capOld(NULL), capBits(NULL),
               capW(0), capH(0), winDc(NULL), winDib(NULL), winOld(NULL), winBits(NULL), winW(0), winH(0), last(0.0), dwm(false), thumb(NULL), thumbSrc(NULL), thumbRect(), thumbWin() {}
};

static MirRun g_mirRun[kMirGroups];
static HWND g_mirCtl = NULL;       // 只負責計時器的隱藏視窗
static bool g_mirClassReg = false, g_mirActive = false, g_mirPeriod = false;
static bool g_mirEditing = false;  // 編輯模式中 (顯示預覽，並隱藏正在編輯的那一組)
static bool g_mirPreview = false;  // 設定視窗正顯示「畫面鏡像」頁 (遊戲不在前景也顯示，方便預覽)
static int g_mirEditGroup = -1;
static bool g_mirExcl = false, g_mirExclShown = false;   // 遊戲目前是否獨佔全螢幕、是否已提示過
static ULONGLONG g_mirExclCheck = 0;

static void MirNotifyDlg() { NotifySettings(WM_SD_MIRCHANGED); }

static double MirNowMs() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / g_qpcFreq;
}

static void MirFreeCap(MirRun& r) {
    if (r.capDc) {
        if (r.capDib) {
            SelectObject(r.capDc, r.capOld);
            DeleteObject(r.capDib);
        }
        DeleteDC(r.capDc);
    }
    r.capDc = NULL;
    r.capDib = NULL;
    r.capOld = NULL;
    r.capBits = NULL;
    r.capW = 0;
    r.capH = 0;
    r.havePrev = false;
    std::vector<unsigned>().swap(r.prev);
}

static void MirFreeWin(MirRun& r) {
    if (r.winDc) {
        if (r.winDib) {
            SelectObject(r.winDc, r.winOld);
            DeleteObject(r.winDib);
        }
        DeleteDC(r.winDc);
    }
    r.winDc = NULL;
    r.winDib = NULL;
    r.winOld = NULL;
    r.winBits = NULL;
    r.winW = 0;
    r.winH = 0;
}

static bool MirEnsureDib(HDC* dc, HBITMAP* dib, HGDIOBJ* old, void** bits, int* curW, int* curH, int w, int h) {
    if (*dib && *curW == w && *curH == h) return true;
    if (!*dc) {
        HDC s = GetDC(NULL);
        *dc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!*dc) return false;
    }
    if (*dib) {
        SelectObject(*dc, *old);
        DeleteObject(*dib);
        *dib = NULL;
        *bits = NULL;
    }
    void* b = NULL;
    HBITMAP d = CreateDib32(*dc, w, h, &b);
    if (!d || !b) {
        if (d) DeleteObject(d);
        *curW = 0;
        *curH = 0;
        return false;
    }
    *dib = d;
    *bits = b;
    *old = SelectObject(*dc, d);
    *curW = w;
    *curH = h;
    return true;
}

static bool MirEnsureCap(MirRun& r, int w, int h) {
    bool had = (r.capDib && r.capW == w && r.capH == h);
    if (!MirEnsureDib(&r.capDc, &r.capDib, &r.capOld, &r.capBits, &r.capW, &r.capH, w, h)) return false;
    if (!had) {
        r.havePrev = false;
        r.prev.clear();
    }
    return true;
}

static bool MirEnsureWin(MirRun& r, int w, int h) {
    return MirEnsureDib(&r.winDc, &r.winDib, &r.winOld, &r.winBits, &r.winW, &r.winH, w, h);
}

static void MirTick();

static LRESULT CALLBACK MirProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER:
        if (wp == TIMER_MIR_FRAME && hwnd == g_mirCtl) MirTick();
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_PAINT:
        if (GetWindowLongPtrW(hwnd, GWLP_USERDATA) == kMirDwm) {   // DWM 模式：整個視窗塗邊框色，內部由 thumbnail 蓋住
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            HBRUSH br = CreateSolidBrush(RGB(30, 30, 30));
            FillRect(dc, &ps.rcPaint, br);
            DeleteObject(br);
            EndPaint(hwnd, &ps);
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool MirRegisterClass() {
    if (g_mirClassReg) return true;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MirProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"MabinogiClientManagerMirror";
    if (!RegisterClassExW(&wc)) return false;
    g_mirClassReg = true;
    return true;
}

static bool MirEnsureCtl() {
    if (g_mirCtl) return true;
    if (!MirRegisterClass()) return false;
    g_mirCtl = CreateWindowExW(0, L"MabinogiClientManagerMirror", L"ClientManagerMirrorTimer", WS_POPUP, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInst, NULL);
    return g_mirCtl != NULL;
}

static bool MirEnsureWindow(int i) {
    MirRun& r = g_mirRun[i];
    if (r.hwnd) return true;
    if (!MirRegisterClass()) return false;
    const MirCfg& g = g_mir[i];
    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (g.topmost) ex |= WS_EX_TOPMOST;
    if (g.through) ex |= WS_EX_TRANSPARENT;   // 滑鼠穿透
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerMirror", L"ClientManagerMirror", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!h) return false;
    r.hwnd = h;
    r.dwm = g.smooth == kMirDwm;
    if (r.dwm) SetWindowLongPtrW(h, GWLP_USERDATA, kMirDwm);
    r.shown = false;
    r.dirty = true;
    r.havePrev = false;
    // DWM 視窗不能排除擷取 (設了之後畫面上看不到)；它的來源是遊戲視窗本身，不會鏡像到自己
    r.affOk = r.dwm ? true : MagSetAffinity(h);   // 嘗試排除在擷取之外 (部分環境沒有作用)
    ExcludeFromPeek(h);
    return true;
}

static void MirApplyStyle(int i) {
    MirRun& r = g_mirRun[i];
    const MirCfg& g = g_mir[i];
    LONG_PTR ex = GetWindowLongPtrW(r.hwnd, GWL_EXSTYLE);
    LONG_PTR want = ex;
    if (g.through) want |= (LONG_PTR)WS_EX_TRANSPARENT;
    else want &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (want != ex) SetWindowLongPtrW(r.hwnd, GWL_EXSTYLE, want);
    bool isTop = (ex & WS_EX_TOPMOST) != 0;
    if (g.topmost != isTop) SetWindowPos(r.hwnd, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void MirHideGroup(int i) {
    MirRun& r = g_mirRun[i];
    if (r.hwnd && r.shown) ShowWindow(r.hwnd, SW_HIDE);
    r.shown = false;
    r.dirty = true;
    r.havePrev = false;
}

static void MirHideAll() {
    for (int i = 0; i < kMirGroups; ++i) MirHideGroup(i);
}

static void MirDestroyGroup(int i) {
    MirRun& r = g_mirRun[i];
    if (r.thumb) {
        DwmUnregisterThumbnail(r.thumb);
        r.thumb = NULL;
        r.thumbSrc = NULL;
    }
    if (r.hwnd) {
        DestroyWindow(r.hwnd);
        r.hwnd = NULL;
    }
    r.shown = false;
    r.affOk = false;
    r.dirty = true;
    MirFreeCap(r);
    MirFreeWin(r);
}

// 繪製：擷取的畫面縮放到目的視窗 (可見部分對應到目的端相同比例的位置) -> 深色細邊框 (畫在外側) -> UpdateLayeredWindow
static void MirRender(int i, const RECT& ideal, const RECT& vis) {
    const MirCfg& g = g_mir[i];
    MirRun& r = g_mirRun[i];
    int dw, dh;
    MirDestSize(g.sw, g.sh, g.zoom100, &dw, &dh);
    int b = g.border ? 1 : 0;
    int ww = dw + 2 * b, wh = dh + 2 * b;
    if (!MirEnsureWin(r, ww, wh)) return;
    int iw = std::max(1, (int)(ideal.right - ideal.left)), ih = std::max(1, (int)(ideal.bottom - ideal.top));
    int vw = (int)(vis.right - vis.left), vh = (int)(vis.bottom - vis.top);
    int rx = (int)floor((double)(vis.left - ideal.left) * dw / iw + 0.5);
    int ry = (int)floor((double)(vis.top - ideal.top) * dh / ih + 0.5);
    int rr = (int)floor((double)(vis.right - ideal.left) * dw / iw + 0.5);
    int rb = (int)floor((double)(vis.bottom - ideal.top) * dh / ih + 0.5);
    {
        Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)r.winBits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        {
            Gdiplus::Bitmap cap(vw, vh, vw * 4, PixelFormat32bppRGB, (BYTE*)r.capBits);
            gfx.SetInterpolationMode(g.smooth ? Gdiplus::InterpolationModeHighQualityBicubic : Gdiplus::InterpolationModeNearestNeighbor);
            gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            Gdiplus::ImageAttributes ia;
            ia.SetWrapMode(Gdiplus::WrapModeTileFlipXY);   // 平滑縮放時避免邊緣出現半透明的框
            gfx.DrawImage(&cap, Gdiplus::Rect(b + rx, b + ry, std::max(1, rr - rx), std::max(1, rb - ry)), 0, 0, vw, vh, Gdiplus::UnitPixel, &ia);
        }
        if (b) {   // 深色細邊框：畫在目的端範圍的外側 (視窗比目的端大 1 像素)
            Gdiplus::SolidBrush br(Gdiplus::Color(255, 30, 30, 30));
            gfx.FillRectangle(&br, 0, 0, ww, 1);
            gfx.FillRectangle(&br, 0, wh - 1, ww, 1);
            gfx.FillRectangle(&br, 0, 0, 1, wh);
            gfx.FillRectangle(&br, ww - 1, 0, 1, wh);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT pos;
    pos.x = g.dx - b;
    pos.y = g.dy - b;
    SIZE size;
    size.cx = ww;
    size.cy = wh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)(std::max(5, std::min(100, g.opacity)) * 255 / 100);
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(r.hwnd, sdc, &pos, &size, r.winDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    MirApplyStyle(i);
    if (!r.shown) {
        ShowWindow(r.hwnd, SW_SHOWNA);
        SetWindowPos(r.hwnd, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        r.shown = true;
    }
    if (!r.affOk) r.affOk = MagSetAffinity(r.hwnd);   // 建立視窗時可能失敗，之後再試一次
}

// DWM 模式：不擷取、不繪製，只告訴系統「把遊戲視窗的哪一塊放到目的視窗」；畫面更新由系統合成
static void MirUpdateThumb(int i, HWND gh, const RECT& ideal, const RECT& vis) {
    const MirCfg& g = g_mir[i];
    MirRun& r = g_mirRun[i];
    int dw, dh;
    MirDestSize(g.sw, g.sh, g.zoom100, &dw, &dh);
    int iw = std::max(1, (int)(ideal.right - ideal.left)), ih = std::max(1, (int)(ideal.bottom - ideal.top));
    int rx = (int)floor((double)(vis.left - ideal.left) * dw / iw + 0.5);
    int ry = (int)floor((double)(vis.top - ideal.top) * dh / ih + 0.5);
    int rr = (int)floor((double)(vis.right - ideal.left) * dw / iw + 0.5);
    int rb = (int)floor((double)(vis.bottom - ideal.top) * dh / ih + 0.5);
    int b = g.border ? 1 : 0;
    RECT win = { g.dx + rx - b, g.dy + ry - b, g.dx + std::max(rx + 1, rr) + b, g.dy + std::max(ry + 1, rb) + b };   // 只蓋住可見部分
    if (r.thumb && r.thumbSrc != gh) {
        DwmUnregisterThumbnail(r.thumb);
        r.thumb = NULL;
    }
    bool fresh = !r.thumb;
    if (fresh) {
        if (FAILED(DwmRegisterThumbnail(r.hwnd, gh, &r.thumb))) {
            r.thumb = NULL;
            MirHideGroup(i);
            return;
        }
        r.thumbSrc = gh;
    }
    if (!fresh && !r.dirty && r.shown && EqualRect(&r.thumbRect, &vis) && EqualRect(&r.thumbWin, &win)) return;
    r.thumbRect = vis;
    r.thumbWin = win;
    r.dirty = false;
    int ww = win.right - win.left, wh = win.bottom - win.top;
    SetLayeredWindowAttributes(r.hwnd, 0, (BYTE)(std::max(5, std::min(100, g.opacity)) * 255 / 100), LWA_ALPHA);
    SetWindowPos(r.hwnd, NULL, win.left, win.top, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
    DWM_THUMBNAIL_PROPERTIES p;
    ZeroMemory(&p, sizeof(p));
    p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY;
    p.rcDestination.left = b;
    p.rcDestination.top = b;
    p.rcDestination.right = ww - b;
    p.rcDestination.bottom = wh - b;
    p.rcSource = vis;
    p.fVisible = TRUE;
    p.fSourceClientAreaOnly = TRUE;
    DwmUpdateThumbnailProperties(r.thumb, &p);
    InvalidateRect(r.hwnd, NULL, TRUE);
    MirApplyStyle(i);
    if (!r.shown) {
        ShowWindow(r.hwnd, SW_SHOWNA);
        SetWindowPos(r.hwnd, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        r.shown = true;
    }
}

static void MirTickGroup(int i, HWND gh, POINT org, int cw, int ch, double now) {
    const MirCfg& g = g_mir[i];
    MirRun& r = g_mirRun[i];
    if (!g.enabled || (g_mirEditing && i == g_mirEditGroup)) {   // 編輯中的那一組由編輯框取代
        MirHideGroup(i);
        return;
    }
    bool dwm = g.smooth == kMirDwm;
    if (r.hwnd && r.dwm != dwm) MirDestroyGroup(i);
    if (!MirEnsureWindow(i)) return;
    double interval = 1000.0 / (double)(dwm ? 10 : std::max(1, g.fps));   // DWM 只需要偶爾檢查遊戲視窗大小
    if (r.shown && !r.dirty && now - r.last < interval * 0.9) return;
    r.last = now;
    RECT ideal = MirIdealSrc(g, cw, ch);
    RECT cl;
    cl.left = 0;
    cl.top = 0;
    cl.right = cw;
    cl.bottom = ch;
    RECT vis;
    if (!IntersectRect(&vis, &ideal, &cl)) {   // 來源完全在客戶區外
        MirHideGroup(i);
        return;
    }
    if (dwm) {
        MirUpdateThumb(i, gh, ideal, vis);
        return;
    }
    int vw = (int)(vis.right - vis.left), vh = (int)(vis.bottom - vis.top);
    if (!MirEnsureCap(r, vw, vh)) return;
    HDC sdc = GetDC(NULL);
    if (!sdc) return;
    BitBlt(r.capDc, 0, 0, vw, vh, sdc, (int)(org.x + vis.left), (int)(org.y + vis.top), SRCCOPY);   // 不含 CAPTUREBLT：分層視窗 (本工具的疊加視窗) 不會被擷取
    ReleaseDC(NULL, sdc);
    bool changed = true;
    if (g.onlyChanged) {   // 省資源模式：畫面沒有變化就不縮放、不重繪
        size_t n = (size_t)vw * (size_t)vh;
        const unsigned* cur = (const unsigned*)r.capBits;
        changed = !r.havePrev || r.prev.size() != n || memcmp(r.prev.data(), cur, n * sizeof(unsigned)) != 0;
        if (changed) r.prev.assign(cur, cur + n);
        r.havePrev = true;
    }
    if (!changed && !r.dirty && r.shown) return;
    r.dirty = false;
    MirRender(i, ideal, vis);
}

// 定時更新 (只在作用中才有計時器)
static void MirTick() {
    if (!g_mirActive) return;
    HWND gh = MirGameWindow();
    POINT org;
    org.x = 0;
    org.y = 0;
    int cw = 0, ch = 0;
    if (!gh || IsIconic(gh) || !MirClient(gh, &org, &cw, &ch)) {   // 遊戲關閉 / 最小化：隱藏目的端
        MirHideAll();
        return;
    }
    ULONGLONG tk = GetTickCount64();
    if (tk - g_mirExclCheck >= 500) {   // 獨佔全螢幕偵測：每 0.5 秒確認一次
        g_mirExclCheck = tk;
        bool ex = MirIsExclusive(gh);
        if (ex != g_mirExcl) {
            g_mirExcl = ex;
            g_mirExclShown = false;
            MirNotifyDlg();
        }
    }
    if (g_mirExcl) {   // 獨佔全螢幕無法擷取 (黑畫面)：暫停並提示一次
        MirHideAll();
        if (!g_mirExclShown) {
            g_mirExclShown = true;
            ShowToast(T(S_MIR_EXCL_TOAST));
        }
        return;
    }
    double now = MirNowMs();
    for (int i = 0; i < g_mirCount; ++i) MirTickGroup(i, gh, org, cw, ch, now);
}

static bool MirAnyEnabled() {
    if (!g_mirMaster) return false;
    for (int i = 0; i < g_mirCount; ++i) {
        if (g_mir[i].enabled) return true;
    }
    return false;
}

// 目前是否該作用：1 = 是，0 = 否，-1 = 維持目前狀態 (前景是本工具自己的視窗 / 選單，或工作列；同圖片置頂的做法)
static int MirWantState() {
    DWORD gp = g_gamePid;
    if (!gp) return 0;
    if (g_mirEditing) return 1;
    HWND fg = GetForegroundWindow();
    if (g_setDlg && fg == g_setDlg) return 0;   // 設定視窗在前景時不鏡像 (目的畫面可能蓋住設定視窗)；切回遊戲 (前景) 就會繼續鏡像
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);
    if (fg && (fgPid == GetCurrentProcessId() || IsTaskbarClass(fg))) return -1;
    return fgPid == gp ? 1 : 0;
}

static void MirDeactivate() {
    if (g_mirCtl) KillTimer(g_mirCtl, TIMER_MIR_FRAME);
    if (g_mirPeriod) {
        timeEndPeriod(1);
        g_mirPeriod = false;
    }
    for (int i = 0; i < kMirGroups; ++i) {   // 隱藏目的端，並釋放擷取 / 繪製緩衝區
        MirHideGroup(i);
        MirFreeCap(g_mirRun[i]);
        MirFreeWin(g_mirRun[i]);
    }
    g_mirActive = false;
}

static void MirActivate() {
    if (!ImgEnsureGdip() || !MirEnsureCtl()) return;
    int maxFps = 1;
    for (int i = 0; i < g_mirCount; ++i) {
        if (g_mir[i].enabled) maxFps = std::max(maxFps, g_mir[i].smooth == kMirDwm ? 10 : g_mir[i].fps);
    }
    if (maxFps > 30 && !g_mirPeriod) {   // 高更新率時才提高系統計時器精度 (否則 Windows 的計時器只有約 15 毫秒的解析度)
        timeBeginPeriod(1);
        g_mirPeriod = true;
    } else if (maxFps <= 30 && g_mirPeriod) {
        timeEndPeriod(1);
        g_mirPeriod = false;
    }
    for (int i = 0; i < kMirGroups; ++i) {
        g_mirRun[i].dirty = true;
        g_mirRun[i].havePrev = false;
    }
    g_mirExclCheck = 0;
    g_mirActive = true;
    SetTimer(g_mirCtl, TIMER_MIR_FRAME, (UINT)std::max(10, 1000 / maxFps), NULL);
    MirTick();
}

// 前景 / 最小化 / 遊戲行程改變時呼叫 (事件觸發，不輪詢)
static void MirUpdateVisibility() {
    if (!MirAnyEnabled()) return;
    int st = MirWantState();
    if (st < 0) return;
    if (st == 1 && !g_mirActive) MirActivate();
    else if (st == 0 && g_mirActive) MirDeactivate();
}

static void MirDestroyAll() {
    MirDeactivate();
    for (int i = 0; i < kMirGroups; ++i) MirDestroyGroup(i);
    if (g_mirCtl) {
        DestroyWindow(g_mirCtl);
        g_mirCtl = NULL;
    }
}

// 設定變更後：沒有用到的組別釋放視窗，並依目前狀態重新判斷
static void MirSync() {
    if (!MirAnyEnabled()) {
        MirDestroyAll();
        return;
    }
    for (int i = 0; i < kMirGroups; ++i) {
        if (i >= g_mirCount || !g_mir[i].enabled) MirDestroyGroup(i);
    }
    bool was = g_mirActive;
    MirDeactivate();
    int st = MirWantState();
    if (st == 1 || (st < 0 && was)) MirActivate();
}

// ---- 暫存狀態：選單 / 連點圖示的開關仍立即儲存 ----
static void MirPersistMaster() {
    g_mirStage.master = g_mirMaster;
    SaveInt(L"MirrorMaster", g_mirMaster ? 1 : 0);
}

static void MirPersistEnabled(int i) {
    int k = g_mirStage.SaveIndex(i, g_mir[i].uid);
    if (k < 0) return;
    if (g_mirStage.on) g_mirStage.base[k].enabled = g_mir[i].enabled;
    SaveIntS(MirSec(k), L"Enabled", g_mir[i].enabled ? 1 : 0);
}

static void MirStageBegin() { g_mirStage.Begin(g_mir, g_mirCount, g_mirMaster); }
static void MirStageCommit() {
    if (!g_mirStage.on) return;
    g_mirStage.Commit(g_mir, g_mirCount, g_mirMaster, MirCfgEqual, MirSaveGroup, MirSec, L"MirrorCount", L"MirrorMaster");
    MirSync();
}

// 「取消」或關閉設定視窗：回到基準值
static void MirStageCancel() {
    if (!g_mirStage.on) return;
    g_mirMaster = g_mirStage.master;
    g_mirCount = g_mirStage.count;
    for (int i = 0; i < kMirGroups; ++i) g_mir[i] = g_mirStage.base[i];
    g_mirStage.on = false;
    if (IsWindow(g_hWnd)) MirSync();   // 結束程式中就不用重建視窗
}

// ---------------------------------------------------------------------------
//  編輯模式：在遊戲畫面上用綠框 (來源，可拖曳 / 縮放) 與藍框 (目的位置，可拖曳) 直接設定；
//  上方的橫幅有「儲存座標」與「取消」。框是分層視窗 (不會被鏡像擷取到)。
// ---------------------------------------------------------------------------
static bool g_mirEdPreview = false;   // 預覽：藍框內即時顯示鏡像內容
static int g_mirEdSel = 1;            // 目前選取的框 (1 = 來源綠框，2 = 目的藍框)：方向鍵微調的對象
static HWND g_mirEdLblSrc = NULL, g_mirEdLblDst = NULL;   // 綠 / 藍框的文字標籤 (獨立的小視窗，貼在框的下方或上方)
static HWND g_mirEdSrc = NULL, g_mirEdDst = NULL, g_mirEdBar = NULL, g_mirEdBack = NULL;   // 來源框、目的框、橫幅、全螢幕的深色半透明背景
// 來源框的視窗比實際的來源範圍大一圈 (kMirEdM 像素)：邊框畫在範圍外側，範圍內部幾乎全透明，預覽 / 鏡像擷取時才不會把框的顏色擷取進去
static const int kMirEdM = 3;
static bool MirEdSrcRegion(RECT* r) {   // 來源框代表的實際來源範圍 (螢幕座標)
    if (!g_mirEdSrc || !GetWindowRect(g_mirEdSrc, r)) return false;
    InflateRect(r, -kMirEdM, -kMirEdM);
    return true;
}
static bool MirEdDstRegion(RECT* r) {   // 目標框代表的實際鏡像範圍 (螢幕座標)：和來源框一樣，視窗比範圍大一圈
    if (!g_mirEdDst || !GetWindowRect(g_mirEdDst, r)) return false;
    InflateRect(r, -kMirEdM, -kMirEdM);
    return true;
}
// 預覽中：背景遮罩在來源範圍挖一個洞 (視窗區域)，預覽擷取到的才不會是被遮罩調暗的畫面；洞上面有綠框 (幾乎全透明但可點選)，點擊仍然不會穿到遊戲
static void MirEdBackHole() {
    if (!g_mirEdBack) return;
    RECT r;
    if (!g_mirEdPreview || !MirEdSrcRegion(&r)) {
        SetWindowRgn(g_mirEdBack, NULL, TRUE);
        return;
    }
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    HRGN full = CreateRectRgn(0, 0, vw, vh);
    HRGN hole = CreateRectRgn((int)r.left - vx, (int)r.top - vy, (int)r.right - vx, (int)r.bottom - vy);
    if (full && hole) CombineRgn(full, full, hole, RGN_DIFF);
    if (hole) DeleteObject(hole);
    if (full) SetWindowRgn(g_mirEdBack, full, TRUE);   // 區域交給系統管理，不用另外釋放
}
static RECT g_mirEdClient = { 0, 0, 0, 0 };   // 開始編輯時，遊戲客戶區在螢幕上的範圍
static RECT g_mirEdInitSrc = { 0, 0, 0, 0 }, g_mirEdInitDst = { 0, 0, 0, 0 };   // 開始編輯時兩個框的範圍 (取消時判斷有沒有變動)
static int g_mirEdZoom100 = 200;
static bool g_mirEdClassReg = false;
static HFONT g_mirEdFont = NULL, g_mirEdFontB = NULL;
static std::wstring g_mirEdTitle;
static MirCfg g_mirEdCfg;        // 編輯開始時的設定
static MirCfg g_mirEdResult;     // 按「儲存座標」後的結果 (只有座標相關欄位有變)
static int g_mirEdResultGroup = -1;

static void MirEdPreviewRender();

static void MirEdPaint(HWND h, bool isSrc) {
    if (!isSrc && g_mirEdPreview) {   // 預覽中：藍框內顯示鏡像內容
        MirEdPreviewRender();
        return;
    }
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return;
    int w = (int)(wr.right - wr.left), hh = (int)(wr.bottom - wr.top);
    if (w < 1 || hh < 1) return;
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = dc ? CreateDib32(dc, w, hh, &bits) : NULL;
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        if (dc) DeleteDC(dc);
        ReleaseDC(NULL, sdc);
        return;
    }
    HGDIOBJ old = SelectObject(dc, dib);
    {
        Gdiplus::Bitmap target(w, hh, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        BYTE cr = isSrc ? 60 : 70, cg = isSrc ? 200 : 130, cb = isSrc ? 90 : 255;   // 綠框 = 來源，藍框 = 目的位置
        bool selected = (g_mirEdSel == (isSrc ? 1 : 2));   // 選取中的框：黃色粗邊框
        if (isSrc) {
            // 來源框：邊框畫在範圍外側的 kMirEdM 像素；平常範圍內填半透明綠色，預覽中幾乎全透明 (Alpha 1，仍可點選拖曳)，才不會把綠色擷取進預覽
            Gdiplus::SolidBrush faint(Gdiplus::Color(g_mirEdPreview ? 1 : 60, cr, cg, cb));
            gfx.FillRectangle(&faint, 0, 0, w, hh);
            Gdiplus::SolidBrush ring(selected ? Gdiplus::Color(255, 255, 230, 90) : Gdiplus::Color(255, cr, cg, cb));
            gfx.FillRectangle(&ring, 0, 0, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, hh - kMirEdM, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, 0, kMirEdM, hh);
            gfx.FillRectangle(&ring, w - kMirEdM, 0, kMirEdM, hh);
        } else {
            // 目標框：邊框同樣畫在範圍外側 (和綠框一致，大小才會相同)，範圍內填半透明藍色
            Gdiplus::SolidBrush fill(Gdiplus::Color(85, cr, cg, cb));
            gfx.FillRectangle(&fill, kMirEdM, kMirEdM, std::max(1, w - 2 * kMirEdM), std::max(1, hh - 2 * kMirEdM));
            Gdiplus::SolidBrush ring(selected ? Gdiplus::Color(255, 255, 230, 90) : Gdiplus::Color(255, cr, cg, cb));
            gfx.FillRectangle(&ring, 0, 0, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, hh - kMirEdM, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, 0, kMirEdM, hh);
            gfx.FillRectangle(&ring, w - kMirEdM, 0, kMirEdM, hh);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    SIZE size;
    size.cx = w;
    size.cy = hh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(h, sdc, NULL, &size, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 目的框的大小 = 來源框的大小 x 放大比例
static void MirEdSyncDst() {
    if (!g_mirEdSrc || !g_mirEdDst) return;
    RECT s, d;
    MirEdSrcRegion(&s);
    GetWindowRect(g_mirEdDst, &d);
    int dw, dh;
    MirDestSize((int)(s.right - s.left), (int)(s.bottom - s.top), g_mirEdZoom100, &dw, &dh);
    dw += 2 * kMirEdM;   // 目標框的視窗比範圍大一圈
    dh += 2 * kMirEdM;
    if ((d.right - d.left) != dw || (d.bottom - d.top) != dh) SetWindowPos(g_mirEdDst, NULL, 0, 0, dw, dh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// 綠框與藍框 (視窗範圍) 彼此不可重疊：移動時從 old 往 want 走，碰到另一個框就停在最遠不重疊的位置 (先水平再垂直)。
// 開始編輯時兩框就已經重疊的話不限制 (讓使用者能把它們移開)
static bool MirEdRectHit(const RECT& a, const RECT& b) {
    RECT t;
    return IntersectRect(&t, &a, &b) != 0;
}

static RECT MirEdStopAtOther(const RECT& old, const RECT& want, const RECT& other) {
    if (MirEdRectHit(old, other) || !MirEdRectHit(want, other)) return want;
    const int w = (int)(want.right - want.left), h = (int)(want.bottom - want.top);
    RECT cur = old;
    for (int axis = 0; axis < 2; ++axis) {
        const int from = axis == 0 ? (int)cur.left : (int)cur.top;
        const int target = axis == 0 ? (int)want.left : (int)want.top;
        const int n = target - from;
        if (!n) continue;
        const int sg = n > 0 ? 1 : -1, a = std::abs(n);
        const RECT base = cur;
        auto at = [&](int t) {
            RECT r = base;
            if (axis == 0) { r.left = from + sg * t; r.right = r.left + w; }
            else { r.top = from + sg * t; r.bottom = r.top + h; }
            return r;
        };
        int lo = 0, hi = a;
        if (!MirEdRectHit(at(a), other)) lo = a;
        else {
            hi = a - 1;
            while (lo < hi) {
                int mid = (lo + hi + 1) / 2;
                if (!MirEdRectHit(at(mid), other)) lo = mid;
                else hi = mid - 1;
            }
        }
        cur = at(lo);
    }
    return cur;
}

// 來源框的視窗是 srcWin 時，目的框 (大小 = 來源 x 放大比例，左上角不動) 的視窗範圍
static RECT MirEdDstWinFor(const RECT& srcWin) {
    RECT d;
    GetWindowRect(g_mirEdDst, &d);
    int dw, dh;
    MirDestSize((int)(srcWin.right - srcWin.left) - 2 * kMirEdM, (int)(srcWin.bottom - srcWin.top) - 2 * kMirEdM, g_mirEdZoom100, &dw, &dh);
    d.right = d.left + dw + 2 * kMirEdM;
    d.bottom = d.top + dh + 2 * kMirEdM;
    return d;
}

static void MirEdRaise();
static void MirEdLabelUpdate(bool isSrc);
static void MirEdSelect(int which);
static void MirEdKey(WPARAM wp);

static LRESULT CALLBACK MirEdFrameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    bool isSrc = (hwnd == g_mirEdSrc);
    switch (msg) {
    case WM_NCCALCSIZE:
        return 0;   // 整個視窗都是客戶區 (WS_THICKFRAME 只是讓系統允許拖曳邊緣縮放)
    case WM_NCHITTEST: {
        if (!isSrc) return HTCAPTION;   // 目的框：整個框都可拖曳
        RECT wr;
        GetWindowRect(hwnd, &wr);
        int x = (int)(short)LOWORD(lp), y = (int)(short)HIWORD(lp);
        int e = MulDiv(7, OverlayDpi(), 96);
        bool l = x < wr.left + e, r = x >= wr.right - e, t = y < wr.top + e, b = y >= wr.bottom - e;
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (l) return HTLEFT;
        if (r) return HTRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return HTCAPTION;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCLBUTTONDOWN: {   // 點選框：之後可用方向鍵微調這個框
        MirEdSelect(isSrc ? 1 : 2);
        LRESULT r = DefWindowProcW(hwnd, msg, wp, lp);   // 拖曳 / 縮放的模式迴圈在這裡面 (結束時才會回來)
        if (g_mirEdBack) SetForegroundWindow(g_mirEdBack);   // 把前景與鍵盤焦點交還給背景視窗，方向鍵 / Esc 才收得到
        return r;
    }
    case WM_KEYDOWN:   // 框本身取得焦點時也要能用方向鍵 / Esc
        MirEdKey(wp);
        return 0;
    case WM_SETCURSOR: {   // 滑鼠在框上時顯示移動 / 縮放的指標
        LPCWSTR cur = MAKEINTRESOURCEW(32646);
        if (isSrc) {
            switch (LOWORD(lp)) {
            case HTLEFT:
            case HTRIGHT:
                cur = MAKEINTRESOURCEW(32644);
                break;
            case HTTOP:
            case HTBOTTOM:
                cur = MAKEINTRESOURCEW(32645);
                break;
            case HTTOPLEFT:
            case HTBOTTOMRIGHT:
                cur = MAKEINTRESOURCEW(32642);
                break;
            case HTTOPRIGHT:
            case HTBOTTOMLEFT:
                cur = MAKEINTRESOURCEW(32643);
                break;
            }
        }
        SetCursor(LoadCursorW(NULL, cur));
        return TRUE;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = isSrc ? 8 + 2 * kMirEdM : 8;
        mm->ptMinTrackSize.y = isSrc ? 8 + 2 * kMirEdM : 8;
        return 0;
    }
    case WM_MOVING:
        if (lp) {
            RECT* r = (RECT*)lp;
            if (isSrc) {   // 來源框不能拖出遊戲客戶區
                RECT c = g_mirEdClient;
                InflateRect(&c, kMirEdM, kMirEdM);   // 視窗比範圍大一圈
                int w = (int)(r->right - r->left), h = (int)(r->bottom - r->top);
                if (r->left < c.left) {
                    r->left = c.left;
                    r->right = r->left + w;
                }
                if (r->right > c.right) {
                    r->right = c.right;
                    r->left = r->right - w;
                }
                if (r->top < c.top) {
                    r->top = c.top;
                    r->bottom = r->top + h;
                }
                if (r->bottom > c.bottom) {
                    r->bottom = c.bottom;
                    r->top = r->bottom - h;
                }
            }
            HWND oh = isSrc ? g_mirEdDst : g_mirEdSrc;   // 碰到另一個框就停住
            RECT old, other;
            if (oh && GetWindowRect(hwnd, &old) && GetWindowRect(oh, &other)) *r = MirEdStopAtOther(old, *r, other);
            return TRUE;
        }
        break;
    case WM_SIZING:
        if (isSrc && lp) {
            RECT* r = (RECT*)lp;
            RECT c = g_mirEdClient;
            InflateRect(&c, kMirEdM, kMirEdM);
            const int mn = 8 + 2 * kMirEdM;
            if (r->left < c.left) r->left = c.left;
            if (r->top < c.top) r->top = c.top;
            if (r->right > c.right) r->right = c.right;
            if (r->bottom > c.bottom) r->bottom = c.bottom;
            if (r->right - r->left < mn) {
                if (wp == WMSZ_LEFT || wp == WMSZ_TOPLEFT || wp == WMSZ_BOTTOMLEFT) r->left = r->right - mn;
                else r->right = r->left + mn;
            }
            if (r->bottom - r->top < mn) {
                if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r->top = r->bottom - mn;
                else r->bottom = r->top + mn;
            }
            // 縮放後來源框與 (跟著變大 / 變小的) 目的框不可重疊：碰到就停在最遠不重疊的大小
            RECT old, dnow;
            if (g_mirEdDst && GetWindowRect(hwnd, &old) && GetWindowRect(g_mirEdDst, &dnow) && !MirEdRectHit(old, dnow)) {
                auto bad = [&](const RECT& sr) { return MirEdRectHit(sr, MirEdDstWinFor(sr)); };
                if (bad(*r)) {
                    auto lerp = [&](int t) {
                        RECT q;
                        q.left = old.left + (long)((long long)(r->left - old.left) * t / 32);
                        q.top = old.top + (long)((long long)(r->top - old.top) * t / 32);
                        q.right = old.right + (long)((long long)(r->right - old.right) * t / 32);
                        q.bottom = old.bottom + (long)((long long)(r->bottom - old.bottom) * t / 32);
                        return q;
                    };
                    int lo = 0, hi = 31;
                    while (lo < hi) {
                        int mid = (lo + hi + 1) / 2;
                        if (!bad(lerp(mid))) lo = mid;
                        else hi = mid - 1;
                    }
                    *r = lerp(lo);
                }
            }
            return TRUE;
        }
        break;
    case WM_EXITSIZEMOVE:
        MirEdRaise();   // 拖曳完成後，確保背景仍在最下層、橫幅在最上層
        break;
    case WM_WINDOWPOSCHANGED:
        MirEdPaint(hwnd, isSrc);
        MirEdLabelUpdate(isSrc);
        if (isSrc && g_mirEdPreview) MirEdBackHole();   // 預覽中：背景的洞跟著來源框移動 / 縮放
        if (isSrc) MirEdSyncDst();
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void MirEditFinish(bool save);

// 橫幅與背景也用「逐像素 Alpha 的分層視窗 (UpdateLayeredWindow)」，和綠 / 藍框一樣：
// 遠端桌面等環境不會顯示 SetLayeredWindowAttributes 或一般子控制項的視窗，所以橫幅的文字與按鈕都是自己畫、自己處理點擊
static int g_mirEdBarHot = 0, g_mirEdBarDown = 0;   // 橫幅按鈕狀態：0 = 無，1 = 儲存座標，2 = 取消

static bool MirEdBarBtnRect(HWND h, int idx, RECT* r) {   // 按鈕在橫幅內的位置 (視窗座標)：右側由上而下
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return false;
    int s = OverlayDpi();
    int w = (int)(wr.right - wr.left);
    int bw = MulDiv(96, s, 96), bh = MulDiv(26, s, 96), pad = MulDiv(14, s, 96), top = MulDiv(12, s, 96), gap = MulDiv(8, s, 96);
    r->left = w - pad - bw;
    r->right = r->left + bw;
    r->top = top + (idx - 1) * (bh + gap);
    r->bottom = r->top + (idx == 3 ? MulDiv(20, s, 96) : bh);   // 第 3 項是「預覽」核取方塊
    return true;
}

static int MirEdBarHit(HWND h, int x, int y) {   // 客戶區座標落在哪個按鈕 (0 = 都不是)
    for (int i = 1; i <= 3; ++i) {
        RECT r;
        if (MirEdBarBtnRect(h, i, &r) && x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return 0;
}

static void MirEdBarPaint(HWND h) {
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return;
    int w = (int)(wr.right - wr.left), hh = (int)(wr.bottom - wr.top);
    if (w < 1 || hh < 1) return;
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = dc ? CreateDib32(dc, w, hh, &bits) : NULL;
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        if (dc) DeleteDC(dc);
        ReleaseDC(NULL, sdc);
        return;
    }
    HGDIOBJ old = SelectObject(dc, dib);
    {
        Gdiplus::Bitmap target(w, hh, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(255, 32, 34, 46));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        Gdiplus::Pen border(Gdiplus::Color(255, 110, 116, 150), 1.0f);
        gfx.DrawRectangle(&border, 0, 0, w - 1, hh - 1);
        int s = OverlayDpi();
        int pad = MulDiv(14, s, 96), btnW = MulDiv(96, s, 96);
        Gdiplus::Font ftitle(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(10, s, 72), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fbody(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(9, s, 72), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::SolidBrush grey(Gdiplus::Color(255, 190, 195, 215));
        float textW = (float)std::max(40, w - btnW - pad * 3);
        {
            Gdiplus::StringFormat sf;
            sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            gfx.DrawString(g_mirEdTitle.c_str(), -1, &ftitle, Gdiplus::RectF((float)pad, (float)MulDiv(10, s, 96), textW, (float)MulDiv(22, s, 96)), &sf, &white);
        }
        {
            Gdiplus::StringFormat sf;
            gfx.DrawString(T(S_MIR_EDIT_HINT), -1, &fbody, Gdiplus::RectF((float)pad, (float)MulDiv(34, s, 96), textW, (float)(hh - MulDiv(40, s, 96))), &sf, &grey);
        }
        for (int i = 1; i <= 2; ++i) {   // 按鈕：一般 / 滑鼠移上 / 按下
            RECT r;
            if (!MirEdBarBtnRect(h, i, &r)) continue;
            bool hot = (g_mirEdBarHot == i), down = (g_mirEdBarDown == i && hot);
            Gdiplus::SolidBrush bb(down ? Gdiplus::Color(255, 55, 58, 80) : hot ? Gdiplus::Color(255, 96, 102, 138) : Gdiplus::Color(255, 70, 74, 96));
            Gdiplus::Pen bp(Gdiplus::Color(255, 140, 146, 176), 1.0f);
            gfx.FillRectangle(&bb, (int)r.left, (int)r.top, (int)(r.right - r.left), (int)(r.bottom - r.top));
            gfx.DrawRectangle(&bp, (int)r.left, (int)r.top, (int)(r.right - r.left) - 1, (int)(r.bottom - r.top) - 1);
            Gdiplus::StringFormat sfc;
            sfc.SetAlignment(Gdiplus::StringAlignmentCenter);
            sfc.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            gfx.DrawString(i == 1 ? T(S_MIR_EDIT_SAVE) : T(S_DLG_CANCEL), -1, &fbody,
                           Gdiplus::RectF((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top)), &sfc, &white);
        }
        {   // 預覽核取方塊
            RECT r;
            if (MirEdBarBtnRect(h, 3, &r)) {
                bool hot = (g_mirEdBarHot == 3);
                int bx = MulDiv(14, s, 96);
                int by = (int)r.top + (int)((r.bottom - r.top) - bx) / 2;
                Gdiplus::SolidBrush cb(Gdiplus::Color(255, 40, 43, 58));
                Gdiplus::Pen cp(hot ? Gdiplus::Color(255, 200, 206, 235) : Gdiplus::Color(255, 140, 146, 176), 1.0f);
                gfx.FillRectangle(&cb, (int)r.left, by, bx, bx);
                gfx.DrawRectangle(&cp, (int)r.left, by, bx - 1, bx - 1);
                if (g_mirEdPreview) {
                    Gdiplus::SolidBrush ck(Gdiplus::Color(255, 110, 200, 255));
                    gfx.FillRectangle(&ck, (int)r.left + 3, by + 3, bx - 6, bx - 6);
                }
                Gdiplus::StringFormat sfl;
                sfl.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                gfx.DrawString(T(S_MIR_EDIT_PREVIEW), -1, &fbody, Gdiplus::RectF((float)(r.left + bx + MulDiv(6, s, 96)), (float)r.top, (float)(r.right - r.left - bx), (float)(r.bottom - r.top)), &sfl, &white);
            }
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    SIZE size;
    size.cx = w;
    size.cy = hh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(h, sdc, NULL, &size, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 預覽：擷取綠框範圍的畫面 (分層視窗不會被擷取)，依這一組的縮放演算法繪製到藍框內，維持藍框的邊框
static void MirEdPreviewRender() {
    if (!g_mirEdSrc || !g_mirEdDst) return;
    RECT s, d;
    if (!MirEdSrcRegion(&s) || !MirEdDstRegion(&d)) return;
    int sw = (int)(s.right - s.left), sh = (int)(s.bottom - s.top), dw = (int)(d.right - d.left), dh = (int)(d.bottom - d.top);
    if (sw < 1 || sh < 1 || dw < 1 || dh < 1) return;
    int ww = dw + 2 * kMirEdM, wh = dh + 2 * kMirEdM;   // 視窗 = 鏡像範圍 + 外圈邊框
    HDC sdc = GetDC(NULL);
    HDC cdc = CreateCompatibleDC(sdc);
    HDC ddc = CreateCompatibleDC(sdc);
    void* cbits = NULL;
    void* dbits = NULL;
    HBITMAP cdib = cdc ? CreateDib32(cdc, sw, sh, &cbits) : NULL;
    HBITMAP ddib = ddc ? CreateDib32(ddc, ww, wh, &dbits) : NULL;
    if (cdib && cbits && ddib && dbits) {
        HGDIOBJ co = SelectObject(cdc, cdib);
        HGDIOBJ dold = SelectObject(ddc, ddib);
        BitBlt(cdc, 0, 0, sw, sh, sdc, (int)s.left, (int)s.top, SRCCOPY);
        {
            Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)dbits);
            Gdiplus::Graphics gfx(&target);
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            {
                Gdiplus::Bitmap cap(sw, sh, sw * 4, PixelFormat32bppRGB, (BYTE*)cbits);
                gfx.SetInterpolationMode(g_mirEdCfg.smooth ? Gdiplus::InterpolationModeHighQualityBicubic : Gdiplus::InterpolationModeNearestNeighbor);
                gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                Gdiplus::ImageAttributes ia;
                ia.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
                gfx.DrawImage(&cap, Gdiplus::Rect(kMirEdM, kMirEdM, dw, dh), 0, 0, sw, sh, Gdiplus::UnitPixel, &ia);
            }
            bool selected = (g_mirEdSel == 2);
            Gdiplus::SolidBrush ring(selected ? Gdiplus::Color(255, 255, 230, 90) : Gdiplus::Color(255, 70, 130, 255));
            gfx.FillRectangle(&ring, 0, 0, ww, kMirEdM);
            gfx.FillRectangle(&ring, 0, wh - kMirEdM, ww, kMirEdM);
            gfx.FillRectangle(&ring, 0, 0, kMirEdM, wh);
            gfx.FillRectangle(&ring, ww - kMirEdM, 0, kMirEdM, wh);
            gfx.Flush(Gdiplus::FlushIntentionSync);
        }
        SIZE size;
        size.cx = ww;
        size.cy = wh;
        POINT src;
        src.x = 0;
        src.y = 0;
        BLENDFUNCTION bf;
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = (BYTE)(std::max(5, std::min(100, g_mirEdCfg.opacity)) * 255 / 100);
        bf.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(g_mirEdDst, sdc, NULL, &size, ddc, &src, 0, &bf, ULW_ALPHA);
        SelectObject(cdc, co);
        SelectObject(ddc, dold);
    }
    if (cdib) DeleteObject(cdib);
    if (ddib) DeleteObject(ddib);
    if (cdc) DeleteDC(cdc);
    if (ddc) DeleteDC(ddc);
    ReleaseDC(NULL, sdc);
}

static void MirEdPreviewApply() {   // 預覽開關：開啟時用計時器持續更新藍框內容
    if (!g_mirEdBar) return;
    MirEdBackHole();
    MirEdPaint(g_mirEdSrc, true);   // 預覽中綠框不填滿，沒預覽時填滿
    if (g_mirEdPreview) {
        SetTimer(g_mirEdBar, TIMER_MIREDIT_PREVIEW, 33, NULL);
        MirEdPreviewRender();
    } else {
        KillTimer(g_mirEdBar, TIMER_MIREDIT_PREVIEW);
        MirEdPaint(g_mirEdDst, false);
    }
    MirEdBarPaint(g_mirEdBar);
}

// 兩個框的位置 / 大小和開始編輯時不同嗎
static bool MirEdChanged() {
    RECT s, d;
    if (!MirEdSrcRegion(&s) || !MirEdDstRegion(&d)) return false;
    return !EqualRect(&s, &g_mirEdInitSrc) || !EqualRect(&d, &g_mirEdInitDst);
}

static LRESULT CALLBACK MirEdBarProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST: {   // 按鈕以外的地方可以拖曳橫幅移開
        RECT wr;
        GetWindowRect(hwnd, &wr);
        int x = (int)(short)LOWORD(lp) - (int)wr.left, y = (int)(short)HIWORD(lp) - (int)wr.top;
        return MirEdBarHit(hwnd, x, y) ? HTCLIENT : HTCAPTION;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_KEYDOWN:
        MirEdKey(wp);
        return 0;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(LOWORD(lp) == HTCLIENT ? 32649 : 32646)));   // 按鈕：手；其他：可拖曳 (移動)
        return TRUE;
    case WM_MOUSEMOVE: {
        int hot = MirEdBarHit(hwnd, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (hot != g_mirEdBarHot) {
            g_mirEdBarHot = hot;
            MirEdBarPaint(hwnd);
        }
        TRACKMOUSEEVENT te;
        ZeroMemory(&te, sizeof(te));
        te.cbSize = sizeof(te);
        te.dwFlags = TME_LEAVE;
        te.hwndTrack = hwnd;
        TrackMouseEvent(&te);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_mirEdBarHot && !g_mirEdBarDown) {
            g_mirEdBarHot = 0;
            MirEdBarPaint(hwnd);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        int b = MirEdBarHit(hwnd, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (b) {
            g_mirEdBarDown = b;
            g_mirEdBarHot = b;
            SetCapture(hwnd);
            MirEdBarPaint(hwnd);
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_mirEdBarDown) {
            int b = g_mirEdBarDown;
            int over = MirEdBarHit(hwnd, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
            g_mirEdBarDown = 0;
            g_mirEdBarHot = over;
            ReleaseCapture();
            MirEdBarPaint(hwnd);
            if (over == b) {
                if (b == 3) {   // 預覽核取方塊
                    g_mirEdPreview = !g_mirEdPreview;
                    MirEdPreviewApply();
                } else {
                    PostMessageW(hwnd, WM_MIR_EDITEND, b == 1 ? 1 : 0, 0);
                }
            }
        }
        return 0;
    case WM_TIMER:
        if (wp == TIMER_MIREDIT_PREVIEW && g_mirEdPreview) MirEdPreviewRender();
        return 0;
    case WM_MIR_EDITEND:
        if (wp == 0 && MirEdChanged()) {   // 取消 / Esc：有變動時先確認是否放棄
            int r = MessageBoxW(hwnd, T(S_DYEED_CONFIRM), g_mirEdTitle.c_str(), MB_YESNO | MB_ICONQUESTION | MB_TOPMOST);
            if (g_mirEdBack) SetForegroundWindow(g_mirEdBack);   // 前景與鍵盤焦點交還給背景視窗
            if (r != IDYES) return 0;
        }
        MirEditFinish(wp != 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 全螢幕 (含多螢幕) 的淺色半透明背景：蓋住後面的項目，避免編輯時點到
static void MirEdBackPaint() {
    if (!g_mirEdBack) return;
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw < 1 || vh < 1) return;
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = dc ? CreateDib32(dc, vw, vh, &bits) : NULL;
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        if (dc) DeleteDC(dc);
        ReleaseDC(NULL, sdc);
        return;
    }
    HGDIOBJ old = SelectObject(dc, dib);
    const unsigned px = (120u << 24) | (5u << 16) | (7u << 8) | 11u;   // 深色 (10, 14, 24)，Alpha 120 (預乘後的值)
    unsigned* p = (unsigned*)bits;
    std::fill(p, p + (size_t)vw * (size_t)vh, px);
    POINT pos;
    pos.x = vx;
    pos.y = vy;
    SIZE size;
    size.cx = vw;
    size.cy = vh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(g_mirEdBack, sdc, &pos, &size, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 綠 / 藍框的文字標籤：框太小時文字會被截斷、還會擋住要選的區域，所以另用一個小視窗貼在框的下方 (放不下改放上方)，並限制在螢幕內
static void MirEdLabelUpdate(bool isSrc) {
    HWND lbl = isSrc ? g_mirEdLblSrc : g_mirEdLblDst;
    HWND fr = isSrc ? g_mirEdSrc : g_mirEdDst;
    RECT wr;
    if (!lbl || !fr || !GetWindowRect(fr, &wr)) return;
    RECT rg = wr;
    InflateRect(&rg, -kMirEdM, -kMirEdM);   // 兩種框的視窗都比實際範圍大一圈：標籤顯示實際範圍的座標與大小
    int fw = (int)(rg.right - rg.left), fh = (int)(rg.bottom - rg.top);
    std::wstring name = T(isSrc ? S_MIR_FRAME_SRC : S_MIR_FRAME_DST);
    wchar_t num[96];
    // 來源框是遊戲客戶區座標，目標框是螢幕絕對座標
    wsprintfW(num, L"%d, %d)  %d x %d", isSrc ? (int)(rg.left - g_mirEdClient.left) : (int)rg.left, isSrc ? (int)(rg.top - g_mirEdClient.top) : (int)rg.top, fw, fh);
    int s = OverlayDpi();
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    int w = 0, h = 0;
    HBITMAP dib = NULL;
    HGDIOBJ old = NULL;
    {
        // 名稱 (可能是中日韓文字) 與數字分開量測 / 繪製：數字固定用拉丁字型，逗號才會是標準的半型逗號
        Gdiplus::REAL px = (Gdiplus::REAL)MulDiv(12, s, 96);
        Gdiplus::FontFamily latin(L"Segoe UI");
        const Gdiplus::FontFamily* lf = latin.IsAvailable() ? &latin : Gdiplus::FontFamily::GenericSansSerif();
        Gdiplus::Font fname(Gdiplus::FontFamily::GenericSansSerif(), px, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fnum(lf, px, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        const Gdiplus::StringFormat* tf = Gdiplus::StringFormat::GenericTypographic();
        Gdiplus::RectF b1, b2;
        {
            Gdiplus::Graphics mg(sdc);
            mg.MeasureString(name.c_str(), -1, &fname, Gdiplus::PointF(0.0f, 0.0f), tf, &b1);
            mg.MeasureString(num, -1, &fnum, Gdiplus::PointF(0.0f, 0.0f), tf, &b2);
        }
        int padX = MulDiv(8, s, 96), padY = MulDiv(3, s, 96), gapX = MulDiv(8, s, 96);
        int w1 = (int)ceil(b1.Width), w2 = (int)ceil(b2.Width);
        w = padX * 2 + w1 + gapX + w2;
        h = (int)ceil(std::max(b1.Height, b2.Height)) + padY * 2;
        dib = (dc && w > 0 && h > 0) ? CreateDib32(dc, w, h, &bits) : NULL;
        if (dib && bits) {
            old = SelectObject(dc, dib);
            Gdiplus::Bitmap target(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Gdiplus::Graphics gfx(&target);
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            gfx.Clear(Gdiplus::Color(235, 20, 22, 32));
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
            Gdiplus::Pen pen(isSrc ? Gdiplus::Color(255, 60, 200, 90) : Gdiplus::Color(255, 70, 130, 255), 1.0f);
            gfx.DrawRectangle(&pen, 0, 0, w - 1, h - 1);
            Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
            gfx.DrawString(name.c_str(), -1, &fname, Gdiplus::PointF((float)padX, (float)padY), tf, &white);
            gfx.DrawString(num, -1, &fnum, Gdiplus::PointF((float)(padX + w1 + gapX), (float)padY), tf, &white);
            gfx.Flush(Gdiplus::FlushIntentionSync);
        }
    }
    if (dib && bits) {
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        RECT mr;
        if (GetMonitorInfoW(MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcMonitor;
        else mr = g_mirEdClient;
        int gap = MulDiv(2, s, 96);
        POINT pos;
        pos.x = (int)std::max((long)mr.left, std::min((long)wr.left, (long)mr.right - w));   // 水平：靠框的左緣，限制在螢幕內
        pos.y = (int)wr.bottom + gap;                                                         // 垂直：優先放在框下方
        if (pos.y + h > mr.bottom) {
            pos.y = (int)wr.top - h - gap;                                                    // 下方放不下：放在框上方
            if (pos.y < mr.top) pos.y = (int)wr.top + gap;                                    // 上下都放不下 (框佔滿螢幕)：放在框內上緣
        }
        SIZE size;
        size.cx = w;
        size.cy = h;
        POINT src;
        src.x = 0;
        src.y = 0;
        BLENDFUNCTION bf;
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = 255;
        bf.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(lbl, sdc, &pos, &size, dc, &src, 0, &bf, ULW_ALPHA);
    }
    if (old) SelectObject(dc, old);
    if (dib) DeleteObject(dib);
    if (dc) DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 由下而上排列：背景 -> 來源框 -> 目的框 -> 標籤 -> 橫幅 (點擊背景或鏡像視窗顯示時 Z 順序可能被打亂，所以需要重排)
static void MirEdRaise() {
    const UINT zf = SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW;
    HWND z[6] = { g_mirEdBack, g_mirEdSrc, g_mirEdDst, g_mirEdLblSrc, g_mirEdLblDst, g_mirEdBar };
    for (int i = 0; i < 6; ++i) {
        if (z[i]) SetWindowPos(z[i], HWND_TOPMOST, 0, 0, 0, 0, zf);
    }
}

static void MirEdSelect(int which) {
    if (g_mirEdSel == which) return;
    g_mirEdSel = which;
    MirEdPaint(g_mirEdSrc, true);
    MirEdPaint(g_mirEdDst, false);
}

// 方向鍵微調選取的框 (Shift = 10 像素)；來源框限制在遊戲客戶區內
static void MirEdNudge(int dx, int dy) {
    if (g_mirEdSel != 1 && g_mirEdSel != 2) return;   // 沒有選取的框
    HWND h = (g_mirEdSel == 2) ? g_mirEdDst : g_mirEdSrc;
    RECT r;
    if (!h || !GetWindowRect(h, &r)) return;
    int w = (int)(r.right - r.left), hh = (int)(r.bottom - r.top);
    int x = (int)r.left + dx, y = (int)r.top + dy;
    if (h == g_mirEdSrc) {
        RECT c = g_mirEdClient;
        InflateRect(&c, kMirEdM, kMirEdM);
        x = std::max((int)c.left, std::min(x, (int)c.right - w));
        y = std::max((int)c.top, std::min(y, (int)c.bottom - hh));
    }
    HWND oh = (h == g_mirEdSrc) ? g_mirEdDst : g_mirEdSrc;   // 碰到另一個框就停住
    RECT other;
    if (oh && GetWindowRect(oh, &other)) {
        RECT want = { x, y, x + w, y + hh };
        want = MirEdStopAtOther(r, want, other);
        x = (int)want.left;
        y = (int)want.top;
    }
    SetWindowPos(h, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void MirEdKey(WPARAM wp) {
    int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
    if (wp == VK_ESCAPE && g_mirEdBar) PostMessageW(g_mirEdBar, WM_MIR_EDITEND, 0, 0);
    else if (wp == VK_LEFT) MirEdNudge(-step, 0);
    else if (wp == VK_RIGHT) MirEdNudge(step, 0);
    else if (wp == VK_UP) MirEdNudge(0, -step);
    else if (wp == VK_DOWN) MirEdNudge(0, step);
}

static LRESULT CALLBACK MirEdBackProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ACTIVATE:   // 背景被啟動時 (會成為前景視窗，遊戲就不再是前景，不會收到點擊)，把其他編輯視窗重新排到它上面
        if (LOWORD(wp) != WA_INACTIVE) MirEdRaise();
        return 0;
    case WM_KEYDOWN:   // Esc：取消編輯；方向鍵：微調選取的框
        MirEdKey(wp);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        MirEdSelect(0);   // 沒有點到框 (點到背景的空白處)：取消選取
        MirEdRaise();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void MirEdDestroyWindows() {
    g_mirEdPreview = false;
    HWND a = g_mirEdSrc, b = g_mirEdDst, c = g_mirEdBar, d = g_mirEdBack, e = g_mirEdLblSrc, f = g_mirEdLblDst;
    g_mirEdLblSrc = NULL;
    g_mirEdLblDst = NULL;
    g_mirEdSrc = NULL;
    g_mirEdDst = NULL;
    g_mirEdBar = NULL;
    g_mirEdBack = NULL;
    if (a) DestroyWindow(a);
    if (b) DestroyWindow(b);
    if (c) DestroyWindow(c);
    if (d) DestroyWindow(d);
    if (e) DestroyWindow(e);
    if (f) DestroyWindow(f);
    if (g_mirEdFont) {
        DeleteObject(g_mirEdFont);
        g_mirEdFont = NULL;
    }
    if (g_mirEdFontB) {
        DeleteObject(g_mirEdFontB);
        g_mirEdFontB = NULL;
    }
}

// 開始編輯 (回傳 false = 無法進入，已提示)。cfg = 設定視窗中目前的值，group = 組別編號
static bool MirEditBegin(const MirCfg& cfg, int group) {
    if (g_mirEditing) return false;
    HWND gh = MirGameWindow();
    POINT org;
    org.x = 0;
    org.y = 0;
    int cw = 0, ch = 0;
    if (!gh || IsIconic(gh) || !MirClient(gh, &org, &cw, &ch)) {
        Notify(T(S_NO_GAME));
        return false;
    }
    if (MirIsExclusive(gh)) {
        Notify(T(S_MIR_EXCL_STATUS));
        return false;
    }
    if (!ImgEnsureGdip()) return false;
    if (!g_mirEdClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MirEdFrameProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerMirrorFrame";
        RegisterClassExW(&wc);
        wc.lpfnWndProc = MirEdBarProc;
        wc.lpszClassName = L"MabinogiClientManagerMirrorBar";
        wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
        RegisterClassExW(&wc);
        wc.lpfnWndProc = MirEdBackProc;   // 全螢幕背景
        wc.lpszClassName = L"MabinogiClientManagerMirrorBack";
        RegisterClassExW(&wc);
        wc.lpfnWndProc = DefWindowProcW;   // 文字標籤
        wc.lpszClassName = L"MabinogiClientManagerMirrorLabel";
        RegisterClassExW(&wc);
        g_mirEdClassReg = true;
    }
    g_mirEdCfg = cfg;
    g_mirEdZoom100 = cfg.zoom100;
    g_mirEdResultGroup = -1;
    g_mirEdClient.left = org.x;
    g_mirEdClient.top = org.y;
    g_mirEdClient.right = org.x + cw;
    g_mirEdClient.bottom = org.y + ch;
    // 來源框：目前的來源範圍 (依比例模式換算成目前客戶區大小)，超出客戶區的部分裁掉；沒有重疊就放在左上角
    RECT ideal = MirIdealSrc(cfg, cw, ch), cl, vis;
    cl.left = 0;
    cl.top = 0;
    cl.right = cw;
    cl.bottom = ch;
    if (!IntersectRect(&vis, &ideal, &cl)) {
        vis.left = 0;
        vis.top = 0;
        vis.right = std::min(100, cw);
        vis.bottom = std::min(100, ch);
    }
    int sw = std::max(8, (int)(vis.right - vis.left)), sh = std::max(8, (int)(vis.bottom - vis.top));
    int dw, dh;
    MirDestSize(sw, sh, cfg.zoom100, &dw, &dh);
    int dx = cfg.dx, dy = cfg.dy;
    POINT dp;
    dp.x = dx;
    dp.y = dy;
    if (!MonitorFromPoint(dp, MONITOR_DEFAULTTONULL)) {   // 目的位置不在任何螢幕上：放在遊戲畫面的左上角附近
        dx = org.x + 20;
        dy = org.y + 20;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    // 全螢幕 (含多螢幕) 的淺色半透明背景：蓋住後面的項目，避免編輯時點到
    g_mirEdBack = CreateWindowExW(ex & ~(DWORD)WS_EX_NOACTIVATE, L"MabinogiClientManagerMirrorBack", L"", WS_POPUP, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                                  GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN), NULL, NULL, g_hInst, NULL);
    g_mirEdSrc = CreateWindowExW(ex, L"MabinogiClientManagerMirrorFrame", L"", WS_POPUP | WS_THICKFRAME, (int)(org.x + vis.left) - kMirEdM, (int)(org.y + vis.top) - kMirEdM, sw + 2 * kMirEdM, sh + 2 * kMirEdM, NULL, NULL, g_hInst, NULL);
    g_mirEdDst = CreateWindowExW(ex, L"MabinogiClientManagerMirrorFrame", L"", WS_POPUP, dx - kMirEdM, dy - kMirEdM, dw + 2 * kMirEdM, dh + 2 * kMirEdM, NULL, NULL, g_hInst, NULL);
    g_mirEdLblSrc = CreateWindowExW(ex | WS_EX_TRANSPARENT, L"MabinogiClientManagerMirrorLabel", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);   // 滑鼠穿透，不擋操作
    g_mirEdLblDst = CreateWindowExW(ex | WS_EX_TRANSPARENT, L"MabinogiClientManagerMirrorLabel", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!g_mirEdBack || !g_mirEdSrc || !g_mirEdDst || !g_mirEdLblSrc || !g_mirEdLblDst) {
        MirEdDestroyWindows();
        return false;
    }
    MagSetAffinity(g_mirEdBack);
    MagSetAffinity(g_mirEdSrc);
    MagSetAffinity(g_mirEdDst);
    MagSetAffinity(g_mirEdLblSrc);
    MagSetAffinity(g_mirEdLblDst);
    // 橫幅：遊戲所在螢幕的上方中央
    int s = OverlayDpi();
    int bw = MulDiv(680, s, 96), bh = MulDiv(114, s, 96);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT mr;
    if (GetMonitorInfoW(MonitorFromPoint(org, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcWork;
    else mr = g_mirEdClient;
    int bx = mr.left + ((mr.right - mr.left) - bw) / 2, by = mr.top + MulDiv(12, s, 96);
    g_mirEdBar = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MabinogiClientManagerMirrorBar", L"", WS_POPUP, bx, by, bw, bh, NULL, NULL, g_hInst, NULL);
    if (!g_mirEdBar) {
        MirEdDestroyWindows();
        return false;
    }
    MagSetAffinity(g_mirEdBar);
    g_mirEdBarHot = 0;
    g_mirEdBarDown = 0;
    g_mirEdPreview = false;
    g_mirEdSel = 0;   // 一開始不選取任何框 (綠框維持綠色)；點選框之後才會變黃色並可用方向鍵微調
    std::wstring nm = cfg.name;
    if (nm.empty()) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUPN), group + 1);
        nm = b;
    }
    wchar_t tb[160];
    wsprintfW(tb, T(S_MIR_EDIT_TITLE), nm.c_str());
    g_mirEdTitle = tb;
    g_mirEditing = true;
    g_mirEditGroup = group;
    MirSync();   // 編輯期間：其他組別顯示預覽，這一組由編輯框取代
    MirEdBackPaint();
    MirEdSrcRegion(&g_mirEdInitSrc);
    MirEdDstRegion(&g_mirEdInitDst);
    MirEdPaint(g_mirEdSrc, true);
    MirEdPaint(g_mirEdDst, false);
    MirEdLabelUpdate(true);
    MirEdLabelUpdate(false);
    MirEdBarPaint(g_mirEdBar);
    MirEdRaise();   // 背景 -> 來源框 -> 目的框 -> 橫幅 (鏡像視窗顯示時也會置頂，所以最後才排)
    SetForegroundWindow(g_mirEdBack);   // 背景成為前景視窗：遊戲只有在前景時才處理滑鼠，所以編輯期間點擊不會穿到遊戲
    return true;
}

// 結束編輯 (save = true：記錄座標)，並通知設定視窗
static void MirEditFinish(bool save) {
    if (!g_mirEditing) return;
    bool saved = false;
    if (save && g_mirEdSrc && g_mirEdDst) {
        RECT s, d;
        MirEdSrcRegion(&s);
        MirEdDstRegion(&d);
        int cw = (int)(g_mirEdClient.right - g_mirEdClient.left), ch = (int)(g_mirEdClient.bottom - g_mirEdClient.top);
        int x = std::max(0, std::min(cw - 1, (int)(s.left - g_mirEdClient.left)));
        int y = std::max(0, std::min(ch - 1, (int)(s.top - g_mirEdClient.top)));
        g_mirEdResult = g_mirEdCfg;
        g_mirEdResult.sx = x;
        g_mirEdResult.sy = y;
        g_mirEdResult.sw = std::max(1, std::min((int)(s.right - s.left), cw - x));
        g_mirEdResult.sh = std::max(1, std::min((int)(s.bottom - s.top), ch - y));
        g_mirEdResult.refW = cw;
        g_mirEdResult.refH = ch;
        g_mirEdResult.dx = (int)d.left;
        g_mirEdResult.dy = (int)d.top;
        g_mirEdResultGroup = g_mirEditGroup;
        saved = true;
    }
    MirEdDestroyWindows();
    g_mirEditing = false;
    g_mirEditGroup = -1;
    MirSync();
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_MIREDIT, saved ? 1 : 0, 0);
}

static void MirShutdown() {
    if (g_mirEditing) MirEditFinish(false);
    MirDestroyAll();
}

