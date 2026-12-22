// ClientManager 模組：行程 / 視窗查詢、權限、啟動遊戲、Client.exe 資訊
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  行程 / 視窗查詢
// ---------------------------------------------------------------------------
static std::vector<DWORD> GetClientPids() {
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return pids;
    PROCESSENTRY32W e;
    e.dwSize = sizeof(e);
    if (Process32FirstW(snap, &e)) {
        do {
            if (_wcsicmp(e.szExeFile, L"client.exe") == 0) pids.push_back(e.th32ProcessID);
        } while (Process32NextW(snap, &e));
    }
    CloseHandle(snap);
    return pids;
}

struct EnumCtx { DWORD pid; HWND best; long long bestArea; bool bestIsMabi; };

static BOOL CALLBACK EnumProc(HWND h, LPARAM lp) {
    EnumCtx* c = (EnumCtx*)lp;
    DWORD p = 0;
    GetWindowThreadProcessId(h, &p);
    if (p != c->pid) return TRUE;
    if (!IsWindowVisible(h)) return TRUE;
    if (GetWindow(h, GW_OWNER) != NULL) return TRUE;
    wchar_t cls[64];
    cls[0] = 0;
    GetClassNameW(h, cls, 64);
    RECT r;
    GetWindowRect(h, &r);
    long long area = (long long)(r.right - r.left) * (long long)(r.bottom - r.top);
    bool mabi = (_wcsicmp(cls, L"Mabinogi") == 0);
    if (c->best == NULL || (mabi && !c->bestIsMabi) || (mabi == c->bestIsMabi && area > c->bestArea)) {
        c->best = h;
        c->bestArea = area;
        c->bestIsMabi = mabi;
    }
    return TRUE;
}

// 取得某個 Client.exe 的主視窗 (優先 class "Mabinogi"，否則取面積最大的頂層可見視窗)
static HWND FindMainWindow(DWORD pid) {
    EnumCtx c;
    c.pid = pid;
    c.best = NULL;
    c.bestArea = -1;
    c.bestIsMabi = false;
    EnumWindows(EnumProc, (LPARAM)&c);
    return c.best;
}

static std::vector<HWND> GetGameWindows() {
    std::vector<HWND> v;
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < pids.size(); ++i) {
        HWND h = FindMainWindow(pids[i]);
        if (h) v.push_back(h);
    }
    return v;
}

// ---------------------------------------------------------------------------
//  權限 / 啟動遊戲
// ---------------------------------------------------------------------------
static bool IsTokenElevated(HANDLE tok) {
    TOKEN_ELEVATION te;
    DWORD ret = 0;
    if (GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &ret)) return te.TokenIsElevated != 0;
    return false;
}

static bool IsSelfElevated() {
    HANDLE t = NULL;
    bool r = false;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
        r = IsTokenElevated(t);
        CloseHandle(t);
    }
    return r;
}

static bool IsProcessElevated(HANDLE hProc) {
    HANDLE t = NULL;
    bool r = false;
    if (OpenProcessToken(hProc, TOKEN_QUERY, &t)) {
        r = IsTokenElevated(t);
        CloseHandle(t);
    }
    return r;
}

static bool EnablePrivilege(const wchar_t* name) {
    HANDLE tok = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) return false;
    TOKEN_PRIVILEGES tp;
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    bool ok = false;
    if (LookupPrivilegeValueW(NULL, name, &tp.Privileges[0].Luid)) {
        AdjustTokenPrivileges(tok, FALSE, &tp, sizeof(tp), NULL, NULL);
        ok = (GetLastError() == ERROR_SUCCESS);
    }
    CloseHandle(tok);
    return ok;
}

// 以桌面 shell (explorer) 的一般權限啟動，避免遊戲被迫繼承本工具的管理員權限
static bool LaunchDeElevated(const std::wstring& path, const std::wstring& cmd, const std::wstring& dir) {
    HWND shell = GetShellWindow();
    if (!shell) return false;
    DWORD spid = 0;
    GetWindowThreadProcessId(shell, &spid);
    if (!spid) return false;
    EnablePrivilege(L"SeImpersonatePrivilege");
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, spid);
    if (!hp) return false;
    HANDLE ht = NULL;
    HANDLE hprim = NULL;
    bool ok = false;
    if (OpenProcessToken(hp, TOKEN_DUPLICATE, &ht)) {
        if (DuplicateTokenEx(ht, TOKEN_ASSIGN_PRIMARY | TOKEN_DUPLICATE | TOKEN_QUERY | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID,
                             NULL, SecurityImpersonation, TokenPrimary, &hprim)) {
            STARTUPINFOW si;
            ZeroMemory(&si, sizeof(si));
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi;
            ZeroMemory(&pi, sizeof(pi));
            std::vector<wchar_t> buf(cmd.begin(), cmd.end());
            buf.push_back(0);
            if (CreateProcessWithTokenW(hprim, 0, path.c_str(), buf.data(), 0, NULL, dir.c_str(), &si, &pi)) {
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                ok = true;
            }
            CloseHandle(hprim);
        }
        CloseHandle(ht);
    }
    CloseHandle(hp);
    return ok;
}

static bool LaunchProcess(const std::wstring& path, const std::wstring& args, const std::wstring& dir, bool deElevate, DWORD* err) {
    std::wstring cmd = L"\"" + path + L"\"";
    if (!args.empty()) cmd += L" " + args;
    if (deElevate && IsSelfElevated()) {
        if (LaunchDeElevated(path, cmd, dir)) return true;   // 失敗 (例如啟動器需要管理員) 則退回一般啟動
    }
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (CreateProcessW(path.c_str(), buf.data(), NULL, NULL, FALSE, 0, NULL, dir.empty() ? NULL : dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return true;
    }
    if (err) *err = GetLastError();
    return false;
}

// 開啟網址：本工具是管理員權限，直接開瀏覽器會讓瀏覽器也以管理員身分執行，
// 所以優先以一般權限由 explorer 開啟 (交給使用者的預設瀏覽器)，失敗時才退回一般的 ShellExecute
static void OpenUrl(const wchar_t* url) {
    wchar_t win[MAX_PATH];
    UINT n = GetWindowsDirectoryW(win, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        std::wstring dir = win;
        DWORD err = 0;
        if (LaunchProcess(dir + L"\\explorer.exe", L"\"" + std::wstring(url) + L"\"", dir, true, &err)) return;
    }
    ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
//  Client.exe 資訊 (路徑 / 原始參數 / 是否管理員)
// ---------------------------------------------------------------------------
struct ClientInfo { std::wstring path; std::wstring args; bool elevated; bool found; };

static std::wstring ArgsFromCmdline(const std::wstring& cmd) {
    size_t i = 0;
    while (i < cmd.size() && cmd[i] == L' ') ++i;
    if (i >= cmd.size()) return L"";
    if (cmd[i] == L'"') {
        size_t j = cmd.find(L'"', i + 1);
        if (j == std::wstring::npos) return L"";
        i = j + 1;
    } else {
        size_t j = cmd.find(L' ', i);
        if (j == std::wstring::npos) return L"";
        i = j;
    }
    while (i < cmd.size() && cmd[i] == L' ') ++i;
    return cmd.substr(i);
}

static ClientInfo QueryClientInfo() {
    ClientInfo ci;
    ci.elevated = false;
    ci.found = false;
    std::vector<DWORD> pids = GetClientPids();
    if (pids.empty()) return ci;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[0]);
    if (!h) return ci;
    wchar_t buf[1024];
    DWORD len = 1024;
    if (QueryFullProcessImageNameW(h, 0, buf, &len)) {
        ci.path.assign(buf, len);
        ci.found = true;
    }
    ci.elevated = IsProcessElevated(h);
    if (g_NtQuery) {
        std::vector<BYTE> mem(2048);
        for (int i = 0; i < 3; ++i) {
            ULONG ret = 0;
            NtStatus st = g_NtQuery(h, 60 /* ProcessCommandLineInformation */, mem.data(), (ULONG)mem.size(), &ret);
            if (st >= 0) {
                UnicodeStr* us = (UnicodeStr*)mem.data();
                if (us->Buffer && us->Length) {
                    std::wstring cmd(us->Buffer, us->Length / sizeof(wchar_t));
                    ci.args = StripLoginArgs(ArgsFromCmdline(cmd));
                }
                break;
            }
            if (ret > mem.size()) mem.resize(ret);
            else mem.resize(mem.size() * 2);
        }
    }
    CloseHandle(h);
    return ci;
}

// 遊戲沒在執行時使用的路徑：最後一次記住的路徑 → C:\Nexon\Mabinogi\Client.exe
static std::wstring GetValidGamePath() {
    std::wstring cached = GetCachedPath();
    if (!cached.empty() && FileExists(cached)) return cached;
    const std::wstring fallback = L"C:\\Nexon\\Mabinogi\\Client.exe";
    if (FileExists(fallback)) return fallback;
    return L"";
}

// 偵測到新的 Client.exe 行程就記住它的路徑與啟動參數 (行程換了才重新查詢)
static void RememberClientInfo(const std::vector<DWORD>& pids) {
    if (pids.empty()) return;
    if (pids[0] == g_cachedPid) return;
    ClientInfo ci = QueryClientInfo();
    if (ci.found) {
        g_cachedPid = pids[0];
        UpdateClientCache(ci.path, ci.args);
    }
}

static void TerminateAllClients(DWORD waitMs) {
    std::vector<DWORD> pids = GetClientPids();
    std::vector<HANDLE> hs;
    for (size_t i = 0; i < pids.size(); ++i) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pids[i]);
        if (h) {
            TerminateProcess(h, 0);
            hs.push_back(h);
        }
    }
    if (waitMs && !hs.empty()) {
        DWORD n = (DWORD)std::min<size_t>(hs.size(), (size_t)MAXIMUM_WAIT_OBJECTS);
        WaitForMultipleObjects(n, hs.data(), TRUE, waitMs);
    }
    for (size_t i = 0; i < hs.size(); ++i) CloseHandle(hs[i]);
}

static void RestartWorker(bool viaLauncher) {
    ClientInfo ci = QueryClientInfo();
    std::wstring clientPath;
    std::wstring args;
    if (ci.found && FileExists(ci.path)) {
        clientPath = ci.path;
        args = ci.args;
        UpdateClientCache(clientPath, args);
    } else {
        clientPath = GetValidGamePath();   // 最後一次記住的路徑 → C:\Nexon\Mabinogi\Client.exe
        args = GetCachedArgs();            // 最後一次記住的啟動參數
    }
    if (clientPath.empty() || !FileExists(clientPath)) {
        Notify(T(S_NO_GAME_PATH));
        return;
    }
    std::wstring dir = DirOf(clientPath);
    std::wstring target = clientPath;
    if (viaLauncher) {
        target = dir + L"\\Mabinogi.exe";
        if (!FileExists(target)) target = dir + L"\\mabinogi.exe";
        if (!FileExists(target)) {
            Notify(T(S_NO_LAUNCHER));
            return;
        }
        args.clear();
    }
    bool deElevate = ci.found ? !ci.elevated : false;   // 遊戲執行中時維持原本的權限等級
    g_fastUntil = GetTickCount64() + 30000;   // 重啟後 30 秒內密集偵測，新視窗一出現就立刻套用設定
    TerminateAllClients(5000);
    Sleep(300);
    DWORD err = 0;
    if (!LaunchProcess(target, args, dir, deElevate, &err)) {
        wchar_t b[96];
        wsprintfW(b, T(S_RESTART_FAIL), (unsigned long)err);
        Notify(b);
    }
}

static void StartRestart(bool viaLauncher) {
    if (g_restarting.exchange(true)) return;
    std::thread([viaLauncher]() {
        RestartWorker(viaLauncher);
        g_restarting = false;
    }).detach();
}

