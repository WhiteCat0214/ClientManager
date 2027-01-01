// ClientManager 模組：視窗管理 (無邊框 / 鎖定 / 重置)、優先權與親和性、顯示模式、隱藏工作列按鈕、限制滑鼠範圍
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  視窗管理 (無邊框 / 鎖定 / 重置)
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
//  程序優先權 / 親和性 (類似 Process Lasso)：偵測到 Client.exe 啟動後自動套用
// ---------------------------------------------------------------------------
static DWORD PrioClassFromLevel(int lv) {
    switch (lv) {
    case 1: return IDLE_PRIORITY_CLASS;
    case 2: return BELOW_NORMAL_PRIORITY_CLASS;
    case 3: return NORMAL_PRIORITY_CLASS;
    case 4: return ABOVE_NORMAL_PRIORITY_CLASS;
    case 5: return HIGH_PRIORITY_CLASS;
    case 6: return REALTIME_PRIORITY_CLASS;
    }
    return 0;
}

// 偵測核心類型 (大核 / 小核 / 超執行緒)：效率等級最高的是大核 (P-core)；非混合架構時全部視為大核
static void InitCpuTopologyImpl() {
    DWORD_PTR procMask = 0, sysMask = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &procMask, &sysMask);
    g_maskAll = sysMask;
    g_maskP = g_maskPnoHT = g_maskE = sysMask;
    g_coreCount = 0;
    for (int i = 0; i < 64; ++i) {
        if ((sysMask >> i) & 1) g_coreCount = i + 1;
        g_coreType[i] = 0;
    }
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, NULL, &len);
    if (!len) return;
    std::vector<BYTE> buf(len);
    if (!GetLogicalProcessorInformationEx(RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)buf.data(), &len)) return;
    struct CoreInfo { BYTE eff; DWORD_PTR mask; };
    std::vector<CoreInfo> cores;
    BYTE maxEff = 0, minEff = 255;
    for (DWORD off = 0; off < len;) {
        PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX p = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(buf.data() + off);
        if (p->Size == 0) break;
        if (p->Relationship == RelationProcessorCore && p->Processor.GroupCount >= 1 && p->Processor.GroupMask[0].Group == 0) {
            CoreInfo c;
            c.eff = p->Processor.EfficiencyClass;
            c.mask = p->Processor.GroupMask[0].Mask;
            cores.push_back(c);
            if (c.eff > maxEff) maxEff = c.eff;
            if (c.eff < minEff) minEff = c.eff;
        }
        off += p->Size;
    }
    if (cores.empty()) return;
    g_hybrid = (maxEff != minEff);
    DWORD_PTR mp = 0, mpn = 0, me = 0;
    for (size_t i = 0; i < cores.size(); ++i) {
        bool isP = !g_hybrid || cores[i].eff == maxEff;
        bool first = true;
        for (int b = 0; b < 64; ++b) {
            if (!((cores[i].mask >> b) & 1)) continue;
            int type;
            if (g_hybrid) type = isP ? (first ? 1 : 2) : (first ? 3 : 4);
            else type = first ? 5 : 6;
            g_coreType[b] = type;
            if (isP && first) mpn |= ((DWORD_PTR)1 << b);
            first = false;
        }
        if (isP) mp |= cores[i].mask;
        else me |= cores[i].mask;
    }
    if (mpn) g_maskPnoHT = mpn & sysMask;   // 大小核與一般 CPU 都需要：每顆 (大核) 實體核心的第一個執行緒
    if (g_hybrid) {
        if (mp) g_maskP = mp & sysMask;
        if (me) g_maskE = me & sysMask;
    }
}

static void InitCpuTopology() {
    DetectCpuVendor();
    InitCpuTopologyImpl();
    // 核心配置簽章：換到不同 CPU (或在 BIOS 改了核心 / 超執行緒設定) 時會不同
    g_topoSig = L"all=" + U64ToStr((unsigned long long)g_maskAll) + L";p=" + U64ToStr((unsigned long long)g_maskP) +
                L";e=" + U64ToStr((unsigned long long)g_maskE) + L";h=" + std::wstring(g_hybrid ? L"1" : L"0");
}

static int LevelFromPrioClass(DWORD c) {
    switch (c) {
    case IDLE_PRIORITY_CLASS: return 1;
    case BELOW_NORMAL_PRIORITY_CLASS: return 2;
    case NORMAL_PRIORITY_CLASS: return 3;
    case ABOVE_NORMAL_PRIORITY_CLASS: return 4;
    case HIGH_PRIORITY_CLASS: return 5;
    case REALTIME_PRIORITY_CLASS: return 6;
    }
    return 0;
}

// GPU 優先權：依序嘗試不同的存取權限 (部分系統需要較高權限才能讀寫)
static int ReadGpuClassPid(DWORD pid, LONG* status) {
    if (!g_D3dkmtGetPrio) {
        if (status) *status = (LONG)0xC0000002;   // STATUS_NOT_IMPLEMENTED：此系統沒有提供讀取介面
        return -1;
    }
    const DWORD masks[3] = { PROCESS_QUERY_INFORMATION, PROCESS_QUERY_INFORMATION | PROCESS_SET_INFORMATION, PROCESS_ALL_ACCESS };
    LONG last = (LONG)0xC0000022;   // STATUS_ACCESS_DENIED
    for (int i = 0; i < 3; ++i) {
        HANDLE h = OpenProcess(masks[i], FALSE, pid);
        if (!h) continue;
        int c = -1;
        LONG st = g_D3dkmtGetPrio(h, &c);
        CloseHandle(h);
        last = st;
        if (st >= 0 && c >= 0 && c <= 5) {
            if (status) *status = 0;
            return c;
        }
    }
    if (status) *status = last;
    return -1;
}

static void WriteGpuClassPid(DWORD pid, int cls) {
    if (!g_D3dkmtSetPrio || cls < 0) return;
    const DWORD masks[2] = { PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, PROCESS_ALL_ACCESS };
    for (int i = 0; i < 2; ++i) {
        HANDLE h = OpenProcess(masks[i], FALSE, pid);
        if (!h) continue;
        LONG st = g_D3dkmtSetPrio(h, cls);
        CloseHandle(h);
        if (st >= 0) return;
    }
}

static bool IsLowered(DWORD pid) {
    std::lock_guard<std::mutex> lk(g_loweredMtx);
    return g_lowered.count(pid) != 0;
}

static void MarkLowered(DWORD pid, bool on) {
    std::lock_guard<std::mutex> lk(g_loweredMtx);
    if (on) g_lowered.insert(pid);
    else g_lowered.erase(pid);
}

static void SetAffMask(unsigned long long m);

// 第一次偵測到遊戲時，把「尚未設定」的項目從執行中的遊戲讀出來並存進設定檔
static void InitBaseFromClient(DWORD pid) {
    bool needCp = (g_cfgCpuPrio == 0), needAff = (g_cfgAffMask == 0), needGpu = (g_cfgGpuPrio == 0), needIo = (g_cfgIoPrio == 0);
    if (!needCp && !needAff && !needGpu && !needIo) return;
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return;
    if (needCp) {
        DWORD c = GetPriorityClass(h);
        bool ambiguous = (c == IDLE_PRIORITY_CLASS && g_cpuEnabled && g_eco);   // 可能是本工具剛降下去的，無法判斷
        int lv = LevelFromPrioClass(c);
        if (lv && !ambiguous) SetCfg(g_cfgCpuPrio, L"CpuPriority", lv);
    }
    if (needAff) {
        DWORD_PTR pm = 0, sm = 0;
        if (GetProcessAffinityMask(h, &pm, &sm) && pm) SetAffMask((unsigned long long)pm);
    }
    if (needGpu) {
        int c = ReadGpuClassPid(pid, NULL);
        if (c >= 0) SetCfg(g_cfgGpuPrio, L"GpuPriority", c + 1);
    }
    if (needIo && g_NtQuery) {
        ULONG v = 0, ret = 0;
        if (g_NtQuery(h, 33 /* ProcessIoPriority */, &v, sizeof(v), &ret) >= 0) SetCfg(g_cfgIoPrio, L"IoPriority", (v >= 3) ? 4 : (int)v + 1);
    }
    CloseHandle(h);
}

static void ApplyBaseSettings(DWORD pid) {
    int cp = g_cfgCpuPrio, gp = g_cfgGpuPrio, io = g_cfgIoPrio;
    unsigned long long am = g_cfgAffMask;
    if (!cp && !gp && !io && !am) return;
    HANDLE h = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return;
    // 限制中 (已降低優先權) 時不套用 CPU / GPU / I/O 優先權，解除限制時會還原成設定值
    bool low = IsLowered(pid);
    if (cp && !low) {
        DWORD cls = PrioClassFromLevel(cp);
        if (SetPriorityClass(h, cls)) {
            g_prioErr = 0;
        } else {
            DWORD e = GetLastError();
            if (cls == REALTIME_PRIORITY_CLASS) SetPriorityClass(h, HIGH_PRIORITY_CLASS);   // 無法設為即時時，至少設為「高」，避免停在低優先權
            g_prioErr = e;
        }
    }
    if (am) {
        DWORD_PTR m = (DWORD_PTR)(am & (unsigned long long)g_maskAll);
        if (m) SetProcessAffinityMask(h, m);
    }
    if (gp && !low) WriteGpuClassPid(pid, gp - 1);   // 0=Idle ... 5=Realtime
    if (io && !low && g_NtSetInfo) {
        ULONG v = (ULONG)(io - 1);                            // 0=極低 1=低 2=正常 3=高
        g_NtSetInfo(h, 33 /* ProcessIoPriority */, &v, sizeof(v));
    }
    CloseHandle(h);
}

static void ApplyBaseToAll() {
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < pids.size(); ++i) ApplyBaseSettings(pids[i]);
}

static void SetAffMask(unsigned long long m) {
    g_cfgAffMask = m;
    SaveString(L"CpuAffinityMask", U64ToStr(m));
    SaveString(L"CpuTopology", g_topoSig);
    ApplyBaseToAll();
}

struct WinState { RECT client; bool hasClient; bool managed; int stable; RECT last; bool lockDone; ULONGLONG enforceUntil; bool ours; };   // ours：目前的無邊框是本工具套用的
static std::map<HWND, WinState> g_wins;   // 只在 UI 執行緒使用

static WinState& GetState(HWND h) {
    std::map<HWND, WinState>::iterator it = g_wins.find(h);
    if (it == g_wins.end()) {
        WinState ws;
        ZeroMemory(&ws, sizeof(ws));
        GetWindowRect(h, &ws.last);
        it = g_wins.insert(std::make_pair(h, ws)).first;
    }
    return it->second;
}

static bool HasCaption(HWND h) {
    LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE);
    return (s & WS_CAPTION) == WS_CAPTION;
}

static void SaveClient(HWND h, WinState& ws) {
    // 只記錄視窗模式 (有標題列) 的大小與位置：全螢幕或無邊框狀態的大小不能當成「原本的視窗大小」
    if (IsIconic(h) || IsZoomed(h) || !HasCaption(h)) return;
    RECT c;
    POINT p;
    p.x = 0;
    p.y = 0;
    GetClientRect(h, &c);
    ClientToScreen(h, &p);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) &&
        c.right >= mi.rcMonitor.right - mi.rcMonitor.left && c.bottom >= mi.rcMonitor.bottom - mi.rcMonitor.top) return;   // 客戶區涵蓋整個螢幕 (全螢幕切換中的過渡大小)
    if (c.right > 100 && c.bottom > 100) {
        ws.client.left = p.x;
        ws.client.top = p.y;
        ws.client.right = p.x + c.right;
        ws.client.bottom = p.y + c.bottom;
        ws.hasClient = true;
    }
}

static RECT DefaultClientRect(HWND h) {
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    HMONITOR m = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(m, &mi);
    const int w = 1280, hh = 720;
    RECT r;
    r.left = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    r.top = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - hh) / 2;
    r.right = r.left + w;
    r.bottom = r.top + hh;
    return r;
}

// 把「客戶區」放到指定的螢幕座標：先用 AdjustWindowRectEx 估算，再讀回實際客戶區做校正
static void PlaceClient(HWND h, const RECT& want, LONG_PTR style, LONG_PTR ex) {
    RECT o = want;
    AdjustWindowRectEx(&o, (DWORD)style, FALSE, (DWORD)ex);
    SetWindowPos(h, NULL, o.left, o.top, o.right - o.left, o.bottom - o.top,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    for (int i = 0; i < 3; ++i) {
        RECT c;
        POINT p;
        p.x = 0;
        p.y = 0;
        GetClientRect(h, &c);
        ClientToScreen(h, &p);
        RECT a;
        a.left = p.x;
        a.top = p.y;
        a.right = p.x + c.right;
        a.bottom = p.y + c.bottom;
        if (a.left == want.left && a.top == want.top && a.right == want.right && a.bottom == want.bottom) break;
        RECT w;
        GetWindowRect(h, &w);
        SetWindowPos(h, NULL,
                     w.left + (want.left - a.left),
                     w.top + (want.top - a.top),
                     (w.right - w.left) + ((want.right - want.left) - (a.right - a.left)),
                     (w.bottom - w.top) + ((want.bottom - want.top) - (a.bottom - a.top)),
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

// 改變樣式但保持「客戶區」大小與位置不變 (反覆鎖定 / 解鎖不會越變越小)
static void SetStyleKeepClient(HWND h, LONG_PTR newStyle) {
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    bool normal = !IsIconic(h) && !IsZoomed(h);
    RECT want;
    want.left = want.top = want.right = want.bottom = 0;
    if (normal) {
        RECT cr;
        POINT tl;
        tl.x = 0;
        tl.y = 0;
        GetClientRect(h, &cr);
        ClientToScreen(h, &tl);
        want.left = tl.x;
        want.top = tl.y;
        want.right = tl.x + cr.right;
        want.bottom = tl.y + cr.bottom;
    }
    SetWindowLongPtrW(h, GWL_STYLE, newStyle);
    if (normal && want.right > want.left && want.bottom > want.top) {
        PlaceClient(h, want, newStyle, ex);
    } else {
        SetWindowPos(h, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

// 鎖定位置：記錄鎖定時的視窗左上角、「移動」系統選單灰階；使用者拖曳時取消並回到原位
static void UpdateLockPos(HWND h) {
    RECT r;
    GetWindowRect(h, &r);
    POINT p;
    p.x = r.left;
    p.y = r.top;
    g_lockPos[h] = p;
}

static void SetMoveMenu(HWND h, bool enabled) {
    HMENU sm = GetSystemMenu(h, FALSE);
    if (!sm) return;
    UINT f = MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(sm, SC_MOVE, f);
    if (g_lockStyle == 0) {   // 不改視窗樣式的鎖定：「大小」「最大化」也一起變灰
        EnableMenuItem(sm, SC_SIZE, f);
        EnableMenuItem(sm, SC_MAXIMIZE, f);
    }
}

static void EnsureLockState(HWND h) {
    if (g_lockPos.find(h) == g_lockPos.end()) UpdateLockPos(h);
    SetMoveMenu(h, false);
}

// 系統每次開啟標題列選單都會重設「移動」的狀態：偵測到選單開啟就立刻變灰，
// 並在接下來約 0.25 秒內每 30 毫秒再補一次 (遊戲自己處理選單時可能晚一步重設)
static void RegrayAllLocked() {
    if (!g_locked) return;
    for (std::map<HWND, POINT>::iterator it = g_lockPos.begin(); it != g_lockPos.end(); ++it) SetMoveMenu(it->first, false);
    if (g_gameHwnd && g_lockPos.find(g_gameHwnd) == g_lockPos.end()) SetMoveMenu(g_gameHwnd, false);
}

static void StartRegrayBurst() {
    g_regrayLeft = 8;
    if (g_hWnd) SetTimer(g_hWnd, TIMER_REGRAY, 30, NULL);
}

static void ApplyLock(HWND h, bool lock) {
    if (!HasCaption(h)) return;   // 無邊框狀態下沒有邊框可鎖，還原時才會套用
    if (g_lockStyle == 1) {       // 舊做法：移除縮放邊框與最大化按鈕 (部分情況下遊戲自己切換顯示器模式會沒有反應)
        LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE);
        if (lock) s &= ~(LONG_PTR)(WS_THICKFRAME | WS_MAXIMIZEBOX);
        else s |= (LONG_PTR)(WS_THICKFRAME | WS_MAXIMIZEBOX);
        SetStyleKeepClient(h, s);
    }
    if (lock) {
        UpdateLockPos(h);
        SetMoveMenu(h, false);
    } else {
        g_lockPos.erase(h);
        SetMoveMenu(h, true);
    }
}

// ---------------------------------------------------------------------------
//  遊戲的三種顯示器模式：視窗模式 / 全螢幕模式 / 無邊框全視窗模式
//  本工具的無邊框 / 鎖定 / 重置只在「視窗模式」(有標題列) 運作，以及「本工具自己套用的無邊框」(可以還原回視窗模式)；
//  遊戲自己的全螢幕模式與無邊框全視窗模式 (沒有標題列、涵蓋整個螢幕、不是本工具套用的) 一律不去動
// ---------------------------------------------------------------------------
static bool RectCoversMonitor(HWND h) {
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT wr;
    if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) || !GetWindowRect(h, &wr)) return false;
    return wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top && wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
}

static bool RectIsWorkArea(HWND h) {
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT wr;
    if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) || !GetWindowRect(h, &wr)) return false;
    return EqualRect(&wr, &mi.rcWork) != 0;
}

// 本工具套用的無邊框是否還維持著：回到視窗模式 (有標題列)，或遊戲自己切成全螢幕 / 無邊框全視窗 (涵蓋整個螢幕而且不是工作區大小) 時就放手
static void UpdateOursFlag(HWND h, WinState& ws) {
    if (!ws.ours) return;
    if (HasCaption(h)) {
        ws.ours = false;
        return;
    }
    if (RectCoversMonitor(h) && !RectIsWorkArea(h)) ws.ours = false;
}

// 目前是不是本工具可以控制的狀態：視窗模式，或本工具套用的無邊框
static bool IsControllable(HWND h, WinState& ws) {
    UpdateOursFlag(h, ws);
    return HasCaption(h) || ws.ours;
}

static void ApplyBorderless(HWND h) {
    if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
    LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE);
    s &= ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME);
    SetWindowLongPtrW(h, GWL_STYLE, s);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    HMONITOR m = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(m, &mi);
    SetWindowPos(h, HWND_TOP, mi.rcWork.left, mi.rcWork.top,
                 mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                 SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    GetState(h).ours = true;   // 這個無邊框是本工具套用的
}

static void RestoreWindow(HWND h, WinState& ws) {
    ws.ours = false;
    if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
    LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE) | (LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX);
    if (g_locked && g_lockStyle == 1) s &= ~(LONG_PTR)(WS_THICKFRAME | WS_MAXIMIZEBOX);
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    SetWindowLongPtrW(h, GWL_STYLE, s);
    RECT c = ws.hasClient ? ws.client : DefaultClientRect(h);
    PlaceClient(h, c, s, ex);
    if (g_locked) {
        UpdateLockPos(h);
        SetMoveMenu(h, false);
    } else {
        g_lockPos.erase(h);
        SetMoveMenu(h, true);
    }
}

static void ToggleBorderless() {
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty()) {
        ShowNoGameDialog();
        return;
    }
    LimitPause lp;
    bool handled = false;
    for (size_t i = 0; i < wins.size(); ++i) {
        HWND h = wins[i];
        WinState& ws = GetState(h);
        UpdateOursFlag(h, ws);
        if (HasCaption(h)) {   // 視窗模式：切換成無邊框
            ws.managed = true;
            if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
            SaveClient(h, ws);
            ApplyBorderless(h);
            g_borderless = true;
            handled = true;
        } else if (ws.ours) {   // 本工具套用的無邊框：還原回視窗模式
            ws.managed = true;
            RestoreWindow(h, ws);
            g_borderless = false;
            handled = true;
        }
        // 其他：遊戲自己的全螢幕 / 無邊框全視窗模式，不處理
    }
    if (!handled) {
        Notify(T(S_TIP_WINDOWED));
        return;
    }
    SaveWindowState();
}

static void ResetWindow() {
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty()) {
        ShowNoGameDialog();
        return;
    }
    LimitPause lp;
    bool handled = false;
    for (size_t i = 0; i < wins.size(); ++i) {
        WinState& ws = GetState(wins[i]);
        if (!IsControllable(wins[i], ws)) continue;   // 遊戲自己的全螢幕 / 無邊框全視窗模式：不處理
        ws.managed = true;
        RestoreWindow(wins[i], ws);
        handled = true;
    }
    if (!handled) {
        Notify(T(S_TIP_WINDOWED));
        return;
    }
    g_borderless = false;
    SaveWindowState();
}

static void ToggleLock() {
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty() && !g_locked) {
        ShowNoGameDialog();
        return;
    }
    g_locked = !g_locked;
    LimitPause lp;
    for (size_t i = 0; i < wins.size(); ++i) ApplyLock(wins[i], g_locked);
    if (!g_locked) g_lockPos.clear();
    SaveWindowState();
}

// 工具啟動時：同步遊戲現況到選單勾選狀態
static void InitialSync() {
    RememberClientInfo(GetClientPids());
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty()) return;   // 遊戲沒開：沿用設定檔記錄的無邊框 / 鎖定狀態
    bool sawCaption = false, sawOurs = false;
    for (size_t i = 0; i < wins.size(); ++i) {
        HWND h = wins[i];
        WinState& ws = GetState(h);
        ws.managed = true;
        if (HasCaption(h)) {
            sawCaption = true;
            SaveClient(h, ws);
            if (g_lockStyle == 1) {   // 舊做法的鎖定會移除縮放邊框：依視窗樣式判斷目前是否鎖定
                LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE);
                g_locked = ((st & WS_THICKFRAME) == 0);
            }
            if (g_locked) EnsureLockState(h);
        } else if (RectIsWorkArea(h)) {
            ws.ours = true;   // 鋪滿工作區的無邊框：視為之前由本工具套用的 (本工具重新啟動)
            sawOurs = true;
        }
        // 其他：遊戲自己的全螢幕 / 無邊框全視窗模式，不當作本工具的無邊框
    }
    if (sawOurs) g_borderless = true;
    else if (sawCaption) g_borderless = false;   // 只有遊戲自己的全螢幕時，沿用設定檔記錄的狀態
}

// 每 500ms：偵測「新出現的遊戲視窗」(重啟遊戲後)，穩定後自動套用目前的無邊框/鎖定狀態
// ---------------------------------------------------------------------------
//  隱藏遊戲在工作列上的按鈕 (ITaskbarList::DeleteTab / AddTab)
//  只影響工作列按鈕，不改變視窗本身
// ---------------------------------------------------------------------------
static bool EnsureTaskbarList() {
    if (g_taskbarList) return true;
    ITaskbarList* tl = NULL;
    if (FAILED(CoCreateInstance(__uuidof(TaskbarList), NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl))) || !tl) return false;
    if (FAILED(tl->HrInit())) {
        tl->Release();
        return false;
    }
    g_taskbarList = tl;
    return true;
}

static void ReleaseTaskbarList() {
    if (g_tbl3) {
        g_tbl3->Release();
        g_tbl3 = NULL;
    }
    if (g_gearIcon) {
        DestroyIcon(g_gearIcon);
        g_gearIcon = NULL;
    }
    if (g_taskbarList) {
        g_taskbarList->Release();
        g_taskbarList = NULL;
    }
}

// 對所有遊戲視窗套用 (hide = true：隱藏工作列按鈕；false：顯示)
static void ApplyTaskbarButtons(bool hide) {
    if (!EnsureTaskbarList()) return;
    for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end(); ++it) {
        if (!IsWindow(it->first)) continue;
        if (hide) g_taskbarList->DeleteTab(it->first);
        else g_taskbarList->AddTab(it->first);
    }
    g_tbLastApply = GetTickCount64();
}

// ---------------------------------------------------------------------------
//  限制滑鼠移動範圍 (ClipCursor)
//  避免遊戲在全螢幕模式下，滑鼠移到畫面邊緣時觸發視角變化：
//  只有在「選單已啟用、遊戲為前景視窗、而且處於全螢幕模式」時，才把滑鼠限制在遊戲畫面內縮 g_mouseClipMargin 像素的範圍內；
//  其餘情況 (切到別的視窗、最小化、離開全螢幕、關閉功能、結束本工具) 一律立刻放掉
// ---------------------------------------------------------------------------
// 全螢幕模式：視窗沒有標題列，而且完全涵蓋所在的整個螢幕
static bool IsFullscreenWindow(HWND h) {
    return !HasCaption(h) && RectCoversMonitor(h);
}

// 系統目前是否有 Direct3D 獨佔全螢幕的程式在執行 (遊戲的「全螢幕模式」；「無邊框全視窗模式」不算)。
// 回傳 SHQueryUserNotificationState 的狀態值，查詢失敗時回傳 -1
static int QueryD3DFullscreenState() {
    QUERY_USER_NOTIFICATION_STATE st;
    if (FAILED(SHQueryUserNotificationState(&st))) return -1;
    return (int)st;
}

// 前景視窗是不是遊戲的視窗：已追蹤的遊戲主視窗，或和遊戲同一個行程的其他視窗
// (從 Alt+Tab 回到遊戲時，前景視窗不一定剛好是已追蹤的主視窗)
static bool IsGameForeground(HWND fg) {
    if (!fg) return false;
    if (g_wins.find(fg) != g_wins.end()) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid != 0 && pid == g_gamePid;
}

static bool IsTaskbarClass(HWND h);

// 「僅在遊戲視窗於前景時顯示」的浮層目前該不該顯示。
// 前景是本工具的選單 / 視窗或工作列時維持目前狀態，避免閃爍。
static bool FgOnlyAllows(bool shownNow) {
    const DWORD gp = g_gamePid;
    if (!gp) return false;
    const HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);
    if (fg && (fgPid == GetCurrentProcessId() || IsTaskbarClass(fg))) return shownNow;
    return fgPid == gp;
}

// 給輸入執行緒用：介面執行緒每次同步後複製一份遊戲視窗清單
static std::mutex g_fgMx;
static std::vector<HWND> g_fgWins;
static DWORD g_fgPid = 0;

static void GameFgPublish() {
    std::lock_guard<std::mutex> lk(g_fgMx);
    g_fgWins.clear();
    for (auto it = g_wins.begin(); it != g_wins.end(); ++it) g_fgWins.push_back(it->first);
    g_fgPid = g_gamePid;
}

static bool IsGameForegroundShared(HWND fg) {
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    std::lock_guard<std::mutex> lk(g_fgMx);
    return std::find(g_fgWins.begin(), g_fgWins.end(), fg) != g_fgWins.end() || (pid != 0 && pid == g_fgPid);
}

// 放掉本工具設定的滑鼠限制 (不處理計時器)
static void ReleaseClipOnly() {
    if (!g_clipActive) return;
    RECT cur;
    if (GetClipCursor(&cur) && EqualRect(&cur, &g_clipRect)) ClipCursor(NULL);   // 只放掉自己設定的，不動遊戲等其他程式設定的
    g_clipActive = false;
}

// 完全停止 (結束本工具時)
static void ReleaseMouseClip() {
    ReleaseClipOnly();
    if (g_clipTimerOn) {
        KillTimer(g_hWnd, TIMER_CLIP);
        g_clipTimerOn = false;
    }
}

static void UpdateMouseClip() {
    if (!g_mouseClip && !g_clipActive) return;
    HWND fg = GetForegroundWindow();
    bool gameFg = g_mouseClip && IsGameForeground(fg);
    bool want = false;
    RECT r = { 0, 0, 0, 0 }, wr = { 0, 0, 0, 0 }, mr = { 0, 0, 0, 0 };
    bool iconic = false, caption = false, full = false, exclusive = false, topmost = false;
    unsigned long wstyle = 0, wexstyle = 0;
    int quns = -1;
    if (gameFg) {
        iconic = IsIconic(fg) != 0;
        caption = HasCaption(fg);
        full = IsFullscreenWindow(fg);
        wstyle = (unsigned long)GetWindowLongPtrW(fg, GWL_STYLE);
        wexstyle = (unsigned long)GetWindowLongPtrW(fg, GWL_EXSTYLE);
        topmost = (wexstyle & WS_EX_TOPMOST) != 0;
        if (full) {
            quns = QueryD3DFullscreenState();
            exclusive = (quns == QUNS_RUNNING_D3D_FULL_SCREEN);
        }
        GetWindowRect(fg, &wr);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcMonitor;
        if (!iconic && full && (exclusive || g_mouseClipBorderless)) {   // 只在全螢幕模式 (獨佔全螢幕) 限制；ini 的 MouseClipBorderless=1 時無邊框全視窗模式也限制
            RECT cr;
            if (GetClientRect(fg, &cr)) {
                POINT tl = { cr.left, cr.top }, br = { cr.right, cr.bottom };
                ClientToScreen(fg, &tl);
                ClientToScreen(fg, &br);
                int w = br.x - tl.x, h = br.y - tl.y;
                int m = std::min(g_mouseClipMargin, std::max(0, (std::min(w, h) - 2) / 2));   // 避免範圍縮到沒有大小
                r.left = tl.x + m;
                r.top = tl.y + m;
                r.right = br.x - m;
                r.bottom = br.y - m;
                want = (r.right - r.left > 0 && r.bottom - r.top > 0);
            }
        }
    }
    if (gameFg) {   // 診斷：只記錄遊戲為前景時的狀態，內容有變化才更新
        RECT sys = { 0, 0, 0, 0 };
        GetClipCursor(&sys);
        char b[480];
        snprintf(b, sizeof(b), "mouseclip: game foreground, iconic=%d caption=%d fullscreen=%d d3dState=%d exclusive=%d topmost=%d style=0x%08lX exStyle=0x%08lX locked=%d lockStyle=%d window=[%ld,%ld,%ld,%ld] monitor=[%ld,%ld,%ld,%ld] want=%d active=%d target=[%ld,%ld,%ld,%ld] systemClip=[%ld,%ld,%ld,%ld]",
                 iconic ? 1 : 0, caption ? 1 : 0, full ? 1 : 0, quns, exclusive ? 1 : 0, topmost ? 1 : 0, wstyle, wexstyle, g_locked ? 1 : 0, g_lockStyle,
                 (long)wr.left, (long)wr.top, (long)wr.right, (long)wr.bottom, (long)mr.left, (long)mr.top, (long)mr.right, (long)mr.bottom,
                 want ? 1 : 0, g_clipActive ? 1 : 0, (long)r.left, (long)r.top, (long)r.right, (long)r.bottom,
                 (long)sys.left, (long)sys.top, (long)sys.right, (long)sys.bottom);
        std::string cur = b;
        if (cur != g_clipDbg) {
            g_clipDbg = cur;
            g_clipDbgTick = GetTickCount64();
        }
    }
    // 計時器：只有「功能啟用而且遊戲是前景」時才每 0.2 秒確認一次，
    // 所以全螢幕切換、從 Alt+Tab 回來這類過渡狀態都會在 0.2 秒內補上；不在遊戲裡時沒有計時器
    if (gameFg && !g_clipTimerOn) {
        SetTimer(g_hWnd, TIMER_CLIP, 200, NULL);
        g_clipTimerOn = true;
    } else if (!gameFg && g_clipTimerOn) {
        KillTimer(g_hWnd, TIMER_CLIP);
        g_clipTimerOn = false;
    }
    if (!want) {
        ReleaseClipOnly();
        return;
    }
    RECT cur;
    if (!g_clipActive || !GetClipCursor(&cur) || !EqualRect(&cur, &r)) {   // 遊戲自己改了限制範圍時再設定回來
        ClipCursor(&r);
        g_clipRect = r;
        g_clipActive = true;
    }
}

static void SyncWindows() {
    struct FgPublish { ~FgPublish() { GameFgPublish(); } } fgPublish;
    ULONGLONG now = GetTickCount64();
    std::vector<DWORD> pids = GetClientPids();
    RememberClientInfo(pids);
    DWORD newGamePid = pids.empty() ? 0 : pids[0];
    if (g_gamePid != newGamePid) {
        g_gamePid = newGamePid;
        if (g_monWake) SetEvent(g_monWake);   // 取樣執行緒依新的遊戲行程重新開始
    }
    g_fpsPid = newGamePid;
    UpdateGameHook();
    g_gameHwnd = NULL;
    bool busy = (now < g_fastUntil);   // 重啟遊戲後的一段時間內使用密集偵測

    // 優先權 / 親和性 / GPU / I/O：新偵測到的 Client 立即套用；偵測後 15 秒內每個週期確認一次，
    // 之後每 2 秒確認一次 (被遊戲或啟動器改回去時會再套用；限制中已降低優先權的行程不會被覆蓋)
    for (size_t i = 0; i < pids.size(); ++i) {
        std::map<DWORD, BaseTrack>::iterator it = g_base.find(pids[i]);
        if (it == g_base.end()) {
            BaseTrack bt;
            bt.since = now;
            bt.next = now + 2000;
            g_base[pids[i]] = bt;
            InitBaseFromClient(pids[i]);    // 尚未設定的項目：讀取目前值並存檔
            ApplyBaseSettings(pids[i]);     // 其餘：套用設定檔的值
            g_forceRefresh = true;          // 讓 CPU 限制引擎也立刻接手這個新行程
            WakeEngine();
            busy = true;
        } else {
            bool early = (now - it->second.since) < 15000;
            if (early) busy = true;
            if (early || now >= it->second.next) {
                ApplyBaseSettings(pids[i]);
                it->second.next = now + 2000;
            }
        }
    }
    for (std::map<DWORD, BaseTrack>::iterator it = g_base.begin(); it != g_base.end();) {
        if (std::find(pids.begin(), pids.end(), it->first) == pids.end()) it = g_base.erase(it);
        else ++it;
    }

    // 視窗：鎖定大小 / 無邊框
    std::vector<HWND> alive;
    for (size_t i = 0; i < pids.size(); ++i) {
        HWND h = FindMainWindow(pids[i]);
        if (!h) continue;
        alive.push_back(h);
        if (alive.size() == 1) g_gameHwnd = h;
        WinState& ws = GetState(h);
        RECT r;
        GetWindowRect(h, &r);
        bool big = (r.right - r.left) > 100 && (r.bottom - r.top) > 100 && !IsIconic(h);
        bool cap = HasCaption(h);
        if (!ws.managed) {
            busy = true;
            // 鎖定視窗大小：視窗一出現就立即套用 (保持客戶區不變，不需等視窗穩定)
            if (big && cap && g_locked && !g_borderless && !ws.lockDone) {
                LimitPause lp;
                ApplyLock(h, true);
                ws.lockDone = true;
                GetWindowRect(h, &r);
            }
            if (big && EqualRect(&r, &ws.last)) ws.stable++;
            else ws.stable = 0;
            ws.last = r;
            if (ws.stable >= 3) {   // 視窗大小穩定後 (約 0.75 秒) 才記錄原始大小並套用無邊框
                ws.managed = true;
                ws.enforceUntil = now + 20000;
                if (cap) {
                    LimitPause lp;
                    SaveClient(h, ws);
                    if (g_borderless) ApplyBorderless(h);
                    else if (g_locked) ApplyLock(h, true);
                }
            }
        }
        if (g_locked && cap) {
            EnsureLockState(h);   // 持續維持「移動」灰階與鎖定位置記錄
            // 遊戲自己把縮放邊框加回來時，只把樣式改回去 (保持目前的客戶區大小與位置，不會重設視窗大小)
            if (g_lockStyle == 1 && !g_borderless && !IsIconic(h) && (GetWindowLongPtrW(h, GWL_STYLE) & WS_THICKFRAME)) {
                LimitPause lp;
                ApplyLock(h, true);
            }
        }
    }
    for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end();) {
        if (std::find(alive.begin(), alive.end(), it->first) == alive.end()) {
            g_lockPos.erase(it->first);
            it = g_wins.erase(it);
        } else {
            ++it;
        }
    }
    // 隱藏遊戲工作列按鈕：遊戲視窗改變 (例如遊戲重啟) 時立刻套用，之後每 5 秒再確認一次
    // (視窗最小化 / 還原、explorer 重啟等情況下，按鈕可能被系統重新加回來)
    if (g_hideTaskbar && !g_wins.empty()) {
        size_t sig = 1;
        for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end(); ++it) sig = sig * 31 + (size_t)it->first;
        if (sig != g_tbSig || GetTickCount64() - g_tbLastApply >= 5000) {
            g_tbSig = sig;
            ApplyTaskbarButtons(true);
        }
    }
    UpdateMouseClip();   // 限制滑鼠移動範圍 (依目前的前景視窗確認)
    // 忙碌時 250ms 密集偵測，其餘時間每 1 秒檢查一次，降低閒置 CPU 使用
    UpdateOverlayVisibility();
    UINT want = busy ? kFastMs : kIdleMs;
    if (want != g_syncInterval) {
        g_syncInterval = want;
        SetTimer(g_hWnd, TIMER_SYNC, want, NULL);
    }
}

