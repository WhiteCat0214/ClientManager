// ClientManager 模組：模式還原、通知區域圖示
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  模式還原 (事件驅動，不是輪詢)
//  遊戲自己改了視窗大小 / 位置 / 樣式之後 (例如遊戲裡「環境設定」按取消時，會把視窗還原成它記得的大小)，
//  依目前的模式還原，不會一直重設視窗：
//    * 無邊框模式：重新鋪滿所在螢幕的工作區
//    * 鎖定視窗大小 (一般視窗)：只把縮放邊框 / 最大化按鈕的樣式改回去，不動視窗的大小與位置
//  只在遊戲行程發出「視窗位置 / 大小改變」事件後才檢查 (等 0.25 秒沒有新變化才處理)；
//  遊戲反覆改回去時 5 秒內最多處理 6 次，避免和遊戲互相拉扯。
// ---------------------------------------------------------------------------
static HWINEVENTHOOK g_hookGame = NULL;
static DWORD g_hookGamePid = 0;
static ULONGLONG g_fixWindowStart = 0;
static int g_fixCount = 0;

static void ScheduleModeCheck() {
    if (g_hWnd && (g_borderless || g_locked)) SetTimer(g_hWnd, TIMER_MODECHECK, 250, NULL);   // 重複設定 = 重新計時
}

static void ModeCheck() {
    if (!g_borderless && !g_locked) return;
    ULONGLONG now = GetTickCount64();
    if (now - g_fixWindowStart > 5000) {
        g_fixWindowStart = now;
        g_fixCount = 0;
    }
    if (g_fixCount >= 6) return;
    for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end(); ++it) {
        HWND h = it->first;
        WinState& ws = it->second;
        if (!ws.managed || !IsWindow(h) || IsIconic(h)) continue;
        if (!HasCaption(h)) {
            // 沒有標題列：只處理「本工具套用的無邊框」；遊戲自己的全螢幕 / 無邊框全視窗模式不去干涉
            UpdateOursFlag(h, ws);
            if (g_borderless && ws.ours && !RectIsWorkArea(h)) {   // 遊戲改了我們的無邊框視窗的大小 (例如環境設定按取消)：重新鋪滿
                LimitPause lp;
                ApplyBorderless(h);
                ++g_fixCount;
            }
            continue;
        }
        if (g_borderless) {   // 遊戲回到視窗模式：先記下視窗模式的大小與位置，再依目前的無邊框模式套用
            LimitPause lp;
            SaveClient(h, ws);
            ApplyBorderless(h);
            ++g_fixCount;
        } else if (g_locked && g_lockStyle == 1 && (GetWindowLongPtrW(h, GWL_STYLE) & WS_THICKFRAME)) {
            LimitPause lp;
            ApplyLock(h, true);
            ++g_fixCount;
        }
    }
}


static void CALLBACK WinEventProc(HWINEVENTHOOK, DWORD ev, HWND hwnd, LONG idObject, LONG, DWORD, DWORD) {
    if (ev == EVENT_SYSTEM_FOREGROUND || ev == EVENT_SYSTEM_MINIMIZESTART || ev == EVENT_SYSTEM_MINIMIZEEND) {
        g_tbLastApply = 0;   // 下一次偵測時重新隱藏工作列按鈕
        UpdateMouseClip();   // 前景改變時立刻套用 / 放掉滑鼠範圍限制
    }
    if (ev == EVENT_OBJECT_LOCATIONCHANGE) {   // 只會收到遊戲行程的事件 (UpdateGameHook 以遊戲 PID 篩選)
        if (idObject == OBJID_WINDOW && hwnd && (hwnd == g_gameHwnd || g_wins.find(hwnd) != g_wins.end())) {
            UpdateMouseClip();   // 遊戲切換全螢幕 / 視窗模式或解析度時重新判斷
            ScheduleModeCheck();
        }
        return;
    }
    if (ev == EVENT_SYSTEM_MOVESIZESTART || ev == EVENT_SYSTEM_MOVESIZEEND) {
        if (idObject == OBJID_WINDOW && hwnd) OnMoveSize(ev == EVENT_SYSTEM_MOVESIZESTART, hwnd);
        return;
    }
    if (ev == EVENT_SYSTEM_MENUSTART || ev == EVENT_SYSTEM_MENUPOPUPSTART || ev == EVENT_SYSTEM_MENUEND) {
        // 系統每次開啟標題列選單時都會重設「移動」的狀態，所以一偵測到選單開啟就立刻再把它變灰
        if (ev != EVENT_SYSTEM_MENUEND && g_locked) {
            RegrayAllLocked();
            StartRegrayBurst();
        }
        return;
    }
    WakeEngine();
    UpdateOverlayVisibility();   // 前景 / 最小化改變：依「只在遊戲前景時顯示」更新疊加視窗
}

// 遊戲行程改變時，重新掛上「只監聽遊戲行程」的視窗位置 / 大小事件
static void UpdateGameHook() {
    DWORD pid = g_gamePid;
    if (pid == g_hookGamePid) return;
    if (g_hookGame) {
        UnhookWinEvent(g_hookGame);
        g_hookGame = NULL;
    }
    g_hookGamePid = pid;
    if (pid) g_hookGame = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, NULL, WinEventProc, pid, 0, WINEVENT_OUTOFCONTEXT);
}

// ---------------------------------------------------------------------------
//  通知區域圖示
// ---------------------------------------------------------------------------
static HICON CreateBlueIcon(HICON src) {
    ICONINFO ii;
    if (!src || !GetIconInfo(src, &ii)) return src;
    BITMAP bm;
    ZeroMemory(&bm, sizeof(bm));
    if (!ii.hbmColor || !GetObjectW(ii.hbmColor, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) {
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        return src;
    }
    int w = bm.bmWidth, h = bm.bmHeight;
    std::vector<DWORD> px((size_t)w * (size_t)h);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(NULL);
    int got = GetDIBits(dc, ii.hbmColor, 0, (UINT)h, px.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(NULL, dc);
    HICON result = src;
    if (got) {
        bool hasAlpha = false;
        for (size_t i = 0; i < px.size(); ++i) {
            if ((px[i] >> 24) != 0) {
                hasAlpha = true;
                break;
            }
        }
        for (size_t i = 0; i < px.size(); ++i) {
            DWORD v = px[i];
            int a = (int)((v >> 24) & 0xFF), r = (int)((v >> 16) & 0xFF), g = (int)((v >> 8) & 0xFF), b = (int)(v & 0xFF);
            if (hasAlpha && a < 10) continue;
            if (r > 200 && g > 200 && b > 200) continue;
            if (r > b + 20) {
                int in = (r + g + b) / 3;
                int nr = std::min(255, in / 2 + 20);
                int ng = std::min(255, in + 40);
                px[i] = ((DWORD)a << 24) | ((DWORD)nr << 16) | ((DWORD)ng << 8) | 255u;
            }
        }
        HBITMAP nb = CreateBitmap(w, h, 1, 32, px.data());
        if (nb) {
            ICONINFO out = ii;
            out.hbmColor = nb;
            HICON ni = CreateIconIndirect(&out);
            if (ni) result = ni;
            DeleteObject(nb);
        }
    }
    DeleteObject(ii.hbmColor);
    DeleteObject(ii.hbmMask);
    return result;
}

