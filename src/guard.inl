// ClientManager 模組：守護行程 (本工具異常結束時解除遊戲暫停)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。

// ---------------------------------------------------------------------------
// CPU 限制啟用期間，另開一個本程式 (參數 /guard 主行程ID 序號)：沒有視窗，只是等待。
//   * 主程式正常停用限制或結束：先發出「停止」事件，守護行程直接離開
//   * 主程式沒發事件就消失 (被強制結束 / 當掉)：做和 /resume 一樣的事，然後離開
static HANDLE g_guardProc = NULL;      // 主程式這邊：守護行程
static HANDLE g_guardStop = NULL;      // 主程式這邊：停止事件
static unsigned g_guardSeq = 0;        // 事件名稱的序號：舊的守護行程還沒走完時不會拿到同一個事件
static ULONGLONG g_guardNext = 0;      // 下次可以嘗試啟動的時間 (啟動失敗或被關掉時不會連續重開)

static std::wstring GuardEventName(DWORD pid, unsigned seq) {
    wchar_t b[96];
    wsprintfW(b, L"Local\\MabinogiClientManager_Guard_%lu_%u", pid, seq);
    return b;
}

static bool GuardParseArgs(const wchar_t* cmd, DWORD* pid, unsigned* seq) {
    const wchar_t* p = wcsstr(cmd, L" /guard ");
    if (!p) return false;
    wchar_t* end = NULL;
    *pid = (DWORD)wcstoul(p + 8, &end, 10);
    if (!*pid || !end || *end != L' ') return false;
    *seq = (unsigned)wcstoul(end + 1, NULL, 10);
    return *seq != 0;
}

// 守護行程本體
static void GuardRun(DWORD pid, unsigned seq) {
    HANDLE stop = OpenEventW(SYNCHRONIZE, FALSE, GuardEventName(pid, seq).c_str());
    HANDLE parent = OpenProcess(SYNCHRONIZE, FALSE, pid);
    bool normal = false;
    if (stop && parent) {
        HANDLE hs[2] = { stop, parent };   // 兩個同時成立時，以停止事件為準
        normal = WaitForMultipleObjects(2, hs, FALSE, INFINITE) == WAIT_OBJECT_0;
    }
    if (stop) CloseHandle(stop);
    if (parent) CloseHandle(parent);
    if (normal) return;
    ResumeAllClients();
    RecoverStaleIcons();
    LoadSettings();   // 要知道設定的優先權
    RecoverStalePriority();
}

static void GuardStop() {
    if (g_guardStop) {
        SetEvent(g_guardStop);
        CloseHandle(g_guardStop);
        g_guardStop = NULL;
    }
    if (g_guardProc) {
        CloseHandle(g_guardProc);
        g_guardProc = NULL;
    }
}

// 依目前設定啟動 / 停止守護行程；啟動時與每次同步 (TIMER_SYNC) 呼叫
static void GuardSync() {
    if (!g_cpuEnabled || !g_run) {
        GuardStop();
        g_guardNext = 0;   // 重新啟用時立刻啟動
        return;
    }
    if (g_guardProc && WaitForSingleObject(g_guardProc, 0) == WAIT_TIMEOUT) return;   // 還在執行
    GuardStop();
    ULONGLONG now = GetTickCount64();
    if (now < g_guardNext) return;
    g_guardNext = now + 5000;

    wchar_t exe[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH * 2);
    if (!n || n >= MAX_PATH * 2) return;
    ++g_guardSeq;
    g_guardStop = CreateEventW(NULL, TRUE, FALSE, GuardEventName(GetCurrentProcessId(), g_guardSeq).c_str());
    if (!g_guardStop) return;
    wchar_t tail[64];
    wsprintfW(tail, L"\" /guard %lu %u", GetCurrentProcessId(), g_guardSeq);
    std::wstring cmd = std::wstring(L"\"") + exe + tail;
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_FORCEOFFFEEDBACK;   // 滑鼠游標不要顯示「啟動中」
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessW(exe, &cmd[0], NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        GuardStop();
        return;
    }
    CloseHandle(pi.hThread);
    g_guardProc = pi.hProcess;
}
