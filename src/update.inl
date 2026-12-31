// ClientManager 模組：自動更新：檢查、下載、確認視窗、替換與回復
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  流程：背景執行緒下載 update.txt 並驗證簽章 → 使用者按「立即更新」→ 下載 zip、比對雜湊後解出檔案
//  → 本程式正常結束 (還原遊戲) → 執行中的 exe 改名為 .old、寫入新版 → 啟動「新版 /updated 事件名稱」
//  → 新版啟動完成後觸發事件；逾時或提早結束就換回舊版並啟動「舊版 /updatefailed」。
//  注意：/updated 的回報方式是新舊版本之間的約定，之後的版本不可改掉。
// ---------------------------------------------------------------------------
static const wchar_t* const kUpdBase = L"https://github.com/WhiteCat0214/ClientManager/releases/";
static const UINT kUpdFirstMs = 1000;        // 啟動後立即檢查 (留 1 秒讓通知區域圖示就位)
static const UINT kUpdRetryMs[3] = { 30 * 1000, 2 * 60 * 1000, 5 * 60 * 1000 };   // 自動檢查連不上網路時 (例如剛開機) 的重試間隔
static const UINT kUpdEveryMs = 6 * 60 * 60 * 1000;
static const DWORD kUpdReadyMs = 30 * 1000;   // 等新版回報啟動完成的時間
static const int kUpdCountSec = 10;           // 下載完成後，自動重新啟動前的倒數秒數

enum { UPD_OK, UPD_E_NET, UPD_E_BAD, UPD_E_WRITE, UPD_E_NOKEY };
struct UpdResult {
    int status;
    int gen;
    UpdManifest man;
    std::string data[kUpdFiles];
};

// 以下只在 UI 執行緒讀寫
static bool g_updChecking = false;
static bool g_updManual = false;      // 這次檢查是否要顯示結果 (按了「立即檢查」)
static bool g_updAvail = false;
static UpdManifest g_updMan;
static std::wstring g_updToasted;     // 已經提示過的版本
static std::string g_updData[kUpdFiles];
static HWND g_updDlg = NULL;
static int g_updGen = 0;              // 下載的序號：關掉確認視窗後，舊的下載結果直接丟棄
static bool g_updBusyDl = false;
static ULONGLONG g_updDeadline = 0;   // 非 0 = 已下載驗證完成，倒數到這個時間 (GetTickCount64) 就重新啟動
static int g_updShownSec = 0;         // 畫面上目前顯示的剩餘秒數
static int g_updRetry = 0;            // 已重試次數
static bool g_updApply = false;       // 主迴圈結束後要替換檔案

static bool UpdPublicKey(unsigned char pub[64]) { return UpdHexDecode(UPDATE_PUBLIC_KEY, pub, 64); }

static std::wstring UpdExePath() {
    wchar_t p[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    return std::wstring(p, n);
}

static std::wstring UpdIniText(const wchar_t* key) {
    wchar_t b[512];
    GetPrivateProfileStringW(L"Settings", key, L"", b, 512, g_iniPath.c_str());
    return b;
}

// 目前版本
static void UpdCurrentVersion(int v[3]) {
    v[0] = APP_VERSION_MAJOR;
    v[1] = APP_VERSION_MINOR;
    v[2] = APP_VERSION_PATCH;
}

// manifest = true：更新清單；否則是指定版本的 zip
static std::wstring UpdUrl(bool manifest, const std::wstring& ver, const std::wstring& name) {
    if (manifest) return std::wstring(kUpdBase) + L"latest/download/" + name;
    return std::wstring(kUpdBase) + L"download/v" + ver + L"/" + name;
}

// 只接受 https；WinHTTP 預設不允許從 https 轉到 http
static bool UpdHttpGet(const std::wstring& url, size_t maxLen, std::string& out) {
    out.clear();
    URL_COMPONENTS u;
    ZeroMemory(&u, sizeof(u));
    u.dwStructSize = sizeof(u);
    wchar_t host[256], path[2048], extra[1024];
    u.lpszHostName = host;
    u.dwHostNameLength = 256;
    u.lpszUrlPath = path;
    u.dwUrlPathLength = 2048;
    u.lpszExtraInfo = extra;
    u.dwExtraInfoLength = 1024;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS) return false;
    HINTERNET s = WinHttpOpen(L"ClientManager/" APP_VERSION_WSTR, 4 /* WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY */, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"ClientManager/" APP_VERSION_WSTR, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 10000, 10000, 15000, 15000);
    HINTERNET c = WinHttpConnect(s, host, u.nPort, 0);
    std::wstring obj = std::wstring(path) + extra;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", obj.c_str(), NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    bool ok = false;
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, len = sizeof(code);
        if (WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX) && code == 200) {
            ULONGLONG deadline = GetTickCount64() + 120000;
            std::vector<char> buf(65536);
            for (;;) {
                DWORD got = 0;
                if (!WinHttpReadData(r, buf.data(), (DWORD)buf.size(), &got)) break;
                if (!got) {
                    ok = true;
                    break;
                }
                if (out.size() + got > maxLen || GetTickCount64() > deadline) break;
                out.append(buf.data(), got);
            }
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

static bool UpdWriteFile(const std::wstring& path, const std::string& data) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(f, data.data(), (DWORD)data.size(), &w, NULL) && w == data.size() && FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

static bool UpdReadFile(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    char buf[65536];
    DWORD got = 0;
    BOOL ok = TRUE;
    while ((ok = ReadFile(f, buf, sizeof(buf), &got, NULL)) != FALSE && got && out.size() <= kUpdMaxFile) out.append(buf, got);
    CloseHandle(f);
    return ok != FALSE;
}

static bool UpdFileMatches(const std::wstring& path, const unsigned char sha[32]) {
    std::string d;
    unsigned char h[32];
    return UpdReadFile(path, d) && UpdSha256(d.data(), d.size(), h) && memcmp(h, sha, 32) == 0;
}

// 先寫到暫存檔再換上去：寫入失敗時原檔不受影響
static bool UpdReplaceFile(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".new";
    if (UpdWriteFile(tmp, data) && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

// ---- 清除更新產生的檔案 ----
// 剛結束的程序可能還短暫占用檔案，刪不掉就稍後再試
static void UpdDeleteRetry(const std::wstring& path) {
    for (int i = 0; i < 20; ++i) {
        if (DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND) return;
        Sleep(500);
    }
}

// 啟動時呼叫 (單一實例確認之後)。由更新啟動時，要等舊程序寫完檔案並結束才能清除
static void UpdCleanupStart(const wchar_t* cmdline) {
    HANDLE prev = NULL;
    const wchar_t* p = wcsstr(cmdline, L"/updated ");
    if (p) {   // 事件名稱最後的數字是舊程序的 PID
        const wchar_t* u = wcsrchr(p, L'_');
        if (u) prev = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)_wtol(u + 1));
    }
    std::wstring exe = UpdExePath(), dir = DirOf(exe), ini = g_iniPath;
    std::thread([prev, exe, dir, ini]() {
        if (prev) {
            WaitForSingleObject(prev, 60000);
            CloseHandle(prev);
        }
        UpdDeleteRetry(exe + L".old");
        UpdDeleteRetry(exe + L".new");
        UpdDeleteRetry(exe + L".bad");
        UpdDeleteRetry(ini + L".new");
        for (int k = 1; k < kUpdFiles; ++k) {
            std::string n = kUpdNames[k];
            UpdDeleteRetry(dir + L"\\" + std::wstring(n.begin(), n.end()) + L".new");
        }
    }).detach();
}

static void UpdMessage(int textId, UINT icon) {
    HWND owner = (g_setDlg && IsWindowVisible(g_setDlg)) ? g_setDlg : NULL;
    MessageBoxW(owner, T(textId), L"Mabinogi Client Manager", MB_OK | icon | MB_TOPMOST | MB_SETFOREGROUND);
}

static int UpdErrorText(int status) {
    return status == UPD_E_NET ? S_UPD_E_NET : status == UPD_E_WRITE ? S_UPD_E_WRITE : status == UPD_E_NOKEY ? S_UPD_E_NOKEY : S_UPD_E_BAD;
}

// ---- 檢查 ----
static void UpdCheckNow(bool manual) {
    if (manual) g_updManual = true;
    if (g_updChecking) return;   // 檢查中：結果回來時一起處理
    g_updChecking = true;
    HWND wnd = g_hWnd;
    std::wstring url = UpdUrl(true, L"", L"update.txt");
    std::thread([wnd, url]() {
        UpdResult* r = new UpdResult();
        unsigned char pub[64];
        std::string text;
        if (!UpdPublicKey(pub)) r->status = UPD_E_NOKEY;
        else if (!UpdHttpGet(url, 16 * 1024, text)) r->status = UPD_E_NET;
        else r->status = UpdParseManifest(text, pub, r->man) ? UPD_OK : UPD_E_BAD;
        if (!PostMessageW(wnd, WM_UPD_CHECKED, 0, (LPARAM)r)) delete r;
    }).detach();
}

static bool UpdSkipped() { return UpdIniText(L"UpdateSkip") == UpdVersionText(g_updMan.ver); }

static void UpdOnChecked(UpdResult* r) {
    bool manual = g_updManual;
    g_updManual = false;
    g_updChecking = false;
    int status = r->status;
    if (status == UPD_E_NET && !manual && g_autoUpdate && g_updRetry < 3) {
        SetTimer(g_hWnd, TIMER_UPDATE, kUpdRetryMs[g_updRetry++], NULL);
    } else {
        g_updRetry = 0;
    }
    bool newer = false;
    if (status == UPD_OK) {
        int cur[3];
        UpdCurrentVersion(cur);
        newer = UpdCmpVersion(r->man.ver, cur) > 0;
        g_updAvail = newer;
        if (newer && !g_updBusyDl) g_updMan = r->man;
    }
    delete r;
    if (g_updDlg) return;   // 確認視窗已經開著
    if (status != UPD_OK) {
        if (manual) UpdMessage(UpdErrorText(status), MB_ICONWARNING);
    } else if (!newer) {
        if (manual) {
            wchar_t b[256];
            wsprintfW(b, T(S_UPD_LATEST), APP_VERSION_WSTR);
            HWND owner = (g_setDlg && IsWindowVisible(g_setDlg)) ? g_setDlg : NULL;
            MessageBoxW(owner, b, L"Mabinogi Client Manager", MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
        }
    } else if (manual) {
        UpdShowDialog();
    } else if (!UpdSkipped() && g_updToasted != UpdVersionText(g_updMan.ver)) {
        g_updToasted = UpdVersionText(g_updMan.ver);
        wchar_t b[256];
        wsprintfW(b, T(S_UPD_TOAST), g_updToasted.c_str());
        ShowToast(b);
        SetTimer(g_hWnd, TIMER_TOAST, 6000, NULL);   // 比一般提示顯示得久
    }
}

// ---- 確認視窗的排版 ----
// 文字的高度依語言而不同：量出實際行高後由上往下排，視窗高度跟著調整，上下左右的留白才會一致。
// 四周 8、文字之間 4、文字與按鈕之間 8 (對話框單位)
static int UpdTextHeight(HWND ctl, int width) {
    wchar_t text[600];
    GetWindowTextW(ctl, text, 600);
    HDC dc = GetDC(ctl);
    HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageW(ctl, WM_GETFONT, 0, 0));
    RECT r = { 0, 0, width, 0 };
    DrawTextW(dc, text, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(ctl, dc);
    return r.bottom;
}

static void UpdLayout(HWND dlg) {
    RECT u = { 8, 4, 8, 12 };   // left = 邊距、top = 文字間距、right = 按鈕前的間距、bottom = 按鈕高
    MapDialogRect(dlg, &u);
    RECT rc;
    GetClientRect(dlg, &rc);
    const int m = u.left, width = rc.right - m * 2;
    int y = m;
    static const int rows[3] = { UD_LINE, UD_NOTE, UD_WARN };
    for (int i = 0; i < 3; ++i) {
        HWND c = GetDlgItem(dlg, rows[i]);
        if (!c) continue;
        ShowWindow(c, GetWindowTextLengthW(c) ? SW_SHOWNA : SW_HIDE);
        if (!GetWindowTextLengthW(c)) continue;
        int h = UpdTextHeight(c, width);
        if (i) y += u.top;
        MoveWindow(c, m, y, width, h, TRUE);
        y += h;
    }
    y += u.right;
    static const int btns[4] = { UD_NOW, UD_NOTES, UD_SKIP, IDCANCEL };
    for (int i = 0; i < 4; ++i) {
        HWND c = GetDlgItem(dlg, btns[i]);
        RECT b;
        GetWindowRect(c, &b);
        MapWindowPoints(NULL, dlg, (POINT*)&b, 2);
        MoveWindow(c, b.left, y, b.right - b.left, b.bottom - b.top, TRUE);
    }
    RECT w, cr;
    GetWindowRect(dlg, &w);
    GetClientRect(dlg, &cr);
    int frame = (w.bottom - w.top) - cr.bottom;
    SetWindowPos(dlg, NULL, 0, 0, w.right - w.left, y + u.bottom + m + frame, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(dlg, NULL, TRUE);
}

// ---- 警告文字 (依目前狀態) ----
static bool UpdTimersRunning() {
    for (int i = 0; i < kTmrCount; ++i)
        if (g_tmrRun[i].hwnd && g_tmrRun[i].state != 0) return true;
    return false;
}

static std::wstring UpdWarnText() {
    std::wstring warn;
    if (UpdTimersRunning()) warn = T(S_UPD_WARN_TMR);
    if (g_setDlg) {
        if (!warn.empty()) warn += L"\r\n";
        warn += T(S_UPD_WARN_SET);
    }
    return warn;
}

// ---- 下載完成：倒數後重新啟動 ----
static void UpdCountdownText(HWND dlg, int sec) {
    wchar_t b[256];
    wsprintfW(b, T(S_UPD_READY), sec);
    SetDlgItemTextW(dlg, UD_NOTE, b);
    g_updShownSec = sec;
}

static void UpdStartCountdown(HWND dlg) {
    g_updDeadline = GetTickCount64() + kUpdCountSec * 1000;
    UpdCountdownText(dlg, kUpdCountSec);
    SetDlgItemTextW(dlg, UD_WARN, UpdWarnText().c_str());   // 下載期間可能又開始計時
    SetDlgItemTextW(dlg, UD_NOW, T(S_UPD_RESTART));
    SetDlgItemTextW(dlg, IDCANCEL, T(S_UPD_CANCEL));
    EnableWindow(GetDlgItem(dlg, UD_NOW), TRUE);
    ShowWindow(GetDlgItem(dlg, UD_NOTES), SW_HIDE);
    ShowWindow(GetDlgItem(dlg, UD_SKIP), SW_HIDE);
    // 剩下的兩個按鈕各佔一半寬度，左右留白和文字列相同
    RECT u = { 8, 4, 0, 0 }, rc;   // left = 邊距、top = 按鈕間距
    MapDialogRect(dlg, &u);
    GetClientRect(dlg, &rc);
    const int w = (rc.right - u.left * 2 - u.top) / 2;
    HWND b[2] = { GetDlgItem(dlg, UD_NOW), GetDlgItem(dlg, IDCANCEL) };
    for (int i = 0; i < 2; ++i) {
        RECT r;
        GetWindowRect(b[i], &r);
        int h = r.bottom - r.top;
        MapWindowPoints(NULL, dlg, (POINT*)&r, 2);
        MoveWindow(b[i], i ? rc.right - u.left - w : u.left, r.top, w, h, TRUE);
    }
    UpdLayout(dlg);
    // 放到最上層讓使用者看得到倒數 (不搶走遊戲的鍵盤焦點)
    SetWindowPos(dlg, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(dlg, 1, 200, NULL);
}

// ---- 下載 ----
static void UpdStartDownload() {
    g_updBusyDl = true;
    int gen = ++g_updGen;
    HWND wnd = g_hWnd;
    UpdManifest man = g_updMan;
    std::wstring ver = UpdVersionText(man.ver), exe = UpdExePath();
    const std::string zipName = UpdZipName(man.ver);
    const std::wstring url = UpdUrl(false, ver, std::wstring(zipName.begin(), zipName.end()));
    std::thread([wnd, gen, man, exe, url]() {
        UpdResult* r = new UpdResult();
        r->gen = gen;
        r->man = man;
        r->status = UPD_OK;
        std::wstring probe = exe + L".new";
        if (!UpdWriteFile(probe, "x")) r->status = UPD_E_WRITE;
        else DeleteFileW(probe.c_str());
        std::string zip;
        unsigned char h[32];
        if (r->status == UPD_OK) {
            if (!UpdHttpGet(url, man.zipSize, zip)) r->status = UPD_E_NET;
            else if (zip.size() != man.zipSize || !UpdSha256(zip.data(), zip.size(), h) || memcmp(h, man.zipSha, 32) != 0) r->status = UPD_E_BAD;
        }
        for (int k = 0; k < kUpdFiles && r->status == UPD_OK; ++k) {   // 一定要有 ClientManager.exe；說明與範例設定檔沒有就略過
            r->man.has[k] = UpdZipExtract(zip, kUpdNames[k], r->data[k]);
            if (r->man.has[k] && !UpdSha256(r->data[k].data(), r->data[k].size(), r->man.sha[k])) r->status = UPD_E_BAD;
            else if (!r->man.has[k] && k == 0) r->status = UPD_E_BAD;
        }
        if (!PostMessageW(wnd, WM_UPD_DOWNLOADED, 0, (LPARAM)r)) delete r;
    }).detach();
}

static void UpdOnDownloaded(UpdResult* r) {
    if (r->gen == g_updGen && g_updDlg) {
        g_updBusyDl = false;
        if (r->status == UPD_OK) {
            g_updMan = r->man;
            for (int k = 0; k < kUpdFiles; ++k) g_updData[k].swap(r->data[k]);
            UpdStartCountdown(g_updDlg);
        } else {
            SetDlgItemTextW(g_updDlg, UD_NOTE, T(UpdErrorText(r->status)));
            UpdLayout(g_updDlg);
            EnableWindow(GetDlgItem(g_updDlg, UD_NOW), TRUE);
        }
    }
    delete r;
}

// ---- 確認視窗 ----
static INT_PTR CALLBACK UpdDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    if (msg == WM_INITDIALOG) {
        g_updDlg = dlg;
        UpdLayout(dlg);
        SetForegroundWindow(dlg);
        return TRUE;
    }
    if (msg == WM_TIMER && g_updDeadline) {
        ULONGLONG now = GetTickCount64();
        if (now >= g_updDeadline) {
            KillTimer(dlg, 1);
            EndDialog(dlg, IDOK);
        } else {
            int sec = (int)((g_updDeadline - now + 999) / 1000);
            if (sec != g_updShownSec) UpdCountdownText(dlg, sec);
        }
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    switch (LOWORD(wp)) {
    case UD_NOW:
        if (g_updDeadline) {   // 「立即重啟」
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        EnableWindow(GetDlgItem(dlg, UD_NOW), FALSE);
        SetDlgItemTextW(dlg, UD_NOTE, T(S_UPD_DOWNLOADING));
        UpdLayout(dlg);
        UpdStartDownload();
        return TRUE;
    case UD_NOTES:
        OpenUrl((std::wstring(kUpdBase) + L"tag/v" + UpdVersionText(g_updMan.ver)).c_str());
        return TRUE;
    case UD_SKIP:
        SaveString(L"UpdateSkip", UpdVersionText(g_updMan.ver));
        EndDialog(dlg, IDCANCEL);
        return TRUE;
    case IDCANCEL:   // 「稍後」、Esc、關閉鈕
        EndDialog(dlg, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

static void UpdShowDialog() {
    if (g_updDlg) {
        SetForegroundWindow(g_updDlg);
        return;
    }
    if (!g_updAvail || g_updApply) return;
    int cur[3];
    UpdCurrentVersion(cur);
    wchar_t line[256];
    wsprintfW(line, T(S_UPD_LINE), UpdVersionText(cur).c_str(), UpdVersionText(g_updMan.ver).c_str());
    std::wstring warn = UpdWarnText();
    // 範本只決定寬度與水平位置；高度與各列的 y 由 UpdLayout 依文字高度決定
    const int W = 280, M = 8, noteY = M + 10 + 4, warnY = noteY + 20 + 4, btnY = warnY + 20 + 8, H = btnY + 12 + M;
    const int bw = (W - M * 2 - 4 * 3) / 4;
    const WORD BTN = 0x0080, STC = 0x0082;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | DS_SETFOREGROUND | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    std::vector<WORD> t;
    t.push_back((WORD)(style & 0xFFFF));
    t.push_back((WORD)(style >> 16));
    t.push_back(0);
    t.push_back(0x0004);   // WS_EX_APPWINDOW
    t.push_back(7);
    t.push_back(0);
    t.push_back(0);
    t.push_back((WORD)W);
    t.push_back((WORD)H);
    t.push_back(0);
    t.push_back(0);
    TmplStr(t, T(S_UPD_TITLE));
    t.push_back(9);
    TmplStr(t, L"Segoe UI");
    const DWORD C = WS_CHILD | WS_VISIBLE;
    TmplItem(t, C | SS_LEFT, M, M, W - M * 2, 10, UD_LINE, STC, line);
    TmplItem(t, C | SS_LEFT, M, (short)noteY, W - M * 2, 20, UD_NOTE, STC, T(S_UPD_NOTE));
    TmplItem(t, C | SS_LEFT, M, (short)warnY, W - M * 2, 20, UD_WARN, STC, warn.c_str());
    static const int text[4] = { S_UPD_NOW, S_UPD_NOTES, S_UPD_SKIP, S_UPD_LATER };
    static const WORD ids[4] = { UD_NOW, UD_NOTES, UD_SKIP, IDCANCEL };
    for (int i = 0; i < 4; ++i)
        TmplItem(t, C | WS_TABSTOP | (i == 0 ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), (short)(M + i * (bw + 4)), (short)btnY, (short)bw, 12, ids[i], BTN, T(text[i]));
    g_updBusyDl = false;
    g_updDeadline = 0;
    // 設定視窗開著時以它為父視窗：確認期間不能操作後面的設定
    HWND owner = (g_setDlg && IsWindowVisible(g_setDlg) && IsWindowEnabled(g_setDlg)) ? g_setDlg : NULL;
    INT_PTR r = DialogBoxIndirectParamW(g_hInst, (LPCDLGTEMPLATEW)t.data(), owner, UpdDlgProc, 0);
    g_updDlg = NULL;
    g_updBusyDl = false;
    g_updDeadline = 0;
    ++g_updGen;
    if (r != IDOK) return;
    // 要安裝：先關掉設定視窗 (等同按「取消」)，關好後離開主迴圈
    if (g_setDlg) {
        if (!IsWindowEnabled(g_setDlg)) {   // 設定視窗上還開著別的對話框
            UpdMessage(S_UPD_E_BUSY, MB_ICONINFORMATION);
            return;
        }
        PostMessageW(g_setDlg, WM_COMMAND, IDCANCEL, 0);
    }
    g_updApply = true;
    SetTimer(g_hWnd, TIMER_UPDAPPLY, 200, NULL);
}

// ---- 主視窗計時器 ----
static void UpdOnMainTimer(UINT_PTR id) {
    if (id == TIMER_UPDAPPLY) {
        if (g_setDlg || g_monDlgOpen) return;   // 等設定視窗完全關閉
        KillTimer(g_hWnd, TIMER_UPDAPPLY);
        PostQuitMessage(0);
        return;
    }
    SetTimer(g_hWnd, TIMER_UPDATE, kUpdEveryMs, NULL);
    if (g_autoUpdate) UpdCheckNow(false);
}

// ---- 替換與回復 (主迴圈結束、單一實例鎖放掉之後) ----
static HANDLE UpdLaunch(const std::wstring& exe, const std::wstring& args) {
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring dir = DirOf(exe);
    if (!CreateProcessW(exe.c_str(), buf.data(), NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi)) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

static void UpdSwapAndRestart() {
    std::wstring exe = UpdExePath(), dir = DirOf(exe);
    std::wstring nw = exe + L".new", old = exe + L".old", bad = exe + L".bad";
    std::string iniBefore;   // 只留在記憶體：換回舊版時還原，不在資料夾留下備份檔
    bool hasIni = UpdReadFile(g_iniPath, iniBefore);

    bool swapped = false;
    DeleteFileW(old.c_str());
    if (UpdWriteFile(nw, g_updData[0]) && MoveFileExW(exe.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        swapped = MoveFileExW(nw.c_str(), exe.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
        if (!swapped) MoveFileExW(old.c_str(), exe.c_str(), 0);
    }
    bool ready = false;
    if (swapped && UpdFileMatches(exe, g_updMan.sha[0])) {
        wchar_t name[128];
        wsprintfW(name, L"Local\\MabinogiClientManager_Updated_%lu", (unsigned long)GetCurrentProcessId());
        HANDLE ev = CreateEventW(NULL, TRUE, FALSE, name);
        HANDLE proc = ev ? UpdLaunch(exe, std::wstring(L"/updated ") + name) : NULL;
        if (proc) {
            HANDLE w[2] = { ev, proc };
            ready = WaitForMultipleObjects(2, w, FALSE, kUpdReadyMs) == WAIT_OBJECT_0;
            if (!ready) {
                TerminateProcess(proc, 1);
                WaitForSingleObject(proc, 5000);
            }
            CloseHandle(proc);
        }
        if (ev) CloseHandle(ev);
    }
    if (ready) {   // 新版正常啟動後才更新說明與範例設定檔 (失敗不影響主程式)
        for (int k = 1; k < kUpdFiles; ++k) {
            if (!g_updMan.has[k]) continue;
            std::string n = kUpdNames[k];
            std::wstring dst = dir + L"\\" + std::wstring(n.begin(), n.end());
            UpdReplaceFile(dst, g_updData[k]);
        }
        return;
    }
    if (swapped) {   // 換回舊版；新版可能改寫過設定檔，一併還原
        DeleteFileW(bad.c_str());
        MoveFileExW(exe.c_str(), bad.c_str(), MOVEFILE_REPLACE_EXISTING);
        MoveFileExW(old.c_str(), exe.c_str(), MOVEFILE_REPLACE_EXISTING);
        UpdDeleteRetry(bad);
        if (hasIni) UpdReplaceFile(g_iniPath, iniBefore);
    }
    DeleteFileW(nw.c_str());
    HANDLE proc = UpdLaunch(exe, L"/updatefailed");
    if (proc) CloseHandle(proc);
}

// 由更新啟動的新版：回報啟動完成
static void UpdSignalReady(const wchar_t* cmdline) {
    const wchar_t* p = wcsstr(cmdline, L"/updated ");
    if (!p) return;
    HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, p + 9);
    if (ev) {
        SetEvent(ev);
        CloseHandle(ev);
    }
}
