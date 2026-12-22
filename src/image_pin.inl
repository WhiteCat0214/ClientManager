// ClientManager 模組：圖片置頂 (料理尺)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ===========================================================================
//  圖片置頂 (料理尺)：最多 10 組，每組一個獨立的分層視窗 (WS_EX_LAYERED，每個像素獨立 Alpha)
//  * 圖片以 GDI+ 解碼：靜態圖片轉成 32bpp 預乘 Alpha 位圖後就釋放檔案串流；GIF 保留串流，每個影格播放時才解碼
//  * 選擇檔案後不複製，只記錄原始路徑；檔案遺失時顯示占位框
//  * 未鎖定：半透明深色背景，可拖曳 / 邊緣縮放 / 方向鍵微調；鎖定：沒有背景，整個視窗滑鼠穿透
//  * 只有「啟用 + 總開關開啟」的組別才會建立視窗並載入圖片；其餘不佔用記憶體與 CPU
//  * 只在 UI 執行緒使用
// ===========================================================================
static const int kImgGroups = 10;
static const int kImgPad = 10;                         // 未鎖定時，圖片四周留給邊緣縮放的邊 (像素)
static const int kImgMinShort = 4;                     // 縮放後短邊的最小像素數
static const int kImgMinLong = 24;                     // 縮放後長邊的最小像素數
static const int kImgMaxSide = 7680;                   // 縮放後單邊的最大像素數
static const long long kImgMaxPixels = 16LL * 1024 * 1024;   // 縮放後的最大像素數 (限制記憶體用量)
static const int kImgPlaceholderW = 260, kImgPlaceholderH = 44;   // 圖片遺失 / 未選擇時的占位框大小
static const int kRulerW = 300, kRulerH = 9;           // 內建料理尺：目前遊戲版本的實際像素大小
static const char* const kRulerHex[9] = {
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "80010012000400E8001003A00040028001003A000400E8001003A000400E8001003A000404F0",
    "8001003200040028001000A00040068001002200040088001002A000400A8001002A00040CB0",
    "80010012000400E8001003A000400A8001003A000400E8001000A000400E8001003A000404B0",
    "8001001200040088001000A000400E8001000A000400A8001000A000400A8001000A000404B0",
    "8001003A000400E8001003A00040028001003A000400E8001000A000400E8001003A00040EF0"
};

static int g_cfgUid = 0;   // 組別識別碼的流水號 (圖片置頂與計時工具共用)

// 一組的設定 (會存檔的部分)。uid 只存在記憶體：設定視窗開啟期間新增 / 刪除組別後，靠它對回原本的組別
struct ImgCfg {
    // ---- 設定 (存入 ClientManager.ini 的 [ImageN]) ----
    bool enabled, locked, fgOnly, flipH, gifPaused;
    int source;        // 0 = 內建料理尺 (白)，1 = 內建料理尺 (黑)，2 = 內建料理尺 (自訂顏色)，3 = 自選圖片，4 = 文字便利貼
    unsigned int rulerColor;   // source = 2 時的顏色 (0xRRGGBB)
    int opacity;       // 5 ~ 100 (%)
    int scale;         // 縮放比例 (%)，相對於旋轉後的原始大小；長寬不等比例時只代表寬
    bool keepRatio;    // 長寬等比例 (取消後寬 / 高可各自調整)
    int scaleH;        // 長寬不等比例時，高的縮放比例 (%)；等比例時與 scale 相同
    int rot;           // 0 / 90 / 180 / 270 (順時針)
    int gifSpeed;      // GIF 播放速度 (%)
    int z;             // 層級：0 = 最底層 ... 9 = 最上層 (10 組各佔一個，不重複)
    int x, y;          // 圖片左上角，相對於所在螢幕左上角 (像素)
    std::wstring name, path, monitor;
    // ---- 文字便利貼 (source = 4) 的設定 ----
    int noteW, noteH;               // 便利貼本體大小 (不含未鎖定時的外圈與標題列)
    unsigned int noteBg, noteFg;    // 背景色 / 文字色 (0xRRGGBB)
    std::wstring noteFont, notePath;   // 字型名稱 / 文字檔路徑
    int noteFontPt;                 // 字體大小 (pt)
    bool noteWrap;                  // 自動換行
    int noteBorder;                 // 邊框樣式 0 ~ 7
    bool noteBorderAuto;            // 邊框顏色：自動 (由背景色推算)
    unsigned int noteBorderC;       // 自訂的邊框顏色
    int noteBorderW;                // 邊框粗細 1 ~ 6
    int uid;
    ImgCfg() : enabled(false), locked(false), fgOnly(false), flipH(false), gifPaused(false),
               source(0), rulerColor(0xFFFFFFu), opacity(100), scale(100), keepRatio(true), scaleH(100), rot(0), gifSpeed(100), z(0), x(100), y(100),
               noteW(240), noteH(160), noteBg(0xFFF2A8u), noteFg(0u), noteFontPt(14), noteWrap(true), noteBorder(3),
               noteBorderAuto(true), noteBorderC(0u), noteBorderW(1), uid(0) {}
};

struct ImgGroup : ImgCfg {
    // ---- 執行階段 ----
    HWND hwnd;
    Gdiplus::Bitmap* bmp;
    IStream* stream;
    int srcW, srcH, frames, frame;
    std::vector<int> delays;   // 每個影格的顯示時間 (毫秒)
    bool missing, loaded, shown;
    std::wstring loadedSig;
    HDC dc;
    HBITMAP dib;
    HGDIOBJ oldBmp;
    void* bits;
    int dibW, dibH;
    // 文字便利貼的執行階段狀態
    std::wstring noteText;          // 從文字檔讀入的內容 (換行一律 \r\n)
    int noteState;                  // 0 = 已讀取，1 = 尚未選擇文字檔，2 = 找不到檔案
    int noteEnc;                    // 檔案編碼：0 = UTF-8，1 = UTF-8 (BOM)，2 = UTF-16 LE，3 = UTF-16 BE，4 = ANSI
    bool noteEolLF, noteTooBig;     // 原檔的換行是 LF / 檔案過大只顯示前段
    FILETIME noteMtime;
    ULONGLONG noteSize;
    int scrollX, scrollY;           // 捲動位置 (像素)，不存檔
    int noteTotW, noteTotH, noteViewW, noteViewH, noteLineH;   // 上次繪製時的文字總大小 / 可視大小 / 行高
    bool notePass;                  // 鎖定時是否讓滑鼠穿透 (滑鼠在捲動條上或按住 Ctrl 時暫時不穿透)
    HWND noteEdit, noteEditCtl;     // 編輯中的輸入視窗 / 裡面的輸入框
    bool noteEditWrap;              // 輸入框建立時的自動換行設定 (編輯中改變設定時，要重建輸入框)
    unsigned int noteEditBg, noteEditFg;   // 編輯中使用的顏色 / 字型 (設定改變時要同步更新輸入視窗)
    std::wstring noteEditFont;
    int noteEditPt;
    int noteEditRgnKey;             // 編輯視窗目前套用的外形 (便利貼紙：挖掉折角方塊) 的識別值，0 = 沒有
    bool noteHover;                 // 滑鼠在便利貼上 (鎖定時：按住 Ctrl 且滑鼠在便利貼上)：才顯示細捲動條
    bool noteVOn, noteHOn;          // 文字超出 (需要垂直 / 水平捲動條)
    int probeW, probeH, probeFrames;   // 設定頁用：群組沒有載入時探測到的圖片大小 / 影格數
    std::wstring probeSig;
    HBRUSH noteBrush;
    HFONT noteHFont;
    int noteEditTotW;               // 編輯中：最寬一行的寬度 (不換行時的水平捲動條用)
    bool noteEditDirty;
    RECT vTrack, vThumb, hTrack, hThumb;   // 細捲動條的位置 (視窗座標，空矩形 = 沒有)
    int sbDrag, sbOff;              // 正在拖曳的捲動條：0 = 無，1 = 垂直，2 = 水平；抓住滑塊的位置
    RECT noteIconRc[3];
    int noteIconKind[3];            // 0 = 編輯，1 = 儲存，2 = 取消
    int noteIconN, noteHot, noteDown;
    ImgGroup() : hwnd(NULL), bmp(NULL), stream(NULL), srcW(0), srcH(0), frames(1), frame(0),
                 missing(false), loaded(false), shown(false), dc(NULL), dib(NULL), oldBmp(NULL), bits(NULL), dibW(0), dibH(0),
                 noteState(1), noteEnc(0), noteEolLF(false), noteTooBig(false), noteSize(0), scrollX(0), scrollY(0),
                 noteTotW(0), noteTotH(0), noteViewW(0), noteViewH(0), noteLineH(16), notePass(true),
                 noteEdit(NULL), noteEditCtl(NULL), noteEditWrap(true), noteEditBg(0), noteEditFg(0), noteEditPt(0), noteEditRgnKey(0), noteHover(false), noteVOn(false), noteHOn(false), probeW(0), probeH(0), probeFrames(1), noteBrush(NULL), noteHFont(NULL), noteEditTotW(0), noteEditDirty(false),
                 sbDrag(0), sbOff(0), noteIconN(0), noteHot(-1), noteDown(-1) {
        ZeroMemory(&noteMtime, sizeof(noteMtime));
        ZeroMemory(&vTrack, sizeof(vTrack));
        ZeroMemory(&vThumb, sizeof(vThumb));
        ZeroMemory(&hTrack, sizeof(hTrack));
        ZeroMemory(&hThumb, sizeof(hThumb));
        ZeroMemory(noteIconRc, sizeof(noteIconRc));
        noteIconKind[0] = noteIconKind[1] = noteIconKind[2] = 0;
    }
};

static ImgGroup g_img[kImgGroups];
static int g_imgCount = 1;   // 實際有幾組 (1 ~ kImgGroups)，只處理前 g_imgCount 組
static ULONG_PTR g_gdipToken = 0;
static bool g_gdipOn = false;
static bool g_imgClassReg = false;

// 設定視窗開啟期間為「暫存」狀態：畫面即時預覽，按「套用 / 確定」才寫入 ini，按「取消」回到基準值
static bool g_imgStage = false;
static ImgCfg g_imgBase[kImgGroups];   // 基準值：開啟設定視窗或上次套用時的內容 (和 ini 一致)
static int g_imgBaseCount = 1;
static bool g_imgBaseMaster = false;

static void ImgNotifyDlg(int idx);   // 通知設定視窗：圖片被拖曳 / 縮放 / 微調後更新欄位 (idx = -1 代表全部重新載入)

static std::wstring ImgSec(int i) {
    wchar_t b[16];
    wsprintfW(b, L"Image%d", i + 1);
    return b;
}

static void SaveStringS(const std::wstring& sec, const wchar_t* key, const std::wstring& v) {
    EnsureUnicodeIni();
    WritePrivateProfileStringW(sec.c_str(), key, v.c_str(), g_iniPath.c_str());
}

static void SaveIntS(const std::wstring& sec, const wchar_t* key, int v) {
    wchar_t b[16];
    wsprintfW(b, L"%d", v);
    SaveStringS(sec, key, b);
}

static bool IniHasS(const std::wstring& sec, const wchar_t* key) {
    wchar_t b[8];
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"", b, 8, g_iniPath.c_str());
    return b[0] != 0;
}

static int IniIntS(const std::wstring& sec, const wchar_t* key, int def, int lo, int hi) {
    wchar_t b[32];
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"", b, 32, g_iniPath.c_str());
    if (!b[0]) return def;
    int v = _wtoi(b);
    return std::max(lo, std::min(hi, v));
}

static std::wstring IniStrS(const std::wstring& sec, const wchar_t* key, DWORD maxLen) {
    std::vector<wchar_t> b(maxLen + 1);
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"", b.data(), maxLen, g_iniPath.c_str());
    return b.data();
}

// 層級由低到高的組別編號
static void ImgZOrder(int* order) {
    for (int k = 0; k < g_imgCount; ++k) order[k] = k;
    std::sort(order, order + g_imgCount, [](int a, int b) {
        if (g_img[a].z != g_img[b].z) return g_img[a].z < g_img[b].z;
        return a < b;
    });
}

// 6 位數 16 進位顏色 (RRGGBB，可以有前面的 #)；格式不對時回傳 def
static unsigned int ParseHexColor(const std::wstring& in, unsigned int def, bool* ok = NULL) {
    std::wstring t = in;
    while (!t.empty() && (t.front() == L' ' || t.front() == L'#')) t.erase(t.begin());
    while (!t.empty() && t.back() == L' ') t.pop_back();
    bool good = (t.size() == 6);
    unsigned int v = 0;
    for (size_t k = 0; good && k < 6; ++k) {
        wchar_t ch = t[k];
        int d = (ch >= L'0' && ch <= L'9') ? ch - L'0' : (ch >= L'A' && ch <= L'F') ? ch - L'A' + 10 : (ch >= L'a' && ch <= L'f') ? ch - L'a' + 10 : -1;
        if (d < 0) good = false;
        else v = v * 16 + (unsigned int)d;
    }
    if (ok) *ok = good;
    return good ? v : def;
}

static std::wstring HexColorText(unsigned int rgb) {
    wchar_t b[16];
    wsprintfW(b, L"%06X", rgb & 0xFFFFFFu);
    return b;
}

static void ImgSetDefaults(int i) {
    ImgGroup& g = g_img[i];
    g.uid = ++g_cfgUid;
    g.enabled = true;
    g.locked = false;
    g.fgOnly = false;
    g.flipH = false;
    g.gifPaused = false;
    g.source = 0;
    g.rulerColor = 0xFFFFFFu;
    g.opacity = 100;
    g.scale = 100;
    g.keepRatio = true;
    g.scaleH = 100;
    g.rot = 0;
    g.gifSpeed = 100;
    g.z = i;
    g.x = 100;
    g.y = 100 + i * 30;
    g.name.clear();
    g.path.clear();
    g.monitor.clear();
    g.noteW = 240;
    g.noteH = 160;
    g.noteBg = 0xFFF2A8u;
    g.noteFg = 0u;
    g.noteFont = L"Microsoft JhengHei";
    g.noteFontPt = 14;
    g.noteWrap = true;
    g.noteBorder = 3;
    g.noteBorderAuto = true;
    g.noteBorderC = 0u;
    g.noteBorderW = 1;
    g.notePath.clear();
}

static void ImgLoadSettings() {
    g_imgMaster = IniBool(L"ImageMaster", 0);
    g_imgCount = std::max(1, std::min(kImgGroups, (int)GetPrivateProfileIntW(L"Settings", L"ImageCount", 1, g_iniPath.c_str())));
    for (int i = g_imgCount; i < kImgGroups; ++i) ImgSetDefaults(i);   // 沒有用到的組別
    for (int i = 0; i < g_imgCount; ++i) {
        ImgSetDefaults(i);
        ImgGroup& g = g_img[i];
        std::wstring s = ImgSec(i);
        g.enabled = IniIntS(s, L"Enabled", 1, 0, 1) != 0;
        g.locked = IniIntS(s, L"Locked", 0, 0, 1) != 0;
        g.fgOnly = IniIntS(s, L"FgOnly", 0, 0, 1) != 0;
        g.name = IniStrS(s, L"Name", 40);
        g.source = IniIntS(s, L"Source", g.source, 0, 4);
        g.rulerColor = ParseHexColor(IniStrS(s, L"RulerColor", 16), 0xFFFFFFu);
        g.path = IniStrS(s, L"Path", 1000);
        g.opacity = IniIntS(s, L"Opacity", 100, 5, 100);
        g.scale = IniIntS(s, L"Scale", 100, 1, 10000);   // 實際的範圍在載入圖片後，依圖片大小修正
        g.keepRatio = IniIntS(s, L"KeepRatio", 1, 0, 1) != 0;
        g.scaleH = g.keepRatio ? g.scale : IniIntS(s, L"ScaleH", g.scale, 1, 10000);
        g.monitor = IniStrS(s, L"Monitor", 60);
        g.x = IniIntS(s, L"X", g.x, -100000, 100000);
        g.y = IniIntS(s, L"Y", g.y, -100000, 100000);
        g.flipH = IniIntS(s, L"FlipH", 0, 0, 1) != 0;
        g.rot = ((IniIntS(s, L"Rotate", 0, 0, 359) + 45) / 90 % 4) * 90;
        g.gifPaused = IniIntS(s, L"GifPaused", 0, 0, 1) != 0;
        g.gifSpeed = IniIntS(s, L"GifSpeed", 100, 10, 1000);
        g.z = IniIntS(s, L"Z", i, 0, g_imgCount - 1);
        g.notePath = IniStrS(s, L"NotePath", 1000);
        g.noteW = IniIntS(s, L"NoteW", 240, 20, 20000);
        g.noteH = IniIntS(s, L"NoteH", 160, 20, 20000);
        g.noteBg = ParseHexColor(IniStrS(s, L"NoteBg", 16), 0xFFF2A8u);
        g.noteFg = ParseHexColor(IniStrS(s, L"NoteFg", 16), 0u);
        g.noteFont = IniStrS(s, L"NoteFont", 64);
        if (g.noteFont.empty()) g.noteFont = L"Microsoft JhengHei";
        g.noteFontPt = IniIntS(s, L"NoteFontSize", 14, 6, 200);
        g.noteWrap = IniIntS(s, L"NoteWrap", 1, 0, 1) != 0;
        g.noteBorder = IniIntS(s, L"NoteBorder", 3, 0, 7);
        {
            std::wstring bc = IniStrS(s, L"NoteBorderColor", 16);
            bool okc = false;
            unsigned int v = ParseHexColor(bc, 0u, &okc);
            g.noteBorderAuto = !okc;
            g.noteBorderC = okc ? v : 0u;
        }
        g.noteBorderW = IniIntS(s, L"NoteBorderWidth", 1, 0, 6);
    }
    int order[kImgGroups];   // 層級必須是 0 ~ (組數 - 1) 的排列：重複或缺少時依目前順序重新編號
    ImgZOrder(order);
    for (int k = 0; k < g_imgCount; ++k) g_img[order[k]].z = k;
}

static void ImgSaveAll(int i) {
    if (g_imgStage) return;   // 暫存中：等「套用 / 確定」
    const ImgGroup& g = g_img[i];
    std::wstring s = ImgSec(i);
    SaveIntS(s, L"Enabled", g.enabled ? 1 : 0);
    SaveIntS(s, L"Locked", g.locked ? 1 : 0);
    SaveIntS(s, L"FgOnly", g.fgOnly ? 1 : 0);
    SaveStringS(s, L"Name", g.name);
    SaveIntS(s, L"Source", g.source);
    SaveStringS(s, L"RulerColor", HexColorText(g.rulerColor));
    SaveStringS(s, L"Path", g.path);
    SaveIntS(s, L"Opacity", g.opacity);
    SaveIntS(s, L"Scale", g.scale);
    SaveIntS(s, L"KeepRatio", g.keepRatio ? 1 : 0);
    SaveIntS(s, L"ScaleH", g.keepRatio ? g.scale : g.scaleH);
    SaveStringS(s, L"Monitor", g.monitor);
    SaveIntS(s, L"X", g.x);
    SaveIntS(s, L"Y", g.y);
    SaveIntS(s, L"FlipH", g.flipH ? 1 : 0);
    SaveIntS(s, L"Rotate", g.rot);
    SaveIntS(s, L"GifPaused", g.gifPaused ? 1 : 0);
    SaveIntS(s, L"GifSpeed", g.gifSpeed);
    SaveIntS(s, L"Z", g.z);
    SaveStringS(s, L"NotePath", g.notePath);
    SaveIntS(s, L"NoteW", g.noteW);
    SaveIntS(s, L"NoteH", g.noteH);
    SaveStringS(s, L"NoteBg", HexColorText(g.noteBg));
    SaveStringS(s, L"NoteFg", HexColorText(g.noteFg));
    SaveStringS(s, L"NoteFont", g.noteFont);
    SaveIntS(s, L"NoteFontSize", g.noteFontPt);
    SaveIntS(s, L"NoteWrap", g.noteWrap ? 1 : 0);
    SaveIntS(s, L"NoteBorder", g.noteBorder);
    SaveStringS(s, L"NoteBorderColor", g.noteBorderAuto ? std::wstring() : HexColorText(g.noteBorderC));
    SaveIntS(s, L"NoteBorderWidth", g.noteBorderW);
}

// 拖曳 / 縮放 / 方向鍵後只更新位置與大小
static void ImgSaveGeom(int i) {
    if (g_imgStage) return;
    const ImgGroup& g = g_img[i];
    std::wstring s = ImgSec(i);
    SaveStringS(s, L"Monitor", g.monitor);
    SaveIntS(s, L"X", g.x);
    SaveIntS(s, L"Y", g.y);
    SaveIntS(s, L"Scale", g.scale);
    SaveIntS(s, L"ScaleH", g.keepRatio ? g.scale : g.scaleH);
    if (g.source == 4) {
        SaveIntS(s, L"NoteW", g.noteW);
        SaveIntS(s, L"NoteH", g.noteH);
    }
}

// ---- 暫存狀態：開關類的操作 (選單 / 連點圖示 / 右鍵鎖定) 與便利貼的文字檔路徑仍立即儲存 ----
// 這一組在基準值裡的編號；暫存期間才新增的組別回傳 -1
static int ImgBaseIndex(int uid) {
    for (int k = 0; k < g_imgBaseCount; ++k) {
        if (g_imgBase[k].uid == uid) return k;
    }
    return -1;
}

static void ImgPersistMaster() {
    g_imgBaseMaster = g_imgMaster;
    SaveInt(L"ImageMaster", g_imgMaster ? 1 : 0);
}

static void ImgPersistSwitch(int i, bool ImgCfg::*field, const wchar_t* key) {
    int k = i;
    if (g_imgStage) {
        k = ImgBaseIndex(g_img[i].uid);
        if (k < 0) return;   // 還沒套用的新組別：跟著「套用」一起儲存
        g_imgBase[k].*field = g_img[i].*field;
    }
    SaveIntS(ImgSec(k), key, (g_img[i].*field) ? 1 : 0);
}

static void ImgPersistNotePath(int i) {
    int k = i;
    if (g_imgStage) {
        k = ImgBaseIndex(g_img[i].uid);
        if (k < 0) return;
        g_imgBase[k].notePath = g_img[i].notePath;
    }
    SaveStringS(ImgSec(k), L"NotePath", g_img[i].notePath);
}

static bool ImgCfgSame(const ImgCfg& a, const ImgCfg& b) {
    return a.enabled == b.enabled && a.locked == b.locked && a.fgOnly == b.fgOnly && a.flipH == b.flipH && a.gifPaused == b.gifPaused &&
           a.source == b.source && a.rulerColor == b.rulerColor && a.opacity == b.opacity && a.scale == b.scale && a.keepRatio == b.keepRatio &&
           a.scaleH == b.scaleH && a.rot == b.rot && a.gifSpeed == b.gifSpeed && a.z == b.z && a.x == b.x && a.y == b.y &&
           a.name == b.name && a.path == b.path && a.monitor == b.monitor && a.noteW == b.noteW && a.noteH == b.noteH &&
           a.noteBg == b.noteBg && a.noteFg == b.noteFg && a.noteFont == b.noteFont && a.notePath == b.notePath &&
           a.noteFontPt == b.noteFontPt && a.noteWrap == b.noteWrap && a.noteBorder == b.noteBorder &&
           a.noteBorderAuto == b.noteBorderAuto && a.noteBorderC == b.noteBorderC && a.noteBorderW == b.noteBorderW;
}

// 開始暫存：記下目前內容作為基準值
static void ImgStageBegin() {
    for (int i = 0; i < kImgGroups; ++i) g_imgBase[i] = g_img[i];
    g_imgBaseCount = g_imgCount;
    g_imgBaseMaster = g_imgMaster;
    g_imgStage = true;
}

// 「套用 / 確定」：只寫入有變更的組別，之後以目前內容作為新的基準值
static void ImgStageCommit() {
    if (!g_imgStage) return;
    g_imgStage = false;
    if (g_imgMaster != g_imgBaseMaster) SaveInt(L"ImageMaster", g_imgMaster ? 1 : 0);
    for (int i = 0; i < g_imgCount; ++i) {
        if (i >= g_imgBaseCount || !ImgCfgSame(g_img[i], g_imgBase[i])) ImgSaveAll(i);
    }
    for (int i = g_imgCount; i < g_imgBaseCount; ++i) WritePrivateProfileStringW(ImgSec(i).c_str(), NULL, NULL, g_iniPath.c_str());
    if (g_imgCount != g_imgBaseCount) SaveInt(L"ImageCount", g_imgCount);
    ImgStageBegin();
}

// 設定檔裡還沒有的組別，補上完整的預設值 (已經有的不動，保留使用者加的註解)
static void ImgSaveMissing() {
    if (!IniHasS(L"Settings", L"ImageCount")) SaveInt(L"ImageCount", g_imgCount);
    for (int i = 0; i < g_imgCount; ++i) {
        if (!IniHasS(ImgSec(i), L"Enabled")) ImgSaveAll(i);
    }
}

static bool ImgIsLocked(int i) { return g_img[i].locked; }

static bool ImgEnsureGdip() {
    if (g_gdipOn) return true;
    Gdiplus::GdiplusStartupInput in;
    if (Gdiplus::GdiplusStartup(&g_gdipToken, &in, NULL) != Gdiplus::Ok) return false;
    g_gdipOn = true;
    return true;
}

// 內建料理尺：從遊戲截圖取出的刻度 (300 x 9 像素)，白色 / 黑色 / 自訂顏色，背景透明
static Gdiplus::Bitmap* ImgMakeRuler(unsigned int rgb) {
    Gdiplus::Bitmap* b = new Gdiplus::Bitmap(kRulerW, kRulerH, PixelFormat32bppPARGB);
    if (b->GetLastStatus() != Gdiplus::Ok) {
        delete b;
        return NULL;
    }
    Gdiplus::BitmapData bd;
    Gdiplus::Rect r(0, 0, kRulerW, kRulerH);
    if (b->LockBits(&r, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bd) != Gdiplus::Ok) {
        delete b;
        return NULL;
    }
    const unsigned int col = 0xFF000000u | (rgb & 0xFFFFFFu);   // 不透明，預乘 Alpha 後的顏色不變
    for (int y = 0; y < kRulerH; ++y) {
        unsigned int* row = (unsigned int*)((BYTE*)bd.Scan0 + (ptrdiff_t)y * bd.Stride);
        const char* hex = kRulerHex[y];
        for (int x = 0; x < kRulerW; ++x) {
            int bi = x >> 3;
            int hi = hex[bi * 2], lo = hex[bi * 2 + 1];
            int v = (hi <= '9' ? hi - '0' : hi - 'A' + 10) * 16 + (lo <= '9' ? lo - '0' : lo - 'A' + 10);
            row[x] = ((v >> (7 - (x & 7))) & 1) ? col : 0u;
        }
    }
    b->UnlockBits(&bd);
    return b;
}

