// ClientManager 模組：選單 / 命令、通知區域提示、選單提示
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  選單 / 命令
// ---------------------------------------------------------------------------
static UINT Chk(bool v) { return v ? MF_CHECKED : 0; }

static void BuildMonitorMenu(HMENU parent) {
    HMENU mon = CreatePopupMenu();
    AppendMenuW(mon, MF_STRING | Chk(g_ovEnabled), ID_OV_ENABLE, T(S_MON_ENABLE));
    AppendMenuW(mon, MF_STRING | Chk(g_ovLocked), ID_OV_LOCK, T(S_MON_LOCK));
    AppendMenuW(mon, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mon, MF_STRING, ID_OV_SETTINGS, T(S_MON_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)mon, T(S_M_MON));
}

static void BuildImageMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_imgMaster), ID_IMG_MASTER, T(S_IMG_MASTER));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_imgCount; ++i) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUP), i + 1);
        std::wstring s = b;
        if (!g_img[i].name.empty()) {
            std::wstring nm = g_img[i].name;
            for (size_t k = nm.find(L'&'); k != std::wstring::npos; k = nm.find(L'&', k + 2)) nm.insert(k, 1, L'&');   // 選單的 & 是快速鍵符號
            s += L" - ";
            s += nm;
        }
        AppendMenuW(m, MF_STRING | Chk(g_img[i].enabled), ID_IMG_GROUP_BASE + i, s.c_str());
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_IMG_SETTINGS, T(S_IMG_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_IMG));
}

// 選單裡各組別的項目文字：「啟用第N組」加上組別名稱 (和圖片置頂相同的樣式)
static std::wstring GroupMenuText(int i, const std::wstring& name) {
    wchar_t b[64];
    wsprintfW(b, T(S_IMG_GROUP), i + 1);
    std::wstring s = b;
    if (!name.empty()) {
        std::wstring nm = name;
        for (size_t k = nm.find(L'&'); k != std::wstring::npos; k = nm.find(L'&', k + 2)) nm.insert(k, 1, L'&');   // 選單的 & 是快速鍵符號
        s += L" - ";
        s += nm;
    }
    return s;
}

static void BuildTimerMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_tmrMaster), ID_TMR_MASTER, T(S_TMR_MASTER));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_tmrCount; ++i) AppendMenuW(m, MF_STRING | Chk(g_tmr[i].enabled), ID_TMR_GROUP_BASE + i, GroupMenuText(i, g_tmr[i].name).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_TMR_SETTINGS, T(S_TMR_SETTINGS));
    if (TmrAnyMini()) {   // 有計時器正在微型化 / 滑鼠穿透：提供從選單恢復互動的方法
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, ID_TMR_RESTORE, T(S_TMR_RESTORE));
    }
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_TMR));
}

static void BuildMagMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_mag.master), ID_MAG_MASTER, T(S_MAG_MASTER));
    AppendMenuW(m, MF_STRING, ID_MAG_SETTINGS, T(S_MAG_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_MAG));
}

static void HandleMagCommand(int id) {
    if (id == ID_MAG_SETTINGS) {
        ShowSettingsDialog(SP_MAG);
        return;
    }
    if (id == ID_MAG_MASTER) {
        g_mag.master = !g_mag.master;
        SaveInt(L"MagMaster", g_mag.master ? 1 : 0);
        g_magBack.master = g_mag.master;   // 選單切換立即儲存，之後按「取消」不回復
        MagSync();
    }
    MagNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void BuildMkMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_mk.master), ID_MK_MASTER, T(S_MK_MASTER));
    AppendMenuW(m, MF_STRING, ID_MK_SETTINGS, T(S_MK_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_MK));
}

static void HandleMkCommand(int id) {
    if (id == ID_MK_SETTINGS) {
        ShowSettingsDialog(SP_MK);
        return;
    }
    if (id == ID_MK_MASTER) {
        g_mk.master = !g_mk.master;
        SaveInt(L"MouseKeyMaster", g_mk.master ? 1 : 0);
        g_mkBack.master = g_mk.master;
        MkSync();
    }
    MkNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void BuildMirMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_mirMaster), ID_MIR_MASTER, T(S_MIR_MASTER));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_mirCount; ++i) AppendMenuW(m, MF_STRING | Chk(g_mir[i].enabled), ID_MIR_GROUP_BASE + i, GroupMenuText(i, g_mir[i].name).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_MIR_SETTINGS, T(S_MIR_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_MIR));
}

static void HandleMirCommand(int id) {
    if (id == ID_MIR_SETTINGS) {
        ShowSettingsDialog(SP_MIR);
        return;
    }
    if (id == ID_MIR_MASTER) {
        g_mirMaster = !g_mirMaster;
        MirPersistMaster();
        MirSync();
    } else if (id >= ID_MIR_GROUP_BASE && id < ID_MIR_GROUP_BASE + g_mirCount) {
        int i = id - ID_MIR_GROUP_BASE;
        g_mir[i].enabled = !g_mir[i].enabled;
        MirPersistEnabled(i);
        MirSync();
    }
    MirNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void HandleTimerCommand(int id) {
    if (id == ID_TMR_SETTINGS) {
        ShowSettingsDialog(SP_TMR);
        return;
    }
    if (id == ID_TMR_MASTER) {
        g_tmrMaster = !g_tmrMaster;
        TmrPersistMaster();
        TmrSyncAll();
    } else if (id == ID_TMR_RESTORE) {
        TmrRestoreInteraction();
    } else if (id >= ID_TMR_GROUP_BASE && id < ID_TMR_GROUP_BASE + g_tmrCount) {
        int i = id - ID_TMR_GROUP_BASE;
        g_tmr[i].enabled = !g_tmr[i].enabled;
        TmrPersistEnabled(i);
        TmrSync(i);
    }
    TmrNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void HandleImageCommand(int id) {
    if (id == ID_IMG_SETTINGS) {
        ShowSettingsDialog(SP_IMG);
        return;
    }
    if (id == ID_IMG_MASTER) {
        g_imgMaster = !g_imgMaster;
        ImgPersistMaster();
        ImgSyncAll();
    } else if (id >= ID_IMG_GROUP_BASE && id < ID_IMG_GROUP_BASE + g_imgCount) {
        int i = id - ID_IMG_GROUP_BASE;
        g_img[i].enabled = !g_img[i].enabled;
        ImgPersistSwitch(i, &ImgCfg::enabled, L"Enabled");
        ImgSync(i, true);
    }
    ImgNotifyDlg(-1);   // 設定視窗開啟時同步更新畫面上的勾選
}

static void HandleOverlayCommand(int id) {
    if (id == ID_OV_SETTINGS) {   // 效能監控設定...：開啟設定視窗的「效能監控」頁
        ShowSettingsDialog(SP_MON);
        return;
    }
    if (g_monDlgOpen) {   // 設定視窗開啟期間，監控選項請在設定視窗內調整
        if (g_monDlgHwnd) SetForegroundWindow(g_monDlgHwnd);
        return;
    }
    if (id == ID_OV_ENABLE) g_ovEnabled = !g_ovEnabled;
    else if (id == ID_OV_LOCK) g_ovLocked = !g_ovLocked;
    OverlayChanged();
}


// ---------------------------------------------------------------------------
//  遊戲未啟動的提示視窗
//  已記錄過遊戲路徑與啟動參數時，多提供「重啟 Client.exe」「重啟 Mabinogi.exe」兩個按鈕
// ---------------------------------------------------------------------------
static INT_PTR CALLBACK NoGameDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_INITDIALOG:
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == 101 || id == 102 || id == IDCANCEL) {
            EndDialog(dlg, id);
            return TRUE;
        }
        break;
    }
    }
    return FALSE;
}

static void ShowNoGameDialog() {
    if (g_noGameDlgOpen) return;
    std::wstring path = GetCachedPath();
    bool canRestart = !path.empty() && !GetCachedArgs().empty() && FileExists(path);
    bool hasLauncher = false;
    if (canRestart) {
        std::wstring dir = DirOf(path);
        hasLauncher = FileExists(dir + L"\\Mabinogi.exe") || FileExists(dir + L"\\mabinogi.exe");
    }
    const WORD BTN = 0x0080, STC = 0x0082, NOID = 0xFFFF;
    std::vector<WORD> t;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | DS_SETFOREGROUND | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    t.push_back((WORD)(style & 0xFFFF));
    t.push_back((WORD)(style >> 16));
    t.push_back(0x0008);
    t.push_back(0);                 // 擴充樣式：WS_EX_TOPMOST
    size_t cditPos = t.size();
    t.push_back(0);                 // 控制項數量 (稍後填入)
    t.push_back(0);
    t.push_back(0);                 // x, y
    t.push_back(262);
    t.push_back(66);                // cx, cy
    t.push_back(0);
    t.push_back(0);
    TmplStr(t, L"Mabinogi Client Manager");
    t.push_back(9);
    TmplStr(t, L"Segoe UI");
    int n = 0;
    auto add = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) {
        TmplItem(t, WS_CHILD | WS_VISIBLE | st, (short)x, (short)y, (short)cx, (short)cy, id, cls, text);
        ++n;
    };
    add(SS_LEFT, 10, 10, 242, 28, NOID, STC, T(S_NO_GAME));
    if (canRestart) {
        add(BS_PUSHBUTTON | WS_TABSTOP, 10, 46, 86, 14, 101, BTN, T(S_DLG_RESTART_CLIENT));
        if (hasLauncher) add(BS_PUSHBUTTON | WS_TABSTOP, 100, 46, 94, 14, 102, BTN, T(S_DLG_RESTART_LAUNCHER));
        add(BS_DEFPUSHBUTTON | WS_TABSTOP, 202, 46, 50, 14, IDCANCEL, BTN, T(S_DLG_CLOSE));
    } else {
        add(BS_DEFPUSHBUTTON | WS_TABSTOP, 106, 46, 50, 14, IDCANCEL, BTN, T(S_DLG_CLOSE));
    }
    t[cditPos] = (WORD)n;
    g_noGameDlgOpen = true;
    INT_PTR r = DialogBoxIndirectParamW(g_hInst, (LPCDLGTEMPLATEW)t.data(), g_hWnd, NoGameDlgProc, 0);
    g_noGameDlgOpen = false;
    if (r == 101) StartRestart(false);
    else if (r == 102) StartRestart(true);
}

// ---------------------------------------------------------------------------
//  圖示上方的短暫提示：連點兩下圖示切換功能後，在通知區域圖示附近顯示「項目：已啟用 / 已關閉」，約 1.8 秒後自動消失
//  (使用標準的 tooltips_class32 追蹤式提示框，不使用系統的「通知」，所以不會被專注輔助或通知設定擋掉)
// ---------------------------------------------------------------------------
static HWND g_toastTip = NULL;
static bool g_toastShown = false;
static std::wstring g_toastText;

static void HideToast() {
    if (g_hWnd) KillTimer(g_hWnd, TIMER_TOAST);
    if (!g_toastTip || !g_toastShown) return;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 2;
    SendMessageW(g_toastTip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
    g_toastShown = false;
}

static void ShowToast(const std::wstring& text) {
    SndDbgLog(L"ShowToast：%ls", text.c_str());
    // 設定視窗 (強制回應對話框) 開著時，它的擁有者 (本程式的隱藏主視窗) 是停用狀態，提示框掛在上面可能不會顯示：
    // 主視窗本身沒有任何畫面，重新啟用不會影響操作 (對話框結束時系統也會再啟用一次)
    if (g_hWnd && !IsWindowEnabled(g_hWnd)) EnableWindow(g_hWnd, TRUE);
    if (!g_toastTip) {
        g_toastTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                     CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, g_hWnd, NULL, g_hInst, NULL);
        if (!g_toastTip) return;
        TTTOOLINFOW ti0;
        ZeroMemory(&ti0, sizeof(ti0));
        ti0.cbSize = TTTOOLINFOW_V1_SIZE;
        ti0.uFlags = TTF_TRACK | TTF_ABSOLUTE;   // 追蹤式提示框：位置由我們指定
        ti0.hwnd = g_hWnd;
        ti0.uId = 2;
        ti0.lpszText = (LPWSTR)L"";
        SendMessageW(g_toastTip, TTM_ADDTOOLW, 0, (LPARAM)&ti0);
        SendMessageW(g_toastTip, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, OverlayDpi(), 96));
    }
    g_toastText = text;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 2;
    ti.lpszText = (LPWSTR)g_toastText.c_str();
    SendMessageW(g_toastTip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);

    // 錨點：通知區域圖示 (取不到時用滑鼠位置：連點兩下的當下滑鼠就在圖示上)
    int dpi = OverlayDpi();
    RECT ic;
    NOTIFYICONIDENTIFIER nii;
    ZeroMemory(&nii, sizeof(nii));
    nii.cbSize = sizeof(nii);
    nii.hWnd = g_hWnd;
    nii.uID = 1;
    if (!SUCCEEDED(Shell_NotifyIconGetRect(&nii, &ic))) {
        POINT p;
        GetCursorPos(&p);
        ic.left = ic.right = p.x;
        ic.top = ic.bottom = p.y;
    }
    // 提示框大小
    // (舊版 comctl32 v5.82 不支援 TTM_GETBUBBLESIZE，用字型量測文字寬度來估計，做法同選單提示)
    HFONT f = (HFONT)SendMessageW(g_toastTip, WM_GETFONT, 0, 0);
    HDC dc = GetDC(NULL);
    HGDIOBJ oldf = f ? SelectObject(dc, f) : NULL;
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, g_toastText.c_str(), (int)g_toastText.size(), &sz);
    if (oldf) SelectObject(dc, oldf);
    ReleaseDC(NULL, dc);
    int tw = sz.cx + MulDiv(16, dpi, 96), th = sz.cy + MulDiv(10, dpi, 96);
    // 工作列在哪一邊，就把提示框放在圖示的內側 (工作列在下方 = 顯示在圖示上方)
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromRect(&ic, MONITOR_DEFAULTTONEAREST), &mi);
    int dl = (int)(ic.left - mi.rcMonitor.left), dr = (int)(mi.rcMonitor.right - ic.right);
    int dt = (int)(ic.top - mi.rcMonitor.top), db = (int)(mi.rcMonitor.bottom - ic.bottom);
    int mn = std::min(std::min(dl, dr), std::min(dt, db));
    int gap = MulDiv(6, dpi, 96);
    int cx = (int)((ic.left + ic.right) / 2), cy = (int)((ic.top + ic.bottom) / 2);
    int x, y;
    if (mn == db) {
        x = cx - tw / 2;
        y = (int)ic.top - th - gap;
    } else if (mn == dt) {
        x = cx - tw / 2;
        y = (int)ic.bottom + gap;
    } else if (mn == dl) {
        x = (int)ic.right + gap;
        y = cy - th / 2;
    } else {
        x = (int)ic.left - tw - gap;
        y = cy - th / 2;
    }
    int margin = MulDiv(4, dpi, 96);
    if (x + tw > mi.rcMonitor.right - margin) x = (int)mi.rcMonitor.right - margin - tw;
    if (x < mi.rcMonitor.left + margin) x = (int)mi.rcMonitor.left + margin;
    if (y + th > mi.rcMonitor.bottom - margin) y = (int)mi.rcMonitor.bottom - margin - th;
    if (y < mi.rcMonitor.top + margin) y = (int)mi.rcMonitor.top + margin;
    SendMessageW(g_toastTip, TTM_TRACKPOSITION, 0, MAKELPARAM(x, y));
    SendMessageW(g_toastTip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    SetWindowPos(g_toastTip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);   // 確保顯示在設定視窗上面
    g_toastShown = true;
    SetTimer(g_hWnd, TIMER_TOAST, 1800, NULL);   // 重複設定 = 重新計時
}

// 「項目：已啟用 / 已關閉」
static void ToastState(int nameId, bool on) {
    wchar_t b[256];
    wsprintfW(b, T(on ? S_TOAST_ON : S_TOAST_OFF), T(nameId));
    ShowToast(b);
}

// 連點兩下通知區域圖示：依設定的動作執行。
// 「開啟設定頁面」不需要遊戲；其他動作先確認遊戲是否在執行 (沒有就顯示提示視窗)，
// 切換後在圖示上方短暫顯示該項目目前是啟用還是關閉 (動作沒有生效時不顯示)。
static void OnTrayDoubleClick() {
    int a = g_dblAction;
    if (a == 0) {
        ShowSettingsDialog();
        return;
    }
    if (a >= 5) {   // 啟用 / 關閉圖片置頂、計時工具、放大鏡、滑鼠鍵、畫面鏡像 (不需要遊戲正在執行)
        bool before = false, after = false;
        int name = S_M_IMG;
        if (a == 5) {
            before = g_imgMaster;
            HandleImageCommand(ID_IMG_MASTER);
            after = g_imgMaster;
            name = S_M_IMG;
        } else if (a == 6) {
            before = g_tmrMaster;
            HandleTimerCommand(ID_TMR_MASTER);
            after = g_tmrMaster;
            name = S_M_TMR;
        } else if (a == 7) {
            before = g_mag.master;
            HandleMagCommand(ID_MAG_MASTER);
            after = g_mag.master;
            name = S_M_MAG;
        } else if (a == 8) {
            before = g_mk.master;
            HandleMkCommand(ID_MK_MASTER);
            after = g_mk.master;
            name = S_M_MK;
        } else if (a == 9) {
            before = g_mirMaster;
            HandleMirCommand(ID_MIR_MASTER);
            after = g_mirMaster;
            name = S_M_MIR;
        } else {
            before = g_dyeWnd != NULL;
            DyeToggle();
            after = g_dyeWnd != NULL;
            name = S_M_DYE;
        }
        if (after != before) ToastState(name, after);
        return;
    }
    if (GetClientPids().empty()) {
        ShowNoGameDialog();
        return;
    }
    if (a == 1) {
        bool before = g_borderless;
        ToggleBorderless();
        if (g_borderless != before) ToastState(S_BORDERLESS, g_borderless);
    } else if (a == 2) {
        bool before = g_hideTaskbar;
        HandleCommand(ID_HIDE_TASKBAR);
        if (g_hideTaskbar != before) ToastState(S_M_HIDE_TASKBAR, g_hideTaskbar);
    } else if (a == 3) {
        g_cpuEnabled = !g_cpuEnabled;
        SaveInt(L"CpuEnabled", g_cpuEnabled ? 1 : 0);
        WakeEngine();
        ToastState(S_M_LIMIT, g_cpuEnabled);
    } else if (a == 4) {
        bool before = g_ovEnabled;
        HandleOverlayCommand(ID_OV_ENABLE);   // 設定視窗開啟時不會切換 (和選單相同)
        if (g_ovEnabled != before) ToastState(S_M_MON, g_ovEnabled);
    }
}

// ---------------------------------------------------------------------------
//  名稱 / 通知區域提示 (滑鼠停留在通知區域圖示上時才更新，不需要背景輪詢)
// ---------------------------------------------------------------------------
static const wchar_t* PrioName(int lv) { return T(S_PRIO_1 + lv - 1); }
static const wchar_t* IoName(int lv) { return T(S_IO_1 + lv - 1); }

static std::wstring CoreTypeText(int core) {
    switch (g_coreType[core]) {
    case 1: return T(S_CORE_P);
    case 2: return TS(S_CORE_P_HT);
    case 3: return T(S_CORE_E);
    case 4: return TS(S_CORE_E_HT);
    case 5: return T(S_CORE_PHYS);
    case 6: return TS(S_CORE_HT);
    }
    return L"";
}

static std::wstring MaskToText(unsigned long long m) {
    std::wstring r;
    int i = 0;
    while (i < 64) {
        if (!((m >> i) & 1)) {
            ++i;
            continue;
        }
        int j = i;
        while (j + 1 < 64 && ((m >> (j + 1)) & 1)) ++j;
        wchar_t b[32];
        if (j > i) wsprintfW(b, L"%d-%d", i, j);
        else wsprintfW(b, L"%d", i);
        if (!r.empty()) r += L", ";
        r += b;
        i = j + 1;
    }
    return r.empty() ? std::wstring(L"?") : r;
}

// 工具提示文字 (通知區域圖示的提示最多 127 字元)：
//   Mabinogi Client Manager (限制中)
//   (空行)
//   目前的遊戲優先權 / 親和性
//   CPU: ... / GPU: ... / I/O: ... / 核心: ...
static std::wstring BuildTip() {
    std::wstring head = L"Mabinogi Client Manager";
    if (g_throttleOn) head += T(S_TIP_LIMITING);
    if (!g_showTip) return head;
    std::vector<DWORD> pids = GetClientPids();
    if (pids.empty()) return head + L"\n\n" + T(S_TIP_NOGAME);
    DWORD pid = pids[0];
    std::wstring cpuName = L"?", gpuName = L"?", ioName = L"?", cores = L"?";
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (h) {
        int lv = LevelFromPrioClass(GetPriorityClass(h));
        if (lv) cpuName = PrioName(lv);
        DWORD_PTR pm = 0, sm = 0;
        if (GetProcessAffinityMask(h, &pm, &sm) && pm) cores = MaskToText((unsigned long long)pm);
        int io = ReadIoHint(h);
        if (io >= 0) ioName = IoName(io + 1);
        CloseHandle(h);
    }
    LONG st = 0;
    int gc = ReadGpuClassPid(pid, &st);
    if (gc >= 0) {
        gpuName = PrioName(gc + 1);
    } else {
        wchar_t e[32];
        wsprintfW(e, L"?(%08X)", (unsigned int)st);   // 讀取失敗時附上系統狀態碼，方便診斷
        gpuName = e;
    }
    DWORD perr = g_prioErr;
    if (perr) {
        wchar_t e[32];
        wsprintfW(e, L" [!%lu]", (unsigned long)perr);   // 最近一次設定 CPU 優先權失敗的錯誤碼
        cpuName += e;
    }
    wchar_t buf[200];
    std::wstring body;
    wsprintfW(buf, T(S_TIP_CPU), cpuName.c_str());
    body += buf;
    wsprintfW(buf, T(S_TIP_GPU), gpuName.c_str());
    body += L"\n";
    body += buf;
    wsprintfW(buf, T(S_TIP_IO), ioName.c_str());
    body += L"\n";
    body += buf;
    wsprintfW(buf, T(S_TIP_CORES), cores.c_str());
    body += L"\n";
    body += buf;
    std::wstring hdr = T(S_TIP_HEADER);
    // 超過 127 字元時依序省略：空行、標題行 (核心清單在最後，最後才會被截斷)
    std::wstring full = head + L"\n\n" + hdr + L"\n" + body;
    if (full.size() <= 127) return full;
    full = head + L"\n" + hdr + L"\n" + body;
    if (full.size() <= 127) return full;
    return head + L"\n" + body;
}

static void ApplyTrayState() {
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.hIcon = g_throttleOn ? g_iconBlue : g_iconNormal;
    std::wstring tip = BuildTip();
    lstrcpynW(g_nid.szTip, tip.c_str(), 128);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

static bool CursorOnTrayIcon() {
    NOTIFYICONIDENTIFIER nii;
    ZeroMemory(&nii, sizeof(nii));
    nii.cbSize = sizeof(nii);
    nii.hWnd = g_hWnd;
    nii.uID = 1;
    RECT r;
    if (!SUCCEEDED(Shell_NotifyIconGetRect(&nii, &r))) return false;
    POINT p;
    GetCursorPos(&p);
    return PtInRect(&r, p) != 0;
}

static ULONGLONG g_lastTipTick = 0;

// 滑鼠移到通知區域圖示上時 (系統會傳來 WM_MOUSEMOVE) 更新提示；停留期間每 2 秒再更新一次，離開後自動停止
static void OnTrayHover() {
    ULONGLONG now = GetTickCount64();
    if (now - g_lastTipTick >= 800) {
        g_lastTipTick = now;
        ApplyTrayState();
    }
    SetTimer(g_hWnd, TIMER_TRAYHOVER, 2000, NULL);
}

// ---------------------------------------------------------------------------
//  選單
// ---------------------------------------------------------------------------
// 優先權等級由高到低顯示 (上面高、下面低)
static void AddLevelMenu(HMENU parent, const wchar_t* title, bool io, int maxLevel, int baseId, int current) {
    HMENU sub = CreatePopupMenu();
    for (int lv = maxLevel; lv >= 1; --lv)
        AppendMenuW(sub, MF_STRING | (current == lv ? MF_CHECKED : 0), baseId + lv, io ? IoName(lv) : PrioName(lv));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)sub, title);
}

// ---------------------------------------------------------------------------
//  選單提示：滑鼠停在特定選單項目上時 (WM_MENUSELECT)，用標準的 tooltips_class32 在選單旁邊顯示說明
// ---------------------------------------------------------------------------
static HWND g_menuTip = NULL;
static bool g_menuTipShown = false;
static std::wstring g_menuTipText;

static const wchar_t* MenuTipText(UINT id) {
    switch (id) {
    case ID_TOGGLE:
    case ID_LOCK:
    case ID_RESET:
        return T(S_TIP_WINDOWED);
    case ID_MOUSE_CLIP:
        return T(S_TIP_FULLSCREEN);
    }
    return NULL;
}

static void HideMenuTip() {
    if (!g_menuTip || !g_menuTipShown) return;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 1;
    SendMessageW(g_menuTip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
    g_menuTipShown = false;
}

static void ShowMenuTip(HMENU hm, UINT id, const wchar_t* text) {
    int count = GetMenuItemCount(hm), idx = -1;
    for (int i = 0; i < count; ++i) {
        if (GetMenuItemID(hm, i) == id) {
            idx = i;
            break;
        }
    }
    RECT rc;
    if (idx < 0 || !GetMenuItemRect(NULL, hm, (UINT)idx, &rc)) {
        HideMenuTip();
        return;
    }
    if (!g_menuTip) {
        g_menuTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                    CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, g_hWnd, NULL, g_hInst, NULL);
        if (!g_menuTip) return;
        TTTOOLINFOW ti0;
        ZeroMemory(&ti0, sizeof(ti0));
        ti0.cbSize = TTTOOLINFOW_V1_SIZE;
        ti0.uFlags = TTF_TRACK | TTF_ABSOLUTE;   // 追蹤式提示框：位置由我們指定
        ti0.hwnd = g_hWnd;
        ti0.uId = 1;
        ti0.lpszText = (LPWSTR)L"";
        SendMessageW(g_menuTip, TTM_ADDTOOLW, 0, (LPARAM)&ti0);
        SendMessageW(g_menuTip, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, OverlayDpi(), 96));
    }
    g_menuTipText = text;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 1;
    ti.lpszText = (LPWSTR)g_menuTipText.c_str();
    SendMessageW(g_menuTip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    // 估計提示框大小，決定放在選單項目的右側或左側 (選單靠近螢幕右緣時放左側)
    HFONT f = (HFONT)SendMessageW(g_menuTip, WM_GETFONT, 0, 0);
    HDC dc = GetDC(NULL);
    HGDIOBJ oldf = f ? SelectObject(dc, f) : NULL;
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, g_menuTipText.c_str(), (int)g_menuTipText.size(), &sz);
    if (oldf) SelectObject(dc, oldf);
    ReleaseDC(NULL, dc);
    int tw = sz.cx + MulDiv(16, OverlayDpi(), 96), th = sz.cy + MulDiv(10, OverlayDpi(), 96);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
    int gap = MulDiv(4, OverlayDpi(), 96);
    int x = rc.right + gap;
    if (x + tw > mi.rcWork.right) x = rc.left - tw - gap;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    int y = rc.top + ((rc.bottom - rc.top) - th) / 2;
    if (y + th > mi.rcWork.bottom) y = mi.rcWork.bottom - th;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    SendMessageW(g_menuTip, TTM_TRACKPOSITION, 0, MAKELPARAM(x, y));
    SendMessageW(g_menuTip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    g_menuTipShown = true;
}

static void ShowMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);
    int mode = g_mode;
    int ratio = g_ratio;
    HMENU m = CreatePopupMenu();
    // 遊戲正在執行但不是視窗模式 (全螢幕 / 無邊框全視窗)：切換無邊框與重置沒有作用，顯示為灰色 (沒有遊戲時維持可用，按下會顯示「遊戲未啟動」)
    bool inWindowedMode = true;
    {
        std::vector<HWND> gw = GetGameWindows();
        if (!gw.empty()) {
            inWindowedMode = false;
            for (size_t i = 0; i < gw.size(); ++i) {
                if (IsControllable(gw[i], GetState(gw[i]))) inWindowedMode = true;
            }
        }
    }
    UINT grayFlag = inWindowedMode ? 0 : MF_GRAYED;
    AppendMenuW(m, MF_STRING | grayFlag | (g_borderless ? MF_CHECKED : 0), ID_TOGGLE, T(S_M_TOGGLE));
    AppendMenuW(m, MF_STRING | (g_locked ? MF_CHECKED : 0), ID_LOCK, T(S_M_LOCK));
    AppendMenuW(m, MF_STRING | grayFlag, ID_RESET, T(S_M_RESET));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (g_hideTaskbar ? MF_CHECKED : 0), ID_HIDE_TASKBAR, T(S_M_HIDE_TASKBAR));
    AppendMenuW(m, MF_STRING | (g_mouseClip ? MF_CHECKED : 0), ID_MOUSE_CLIP, T(S_M_MOUSE_CLIP));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    HMENU adv = CreatePopupMenu();
    AddLevelMenu(adv, T(S_M_CPUPRIO), false, 6, ID_PRIO_CPU_BASE, g_cfgCpuPrio);

    HMENU aff = CreatePopupMenu();
    unsigned long long curMask = g_cfgAffMask;
    AppendMenuW(aff, MF_STRING, ID_AFF_ALL, T(S_AFF_ALL));
    if (g_hybrid) {
        AppendMenuW(aff, MF_STRING, ID_AFF_P, T(S_AFF_P));
        AppendMenuW(aff, MF_STRING, ID_AFF_PNOHT, TS(S_AFF_PNOHT).c_str());
        AppendMenuW(aff, MF_STRING, ID_AFF_E, T(S_AFF_E));
    } else if (g_maskPnoHT != g_maskAll) {
        AppendMenuW(aff, MF_STRING, ID_AFF_PNOHT, TS(S_AFF_NOHT).c_str());   // 有超執行緒 / SMT 的一般 CPU
    }
    AppendMenuW(aff, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_coreCount; ++i) {
        if (!((g_maskAll >> i) & 1)) continue;
        wchar_t label[200];
        std::wstring ct = CoreTypeText(i);
        wsprintfW(label, T(S_CORE_ITEM), i, ct.c_str());
        AppendMenuW(aff, MF_STRING | (((curMask >> i) & 1) ? MF_CHECKED : 0), ID_AFFCORE_BASE + i, label);
    }
    AppendMenuW(adv, MF_POPUP, (UINT_PTR)aff, T(S_M_CPUAFF));

    AddLevelMenu(adv, T(S_M_GPUPRIO), false, 6, ID_GPU_BASE, g_cfgGpuPrio);
    AddLevelMenu(adv, T(S_M_IOPRIO), true, 4, ID_IO_BASE, g_cfgIoPrio);
    AppendMenuW(adv, MF_SEPARATOR, 0, NULL);
    AppendMenuW(adv, MF_STRING | (g_showTip ? MF_CHECKED : 0), ID_SHOWTIP, T(S_M_TIPSHOW));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)adv, T(S_M_GAMEPRIO));

    HMENU cpu = CreatePopupMenu();
    AppendMenuW(cpu, MF_STRING | (g_cpuEnabled ? MF_CHECKED : 0), ID_CPU_ENABLE, T(S_M_ENABLE));
    AppendMenuW(cpu, MF_STRING | (g_eco ? MF_CHECKED : 0), ID_ECO, T(S_M_ECO));
    HMENU cond = CreatePopupMenu();
    AppendMenuW(cond, MF_STRING | (mode == 1 ? MF_CHECKED : 0), ID_CPU_ALW, T(S_C_ALWAYS));
    AppendMenuW(cond, MF_STRING | (mode == 2 ? MF_CHECKED : 0), ID_CPU_MIN, T(S_C_MIN));
    AppendMenuW(cond, MF_STRING | (mode == 3 ? MF_CHECKED : 0), ID_CPU_BG, T(S_C_BG));
    AppendMenuW(cpu, MF_POPUP, (UINT_PTR)cond, T(S_M_COND));
    HMENU rm = CreatePopupMenu();
    for (int i = 0; i < kRatioCount; ++i) {
        wchar_t label[16];
        wsprintfW(label, L"%d%%", kRatios[i]);
        AppendMenuW(rm, MF_STRING | (ratio == kRatios[i] ? MF_CHECKED : 0), ID_RATIO_BASE + i, label);
    }
    AppendMenuW(cpu, MF_POPUP, (UINT_PTR)rm, T(S_M_RATIO));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)cpu, T(S_M_LIMIT));
    BuildMonitorMenu(m);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    BuildImageMenu(m);
    BuildTimerMenu(m);
    BuildMagMenu(m);
    BuildMkMenu(m);
    BuildMirMenu(m);
    AppendMenuW(m, MF_STRING | Chk(g_dyeWnd != NULL), ID_DYE_TOGGLE, T(S_M_DYE));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    HMENU rs = CreatePopupMenu();
    AppendMenuW(rs, MF_STRING, ID_RESTART_CLIENT, T(S_M_RESTART_CLIENT));
    AppendMenuW(rs, MF_STRING, ID_RESTART_LAUNCHER, T(S_M_RESTART_LAUNCHER));
    AppendMenuW(rs, MF_STRING, ID_TERM, T(S_M_TERM));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)rs, T(S_M_RESTARTMENU));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    HMENU dbl = CreatePopupMenu();
    int da = g_dblAction;
    AppendMenuW(dbl, MF_STRING | (da == 0 ? MF_CHECKED : 0), ID_DBL_BASE + 0, T(S_DBL_SETTINGS));
    AppendMenuW(dbl, MF_STRING | (da == 1 ? MF_CHECKED : 0), ID_DBL_BASE + 1, T(S_M_TOGGLE));
    AppendMenuW(dbl, MF_STRING | (da == 2 ? MF_CHECKED : 0), ID_DBL_BASE + 2, T(S_DBL_TASKBAR));
    AppendMenuW(dbl, MF_STRING | (da == 3 ? MF_CHECKED : 0), ID_DBL_BASE + 3, T(S_DBL_CPU));
    AppendMenuW(dbl, MF_STRING | (da == 4 ? MF_CHECKED : 0), ID_DBL_BASE + 4, T(S_DBL_MON));
    AppendMenuW(dbl, MF_STRING | (da == 5 ? MF_CHECKED : 0), ID_DBL_BASE + 5, T(S_DBL_IMG));
    AppendMenuW(dbl, MF_STRING | (da == 6 ? MF_CHECKED : 0), ID_DBL_BASE + 6, T(S_DBL_TMR));
    AppendMenuW(dbl, MF_STRING | (da == 7 ? MF_CHECKED : 0), ID_DBL_BASE + 7, T(S_DBL_MAG));
    AppendMenuW(dbl, MF_STRING | (da == 8 ? MF_CHECKED : 0), ID_DBL_BASE + 8, T(S_DBL_MK));
    AppendMenuW(dbl, MF_STRING | (da == 9 ? MF_CHECKED : 0), ID_DBL_BASE + 9, T(S_DBL_MIR));
    AppendMenuW(dbl, MF_STRING | (da == 10 ? MF_CHECKED : 0), ID_DBL_BASE + 10, T(S_DBL_DYE));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)dbl, T(S_M_DBLCLICK));

    HMENU lang = CreatePopupMenu();
    int sel = g_langSetting;
    AppendMenuW(lang, MF_STRING | (sel == UL_AUTO ? MF_CHECKED : 0), ID_LANG_BASE + UL_AUTO, T(S_L_AUTO));
    for (int l = UL_ZHTW; l <= UL_KO; ++l) AppendMenuW(lang, MF_STRING | (sel == l ? MF_CHECKED : 0), ID_LANG_BASE + l, LangLabel(l));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)lang, T(S_M_LANG));
    AppendMenuW(m, MF_STRING, ID_SETTINGS, T(S_M_SETTINGS));
    AppendMenuW(m, MF_STRING, ID_EXIT, T(S_M_EXIT));

    SetForegroundWindow(hwnd);
    TrackPopupMenu(m, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, NULL);
    HideMenuTip();
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
}

static void HandleCommand(int id) {
    switch (id) {
    case ID_TOGGLE: ToggleBorderless(); break;
    case ID_RESET: ResetWindow(); break;
    case ID_LOCK: ToggleLock(); break;
    case ID_CPU_ENABLE:
        g_cpuEnabled = !g_cpuEnabled;
        SaveInt(L"CpuEnabled", g_cpuEnabled ? 1 : 0);
        WakeEngine();
        break;
    case ID_CPU_ALW: SetMode(1); break;
    case ID_CPU_MIN: SetMode(2); break;
    case ID_CPU_BG: SetMode(3); break;
    case ID_ECO:
        g_eco = !g_eco;
        SaveInt(L"Eco", g_eco ? 1 : 0);
        WakeEngine();
        break;
    case ID_SHOWTIP:
        g_showTip = !g_showTip;
        SaveInt(L"ShowTip", g_showTip ? 1 : 0);
        ApplyTrayState();
        break;
    case ID_AFF_ALL: SetAffMask((unsigned long long)g_maskAll); break;
    case ID_AFF_P: SetAffMask((unsigned long long)g_maskP); break;
    case ID_AFF_PNOHT: SetAffMask((unsigned long long)g_maskPnoHT); break;
    case ID_AFF_E: SetAffMask((unsigned long long)g_maskE); break;
    case ID_RESTART_CLIENT: StartRestart(false); break;
    case ID_RESTART_LAUNCHER: StartRestart(true); break;
    case ID_TERM:
        if (GetClientPids().empty()) ShowNoGameDialog();
        else TerminateAllClients(0);
        break;
    case ID_HIDE_TASKBAR:
        if (!g_hideTaskbar && GetClientPids().empty()) {   // 遊戲沒有執行時不能開啟 (關閉則隨時可以)
            ShowNoGameDialog();
            break;
        }
        g_hideTaskbar = !g_hideTaskbar;
        SaveInt(L"HideTaskbar", g_hideTaskbar ? 1 : 0);
        g_tbSig = 0;
        ApplyTaskbarButtons(g_hideTaskbar);
        break;
    case ID_MOUSE_CLIP:
        g_mouseClip = !g_mouseClip;
        if (g_mouseClip) LoadMouseClipMargin();   // 開啟時重新讀取隱藏設定，方便測試時修改 ini
        SaveInt(L"MouseClip", g_mouseClip ? 1 : 0);
        UpdateMouseClip();
        break;
    case ID_SETTINGS:
        ShowSettingsDialog();
        break;
    case ID_EXIT:
        DestroyWindow(g_hWnd);
        break;
    default:
        if (id >= ID_RATIO_BASE && id < ID_RATIO_BASE + kRatioCount) {
            g_ratio = kRatios[id - ID_RATIO_BASE];
            SaveInt(L"Ratio", g_ratio);
            WakeEngine();
        } else if (id > ID_PRIO_CPU_BASE && id <= ID_PRIO_CPU_BASE + 6) {
            SetCfg(g_cfgCpuPrio, L"CpuPriority", id - ID_PRIO_CPU_BASE);
            ApplyBaseToAll();
        } else if (id > ID_GPU_BASE && id <= ID_GPU_BASE + 6) {
            SetCfg(g_cfgGpuPrio, L"GpuPriority", id - ID_GPU_BASE);
            ApplyBaseToAll();
        } else if (id > ID_IO_BASE && id <= ID_IO_BASE + 4) {
            SetCfg(g_cfgIoPrio, L"IoPriority", id - ID_IO_BASE);
            ApplyBaseToAll();
        } else if (id >= ID_AFFCORE_BASE && id < ID_AFFCORE_BASE + 64) {
            // 切換單一核心：尚未設定時，以「全部核心」為起點
            unsigned long long cur = g_cfgAffMask;
            if (cur == 0) cur = (unsigned long long)g_maskAll;
            unsigned long long nm = (cur ^ (1ULL << (id - ID_AFFCORE_BASE))) & (unsigned long long)g_maskAll;
            if (nm == 0) Notify(T(S_NEED_ONE_CORE));
            else SetAffMask(nm);
        } else if (id >= ID_DBL_BASE && id <= ID_DBL_BASE + 10) {
            g_dblAction = id - ID_DBL_BASE;
            SaveInt(L"DoubleClick", g_dblAction);
        } else if (id >= ID_OV_ENABLE && id <= ID_OV_LAST) {
            HandleOverlayCommand(id);
        } else if (id >= ID_IMG_MASTER && id <= ID_IMG_LAST) {
            HandleImageCommand(id);
        } else if (id >= ID_TMR_MASTER && id <= ID_TMR_LAST) {
            HandleTimerCommand(id);
        } else if (id >= ID_MAG_MASTER && id <= ID_MAG_LAST) {
            HandleMagCommand(id);
        } else if (id >= ID_MK_MASTER && id <= ID_MK_LAST) {
            HandleMkCommand(id);
        } else if (id == ID_DYE_TOGGLE) {
            DyeToggle();
        } else if (id >= ID_MIR_MASTER && id <= ID_MIR_LAST) {
            HandleMirCommand(id);
        } else if (id >= ID_LANG_BASE && id <= ID_LANG_BASE + kLangCount) {
            const int oldLang = g_lang;
            g_langSetting = id - ID_LANG_BASE;
            ApplyLanguage();
            SaveString(L"Language", LangName(g_langSetting));
            ApplyTrayState();
            if (g_lang != oldLang) {   // 已開啟的視窗立即換成新語言
                DyeLangChanged();
                if (g_setDlg) PostMessageW(g_setDlg, WM_SD_LANG, 0, 0);
            }
        }
        break;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_IN_TMRHOVER) {   // 輸入執行緒：滑鼠在鎖定的計時器上
        POINT p;
        p.x = (LONG)(LONG_PTR)wp;
        p.y = (LONG)lp;
        TmrHoverAt(p, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
        return 0;
    }
    if (msg == WM_IN_MAGMID) return MagPickMiddle() ? 1 : 0;
    if (g_wmTaskbarCreated && msg == g_wmTaskbarCreated) {
        Shell_NotifyIconW(NIM_ADD, &g_nid);   // explorer 重啟後補回通知區域圖示
        ReleaseTaskbarList();                 // 舊的 COM 物件已失效，下一次偵測時重新建立並再次隱藏
        g_tbLastApply = 0;
        return 0;
    }
    switch (msg) {
    case WM_TRAYICON:
        if (lp == WM_RBUTTONUP) ShowMenu(hwnd);
        else if (lp == WM_LBUTTONDBLCLK) OnTrayDoubleClick();
        else if (lp == WM_MOUSEMOVE) OnTrayHover();
        return 0;
    case WM_TIMER:
        if (wp == TIMER_SYNC) {
            SyncWindows();
            GuardSync();
        } else if (wp == TIMER_REGRAY) {
            RegrayAllLocked();
            if (--g_regrayLeft <= 0) KillTimer(hwnd, TIMER_REGRAY);
        } else if (wp == TIMER_MODECHECK) {
            KillTimer(hwnd, TIMER_MODECHECK);
            ModeCheck();
        } else if (wp == TIMER_CLIP) {
            UpdateMouseClip();
        } else if (wp == TIMER_TMRTICK) {
            TmrTick();           // 倒數/計時器：計時中每 33 毫秒更新一次
        } else if (wp == TIMER_TMRCOVER) {
            TmrCheckCovered();   // 計時工具：被工作列 / 遊戲視窗蓋住時重新置頂
        } else if (wp == TIMER_TMRHOVER) {
            TmrHoverPoll();      // 計時工具：鎖定位置時，滑鼠不在圖示上就讓點擊穿透
        } else if (wp == TIMER_NOTEHOVER) {
            NoteHoverPoll();     // 文字便利貼：鎖定時，滑鼠在捲動條上 (或按住 Ctrl) 才不穿透
        } else if (wp == TIMER_IMGCOVER) {
            ImgCheckCovered();   // 圖片置頂：被工作列 / 遊戲視窗蓋住時重新置頂
        } else if (wp == TIMER_TOAST) {
            HideToast();   // 圖示上方的提示顯示時間到
        } else if (wp == TIMER_TRAYHOVER) {
            if (CursorOnTrayIcon()) ApplyTrayState();   // 仍停留在圖示上：更新提示
            else KillTimer(hwnd, TIMER_TRAYHOVER);                    // 已離開：停止更新
        }
        return 0;
    case WM_DISPLAYCHANGE:
        ImgSyncAll();   // 螢幕解析度 / 數量改變：重新修正圖片的位置
        g_magDirty = true;
        TmrDisplayChange();
        return 0;
    case WM_SND_DONE:       // 聲音執行緒：音效檔播放完畢
        if (wp < (WPARAM)kTmrCount) g_tmrRun[wp].sndTest = false;
        return 0;
    case WM_SND_FAILED:     // 聲音執行緒：檔案無法播放
        ShowToast(T(S_TMR_SND_FALLBACK));
        return 0;
    case WM_TMR_OPENSET:    // 計時器視窗的設定按鈕
        g_tmrSelReq = (int)wp;
        ShowSettingsDialog(SP_TMR);
        return 0;
    case WM_UI_REAPPLY:
        ApplyBaseSettings((DWORD)wp);
        return 0;
    case WM_UI_THROTTLE:
        g_throttleOn = (wp != 0);
        ApplyTrayState();
        if (g_ovHwnd && IsWindowVisible(g_ovHwnd)) RenderOverlay(false);   // 「(限制中)」標示隨狀態更新
        return 0;
    case WM_UI_OVERLAY:
        UpdateOverlayVisibility();
        if (g_ovHwnd && IsWindowVisible(g_ovHwnd)) RenderOverlay(false);
        return 0;
    case WM_MENUSELECT: {
        UINT flags = HIWORD(wp);
        if (flags == 0xFFFF && lp == 0) {   // 選單已關閉
            HideMenuTip();
            break;
        }
        if (flags & (MF_POPUP | MF_SYSMENU)) {   // 子選單標題：不顯示提示
            HideMenuTip();
            break;
        }
        const wchar_t* tip = MenuTipText(LOWORD(wp));
        if (tip) ShowMenuTip((HMENU)lp, LOWORD(wp), tip);
        else HideMenuTip();
        break;
    }
    case WM_COMMAND:
        HandleCommand((int)LOWORD(wp));
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        if (wp) ShutdownEngine();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

