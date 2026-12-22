// ClientManager 模組：染色小幫手：常數、顏色、找色盤
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  染色小幫手：在遊戲的染色視窗中，找出色盤上「取樣點剛好落在目標顏色」的游標位置。
//
//  流程 (按 Home 或視窗上的「開始」)：
//   1. 擷取遊戲客戶區，找 256x256 的 1 px 黑框 (色盤，內部 254x254)。
//   2. 游標移到色盤外，等畫面穩定後擷取「乾淨的色盤」(沒有取樣標記)。
//   3. 游標移到色盤中心再擷取：遊戲會在 5 (或 1) 個取樣點畫出「3x3 放大預覽框」(24x24，
//      白框 + 黑框 + 3x3 格，中心格外圍再加一圈白框)，框的左上角 +(-6, +29) 就是取樣點。
//      每個取樣點都用「預覽框 3x3 格的顏色 = 乾淨色盤上該點的 3x3 鄰域」驗證。
//      偏移 = 取樣點 - 游標 (各點都獨立量測，不假設其中一點就是游標)。
//   4. 對色盤上每個游標位置，由各偏移取出取樣色與目標色比對，依符合數排序。
//   5. 把游標移到結果位置；移動後再讀一次預覽框的實際取樣色來驗證。
//  座標一律以遊戲客戶區為基準，只在擷取與移動游標時換算成螢幕座標。
// ---------------------------------------------------------------------------
enum { DYE_MODE_NORMAL = 0, DYE_MODE_NEAR = 1, DYE_MODE_AUTO = 2 };
static const int kDyeWheel = 254;       // 色盤內部大小 (外框 256)
static const int kDyeBox = 24;          // 取樣預覽框大小
static const int kDyeMaxHits = 100;       // 搜尋結果只保留最符合的筆數
static const int kDyeAuto = -32768;     // 視窗位置：自動 (遊戲所在螢幕的正中間)
static const double kDyeNearFixedRGB = 20.0;   // 「最多接近色」使用的固定距離 (歐式距離；其他公式由它換算)
static const int kDyeSlots = 10;        // 歷史色的數量
static const int kDyeFavN = 11;         // 常用色的數量

struct DyeCfg {
    int mode;            // 0 一般 / 1 近似 / 2 自動挑選
    int count;           // 取樣點數：1 (單一選色) 或 5 (五色選色)
    int target;          // 目標顏色 0xRRGGBB
    int fav[kDyeFavN];   // 常用色
    int hist[kDyeSlots]; // 歷史色 (最新的在前面)
    int histN;           // 歷史色的數量
    int nearMode;        // 近似模式：0 最近似結果 / 1 最多接近色 / 2 自訂接近色
    int nearDist;        // 自訂接近色的距離 (以歐式距離表示，1 ~ 100)；Redmean = 距離 x √3，Lab ΔE = 距離 / 4.5
    int nearNeed;        // 自訂接近色：至少要有幾個取樣點接近 (2..4，單一選色時不適用)
    int autoPart;        // 自動挑選換色盤時點的部位：0..5 = A..F
    int autoNeed;        // 自動挑選至少要有幾個取樣點符合 (2..4)
    int autoClick;       // 符合後自動點擊色盤
    int autoMaxTry;      // 自動挑選最多重試幾次 (0 = 無限)
    int moveMode;        // 游標移動：0 = SetCursorPos，1 = SendInput
    int nearAlgo;        // 近似模式的色差算法：0 = RGB 歐氏距離，1 = redmean，2 = Lab ΔE (CIEDE2000)
        int partX0, partX1, partY0, partDY;   // 部位按鈕中心 (相對色盤內部左上角)
    int selX, selY;      // 「選擇顏色」按鈕中心 (相對色盤內部左上角)
    int winX, winY;      // 視窗位置 (kDyeAuto = 自動置中)
};
static DyeCfg g_dye;
static int DyeMoveGet() { return g_dye.moveMode; }
static void DyeMoveSet(int v) { g_dye.moveMode = v; }
static void DyeGeoGet(int v[6]) {
    v[0] = g_dye.partX0; v[1] = g_dye.partX1; v[2] = g_dye.partY0; v[3] = g_dye.partDY; v[4] = g_dye.selX; v[5] = g_dye.selY;
}
static void DyeGeoSet(int i, int val) {
    int* p[6] = { &g_dye.partX0, &g_dye.partX1, &g_dye.partY0, &g_dye.partDY, &g_dye.selX, &g_dye.selY };
    *p[i] = val;
}
static const int kDyeFavDef[kDyeFavN] = { 0xFFFFFF, 0x000000, 0x808080, 0xFF0000, 0xFF8000, 0xFFFF00, 0x00FF00, 0x00A2E8, 0x0000FF, 0x4B0082, 0x8F00FF };

struct DyeImg {
    int w, h;
    std::vector<unsigned> px;
    DyeImg() : w(0), h(0) {}
    unsigned at(int x, int y) const { return px[(size_t)y * w + x] & 0xFFFFFFu; }
};

struct DyeOff { int dx, dy; };
struct DyeHit { short x, y; unsigned char accord; int score; };

struct DyeState {
    bool valid;
    int wx, wy;                  // 色盤內部左上角 (客戶區座標)
    DyeImg base;                 // 乾淨色盤 254x254
    std::vector<DyeOff> offs;    // 各取樣點相對游標的偏移 (順序同遊戲下方的 1~5)
    std::vector<DyeHit> hits;
    int idx;
    unsigned cur[5];             // 目前位置各取樣點的顏色
    int curN;
    DyeState() : valid(false), wx(0), wy(0), idx(0), curN(0) { for (int i = 0; i < 5; ++i) cur[i] = 0; }
};
static DyeState g_dyeSt;

static HWND g_dyeWnd = NULL;
static HHOOK g_dyeHook = NULL;
static HFONT g_dyeFont = NULL, g_dyeFontS = NULL;
static HWND g_dyeEdit = NULL, g_dyeEdit2 = NULL;
static int g_dyeDpi = 96;
static bool g_dyeSetEdit = false;
static HANDLE g_dyeThread = NULL;
static std::atomic<bool> g_dyeBusy(false);
static std::atomic<bool> g_dyeCancel(false);
static int g_dyeCmd = 0;                 // 1 = 開始 / 2 = 下一個 / 3 = 上一個
static std::mutex g_dyeMx;
struct DyeMsg { int id, a, b, c, d; };   // 字串編號 + 數字參數：顯示時才依目前語言組成文字
static std::vector<DyeMsg> g_dyeStatus;
static bool g_dyeKeyDown[256];
static std::wstring g_dyeMonitor;        // 小幫手視窗所在螢幕的裝置名稱 (空白 = 主螢幕)
static bool g_dyePlaced = false;         // 這次動作是否把游標放到了結果的位置
static bool g_dyeClicked = false;        // 這次動作是否已經自動點擊 (顏色已選好)
static HWND g_dyeTipWnd = NULL;          // 色塊的提示視窗
static int g_dyeTipId = 0;               // 目前滑鼠停在哪個按鈕上
static wchar_t g_dyeTipText[400];
static bool g_dyeTrack = false;          // 是否正在追蹤滑鼠離開
static WNDPROC g_dyeEditProc = NULL;     // 輸入框原本的視窗程序 (子類別化)
static int g_dyeFavOld[kDyeFavN];       // 右鍵存入常用色前的舊顏色 (只放在記憶體，用來還原誤存)
static bool g_dyeFavOldValid[kDyeFavN];
static int g_dyeStatH = 0;               // 狀態區高度 (像素)
static const UINT WM_DYE_STATUS = WM_APP + 71;
static const UINT WM_DYE_KEY = WM_APP + 72;

// ---- 設定 ----
static std::wstring DyeTrim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t')) --b;
    return s.substr(a, b - a);
}

// 以逗號分隔的 6 位 16 進位顏色清單；回傳解析出的數量
static int DyeParseList(const std::wstring& s, int* out, int maxN) {
    int n = 0;
    size_t i = 0;
    while (n < maxN && i <= s.size()) {
        size_t j = s.find(L',', i);
        if (j == std::wstring::npos) j = s.size();
        std::wstring tok = DyeTrim(s.substr(i, j - i));
        unsigned v;
        if (!tok.empty() && ParseHex6(tok.c_str(), &v)) out[n++] = (int)(v & 0xFFFFFF);
        if (j >= s.size()) break;
        i = j + 1;
    }
    return n;
}

static std::wstring DyeJoinList(const int* a, int n) {
    std::wstring r;
    for (int i = 0; i < n; ++i) {
        if (i) r += L",";
        r += Hex6((unsigned)a[i]);
    }
    return r;
}

static void DyeLoadSettings() {
    ZeroMemory(g_dyeKeyDown, sizeof(g_dyeKeyDown));
    ZeroMemory(g_dyeKeyEat, sizeof(g_dyeKeyEat));
    g_dye.mode = IniInt(L"DyeMode", 0, 0, 2);
    g_dye.count = IniInt(L"DyeCount", 5, 1, 5) == 1 ? 1 : 5;
    g_dye.target = (int)IniColor(L"DyeTarget", 0xFFFFFFu);
    int fav[kDyeFavN];
    int nf = DyeParseList(IniStrS(L"Settings", L"DyeFavorite", 400), fav, kDyeFavN);
    for (int i = 0; i < kDyeFavN; ++i) g_dye.fav[i] = i < nf ? fav[i] : kDyeFavDef[i];
    g_dye.histN = DyeParseList(IniStrS(L"Settings", L"DyeHistory", 400), g_dye.hist, kDyeSlots);
    for (int i = g_dye.histN; i < kDyeSlots; ++i) g_dye.hist[i] = -1;
    g_dye.nearMode = IniInt(L"DyeNearMode", 0, 0, 2);
    g_dye.nearDist = IniInt(L"DyeNearDist", 20, 1, 100);
    g_dye.nearNeed = IniInt(L"DyeNearNeed", 2, 2, 4);
    if (g_dye.count == 1) {   // 單一選色：沒有自動挑選，近似模式也沒有「最多接近色」
        if (g_dye.mode == DYE_MODE_AUTO) g_dye.mode = DYE_MODE_NORMAL;
        if (g_dye.nearMode == 1) g_dye.nearMode = 0;
    }
    g_dye.autoPart = IniInt(L"DyeAutoPart", 0, 0, 5);
    g_dye.autoNeed = IniInt(L"DyeAutoNeed", 2, 2, 4);
    g_dye.autoClick = IniInt(L"DyeAutoClick", 0, 0, 1);
    g_dye.autoMaxTry = IniInt(L"DyeAutoMaxTry", 30, 0, 999);
    g_dye.moveMode = IniInt(L"DyeMoveMode", 1, 0, 1);
    g_dye.nearAlgo = IniInt(L"DyeNearAlgo", 0, 0, 2);
    g_dyeKey[0] = IniInt(kDyeKeyIni[0], kDyeKeyDef[0], 1, 254);
    g_dyeKey[1] = IniInt(kDyeKeyIni[1], kDyeKeyDef[1], 1, 254);
    g_dyeKey[2] = IniInt(kDyeKeyIni[2], kDyeKeyDef[2], 1, 254);
    g_dyeKey[3] = IniInt(kDyeKeyIni[3], kDyeKeyDef[3], 1, 254);
    g_dyeKeyBlock = IniInt(L"DyeKeyBlock", 0, 0, 1);
    g_dye.partX0 = IniInt(kDyeGeoIni[0], kDyeGeoDef[0], kDyeGeoLo[0], kDyeGeoHi[0]);
    g_dye.partX1 = IniInt(kDyeGeoIni[1], kDyeGeoDef[1], kDyeGeoLo[1], kDyeGeoHi[1]);
    g_dye.partY0 = IniInt(kDyeGeoIni[2], kDyeGeoDef[2], kDyeGeoLo[2], kDyeGeoHi[2]);
    g_dye.partDY = IniInt(kDyeGeoIni[3], kDyeGeoDef[3], kDyeGeoLo[3], kDyeGeoHi[3]);
    g_dye.selX = IniInt(kDyeGeoIni[4], kDyeGeoDef[4], kDyeGeoLo[4], kDyeGeoHi[4]);
    g_dye.selY = IniInt(kDyeGeoIni[5], kDyeGeoDef[5], kDyeGeoLo[5], kDyeGeoHi[5]);
    g_dyeMonitor = IniStrS(L"Settings", L"DyeMonitor", 64);
    g_dye.winX = IniInt(L"DyeWindowX", kDyeAuto, kDyeAuto, 32767);
    g_dye.winY = IniInt(L"DyeWindowY", kDyeAuto, kDyeAuto, 32767);
}

static void DyeSaveAll() {
    SaveInt(L"DyeMode", g_dye.mode);
    SaveInt(L"DyeCount", g_dye.count);
    SaveString(L"DyeTarget", Hex6((unsigned)g_dye.target));
    SaveString(L"DyeFavorite", DyeJoinList(g_dye.fav, kDyeFavN));
    SaveString(L"DyeHistory", DyeJoinList(g_dye.hist, g_dye.histN));
    SaveInt(L"DyeNearMode", g_dye.nearMode);
    SaveInt(L"DyeNearDist", g_dye.nearDist);
    SaveInt(L"DyeNearNeed", g_dye.nearNeed);
    SaveInt(L"DyeAutoPart", g_dye.autoPart);
    SaveInt(L"DyeAutoNeed", g_dye.autoNeed);
    SaveInt(L"DyeAutoClick", g_dye.autoClick);
    SaveInt(L"DyeAutoMaxTry", g_dye.autoMaxTry);
}

static void DyeStatusSet(const std::vector<DyeMsg>& m) {
    {
        std::lock_guard<std::mutex> lk(g_dyeMx);
        g_dyeStatus = m;
    }
    if (g_dyeWnd) PostMessageW(g_dyeWnd, WM_DYE_STATUS, 0, 0);
}

// id < 0 = 清除 (回到初始訊息)
static void DyeStatus(int id, int a = 0, int b = 0, int c = 0, int d = 0) {
    std::vector<DyeMsg> m;
    if (id >= 0) {
        DyeMsg x = { id, a, b, c, d };
        m.push_back(x);
    }
    DyeStatusSet(m);
}

static std::wstring DyeFmt(const wchar_t* fmt, int a = 0, int b = 0, int c = 0, int d = 0) {
    wchar_t buf[512];
    wsprintfW(buf, fmt, a, b, c, d);
    return buf;
}

// 目前的狀態文字 (依目前語言)
static std::wstring DyeStatusText() {
    std::vector<DyeMsg> m;
    {
        std::lock_guard<std::mutex> lk(g_dyeMx);
        m = g_dyeStatus;
    }
    std::wstring r;
    for (size_t i = 0; i < m.size(); ++i) r += DyeFmt(T(m[i].id), m[i].a, m[i].b, m[i].c, m[i].d);
    if (r.empty()) r = T(S_DYE_READY);
    static const wchar_t* const token[4] = { L"{start}", L"{prev}", L"{next}", L"{stop}" };
    for (int i = 0; i < 4; ++i) {   // 代號換成目前設定的按鍵名稱
        const std::wstring name = DyeKeyName(g_dyeKey[i]);
        for (size_t p = r.find(token[i]); p != std::wstring::npos; p = r.find(token[i], p + name.size())) r.replace(p, wcslen(token[i]), name);
    }
    return r;
}

static void DyeHex(int rgb, wchar_t* out /* >= 8 */) {
    wsprintfW(out, L"#%02X%02X%02X", (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

static bool DyeParseHex(const wchar_t* s, int* rgb) {
    unsigned v;
    if (!ParseHex6(s, &v)) return false;
    *rgb = (int)(v & 0xFFFFFF);
    return true;
}

static void DyePushHistory(int rgb) {
    int tmp[kDyeSlots];
    int n = 0;
    tmp[n++] = rgb;
    for (int i = 0; i < g_dye.histN && n < kDyeSlots; ++i)
        if (g_dye.hist[i] != rgb) tmp[n++] = g_dye.hist[i];
    for (int i = 0; i < kDyeSlots; ++i) g_dye.hist[i] = i < n ? tmp[i] : -1;
    g_dye.histN = n;
}

// ---- 擷取 / 輸入 ----
static bool DyeGrab(int sx, int sy, int w, int h, DyeImg& out) {
    if (w <= 0 || h <= 0) return false;
    HDC sdc = GetDC(NULL);
    if (!sdc) return false;
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = NULL;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    bool ok = false;
    if (mdc && dib && bits) {
        HGDIOBJ old = SelectObject(mdc, dib);
        ok = BitBlt(mdc, 0, 0, w, h, sdc, sx, sy, SRCCOPY) != 0;
        SelectObject(mdc, old);
        if (ok) {
            out.w = w;
            out.h = h;
            out.px.assign((const unsigned*)bits, (const unsigned*)bits + (size_t)w * h);
        }
    }
    if (dib) DeleteObject(dib);
    if (mdc) DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    return ok;
}

static bool DyeSleep(DWORD ms) {
    ULONGLONG t = GetTickCount64();
    while (GetTickCount64() - t < ms) {
        if (g_dyeCancel) return false;
        Sleep(10);
    }
    return !g_dyeCancel;
}

// 等畫面穩定 (連續兩次擷取相同)；逾時就用最後一張
// cmp 有指定時，只用這個範圍判斷是否穩定 (範圍外可能是半透明介面後面一直在動的遊戲畫面)
static bool DyeSameImg(const DyeImg& a, const DyeImg& b, const RECT* cmp) {
    if (!cmp) return a.px == b.px;
    for (int y = cmp->top; y < cmp->bottom; ++y)
        if (memcmp(&a.px[(size_t)y * a.w + cmp->left], &b.px[(size_t)y * b.w + cmp->left], (size_t)(cmp->right - cmp->left) * sizeof(unsigned)) != 0) return false;
    return true;
}

static bool DyeGrabStable(int sx, int sy, int w, int h, DyeImg& out, DWORD minDelay, DWORD timeout, const RECT* cmp = NULL) {
    if (!DyeSleep(minDelay)) return false;
    DyeImg a;
    if (!DyeGrab(sx, sy, w, h, a)) return false;
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        if (!DyeSleep(40)) return false;
        DyeImg b;
        if (!DyeGrab(sx, sy, w, h, b)) return false;
        if (DyeSameImg(a, b, cmp) || GetTickCount64() - t0 > timeout) {
            out = b;
            return true;
        }
        a = b;
    }
}

static void DyeMove(int x, int y) {
    if (g_dye.moveMode == 1) {   // 用 SendInput 產生真正的滑鼠移動事件 (遊戲才會更新取樣標記)
        int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (vw > 0 && vh > 0) {
            int ax = std::max(vx, std::min(vx + vw - 1, x)), ay = std::max(vy, std::min(vy + vh - 1, y));
            INPUT in;
            ZeroMemory(&in, sizeof(in));
            in.type = INPUT_MOUSE;
            in.mi.dx = (LONG)(((long long)(ax - vx) * 65536 + vw - 1) / vw);
            in.mi.dy = (LONG)(((long long)(ay - vy) * 65536 + vh - 1) / vh);
            in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            SendInput(1, &in, sizeof(INPUT));
            Sleep(15);
        }
    }
    // 絕對座標換算會有 1 px 的誤差，而取樣是逐像素的：最後用 SetCursorPos 修正到精確的位置
    for (int i = 0; i < 3; ++i) {
        POINT p;
        if (GetCursorPos(&p) && p.x == x && p.y == y) break;
        SetCursorPos(x, y);
        Sleep(10);
    }
}

// 把視窗帶到前景 (先接上目前前景視窗的輸入執行緒，才不會被系統擋下)
static void DyeFocusWindow(HWND h) {
    if (!h || !IsWindow(h)) return;
    if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
    HWND fg = GetForegroundWindow();
    if (fg == h) return;
    DWORD myTid = GetCurrentThreadId(), fgTid = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
    bool att = fgTid && fgTid != myTid && AttachThreadInput(myTid, fgTid, TRUE);
    SetForegroundWindow(h);
    if (att) AttachThreadInput(myTid, fgTid, FALSE);
}

static void DyeClickHere() {
    INPUT in;
    ZeroMemory(&in, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    SendInput(1, &in, sizeof(INPUT));
    Sleep(50);
    in.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(1, &in, sizeof(INPUT));
}

static void DyeClickAt(int x, int y) {
    DyeMove(x, y);
    DyeSleep(100);
    DyeClickHere();
    DyeSleep(150);
}

// 小幫手視窗是否蓋住了螢幕上的某個區域
static bool DyeWindowCovers(const RECT& screenRect) {
    if (!g_dyeWnd || !IsWindowVisible(g_dyeWnd)) return false;
    RECT wr, ir;
    if (!GetWindowRect(g_dyeWnd, &wr)) return false;
    return IntersectRect(&ir, &wr, &screenRect) != 0;
}

// ---- 偵測 ----
// 找色盤：256x256 的 1 px 純黑框。回傳內部左上角 (客戶區座標)
static bool DyeFindWheel(const DyeImg& im, int* ox, int* oy) {
    const int W = im.w, H = im.h;
    if (W < 258 || H < 258) return false;
    std::vector<unsigned short> hr((size_t)W * H), vr((size_t)W * H);
    for (int y = H - 1; y >= 0; --y) {
        for (int x = W - 1; x >= 0; --x) {
            size_t i = (size_t)y * W + x;
            unsigned p = im.px[i];
            bool k = ((p >> 16) & 255) <= 1 && ((p >> 8) & 255) <= 1 && (p & 255) <= 1;
            hr[i] = k ? (unsigned short)(std::min(65000, (x + 1 < W ? (int)hr[i + 1] : 0) + 1)) : 0;
            vr[i] = k ? (unsigned short)(std::min(65000, (y + 1 < H ? (int)vr[i + W] : 0) + 1)) : 0;
        }
    }
    for (int y = 0; y + 256 <= H; ++y) {
        for (int x = 0; x + 256 <= W; ++x) {
            size_t i = (size_t)y * W + x;
            if (hr[i] < 256 || vr[i] < 256) continue;
            if (hr[(size_t)(y + 255) * W + x] < 256 || vr[(size_t)y * W + x + 255] < 256) continue;
            // 內部不能整片都是黑的
            unsigned c1 = im.at(x + 1, y + 1), c2 = im.at(x + 128, y + 128), c3 = im.at(x + 200, y + 60);
            if (c1 == 0 && c2 == 0 && c3 == 0) continue;
            *ox = x + 1;
            *oy = y + 1;
            return true;
        }
    }
    return false;
}

