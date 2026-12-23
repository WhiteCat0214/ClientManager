// ClientManager 模組：CPU 限制引擎 (BES 風格)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  CPU 限制引擎 (BES 風格)
//    * 每個週期內：暫停 N% 時間、執行其餘時間；週期隨比例自動調整 (執行片段至少約 4ms)
//    * 持久化 handle，不在迴圈內反覆 OpenProcess / 建立 Process 物件
//    * 前景判斷以「行程」為單位 (遊戲對話框也算前景)，且用事件即時喚醒
//    * 高解析度計時器 + QPC 補償，避免 Sleep() 的 15.6ms 粒度造成比例不準
//    * 限制期間可選擇同時降為 IDLE 優先權 + EcoQoS (Win11 會移到 E-core)
// ---------------------------------------------------------------------------
struct Target {
    DWORD pid;
    HANDLE h;
    HWND wnd;
    bool suspended;
    bool lowered;
    DWORD oldPrio;
    HWND iconWnd;       // 目前圖示狀態所屬的視窗
    bool iconBlue;      // 遊戲視窗圖示目前是否為藍色版
    HICON origBig, origSmall, blueBig, blueSmall;
    HICON restBig, restSmall;   // 還原時使用的圖示 (原本沒有自己的圖示時，改用視窗類別的圖示)
    int oldGpu, oldIo;          // 限制前的 GPU 優先權 (0..5) / I/O 優先權 (0..3)，-1 = 未知
    bool blueBigOwned, blueSmallOwned;
    HWND lowWnd;                // 記著「已降低優先權」屬性的視窗
};

static void WaitMs(double ms) {
    if (ms < 0.2) return;
    if (g_timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(ms * 10000.0);
        if (SetWaitableTimer(g_timer, &due, 0, NULL, NULL, FALSE)) {
            HANDLE hs[2] = { g_timer, g_wake };
            WaitForMultipleObjects(2, hs, FALSE, INFINITE);
            return;
        }
    }
    WaitForSingleObject(g_wake, (DWORD)(ms + 0.5));
}

static void CalcSlices(int ratioPct, double* suspendMs, double* cycleMs) {
    double r = (double)std::max(1, std::min(99, ratioPct)) / 100.0;
    const double runMin = 4.0;
    double cycle = runMin / (1.0 - r);
    if (cycle < 25.0) cycle = 25.0;
    if (cycle > 120.0) cycle = 120.0;
    double run = cycle * (1.0 - r);
    if (run < 2.0) run = 2.0;
    *cycleMs = cycle;
    *suspendMs = cycle - run;
}

static void SuspendT(Target& t) {
    if (!t.suspended && g_NtSuspend && g_NtSuspend(t.h) >= 0) t.suspended = true;
}

static void ResumeT(Target& t) {
    if (t.suspended) {
        if (g_NtResume) g_NtResume(t.h);
        t.suspended = false;
    }
}

static void SetEco(HANDLE h, bool on) {
    if (!g_SetProcInfo) return;
    PowerThrottleState s;
    s.Version = 1;
    s.ControlMask = on ? 1 : 0;
    s.StateMask = on ? 1 : 0;
    g_SetProcInfo(h, 4 /* ProcessPowerThrottling */, &s, sizeof(s));
}

static int ReadGpuClass(HANDLE h) {
    int c = -1;
    if (g_D3dkmtGetPrio && g_D3dkmtGetPrio(h, &c) >= 0 && c >= 0 && c <= 5) return c;
    return -1;
}

static int ReadIoHint(HANDLE h) {
    ULONG v = 0, ret = 0;
    if (g_NtQuery && g_NtQuery(h, 33 /* ProcessIoPriority */, &v, sizeof(v), &ret) >= 0) return (v >= 3) ? 3 : (int)v;
    return -1;
}

static void WriteGpuClass(HANDLE h, int c) {
    if (c >= 0 && g_D3dkmtSetPrio) g_D3dkmtSetPrio(h, c);
}

static void WriteIoHint(HANDLE h, int v) {
    if (v >= 0 && g_NtSetInfo) {
        ULONG x = (ULONG)v;
        g_NtSetInfo(h, 33 /* ProcessIoPriority */, &x, sizeof(x));
    }
}

// 降低優先權時在遊戲視窗上做記號：本工具被強制結束後，靠它知道哪些遊戲要還原 (RecoverStalePriority)
static const wchar_t* const kPropLowered = L"ClientManager.Lowered";

// 限制生效時：CPU 優先權降為 Idle、GPU 優先權降為 Idle、I/O 優先權降為極低，並啟用節能模式
static void LowerT(Target& t) {
    DWORD p = GetPriorityClass(t.h);
    if (p && p != IDLE_PRIORITY_CLASS) t.oldPrio = p;
    t.oldGpu = ReadGpuClass(t.h);
    t.oldIo = ReadIoHint(t.h);
    SetPriorityClass(t.h, IDLE_PRIORITY_CLASS);
    WriteGpuClass(t.h, 0);
    WriteIoHint(t.h, 0);
    SetEco(t.h, true);
    t.lowered = true;
    MarkLowered(t.pid, true);
    if (t.wnd) {
        SetPropW(t.wnd, kPropLowered, (HANDLE)1);
        t.lowWnd = t.wnd;
    }
}

// 解除限制：有設定值就還原成設定值，否則還原成限制前的值
static void RestoreT(Target& t) {
    DWORD cfg = PrioClassFromLevel(g_cfgCpuPrio);
    DWORD back = cfg ? cfg : t.oldPrio;
    if (back) SetPriorityClass(t.h, back);
    int gp = g_cfgGpuPrio;
    WriteGpuClass(t.h, gp ? gp - 1 : t.oldGpu);
    int io = g_cfgIoPrio;
    WriteIoHint(t.h, io ? io - 1 : t.oldIo);
    SetEco(t.h, false);
    t.lowered = false;
    t.oldPrio = 0;
    t.oldGpu = -1;
    t.oldIo = -1;
    MarkLowered(t.pid, false);
    if (t.lowWnd && IsWindow(t.lowWnd)) RemovePropW(t.lowWnd, kPropLowered);
    t.lowWnd = NULL;
}

// 限制中若優先權被其他工具 (例如 Process Lasso) 改回去，再降低一次
static void EnforceLow(Target& t) {
    if (GetPriorityClass(t.h) != IDLE_PRIORITY_CLASS) SetPriorityClass(t.h, IDLE_PRIORITY_CLASS);
}

static HICON CreateBlueIcon(HICON src);

struct StaleIconCtx { std::vector<DWORD> pids; };

static BOOL CALLBACK RecoverIconEnum(HWND w, LPARAM lp);

static HICON QueryWndIcon(HWND w, WPARAM type) {
    DWORD_PTR res = 0;
    if (!SendMessageTimeoutW(w, WM_GETICON, type, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 300, &res)) return NULL;
    return (HICON)res;
}

// 本工具被強制結束時 (例如 build.bat 重新建置)，記憶體裡的原本圖示會遺失，遊戲視窗會一直留著藍色圖示。
// 所以換成藍色圖示之前，先把「原本的圖示」記在遊戲視窗的視窗屬性上；本工具下次啟動時 (RecoverStaleIcons) 用它換回去
static const wchar_t* const kPropIconBlue = L"ClientManager.IconBlue";
static const wchar_t* const kPropIconBig = L"ClientManager.OrigBig";
static const wchar_t* const kPropIconSmall = L"ClientManager.OrigSmall";

static void ClearIconProps(HWND w) {
    RemovePropW(w, kPropIconBlue);
    RemovePropW(w, kPropIconBig);
    RemovePropW(w, kPropIconSmall);
}

static bool SetWndIcon(HWND w, WPARAM type, HICON ic) {
    DWORD_PTR res = 0;
    return SendMessageTimeoutW(w, WM_SETICON, type, (LPARAM)ic, SMTO_ABORTIFHUNG | SMTO_BLOCK, 300, &res) != 0;
}

// 還原用：遊戲剛解除暫停時可能還沒開始處理訊息 (被系統判定沒有回應)，所以不用 SMTO_ABORTIFHUNG，等久一點並重試
static bool SetWndIconRetry(HWND w, WPARAM type, HICON ic) {
    for (int i = 0; i < 3; ++i) {
        DWORD_PTR res = 0;
        if (SendMessageTimeoutW(w, WM_SETICON, type, (LPARAM)ic, SMTO_BLOCK, 1500, &res)) return true;
        Sleep(200);
    }
    return false;
}

static BOOL CALLBACK RecoverIconEnum(HWND w, LPARAM lp) {
    StaleIconCtx* c = (StaleIconCtx*)lp;
    if (!GetPropW(w, kPropIconBlue)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (std::find(c->pids.begin(), c->pids.end(), pid) == c->pids.end()) return TRUE;
    if (SetWndIconRetry(w, ICON_BIG, (HICON)GetPropW(w, kPropIconBig)) &&
        SetWndIconRetry(w, ICON_SMALL, (HICON)GetPropW(w, kPropIconSmall))) {
        ClearIconProps(w);   // 換不回去就留著記錄，下次再試
    }
    return TRUE;
}

// 上次若被強制結束，遊戲視窗可能還留著藍色圖示：用視窗屬性裡記錄的原本圖示換回去
static void RecoverStaleIcons() {
    StaleIconCtx c;
    c.pids = GetClientPids();
    if (c.pids.empty()) return;
    EnumWindows(RecoverIconEnum, (LPARAM)&c);
}

static void FreeIcons(Target& t) {
    if (t.blueBig && t.blueBigOwned) DestroyIcon(t.blueBig);
    if (t.blueSmall && t.blueSmallOwned) DestroyIcon(t.blueSmall);
    t.blueBig = t.blueSmall = NULL;
    t.blueBigOwned = t.blueSmallOwned = false;
    t.origBig = t.origSmall = NULL;
    t.restBig = t.restSmall = NULL;
    t.iconBlue = false;
    t.iconWnd = NULL;
}

// 用「當初換成藍色的那個視窗」把圖示換回去 (遊戲主視窗的判斷可能隨最小化等狀態改變，所以不能用 t.wnd)
static bool RestoreClientIcon(Target& t) {
    if (!t.iconBlue) return true;
    HWND w = t.iconWnd;
    if (!w || !IsWindow(w)) {
        t.iconBlue = false;
        return true;
    }
    bool ok1 = SetWndIcon(w, ICON_BIG, t.restBig);
    bool ok2 = SetWndIcon(w, ICON_SMALL, t.restSmall);
    if (ok1 && ok2) ClearIconProps(w);
    if (ok1 && ok2) t.iconBlue = false;
    return ok1 && ok2;   // 失敗時保持藍色狀態，下個週期重試
}

// 限制生效時，把遊戲視窗 (工作列 / 標題列) 的圖示換成自己圖示的藍色版；結束後換回原本的圖示
static void SetClientIconBlue(Target& t, bool blue) {
    if (!blue) {
        RestoreClientIcon(t);
        return;
    }
    if (!t.wnd || !IsWindow(t.wnd)) return;
    if (t.iconWnd != t.wnd) {
        RestoreClientIcon(t);   // 主視窗換了：先把舊視窗換回去
        FreeIcons(t);
        t.iconWnd = t.wnd;
    }
    if (t.iconBlue) return;
    if (!t.blueBig) {
        if (GetPropW(t.wnd, kPropIconBlue)) {   // 上次沒換回去：目前的圖示是藍色的，原本的圖示以記錄為準
            t.origBig = (HICON)GetPropW(t.wnd, kPropIconBig);
            t.origSmall = (HICON)GetPropW(t.wnd, kPropIconSmall);
        } else {
            t.origBig = QueryWndIcon(t.wnd, ICON_BIG);
            t.origSmall = QueryWndIcon(t.wnd, ICON_SMALL);
        }
        HICON baseBig = t.origBig ? t.origBig : (HICON)GetClassLongPtrW(t.wnd, GCLP_HICON);
        HICON baseSmall = t.origSmall ? t.origSmall : (HICON)GetClassLongPtrW(t.wnd, GCLP_HICONSM);
        if (!baseBig) baseBig = baseSmall;
        if (!baseSmall) baseSmall = baseBig;
        t.restBig = baseBig;
        t.restSmall = baseSmall;
        HICON bb = baseBig ? CreateBlueIcon(baseBig) : NULL;
        if (bb && bb != baseBig) {
            t.blueBig = bb;
            t.blueBigOwned = true;
        } else {
            t.blueBig = g_iconBlue;   // 無法調色時改用本工具的藍色圖示
            t.blueBigOwned = false;
        }
        HICON bs = baseSmall ? CreateBlueIcon(baseSmall) : NULL;
        if (bs && bs != baseSmall) {
            t.blueSmall = bs;
            t.blueSmallOwned = true;
        } else {
            t.blueSmall = g_iconBlue;
            t.blueSmallOwned = false;
        }
    }
    if (!t.blueBig) return;
    SetPropW(t.wnd, kPropIconBig, (HANDLE)t.restBig);       // 先記下原本的圖示，再換成藍色
    SetPropW(t.wnd, kPropIconSmall, (HANDLE)t.restSmall);
    SetPropW(t.wnd, kPropIconBlue, (HANDLE)1);
    SetWndIcon(t.wnd, ICON_BIG, t.blueBig);
    SetWndIcon(t.wnd, ICON_SMALL, t.blueSmall ? t.blueSmall : t.blueBig);
    t.iconBlue = true;
}

static void RefreshTargets(std::vector<Target>& ts) {
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < ts.size();) {
        if (std::find(pids.begin(), pids.end(), ts[i].pid) == pids.end()) {
            FreeIcons(ts[i]);
            MarkLowered(ts[i].pid, false);
            CloseHandle(ts[i].h);
            ts.erase(ts.begin() + i);
        } else {
            ++i;
        }
    }
    for (size_t k = 0; k < pids.size(); ++k) {
        DWORD pid = pids[k];
        bool have = false;
        for (size_t i = 0; i < ts.size(); ++i) {
            if (ts[i].pid == pid) {
                ts[i].wnd = FindMainWindow(pid);
                have = true;
                break;
            }
        }
        if (have) continue;
        HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME | PROCESS_SET_INFORMATION | PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) h = OpenProcess(PROCESS_SUSPEND_RESUME | PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) h = OpenProcess(PROCESS_SUSPEND_RESUME | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) continue;
        Target t;
        ZeroMemory(&t, sizeof(t));
        t.oldGpu = -1;
        t.oldIo = -1;
        t.pid = pid;
        t.h = h;
        t.wnd = FindMainWindow(pid);
        ts.push_back(t);
    }
}

static void BeginPeriod() {
    if (!g_hiRes && !g_periodOn) {
        timeBeginPeriod(1);
        g_periodOn = true;
    }
}

static void EndPeriod() {
    if (g_periodOn) {
        timeEndPeriod(1);
        g_periodOn = false;
    }
}

static void ReleaseTargets(std::vector<Target>& ts) {
    for (size_t i = 0; i < ts.size(); ++i) {
        ResumeT(ts[i]);
        RestoreClientIcon(ts[i]);
        FreeIcons(ts[i]);
        if (ts[i].lowered) {
            RestoreT(ts[i]);
            if (g_hWnd) PostMessageW(g_hWnd, WM_UI_REAPPLY, (WPARAM)ts[i].pid, 0);
        }
        CloseHandle(ts[i].h);
    }
    ts.clear();
}

static void EngineThread() {
    std::vector<Target> ts;
    ULONGLONG lastRefresh = 0;
    int lastUi = -1;
    while (g_run) {
        if (g_limitPause > 0) {
            // 調整視窗期間：先解除所有暫停，等調整完成後再恢復限制
            for (size_t i = 0; i < ts.size(); ++i) ResumeT(ts[i]);
            if (g_pauseAck) SetEvent(g_pauseAck);
            WaitForSingleObject(g_wake, 50);
            continue;
        }
        int mode = g_cpuEnabled ? (int)g_mode : 0;   // 總開關關閉時視同停用
        if (mode == 0) {
            // 停用：釋放所有行程狀態後完全休眠 (不輪詢、不佔 CPU)，直到設定改變或結束時被喚醒
            ReleaseTargets(ts);
            lastRefresh = 0;
            g_limitActive = false;
            EndPeriod();
            if (lastUi != 0) {
                lastUi = 0;
                if (g_hWnd) PostMessageW(g_hWnd, WM_UI_THROTTLE, 0, 0);
            }
            WaitForSingleObject(g_wake, INFINITE);
            continue;
        }
        ULONGLONG now = GetTickCount64();
        bool force = g_forceRefresh.exchange(false);   // 偵測到新的 Client 行程時立刻重新掃描
        if (force || lastRefresh == 0 || now - lastRefresh >= 3000) {
            RefreshTargets(ts);
            lastRefresh = now;
        }
        for (size_t i = 0; i < ts.size(); ++i) {
            if (!ts[i].wnd || !IsWindow(ts[i].wnd)) ts[i].wnd = FindMainWindow(ts[i].pid);   // 視窗晚一點才出現也能立刻接手
        }
        bool eco = g_eco;
        DWORD fgPid = 0;
        HWND fg = GetForegroundWindow();
        if (fg) GetWindowThreadProcessId(fg, &fgPid);

        std::vector<size_t> act;
        for (size_t i = 0; i < ts.size(); ++i) {
            Target& t = ts[i];
            bool want = false;
            // 還沒有視窗 (啟動/更新中) 的行程一律不限制，避免卡住啟動流程
            if (t.wnd && IsWindow(t.wnd)) {
                bool mini = IsIconic(t.wnd) != 0;
                if (mode == 1) want = true;
                else if (mode == 2) want = mini;
                else if (mode == 3) want = mini || (fgPid != t.pid);
            }
            if (!want) ResumeT(t);
            if (want != t.iconBlue) SetClientIconBlue(t, want);   // 此時行程未被暫停，可安全送出視窗訊息
            bool wantLow = want && eco;
            if (wantLow != t.lowered) {
                if (wantLow) {
                    LowerT(t);
                } else {
                    RestoreT(t);
                    if (g_hWnd) PostMessageW(g_hWnd, WM_UI_REAPPLY, (WPARAM)t.pid, 0);   // 解除限制後再套用一次設定值
                }
            } else if (wantLow) {
                EnforceLow(t);
            }
            if (want) act.push_back(i);
        }

        int ui = act.empty() ? 0 : 1;
        if (ui != lastUi) {
            lastUi = ui;
            if (g_hWnd) PostMessageW(g_hWnd, WM_UI_THROTTLE, (WPARAM)ui, 0);
        }
        if (act.empty()) {
            // 沒有需要限制的行程：前景 / 最小化變化由 WinEvent 即時喚醒，這裡只需低頻檢查新行程
            g_limitActive = false;
            EndPeriod();
            WaitForSingleObject(g_wake, 1000);
            continue;
        }

        g_limitActive = true;
        BeginPeriod();
        double suspendMs = 0, cycleMs = 0;
        CalcSlices(g_ratio, &suspendMs, &cycleMs);
        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        for (size_t i = 0; i < act.size(); ++i) SuspendT(ts[act[i]]);
        WaitMs(suspendMs);
        for (size_t i = 0; i < act.size(); ++i) ResumeT(ts[act[i]]);
        QueryPerformanceCounter(&t1);
        double elapsed = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / g_qpcFreq;
        double rest = cycleMs - elapsed;
        if (rest < 1.0) rest = 1.0;
        WaitMs(rest);
    }
    EndPeriod();
    ReleaseTargets(ts);
}

static BOOL CALLBACK RecoverPriorityEnum(HWND w, LPARAM lp) {
    StaleIconCtx* c = (StaleIconCtx*)lp;
    if (!GetPropW(w, kPropLowered)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (std::find(c->pids.begin(), c->pids.end(), pid) == c->pids.end()) return TRUE;
    HANDLE h = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return TRUE;
    Target t;
    ZeroMemory(&t, sizeof(t));
    t.pid = pid;
    t.h = h;
    t.lowWnd = w;
    t.oldPrio = NORMAL_PRIORITY_CLASS;   // 沒有設定值時還原成「一般」
    t.oldGpu = 2;                        // GPU 一般
    t.oldIo = 2;                         // I/O 一般
    RestoreT(t);                         // 有設定值就用設定值；同時關閉節能模式
    CloseHandle(h);
    return TRUE;
}

// 上次若在限制中被強制結束，遊戲會停在低優先權與節能模式：還原。要先讀過設定
static void RecoverStalePriority() {
    StaleIconCtx c;
    c.pids = GetClientPids();
    if (c.pids.empty()) return;
    EnablePrivilege(L"SeIncreaseBasePriorityPrivilege");   // 設定值是即時優先權 / 高 I/O 優先權時需要
    EnumWindows(RecoverPriorityEnum, (LPARAM)&c);
}

// 保險：解除所有 Client.exe 的暫停 (多呼叫幾次以清掉殘留的暫停計數)
static void ResumeAllClients() {
    if (!g_NtResume) return;
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < pids.size(); ++i) {
        HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pids[i]);
        if (h) {
            for (int k = 0; k < 3; ++k) g_NtResume(h);
            CloseHandle(h);
        }
    }
}

static void GuardStop();   // 守護行程 (guard.inl)

static void ShutdownEngine() {
    if (g_run.exchange(false)) {
        WakeEngine();
        if (g_engine.joinable()) g_engine.join();
    }
    ResumeAllClients();
    GuardStop();   // 暫停已解除，守護行程可以離開了
}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS*) {
    ResumeAllClients();
    return EXCEPTION_CONTINUE_SEARCH;
}

// 鎖定位置：使用者開始拖曳 / 移動被鎖定的視窗時，立刻取消移動；結束後若位置有變就移回原位
static void OnMoveSize(bool start, HWND h) {
    if (!g_locked) return;
    std::map<HWND, POINT>::iterator it = g_lockPos.find(h);
    if (it == g_lockPos.end()) return;
    if (start) {
        // 只在使用者按著滑鼠左鍵拖曳時才取消 (遊戲自己改視窗時不去送按鍵給遊戲)；
        // 先把目前位置當成鎖定位置，這樣遊戲自己移動過視窗之後，取消拖曳時不會被拉回舊位置
        if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) {
            UpdateLockPos(h);
            PostMessageW(h, WM_KEYDOWN, VK_ESCAPE, 0x00010001);   // 等同在移動 / 縮放中按 Esc：取消
        }
    } else {
        RECT r;
        GetWindowRect(h, &r);
        if (HasCaption(h) && (r.left != it->second.x || r.top != it->second.y))
            SetWindowPos(h, NULL, it->second.x, it->second.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

