// ClientManager 模組：滑鼠鍵
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  滑鼠鍵：用鍵盤 (方向鍵 / WASD / 右方數字鍵 8246) 控制滑鼠移動
//  以全域鍵盤勾點 (WH_KEYBOARD_LL) 接管所選的 4 個按鍵：單擊移動 1 像素，長按超過門檻後依時間加速。
//  只有總開關開啟時才安裝勾點；只有按著方向鍵時才有計時器，平常不佔 CPU。
// ---------------------------------------------------------------------------
static const int kMkHoldMin = 50, kMkHoldMax = 2000;
static const int kMkStartMin = 10, kMkStartMax = 3000;
static const int kMkAccelMin = 0, kMkAccelMax = 20000;
static const int kMkMaxMin = 50, kMkMaxMax = 10000;
static const int kMkSlowMin = 5, kMkSlowMax = 100;
static const int kMkFastMin = 100, kMkFastMax = 1000;

struct MkCfg {
    bool master;       // 總開關
    int keySet;        // 0 = 上下左右方向鍵，1 = WASD，2 = 右方數字鍵 8246
    int holdMs;        // 長按判定門檻 (毫秒)
    int startSpeed;    // 起始速度 (像素 / 秒)
    int accel;         // 加速度 (像素 / 秒^2)
    int maxSpeed;      // 最大速度 (像素 / 秒)
    int curve;         // 0 = 線性，1 = 指數
    bool mods;         // 修飾鍵：Shift = 慢速，Ctrl = 快速
    int slowPct;       // Shift 的速度倍率 (%)
    int fastPct;       // Ctrl 的速度倍率 (%)
    bool gameOnly;     // 只在遊戲視窗為前景時接管
    bool intercept;    // 攔截原本的輸入 (低階鍵盤勾點，吃掉按鍵)；關閉 = 用 Raw Input 旁聽，按鍵仍會送給遊戲
    bool acceptSim;    // 接受遠端控制 / 其他程式模擬 (SendInput) 的按鍵
    bool looseExt;     // 模擬的方向鍵不檢查「擴充」旗標 (部分遠端軟體送出的方向鍵沒有這個旗標)
    int moveMode;      // 游標移動方式：0 = SetCursorPos，1 = SendInput (模擬滑鼠輸入)
    bool debug;        // 診斷：把按鍵事件記錄在「關於」頁的記錄 (不寫入檔案)
};
static MkCfg g_mk = { false, 0, 300, 200, 1200, 1500, 0, true, 25, 300, false, true, true, true, 0, false };

// 設定視窗開啟期間，放大鏡 / 滑鼠鍵的變更只即時預覽；「套用」「確定」才寫入 ini，「取消」回復成這份備份
static MagCfg g_magBack;
static MkCfg g_mkBack;

static void MkLoadSettings() {
    g_mk.master = IniBool(L"MouseKeyMaster", 0);
    g_mk.keySet = IniInt(L"MouseKeySet", 0, 0, 2);
    g_mk.holdMs = IniInt(L"MouseKeyHoldMs", 300, kMkHoldMin, kMkHoldMax);
    g_mk.startSpeed = IniInt(L"MouseKeyStartSpeed", 200, kMkStartMin, kMkStartMax);
    g_mk.accel = IniInt(L"MouseKeyAccel", 1200, kMkAccelMin, kMkAccelMax);
    g_mk.maxSpeed = IniInt(L"MouseKeyMaxSpeed", 1500, kMkMaxMin, kMkMaxMax);
    g_mk.curve = IniInt(L"MouseKeyCurve", 0, 0, 1);
    g_mk.mods = IniBool(L"MouseKeyModifiers", 1);
    g_mk.slowPct = IniInt(L"MouseKeySlowPercent", 25, kMkSlowMin, kMkSlowMax);
    g_mk.fastPct = IniInt(L"MouseKeyFastPercent", 300, kMkFastMin, kMkFastMax);
    g_mk.gameOnly = IniBool(L"MouseKeyGameOnly", 0);
    g_mk.intercept = IniBool(L"MouseKeyIntercept", 1);
    g_mk.acceptSim = IniBool(L"MouseKeyAcceptSimulated", 1);
    g_mk.looseExt = IniBool(L"MouseKeyLooseExtended", 1);
    g_mk.moveMode = IniInt(L"MouseKeyMoveMode", 0, 0, 1);
    g_mk.debug = IniBool(L"MouseKeyDebug", 0);
}

static void MkSaveAll() {
    SaveInt(L"MouseKeyMaster", g_mk.master ? 1 : 0);
    SaveInt(L"MouseKeySet", g_mk.keySet);
    SaveInt(L"MouseKeyHoldMs", g_mk.holdMs);
    SaveInt(L"MouseKeyStartSpeed", g_mk.startSpeed);
    SaveInt(L"MouseKeyAccel", g_mk.accel);
    SaveInt(L"MouseKeyMaxSpeed", g_mk.maxSpeed);
    SaveInt(L"MouseKeyCurve", g_mk.curve);
    SaveInt(L"MouseKeyModifiers", g_mk.mods ? 1 : 0);
    SaveInt(L"MouseKeySlowPercent", g_mk.slowPct);
    SaveInt(L"MouseKeyFastPercent", g_mk.fastPct);
    SaveInt(L"MouseKeyGameOnly", g_mk.gameOnly ? 1 : 0);
    SaveInt(L"MouseKeyIntercept", g_mk.intercept ? 1 : 0);
    SaveInt(L"MouseKeyAcceptSimulated", g_mk.acceptSim ? 1 : 0);
    SaveInt(L"MouseKeyLooseExtended", g_mk.looseExt ? 1 : 0);
    SaveInt(L"MouseKeyMoveMode", g_mk.moveMode);
    SaveInt(L"MouseKeyDebug", g_mk.debug ? 1 : 0);
}

static void MkSaveMissing() {
    if (!IniHasS(L"Settings", L"MouseKeyMaster")) SaveInt(L"MouseKeyMaster", g_mk.master ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeySet")) SaveInt(L"MouseKeySet", g_mk.keySet);
    if (!IniHasS(L"Settings", L"MouseKeyHoldMs")) SaveInt(L"MouseKeyHoldMs", g_mk.holdMs);
    if (!IniHasS(L"Settings", L"MouseKeyStartSpeed")) SaveInt(L"MouseKeyStartSpeed", g_mk.startSpeed);
    if (!IniHasS(L"Settings", L"MouseKeyAccel")) SaveInt(L"MouseKeyAccel", g_mk.accel);
    if (!IniHasS(L"Settings", L"MouseKeyMaxSpeed")) SaveInt(L"MouseKeyMaxSpeed", g_mk.maxSpeed);
    if (!IniHasS(L"Settings", L"MouseKeyCurve")) SaveInt(L"MouseKeyCurve", g_mk.curve);
    if (!IniHasS(L"Settings", L"MouseKeyModifiers")) SaveInt(L"MouseKeyModifiers", g_mk.mods ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeySlowPercent")) SaveInt(L"MouseKeySlowPercent", g_mk.slowPct);
    if (!IniHasS(L"Settings", L"MouseKeyFastPercent")) SaveInt(L"MouseKeyFastPercent", g_mk.fastPct);
    if (!IniHasS(L"Settings", L"MouseKeyGameOnly")) SaveInt(L"MouseKeyGameOnly", g_mk.gameOnly ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyIntercept")) SaveInt(L"MouseKeyIntercept", g_mk.intercept ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyAcceptSimulated")) SaveInt(L"MouseKeyAcceptSimulated", g_mk.acceptSim ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyLooseExtended")) SaveInt(L"MouseKeyLooseExtended", g_mk.looseExt ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyMoveMode")) SaveInt(L"MouseKeyMoveMode", g_mk.moveMode);
    if (!IniHasS(L"Settings", L"MouseKeyDebug")) SaveInt(L"MouseKeyDebug", g_mk.debug ? 1 : 0);
}

// 以下的引擎 (攔截 / Raw Input / 計時器) 在輸入執行緒上執行，讀的是這份副本；g_mk 改完要呼叫 MkPublish
static MkCfg g_mkRun = g_mk;
static void MkPublish() {
    InputCall([] { g_mkRun = g_mk; });
}

static HHOOK g_mkHook = NULL;
static UINT_PTR g_mkTimer = 0;
static bool g_mkDown[4] = { false, false, false, false };   // 目前按住的方向：上、下、左、右
static bool g_mkMoving = false;                             // 已超過長按門檻，正在持續移動
static double g_mkHoldStart = 0, g_mkLast = 0;              // 秒 (QueryPerformanceCounter)
static double g_mkAccX = 0, g_mkAccY = 0;                   // 不足 1 像素的餘數

static double MkNow() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (double)q.QuadPart / g_qpcFreq;
}

static bool MkAnyDown() {
    return g_mkDown[0] || g_mkDown[1] || g_mkDown[2] || g_mkDown[3];
}

static void MkStopTimer() {
    if (g_mkTimer) {
        KillTimer(NULL, g_mkTimer);
        g_mkTimer = 0;
    }
}

static void MkReset() {
    for (int i = 0; i < 4; ++i) g_mkDown[i] = false;
    g_mkMoving = false;
    g_mkAccX = g_mkAccY = 0;
    MkStopTimer();
}

// 這個按鍵是哪個方向 (0 上、1 下、2 左、3 右)；不是所選按鍵組的按鍵回傳 -1
// ext = 「擴充」旗標；injected = 其他程式 / 遠端軟體模擬的按鍵
static int MkDirOf(DWORD vk, bool ext, bool injected) {
    if (g_mkRun.keySet == 1) {
        if (vk == 'W') return 0;
        if (vk == 'S') return 1;
        if (vk == 'A') return 2;
        if (vk == 'D') return 3;
        return -1;
    }
    if (g_mkRun.keySet == 2) {
        if (vk == VK_NUMPAD8) return 0;
        if (vk == VK_NUMPAD2) return 1;
        if (vk == VK_NUMPAD4) return 2;
        if (vk == VK_NUMPAD6) return 3;
    }
    // 方向鍵：獨立的方向鍵有「擴充」旗標；NumLock 關閉時，右方數字鍵 8 2 4 6 會變成沒有擴充旗標的方向鍵
    bool extOk = (ext == (g_mkRun.keySet != 2));
    if (!extOk && injected && g_mkRun.looseExt && g_mkRun.keySet != 2) extOk = true;   // 部分遠端軟體送出的方向鍵沒有擴充旗標：模擬的按鍵不檢查
    if (extOk) {
        if (vk == VK_UP) return 0;
        if (vk == VK_DOWN) return 1;
        if (vk == VK_LEFT) return 2;
        if (vk == VK_RIGHT) return 3;
    }
    return -1;
}

// 要讓按鍵照常送給前景視窗的情況：按著 Alt / Windows 鍵 (Alt+方向鍵等系統組合鍵)、本工具自己的視窗在前景 (設定視窗與選單要能用方向鍵操作)、
// 以及設定了「只在遊戲視窗為前景時啟用」但前景不是遊戲
static bool MkShouldPass() {
    if ((GetAsyncKeyState(VK_MENU) & 0x8000) || (GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000)) return true;
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid == GetCurrentProcessId()) return true;
    }
    if (g_mkRun.gameOnly && !IsGameForegroundShared(fg)) return true;
    return false;
}

// 長按超過門檻後經過 t 秒的速度 (像素 / 秒)。指數曲線的起始加速度與線性相同，之後越來越快
static double MkSpeedAt(double t) {
    double v0 = (double)g_mkRun.startSpeed, a = (double)g_mkRun.accel;
    double v = v0 + a * t;
    if (g_mkRun.curve == 1) v = v0 * std::exp(std::min(50.0, a * t / v0));
    return std::min(v, (double)std::max(g_mkRun.maxSpeed, g_mkRun.startSpeed));
}

// 游標移動：0 = SetCursorPos (精準)；1 = SendInput 的絕對座標移動 (會產生真的滑鼠輸入事件，部分遠端軟體 / 遊戲才看得到)
static void MkMoveBy(int dx, int dy) {
    POINT p;
    if (!GetCursorPos(&p)) return;
    int nx = p.x + dx, ny = p.y + dy;
    if (g_mkRun.moveMode == 1) {
        int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (vw > 0 && vh > 0) {
            nx = std::max(vx, std::min(vx + vw - 1, nx));
            ny = std::max(vy, std::min(vy + vh - 1, ny));
            INPUT in;
            ZeroMemory(&in, sizeof(in));
            in.type = INPUT_MOUSE;
            in.mi.dx = (LONG)(((long long)(nx - vx) * 65536 + vw - 1) / vw);   // 正規化座標 (向上取整才會落在正確的像素)
            in.mi.dy = (LONG)(((long long)(ny - vy) * 65536 + vh - 1) / vh);
            in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            if (SendInput(1, &in, sizeof(INPUT)) == 1) return;
        }
    }
    SetCursorPos(nx, ny);
}

static void MkTap(int d) {
    static const int dxs[4] = { 0, 0, -1, 1 }, dys[4] = { -1, 1, 0, 0 };
    MkMoveBy(dxs[d], dys[d]);
}

static void CALLBACK MkTimerProc(HWND, UINT, UINT_PTR, DWORD) {
    if (!MkAnyDown()) {
        MkStopTimer();
        return;
    }
    HWND fg = GetForegroundWindow();
    if (!fg || (g_mkRun.gameOnly && !IsGameForegroundShared(fg))) {   // 沒有前景視窗 = 在安全桌面 (UAC / Ctrl+Alt+Del)，收不到放開按鍵的事件，所以直接停止
        MkReset();
        return;
    }
    double now = MkNow();
    double dt = std::min(0.1, now - g_mkLast);
    g_mkLast = now;
    double heldMs = (now - g_mkHoldStart) * 1000.0;
    if (heldMs < (double)g_mkRun.holdMs) return;   // 還在判定門檻內：只有按下時的 1 像素
    double over = (heldMs - (double)g_mkRun.holdMs) / 1000.0;
    if (!g_mkMoving) {
        g_mkMoving = true;
        dt = std::min(dt, over);
    }
    int dx = (g_mkDown[3] ? 1 : 0) - (g_mkDown[2] ? 1 : 0);
    int dy = (g_mkDown[1] ? 1 : 0) - (g_mkDown[0] ? 1 : 0);
    if (dx == 0 && dy == 0) return;
    double v = MkSpeedAt(over);
    if (g_mkRun.mods) {   // 倍率套用在最後的速度上，所以 Ctrl 不受最大速度限制
        if (GetAsyncKeyState(VK_SHIFT) & 0x8000) v *= g_mkRun.slowPct / 100.0;
        else if (GetAsyncKeyState(VK_CONTROL) & 0x8000) v *= g_mkRun.fastPct / 100.0;
    }
    double len = std::sqrt((double)(dx * dx + dy * dy));   // 斜向時速度和單向相同
    g_mkAccX += dx / len * v * dt;
    g_mkAccY += dy / len * v * dt;
    int ix = (int)g_mkAccX, iy = (int)g_mkAccY;
    if (ix == 0 && iy == 0) return;
    g_mkAccX -= ix;
    g_mkAccY -= iy;
    MkMoveBy(ix, iy);
}

// 診斷：只記錄可能是滑鼠鍵的按鍵 (方向鍵、WASD、右方數字鍵 8 2 4 6)
static bool MkIsCandidateVk(DWORD vk) {
    return vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D' ||
           vk == VK_NUMPAD8 || vk == VK_NUMPAD2 || vk == VK_NUMPAD4 || vk == VK_NUMPAD6;
}

static void MkDbgLog(const char* src, DWORD vk, DWORD scan, bool ext, bool injected, bool down, const char* result) {
    char b[200];
    snprintf(b, sizeof(b), "t=%llu %s vk=0x%02X scan=0x%02X ext=%d injected=%d %s -> %s", (unsigned long long)(GetTickCount64() % 1000000ULL), src, (unsigned)vk,
             (unsigned)scan, ext ? 1 : 0, injected ? 1 : 0, down ? "down" : "up", result);
    std::lock_guard<std::mutex> lk(g_mkDbgMx);
    g_mkDbgLines.push_back(b);
    if (g_mkDbgLines.size() > 60) g_mkDbgLines.erase(g_mkDbgLines.begin(), g_mkDbgLines.begin() + (g_mkDbgLines.size() - 60));
}

// 共用的按鍵處理 (低階鍵盤勾點與 Raw Input 都呼叫這裡)。回傳 true = 這個事件屬於滑鼠鍵 (攔截模式下要吃掉)
static bool MkKeyEvent(DWORD vk, DWORD scan, bool ext, bool injected, bool down, const char* src) {
    const char* why = "ignored: not a mouse key (key set / extended flag)";
    bool taken = false, repeat = false;
    int d = -1;
    if (injected && !g_mkRun.acceptSim) {
        why = "ignored: simulated key (option off)";
    } else {
        d = MkDirOf(vk, ext, injected);
    }
    if (d >= 0) {
        if (down) {
            if (g_mkDown[d]) {   // 按住時系統送出的重複按鍵
                taken = true;
                repeat = true;
                why = "repeat";
            } else if (MkShouldPass()) {
                why = "passed: Alt/Win held, own window in front, or game not in front";
            } else {
                bool first = !MkAnyDown();
                g_mkDown[d] = true;
                if (first) {
                    double now = MkNow();
                    g_mkHoldStart = now;
                    g_mkLast = now;
                    g_mkMoving = false;
                    g_mkAccX = g_mkAccY = 0;
                    if (!g_mkTimer) g_mkTimer = SetTimer(NULL, 0, 8, MkTimerProc);
                }
                if (!g_mkMoving) MkTap(d);   // 單擊：移動 1 像素
                taken = true;
                why = "accepted";
            }
        } else {
            if (g_mkDown[d]) {   // 只處理自己接管的按鍵的放開事件
                g_mkDown[d] = false;
                if (!MkAnyDown()) MkReset();
                taken = true;
                why = "accepted (release)";
            } else {
                why = "release not tracked";
            }
        }
    }
    if (g_mkRun.debug && !repeat && MkIsCandidateVk(vk)) MkDbgLog(src, vk, scan, ext, injected, down, why);
    return taken;
}

static LRESULT CALLBACK MkKeyboardProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && lp) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        bool down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN), up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
        if (down || up) {
            if (MkKeyEvent(k->vkCode, k->scanCode, (k->flags & LLKHF_EXTENDED) != 0, (k->flags & LLKHF_INJECTED) != 0, down, "hook")) return 1;   // 攔截：吃掉
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

// 旁聽模式 (不攔截)：用 Raw Input 接收鍵盤事件，按鍵仍照常送給遊戲與其他程式。
// 模擬的按鍵 (SendInput / 遠端軟體) 的 hDevice 是 NULL
static HWND g_mkRawWnd = NULL;
static bool g_mkRawClass = false;

static LRESULT CALLBACK MkRawProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT) {
        UINT size = 0;
        if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, NULL, &size, sizeof(RAWINPUTHEADER)) == 0 && size > 0 && size <= 256) {
            alignas(RAWINPUT) BYTE buf[256];
            if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == size) {
                const RAWINPUT* ri = (const RAWINPUT*)buf;
                if (ri->header.dwType == RIM_TYPEKEYBOARD && ri->data.keyboard.VKey != 0xFF) {
                    const RAWKEYBOARD& k = ri->data.keyboard;
                    MkKeyEvent(k.VKey, k.MakeCode, (k.Flags & RI_KEY_E0) != 0, ri->header.hDevice == NULL, (k.Flags & RI_KEY_BREAK) == 0, "raw");
                }
            }
        }
    }
    return DefWindowProcW(h, msg, wp, lp);   // WM_INPUT 必須交給 DefWindowProc 讓系統清理
}

static bool MkRawStart() {
    if (g_mkRawWnd) return true;
    if (!g_mkRawClass) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MkRawProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerMouseKeyRaw";
        if (!RegisterClassExW(&wc)) return false;
        g_mkRawClass = true;
    }
    g_mkRawWnd = CreateWindowExW(0, L"MabinogiClientManagerMouseKeyRaw", L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, g_hInst, NULL);   // 不會顯示的視窗，只用來接收 WM_INPUT
    if (!g_mkRawWnd) return false;
    RAWINPUTDEVICE rid;
    rid.usUsagePage = 0x01;   // 一般桌面
    rid.usUsage = 0x06;       // 鍵盤
    rid.dwFlags = RIDEV_INPUTSINK;   // 不在前景也接收
    rid.hwndTarget = g_mkRawWnd;
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        DestroyWindow(g_mkRawWnd);
        g_mkRawWnd = NULL;
        return false;
    }
    return true;
}

static void MkRawStop() {
    if (!g_mkRawWnd) return;
    RAWINPUTDEVICE rid;
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x06;
    rid.dwFlags = RIDEV_REMOVE;
    rid.hwndTarget = NULL;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
    DestroyWindow(g_mkRawWnd);
    g_mkRawWnd = NULL;
}

// 把目前的設定套用：沒啟用就移除勾點 / Raw Input (不佔 CPU)；攔截模式用低階勾點，旁聽模式用 Raw Input
static void MkSyncOnInput() {
    MkReset();
    bool wantHook = g_mkRun.master && g_mkRun.intercept;
    bool wantRaw = g_mkRun.master && !g_mkRun.intercept;
    if (wantHook) {
        if (!g_mkHook) g_mkHook = SetWindowsHookExW(WH_KEYBOARD_LL, MkKeyboardProc, g_hInst, 0);
    } else if (g_mkHook) {
        UnhookWindowsHookEx(g_mkHook);
        g_mkHook = NULL;
    }
    if (wantRaw) MkRawStart();
    else MkRawStop();
}

static void MkSync() {
    MkPublish();
    InputCall(MkSyncOnInput);
}

static void MkShutdown() {
    InputCall([] {
        MkReset();
        if (g_mkHook) {
            UnhookWindowsHookEx(g_mkHook);
            g_mkHook = NULL;
        }
        MkRawStop();
    });
}

// 設定視窗的頁面 (左側選單)
enum SetPage { SP_WINDOW = 0, SP_PRIO, SP_CPU, SP_MON, SP_IMG, SP_TMR, SP_MAG, SP_MK, SP_MIR, SP_DYE, SP_OTHER, SP_ABOUT, SP_MKX, SP_COUNT };   // SP_MKX (滑鼠鍵的輸入方式進階設定) 不在左側分類清單，由滑鼠鍵頁的按鈕進入
static const int kSpNavCount = SP_MKX;   // 左側分類清單的項目數
#define WM_SD_SELPAGE (WM_APP + 10)   // 切換到指定的頁面 (wp = 頁面)
#define WM_SD_MAGCHANGED (WM_APP + 14)   // 放大鏡：總開關在視窗外被變更 (選單)，重新載入此頁
#define WM_SD_MKCHANGED (WM_APP + 15)   // 滑鼠鍵：總開關在視窗外被變更 (選單)，重新載入此頁
#define WM_SD_TMRCHANGED (WM_APP + 13)   // 倒數/計時器：總開關等在視窗外被變更 (選單)，重新載入此頁
#define WM_SD_MKPUB (WM_APP + 20)   // 滑鼠鍵：頁面的控制項處理完後，把設定交給輸入執行緒
#define WM_SD_LANG (WM_APP + 19)   // 介面語言在視窗外被變更 (選單)，以新語言重新建立視窗
#define WM_SD_IMGCHANGED (WM_APP + 11)   // 圖片置頂：圖片被拖曳 / 縮放 / 微調 (wp = 組別，-1 = 全部重新載入)

static const wchar_t* PrioName(int lv);
static const wchar_t* IoName(int lv);
static std::wstring CoreTypeText(int core);
static void HandleCommand(int id);

enum MonDlgIds {
    MD_CPU = 2001, MD_CPU_PCT, MD_CPU_ACT, MD_RAM, MD_RAM_PCT, MD_RAM_ACT, MD_GPU, MD_VRAM, MD_VRAM_PCT, MD_VRAM_ACT, MD_FPS, MD_LAT,
    MD_ENABLE, MD_LAYOUT, MD_SEP, MD_INTERVAL, MD_METHOD, MD_LATMETHOD, MD_ORDER, MD_FONT, MD_TEXTCOLOR, MD_TEXTSWATCH, MD_OUTLINE, MD_OUTSWATCH, MD_OPACITY, MD_BGCOLOR, MD_BGSWATCH,
    MD_LOCKNOBG, MD_FGONLY, MD_LOCK, MD_RESETPOS, MD_APPLY, MD_LIMSTYLE
};

struct MonDlgCtx {
    OvSettings before;   // 開啟視窗時的狀態 (按取消時回復)
    HBRUSH sw[3];        // 三個色塊預覽用的筆刷
    int dragIdx;         // 順序清單拖曳中的項目
    int insertPos;       // 順序清單目前顯示插入線的位置 (-1 = 沒有)
};

static const int kOvIntervals[] = { 500, 1000, 2000 };
static const int kOvIntervalCount = (int)(sizeof(kOvIntervals) / sizeof(kOvIntervals[0]));
static const int kOvFontSizes[] = { 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 32, 36, 48, 64, 72 };   // 所有「文字大小」選單共用
static const int kOvFontCount = (int)(sizeof(kOvFontSizes) / sizeof(kOvFontSizes[0]));
static const int kOvOpacities[] = { 100, 90, 80, 70, 60, 50, 40 };
static const int kOvOpacityCount = (int)(sizeof(kOvOpacities) / sizeof(kOvOpacities[0]));

static bool DlgChecked(HWND dlg, int id) {
    return SendDlgItemMessageW(dlg, id, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

static void DlgSetChecked(HWND dlg, int id, bool v) {
    CheckDlgButton(dlg, id, v ? BST_CHECKED : BST_UNCHECKED);
}

static void ComboAdd(HWND dlg, int id, const wchar_t* label, int value) {
    LRESULT i = SendDlgItemMessageW(dlg, id, CB_ADDSTRING, 0, (LPARAM)label);
    SendDlgItemMessageW(dlg, id, CB_SETITEMDATA, (WPARAM)i, (LPARAM)value);
}

static int ComboValue(HWND dlg, int id, int def) {
    LRESULT sel = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
    if (sel < 0) return def;
    return (int)SendDlgItemMessageW(dlg, id, CB_GETITEMDATA, (WPARAM)sel, 0);
}

// kind：0 = 字體大小、1 = 不透明度、2 = 更新頻率
static std::wstring ComboLabel(int kind, int v) {
    wchar_t b[48];
    if (kind == 0) {
        wsprintfW(b, L"%d pt", v);
    } else if (kind == 1) {
        wsprintfW(b, L"%d%%", v);
    } else {
        if (v == 500) return T(S_MON_EVERY_05);
        if (v == 1000) return T(S_MON_EVERY_1);
        if (v == 2000) return T(S_MON_EVERY_2);
        wsprintfW(b, L"%d ms", v);
    }
    return b;
}

// 下拉選單列出預設值；目前的值如果不在預設值裡 (例如手動改了 ini)，會多加一個項目保留原值，不會被改掉
static void ComboFill(HWND dlg, int id, const int* vals, int n, int cur, int kind) {
    int sel = -1;
    for (int i = 0; i < n; ++i) {
        ComboAdd(dlg, id, ComboLabel(kind, vals[i]).c_str(), vals[i]);
        if (vals[i] == cur) sel = i;
    }
    if (sel < 0) {
        ComboAdd(dlg, id, ComboLabel(kind, cur).c_str(), cur);
        sel = n;
    }
    SendDlgItemMessageW(dlg, id, CB_SETCURSEL, (WPARAM)sel, 0);
}

static void UpdateSwatch(HWND dlg, MonDlgCtx* c, int idx) {
    static const int editIds[3] = { MD_TEXTCOLOR, MD_OUTLINE, MD_BGCOLOR };
    static const int swIds[3] = { MD_TEXTSWATCH, MD_OUTSWATCH, MD_BGSWATCH };
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, editIds[idx], b, 32);
    unsigned v;
    COLORREF col = ParseHex6(b, &v) ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (c->sw[idx]) DeleteObject(c->sw[idx]);
    c->sw[idx] = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, swIds[idx]), NULL, TRUE);
}

// 讀取視窗上的所有設定；色碼格式不對時提示並回傳 false (strict = false：預覽用，不提示、沿用目前的顏色)
static bool ReadMonDlg(HWND dlg, OvSettings& s, bool strict = true) {
    s = CaptureOv();   // 位置等不在視窗上的項目沿用目前的值
    s.cpu = DlgChecked(dlg, MD_CPU);
    s.cpuPct = DlgChecked(dlg, MD_CPU_PCT);
    s.cpuGhz = DlgChecked(dlg, MD_CPU_ACT);
    s.ram = DlgChecked(dlg, MD_RAM);
    s.ramPct = DlgChecked(dlg, MD_RAM_PCT);
    s.ramMb = DlgChecked(dlg, MD_RAM_ACT);
    s.gpu = DlgChecked(dlg, MD_GPU);
    s.vram = DlgChecked(dlg, MD_VRAM);
    s.vramPct = DlgChecked(dlg, MD_VRAM_PCT);
    s.vramMb = DlgChecked(dlg, MD_VRAM_ACT);
    s.fps = DlgChecked(dlg, MD_FPS);
    s.latency = DlgChecked(dlg, MD_LAT);
    s.layout = ComboValue(dlg, MD_LAYOUT, s.layout);
    s.limitStyle = ComboValue(dlg, MD_LIMSTYLE, s.limitStyle);
    s.cpuMethod = ComboValue(dlg, MD_METHOD, s.cpuMethod);
    s.latMethod = ComboValue(dlg, MD_LATMETHOD, s.latMethod);
    s.enabled = DlgChecked(dlg, MD_ENABLE);
    {
        wchar_t sb[32];
        sb[0] = 0;
        GetDlgItemTextW(dlg, MD_SEP, sb, 32);
        std::wstring sp = sb;
        while (!sp.empty() && sp[0] == L' ') sp.erase(0, 1);
        while (!sp.empty() && sp[sp.size() - 1] == L' ') sp.erase(sp.size() - 1, 1);
        s.separator = sp;
        s.order.clear();
        int cnt = (int)SendDlgItemMessageW(dlg, MD_ORDER, LB_GETCOUNT, 0, 0);
        for (int i = 0; i < cnt; ++i) s.order.push_back((int)SendDlgItemMessageW(dlg, MD_ORDER, LB_GETITEMDATA, (WPARAM)i, 0));
    }
    s.intervalMs = ComboValue(dlg, MD_INTERVAL, s.intervalMs);
    s.fontSize = ComboValue(dlg, MD_FONT, s.fontSize);
    s.opacity = ComboValue(dlg, MD_OPACITY, s.opacity);
    s.lockNoBg = DlgChecked(dlg, MD_LOCKNOBG);
    s.fgOnly = DlgChecked(dlg, MD_FGONLY);
    s.locked = DlgChecked(dlg, MD_LOCK);
    static const int ids[3] = { MD_TEXTCOLOR, MD_OUTLINE, MD_BGCOLOR };
    unsigned cols[3];
    for (int i = 0; i < 3; ++i) {
        wchar_t b[32];
        b[0] = 0;
        GetDlgItemTextW(dlg, ids[i], b, 32);
        if (!ParseHex6(b, &cols[i])) {
            if (!strict) {
                cols[i] = (i == 0) ? s.textColor : (i == 1) ? s.outlineColor : s.bgColor;
                continue;
            }
            SendMessageW(dlg, WM_SD_SELPAGE, (WPARAM)SP_MON, 0);   // 色碼在「效能監控」頁：先切換到該頁
            MessageBoxW(dlg, T(S_DLG_COLOR_BAD), L"Mabinogi Client Manager", MB_OK | MB_ICONWARNING);
            SetFocus(GetDlgItem(dlg, ids[i]));
            return false;
        }
    }
    s.textColor = cols[0];
    s.outlineColor = cols[1];
    s.bgColor = cols[2];
    return true;
}

static void ClearDebugText() {
    {
        std::lock_guard<std::mutex> lk(g_mkDbgMx);
        g_mkDbgLines.clear();
    }
    {
        std::lock_guard<std::mutex> lk(g_dbgMtx);
        g_cpuDbg.clear();
        g_latDbg.clear();
    }
    std::lock_guard<std::mutex> lk(g_etwDbgMtx);
    g_etwSeen.clear();
}

// 在順序清單的第 pos 項之前畫一條插入線 (pos = 項目數 → 最後一項之後；pos < 0 → 清除)
static void ShowInsertLine(HWND lb, MonDlgCtx* c, int pos) {
    if (c->insertPos == pos) return;
    c->insertPos = pos;
    InvalidateRect(lb, NULL, TRUE);
    UpdateWindow(lb);
    int count = (int)SendMessageW(lb, LB_GETCOUNT, 0, 0);
    if (pos < 0 || count <= 0) return;
    RECT ir, cr;
    ZeroMemory(&ir, sizeof(ir));
    int y;
    if (pos >= count) {
        SendMessageW(lb, LB_GETITEMRECT, (WPARAM)(count - 1), (LPARAM)&ir);
        y = ir.bottom;
    } else {
        SendMessageW(lb, LB_GETITEMRECT, (WPARAM)pos, (LPARAM)&ir);
        y = ir.top;
    }
    GetClientRect(lb, &cr);
    if (y < 1) y = 1;
    if (y > cr.bottom - 2) y = cr.bottom - 2;
    HDC dc = GetDC(lb);
    if (dc) {
        HPEN pen = CreatePen(PS_SOLID, 2, GetSysColor(COLOR_HIGHLIGHT));
        HGDIOBJ old = SelectObject(dc, pen);
        MoveToEx(dc, cr.left + 2, y, NULL);
        LineTo(dc, cr.right - 2, y);
        SelectObject(dc, old);
        DeleteObject(pen);
        ReleaseDC(lb, dc);
    }
}

static void CopyTextToClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (h) {
        void* p = GlobalLock(h);
        if (p) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(h);
            if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
        } else {
            GlobalFree(h);
        }
    }
    CloseClipboard();
}

static UINT g_dragListMsg = 0;   // 拖曳清單的通知訊息 (comctl32 的 MakeDragList)

// 把清單中第 from 項移到第 to 項之前 (to = 0..項目數)
static void ListMove(HWND lb, int from, int to) {
    int count = (int)SendMessageW(lb, LB_GETCOUNT, 0, 0);
    if (from < 0 || from >= count || to < 0 || to > count) return;
    if (to == from || to == from + 1) return;
    wchar_t buf[64];
    buf[0] = 0;
    SendMessageW(lb, LB_GETTEXT, (WPARAM)from, (LPARAM)buf);
    LRESULT data = SendMessageW(lb, LB_GETITEMDATA, (WPARAM)from, 0);
    SendMessageW(lb, LB_DELETESTRING, (WPARAM)from, 0);
    int pos = (to > from) ? to - 1 : to;
    LRESULT idx = SendMessageW(lb, LB_INSERTSTRING, (WPARAM)pos, (LPARAM)buf);
    SendMessageW(lb, LB_SETITEMDATA, (WPARAM)idx, (LPARAM)data);
    SendMessageW(lb, LB_SETCURSEL, (WPARAM)idx, 0);
}

static void TmplAlign(std::vector<WORD>& v) {
    if (v.size() & 1) v.push_back(0);
}

static void TmplStr(std::vector<WORD>& v, const wchar_t* s) {
    while (*s) v.push_back((WORD)*s++);
    v.push_back(0);
}

static void TmplItem(std::vector<WORD>& v, DWORD style, short x, short y, short cx, short cy, WORD id, WORD classAtom, const wchar_t* text) {
    TmplAlign(v);
    v.push_back((WORD)(style & 0xFFFF));
    v.push_back((WORD)(style >> 16));
    v.push_back(0);
    v.push_back(0);   // 擴充樣式
    v.push_back((WORD)x);
    v.push_back((WORD)y);
    v.push_back((WORD)cx);
    v.push_back((WORD)cy);
    v.push_back(id);
    v.push_back(0xFFFF);
    v.push_back(classAtom);   // 0x0080 按鈕、0x0081 編輯、0x0082 靜態文字、0x0085 下拉式方塊
    TmplStr(v, text);
    v.push_back(0);   // 沒有建立資料
}

static void TmplItemCls(std::vector<WORD>& v, DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
    TmplAlign(v);
    v.push_back((WORD)(style & 0xFFFF));
    v.push_back((WORD)(style >> 16));
    v.push_back(0);
    v.push_back(0);   // 擴充樣式
    v.push_back((WORD)x);
    v.push_back((WORD)y);
    v.push_back((WORD)cx);
    v.push_back((WORD)cy);
    v.push_back(id);
    TmplStr(v, cls);    // 以名稱指定控制項類別 (例如 SysListView32)
    TmplStr(v, text);
    v.push_back(0);     // 沒有建立資料
}

