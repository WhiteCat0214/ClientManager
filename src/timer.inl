// ClientManager 模組：計時工具 (倒計時 / 碼錶 / 鬧鐘、視窗、通知訊息與音效)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ===========================================================================
//  倒數 / 計時器：最多 10 組，每組一個獨立的分層視窗 (WS_EX_LAYERED，每個像素獨立 Alpha) 加上一個結束通知訊息視窗
//  * 計時使用 QueryPerformanceCounter (單調時鐘)，記錄「開始時間」與「累積時間」，不累加 Timer 間隔，長時間也不會漂移
//  * 只有在計時中才會有 33 毫秒的更新計時器；停止 / 暫停時完全沒有計時器，不佔 CPU
//  * 設定會儲存；執行狀態不保留 (重新開啟程式後一律是停止狀態)
//  * 音效：mp3 / wav (以及選用的 ogg / flac) 用 MCI 播放；朗讀用 SAPI (ISpVoice)
// ===========================================================================
static const int kTmrCount = 10;
static const int kTmrMaxSec = 3599999;   // 999:59:59
static const int kTmrFontMin = 8, kTmrFontMax = 200;      // 浮層的文字大小 (設定頁清單 8 ~ 72，拖曳邊框可到 200)
static const int kClkSizeMin = 64, kClkSizeMax = 2000;    // 指針時鐘的錶盤大小 (96 DPI 的像素)
static const int kClkTimeFmts = 9, kClkDateFmts = 11, kClkWeekFmts = 7;   // 數字時鐘的格式個數
static const int kClkBgSolid = 0, kClkBgImage = 1, kClkBgNone = 2;   // 指針時鐘的背景類型 (和下拉選單順序一致)
static const int kClkAdjustMax = 36000;                   // 愛爾琳時間校正的範圍 (±)，單位 0.1 秒
#define WM_TMR_OPENSET (WM_APP + 12)      // 計時器視窗的設定按鈕：開啟設定視窗的倒數/計時器頁 (wp = 計時器編號)

struct TmrSnd {      // 一組音效設定：snd[0] = 結束音效、snd[1] = 預先提醒音效 (兩組各自獨立設定)
    bool file, tts, loop;
    std::wstring path, ttsText, voice;
    int rate, volume;
};

struct TmrLap {
    int no;                   // 第幾筆
    LONGLONG total, delta;    // 到這一筆時的總時間 / 與上一筆的差 (QPC 計數)
    bool isFinal;             // 正計時停止時列入的「最終」(再按開始繼續時移除)
};

// 整點報時 (時鐘模式、現實時間)
static const int kChimeRules = 10;
struct TmrRule {           // 特定時段音效
    int from, to;          // 一天中的分鐘數 (含頭尾)；from > to = 跨午夜
    std::wstring sound;    // 空白 = 系統提示音、"builtin:xxx" = 內建音效、其他 = 檔案路徑
    bool operator==(const TmrRule& o) const { return from == o.from && to == o.to && sound == o.sound; }
};
struct TmrChime {
    bool on, half;                     // 整點報時、半點報時
    int type;                          // 0 = 敲鐘、1 = 播放音效、2 = 朗讀
    int vol;                           // 音量 10 ~ 100
    int from, to;                      // 報時時段 (分鐘)
    int gap;                           // 敲鐘的間隔 (毫秒)
    std::wstring bell, def;            // 鐘聲、預設音效
    std::wstring text, halfText, voice;   // 朗讀內容 (空白 = 預設文字)、發音人
    std::vector<TmrRule> rules;
    int rate;                          // 朗讀語速 -2 ~ 5
    bool operator==(const TmrChime& o) const {
        return on == o.on && half == o.half && type == o.type && vol == o.vol && from == o.from && to == o.to && gap == o.gap && bell == o.bell && def == o.def &&
               text == o.text && halfText == o.halfText && voice == o.voice && rate == o.rate && rules == o.rules;
    }
};

struct TmrCfg {
    bool enabled, locked, mini, notifyEach;
    int mode;          // 0 = 倒數、1 = 正計時 (碼錶)、2 = 鬧鐘、3 = 時鐘
    // 時鐘模式 (mode = 3)
    int clkStyle;      // 0 = 數字、1 = 指針
    int clkTime;       // 0 = 現實時間、1 = 愛爾琳時間
    int clkAdjust;     // 愛爾琳時間的校正 (現實時間，單位 0.1 秒)
    bool showGear;     // 浮層顯示設定 (齒輪) 按鈕
    bool fgOnly;       // 僅在遊戲視窗於前景時顯示浮層
    int clkTimeFmt, clkDateFmt, clkWeekFmt;   // 數字時鐘的時間 / 日期 / 星期格式 (見 tmr_clock.inl)
    int clkDec;        // 數字時鐘：秒數小數位數 0 ~ 2
    bool clkSmooth;    // 指針時鐘：秒針平滑移動
    int clkSize;       // 指針時鐘：錶盤大小 (96 DPI 的像素)
    int clkFrame, clkTicks, clkNums, clkHands, clkColors;   // 錶盤部件 (見 tmr_clock.inl)
    bool clkHub;       // 中心軸蓋
    unsigned clkSec;   // 秒針顏色
    unsigned clkFrameC, clkBgC, clkTickC, clkNumC, clkHandC, clkHubC;   // 外框、背景、刻度、數字、時分針、軸蓋顏色
    int clkFrameW;     // 外框粗細 0 ~ 錶盤大小 / 10 (96 DPI 的像素)
    int clkBgType;     // 背景：kClkBgSolid / kClkBgImage / kClkBgNone
    std::wstring clkImage;   // 背景圖片路徑
    bool clkShowSec;   // 顯示秒針
    int clkDatePos;    // 數字時鐘的日期位置：0 = 時間右側、1 = 下一行
    int alarmBase;     // 鬧鐘的時間基準：0 = 現實時間、1 = 愛爾琳時間 (每個愛爾琳日都響，不套用重複設定)
    int alarmErPre;    // 愛爾琳鬧鐘的預先提醒：提前幾秒 (現實時間)
    TmrChime chime;
    int durSec;        // 倒數總秒數 (1 ~ 3599999)
    int runMode;       // 0 = 一次性、1 = 週期性 (自動重複)
    int repeatMax;     // 週期性的重複次數上限，0 = 無限
    int preSec;        // 預先提醒：剩餘幾秒時提示，0 = 關閉
    int preFlash;      // 預先提醒期間，最後幾秒閃爍，0 = 不閃爍
    int fontPt;        // 計時器視窗的字體大小
    int bgTransp;      // 計時器視窗背景的透明度 (%)，0 = 不透明，100 = 全透明
    int x, y;          // 視窗位置：相對於所在螢幕左上角
    std::wstring name, monitor;
    std::wstring preMsg;   // 預先提醒的訊息 (文字格式與位置沿用結束通知的設定)
    // 結束通知 (訊息)
    std::wstring msg, msgFont, msgMonitor;
    int msgPos;        // 0 = 跟隨計時器視窗下方、1 = 跟隨計時器視窗右方、2 = 自訂螢幕位置
    int msgX, msgY;
    int msgSize;       // pt
    int msgOutline;    // 0 = 無、1 = 細、2 = 粗
    int msgOpacity;    // %
    int msgDurSec;     // 0 = 手動關閉
    unsigned msgText, msgOutlineC, msgBg;
    TmrSnd snd[2];
    // 鬧鐘模式 (mode = 2)
    int alarmH, alarmM, alarmS;   // 響鈴時間 (24 小時制)
    int alarmRepeat;              // 0 = 一次性、1 = 指定星期
    int alarmDays;                // 指定星期：bit 0 = 星期日 ... bit 6 = 星期六
    bool alarmOn;                 // 鬧鐘開關 (會儲存)
    LONGLONG alarmAt;             // 一次性鬧鐘的響鈴時刻 (本地時間的 FILETIME 數值)，會儲存；0 = 沒有
    int alarmPreMin;              // 預先提醒：提前幾分鐘，0 = 關閉
    int uid;                      // 只存在記憶體：設定視窗開啟期間新增 / 刪除組別後，靠它對回原本的組別
};

struct TmrRun {
    HWND hwnd, msgHwnd;
    int state;                 // 0 = 停止、1 = 計時中、2 = 暫停
    bool done;                 // 倒數結束 (顯示 0，等待重新開始)
    bool miniSuspended;        // 從選單恢復互動 (到下次開始為止不再微型化)
    LONGLONG accum, start;     // 累積時間 / 最近一次開始的時間 (QPC 計數)
    int cycles;                // 週期性：已完成的週期數
    bool preFired;
    std::vector<TmrLap> laps;
    int lapSeq;                // 分段的流水號
    int lapScroll;             // 分段區第一個顯示的是第幾筆 (滑鼠滾輪捲動)
    bool lapHover;             // 滑鼠在分段區上 (顯示捲軸)
    RECT lapRect;              // 分段區的範圍 (視窗座標)，沒有分段時是空的
    ULONGLONG copiedUntil;         // 顯示「已複製」提示到這個時間 (GetTickCount64)，0 = 不顯示
    bool sbDrag;               // 正在用滑鼠拖曳分段捲軸
    int sbDragOff;             // 拖曳時，滑鼠位置與捲軸滑塊頂端的距離
    int msgTime;               // 訊息裡的 {H} 等變數用的時刻 (一天中的秒數；-1 = 還沒顯示過)
    LONGLONG chimeLast;        // 整點報時：上一次檢查的本地時間 (0 = 還沒檢查過)
    bool frameOn;              // 顯示縮放邊框中 (Ctrl)
    int szEdge;                // 拖曳中的控制點 (0 = 沒有在拖曳)
    POINT szPt;                // 開始拖曳時的滑鼠位置
    RECT szRect;               // 開始拖曳時的視窗範圍
    int szStart;               // 開始拖曳時的大小數值
    int szStartFrameW;         // 開始拖曳時的外框粗細
    HWND tipHwnd;              // 指針時鐘按住 Ctrl 時的尺寸提示
    int drawW, drawH;          // 最近一次畫出的視窗大小
    RECT sbTrack, sbThumb;     // 分段捲軸的軌道 / 滑塊 (視窗座標)，沒有顯示捲軸時是空的
    int alarmKind;             // 提示中：0 = 無、1 = 預先提醒、2 = 結束
    int msgKind;               // 訊息視窗顯示的是哪一種 (1 = 預先提醒、2 = 結束)
    bool alarm, msgTest, sndTest, msgDrag, posDirty;
    ULONGLONG alarmEnd;            // 提示結束的時間 (GetTickCount64)，0 = 手動關閉
    int hot, down;             // 滑鼠移到 / 按下的按鈕 (0 = 無，1 = 開始暫停，2 = 停止，3 = Lap，4 = 設定，5 = 複製分段)
    int nbtn;
    int btnId[5];
    RECT btn[5];
    std::wstring lastSig;
    bool ringing;              // 鬧鐘響了 (到使用者按停止為止，時間文字維持紅色)
    LONGLONG nextFire;         // 鬧鐘下一次響鈴的時刻 (本地時間的 FILETIME 數值)，0 = 尚未計算
    bool passThrough;          // 鎖定位置時，滑鼠在視窗上但不在圖示 / 分段區上：點擊穿透到下面的視窗
    TmrRun() : hwnd(NULL), msgHwnd(NULL), state(0), done(false), miniSuspended(false), accum(0), start(0), cycles(0), preFired(false), lapSeq(0), lapScroll(0), lapHover(false), copiedUntil(0), sbDrag(false), sbDragOff(0), ringing(false), nextFire(0), passThrough(false),
               alarmKind(0), msgKind(2), alarm(false), msgTest(false), sndTest(false), msgDrag(false), posDirty(true), alarmEnd(0),
               hot(0), down(0), nbtn(0) {
        msgTime = -1;
        chimeLast = 0;
        frameOn = false;
        szEdge = 0;
        szStart = drawW = drawH = 0;
        szStartFrameW = 0;
        tipHwnd = NULL;
        szPt.x = szPt.y = 0;
        ZeroMemory(&szRect, sizeof(szRect));
        ZeroMemory(btn, sizeof(btn));
        ZeroMemory(btnId, sizeof(btnId));
        ZeroMemory(&lapRect, sizeof(lapRect));
        ZeroMemory(&sbTrack, sizeof(sbTrack));
        ZeroMemory(&sbThumb, sizeof(sbThumb));
    }
};

static TmrCfg g_tmr[kTmrCount];
static TmrRun g_tmrRun[kTmrCount];
static int g_tmrCount = 1;   // 實際有幾組 (1 ~ kTmrCount)，只處理前 g_tmrCount 組
static CfgStage<TmrCfg, kTmrCount> g_tmrStage;   // 設定視窗的暫存狀態 (見 stage.inl)
static std::mutex g_tmrHotMx;
static std::vector<RECT> g_tmrHot;   // 鎖定位置且顯示中的計時器視窗範圍 (給輸入執行緒的滑鼠勾點)
static HHOOK g_tmrHook = NULL;   // 鎖定位置時的全域滑鼠勾點 (見 TmrMouseHook)
static LRESULT CALLBACK TmrMouseHook(int code, WPARAM wp, LPARAM lp);
static std::vector<int> g_tmrPresetSec;
static bool g_tmrClassReg = false;
static bool g_tmrCtrl = false;     // 目前是否按住 Ctrl (微型化時暫時恢復互動)
static int g_tmrSelReq = -1;       // 從計時器視窗的設定按鈕開啟設定視窗時，要選取的計時器

static void ShowToast(const std::wstring& text);
static void TmrNotifyDlg();   // 通知設定視窗重新載入 (定義在設定視窗的程式裡)

// 指針時鐘的配色：淺色 / 深色 / 高對比 / 米白 (第 5 個選項「自訂」沒有固定顏色)
struct ClkPalette { unsigned frame, bg, tick, num, hand, sec, hub; };
static const ClkPalette& ClkPaletteOf(int k) {
    static const ClkPalette v[4] = {
        { 0x222222u, 0xF4F4F4u, 0x222222u, 0x222222u, 0x222222u, 0xD03030u, 0x222222u },
        { 0xEEEEEEu, 0x1E1E1Eu, 0xEEEEEEu, 0xEEEEEEu, 0xEEEEEEu, 0xFF8C00u, 0xEEEEEEu },
        { 0xFFFFFFu, 0x000000u, 0xFFFFFFu, 0xFFFFFFu, 0xFFFFFFu, 0xFFD400u, 0xFFFFFFu },
        { 0x3A2A1Au, 0xF5ECD7u, 0x3A2A1Au, 0x3A2A1Au, 0x3A2A1Au, 0x8B1A1Au, 0x3A2A1Au },
    };
    return v[std::max(0, std::min(3, k))];
}
static bool ClkMatchesPalette(const TmrCfg& c, int k) {
    const ClkPalette& p = ClkPaletteOf(k);
    return c.clkFrameC == p.frame && c.clkBgC == p.bg && c.clkTickC == p.tick && c.clkNumC == p.num && c.clkHandC == p.hand && c.clkSec == p.sec && c.clkHubC == p.hub;
}
// 各外框形狀的預設粗細 (圓形、圓形粗框、圓角方形、無)
static int ClkFrameDefW(int frame) { return frame == 3 ? 0 : (frame == 1 ? 8 : (frame == 2 ? 4 : 3)); }
// 外框粗細上限 = 錶盤大小的 1/10 (無條件捨去，至少 1)
static int ClkFrameMaxW(int size) { return std::max(1, size / 10); }
// 錶盤大小或外框形狀改變後，讓粗細留在範圍內
static void ClkClampFrame(TmrCfg& c) { c.clkFrameW = (c.clkFrame == 3) ? 0 : std::max(0, std::min(c.clkFrameW, ClkFrameMaxW(c.clkSize))); }

static std::wstring TmrSec(int i) { return IniSec(L"Timer", i); }

// 浮層縮放 (tmr_resize.inl) 與時鐘 (tmr_clock.inl)
static void TmrDrawSizeFrame(Gdiplus::Graphics& g, int W, int H, float s);
static void TmrDrawGear(Gdiplus::Graphics& g, float ix, float iy, float a, int alpha);
static void TmrBlit(int i, HDC screen, HBITMAP dib, int W, int H);
static POINT TmrSizeAnchor(int i, int W, int H);
static int TmrSizeHit(int i, int px, int py);
static LPCWSTR TmrSizeCursor(int edges);
static void TmrSizeBegin(int i, int edges);
static void TmrSizeDrag(int i);
static void TmrSizeEnd(int i);
static void TmrSizeWatch(int i);
static void TmrRender(int i, bool force);
static void TmrClockRender(int i, bool force);
static void TmrClockArm();
static void TmrSizeTipUpdate(int i);
static void TmrSizeTipDestroy(int i);
static void TmrContextMenu(int i);

static LONGLONG TmrNow() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}

static LONGLONG TmrTotal(int i) { return (LONGLONG)((double)g_tmr[i].durSec * g_qpcFreq); }

static LONGLONG TmrElapsed(int i) {
    const TmrRun& r = g_tmrRun[i];
    LONGLONG e = r.accum;
    if (r.state == 1) e += TmrNow() - r.start;
    return e;
}

static std::wstring TmrFmtCs(long long cs) {
    if (cs < 0) cs = 0;
    int h = (int)(cs / 360000);
    int m = (int)(cs / 6000 % 60), s = (int)(cs / 100 % 60), c2 = (int)(cs % 100);
    wchar_t b[48];
    wsprintfW(b, L"%02d:%02d:%02d.%02d", h, m, s, c2);   // 小時超過 99 時自動變成三位數以上
    return b;
}

static long long TmrQpcToCs(LONGLONG q) { return (long long)((double)q * 100.0 / g_qpcFreq); }

// 目前要顯示的時間 (百分之一秒)：倒數 = 剩餘時間 (無條件進位，開始時顯示完整的設定時間)，正計時 = 已經過的時間
static long long TmrCs(int i) {
    const TmrCfg& c = g_tmr[i];
    const TmrRun& r = g_tmrRun[i];
    LONGLONG el = TmrElapsed(i);
    if (c.mode == 1) return TmrQpcToCs(el);
    if (r.done) return 0;
    if (r.state == 0) return (long long)c.durSec * 100;
    LONGLONG rem = TmrTotal(i) - el;
    if (rem < 0) rem = 0;
    return (long long)ceil((double)rem * 100.0 / g_qpcFreq);
}

// "m:ss" / "h:mm:ss" / "ss" -> 秒；格式不對回傳 -1
static int TmrParseDur(const std::wstring& s) {
    long long parts[3] = { 0, 0, 0 };
    int n = 0;
    long long cur = 0;
    bool have = false;
    for (size_t k = 0; k < s.size(); ++k) {
        wchar_t ch = s[k];
        if (ch == L' ') continue;
        if (ch >= L'0' && ch <= L'9') {
            cur = cur * 10 + (ch - L'0');
            have = true;
            if (cur > 100000000LL) return -1;
        } else if (ch == L':') {
            if (!have || n >= 2) return -1;
            parts[n++] = cur;
            cur = 0;
            have = false;
        } else {
            return -1;
        }
    }
    if (!have) return -1;
    parts[n++] = cur;
    long long total = 0;
    for (int k = 0; k < n; ++k) total = total * 60 + parts[k];
    if (total < 1 || total > kTmrMaxSec) return -1;
    return (int)total;
}

static std::wstring TmrFmtPreset(int sec) {
    wchar_t b[32];
    if (sec >= 3600) wsprintfW(b, L"%d:%02d:%02d", sec / 3600, sec / 60 % 60, sec % 60);
    else wsprintfW(b, L"%d:%02d", sec / 60, sec % 60);
    return b;
}

static void TmrLoadPresets() {
    g_tmrPresetSec.clear();
    std::wstring s = g_tmrPresets;
    size_t pos = 0;
    while (pos <= s.size() && g_tmrPresetSec.size() < 5) {
        size_t e = s.find(L',', pos);
        if (e == std::wstring::npos) e = s.size();
        int v = TmrParseDur(s.substr(pos, e - pos));
        if (v > 0) g_tmrPresetSec.push_back(v);
        pos = e + 1;
    }
    if (g_tmrPresetSec.empty()) {
        g_tmrPresetSec.push_back(60);
        g_tmrPresetSec.push_back(300);
        g_tmrPresetSec.push_back(600);
        g_tmrPresetSec.push_back(1800);
        g_tmrPresetSec.push_back(3600);
    }
}

// ---------------------------------------------------------------------------
//  鬧鐘用的時間：本地時間 (GetLocalTime) 轉成 FILETIME 數值 (100 奈秒) 來做加減，不受時區的影響
// ---------------------------------------------------------------------------
static LONGLONG TmrFt(const SYSTEMTIME& st) {
    FILETIME ft;
    if (!SystemTimeToFileTime(&st, &ft)) return 0;
    return ((LONGLONG)ft.dwHighDateTime << 32) | (LONGLONG)ft.dwLowDateTime;
}

static void TmrFtSt(LONGLONG v, SYSTEMTIME& st) {
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)(v & 0xFFFFFFFFLL);
    ft.dwHighDateTime = (DWORD)(v >> 32);
    ZeroMemory(&st, sizeof(st));
    FileTimeToSystemTime(&ft, &st);
}

static LONGLONG TmrLocalNow() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return TmrFt(st);
}

static std::wstring TmrFtToStr(LONGLONG v) {
    if (v <= 0) return L"";
    SYSTEMTIME st;
    TmrFtSt(v, st);
    wchar_t b[40];
    wsprintfW(b, L"%04d-%02d-%02d %02d:%02d:%02d", (int)st.wYear, (int)st.wMonth, (int)st.wDay, (int)st.wHour, (int)st.wMinute, (int)st.wSecond);
    return b;
}

// 依序取出字串裡的整數 (以非數字字元分隔)，最多 n 個；回傳取到幾個
static int TmrParseInts(const std::wstring& s, int* out, int n) {
    int got = 0;
    long cur = 0;
    bool have = false;
    for (size_t k = 0; k <= s.size() && got < n; ++k) {
        wchar_t ch = (k < s.size()) ? s[k] : L' ';
        if (ch >= L'0' && ch <= L'9') {
            cur = cur * 10 + (ch - L'0');
            have = true;
            if (cur > 100000) cur = 100000;
        } else if (have) {
            out[got++] = (int)cur;
            cur = 0;
            have = false;
        }
    }
    return got;
}

static LONGLONG TmrStrToFt(const std::wstring& s) {
    int v[6] = { 0, 0, 0, 0, 0, 0 };
    if (TmrParseInts(s, v, 6) < 6) return 0;
    SYSTEMTIME st;
    ZeroMemory(&st, sizeof(st));
    st.wYear = (WORD)v[0];
    st.wMonth = (WORD)v[1];
    st.wDay = (WORD)v[2];
    st.wHour = (WORD)v[3];
    st.wMinute = (WORD)v[4];
    st.wSecond = (WORD)v[5];
    return TmrFt(st);
}

// 只響一次的鬧鐘 (現實與愛爾琳時間都用「重複」設定；愛爾琳的另一個選項是每個愛爾琳日都響)
static bool TmrAlarmOnce(const TmrCfg& c) { return c.alarmRepeat == 0; }
// 校正秒數 (單位 0.1 秒) 和文字互轉；超過一位的小數捨去
static std::wstring TmrAdjText(int tenths) {
    const int a = tenths < 0 ? -tenths : tenths;
    std::wstring s = (tenths < 0 ? L"-" : L"") + std::to_wstring(a / 10);
    if (a % 10) s += L"." + std::to_wstring(a % 10);
    return s;
}
static int TmrAdjParse(const std::wstring& s, int def) {
    size_t p = 0;
    bool neg = false, any = false;
    while (p < s.size() && s[p] == L' ') ++p;
    if (p < s.size() && (s[p] == L'-' || s[p] == L'+')) neg = (s[p++] == L'-');
    int v = 0;
    for (; p < s.size() && s[p] >= L'0' && s[p] <= L'9'; ++p, any = true) v = std::min(v * 10 + (int)(s[p] - L'0'), 100000);
    v *= 10;
    if (p < s.size() && s[p] == L'.') {
        ++p;
        if (p < s.size() && s[p] >= L'0' && s[p] <= L'9') {
            v += (int)(s[p] - L'0');
            any = true;
        }
        while (p < s.size() && s[p] >= L'0' && s[p] <= L'9') ++p;
    }
    while (p < s.size() && s[p] == L' ') ++p;
    if (!any || p != s.size()) return def;
    return std::max(-kClkAdjustMax, std::min(kClkAdjustMax, neg ? -v : v));
}
// 鬧鐘的預先提醒時間 (FILETIME 單位)；0 = 關閉
static LONGLONG TmrAlarmPre(const TmrCfg& c) { return c.alarmBase == 1 ? (LONGLONG)c.alarmErPre * 10000000LL : (LONGLONG)c.alarmPreMin * 600000000LL; }

static LONGLONG ClkUtcNow();                                   // tmr_clock.inl
static LONGLONG ClkErinnOfDay(LONGLONG utc, int adjustSec);    // tmr_clock.inl
static void TmrClockFree(int i);

// 下一個響鈴時刻 (晚於 now 的第一個符合的時間)；一次性 = 今天或明天，指定星期 = 往後 8 天內符合星期的那天。沒有符合的 (沒勾任何星期) 回傳 0
static LONGLONG TmrAlarmNext(const TmrCfg& c, LONGLONG now) {
    if (c.alarmBase == 1) {   // 愛爾琳時間：距離下一次到點的愛爾琳時間 / 40 = 現實時間
        const LONGLONG day = 864000000000LL;
        const LONGLONG target = ((LONGLONG)c.alarmH * 3600 + (LONGLONG)c.alarmM * 60) * 10000000LL;
        LONGLONG diff = (target - ClkErinnOfDay(ClkUtcNow(), c.clkAdjust) + day) % day;
        LONGLONG real = (diff + 39) / 40;
        if (real < 10000000LL) real += day / 40;   // 剛好是現在 (剛響過)：下一個愛爾琳日
        return now + real;
    }
    SYSTEMTIME st;
    TmrFtSt(now, st);
    st.wHour = 0;
    st.wMinute = 0;
    st.wSecond = 0;
    st.wMilliseconds = 0;
    LONGLONG day0 = TmrFt(st);
    LONGLONG tod = ((LONGLONG)c.alarmH * 3600 + (LONGLONG)c.alarmM * 60 + (LONGLONG)c.alarmS) * 10000000LL;
    for (int d = 0; d < 8; ++d) {
        LONGLONG cand = day0 + (LONGLONG)d * 864000000000LL + tod;
        if (cand <= now) continue;
        if (c.alarmRepeat == 1) {
            SYSTEMTIME cs;
            TmrFtSt(cand, cs);
            if (!((c.alarmDays >> cs.wDayOfWeek) & 1)) continue;
        }
        return cand;
    }
    return 0;
}

// ---------------------------------------------------------------------------
//  設定 (ClientManager.ini 的 [Timer1] ~ [TimerN])
// ---------------------------------------------------------------------------
// "HH:MM" -> 分鐘；格式不對時回傳 def
static int TmrParseHm(const std::wstring& s, int def) {
    size_t p = 0;
    auto num = [&](int& v) -> bool {   // 1 ~ 2 位數字
        const size_t first = p;
        v = 0;
        while (p < s.size() && p - first < 2 && s[p] >= L'0' && s[p] <= L'9') v = v * 10 + (int)(s[p++] - L'0');
        return p > first;
    };
    int h = 0, m = 0;
    if (!num(h)) return def;
    if (p < s.size() && (s[p] == L':' || s[p] == L'\xFF1A')) {   // 半形或全形冒號
        ++p;
        if (!num(m)) return def;
    }
    if (p != s.size() || h > 23 || m > 59) return def;
    return h * 60 + m;
}
static std::wstring TmrHm(int minutes) {
    wchar_t b[16];
    wsprintfW(b, L"%02d:%02d", minutes / 60 % 24, minutes % 60);
    return b;
}

static void TmrLoadChime(const std::wstring& s, TmrChime& h) {
    h.on = IniIntS(s, L"Chime", 0, 0, 1) != 0;
    h.half = IniIntS(s, L"ChimeHalf", 0, 0, 1) != 0;
    h.type = IniIntS(s, L"ChimeType", 0, 0, 2);
    h.vol = IniIntS(s, L"ChimeVolume", 100, 10, 100);
    h.from = TmrParseHm(IniStrS(s, L"ChimeFrom", 16), h.from) / 30 * 30;   // 選單以半小時為單位；往前對齊後報時行為不變
    h.to = TmrParseHm(IniStrS(s, L"ChimeTo", 16), h.to) / 30 * 30;
    h.gap = IniIntS(s, L"ChimeBellGap", 2000, 500, 10000);
    if (IniHasS(s, L"ChimeBell")) h.bell = IniStrS(s, L"ChimeBell", 1024);
    if (IniHasS(s, L"ChimeSound")) h.def = IniStrS(s, L"ChimeSound", 1024);
    h.text = IniStrS(s, L"ChimeText", 256);
    h.halfText = IniStrS(s, L"ChimeHalfText", 256);
    h.voice = IniStrS(s, L"ChimeVoice", 512);
    h.rate = IniIntS(s, L"ChimeRate", 0, -2, 5);
    h.rules.clear();
    for (int k = 0; k < kChimeRules; ++k) {
        wchar_t key[24];
        wsprintfW(key, L"ChimeRule%d", k + 1);
        const std::wstring v = IniStrS(s, key, 1100);
        const size_t bar = v.find(L'|'), dash = v.find(L'-');
        if (bar == std::wstring::npos || dash == std::wstring::npos || dash > bar) continue;
        TmrRule r;
        r.from = TmrParseHm(v.substr(0, dash), -1);
        r.to = TmrParseHm(v.substr(dash + 1, bar - dash - 1), -1);
        r.sound = v.substr(bar + 1);
        if (r.from < 0 || r.to < 0) continue;
        r.from = r.from / 30 * 30;
        r.to = r.to / 30 * 30;
        h.rules.push_back(r);
    }
}

static void TmrSaveChime(const std::wstring& s, const TmrChime& h) {
    SaveIntS(s, L"Chime", h.on ? 1 : 0);
    SaveIntS(s, L"ChimeHalf", h.half ? 1 : 0);
    SaveIntS(s, L"ChimeType", h.type);
    SaveIntS(s, L"ChimeVolume", h.vol);
    SaveStringS(s, L"ChimeFrom", TmrHm(h.from));
    SaveStringS(s, L"ChimeTo", TmrHm(h.to));
    SaveIntS(s, L"ChimeBellGap", h.gap);
    SaveStringS(s, L"ChimeBell", h.bell);
    SaveStringS(s, L"ChimeSound", h.def);
    SaveStringS(s, L"ChimeText", h.text);
    SaveStringS(s, L"ChimeHalfText", h.halfText);
    SaveStringS(s, L"ChimeVoice", h.voice);
    SaveIntS(s, L"ChimeRate", h.rate);
    for (int k = 0; k < kChimeRules; ++k) {
        wchar_t key[24];
        wsprintfW(key, L"ChimeRule%d", k + 1);
        std::wstring v;
        if (k < (int)h.rules.size()) v = TmrHm(h.rules[(size_t)k].from) + L"-" + TmrHm(h.rules[(size_t)k].to) + L"|" + h.rules[(size_t)k].sound;
        SaveStringS(s, key, v);
    }
}

static void TmrSetDefaults(int i) {
    TmrCfg& c = g_tmr[i];
    c.uid = ++g_cfgUid;
    c.enabled = true;
    c.locked = false;
    c.fgOnly = false;
    c.mini = false;
    c.notifyEach = true;
    c.mode = 0;
    c.durSec = 300;
    c.runMode = 0;
    c.repeatMax = 0;
    c.preSec = 0;
    c.preFlash = 3;
    c.fontPt = 14;
    c.clkStyle = 0;
    c.clkTime = 0;
    c.clkAdjust = 0;
    c.showGear = true;
    c.clkTimeFmt = 2;    // 09:05:08
    c.clkDateFmt = 0;    // 不顯示
    c.clkWeekFmt = 0;
    c.clkDec = 0;
    c.clkSmooth = false;
    c.clkSize = 160;
    c.clkFrame = 0;      // 預設造型：簡約
    c.clkTicks = 1;
    c.clkNums = 3;
    c.clkHands = 0;
    c.clkColors = 0;
    c.clkHub = true;
    c.clkSec = 0xD03030u;
    c.clkFrameC = c.clkTickC = c.clkNumC = c.clkHandC = c.clkHubC = 0x222222u;
    c.clkBgC = 0xF4F4F4u;
    c.clkFrameW = 3;
    c.clkBgType = kClkBgSolid;
    c.clkImage.clear();
    c.clkShowSec = true;
    c.clkDatePos = 0;
    c.alarmBase = 0;
    c.alarmErPre = 0;
    c.chime.on = c.chime.half = false;
    c.chime.type = 0;
    c.chime.vol = 100;
    c.chime.from = 8 * 60;
    c.chime.to = 21 * 60;
    c.chime.gap = 2000;
    c.chime.bell = L"builtin:g1";
    c.chime.def = L"builtin:tara";
    c.chime.text = T(S_CHM_DEF_TEXT);
    c.chime.halfText = T(S_CHM_DEF_TEXT);
    c.chime.voice.clear();
    c.chime.rate = 0;
    c.chime.rules.clear();
    c.bgTransp = 20;
    c.x = 20;
    c.y = 120 + i * 56;
    c.name.clear();
    c.monitor.clear();
    c.preMsg.clear();
    c.msg = T(S_TMR_DEFAULT_MSG);
    c.msgFont = L"Segoe UI";
    c.msgMonitor.clear();
    c.msgPos = 0;
    c.msgX = 400;
    c.msgY = 200;
    c.msgSize = 14;
    c.msgOutline = 1;
    c.msgOpacity = 100;
    c.msgDurSec = 5;
    c.msgText = 0xFFFFFFu;
    c.msgOutlineC = 0x000000u;
    c.msgBg = 0x1E1E1Eu;
    c.alarmH = 8;
    c.alarmM = 0;
    c.alarmS = 0;
    c.alarmRepeat = 0;
    c.alarmDays = 0x7F;
    c.alarmOn = false;
    c.alarmAt = 0;
    c.alarmPreMin = 0;
    for (int k = 0; k < 2; ++k) {
        TmrSnd& s = c.snd[k];
        s.file = true;     // 路徑留空 = 系統提示音
        s.tts = false;
        s.loop = false;
        s.path.clear();
        s.voice.clear();
        s.rate = 0;
        s.volume = 100;
        s.ttsText = T(k == 0 ? S_TMR_DEFAULT_MSG : S_TMR_PRE_DEFAULT_MSG);
    }
}

// 即使值是空白也算「有設定」(訊息文字可以刻意留空)
static bool TmrIniHasRaw(const std::wstring& sec, const wchar_t* key) {
    wchar_t b[4];
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"\x01", b, 4, g_iniPath.c_str());
    return !(b[0] == 1 && b[1] == 0);
}

static void TmrLoadSettings() {
    g_tmrMaster = IniBool(L"TimerMaster", 0);
    {
        wchar_t pb[200];
        pb[0] = 0;
        GetPrivateProfileStringW(L"Settings", L"TimerPresets", L"1:00,5:00,10:00,30:00,1:00:00", pb, 200, g_iniPath.c_str());
        g_tmrPresets = pb;
        TmrLoadPresets();
    }
    g_tmrCount = std::max(1, std::min(kTmrCount, (int)GetPrivateProfileIntW(L"Settings", L"TimerCount", 1, g_iniPath.c_str())));
    for (int i = g_tmrCount; i < kTmrCount; ++i) TmrSetDefaults(i);   // 沒有用到的組別
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrSetDefaults(i);
        TmrCfg& c = g_tmr[i];
        std::wstring s = TmrSec(i);
        c.enabled = IniIntS(s, L"Enabled", c.enabled ? 1 : 0, 0, 1) != 0;
        c.locked = IniIntS(s, L"Locked", 0, 0, 1) != 0;
        c.fgOnly = IniIntS(s, L"FgOnly", 0, 0, 1) != 0;
        c.name = IniStrS(s, L"Name", 40);
        c.mode = IniIntS(s, L"Mode", 0, 0, 3);
        c.durSec = IniIntS(s, L"Duration", 300, 1, kTmrMaxSec);
        c.runMode = IniIntS(s, L"RunMode", 0, 0, 1);
        c.repeatMax = IniIntS(s, L"RepeatMax", 0, 0, 9999);
        c.notifyEach = IniIntS(s, L"NotifyEach", 1, 0, 1) != 0;
        c.preSec = IniIntS(s, L"PreAlert", 0, 0, 3600);
        c.preFlash = IniIntS(s, L"PreFlash", 3, 0, 3600);
        c.preMsg = IniStrS(s, L"PreMessage", 200);
        c.fontPt = IniIntS(s, L"FontSize", 14, kTmrFontMin, kTmrFontMax);
        c.clkStyle = IniIntS(s, L"ClockStyle", 0, 0, 1);
        c.clkTime = IniIntS(s, L"ClockTime", 0, 0, 1);
        c.clkAdjust = TmrAdjParse(IniStrS(s, L"ErinnAdjust", 16), 0);   // 秒，可為負數，一位小數
        c.showGear = IniIntS(s, L"ShowGear", 1, 0, 1) != 0;
        c.clkTimeFmt = IniIntS(s, L"ClockTimeFormat", 2, 0, kClkTimeFmts - 1);
        c.clkDateFmt = IniIntS(s, L"ClockDateFormat", 0, 0, kClkDateFmts - 1);
        c.clkWeekFmt = IniIntS(s, L"ClockWeekFormat", 0, 0, kClkWeekFmts - 1);
        c.clkDec = IniIntS(s, L"ClockDecimals", 0, 0, 2);
        c.clkSmooth = IniIntS(s, L"ClockSmooth", 0, 0, 1) != 0;
        c.clkSize = IniIntS(s, L"ClockSize", 160, kClkSizeMin, kClkSizeMax);
        c.clkFrame = IniIntS(s, L"ClockFrame", c.clkFrame, 0, 3);
        c.clkTicks = IniIntS(s, L"ClockTicks", c.clkTicks, 0, 3);
        c.clkNums = IniIntS(s, L"ClockNumbers", c.clkNums, 0, 3);
        c.clkHands = IniIntS(s, L"ClockHands", c.clkHands, 0, 3);
        c.clkColors = IniIntS(s, L"ClockColors", c.clkColors, 0, 4);
        c.clkHub = IniIntS(s, L"ClockHub", 1, 0, 1) != 0;
        {   // 舊設定沒有的部位顏色與外框粗細：照原本的配色與外框形狀推算，外觀維持不變
            const unsigned savedSec = ParseHexColor(IniStrS(s, L"ClockSecondColor", 16), c.clkSec);
            const bool hasSec = !IniStrS(s, L"ClockSecondColor", 16).empty();
            const ClkPalette& p = ClkPaletteOf(c.clkColors < 4 ? c.clkColors : 0);
            auto col = [&](const wchar_t* key, unsigned def) { return ParseHexColor(IniStrS(s, key, 16), def); };
            c.clkSec = hasSec ? savedSec : p.sec;
            c.clkFrameC = col(L"ClockFrameColor", p.frame);
            c.clkBgC = col(L"ClockBackColor", p.bg);
            c.clkTickC = col(L"ClockTickColor", p.tick);
            c.clkNumC = col(L"ClockNumberColor", p.num);
            c.clkHandC = col(L"ClockHandColor", p.hand);
            c.clkHubC = col(L"ClockHubColor", p.hub);
            c.clkFrameW = IniIntS(s, L"ClockFrameWidth", ClkFrameDefW(c.clkFrame), 0, kClkSizeMax / 10);
            c.clkBgType = IniIntS(s, L"ClockBackground", kClkBgSolid, 0, kClkBgNone);
            c.clkImage = IniStrS(s, L"ClockImage", 1000);
            c.clkShowSec = IniIntS(s, L"ClockShowSecond", 1, 0, 1) != 0;
            if (c.clkColors < 4 && !ClkMatchesPalette(c, c.clkColors)) c.clkColors = 4;   // 有顏色和配色不同 = 自訂
        }
        c.clkDatePos = IniIntS(s, L"ClockDatePos", 0, 0, 1);
        c.alarmBase = IniIntS(s, L"AlarmErinn", 0, 0, 1);
        c.alarmErPre = IniIntS(s, L"AlarmErinnPreSec", 0, 0, 2000);
        ClkClampFrame(c);
        TmrLoadChime(s, c.chime);
        c.bgTransp = IniIntS(s, L"BgTransparency", 20, 0, 100);
        c.mini = IniIntS(s, L"Mini", 0, 0, 1) != 0;
        c.monitor = IniStrS(s, L"Monitor", 60);
        c.x = IniIntS(s, L"X", c.x, -100000, 100000);
        c.y = IniIntS(s, L"Y", c.y, -100000, 100000);
        if (TmrIniHasRaw(s, L"Message")) c.msg = IniStrS(s, L"Message", 200);
        c.msgPos = IniIntS(s, L"MsgPos", 0, 0, 2);
        c.msgMonitor = IniStrS(s, L"MsgMonitor", 60);
        c.msgX = IniIntS(s, L"MsgX", c.msgX, -100000, 100000);
        c.msgY = IniIntS(s, L"MsgY", c.msgY, -100000, 100000);
        std::wstring face = IniStrS(s, L"MsgFont", 60);
        if (!face.empty()) c.msgFont = face;
        c.msgSize = IniIntS(s, L"MsgSize", 14, 8, 200);
        c.msgText = ParseHexColor(IniStrS(s, L"MsgTextColor", 16), c.msgText);
        c.msgOutline = IniIntS(s, L"MsgOutline", 1, 0, 2);
        c.msgOutlineC = ParseHexColor(IniStrS(s, L"MsgOutlineColor", 16), c.msgOutlineC);
        c.msgBg = ParseHexColor(IniStrS(s, L"MsgBgColor", 16), c.msgBg);
        c.msgOpacity = IniIntS(s, L"MsgOpacity", 100, 20, 100);
        c.msgDurSec = IniIntS(s, L"MsgDuration", 5, 0, 3600);
        {   // 鬧鐘：時間 (HH:MM:SS)、重複、星期 (7 個 0/1，依序是日 一 二 三 四 五 六)、開關、一次性鬧鐘的響鈴時刻
            int hms[3] = { c.alarmH, c.alarmM, c.alarmS };
            TmrParseInts(IniStrS(s, L"AlarmTime", 16), hms, 3);
            c.alarmH = std::max(0, std::min(23, hms[0]));
            c.alarmM = std::max(0, std::min(59, hms[1]));
            c.alarmS = std::max(0, std::min(59, hms[2]));
            c.alarmRepeat = IniIntS(s, L"AlarmRepeat", 0, 0, 1);
            std::wstring dy = IniStrS(s, L"AlarmDays", 16);
            if (dy.size() >= 7) {
                c.alarmDays = 0;
                for (int k = 0; k < 7; ++k) {
                    if (dy[(size_t)k] == L'1') c.alarmDays |= (1 << k);
                }
            }
            c.alarmOn = IniIntS(s, L"AlarmOn", 0, 0, 1) != 0;
            c.alarmAt = TmrStrToFt(IniStrS(s, L"AlarmAt", 32));
                c.alarmPreMin = IniIntS(s, L"AlarmPreMin", 0, 0, 1440);
        }
        for (int k = 0; k < 2; ++k) {   // 結束音效 (SoundFile ...) 與預先提醒音效 (PreSoundFile ...)
            TmrSnd& sn = c.snd[k];
            std::wstring p = (k == 0) ? L"" : L"Pre";
            sn.file = IniIntS(s, (p + L"SoundFile").c_str(), 1, 0, 1) != 0;
            sn.path = IniStrS(s, (p + L"SoundPath").c_str(), 1000);
            sn.tts = IniIntS(s, (p + L"Tts").c_str(), 0, 0, 1) != 0;
            if (TmrIniHasRaw(s, (p + L"TtsText").c_str())) sn.ttsText = IniStrS(s, (p + L"TtsText").c_str(), 200);
            sn.voice = IniStrS(s, (p + L"Voice").c_str(), 260);
            sn.rate = IniIntS(s, (p + L"Rate").c_str(), 0, -2, 5);
            sn.volume = IniIntS(s, (p + L"Volume").c_str(), 100, 0, 100);
            if (k == 0) sn.loop = IniIntS(s, L"Loop", 0, 0, 1) != 0;
        }
    }
}

static void TmrSaveAll(int i) {
    if (g_tmrStage.on) return;   // 暫存中：等「套用 / 確定」
    const TmrCfg& c = g_tmr[i];
    std::wstring s = TmrSec(i);
    SaveIntS(s, L"Enabled", c.enabled ? 1 : 0);
    SaveIntS(s, L"Locked", c.locked ? 1 : 0);
    SaveIntS(s, L"FgOnly", c.fgOnly ? 1 : 0);
    SaveStringS(s, L"Name", c.name);
    SaveIntS(s, L"Mode", c.mode);
    SaveIntS(s, L"Duration", c.durSec);
    SaveIntS(s, L"RunMode", c.runMode);
    SaveIntS(s, L"RepeatMax", c.repeatMax);
    SaveIntS(s, L"NotifyEach", c.notifyEach ? 1 : 0);
    SaveIntS(s, L"PreAlert", c.preSec);
    SaveIntS(s, L"PreFlash", c.preFlash);
    SaveStringS(s, L"PreMessage", c.preMsg);
    SaveIntS(s, L"FontSize", c.fontPt);
    SaveIntS(s, L"ClockStyle", c.clkStyle);
    SaveIntS(s, L"ClockTime", c.clkTime);
    SaveStringS(s, L"ErinnAdjust", TmrAdjText(c.clkAdjust));
    SaveIntS(s, L"ShowGear", c.showGear ? 1 : 0);
    SaveIntS(s, L"ClockTimeFormat", c.clkTimeFmt);
    SaveIntS(s, L"ClockDateFormat", c.clkDateFmt);
    SaveIntS(s, L"ClockWeekFormat", c.clkWeekFmt);
    SaveIntS(s, L"ClockDecimals", c.clkDec);
    SaveIntS(s, L"ClockSmooth", c.clkSmooth ? 1 : 0);
    SaveIntS(s, L"ClockSize", c.clkSize);
    SaveIntS(s, L"ClockFrame", c.clkFrame);
    SaveIntS(s, L"ClockTicks", c.clkTicks);
    SaveIntS(s, L"ClockNumbers", c.clkNums);
    SaveIntS(s, L"ClockHands", c.clkHands);
    SaveIntS(s, L"ClockColors", c.clkColors);
    SaveIntS(s, L"ClockHub", c.clkHub ? 1 : 0);
    SaveStringS(s, L"ClockSecondColor", Hex6(c.clkSec));
    SaveStringS(s, L"ClockFrameColor", Hex6(c.clkFrameC));
    SaveStringS(s, L"ClockBackColor", Hex6(c.clkBgC));
    SaveStringS(s, L"ClockTickColor", Hex6(c.clkTickC));
    SaveStringS(s, L"ClockNumberColor", Hex6(c.clkNumC));
    SaveStringS(s, L"ClockHandColor", Hex6(c.clkHandC));
    SaveStringS(s, L"ClockHubColor", Hex6(c.clkHubC));
    SaveIntS(s, L"ClockFrameWidth", c.clkFrameW);
    SaveIntS(s, L"ClockBackground", c.clkBgType);
    SaveStringS(s, L"ClockImage", c.clkImage);
    SaveIntS(s, L"ClockShowSecond", c.clkShowSec ? 1 : 0);
    SaveIntS(s, L"ClockDatePos", c.clkDatePos);
    SaveIntS(s, L"AlarmErinn", c.alarmBase);
    SaveIntS(s, L"AlarmErinnPreSec", c.alarmErPre);
    TmrSaveChime(s, c.chime);
    SaveIntS(s, L"BgTransparency", c.bgTransp);
    SaveIntS(s, L"Mini", c.mini ? 1 : 0);
    SaveStringS(s, L"Monitor", c.monitor);
    SaveIntS(s, L"X", c.x);
    SaveIntS(s, L"Y", c.y);
    SaveStringS(s, L"Message", c.msg);
    SaveIntS(s, L"MsgPos", c.msgPos);
    SaveStringS(s, L"MsgMonitor", c.msgMonitor);
    SaveIntS(s, L"MsgX", c.msgX);
    SaveIntS(s, L"MsgY", c.msgY);
    SaveStringS(s, L"MsgFont", c.msgFont);
    SaveIntS(s, L"MsgSize", c.msgSize);
    SaveStringS(s, L"MsgTextColor", Hex6(c.msgText));
    SaveIntS(s, L"MsgOutline", c.msgOutline);
    SaveStringS(s, L"MsgOutlineColor", Hex6(c.msgOutlineC));
    SaveStringS(s, L"MsgBgColor", Hex6(c.msgBg));
    SaveIntS(s, L"MsgOpacity", c.msgOpacity);
    SaveIntS(s, L"MsgDuration", c.msgDurSec);
    {
        wchar_t tb[24], db[8];
        wsprintfW(tb, L"%02d:%02d:%02d", c.alarmH, c.alarmM, c.alarmS);
        for (int k = 0; k < 7; ++k) db[k] = (c.alarmDays & (1 << k)) ? L'1' : L'0';
        db[7] = 0;
        SaveStringS(s, L"AlarmTime", tb);
        SaveIntS(s, L"AlarmRepeat", c.alarmRepeat);
        SaveStringS(s, L"AlarmDays", db);
        SaveIntS(s, L"AlarmOn", c.alarmOn ? 1 : 0);
        SaveStringS(s, L"AlarmAt", TmrFtToStr(c.alarmAt));
        SaveIntS(s, L"AlarmPreMin", c.alarmPreMin);
    }
    for (int k = 0; k < 2; ++k) {
        const TmrSnd& sn = c.snd[k];
        std::wstring p = (k == 0) ? L"" : L"Pre";
        SaveIntS(s, (p + L"SoundFile").c_str(), sn.file ? 1 : 0);
        SaveStringS(s, (p + L"SoundPath").c_str(), sn.path);
        SaveIntS(s, (p + L"Tts").c_str(), sn.tts ? 1 : 0);
        SaveStringS(s, (p + L"TtsText").c_str(), sn.ttsText);
        SaveStringS(s, (p + L"Voice").c_str(), sn.voice);
        SaveIntS(s, (p + L"Rate").c_str(), sn.rate);
        SaveIntS(s, (p + L"Volume").c_str(), sn.volume);
        if (k == 0) SaveIntS(s, L"Loop", sn.loop ? 1 : 0);
    }
}

static void TmrSaveGeom(int i) {
    if (g_tmrStage.on) return;
    const TmrCfg& c = g_tmr[i];
    std::wstring s = TmrSec(i);
    SaveStringS(s, L"Monitor", c.monitor);
    SaveIntS(s, L"X", c.x);
    SaveIntS(s, L"Y", c.y);
    SaveStringS(s, L"MsgMonitor", c.msgMonitor);
    SaveIntS(s, L"MsgX", c.msgX);
    SaveIntS(s, L"MsgY", c.msgY);
}

// 設定檔裡還沒有的項目補上完整的預設值 (已經有的不動，保留使用者加的註解)
// ---- 暫存狀態：開關類的操作 (選單 / 連點圖示 / 鈴鐺) 與一次性鬧鐘自動關閉仍立即儲存 ----
static void TmrPersistMaster() {
    g_tmrStage.master = g_tmrMaster;
    SaveInt(L"TimerMaster", g_tmrMaster ? 1 : 0);
}

static void TmrPersistEnabled(int i) {
    if (!g_tmrStage.on) {
        TmrSaveAll(i);
        return;
    }
    int k = g_tmrStage.Find(g_tmr[i].uid);
    if (k < 0) return;
    g_tmrStage.base[k].enabled = g_tmr[i].enabled;
    SaveIntS(TmrSec(k), L"Enabled", g_tmr[i].enabled ? 1 : 0);
}

static void TmrWriteAlarmState(int k) {
    SaveIntS(TmrSec(k), L"AlarmOn", g_tmrStage.base[k].alarmOn ? 1 : 0);
    SaveStringS(TmrSec(k), L"AlarmAt", TmrFtToStr(g_tmrStage.base[k].alarmAt));
}

// 鈴鐺開關：只儲存開關狀態 (時間仍是基準值的時間)
static void TmrPersistBell(int i) {
    if (!g_tmrStage.on) return;   // 沒有暫存時，呼叫端的 TmrSaveAll 已經儲存
    int k = g_tmrStage.Find(g_tmr[i].uid);
    if (k < 0 || g_tmrStage.base[k].mode != 2) return;
    TmrCfg& b = g_tmrStage.base[k];
    b.alarmOn = g_tmr[i].alarmOn;
    b.alarmAt = (b.alarmOn && TmrAlarmOnce(b)) ? TmrAlarmNext(b, TmrLocalNow()) : 0;
    TmrWriteAlarmState(k);
}

// 一次性鬧鐘響完 / 錯過：已儲存的鬧鐘時間和目前相同時，才一併關閉
static void TmrPersistAlarmOff(int i) {
    if (!g_tmrStage.on) {
        TmrSaveAll(i);
        return;
    }
    int k = g_tmrStage.Find(g_tmr[i].uid);
    if (k < 0) return;
    TmrCfg& b = g_tmrStage.base[k];
    const TmrCfg& c = g_tmr[i];
    if (b.mode != 2 || !b.alarmOn || !TmrAlarmOnce(b) || b.alarmH != c.alarmH || b.alarmM != c.alarmM || b.alarmS != c.alarmS) return;
    b.alarmOn = false;
    b.alarmAt = 0;
    TmrWriteAlarmState(k);
}

static void TmrSaveMissing() {
    if (!IniHasS(L"Settings", L"TimerMaster")) SaveInt(L"TimerMaster", g_tmrMaster ? 1 : 0);
    if (!IniHasS(L"Settings", L"TimerPresets")) SaveString(L"TimerPresets", g_tmrPresets);
    if (!IniHasS(L"Settings", L"TimerCount")) SaveInt(L"TimerCount", g_tmrCount);
    for (int i = 0; i < g_tmrCount; ++i) {
        if (!IniHasS(TmrSec(i), L"Enabled")) TmrSaveAll(i);
    }
}

// ---------------------------------------------------------------------------
//  位置 / DPI
// ---------------------------------------------------------------------------
static POINT TmrAbsPos(const std::wstring& mon, int x, int y) {
    RECT rc = MonitorRectByName(mon);   // 螢幕不見 (拔掉) 時退回主螢幕
    POINT p;
    p.x = std::max<LONG>(rc.left, std::min<LONG>(rc.left + x, rc.right - 60));
    p.y = std::max<LONG>(rc.top, std::min<LONG>(rc.top + y, rc.bottom - 30));
    return p;
}

static void TmrSavePosOf(HWND h, std::wstring& mon, int& x, int& y) {
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return;
    HMONITOR hm = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hm, (MONITORINFO*)&mi)) return;
    mon = mi.szDevice;
    x = (int)std::max<LONG>(0, wr.left - mi.rcMonitor.left);
    y = (int)std::max<LONG>(0, wr.top - mi.rcMonitor.top);
}

static void TmrRoundRect(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
    float d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d <= 0.5f) {
        p.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    p.AddArc(x, y, d, d, 180.0f, 90.0f);
    p.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    p.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    p.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    p.CloseFigure();
}

// ---------------------------------------------------------------------------
//  狀態判斷
// ---------------------------------------------------------------------------
// 微型化：設定開啟、計時中、沒有從選單恢復、沒有按住 Ctrl
// 計時中 (倒數 / 碼錶) 或鬧鐘開啟中
static bool TmrActive(int i) {
    return g_tmrRun[i].state == 1 || (g_tmr[i].mode == 2 && g_tmr[i].alarmOn && g_tmrRun[i].hwnd);
}

static bool TmrEffMini(int i) {
    const TmrCfg& c = g_tmr[i];
    const TmrRun& r = g_tmrRun[i];
    return c.mini && TmrActive(i) && !r.miniSuspended && !g_tmrCtrl && !r.ringing;   // 鬧鐘響了要能按停止，所以不微型化
}

static bool TmrAnyMini() {
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if (r.hwnd && g_tmr[i].mini && TmrActive(i) && !r.miniSuspended && !r.ringing) return true;
    }
    return false;
}

static void TmrApplyStyle(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!r.hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(r.hwnd, GWL_EXSTYLE);
    LONG_PTR want = ex;
    if (TmrEffMini(i) || r.passThrough) want |= WS_EX_TRANSPARENT;   // 微型化：整個視窗滑鼠穿透；鎖定位置：非圖示的地方穿透
    else want &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (want != ex) SetWindowLongPtrW(r.hwnd, GWL_EXSTYLE, want);
}

// ---------------------------------------------------------------------------
//  計時器視窗的繪製
// ---------------------------------------------------------------------------
static void CopyTextToClipboard(HWND owner, const std::wstring& text);

static std::wstring TmrLapLine(const std::wstring& label, LONGLONG total, LONGLONG delta) {
    return label + L"  " + TmrFmtCs(TmrQpcToCs(total)) + L"  (+" + TmrFmtCs(TmrQpcToCs(delta)) + L")";
}

static std::wstring TmrLapLabel(int no) {
    wchar_t nb[16];
    wsprintfW(nb, L" %d", no);
    return std::wstring(T(S_TMR_LAP)) + nb;
}

// 複製用的全部分段文字；暫停時最後再加上「最終」的時間，計時中不包含
// 最短 / 最長的分段 (「最終」也一起比較；至少 2 筆且長度不同才有)
static bool TmrLapExtremes(const TmrRun& r, size_t& mn, size_t& mx) {
    size_t cnt = 0;
    mn = mx = 0;
    for (size_t k = 0; k < r.laps.size(); ++k) {
        if (cnt == 0) {
            mn = mx = k;
        } else {
            if (r.laps[k].delta < r.laps[mn].delta) mn = k;
            if (r.laps[k].delta > r.laps[mx].delta) mx = k;
        }
        ++cnt;
    }
    return cnt >= 2 && r.laps[mn].delta != r.laps[mx].delta;
}

static std::wstring TmrLapEntryLabel(const TmrLap& l) {
    return l.isFinal ? std::wstring(T(S_TMR_LAP_FINAL)) : TmrLapLabel(l.no);
}

// 複製用的全部分段文字：最短 / 最長的分段後面加上文字；正計時停止時最後一筆是「最終」
static std::wstring TmrLapsText(int i) {
    const TmrRun& r = g_tmrRun[i];
    size_t mn = 0, mx = 0;
    bool mark = TmrLapExtremes(r, mn, mx);
    std::wstring s;
    for (size_t k = 0; k < r.laps.size(); ++k) {
        std::wstring line = TmrLapLine(TmrLapEntryLabel(r.laps[k]), r.laps[k].total, r.laps[k].delta);
        if (mark && k == mn) line += std::wstring(L"  ") + T(S_TMR_LAP_SHORT);
        else if (mark && k == mx) line += std::wstring(L"  ") + T(S_TMR_LAP_LONG);
        s += line + L"\r\n";
    }
    return s;
}

static void TmrRender(int i, bool force) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (!r.hwnd || !ImgEnsureGdip()) return;
    if (c.mode == 3) {   // 時鐘
        TmrClockRender(i, force);
        return;
    }
    TmrClockFree(i);
    const bool cd = (c.mode == 0);
    const bool sw = (c.mode == 1);   // 正計時 (碼錶)
    const bool al = (c.mode == 2);   // 鬧鐘
    const bool mini = TmrEffMini(i);
    int dpi = WindowDpi(r.hwnd);

    std::wstring timeStr, leftStr;
    double alRemSec = -1.0;   // 鬧鐘：距離下一次響鈴的秒數 (OFF 時為 -1)
    if (al) {
        LONGLONG nowL = TmrLocalNow();
        LONGLONG tgt = c.alarmOn ? r.nextFire : 0;
        if (tgt <= 0) tgt = TmrAlarmNext(c, nowL);   // OFF 時：依設定算出「如果開啟，下一次會在多久後響」
        if (tgt > 0) alRemSec = (double)(tgt - nowL) / 10000000.0;
        long long remInt = (alRemSec >= 0.0) ? (long long)ceil(alRemSec) : -1;
        wchar_t hb[32];
        if (mini && remInt >= 0) {   // 微型化：只顯示剩餘時間
            wsprintfW(hb, L"%02d:%02d:%02d", (int)(remInt / 3600), (int)(remInt / 60 % 60), (int)(remInt % 60));
            timeStr = hb;
        } else {                     // 平常：顯示響鈴時間，後面是「剩 hh:mm:ss」(OFF 時不顯示)
            if (c.alarmBase == 1) wsprintfW(hb, L"%02d:%02d", c.alarmH, c.alarmM);   // 愛爾琳鬧鐘只設定到分
            else wsprintfW(hb, L"%02d:%02d:%02d", c.alarmH, c.alarmM, c.alarmS);
            timeStr = hb;
            if (c.alarmBase == 1) leftStr = T(S_CLK_ERINN_TAG);
            if (remInt >= 0) {
                wsprintfW(hb, L"%02d:%02d:%02d", (int)(remInt / 3600), (int)(remInt / 60 % 60), (int)(remInt % 60));
                if (!leftStr.empty()) leftStr += L"  ";
                leftStr += std::wstring(T(S_TMR_ALARM_LEFT)) + L" " + hb;
            }
        }
    } else {
        timeStr = TmrFmtCs(TmrCs(i));
    }
    // [名稱][-] 或 [+]；倒數有重複次數上限時，後面再加上 [N]：未開始 = 重複次數，開始後 = 還剩幾輪 (不含目前這一輪)，最後一輪 = 0
    std::wstring nameStr, cntStr;   // [名稱] 與 [N]；中間是用繪製的模式圖示 (沙漏 = 倒計時、碼錶 = 正計時、鬧鐘)
    if (!mini) {
        if (!c.name.empty()) nameStr = L"[" + c.name + L"]";
        if (cd && c.runMode == 1 && c.repeatMax > 0) {
            int n = r.done ? 0 : (r.state == 0 ? c.repeatMax : std::max(0, c.repeatMax - r.cycles - 1));
            wchar_t nb[16];
            wsprintfW(nb, L"[%d]", n);
            cntStr = nb;
        }
    }
    // 時間文字的顏色：全部結束後提示中 = 紅、預先提醒範圍內 = 橘 (最後 3 秒紅白閃爍)、暫停 = 灰。
    // 週期性的每一個週期都套用同樣的規則
    unsigned argb = 0xFFFFFFFFu;
    if (r.done || r.ringing) {   // 倒數全部結束 / 鬧鐘響了：維持紅色，直到按開始 / 停止
        argb = 0xFFFF5050u;
    } else if (al) {
        if (!c.alarmOn) {
            argb = 0xFF909090u;   // OFF：灰色
        } else if (TmrAlarmPre(c) > 0 && alRemSec >= 0.0 && alRemSec <= (double)TmrAlarmPre(c) / 10000000.0) {
            argb = 0xFFFFA500u;
            if (c.preFlash > 0 && alRemSec <= (double)c.preFlash && (((int)(alRemSec * 4.0)) % 2) == 0) argb = 0xFFFF4040u;
        }
    } else if (cd && r.state == 1 && c.preSec > 0) {
        double remSec = (double)(TmrTotal(i) - TmrElapsed(i)) / g_qpcFreq;
        if (remSec <= (double)c.preSec) {
            argb = 0xFFFFA500u;
            if (c.preFlash > 0 && remSec <= (double)c.preFlash && remSec >= 0.0 && (((int)(remSec * 4.0)) % 2) == 0) argb = 0xFFFF4040u;
        }
    } else if (r.state == 2) {
        argb = 0xFFBBBBBBu;
    }
    // 碼錶的分段：一次顯示 10 筆，超過時滑鼠移到分段上會出現捲軸，用滑鼠滾輪上下捲動；右下角的複製按鈕複製全部分段
    std::vector<std::wstring> lapLines;
    std::vector<int> lapKind;   // 0 = 一般、1 = 最短 (綠色)、2 = 最長 (紅色)
    size_t lapTotal = r.laps.size();
    int lapFirst = 0;
    size_t minIdx = 0, maxIdx = 0;
    bool lapColor = false;
    if (!mini && sw) lapColor = TmrLapExtremes(r, minIdx, maxIdx);
    if (!mini && sw && lapTotal > 0) {
        int maxS = lapTotal > 10 ? (int)lapTotal - 10 : 0;
        r.lapScroll = std::max(0, std::min(maxS, r.lapScroll));
        lapFirst = r.lapScroll;
        size_t to = std::min(lapTotal, (size_t)lapFirst + 10);
        for (size_t k = (size_t)lapFirst; k < to; ++k) {
            lapLines.push_back(TmrLapLine(TmrLapEntryLabel(r.laps[k]), r.laps[k].total, r.laps[k].delta));
            lapKind.push_back(!lapColor ? 0 : (k == minIdx ? 1 : (k == maxIdx ? 2 : 0)));
        }
    }
    const bool hasCopy = !lapLines.empty();
    const bool showBar = hasCopy && lapTotal > 10 && r.lapHover;
    // 按鈕：開始 / 暫停、停止、(碼錶) Lap、設定
    int ids[4];
    int rowBtn = 0;
    if (!mini) {
        if (al) {                         // 鬧鐘：開關 (鈴鐺)、停止、設定
            ids[rowBtn++] = 8;
            ids[rowBtn++] = 2;
            if (c.showGear) ids[rowBtn++] = 4;
        } else {                          // 倒數：開始 / 暫停、停止；正計時：開始 / 停止、分段 / 重置
            ids[rowBtn++] = 1;
            ids[rowBtn++] = cd ? 2 : 3;
            if (c.showGear) ids[rowBtn++] = 4;
        }
    }
    std::wstring sig = nameStr + L"|" + cntStr + L"|" + timeStr + L"|" + leftStr + L"|";
    for (size_t k = 0; k < lapLines.size(); ++k) sig += lapLines[k] + (lapKind[k] == 1 ? L"\x01\n" : (lapKind[k] == 2 ? L"\x02\n" : L"\n"));
    wchar_t pb[160];
    wsprintfW(pb, L"|%d|%d|%d|%d|%d|%d|%u|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d", dpi, c.fontPt, mini ? 1 : 0, r.state, r.hot, r.down, argb, r.alarm ? 1 : 0, rowBtn, hasCopy ? 1 : 0, lapFirst, showBar ? 1 : 0, r.copiedUntil ? 1 : 0, (c.alarmOn && al) ? 1 : 0, r.ringing ? 1 : 0, c.mode, c.bgTransp);
    sig += pb;
    if (!force && !r.posDirty && sig == r.lastSig) return;
    r.lastSig = sig;

    float s = (float)dpi / 96.0f;
    int fontPx = std::max(9, MulDiv(c.fontPt, dpi, 72));
    Gdiplus::FontFamily ffUser(c.msgFont.c_str());   // 「字型」設定：套用到整個計時器視窗的文字 (找不到時用 Segoe UI)
    Gdiplus::FontFamily ffDef(L"Segoe UI");
    const Gdiplus::FontFamily* ffp = (ffUser.GetLastStatus() == Gdiplus::Ok) ? &ffUser : &ffDef;
    const int boldStyle = ffp->IsStyleAvailable(Gdiplus::FontStyleBold) ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
    Gdiplus::Font font(ffp, (Gdiplus::REAL)fontPx, boldStyle, Gdiplus::UnitPixel);
    Gdiplus::Font lapFont(ffp, (Gdiplus::REAL)std::max(8, fontPx * 3 / 4), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
    fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces | Gdiplus::StringFormatFlagsNoWrap);

    Gdiplus::Bitmap mb(1, 1, PixelFormat32bppARGB);
    Gdiplus::Graphics mg(&mb);
    mg.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    auto measure = [&](const std::wstring& t, const Gdiplus::Font& f) -> float {
        if (t.empty()) return 0.0f;
        Gdiplus::RectF rc;
        mg.MeasureString(t.c_str(), (INT)t.size(), &f, Gdiplus::PointF(0.0f, 0.0f), &fmt, &rc);
        return rc.Width;
    };
    float lineH = font.GetHeight(&mg);
    float smallH = lapFont.GetHeight(&mg);
    // 數字沒有下伸部，字型的行高上方留白比下方多：用實際字形的上下邊界，讓文字在視窗中上下置中
    float inkShift = 0.0f;
    {
        Gdiplus::GraphicsPath ip;
        ip.AddString(L"0", 1, ffp, boldStyle, (Gdiplus::REAL)fontPx, Gdiplus::PointF(0.0f, 0.0f), &fmt);
        Gdiplus::RectF ib;
        ip.GetBounds(&ib);
        if (ib.Height > 1.0f) inkShift = (ib.Y - (lineH - (ib.Y + ib.Height))) / 2.0f;
    }
    // 數字用固定寬度的欄位：時間變動時版面不會左右晃動
    float cellW = 0.0f;
    for (wchar_t d = L'0'; d <= L'9'; ++d) cellW = std::max(cellW, measure(std::wstring(1, d), font));
    float colonW = measure(L":", font), dotW = measure(L".", font);
    float timeW = 0.0f;
    for (size_t k = 0; k < timeStr.size(); ++k) {
        wchar_t ch = timeStr[k];
        timeW += (ch >= L'0' && ch <= L'9') ? cellW : (ch == L':' ? colonW : dotW);
    }

    float pad = (mini ? 4.0f : 6.0f) * s, gap = 8.0f * s, bgap = 4.0f * s;
    float btn = (float)fontPx * 1.15f;
    float cb = smallH;   // 複製按鈕的大小
    float icS = (float)fontPx * 1.0f;   // 模式圖示的大小 (圖案放在這個方框的 6% ~ 94% 之內，上下置中，和文字、數字對齊)
    float nameW = measure(nameStr, font), cntW = measure(cntStr, font);
    float tagW = 0.0f;
    if (!mini) tagW = (nameW > 0.0f ? nameW + 3.0f * s : 0.0f) + icS + (cntW > 0.0f ? 3.0f * s + cntW : 0.0f);
    float xTime = pad + (tagW > 0.0f ? tagW + gap * 0.6f : 0.0f);
    float leftW = measure(leftStr, lapFont);   // 鬧鐘：時間後面的「剩 hh:mm:ss」
    float afterW = leftW > 0.0f ? gap * 0.6f + leftW : 0.0f;
    float width = xTime + timeW + afterW + pad;
    float btnX0 = xTime + timeW + afterW + gap;
    if (rowBtn > 0) width = btnX0 + rowBtn * btn + (rowBtn - 1) * bgap + pad;
    float lapW = 0.0f;
    for (size_t k = 0; k < lapLines.size(); ++k) lapW = std::max(lapW, measure(lapLines[k], lapFont) + pad * 2.0f);
    if (hasCopy) {   // 寬度也考慮最新一筆 (編號最大、最長)，捲動時視窗寬度不會跳動
        lapW = std::max(lapW, measure(TmrLapLine(TmrLapEntryLabel(r.laps.back()), r.laps.back().total, r.laps.back().delta), lapFont) + pad * 2.0f);
        lapW += cb + pad;   // 右下角留出複製按鈕 (與捲軸) 的位置
    }
    width = std::max(width, lapW);
    float rowH = std::max(lineH, rowBtn > 0 ? btn : 0.0f);
    float height = pad + rowH + pad;
    if (!lapLines.empty()) height += smallH * (float)lapLines.size() + pad * 0.5f;
    int W = (int)ceilf(width), H = (int)ceilf(height);
    if (hasCopy) {
        r.lapRect.left = 0;
        r.lapRect.top = (LONG)floorf(pad + rowH + pad * 0.5f);
        r.lapRect.right = W;
        r.lapRect.bottom = H;
    } else {
        ZeroMemory(&r.lapRect, sizeof(r.lapRect));
    }

    HDC screen = GetDC(NULL);
    void* bits = NULL;
    HBITMAP dib = CreateDib32(screen, W, H, &bits);
    if (!dib) {
        ReleaseDC(NULL, screen);
        return;
    }
    ZeroMemory(bits, (size_t)W * (size_t)H * 4);
    r.nbtn = rowBtn + (hasCopy ? 1 : 0);
    ZeroMemory(&r.sbTrack, sizeof(r.sbTrack));
    ZeroMemory(&r.sbThumb, sizeof(r.sbThumb));
    {
        Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        // 半透明深色背景
        {
            Gdiplus::GraphicsPath bgp;
            TmrRoundRect(bgp, 0.0f, 0.0f, (float)W, (float)H, 8.0f * s);
            int bgA = 255 * (100 - std::max(0, std::min(100, c.bgTransp))) / 100;   // 背景透明度
            if (mini) bgA = bgA * 2 / 3;
            Gdiplus::SolidBrush bg(Gdiplus::Color((BYTE)bgA, 30, 30, 30));
            g.FillPath(&bg, &bgp);
        }
        float ty = pad + (rowH - lineH) / 2.0f - inkShift;
        if (!mini) {   // [名稱]、模式圖示、[N]
            Gdiplus::Color gray(255, 190, 190, 190);
            Gdiplus::SolidBrush tb(gray);
            float x = pad;
            if (nameW > 0.0f) {
                g.DrawString(nameStr.c_str(), (INT)nameStr.size(), &font, Gdiplus::PointF(x, ty), &fmt, &tb);
                x += nameW + 3.0f * s;
            }
            float iy0 = pad + (rowH - icS) / 2.0f - icS * 0.06f;
            Gdiplus::Pen ip(gray, std::max(1.2f, icS * 0.075f));
            if (cd) {          // 沙漏：上下橫桿 + 圓弧形的玻璃，上半部的沙多、下半部只有一小堆
                float Lb = x + icS * 0.14f, Rb = x + icS * 0.86f, Lg = x + icS * 0.24f, Rg = x + icS * 0.76f, M0 = x + icS * 0.5f;
                float yT = iy0 + icS * 0.06f, yB = iy0 + icS * 0.94f, barH = icS * 0.03f, mid = iy0 + icS * 0.5f, wv = icS * 0.045f;
                g.FillRectangle(&tb, Lb, yT, Rb - Lb, barH);
                g.FillRectangle(&tb, Lb, yB - barH, Rb - Lb, barH);
                float gt = yT + barH, gb = yB - barH;
                Gdiplus::GraphicsPath topP, botP;
                topP.AddBezier(Lg, gt, Lg, mid - icS * 0.16f, M0 - wv, mid - icS * 0.12f, M0 - wv, mid);
                topP.AddLine(M0 - wv, mid, M0 + wv, mid);
                topP.AddBezier(M0 + wv, mid, M0 + wv, mid - icS * 0.12f, Rg, mid - icS * 0.16f, Rg, gt);
                topP.CloseFigure();
                botP.AddBezier(M0 - wv, mid, M0 - wv, mid + icS * 0.12f, Lg, mid + icS * 0.16f, Lg, gb);
                botP.AddLine(Lg, gb, Rg, gb);
                botP.AddBezier(Rg, gb, Rg, mid + icS * 0.16f, M0 + wv, mid + icS * 0.12f, M0 + wv, mid);
                botP.CloseFigure();
                g.SetClip(Gdiplus::RectF(x, iy0 + icS * 0.26f, icS, icS * 0.24f), Gdiplus::CombineModeReplace);   // 上半部：下面一大段是沙
                g.FillPath(&tb, &topP);
                g.ResetClip();
                const float pileH = icS * 0.12f, pileW = icS * 0.14f;   // 沙堆高度 / 半寬 (原本 0.17 / 0.2)
								Gdiplus::PointF pile[3] = { Gdiplus::PointF(M0, gb - pileH), Gdiplus::PointF(M0 + pileW, gb), Gdiplus::PointF(M0 - pileW, gb) };
                g.FillPolygon(&tb, pile, 3);   // 下半部：底部一小堆沙 (小三角形)
                g.DrawPath(&ip, &topP);
                g.DrawPath(&ip, &botP);
                Gdiplus::Pen sp(gray, std::max(1.0f, icS * 0.04f));
                g.DrawLine(&sp, M0, mid, M0, gb - pileH);   // 往下流的細沙
            } else if (sw) {   // 碼錶 (圈的大小與鬧鐘相同)
                float cx = x + icS * 0.5f, cy = iy0 + icS * 0.6f, rr = icS * 0.34f;
                g.DrawEllipse(&ip, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
                g.FillRectangle(&tb, cx - icS * 0.08f, iy0 + icS * 0.06f, icS * 0.16f, icS * 0.11f);
                g.DrawLine(&ip, cx, cy, cx + rr * 0.6f, cy - rr * 0.6f);
            } else {           // 鬧鐘：圈 + 兩個鈴 + 兩隻腳 (參考鬧鐘 emoji)
                float cx = x + icS * 0.5f, cy = iy0 + icS * 0.56f, rr = icS * 0.34f;
                g.DrawEllipse(&ip, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
                g.DrawLine(&ip, cx, cy, cx, cy - rr * 0.65f);
                g.DrawLine(&ip, cx, cy, cx + rr * 0.45f, cy);
                const float br = icS * 0.17f, off = rr * 1.22f * 0.7071f;   // 鈴的半徑、中心離鐘面中心的水平 / 垂直距離
                g.FillPie(&tb, cx - off - br, cy - off - br, br * 2.0f, br * 2.0f, 135.0f, 180.0f);   // 左鈴：半圓，平的一邊朝向鐘面
                g.FillPie(&tb, cx + off - br, cy - off - br, br * 2.0f, br * 2.0f, 225.0f, 180.0f);   // 右鈴
                g.DrawLine(&ip, cx - rr * 0.62f, cy + rr * 0.8f, cx - rr * 0.9f, cy + rr * 1.14f);   // 左腳
                g.DrawLine(&ip, cx + rr * 0.62f, cy + rr * 0.8f, cx + rr * 0.9f, cy + rr * 1.14f);   // 右腳
            }
            x += icS;
            if (cntW > 0.0f) g.DrawString(cntStr.c_str(), (INT)cntStr.size(), &font, Gdiplus::PointF(x + 3.0f * s, ty), &fmt, &tb);
        }
        {
            Gdiplus::SolidBrush tb((Gdiplus::ARGB)argb);
            float x = xTime;
            for (size_t k = 0; k < timeStr.size(); ++k) {
                wchar_t ch = timeStr[k];
                bool dig = (ch >= L'0' && ch <= L'9');
                float adv = dig ? cellW : (ch == L':' ? colonW : dotW);
                float gw = dig ? measure(std::wstring(1, ch), font) : adv;
                g.DrawString(&ch, 1, &font, Gdiplus::PointF(x + (adv - gw) / 2.0f, ty), &fmt, &tb);
                x += adv;
            }
        }
        if (!leftStr.empty()) {
            Gdiplus::SolidBrush lsb(Gdiplus::Color(255, 175, 175, 175));
            g.DrawString(leftStr.c_str(), (INT)leftStr.size(), &lapFont, Gdiplus::PointF(xTime + timeW + gap * 0.6f, ty + (lineH - smallH) / 2.0f), &fmt, &lsb);
        }
        // 向量繪製的圖示按鈕 (不使用 emoji / 字型符號，不同系統字型下外觀一致)
        for (int k = 0; k < r.nbtn; ++k) {
            bool isCopy = (k >= rowBtn);
            int id = isCopy ? 5 : ids[k];
            float a = isCopy ? cb : btn;
            float bx = isCopy ? (width - pad - cb) : (btnX0 + (float)k * (btn + bgap));
            float by = isCopy ? (height - pad - cb) : (pad + (rowH - btn) / 2.0f);
            r.btnId[k] = id;
            r.btn[k].left = (LONG)floorf(bx);
            r.btn[k].top = (LONG)floorf(by);
            r.btn[k].right = (LONG)ceilf(bx + a);
            r.btn[k].bottom = (LONG)ceilf(by + a);
            const bool inactive = (id == 3 && r.state == 0) || (id == 2 && al && !r.ringing);   // 正計時尚未開始：分段不作用；鬧鐘沒有響：停止不作用 (變淡)
            if (r.hot == id && !inactive) {
                Gdiplus::GraphicsPath hp;
                TmrRoundRect(hp, bx, by, a, a, 4.0f * s);
                Gdiplus::SolidBrush hb(Gdiplus::Color(r.down == id ? 110 : 55, 255, 255, 255));
                g.FillPath(&hb, &hp);
            }
            Gdiplus::SolidBrush ib(Gdiplus::Color(inactive ? 90 : (r.hot == id ? 255 : 225), 255, 255, 255));
            float ix = bx, iy = by;
            if (id == 1) {
                if (r.state == 1) {          // 倒計時 / 正計時、計時中：顯示「暫停」圖示
                    g.FillRectangle(&ib, ix + a * 0.27f, iy + a * 0.2f, a * 0.17f, a * 0.6f);
                    g.FillRectangle(&ib, ix + a * 0.56f, iy + a * 0.2f, a * 0.17f, a * 0.6f);
                } else {              // 停止 / 暫停中：顯示「開始」圖示
                    Gdiplus::PointF pts[3] = { Gdiplus::PointF(ix + a * 0.32f, iy + a * 0.18f), Gdiplus::PointF(ix + a * 0.32f, iy + a * 0.82f), Gdiplus::PointF(ix + a * 0.8f, iy + a * 0.5f) };
                    g.FillPolygon(&ib, pts, 3);
                }
            } else if (id == 2 && al) {   // 鬧鐘的停止：方塊
                g.FillRectangle(&ib, ix + a * 0.27f, iy + a * 0.27f, a * 0.46f, a * 0.46f);
            } else if ((id == 3 && r.state == 2) || (id == 2 && cd)) {   // 重置 (圓形箭頭)：倒計時永遠是重置；正計時停止後
                float rcx = ix + a * 0.5f, rcy = iy + a * 0.52f, rr = a * 0.26f;
                Gdiplus::Pen rp(Gdiplus::Color(r.hot == id ? 255 : 225, 255, 255, 255), std::max(1.5f, a * 0.1f));
                g.DrawArc(&rp, rcx - rr, rcy - rr, rr * 2.0f, rr * 2.0f, -45.0f, 270.0f);
                const float k707 = 0.70710678f;   // 弧線終點 (225 度) 的位置與往前的方向
                float ex = rcx - k707 * rr, ey = rcy - k707 * rr;
                float tx = k707, ty = -k707, nx = k707, ny = k707, hl = a * 0.22f, hw = a * 0.15f;
                Gdiplus::PointF pts[3] = { Gdiplus::PointF(ex + tx * hl, ey + ty * hl), Gdiplus::PointF(ex + nx * hw, ey + ny * hw), Gdiplus::PointF(ex - nx * hw, ey - ny * hw) };
                g.FillPolygon(&ib, pts, 3);
            } else if (id == 3) {     // 正計時、未開始 / 計時中：分段 (旗子)
                g.FillRectangle(&ib, ix + a * 0.28f, iy + a * 0.16f, a * 0.08f, a * 0.68f);
                Gdiplus::PointF pts[3] = { Gdiplus::PointF(ix + a * 0.36f, iy + a * 0.18f), Gdiplus::PointF(ix + a * 0.78f, iy + a * 0.34f), Gdiplus::PointF(ix + a * 0.36f, iy + a * 0.5f) };
                g.FillPolygon(&ib, pts, 3);
            } else if (id == 5) {     // 複製：兩張重疊的紙
                Gdiplus::Pen pen(Gdiplus::Color(r.hot == id ? 255 : 225, 255, 255, 255), std::max(1.0f, a * 0.09f));
                g.DrawRectangle(&pen, ix + a * 0.18f, iy + a * 0.12f, a * 0.42f, a * 0.52f);
                g.FillRectangle(&ib, ix + a * 0.38f, iy + a * 0.34f, a * 0.44f, a * 0.54f);
            } else if (id == 8) {     // 鬧鐘開關：鈴鐺，綠色 = ON、紅色 = OFF
                Gdiplus::SolidBrush& bb = ib;   // 白色鈴鐺；OFF 時加上一條從右上到左下的斜線
                Gdiplus::GraphicsPath bp;
                bp.AddArc(ix + a * 0.26f, iy + a * 0.14f, a * 0.48f, a * 0.5f, 180.0f, 180.0f);
                bp.AddLine(ix + a * 0.74f, iy + a * 0.39f, ix + a * 0.84f, iy + a * 0.72f);
                bp.AddLine(ix + a * 0.84f, iy + a * 0.72f, ix + a * 0.16f, iy + a * 0.72f);
                bp.CloseFigure();
                g.FillPath(&bb, &bp);
                g.FillEllipse(&bb, ix + a * 0.42f, iy + a * 0.75f, a * 0.16f, a * 0.14f);   // 鈴舌
                g.FillEllipse(&bb, ix + a * 0.45f, iy + a * 0.06f, a * 0.1f, a * 0.1f);      // 頂端的圓點
                if (!c.alarmOn) {   // 先畫一條較粗的深色線，斜線才不會和鈴鐺糊在一起
                    Gdiplus::Pen sp1(Gdiplus::Color(255, 30, 30, 30), std::max(3.0f, a * 0.2f));
                    Gdiplus::Pen sp2(Gdiplus::Color(255, 255, 255, 255), std::max(1.5f, a * 0.09f));
                    g.DrawLine(&sp1, ix + a * 0.88f, iy + a * 0.1f, ix + a * 0.12f, iy + a * 0.9f);
                    g.DrawLine(&sp2, ix + a * 0.88f, iy + a * 0.1f, ix + a * 0.12f, iy + a * 0.9f);
                }
            } else {                  // 設定：齒輪
                TmrDrawGear(g, ix, iy, a, r.hot == id ? 255 : 225);
            }
        }
        if (!lapLines.empty()) {
            Gdiplus::SolidBrush lb(Gdiplus::Color(255, 205, 205, 205));
            Gdiplus::SolidBrush lbGreen(Gdiplus::Color(255, 110, 230, 110));   // 最短的分段
            Gdiplus::SolidBrush lbRed(Gdiplus::Color(255, 255, 90, 90));       // 最長的分段
            float ly = pad + rowH + pad * 0.5f;
            for (size_t k = 0; k < lapLines.size(); ++k) {
                const Gdiplus::Brush* br = (lapKind[k] == 1) ? (const Gdiplus::Brush*)&lbGreen : (lapKind[k] == 2 ? (const Gdiplus::Brush*)&lbRed : (const Gdiplus::Brush*)&lb);
                g.DrawString(lapLines[k].c_str(), (INT)lapLines[k].size(), &lapFont, Gdiplus::PointF(pad, ly), &fmt, br);
                ly += smallH;
            }
        }
        if (showBar) {   // 捲軸 (在複製按鈕上方)
            float sbw = std::max(5.0f, 6.0f * s);
            float sx = width - pad - cb / 2.0f - sbw / 2.0f;
            float ty0 = pad + rowH + pad * 0.5f, ty1 = height - pad - cb - 3.0f * s;
            float th = ty1 - ty0;
            if (th > 12.0f) {
                Gdiplus::GraphicsPath tp;
                TmrRoundRect(tp, sx, ty0, sbw, th, sbw / 2.0f);
                Gdiplus::SolidBrush trb(Gdiplus::Color(70, 255, 255, 255));
                g.FillPath(&trb, &tp);
                float thumbH = std::max(8.0f * s, th * 10.0f / (float)lapTotal);
                float maxS = (float)(lapTotal - 10);
                float thumbY = ty0 + (th - thumbH) * (float)lapFirst / maxS;
                Gdiplus::GraphicsPath thp;
                TmrRoundRect(thp, sx, thumbY, sbw, thumbH, sbw / 2.0f);
                Gdiplus::SolidBrush thb(Gdiplus::Color(200, 255, 255, 255));
                g.FillPath(&thb, &thp);
                r.sbTrack.left = (LONG)floorf(sx);
                r.sbTrack.top = (LONG)floorf(ty0);
                r.sbTrack.right = (LONG)ceilf(sx + sbw);
                r.sbTrack.bottom = (LONG)ceilf(ty0 + th);
                r.sbThumb.left = r.sbTrack.left;
                r.sbThumb.top = (LONG)floorf(thumbY);
                r.sbThumb.right = r.sbTrack.right;
                r.sbThumb.bottom = (LONG)ceilf(thumbY + thumbH);
            }
        }
        if (hasCopy && r.copiedUntil) {   // 按下複製後，在複製按鈕旁短暫顯示「已複製」
            std::wstring ct = T(S_TMR_LAP_COPIED);
            float cw = measure(ct, lapFont);
            float pw = cw + 8.0f * s;
            float px = width - pad - cb - 4.0f * s - pw;
            float py = height - pad - cb;
            Gdiplus::GraphicsPath pp;
            TmrRoundRect(pp, px, py, pw, cb, 4.0f * s);
            Gdiplus::SolidBrush pbg(Gdiplus::Color(240, 35, 85, 50));
            g.FillPath(&pbg, &pp);
            Gdiplus::SolidBrush ptx(Gdiplus::Color(255, 170, 255, 170));
            g.DrawString(ct.c_str(), (INT)ct.size(), &lapFont, Gdiplus::PointF(px + 4.0f * s, py), &fmt, &ptx);
        }
        if (r.frameOn) TmrDrawSizeFrame(g, W, H, s);
        g.Flush(Gdiplus::FlushIntentionSync);
    }
    TmrBlit(i, screen, dib, W, H);
    DeleteObject(dib);
    ReleaseDC(NULL, screen);
}

// 把畫好的內容送到浮層視窗 (位置：剛建立 / 螢幕改變時依設定；拖曳縮放中固定住對邊)
static void TmrBlit(int i, HDC screen, HBITMAP dib, int W, int H) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, dib);
    POINT ptSrc;
    ptSrc.x = 0;
    ptSrc.y = 0;
    SIZE size;
    size.cx = W;
    size.cy = H;
    POINT ptDst;
    POINT* pDst = NULL;
    if (r.szEdge) {
        ptDst = TmrSizeAnchor(i, W, H);
        pDst = &ptDst;
    } else if (r.posDirty) {
        ptDst = TmrAbsPos(c.monitor, c.x, c.y);
        pDst = &ptDst;
    }
    r.posDirty = false;
    r.drawW = W;
    r.drawH = H;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(r.hwnd, screen, pDst, &size, mem, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    TmrSizeTipUpdate(i);   // 尺寸提示跟著浮層的大小與位置
}

// 齒輪圖示 (設定按鈕)
static void TmrDrawGear(Gdiplus::Graphics& g, float ix, float iy, float a, int alpha) {
    Gdiplus::SolidBrush ib(Gdiplus::Color((BYTE)alpha, 255, 255, 255));
    const int N = 32;
    Gdiplus::PointF gp[N];
    float cx = ix + a * 0.5f, cy = iy + a * 0.5f, ro = a * 0.36f, ri = a * 0.26f;
    for (int q = 0; q < N; ++q) {
        float ang = (float)q * 6.2831853f / (float)N;
        float rad = (((q / 2) % 2) == 0) ? ro : ri;
        gp[q] = Gdiplus::PointF(cx + rad * cosf(ang), cy + rad * sinf(ang));
    }
    Gdiplus::GraphicsPath path;
    path.AddPolygon(gp, N);
    path.AddEllipse(cx - a * 0.11f, cy - a * 0.11f, a * 0.22f, a * 0.22f);   // 中間的孔 (預設的填滿模式會挖空)
    g.FillPath(&ib, &path);
}

static int TmrHit(int i, int px, int py) {
    const TmrRun& r = g_tmrRun[i];
    POINT p;
    p.x = px;
    p.y = py;
    for (int k = 0; k < r.nbtn; ++k) {
        if (PtInRect(&r.btn[k], p)) return r.btnId[k];
    }
    return 0;
}

// ---------------------------------------------------------------------------
//  結束通知 (訊息)：獨立的置頂視窗，預設跟隨計時器視窗下方，也可以放在自訂的螢幕位置
// ---------------------------------------------------------------------------
static void TmrStopAlarm(int i);

static void TmrReplaceAll(std::wstring& s, const wchar_t* key, const std::wstring& val) {
    const size_t n = wcslen(key);
    for (size_t p = s.find(key); p != std::wstring::npos; p = s.find(key, p + val.size())) s.replace(p, n, val);
}
// {H} = 24 小時制、{h} = 12 小時制、{M} = 分、{S} = 秒 (分、秒補成兩位)、{AMPM} = 上午 / 下午
static void TmrExpandTime(std::wstring& s, int secOfDay) {
    const int hour = secOfDay / 3600 % 24;
    wchar_t mm[8], ss[8];
    wsprintfW(mm, L"%02d", secOfDay / 60 % 60);
    wsprintfW(ss, L"%02d", secOfDay % 60);
    TmrReplaceAll(s, L"{H}", std::to_wstring(hour));
    TmrReplaceAll(s, L"{h}", std::to_wstring((hour % 12) ? (hour % 12) : 12));
    TmrReplaceAll(s, L"{M}", mm);
    TmrReplaceAll(s, L"{S}", ss);
    TmrReplaceAll(s, L"{AMPM}", T(hour < 12 ? S_CLK_AM : S_CLK_PM));
}
// 現在的時刻 (一天中的秒數)；愛爾琳鬧鐘用愛爾琳時間
static int TmrNowSec(int i) {
    if (g_tmr[i].mode == 2 && g_tmr[i].alarmBase == 1) return (int)(ClkErinnOfDay(ClkUtcNow(), g_tmr[i].clkAdjust) / 10000000LL);
    SYSTEMTIME st;
    GetLocalTime(&st);
    return st.wHour * 3600 + st.wMinute * 60 + st.wSecond;
}
// 訊息與朗讀內容用「現在」的時刻帶入
static std::wstring TmrExpandNow(int i, std::wstring s) {
    if (s.find(L'{') != std::wstring::npos) TmrExpandTime(s, TmrNowSec(i));
    return s;
}

static std::wstring TmrMsgText(int i) {
    std::wstring t = (g_tmrRun[i].msgKind == 1) ? g_tmr[i].preMsg : g_tmr[i].msg;   // 預先提醒 / 結束通知各自的訊息
    while (!t.empty() && (t.back() == L' ' || t.back() == L'\r' || t.back() == L'\n')) t.pop_back();
    size_t k = 0;
    while (k < t.size() && t[k] == L' ') ++k;
    t = t.substr(k);
    if (g_tmrRun[i].msgTime >= 0) TmrExpandTime(t, g_tmrRun[i].msgTime);   // 訊息出現時的時刻 (顯示期間不跟著變)
    return t;
}

static void TmrPlaceMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (!r.msgHwnd) return;
    RECT mr;
    if (!GetWindowRect(r.msgHwnd, &mr)) return;
    int w = mr.right - mr.left, h = mr.bottom - mr.top;
    POINT p;
    if (c.msgPos == 2) {
        p = TmrAbsPos(c.msgMonitor, c.msgX, c.msgY);
    } else {   // 跟隨計時器視窗：0 = 下方、1 = 右方
        bool right = (c.msgPos == 1);
        int dpi = WindowDpi(r.msgHwnd);
        int gapPx = MulDiv(2, dpi, 96);
        RECT tr;
        bool haveT = (r.hwnd != NULL) && GetWindowRect(r.hwnd, &tr);
        if (haveT) {
            p.x = right ? tr.right + gapPx : tr.left;
            p.y = right ? tr.top : tr.bottom + gapPx;
        } else {   // 計時器視窗不存在 (例如只是測試)：放在預設位置的旁邊
            POINT b = TmrAbsPos(c.monitor, c.x, c.y);
            p.x = b.x + (right ? MulDiv(160, dpi, 96) : 0);
            p.y = b.y + (right ? 0 : MulDiv(40, dpi, 96));
        }
        POINT q = p;
        HMONITOR hm = MonitorFromPoint(q, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(hm, &mi)) {
            if (right && haveT && p.x + w > mi.rcMonitor.right) p.x = tr.left - w - gapPx;   // 右方放不下：改放在計時器視窗左方
            if (p.x + w > mi.rcMonitor.right) p.x = mi.rcMonitor.right - w;
            if (p.x < mi.rcMonitor.left) p.x = mi.rcMonitor.left;
            if (!right && haveT && p.y + h > mi.rcMonitor.bottom) p.y = tr.top - h - gapPx;   // 下方放不下：改放在計時器視窗上方
            if (p.y + h > mi.rcMonitor.bottom) p.y = mi.rcMonitor.bottom - h;
            if (p.y < mi.rcMonitor.top) p.y = mi.rcMonitor.top;
        }
    }
    SetWindowPos(r.msgHwnd, HWND_TOPMOST, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

static void TmrRenderMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (!r.msgHwnd || !ImgEnsureGdip()) return;
    std::wstring text = TmrMsgText(i);
    if (text.empty()) return;
    int dpi = WindowDpi(r.msgHwnd);
    int fontPx = std::max(10, MulDiv(c.msgSize, dpi, 72));
    Gdiplus::FontFamily* ff = new Gdiplus::FontFamily(c.msgFont.c_str());
    if (ff->GetLastStatus() != Gdiplus::Ok) {
        delete ff;
        ff = new Gdiplus::FontFamily(L"Segoe UI");
    }
    int style = ff->IsStyleAvailable(Gdiplus::FontStyleBold) ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
    Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
    fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces | Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::GraphicsPath path;
    path.AddString(text.c_str(), (INT)text.size(), ff, style, (Gdiplus::REAL)fontPx, Gdiplus::PointF(0.0f, 0.0f), &fmt);
    delete ff;
    Gdiplus::RectF tb;
    path.GetBounds(&tb);
    float ol = (c.msgOutline == 0) ? 0.0f : (c.msgOutline == 1 ? std::max(1.0f, fontPx / 16.0f) : std::max(2.0f, fontPx / 8.0f));
    float pad = fontPx * 0.45f + ol;
    int W = (int)ceilf(tb.Width + pad * 2.0f), H = (int)ceilf(tb.Height + pad * 2.0f);
    if (W < 8) W = 8;
    if (H < 8) H = 8;
    Gdiplus::Matrix mx;
    mx.Translate(pad - tb.X, pad - tb.Y);
    path.Transform(&mx);

    HDC screen = GetDC(NULL);
    void* bits = NULL;
    HBITMAP dib = CreateDib32(screen, W, H, &bits);
    if (!dib) {
        ReleaseDC(NULL, screen);
        return;
    }
    ZeroMemory(bits, (size_t)W * (size_t)H * 4);
    {
        Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        Gdiplus::GraphicsPath bgp;
        TmrRoundRect(bgp, 0.0f, 0.0f, (float)W, (float)H, fontPx * 0.35f);
        Gdiplus::SolidBrush bg(Gdiplus::Color(225, (BYTE)((c.msgBg >> 16) & 0xFF), (BYTE)((c.msgBg >> 8) & 0xFF), (BYTE)(c.msgBg & 0xFF)));
        g.FillPath(&bg, &bgp);
        if (ol > 0.0f) {
            Gdiplus::Pen pen(Gdiplus::Color(255, (BYTE)((c.msgOutlineC >> 16) & 0xFF), (BYTE)((c.msgOutlineC >> 8) & 0xFF), (BYTE)(c.msgOutlineC & 0xFF)), ol * 2.0f);
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawPath(&pen, &path);
        }
        Gdiplus::SolidBrush fb(Gdiplus::Color(255, (BYTE)((c.msgText >> 16) & 0xFF), (BYTE)((c.msgText >> 8) & 0xFF), (BYTE)(c.msgText & 0xFF)));
        g.FillPath(&fb, &path);
        g.Flush(Gdiplus::FlushIntentionSync);
    }
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, dib);
    POINT ptSrc;
    ptSrc.x = 0;
    ptSrc.y = 0;
    SIZE size;
    size.cx = W;
    size.cy = H;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)(255 * c.msgOpacity / 100);
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(r.msgHwnd, screen, NULL, &size, mem, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(dib);
    ReleaseDC(NULL, screen);
}

static LRESULT CALLBACK TmrMsgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kTmrCount || g_tmrRun[i].msgHwnd != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    switch (msg) {
    case WM_NCHITTEST:
        return c.msgPos == 2 ? HTCAPTION : HTCLIENT;   // 自訂位置：可以拖曳
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (c.msgPos == 2) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32646)));   // IDC_SIZEALL
            return TRUE;
        }
        break;
    case WM_ENTERSIZEMOVE:
        r.msgDrag = true;   // 拖曳期間不會自動消失
        return 0;
    case WM_EXITSIZEMOVE:
        r.msgDrag = false;
        if (c.msgPos == 2) {
            TmrSavePosOf(hwnd, c.msgMonitor, c.msgX, c.msgY);
            TmrSaveGeom(i);
        }
        if (r.alarmEnd && c.msgDurSec > 0) r.alarmEnd = GetTickCount64() + (ULONGLONG)c.msgDurSec * 1000;
        return 0;
    case WM_RBUTTONUP:
    case WM_NCRBUTTONUP:
        TmrStopAlarm(i);   // 按滑鼠右鍵關閉訊息 (同時停止音效)
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void TmrShowMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    r.msgTime = TmrNowSec(i);
    if (TmrMsgText(i).empty() || !ImgEnsureGdip()) return;
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = TmrMsgProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerTimerMsg";
        RegisterClassExW(&wc);
        reg = true;
    }
    if (!r.msgHwnd) {
        DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        HWND h = CreateWindowExW(ex, L"MabinogiClientManagerTimerMsg", L"ClientManagerTimerMsg", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, (LPVOID)(INT_PTR)(i + 1));
        if (!h) return;
        r.msgHwnd = h;
        ExcludeFromPeek(h);
    }
    TmrRenderMsg(i);
    TmrPlaceMsg(i);
    ShowWindow(r.msgHwnd, SW_SHOWNA);
    SetWindowPos(r.msgHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void TmrHideMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.msgHwnd) {
        DestroyWindow(r.msgHwnd);
        r.msgHwnd = NULL;
        r.msgDrag = false;
    }
}

// ---------------------------------------------------------------------------
//  結束通知 (音效)：檔案用 MCI 播放 (mp3 / wav，選用 ogg / flac)，朗讀用 SAPI
// ---------------------------------------------------------------------------
// 實際的播放在聲音執行緒 (tmr_sound.inl)；這裡只把需要的資料複製過去
// 關閉這一組開啟的音效檔與語音物件：視窗關閉、刪除組別、結束程式時
static void TmrMciClose(int i) {
    SndPost([i] { SndDoClose(i); });
}

static void TmrSoundStop(int i) {
    TmrRun& r = g_tmrRun[i];
    SndDbgLog(L"TmrSoundStop 計時器%d", i + 1);
    r.sndTest = false;
    SndPost([i] { SndDoStop(i); });
}

static SndReq TmrSndReq(int i, int set) {
    const TmrSnd& sn = g_tmr[i].snd[set];
    SndReq q;
    q.file = sn.file;
    q.tts = sn.tts;
    q.path = sn.path;
    q.voice = sn.voice;
    q.rate = sn.rate;
    q.volume = sn.volume;
    q.text = sn.ttsText;   // 朗讀的內容獨立設定，不和訊息共用
    while (!q.text.empty() && (q.text.back() == L' ' || q.text.back() == L'\r' || q.text.back() == L'\n')) q.text.pop_back();
    if (q.text.empty()) q.text = T(set == 0 ? S_TMR_DEFAULT_MSG : S_TMR_PRE_DEFAULT_MSG);
    if (q.tts && q.text.find(L'{') != std::wstring::npos) TtsExpand(q.text, TmrNowSec(i), TtsVoiceLang(q.voice));
    return q;
}

// 預先準備：建立語音物件、開啟音效檔，真正要提醒時可以立刻播放 (已經準備好的不會重做)
static void TmrWarm(int i) {
    if (!g_tmrRun[i].hwnd || g_tmr[i].mode == 1 || g_tmr[i].mode == 3) return;   // 正計時 (碼錶) 與時鐘沒有提醒
    for (int k = 0; k < 2; ++k) {
        SndReq q = TmrSndReq(i, k);
        SndPost([i, k, q] {
            if (q.tts) SndEnsureVoice(i, k, q.voice);
            if (q.file && !q.path.empty()) SndEnsureFile(i, k, q.path);
        });
    }
}

// 除錯：把目前的計時工具設定寫進 log (啟動時)
static void SndDbgDumpTimers() {
    if (!g_sndDbg) return;
    SndDbgLog(L"計時工具：總開關=%d 組數=%d", g_tmrMaster ? 1 : 0, g_tmrCount);
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrCfg& c = g_tmr[i];
        SndDbgLog(L"  計時器%d [%ls] enabled=%d mode=%d(0=倒數 1=正計時 2=鬧鐘) runMode=%d alarmOn=%d alarmTime=%02d:%02d:%02d preSec=%d alarmPreMin=%d",
                  i + 1, c.name.c_str(), c.enabled ? 1 : 0, c.mode, c.runMode, c.alarmOn ? 1 : 0, c.alarmH, c.alarmM, c.alarmS, c.preSec, c.alarmPreMin);
        for (int k = 0; k < 2; ++k) {
            const TmrSnd& sn = c.snd[k];
            SndDbgLog(L"    %ls: file=%d path=[%ls] tts=%d loop=%d volume=%d", k == 0 ? L"結束音效" : L"預先提醒音效", sn.file ? 1 : 0, sn.path.c_str(), sn.tts ? 1 : 0,
                      sn.loop ? 1 : 0, sn.volume);
        }
    }
}

static void TmrSoundPlay(int i, int set, bool loop) {
    SndReq q = TmrSndReq(i, set);
    SndDbgLog(L"TmrSoundPlay 計時器%d 音效組=%d(%ls) loop=%d file=%d path=[%ls] tts=%d", i + 1, set, set == 0 ? L"結束" : L"預先提醒", loop ? 1 : 0,
              q.file ? 1 : 0, q.path.c_str(), q.tts ? 1 : 0);
    SndPost([i, set, q, loop] { SndDoPlay(i, set, q, loop); });
}

// 音效 / 朗讀列舉：回傳 (語音代碼, 顯示名稱)
static void TmrEnumVoices(std::vector<std::pair<std::wstring, std::wstring> >& out) {
    ISpObjectTokenCategory* cat = NULL;
    if (FAILED(CoCreateInstance(__uuidof(SpObjectTokenCategory), NULL, CLSCTX_ALL, __uuidof(ISpObjectTokenCategory), (void**)&cat)) || !cat) return;
    if (SUCCEEDED(cat->SetId(SPCAT_VOICES, FALSE))) {
        IEnumSpObjectTokens* en = NULL;
        if (SUCCEEDED(cat->EnumTokens(NULL, NULL, &en)) && en) {
            ULONG n = 0;
            en->GetCount(&n);
            for (ULONG k = 0; k < n; ++k) {
                ISpObjectToken* tok = NULL;
                if (FAILED(en->Item(k, &tok)) || !tok) continue;
                LPWSTR id = NULL;
                LPWSTR name = NULL;
                tok->GetId(&id);
                tok->GetStringValue(NULL, &name);
                if (id) out.push_back(std::make_pair(std::wstring(id), std::wstring(name ? name : id)));
                if (id) CoTaskMemFree(id);
                if (name) CoTaskMemFree(name);
                tok->Release();
            }
            en->Release();
        }
    }
    cat->Release();
}

static void TmrPublishHot() {
    std::vector<RECT> rects;
    for (int i = 0; i < g_tmrCount; ++i) {
        RECT wr;
        HWND h = g_tmrRun[i].hwnd;
        if (h && g_tmr[i].locked && IsWindowVisible(h) && GetWindowRect(h, &wr)) rects.push_back(wr);
    }
    std::lock_guard<std::mutex> lk(g_tmrHotMx);
    g_tmrHot.swap(rects);
}

// ---------------------------------------------------------------------------
//  計時器的執行邏輯
// ---------------------------------------------------------------------------
// 更新用的計時器：計時中 33 毫秒 (顯示百分之一秒)；只有提示中 (訊息 / 音效) 時 200 毫秒；其餘情況不需要計時器
static void TmrRescheduleTick() {
    if (!g_hWnd) return;
    bool running = false, slow = false;
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if (r.hwnd && r.state == 1) running = true;
        if (r.alarm || r.msgTest || r.sndTest || r.copiedUntil) slow = true;
        if (r.hwnd && g_tmr[i].mode == 2) slow = true;   // 鬧鐘：不管開或關，每 0.2 秒檢查 / 更新一次 (OFF 時也要更新「剩 hh:mm:ss」)
    }
    {
        static int lastTickState = -1;
        int ts = running ? 2 : (slow ? 1 : 0);
        if (ts != lastTickState) {
            lastTickState = ts;
            SndDbgLog(L"計時器更新頻率改變：%ls", ts == 2 ? L"計時中 (33 ms)" : (ts == 1 ? L"提示中 / 鬧鐘待命 (200 ms)" : L"停止 (沒有計時器在更新)"));
        }
    }
    if (running) SetTimer(g_hWnd, TIMER_TMRTICK, 33, NULL);
    else if (slow) SetTimer(g_hWnd, TIMER_TMRTICK, 200, NULL);
    else KillTimer(g_hWnd, TIMER_TMRTICK);
    TmrClockArm();   // 時鐘用自己的計時器 (對齊整秒 / 愛爾琳分鐘)
    bool lockedAny = false;
    for (int i = 0; i < g_tmrCount; ++i) {
        if (g_tmrRun[i].hwnd && g_tmr[i].locked) lockedAny = true;
    }
    if (lockedAny) {
        SetTimer(g_hWnd, TIMER_TMRHOVER, 100, NULL);   // 鎖定位置的視窗：備援的定時檢查 (平常靠滑鼠勾點即時處理)
        TmrPublishHot();
        InputHook(&g_tmrHook, WH_MOUSE_LL, TmrMouseHook, true);
    } else {
        KillTimer(g_hWnd, TIMER_TMRHOVER);
        InputHook(&g_tmrHook, WH_MOUSE_LL, TmrMouseHook, false);
        for (int i = 0; i < kTmrCount; ++i) {
            if (g_tmrRun[i].passThrough) {
                g_tmrRun[i].passThrough = false;
                TmrApplyStyle(i);
            }
        }
    }
}

static void TmrRaiseAll() {
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if (r.hwnd) SetWindowPos(r.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (r.msgHwnd) SetWindowPos(r.msgHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

// 有視窗顯示時，每 100 毫秒檢查一次有沒有被工作列 / 遊戲視窗蓋住，被蓋住才重新置頂
static void TmrCoverTimer() {
    if (!g_hWnd) return;
    bool any = false;
    for (int i = 0; i < g_tmrCount; ++i) {
        if (g_tmrRun[i].hwnd || g_tmrRun[i].msgHwnd) any = true;
    }
    if (any) SetTimer(g_hWnd, TIMER_TMRCOVER, 100, NULL);
    else KillTimer(g_hWnd, TIMER_TMRCOVER);
}

static void TmrCheckCovered() {
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if ((r.hwnd && ImgCovered(r.hwnd)) || (r.msgHwnd && ImgCovered(r.msgHwnd))) {
            TmrRaiseAll();
            return;
        }
    }
}

static void TmrStopAlarm(int i) {
    TmrRun& r = g_tmrRun[i];
    bool was = r.alarm || r.msgTest || r.sndTest || r.msgHwnd;
    r.alarm = false;
    r.alarmKind = 0;
    r.msgTest = false;
    r.alarmEnd = 0;
    TmrSoundStop(i);
    TmrHideMsg(i);
    if (was) {
        r.lastSig.clear();
        TmrRender(i, true);
    }
    TmrRescheduleTick();
    TmrCoverTimer();
}

// 開始提示：kind 1 = 預先提醒 (訊息與音效用預先提醒的設定)、kind 2 = 結束
static void TmrStartAlarm(int i, int kind) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    SndDbgLog(L"TmrStartAlarm 計時器%d [%ls] mode=%d kind=%d (1=預先提醒 2=結束)", i + 1, c.name.c_str(), c.mode, kind);
    TmrStopAlarm(i);   // 先停掉上一次的提示
    r.alarm = true;
    r.alarmKind = kind;
    r.msgKind = kind;
    r.alarmEnd = c.msgDurSec > 0 ? GetTickCount64() + (ULONGLONG)c.msgDurSec * 1000 : 0;
    TmrShowMsg(i);
    int set = (kind == 1) ? 1 : 0;
    TmrSoundPlay(i, set, set == 0 && c.snd[0].loop);
    r.lastSig.clear();
    TmrRender(i, true);
    TmrRescheduleTick();
    TmrCoverTimer();
}

static void TmrMsgTest(int i, int kind) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    TmrStopAlarm(i);
    r.msgTest = true;
    r.msgKind = kind;
    r.alarmEnd = c.msgDurSec > 0 ? GetTickCount64() + (ULONGLONG)c.msgDurSec * 1000 : 0;
    TmrShowMsg(i);
    TmrRescheduleTick();
    TmrCoverTimer();
}

static void TmrSoundTest(int i, int set) {
    TmrRun& r = g_tmrRun[i];
    TmrSoundStop(i);
    r.sndTest = true;
    TmrSoundPlay(i, set, set == 0 && g_tmr[i].snd[0].loop);
    TmrRescheduleTick();
}

// 停止：歸零並回到初始設定時間
static void TmrReset(int i) {
    TmrRun& r = g_tmrRun[i];
    r.state = 0;
    r.done = false;
    r.accum = 0;
    r.start = 0;
    r.cycles = 0;
    r.preFired = false;
    r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    r.miniSuspended = false;
    r.ringing = false;
    r.nextFire = 0;
    TmrApplyStyle(i);
    TmrStopAlarm(i);
    TmrRescheduleTick();
    r.lastSig.clear();
    TmrRender(i, true);
}

// 開始：從目前剩餘時間 (或碼錶目前時間) 繼續計時
static void TmrStart(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (r.alarm || r.msgTest) TmrStopAlarm(i);
    if (!r.laps.empty() && r.laps.back().isFinal) r.laps.pop_back();   // 繼續計時：移除「最終」
    if (r.done) {
        r.done = false;
        r.accum = 0;
        r.cycles = 0;
        r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    }
    if (r.state == 0) {
        r.accum = 0;
        r.cycles = 0;
        r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    }
    r.preFired = (c.mode == 0 && c.preSec > 0 && (TmrTotal(i) - r.accum) <= (LONGLONG)((double)c.preSec * g_qpcFreq));   // 一開始就在預先提醒範圍內：不重複提示
    r.start = TmrNow();
    r.state = 1;
    r.miniSuspended = false;
    TmrApplyStyle(i);
    TmrWarm(i);
    TmrRescheduleTick();
    TmrCoverTimer();
    r.lastSig.clear();
    TmrRender(i, true);
}

// 暫停：保留目前剩餘時間 / 已計時間
static void TmrPause(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.state != 1) return;
    if (r.alarmKind == 1) TmrStopAlarm(i);   // 預先提醒的訊息 / 音效不需要在暫停後繼續
    r.accum += TmrNow() - r.start;
    r.state = 2;
    if (g_tmr[i].mode == 1) {   // 正計時停止：把「最終」列入分段 (再按開始繼續時會移除)
        TmrLap fin;
        fin.no = 0;
        fin.isFinal = true;
        fin.total = r.accum;
        fin.delta = r.laps.empty() ? r.accum : r.accum - r.laps.back().total;
        if (r.laps.size() >= 999) r.laps.erase(r.laps.begin());
        r.laps.push_back(fin);
        r.lapScroll = r.laps.size() > 10 ? (int)r.laps.size() - 10 : 0;
    }
    TmrApplyStyle(i);
    TmrRescheduleTick();
    r.lastSig.clear();
    TmrRender(i, true);
}

static void TmrFinishCycle(int i, LONGLONG now) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    LONGLONG total = TmrTotal(i);
    r.cycles++;
    bool last = (c.runMode == 0) || (c.repeatMax > 0 && r.cycles >= c.repeatMax);
    SndDbgLog(L"TmrFinishCycle 計時器%d [%ls] 第%d輪結束 last=%d", i + 1, c.name.c_str(), r.cycles, last ? 1 : 0);
    if (!last) {   // 週期性：把超過的時間帶到下一個週期，不累積誤差；每個週期的規則都和第一個週期相同
        LONGLONG over = (r.accum + (now - r.start)) - total;
        r.accum = (total > 0 && over > 0) ? over % total : 0;
        r.start = now;
        r.preFired = (c.preSec > 0 && (total - r.accum) <= (LONGLONG)((double)c.preSec * g_qpcFreq));   // 同 TmrStart：一開始就在預先提醒範圍內時不提示
        if (c.notifyEach) TmrStartAlarm(i, 2);
    } else {
        r.state = 0;
        r.done = true;
        r.accum = 0;
        r.miniSuspended = false;
        TmrApplyStyle(i);
        TmrStartAlarm(i, 2);
    }
}

// ---------------------------------------------------------------------------
//  鬧鐘 (mode = 2)：用系統的本地時間判斷，手動調整系統時間也會跟著正確。
//  錯過的鬧鐘不補響 (程式沒開 / 電腦睡眠 / 系統卡住超過 3 秒)；一次性鬧鐘錯過時直接變成 OFF
// ---------------------------------------------------------------------------
// 開機 / 開啟時 (fresh = false)：一次性鬧鐘沿用儲存的響鈴時刻，已經過了就是錯過，直接 OFF。
// 使用者開啟鬧鐘或改了設定時 (fresh = true)：重新計算下一個響鈴時刻
static void TmrAlarmRearm(int i, bool fresh) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    r.preFired = false;
    r.nextFire = 0;
    if (c.mode != 2 || !c.alarmOn) return;
    LONGLONG now = TmrLocalNow();
    if (TmrAlarmOnce(c)) {
        if (!fresh && c.alarmAt != 0) {
            if (c.alarmAt > now) {
                r.nextFire = c.alarmAt;
            } else {   // 錯過了：不補響
                c.alarmOn = false;
                c.alarmAt = 0;
                TmrPersistAlarmOff(i);
                return;
            }
        } else {
            r.nextFire = TmrAlarmNext(c, now);
            c.alarmAt = r.nextFire;
            TmrSaveAll(i);
        }
    } else {
        r.nextFire = TmrAlarmNext(c, now);
    }
    if (fresh && TmrAlarmPre(c) > 0 && r.nextFire > 0 && (r.nextFire - now) <= TmrAlarmPre(c)) r.preFired = true;   // 一開始就在預先提醒範圍內：不提示
    TmrWarm(i);   // 鬧鐘開啟後，預先準備提醒用的語音與音效檔
}

static void TmrAlarmFire(int i) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    SndDbgLog(L"TmrAlarmFire 計時器%d [%ls] 鬧鐘響了 (nextFire=%ls)", i + 1, c.name.c_str(), TmrFtToStr(r.nextFire).c_str());
    r.ringing = true;
    TmrStartAlarm(i, 2);
    if (TmrAlarmOnce(c)) {   // 一次性：響完就 OFF (正在響的提示照常進行，直到按停止)
        c.alarmOn = false;
        c.alarmAt = 0;
        r.nextFire = 0;
        TmrPersistAlarmOff(i);
    } else {
        r.preFired = false;
        r.nextFire = TmrAlarmNext(c, TmrLocalNow());
    }
    r.lastSig.clear();
    TmrRender(i, true);
}

// 時間過了超過 3 秒才發現：略過這一次
static void TmrAlarmSkip(int i, LONGLONG now) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    SndDbgLog(L"TmrAlarmSkip 計時器%d [%ls] 錯過鬧鐘 (now=%ls nextFire=%ls)", i + 1, c.name.c_str(), TmrFtToStr(now).c_str(), TmrFtToStr(r.nextFire).c_str());
    r.preFired = false;
    if (TmrAlarmOnce(c)) {
        c.alarmOn = false;
        c.alarmAt = 0;
        r.nextFire = 0;
        TmrPersistAlarmOff(i);
    } else {
        r.nextFire = TmrAlarmNext(c, now);
    }
    r.lastSig.clear();
    TmrRender(i, true);
}

// 停止按鈕 (只有鬧鐘響了才能按)：停止響鈴與訊息，時間文字的顏色恢復
static void TmrAlarmStop(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!r.ringing) return;
    r.ringing = false;
    TmrStopAlarm(i);
    r.lastSig.clear();
    TmrRender(i, true);
    TmrApplyStyle(i);
    TmrRescheduleTick();
}

// 設定頁改了鬧鐘的時間 / 重複 / 星期：清掉「響過」的狀態並開啟鬧鐘 (和手機鬧鐘一樣，改時間就開啟)。
// 開啟狀態和時間一樣要按「套用 / 確定」才儲存，「取消」會一起還原
static void TmrAlarmTimeChanged(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.ringing) {
        r.ringing = false;
        TmrStopAlarm(i);
    }
    g_tmr[i].alarmOn = true;
    r.lastSig.clear();
}

// 開關按鈕 (鈴鐺)：綠色 = ON、紅色 = OFF
static void TmrAlarmToggle(int i) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    c.alarmOn = !c.alarmOn;
    if (!c.alarmOn) {
        c.alarmAt = 0;
        r.ringing = false;
        TmrStopAlarm(i);
        r.nextFire = 0;
    }
    TmrSaveAll(i);
    TmrPersistBell(i);
    if (c.alarmOn) TmrAlarmRearm(i, true);
    r.lastSig.clear();
    TmrApplyStyle(i);
    TmrRender(i, true);
    TmrRescheduleTick();
    TmrNotifyDlg();
}

static void TmrTick() {
    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl != g_tmrCtrl) {   // 按住 Ctrl：微型化的視窗暫時恢復成完整介面並可操作
        g_tmrCtrl = ctrl;
        for (int i = 0; i < g_tmrCount; ++i) {
            if (!g_tmrRun[i].hwnd) continue;
            TmrApplyStyle(i);
            g_tmrRun[i].lastSig.clear();
        }
    }
    ULONGLONG tick = GetTickCount64();
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        const TmrCfg& c = g_tmr[i];
        if (r.state == 1 && c.mode == 0) {
            LONGLONG now = TmrNow();
            LONGLONG rem = TmrTotal(i) - (r.accum + (now - r.start));
            if (!r.preFired && c.preSec > 0 && rem <= (LONGLONG)((double)c.preSec * g_qpcFreq) && rem > 0) {
                r.preFired = true;
                TmrStartAlarm(i, 1);   // 預先提醒：訊息與音效 (各自獨立設定)，並且時間文字變色 / 閃爍
            }
            if (rem <= 0) TmrFinishCycle(i, now);
        }
        if (c.mode == 2 && r.hwnd && g_tmr[i].alarmOn) {   // 鬧鐘：到時間就響，錯過 (晚了超過 3 秒) 就略過
            LONGLONG nowL = TmrLocalNow();
            LONGLONG tgt = r.nextFire;
            if (tgt == 0) {
                TmrAlarmRearm(i, false);
                tgt = r.nextFire;
            }
            if (tgt > 0) {
                if (!r.preFired && TmrAlarmPre(c) > 0 && nowL < tgt && (tgt - nowL) <= TmrAlarmPre(c)) {
                    r.preFired = true;
                    TmrStartAlarm(i, 1);   // 預先提醒 (提前幾分鐘)
                }
                if (nowL >= tgt) {
                    if (nowL - tgt <= 30000000LL) TmrAlarmFire(i);
                    else TmrAlarmSkip(i, nowL);
                }
            }
        }
        if ((r.alarm || r.msgTest) && r.alarmEnd && !r.msgDrag && tick >= r.alarmEnd) TmrStopAlarm(i);   // 提示時間到
        if (r.copiedUntil && tick >= r.copiedUntil) {   // 「已複製」提示時間到
            r.copiedUntil = 0;
            r.lastSig.clear();
            TmrRescheduleTick();
        }
        if (r.hwnd) TmrRender(i, false);
    }
}

// 按鈕：1 = 開始 / 暫停、2 = 停止、3 = Lap、4 = 設定
static void TmrButton(int i, int b) {
    TmrRun& r = g_tmrRun[i];
    if (b == 1) {
        if (r.state == 1) TmrPause(i);
        else TmrStart(i);
    } else if (b == 8) {   // 鬧鐘開關
        TmrAlarmToggle(i);
    } else if (b == 2) {
        if (g_tmr[i].mode == 2) TmrAlarmStop(i);   // 鬧鐘：只有響了才作用
        else TmrReset(i);
    } else if (b == 3) {
        if (g_tmr[i].mode == 1 && r.state == 2) {
            TmrReset(i);   // 正計時、已停止：重置 (清除全部時間與分段)
        } else if (g_tmr[i].mode == 1 && r.state == 1) {   // 計時中：建立分段 (未開始時不作用)
            LONGLONG el = TmrElapsed(i);
            TmrLap lap;
            lap.no = ++r.lapSeq;
            lap.total = el;
            lap.isFinal = false;
            lap.delta = r.laps.empty() ? el : el - r.laps.back().total;
            if (r.laps.size() >= 999) r.laps.erase(r.laps.begin());
            r.laps.push_back(lap);
            r.lapScroll = r.laps.size() > 10 ? (int)r.laps.size() - 10 : 0;   // 捲到最新一筆
            r.lastSig.clear();
            TmrRender(i, true);
        }
    } else if (b == 4) {
        PostMessageW(g_hWnd, WM_TMR_OPENSET, (WPARAM)i, 0);
    } else if (b == 5) {   // 複製全部分段 (暫停時包含最後的時間)
        CopyTextToClipboard(r.hwnd, TmrLapsText(i));
        r.copiedUntil = GetTickCount64() + 1500;   // 在複製按鈕旁顯示「已複製」約 1.5 秒
        r.lastSig.clear();
        TmrRender(i, true);
        TmrRescheduleTick();
    }
}

// ---------------------------------------------------------------------------
//  計時器視窗
// ---------------------------------------------------------------------------
static bool TmrInLap(int i, int px, int py) {
    const RECT& lr = g_tmrRun[i].lapRect;
    if (lr.right <= lr.left) return false;
    POINT p;
    p.x = px;
    p.y = py;
    return PtInRect(&lr, p) != 0;
}

// 拖曳分段捲軸：依滑鼠的垂直位置換算成第一個顯示的分段
static void TmrSbDrag(int i, int y) {
    TmrRun& r = g_tmrRun[i];
    int trackH = r.sbTrack.bottom - r.sbTrack.top, thumbH = r.sbThumb.bottom - r.sbThumb.top;
    int range = trackH - thumbH;
    int maxS = r.laps.size() > 10 ? (int)r.laps.size() - 10 : 0;
    if (range <= 0 || maxS <= 0) return;
    int pos = std::max(0, std::min(range, y - r.sbDragOff - (int)r.sbTrack.top));
    int first = (int)((double)pos * (double)maxS / (double)range + 0.5);
    if (first != r.lapScroll) {
        r.lapScroll = first;
        TmrRender(i, true);
    }
}

// 在捲軸上按下滑鼠：按在滑塊上就從目前位置開始拖曳，按在軌道上就把滑塊移到滑鼠的位置再繼續拖曳
static bool TmrSbPress(int i, HWND hwnd, int x, int y) {
    TmrRun& r = g_tmrRun[i];
    if (r.sbTrack.right <= r.sbTrack.left) return false;
    if (x < r.sbTrack.left - 4 || x > r.sbTrack.right + 4 || y < r.sbTrack.top || y > r.sbTrack.bottom) return false;
    if (y >= r.sbThumb.top && y <= r.sbThumb.bottom) {
        r.sbDragOff = y - (int)r.sbThumb.top;
    } else {
        r.sbDragOff = (int)(r.sbThumb.bottom - r.sbThumb.top) / 2;
        r.sbDrag = true;
        TmrSbDrag(i, y);
    }
    r.sbDrag = true;
    SetCapture(hwnd);
    return true;
}

// 鎖定位置的視窗：滑鼠在視窗上、但不在圖示 (按鈕) 或分段區上時，點擊穿透到下面的視窗；在圖示上時恢復一般的點擊。
// 視窗的穿透是整個視窗為單位的 (WS_EX_TRANSPARENT)，所以用定時檢查滑鼠的位置來切換；按住 Ctrl 時一律不穿透
static void TmrHoverAt(POINT p, bool ctrl) {
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        if (!r.hwnd) continue;
        bool want = false;
        RECT wr;
        if (g_tmr[i].locked && !ctrl && IsWindowVisible(r.hwnd) && GetWindowRect(r.hwnd, &wr) && PtInRect(&wr, p)) {
            int cx = p.x - wr.left, cy = p.y - wr.top;
            want = !(TmrHit(i, cx, cy) != 0 || TmrInLap(i, cx, cy));
        }
        if (want != r.passThrough) {
            r.passThrough = want;
            TmrApplyStyle(i);
        }
    }
}

static void TmrHoverPoll() {   // 備援：視窗被移動 / 重繪時，滑鼠沒有動也要更新
    POINT p;
    GetCursorPos(&p);
    TmrPublishHot();
    TmrHoverAt(p, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
}

// 全域的滑鼠勾點 (只在有鎖定位置的計時器視窗時才安裝)：滑鼠一移進圖示，就在這次滑鼠事件送到視窗之前取消穿透，
// 所以再快的點擊也不會穿過去；滑鼠離開圖示時馬上恢復穿透。
// 在輸入執行緒上執行：只有滑鼠在鎖定的計時器上 (或剛離開) 時才停下來等介面執行緒處理，其他時候立刻放行
static LRESULT CALLBACK TmrMouseHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_MOUSEMOVE || wp == WM_LBUTTONDOWN || wp == WM_LBUTTONUP || wp == WM_MOUSEWHEEL)) {
        static bool wasInside = false;   // 只有輸入執行緒使用
        const MSLLHOOKSTRUCT* ms = (const MSLLHOOKSTRUCT*)lp;
        bool inside = false;
        {
            std::lock_guard<std::mutex> lk(g_tmrHotMx);
            for (size_t i = 0; i < g_tmrHot.size() && !inside; ++i) inside = PtInRect(&g_tmrHot[i], ms->pt) != 0;
        }
        if (inside || wasInside) {
            DWORD_PTR res = 0;
            SendMessageTimeoutW(g_hWnd, WM_IN_TMRHOVER, (WPARAM)(LONG_PTR)ms->pt.x, (LPARAM)ms->pt.y, SMTO_NORMAL, 200, &res);
        }
        wasInside = inside;
    }
    return CallNextHookEx(NULL, code, wp, lp);
}


static LRESULT CALLBACK TmrProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kTmrCount || g_tmrRun[i].hwnd != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    switch (msg) {
    case WM_NCHITTEST: {
        POINT p;
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &p);
        if (TmrSizeHit(i, p.x, p.y)) return HTCLIENT;   // 縮放控制點
        if (TmrHit(i, p.x, p.y) || TmrInLap(i, p.x, p.y)) return HTCLIENT;   // 分段區要能收到滑鼠移動 / 滾輪，所以不拿來拖曳
        return c.locked ? HTCLIENT : HTCAPTION;   // 未鎖定：整個視窗 (按鈕以外) 都可以拖曳
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR: {
        WORD ht = LOWORD(lp);
        {
            POINT q;
            GetCursorPos(&q);
            ScreenToClient(hwnd, &q);
            const int e = r.szEdge ? r.szEdge : TmrSizeHit(i, q.x, q.y);
            if (e) {
                SetCursor(LoadCursorW(NULL, TmrSizeCursor(e)));
                return TRUE;
            }
        }
        if (ht == HTCAPTION) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32646)));   // IDC_SIZEALL
            return TRUE;
        }
        if (ht == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            if (TmrHit(i, p.x, p.y)) {
                SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32649)));   // IDC_HAND：滑鼠移到按鈕上變成手指
            } else {
                SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32512)));   // IDC_ARROW：分段 / 捲軸 / 鎖定時的時間列是一般的指標
            }
            return TRUE;
        }
        break;
    }
    case WM_MOUSEMOVE: {
        if (r.szEdge) {   // 拖曳縮放控制點中
            TmrSizeDrag(i);
            return 0;
        }
        TmrSizeWatch(i);
        if (r.sbDrag) {   // 拖曳捲軸中
            TmrSbDrag(i, (short)HIWORD(lp));
            return 0;
        }
        int h = TmrHit(i, (short)LOWORD(lp), (short)HIWORD(lp));
        bool lh = TmrInLap(i, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h != r.hot || lh != r.lapHover) {
            r.hot = h;
            r.lapHover = lh;
            TmrRender(i, false);
        }
        TRACKMOUSEEVENT te;
        ZeroMemory(&te, sizeof(te));
        te.cbSize = sizeof(te);
        te.dwFlags = TME_LEAVE;
        te.hwndTrack = hwnd;
        TrackMouseEvent(&te);
        return 0;
    }
    case WM_NCRBUTTONDOWN:   // 按下事件不交給系統 (系統會擷取滑鼠，放開事件就收不到)
        return 0;
    case WM_NCRBUTTONUP:
    case WM_RBUTTONUP:   // 右鍵選單 (鎖定時要按住 Ctrl，否則點擊會穿透)
        TmrContextMenu(i);
        return 0;
    case WM_NCMOUSEMOVE:
        TmrSizeWatch(i);
    case WM_MOUSELEAVE:
        if ((r.hot && !r.down) || r.lapHover) {
            if (!r.down) r.hot = 0;
            r.lapHover = false;
            TmrRender(i, false);
        }
        break;
    case WM_MOUSEWHEEL: {   // 分段區：滑鼠滾輪上下捲動
        POINT p;
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &p);
        if (r.laps.size() > 10 && TmrInLap(i, p.x, p.y)) {
            int delta = (short)HIWORD(wp);
            int steps = delta / 120;
            if (steps == 0) steps = delta > 0 ? 1 : -1;
            int maxS = (int)r.laps.size() - 10;
            r.lapScroll = std::max(0, std::min(maxS, r.lapScroll - steps));
            TmrRender(i, true);
            return 0;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        const int e = TmrSizeHit(i, (short)LOWORD(lp), (short)HIWORD(lp));
        if (e) {
            TmrSizeBegin(i, e);
            return 0;
        }
        int h = TmrHit(i, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h) {
            r.down = h;
            r.hot = h;
            SetCapture(hwnd);
            TmrRender(i, false);
        } else {
            TmrSbPress(i, hwnd, (short)LOWORD(lp), (short)HIWORD(lp));
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (r.szEdge) {
            TmrSizeEnd(i);
            ReleaseCapture();
            return 0;
        }
        if (r.sbDrag) {   // 結束拖曳捲軸
            r.sbDrag = false;
            ReleaseCapture();
            r.lapHover = TmrInLap(i, (short)LOWORD(lp), (short)HIWORD(lp));
            TmrRender(i, true);
            return 0;
        }
        if (r.down) {
            int d = r.down;
            int h = TmrHit(i, (short)LOWORD(lp), (short)HIWORD(lp));
            r.down = 0;
            r.hot = h;
            ReleaseCapture();
            TmrRender(i, false);
            if (h == d) TmrButton(i, d);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        TmrSizeEnd(i);
        r.sbDrag = false;
        if (r.down) {
            r.down = 0;
            r.hot = 0;
            TmrRender(i, false);
        }
        return 0;
    case WM_MOVE:
        TmrSizeTipUpdate(i);
        if (r.msgHwnd && c.msgPos != 2) TmrPlaceMsg(i);   // 訊息跟著計時器視窗移動
        break;
    case WM_EXITSIZEMOVE:
        TmrSavePosOf(hwnd, c.monitor, c.x, c.y);
        TmrSaveGeom(i);
        r.lastSig.clear();
        TmrRender(i, true);   // 移到不同縮放的螢幕時，依新的 DPI 重繪
        if (r.msgHwnd) {
            TmrRenderMsg(i);
            TmrPlaceMsg(i);
        }
        return 0;
    case WM_DPICHANGED:
        r.lastSig.clear();
        TmrRender(i, true);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool TmrEnsureWindow(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.hwnd) return true;
    if (!g_tmrClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = TmrProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerTimer";
        RegisterClassExW(&wc);
        g_tmrClassReg = true;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerTimer", L"ClientManagerTimer", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, (LPVOID)(INT_PTR)(i + 1));
    if (!h) return false;
    r.hwnd = h;
    r.posDirty = true;
    r.lastSig.clear();
    ExcludeFromPeek(h);
    return true;
}

static void TmrDestroy(int i) {
    TmrRun& r = g_tmrRun[i];
    r.state = 0;
    r.done = false;
    r.accum = 0;
    r.cycles = 0;
    r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    r.miniSuspended = false;
    r.ringing = false;
    r.passThrough = false;
    r.nextFire = 0;
    r.hot = r.down = 0;
    r.frameOn = false;
    r.szEdge = 0;
    r.chimeLast = 0;
    TmrSizeTipDestroy(i);
    TmrClockFree(i);
    TmrStopAlarm(i);
    TmrMciClose(i);
    if (r.hwnd) {
        DestroyWindow(r.hwnd);
        r.hwnd = NULL;
    }
    r.nbtn = 0;
    TmrRescheduleTick();
    TmrCoverTimer();
}

// 依「僅在遊戲視窗於前景時顯示」決定浮層顯示或隱藏 (只影響浮層；計時、通知訊息與音效照常)
static void TmrApplyVisibility(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!r.hwnd) return;
    const bool shown = IsWindowVisible(r.hwnd) != FALSE;
    if (g_tmr[i].fgOnly && !FgOnlyAllows(shown)) {
        if (shown) {
            TmrSizeTipDestroy(i);
            ShowWindow(r.hwnd, SW_HIDE);
        }
        return;
    }
    if (shown) return;
    r.lastSig.clear();
    TmrRender(i, true);
    ShowWindow(r.hwnd, SW_SHOWNA);
    SetWindowPos(r.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// 前景視窗改變時
static void TmrUpdateVisibility() {
    for (int i = 0; i < g_tmrCount; ++i) TmrApplyVisibility(i);
}

// 把這一組的狀態 (啟用 / 全域開關 / 設定) 套用到視窗。不需要顯示的組別不保留視窗 (省記憶體)
static void TmrSync(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!(g_tmrMaster && g_tmr[i].enabled)) {
        TmrDestroy(i);
        return;
    }
    if (!ImgEnsureGdip() || !TmrEnsureWindow(i)) return;
    if (g_tmr[i].mode == 2 && g_tmr[i].alarmOn && g_tmrRun[i].nextFire == 0) TmrAlarmRearm(i, false);   // 鬧鐘開啟中：開始等待下一次響鈴
    TmrApplyStyle(i);
    r.lastSig.clear();
    TmrRender(i, true);
    TmrApplyVisibility(i);
    TmrRescheduleTick();
    TmrCoverTimer();
    TmrWarm(i);   // 視窗顯示後，預先準備提醒用的語音與音效檔 (放在最後，不影響視窗出現)
}

static void TmrSyncAll() {
    for (int i = 0; i < g_tmrCount; ++i) TmrSync(i);
}

static void TmrDisplayChange() {   // 螢幕解析度 / 數量改變：重新修正位置
    for (int i = 0; i < g_tmrCount; ++i) {
        if (!g_tmrRun[i].hwnd) continue;
        g_tmrRun[i].posDirty = true;
        TmrRender(i, true);
    }
}

// 選單「恢復計時器互動」：微型化的計時器恢復成完整介面 (到下次開始計時為止)
static void TmrRestoreInteraction() {
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        if (!r.hwnd) continue;
        r.miniSuspended = true;
        TmrApplyStyle(i);
        r.lastSig.clear();
        TmrRender(i, true);
    }
}

// 新增一組 (放在最後)；回傳新組別的編號，已經達到上限時回傳 -1
static int TmrAddGroup() {
    if (g_tmrCount >= kTmrCount) return -1;
    int i = g_tmrCount;
    TmrSetDefaults(i);
    g_tmr[i].enabled = true;
    ++g_tmrCount;
    if (!g_tmrStage.on) SaveInt(L"TimerCount", g_tmrCount);
    TmrSaveAll(i);
    TmrSync(i);
    return i;
}

// 刪除第 k 組：後面的組別往前遞補 (設定與計時狀態都跟著移動，計時中的組別不會被中斷)；至少保留 1 組
static void TmrDeleteGroup(int k) {
    if (g_tmrCount <= 1 || k < 0 || k >= g_tmrCount) return;
    TmrDestroy(k);   // 停止提示、關閉視窗、釋放語音物件
    for (int j = k; j < g_tmrCount - 1; ++j) {
        TmrStopAlarm(j + 1);   // 要移動的那組先停掉提示 (音效裝置的別名與訊息視窗都是依編號)
        TmrMciClose(j + 1);    // 已開啟的音效檔別名也是依編號，先關掉 (搬移後會再預先開啟)
        g_tmr[j] = g_tmr[j + 1];
        g_tmrRun[j] = g_tmrRun[j + 1];
        if (g_tmrRun[j].hwnd) SetWindowLongPtrW(g_tmrRun[j].hwnd, GWLP_USERDATA, (LONG_PTR)(j + 1));   // 視窗用編號找到自己的狀態
    }
    int last = g_tmrCount - 1;
    g_tmrRun[last] = TmrRun();   // 內容已經移到前一組，這個位置清空
    TmrSetDefaults(last);
    --g_tmrCount;
    if (!g_tmrStage.on) WritePrivateProfileStringW(TmrSec(last).c_str(), NULL, NULL, g_iniPath.c_str());   // 刪掉最後一個 [TimerN] 區段
    for (int j = k; j < g_tmrCount; ++j) TmrSaveAll(j);
    if (!g_tmrStage.on) SaveInt(L"TimerCount", g_tmrCount);
    for (int j = k; j < g_tmrCount; ++j) TmrWarm(j);   // 搬移過的組別重新預先準備音效檔
    TmrRescheduleTick();
    TmrCoverTimer();
}

static bool TmrSndSame(const TmrSnd& a, const TmrSnd& b) {
    return a.file == b.file && a.tts == b.tts && a.loop == b.loop && a.path == b.path && a.voice == b.voice &&
           a.rate == b.rate && a.volume == b.volume && a.ttsText == b.ttsText;
}

static bool TmrCfgSame(const TmrCfg& a, const TmrCfg& b) {
    return a.enabled == b.enabled && a.locked == b.locked && a.fgOnly == b.fgOnly && a.mini == b.mini && a.notifyEach == b.notifyEach && a.mode == b.mode &&
           a.durSec == b.durSec && a.runMode == b.runMode && a.repeatMax == b.repeatMax && a.preSec == b.preSec && a.preFlash == b.preFlash &&
           a.fontPt == b.fontPt && a.bgTransp == b.bgTransp && a.x == b.x && a.y == b.y && a.name == b.name && a.monitor == b.monitor &&
           a.preMsg == b.preMsg && a.msg == b.msg && a.msgFont == b.msgFont && a.msgMonitor == b.msgMonitor && a.msgPos == b.msgPos &&
           a.msgX == b.msgX && a.msgY == b.msgY && a.msgSize == b.msgSize && a.msgOutline == b.msgOutline && a.msgOpacity == b.msgOpacity &&
           a.msgDurSec == b.msgDurSec && a.msgText == b.msgText && a.msgOutlineC == b.msgOutlineC && a.msgBg == b.msgBg &&
           TmrSndSame(a.snd[0], b.snd[0]) && TmrSndSame(a.snd[1], b.snd[1]) && a.alarmH == b.alarmH && a.alarmM == b.alarmM &&
           a.alarmS == b.alarmS && a.alarmRepeat == b.alarmRepeat && a.alarmDays == b.alarmDays && a.alarmOn == b.alarmOn &&
           a.alarmAt == b.alarmAt && a.alarmPreMin == b.alarmPreMin && a.clkStyle == b.clkStyle && a.clkTime == b.clkTime && a.clkAdjust == b.clkAdjust && a.showGear == b.showGear &&
           a.clkTimeFmt == b.clkTimeFmt && a.clkDateFmt == b.clkDateFmt && a.clkWeekFmt == b.clkWeekFmt && a.clkDec == b.clkDec && a.clkSmooth == b.clkSmooth && a.clkSize == b.clkSize &&
           a.clkFrame == b.clkFrame && a.clkTicks == b.clkTicks && a.clkNums == b.clkNums && a.clkHands == b.clkHands && a.clkColors == b.clkColors &&
           a.clkHub == b.clkHub && a.clkSec == b.clkSec && a.clkFrameC == b.clkFrameC && a.clkBgC == b.clkBgC && a.clkTickC == b.clkTickC &&
           a.clkNumC == b.clkNumC && a.clkHandC == b.clkHandC && a.clkHubC == b.clkHubC && a.clkFrameW == b.clkFrameW && a.clkBgType == b.clkBgType &&
           a.clkImage == b.clkImage && a.clkShowSec == b.clkShowSec && a.clkDatePos == b.clkDatePos && a.alarmBase == b.alarmBase &&
           a.alarmErPre == b.alarmErPre && a.chime == b.chime;
}

// ---------------------------------------------------------------------------
//  預設文字跟著介面語言
//  * 欄位空白，或等於任一語系的官方預設 → 換成目前介面語言的預設；其他內容一律不動
//  * 朗讀欄位等於「目前發音人語系」的預設時保留 (「預設」按鈕填入的範本)
//  * 新增有預設文字的欄位：在 TmrRefreshCfg 的表加一列
// ---------------------------------------------------------------------------
static bool IsOfficialDefault(const std::wstring& v, int id) {
    for (int k = 0; k < 5; ++k) {
        if (v == kStr[id][k]) return true;
    }
    return false;
}

// voice = 朗讀欄位的發音人 (NULL = 不是朗讀欄位)；keepEmpty = 空白有意義，不補預設。回傳 true = 有改變
static bool DefaultRefresh(std::wstring& v, int id, const std::wstring* voice, bool keepEmpty) {
    if (v.empty()) {
        if (keepEmpty) return false;
    } else {
        if (v == T(id) || !IsOfficialDefault(v, id)) return false;
        const int lang = voice ? TtsVoiceLang(*voice) : 0;   // 0 = 查不到，照介面語言處理
        if (lang && v == kStr[id][TtsLangColumn(lang)]) return false;
    }
    v = T(id);
    return true;
}

// 發音人語系改變時，仍是官方預設的朗讀文字換成新語系的版本。回傳 true = 有改變
static bool VoiceLangRefresh(std::wstring& v, int id, int oldLang, int newLang) {
    if (!newLang) return false;   // 新發音人的語系查不到：保留原文
    const int col = TtsLangColumn(newLang);
    if (oldLang && TtsLangColumn(oldLang) == col) return false;
    if (v == kStr[id][col] || !IsOfficialDefault(v, id)) return false;
    v = kStr[id][col];
    return true;
}

// 清空朗讀欄位、按「預設」時：發音人語系的預設文字 (語系查不到 = 介面語言)
static std::wstring TtsDefaultText(int id, const std::wstring& voice) {
    const int lang = TtsVoiceLang(voice);
    return lang ? kStr[id][TtsLangColumn(lang)] : T(id);
}

// sec 非空白時，把改變的欄位寫入設定檔
static void TmrRefreshCfg(TmrCfg& c, const std::wstring& sec) {
    struct Field {
        std::wstring* text;
        int id;
        const std::wstring* voice;
        bool keepEmpty;   // 通知訊息空白 = 不顯示訊息視窗
        const wchar_t* key;
    };
    const Field fields[] = {
        { &c.msg, S_TMR_DEFAULT_MSG, NULL, true, L"Message" },
        { &c.snd[0].ttsText, S_TMR_DEFAULT_MSG, &c.snd[0].voice, false, L"TtsText" },
        { &c.snd[1].ttsText, S_TMR_PRE_DEFAULT_MSG, &c.snd[1].voice, false, L"PreTtsText" },
        { &c.chime.text, S_CHM_DEF_TEXT, &c.chime.voice, false, L"ChimeText" },
        { &c.chime.halfText, S_CHM_DEF_TEXT, &c.chime.voice, false, L"ChimeHalfText" },
    };
    for (const Field& f : fields) {
        if (DefaultRefresh(*f.text, f.id, f.voice, f.keepEmpty) && !sec.empty()) SaveStringS(sec, f.key, *f.text);
    }
}

// 啟動讀完設定、或介面語言改變時呼叫。暫存中：設定檔對應的是基準值，目前的值等「套用 / 確定」才寫入
static void TmrRefreshDefaults() {
    if (g_tmrStage.on) {
        for (int k = 0; k < g_tmrStage.count; ++k) TmrRefreshCfg(g_tmrStage.base[k], TmrSec(k));
    }
    for (int i = 0; i < g_tmrCount; ++i) TmrRefreshCfg(g_tmr[i], g_tmrStage.on ? std::wstring() : TmrSec(i));
}

static void TmrStageBegin() { g_tmrStage.Begin(g_tmr, g_tmrCount, g_tmrMaster); }
static void TmrStageCommit() {
    g_tmrStage.Commit(g_tmr, g_tmrCount, g_tmrMaster, TmrCfgSame, TmrSaveAll, TmrSec, L"TimerCount", L"TimerMaster");
}

// 「取消」或關閉設定視窗：回到基準值。沒有被變更影響的組別照常計時；
// 被刪除 / 停用 / 改了模式或時間而歸零的組別，只還原設定
static void TmrStageCancel() {
    if (!g_tmrStage.on) return;
    int from[kTmrCount];          // 基準值第 j 組目前在第幾組 (-1 = 暫存期間被刪除)
    for (int j = 0; j < kTmrCount; ++j) {
        from[j] = -1;
        for (int k = 0; j < g_tmrStage.count && k < g_tmrCount; ++k) {
            if (g_tmr[k].uid == g_tmrStage.base[j].uid) from[j] = k;
        }
    }
    for (int k = 0; k < g_tmrCount; ++k) {
        if (g_tmrStage.Find(g_tmr[k].uid) < 0) TmrDestroy(k);   // 暫存期間新增的組別
    }
    for (int j = 0; j < kTmrCount; ++j) {
        if (from[j] < 0 || from[j] == j) continue;
        TmrStopAlarm(from[j]);   // 提示與音效別名依編號，搬移前先停掉
        TmrMciClose(from[j]);
    }
    TmrRun run[kTmrCount];
    TmrCfg cur[kTmrCount];
    for (int i = 0; i < kTmrCount; ++i) {
        run[i] = g_tmrRun[i];
        cur[i] = g_tmr[i];
    }
    for (int j = 0; j < kTmrCount; ++j) {
        g_tmrRun[j] = (from[j] >= 0) ? run[from[j]] : TmrRun();
        if (g_tmrRun[j].hwnd) SetWindowLongPtrW(g_tmrRun[j].hwnd, GWLP_USERDATA, (LONG_PTR)(j + 1));
        if (j < g_tmrStage.count) g_tmr[j] = g_tmrStage.base[j];
        else TmrSetDefaults(j);
    }
    g_tmrCount = g_tmrStage.count;
    g_tmrMaster = g_tmrStage.master;
    g_tmrStage.on = false;
    if (!IsWindow(g_hWnd)) return;   // 結束程式中
    for (int j = 0; j < g_tmrCount; ++j) {
        TmrRun& r = g_tmrRun[j];
        const TmrCfg& c = g_tmr[j];
        if (from[j] >= 0) {
            const TmrCfg& p = cur[from[j]];   // 取消前的預覽值
            if (p.mode != c.mode || p.durSec != c.durSec) {
                TmrReset(j);
            } else if (p.alarmH != c.alarmH || p.alarmM != c.alarmM || p.alarmS != c.alarmS || p.alarmRepeat != c.alarmRepeat ||
                       p.alarmDays != c.alarmDays || p.alarmOn != c.alarmOn || p.alarmPreMin != c.alarmPreMin || p.alarmBase != c.alarmBase ||
                       p.alarmErPre != c.alarmErPre || (c.alarmBase == 1 && p.clkAdjust != c.clkAdjust)) {
                TmrStopAlarm(j);
                r.ringing = false;
                r.preFired = false;
                r.nextFire = 0;   // TmrSync 會依已儲存的時間重新等待
            }
        }
        r.posDirty = true;
        TmrSync(j);
        if (r.msgHwnd) TmrPlaceMsg(j);
    }
    TmrRescheduleTick();
    TmrCoverTimer();
}

static void TmrShutdown() {
    if (g_hWnd) {
        KillTimer(g_hWnd, TIMER_TMRTICK);
        KillTimer(g_hWnd, TIMER_TMRCOVER);
        KillTimer(g_hWnd, TIMER_TMRHOVER);
        KillTimer(g_hWnd, TIMER_CLOCK);
        KillTimer(g_hWnd, TIMER_TMRSIZE);
    }
    InputHook(&g_tmrHook, WH_MOUSE_LL, TmrMouseHook, false);
    for (int i = 0; i < kTmrCount; ++i) TmrDestroy(i);
}

static bool TmrBrowseSound(HWND owner, std::wstring& path) { return BrowseFile(owner, T(S_TMR_SND_FILTER), L"*.mp3;*.wav;*.ogg;*.flac", path); }

// ---------------------------------------------------------------------------
//  標籤列 (自己畫的經典樣式)：選中的標籤凸起，與下方的頁面相連 (選中的標籤下方沒有線)，其他標籤下方有線。
//  視窗只涵蓋標籤列與頁面的外框 (用 SetWindowRgn 挖掉中間)，頁面裡的控制項不會被它蓋住或重繪到。
//  訊息：TMT_ADD (lp = 文字)、TMT_SETCOUNT (wp = 要顯示的標籤數，其餘隱藏)、TMT_SETSEL / TMT_GETSEL。
//  使用者按了另一個標籤時，傳 WM_COMMAND (通知碼 TMN_SEL) 給父視窗。
// ---------------------------------------------------------------------------
#define TMT_ADD (WM_USER + 101)
#define TMT_SETCOUNT (WM_USER + 102)
#define TMT_SETSEL (WM_USER + 103)
#define TMT_GETSEL (WM_USER + 104)
#define TMT_SETTEXT (WM_USER + 105)   // wp = 第幾個標籤，lp = 文字
#define TMN_SEL 0x7101

struct TmrTabs {
    std::vector<std::wstring> items;
    int shown, sel, tabH;
    HFONT font;
    TmrTabs() : shown(0), sel(0), tabH(24), font(NULL) {}
};

// 計算每個標籤的範圍；同時更新標籤列的高度 (tabH)。未選中的標籤上緣低 2 像素，選中的標籤左右各寬 2 像素並蓋住下方的線
static void TmrTabsLayout(HWND hwnd, TmrTabs* d, std::vector<RECT>& out) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, d->font ? (HGDIOBJ)d->font : GetStockObject(DEFAULT_GUI_FONT));
    TEXTMETRICW tm;
    ZeroMemory(&tm, sizeof(tm));
    GetTextMetricsW(dc, &tm);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    if (dpi <= 0) dpi = 96;
    d->tabH = (int)tm.tmHeight + MulDiv(10, dpi, 96);
    int y0 = d->tabH - 1;
    int pad = MulDiv(10, dpi, 96);
    int x = 2;
    out.clear();
    for (int k = 0; k < d->shown && k < (int)d->items.size(); ++k) {
        SIZE sz;
        sz.cx = 0;
        sz.cy = 0;
        GetTextExtentPoint32W(dc, d->items[(size_t)k].c_str(), (int)d->items[(size_t)k].size(), &sz);
        RECT r;
        r.left = x;
        r.right = x + sz.cx + pad * 2;
        if (k == d->sel) {
            r.left -= 2;
            r.right += 2;
            r.top = 0;
            r.bottom = y0 + 1;
        } else {
            r.top = 2;
            r.bottom = y0;
        }
        out.push_back(r);
        x += sz.cx + pad * 2;
    }
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
}

static void TmrTabsRegion(HWND hwnd, TmrTabs* d) {
    RECT cr;
    GetClientRect(hwnd, &cr);
    int W = cr.right, H = cr.bottom;
    std::vector<RECT> tabs;
    TmrTabsLayout(hwnd, d, tabs);
    int y0 = d->tabH - 1;
    HRGN rg = CreateRectRgn(0, 0, W, y0 + 2);
    int parts[3][4] = { { 0, y0, 2, H }, { W - 2, y0, W, H }, { 0, H - 2, W, H } };
    for (int k = 0; k < 3; ++k) {
        HRGN p = CreateRectRgn(parts[k][0], parts[k][1], parts[k][2], parts[k][3]);
        CombineRgn(rg, rg, p, RGN_OR);
        DeleteObject(p);
    }
    const INT_PTR top = (INT_PTR)GetPropW(hwnd, L"SdTop"), bot = (INT_PTR)GetPropW(hwnd, L"SdBot");   // 設定視窗捲動時的可見範圍 (值 + 1；沒有設定 = 0)
    if (top && bot) {
        HRGN v = CreateRectRgn(0, (int)top - 1, W, (int)bot - 1);
        CombineRgn(rg, rg, v, RGN_AND);
        DeleteObject(v);
    }
    SetWindowRgn(hwnd, rg, TRUE);   // 區域交給系統管理，不需要自己釋放
}

static void TmrTabsFill(HDC dc, int l, int t, int r, int b, COLORREF col) {
    if (r <= l || b <= t) return;
    RECT rc;
    rc.left = l;
    rc.top = t;
    rc.right = r;
    rc.bottom = b;
    SetDCBrushColor(dc, col);
    FillRect(dc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
}

static LRESULT CALLBACK TmrTabsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    TmrTabs* d = (TmrTabs*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR) new TmrTabs());
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_NCDESTROY:
        delete d;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_SETFONT:
        d->font = (HFONT)wp;
        TmrTabsRegion(hwnd, d);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_SIZE:
        TmrTabsRegion(hwnd, d);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case TMT_ADD:
        d->items.push_back((LPCWSTR)lp);
        d->shown = (int)d->items.size();
        TmrTabsRegion(hwnd, d);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case TMT_SETTEXT:
        if (wp < d->items.size() && d->items[wp] != (LPCWSTR)lp) {
            d->items[wp] = (LPCWSTR)lp;
            TmrTabsRegion(hwnd, d);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case TMT_SETCOUNT:
        d->shown = std::max(0, std::min((int)wp, (int)d->items.size()));
        if (d->sel >= d->shown) d->sel = 0;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case TMT_SETSEL:
        d->sel = std::max(0, std::min((int)wp, std::max(0, d->shown - 1)));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case TMT_GETSEL:
        return d->sel;
    case WM_LBUTTONDOWN: {
        SendMessageW(GetParent(hwnd), WM_LBUTTONDOWN, wp, 0);   // 點標籤列也算離開輸入框
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        std::vector<RECT> tabs;
        TmrTabsLayout(hwnd, d, tabs);
        for (size_t k = 0; k < tabs.size(); ++k) {
            POINT p;
            p.x = x;
            p.y = y;
            if (PtInRect(&tabs[k], p) && (int)k != d->sel) {
                d->sel = (int)k;
                InvalidateRect(hwnd, NULL, FALSE);
                HWND parent = GetParent(hwnd);
                if (parent) SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), TMN_SEL), (LPARAM)hwnd);
                break;
            }
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT cr;
        GetClientRect(hwnd, &cr);
        int W = cr.right, H = cr.bottom;
        std::vector<RECT> tabs;
        TmrTabsLayout(hwnd, d, tabs);
        int y0 = d->tabH - 1;
        COLORREF face = GetSysColor(COLOR_BTNFACE), hi = GetSysColor(COLOR_3DHILIGHT), sh = GetSysColor(COLOR_3DSHADOW), dk = GetSysColor(COLOR_3DDKSHADOW);
        TmrTabsFill(dc, 0, 0, W, H, face);
        // 頁面的外框：上緣 (選中的標籤下方除外)、左、右、下
        TmrTabsFill(dc, 0, y0, W, y0 + 1, hi);
        TmrTabsFill(dc, 0, y0, 1, H, hi);
        TmrTabsFill(dc, W - 1, y0, W, H, dk);
        TmrTabsFill(dc, W - 2, y0 + 1, W - 1, H - 1, sh);
        TmrTabsFill(dc, 0, H - 1, W, H, dk);
        TmrTabsFill(dc, 1, H - 2, W - 1, H - 1, sh);
        HGDIOBJ old = SelectObject(dc, d->font ? (HGDIOBJ)d->font : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
        for (int pass = 0; pass < 2; ++pass) {   // 先畫未選中的標籤，最後畫選中的 (蓋在最上面)
            for (size_t k = 0; k < tabs.size(); ++k) {
                bool selected = ((int)k == d->sel);
                if (selected != (pass == 1)) continue;
                const RECT& r = tabs[k];
                TmrTabsFill(dc, r.left, r.top, r.right, r.bottom, face);
                TmrTabsFill(dc, r.left, r.top + 1, r.left + 1, r.bottom, hi);        // 左
                TmrTabsFill(dc, r.left + 1, r.top, r.right - 1, r.top + 1, hi);      // 上
                TmrTabsFill(dc, r.right - 1, r.top + 1, r.right, r.bottom, dk);      // 右 (外)
                TmrTabsFill(dc, r.right - 2, r.top + 1, r.right - 1, r.bottom, sh);  // 右 (內)
                RECT tr = r;
                if (!selected) tr.top += 1;
                DrawTextW(dc, d->items[k].c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }
        SelectObject(dc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void TmrRegisterTabBar() {
    static bool reg = false;
    if (reg) return;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TmrTabsProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));   // IDC_ARROW
    wc.lpszClassName = L"ClientManagerTabBar";
    RegisterClassExW(&wc);
    reg = true;
}
