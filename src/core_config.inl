// ClientManager 模組：聲音除錯、設定檔 (ini) 讀寫、效能監控設定
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  聲音除錯 (只在設定檔 [Settings] 有 SoundDebug=1 時啟用，預設關閉；用來找「沒有在計時卻不定時聽到系統提示音」的來源)
//   1) 把所有可能發出聲音的地方 (MessageBeep、提示對話框、計時器提示、MCI 播放、SAPI 朗讀、背景預熱...) 寫進
//      ClientManager_SoundDebug.log (與 ClientManager.exe 同一個資料夾，每行都有時間)
//   2) 另開一個執行緒，用 Windows 的音訊工作階段 (WASAPI) 監看「誰在發出聲音」：系統提示音會記成 SYSTEM SOUNDS，
//      本程式自己播放的聲音 (MCI / SAPI) 會記成本程式的 pid；記下開始與結束時間。
//      聽到叮一聲時，對照 log 的時間，就能知道是不是本程式造成的，以及當下程式正在做什麼
// ---------------------------------------------------------------------------
static bool g_sndDbg = false;
static HANDLE g_sndDbgFile = INVALID_HANDLE_VALUE;
static HANDLE g_sndDbgThread = NULL;
static volatile LONG g_sndDbgStop = 0;
static CRITICAL_SECTION g_sndDbgCs;

static void SndDbgLog(const wchar_t* fmt, ...) {
    if (!g_sndDbg || g_sndDbgFile == INVALID_HANDLE_VALUE) return;
    wchar_t msg[1000];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, 1000, _TRUNCATE, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[1100];
    _snwprintf_s(line, 1100, _TRUNCATE, L"[%04d-%02d-%02d %02d:%02d:%02d.%03d] [T%lu] %ls\r\n", (int)st.wYear, (int)st.wMonth, (int)st.wDay,
                 (int)st.wHour, (int)st.wMinute, (int)st.wSecond, (int)st.wMilliseconds, (unsigned long)GetCurrentThreadId(), msg);
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, NULL, 0, NULL, NULL);
    if (n <= 1) return;
    std::vector<char> u((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, line, -1, u.data(), n, NULL, NULL);
    EnterCriticalSection(&g_sndDbgCs);
    DWORD wr = 0;
    WriteFile(g_sndDbgFile, u.data(), (DWORD)(n - 1), &wr, NULL);
    LeaveCriticalSection(&g_sndDbgCs);
}

// 所有 MessageBeep 都經過這裡 (記錄是誰呼叫的)
static void SndBeep(UINT type, const wchar_t* who) {
    SndDbgLog(L"MessageBeep(0x%X) 呼叫者=%ls", (unsigned)type, who);
    MessageBeep(type);
}

static std::wstring SndDbgProcName(DWORD pid) {
    if (pid == 0) return L"(system)";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return L"(?)";
    wchar_t buf[MAX_PATH];
    DWORD len = MAX_PATH;
    std::wstring r = L"(?)";
    if (QueryFullProcessImageNameW(h, 0, buf, &len)) {
        r = buf;
        size_t k = r.find_last_of(L'\\');
        if (k != std::wstring::npos) r = r.substr(k + 1);
    }
    CloseHandle(h);
    return r;
}

struct SndDbgSess {
    bool on;
    ULONGLONG startTick, lastTick;
    float peak;
};

// 監看預設播放裝置上所有音訊工作階段的音量峰值：有聲音 = 峰值大於 0
static DWORD WINAPI SndDbgAudioProc(LPVOID) {
    HRESULT hrInit = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = NULL;
    IMMDevice* dev = NULL;
    IAudioSessionManager2* mgr = NULL;
    std::map<std::wstring, SndDbgSess> state;
    ULONGLONG lastErrLog = 0;
    SndDbgLog(L"[音訊監看] 開始");
    while (!g_sndDbgStop) {
        if (!mgr) {
            HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en);
            if (SUCCEEDED(hr) && en) hr = en->GetDefaultAudioEndpoint(eRender, eMultimedia, &dev);
            if (SUCCEEDED(hr) && dev) hr = dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, NULL, (void**)&mgr);
            if (FAILED(hr) || !mgr) {
                ULONGLONG now = GetTickCount64();
                if (now - lastErrLog > 30000) {
                    SndDbgLog(L"[音訊監看] 無法取得播放裝置的音訊工作階段 (hr=0x%08X)，稍後重試", (unsigned)hr);
                    lastErrLog = now;
                }
                if (dev) { dev->Release(); dev = NULL; }
                if (en) { en->Release(); en = NULL; }
                mgr = NULL;
                for (int w = 0; w < 20 && !g_sndDbgStop; ++w) Sleep(100);
                continue;
            }
            SndDbgLog(L"[音訊監看] 已連接預設播放裝置");
        }
        std::set<std::wstring> playingNow;
        IAudioSessionEnumerator* se = NULL;
        int cnt = 0;
        if (SUCCEEDED(mgr->GetSessionEnumerator(&se)) && se) {
            se->GetCount(&cnt);
            for (int i = 0; i < cnt; ++i) {
                IAudioSessionControl* ctl = NULL;
                if (FAILED(se->GetSession(i, &ctl)) || !ctl) continue;
                IAudioSessionControl2* c2 = NULL;
                IAudioMeterInformation* mt = NULL;
                ctl->QueryInterface(__uuidof(IAudioSessionControl2), (void**)&c2);
                ctl->QueryInterface(__uuidof(IAudioMeterInformation), (void**)&mt);
                float pk = 0.0f;
                if (mt) mt->GetPeakValue(&pk);
                DWORD pid = 0;
                bool sys = false;
                if (c2) {
                    c2->GetProcessId(&pid);
                    sys = (c2->IsSystemSoundsSession() == S_OK);
                }
                if (pk > 0.0005f) {
                    wchar_t kb[64];
                    wsprintfW(kb, L"%d|%lu", sys ? 1 : 0, (unsigned long)pid);
                    std::wstring key = kb;
                    playingNow.insert(key);
                    SndDbgSess& ss = state[key];
                    ULONGLONG now = GetTickCount64();
                    if (!ss.on) {
                        ss.on = true;
                        ss.startTick = now;
                        ss.peak = pk;
                        SndDbgLog(L"[音訊監看] 有聲音開始：%ls pid=%lu (%ls) 峰值=%.3f%ls", sys ? L"SYSTEM SOUNDS (系統提示音)" : L"一般程式", (unsigned long)pid,
                                  SndDbgProcName(pid).c_str(), pk, pid == GetCurrentProcessId() ? L"  <== 本程式自己" : L"");
                    }
                    if (pk > ss.peak) ss.peak = pk;
                    ss.lastTick = now;
                }
                if (mt) mt->Release();
                if (c2) c2->Release();
                ctl->Release();
            }
            se->Release();
        } else {
            // 取不到 (例如播放裝置變更)：重新連接
            if (mgr) mgr->Release();
            if (dev) dev->Release();
            if (en) en->Release();
            mgr = NULL;
            dev = NULL;
            en = NULL;
            Sleep(500);
            continue;
        }
        ULONGLONG now = GetTickCount64();
        for (std::map<std::wstring, SndDbgSess>::iterator it = state.begin(); it != state.end(); ++it) {
            SndDbgSess& ss = it->second;
            if (ss.on && playingNow.find(it->first) == playingNow.end() && now - ss.lastTick > 600) {
                ss.on = false;
                SndDbgLog(L"[音訊監看] 聲音結束：%ls 持續約 %lu 毫秒 (最大峰值 %.3f)", it->first.c_str(), (unsigned long)(ss.lastTick - ss.startTick), ss.peak);
            }
        }
        Sleep(40);
    }
    if (mgr) mgr->Release();
    if (dev) dev->Release();
    if (en) en->Release();
    if (SUCCEEDED(hrInit)) CoUninitialize();
    return 0;
}

static void SndDbgStart() {
    if (!g_sndDbg) return;
    std::wstring path = g_iniPath;
    size_t k = path.find_last_of(L'\\');
    path = (k == std::wstring::npos ? std::wstring() : path.substr(0, k + 1)) + L"ClientManager_SoundDebug.log";
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh != 0 || fa.nFileSizeLow > 4u * 1024u * 1024u)) DeleteFileW(path.c_str());   // 太大就重新開始
    InitializeCriticalSection(&g_sndDbgCs);
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        g_sndDbg = false;
        return;
    }
    if (GetFileSize(h, NULL) == 0) {
        static const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
        DWORD wr = 0;
        WriteFile(h, bom, 3, &wr, NULL);
    }
    g_sndDbgFile = h;
    SndDbgLog(L"==== ClientManager v%ls 啟動 (SoundDebug=1) pid=%lu ====", APP_VERSION_WSTR, (unsigned long)GetCurrentProcessId());
    g_sndDbgThread = CreateThread(NULL, 0, SndDbgAudioProc, NULL, 0, NULL);
}

static void SndDbgStop() {
    if (!g_sndDbg) return;
    SndDbgLog(L"==== 結束 ====");
    InterlockedExchange(&g_sndDbgStop, 1);
    if (g_sndDbgThread) {
        WaitForSingleObject(g_sndDbgThread, 2000);
        CloseHandle(g_sndDbgThread);
        g_sndDbgThread = NULL;
    }
    g_sndDbg = false;
    if (g_sndDbgFile != INVALID_HANDLE_VALUE) {
        CloseHandle(g_sndDbgFile);
        g_sndDbgFile = INVALID_HANDLE_VALUE;
    }
}

static std::atomic<bool> g_msgOpen(false);

// 以獨立執行緒顯示提示對話框：不會卡住通知區域選單，也不會被系統的「通知」設定擋掉
static void Notify(const std::wstring& text, UINT icon = MB_ICONWARNING) {
    SndDbgLog(L"Notify() 彈出提示對話框 (對話框的圖示會讓系統播放提示音)：%ls", text.c_str());
    if (g_msgOpen.exchange(true)) return;   // 已有提示視窗開著就不重複彈出
    std::wstring* s = new std::wstring(text);
    std::thread([s, icon]() {
        MessageBoxW(NULL, s->c_str(), L"Mabinogi Client Manager", MB_OK | icon | MB_TOPMOST | MB_SETFOREGROUND);
        delete s;
        g_msgOpen = false;
    }).detach();
}

static void WakeEngine() {
    if (g_wake) SetEvent(g_wake);
}

// 調整視窗大小期間先短暫解除 CPU 限制 (遊戲被暫停時，視窗訊息會被延遲)，完成後自動恢復
static void PauseLimit() {
    if (g_pauseAck) ResetEvent(g_pauseAck);
    g_limitPause++;
    if (g_limitActive) {
        WakeEngine();
        if (g_pauseAck) WaitForSingleObject(g_pauseAck, 400);   // 等引擎確認已解除暫停
    }
}

static void ResumeLimit() {
    g_limitPause--;
    WakeEngine();
}

struct LimitPause {
    LimitPause() { PauseLimit(); }
    ~LimitPause() { ResumeLimit(); }
};

// ---------------------------------------------------------------------------
//  設定檔 (ClientManager.ini，UTF-16)
// ---------------------------------------------------------------------------
static void EnsureUnicodeIni() {
    if (g_iniPath.empty() || FileExists(g_iniPath)) return;
    HANDLE h = CreateFileW(g_iniPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    const unsigned char bom[2] = { 0xFF, 0xFE };
    DWORD w = 0;
    WriteFile(h, bom, 2, &w, NULL);
    CloseHandle(h);
}

// 分組設定的區段名稱：Image1、Timer1、Mirror1…
static std::wstring IniSec(const wchar_t* prefix, int i) {
    wchar_t b[32];
    wsprintfW(b, L"%s%d", prefix, i + 1);
    return b;
}

typedef UINT (WINAPI* pfnGetDpiForWindow)(HWND);

// 通知開著的設定視窗：內容在視窗外被改過了
static void NotifySettings(UINT msg, WPARAM wp = 0) {
    if (g_setDlg) PostMessageW(g_setDlg, msg, wp, 0);
}

// 視窗目前所在螢幕的 DPI (舊版 Windows 沒有 GetDpiForWindow 時回傳 96)
static int WindowDpi(HWND h) {
    static pfnGetDpiForWindow fn = (pfnGetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && h) {
        UINT d = fn(h);
        if (d) return (int)d;
    }
    return 96;
}

// 開啟舊檔對話框：label 是類型名稱，pattern 例如 *.txt
static bool BrowseFile(HWND owner, const wchar_t* label, const wchar_t* pattern, std::wstring& path) {
    wchar_t file[MAX_PATH * 2];
    file[0] = 0;
    if (!path.empty()) lstrcpynW(file, path.c_str(), MAX_PATH * 2);
    std::wstring filter = label;
    filter.push_back(L'\0');
    filter += pattern;
    filter.push_back(L'\0');
    filter.push_back(L'\0');
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    path = file;
    return true;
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

static void SaveString(const wchar_t* key, const std::wstring& v) {
    SaveStringS(L"Settings", key, v);
}

static void SaveInt(const wchar_t* key, int v) {
    SaveIntS(L"Settings", key, v);
}

// 官方網頁登入器啟動遊戲時帶入的參數：/N:、/V: 是臨時的登入帳號密碼，/T: 是橘子的標誌 (通常是 /T:gamania)。
// 這三種參數 (連同值) 都不儲存到設定檔，重啟遊戲時也不帶入；其他參數維持原樣
static std::wstring StripLoginArgs(const std::wstring& args) {
    std::wstring out;
    size_t i = 0, n = args.size();
    while (i < n) {
        while (i < n && (args[i] == L' ' || args[i] == L'\t')) ++i;
        if (i >= n) break;
        size_t start = i;
        bool inQuote = false;
        while (i < n && (inQuote || (args[i] != L' ' && args[i] != L'\t'))) {
            if (args[i] == L'"') inQuote = !inQuote;
            ++i;
        }
        std::wstring tok = args.substr(start, i - start);
        size_t b = (!tok.empty() && tok[0] == L'"') ? 1 : 0;   // 整個參數被引號包起來的情況
        bool drop = tok.size() >= b + 3 && tok[b] == L'/' && tok[b + 2] == L':' &&
                    (tok[b + 1] == L'N' || tok[b + 1] == L'n' || tok[b + 1] == L'V' || tok[b + 1] == L'v' || tok[b + 1] == L'T' || tok[b + 1] == L't');
        if (drop) continue;
        if (!out.empty()) out += L' ';
        out += tok;
    }
    return out;
}

// 更新「最後一次的路徑與參數」；有變動才寫入設定檔
static void UpdateClientCache(const std::wstring& path, const std::wstring& argsIn) {
    const std::wstring args = StripLoginArgs(argsIn);
    bool pathChanged = false;
    bool argsChanged = false;
    {
        std::lock_guard<std::mutex> lk(g_pathMtx);
        pathChanged = (g_cachedClientPath != path);
        argsChanged = (g_cachedArgs != args);
        g_cachedClientPath = path;
        g_cachedArgs = args;
    }
    if (pathChanged) SaveString(L"ClientPath", path);
    if (argsChanged) SaveString(L"ClientArgs", args);
}

static std::wstring U64ToStr(unsigned long long v) {
    if (v == 0) return L"0";
    std::wstring r;
    while (v) {
        r.insert(r.begin(), (wchar_t)(L'0' + (int)(v % 10)));
        v /= 10;
    }
    return r;
}

static unsigned long long StrToU64(const wchar_t* p) {
    unsigned long long v = 0;
    while (*p >= L'0' && *p <= L'9') {
        v = v * 10 + (unsigned long long)(*p - L'0');
        ++p;
    }
    return v;
}

// ---------------------------------------------------------------------------
//  效能監控設定 (ClientManager.ini)
// ---------------------------------------------------------------------------
static bool ParseHex6(const wchar_t* s, unsigned* out) {
    if (*s == L'#') ++s;
    unsigned v = 0;
    int n = 0;
    for (; *s; ++s, ++n) {
        wchar_t c = *s;
        unsigned d;
        if (c >= L'0' && c <= L'9') d = (unsigned)(c - L'0');
        else if (c >= L'a' && c <= L'f') d = (unsigned)(c - L'a' + 10);
        else if (c >= L'A' && c <= L'F') d = (unsigned)(c - L'A' + 10);
        else return false;
        v = v * 16 + d;
    }
    if (n != 6) return false;
    *out = v;
    return true;
}

static std::wstring Hex6(unsigned v) {
    wchar_t b[16];
    wsprintfW(b, L"%06X", v & 0xFFFFFF);
    return b;
}

// 顯示項目 (順序可調整)：0 = CPU、1 = RAM、2 = GPU、3 = VRAM、4 = FPS、5 = Latency
enum OvItem { OVI_CPU, OVI_RAM, OVI_GPU, OVI_VRAM, OVI_FPS, OVI_LAT, OVI_COUNT };
static const wchar_t* const kOvItemNames[OVI_COUNT] = { L"CPU", L"RAM", L"GPU", L"VRAM", L"FPS", L"Latency" };

static std::vector<int> ParseOvOrder(const std::wstring& s) {
    std::vector<int> out;
    bool used[OVI_COUNT] = { false, false, false, false, false, false };
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t e = s.find(L',', pos);
        if (e == std::wstring::npos) e = s.size();
        std::wstring tok = s.substr(pos, e - pos);
        while (!tok.empty() && tok[0] == L' ') tok.erase(0, 1);
        while (!tok.empty() && tok[tok.size() - 1] == L' ') tok.erase(tok.size() - 1, 1);
        for (int i = 0; i < OVI_COUNT; ++i) {
            if (!used[i] && _wcsicmp(tok.c_str(), kOvItemNames[i]) == 0) {
                used[i] = true;
                out.push_back(i);
                break;
            }
        }
        pos = e + 1;
    }
    for (int i = 0; i < OVI_COUNT; ++i) if (!used[i]) out.push_back(i);   // 缺少的項目依預設順序補在後面
    return out;
}

static std::wstring JoinOvOrder(const std::vector<int>& v) {
    std::wstring s;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] < 0 || v[i] >= OVI_COUNT) continue;
        if (!s.empty()) s += L",";
        s += kOvItemNames[v[i]];
    }
    return s;
}

static bool IniBool(const wchar_t* key, int def) {
    return GetPrivateProfileIntW(L"Settings", key, def, g_iniPath.c_str()) != 0;
}

static int IniInt(const wchar_t* key, int def, int lo, int hi) {
    int v = (int)GetPrivateProfileIntW(L"Settings", key, def, g_iniPath.c_str());
    return std::max(lo, std::min(hi, v));
}

static unsigned IniColor(const wchar_t* key, unsigned def) {
    wchar_t b[32];
    b[0] = 0;
    GetPrivateProfileStringW(L"Settings", key, L"", b, 32, g_iniPath.c_str());
    unsigned v;
    return ParseHex6(b, &v) ? v : def;
}

static void LoadOverlaySettings() {
    g_ovEnabled = IniBool(L"OvEnabled", 0);
    g_ovCpu = IniBool(L"OvCpu", 1);
    g_ovCpuPct = IniBool(L"OvCpuPct", 1);
    g_ovCpuGhz = IniBool(L"OvCpuGhz", 0);
    g_ovRam = IniBool(L"OvRam", 1);
    g_ovRamPct = IniBool(L"OvRamPct", 1);
    g_ovRamMb = IniBool(L"OvRamMb", 0);
    g_ovGpu = IniBool(L"OvGpu", 1);
    g_ovVram = IniBool(L"OvVram", 1);
    g_ovVramPct = IniBool(L"OvVramPct", 1);
    g_ovVramMb = IniBool(L"OvVramMb", 0);
    g_ovFps = IniBool(L"OvFps", 1);
    g_ovLatency = IniBool(L"OvLatency", 1);
    g_ovCpuMethod = IniInt(L"OvCpuMethod", 0, 0, 2);
    g_ovLatMethod = IniInt(L"OvLatencyMethod", 0, 0, 1);
    {
        wchar_t sb[64], ob[128];
        sb[0] = 0;
        ob[0] = 0;
        GetPrivateProfileStringW(L"Settings", L"OvSeparator", L"", sb, 64, g_iniPath.c_str());
        GetPrivateProfileStringW(L"Settings", L"OvOrder", L"", ob, 128, g_iniPath.c_str());
        g_ovSeparator = sb;
        g_ovOrder = ParseOvOrder(ob);
    }
    g_dblAction = IniInt(L"DoubleClick", 0, 0, 10);
    g_autoStart = IniBool(L"AutoStart", 0);
    g_autoUpdate = IniBool(L"AutoUpdate", 1);
    g_updHours = IniInt(L"UpdateHours", 6, 1, 168);
    if (!UpdHoursValid(g_updHours)) g_updHours = 6;
    g_ovLayout = IniInt(L"OvLayout", 0, 0, 1);
    g_ovLimitStyle = IniInt(L"OvLimitStyle", 0, 0, 2);
    g_sndDbg = IniBool(L"SoundDebug", 0);   // 除錯用：記錄聲音相關事件 (見 SndDbgStart)
    g_ovFgOnly = IniBool(L"OvFgOnly", 0);
    g_ovLocked = IniBool(L"OvLocked", 0);
    g_ovLockNoBg = IniBool(L"OvLockNoBg", 1);
    g_ovIntervalMs = IniInt(L"OvInterval", 1000, 250, 5000);
    g_ovFontSize = IniInt(L"OvFontSize", 14, 8, 72);
    g_ovOpacity = IniInt(L"OvOpacity", 100, 20, 100);
    g_ovTextColor = IniColor(L"OvTextColor", 0xFFFFFF);
    g_ovOutlineColor = IniColor(L"OvOutlineColor", 0x000000);
    g_ovBgColor = IniColor(L"OvBgColor", 0x1E1E1E);
    g_ovX = IniInt(L"OvX", 20, 0, 20000);
    g_ovY = IniInt(L"OvY", 20, 0, 20000);
    wchar_t b[64];
    b[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"OvMonitor", L"", b, 64, g_iniPath.c_str());
    g_ovMonitor = b;
}

static void SaveOverlaySettings() {
    SaveInt(L"OvEnabled", g_ovEnabled ? 1 : 0);
    SaveInt(L"OvCpu", g_ovCpu ? 1 : 0);
    SaveInt(L"OvCpuPct", g_ovCpuPct ? 1 : 0);
    SaveInt(L"OvCpuGhz", g_ovCpuGhz ? 1 : 0);
    SaveInt(L"OvRam", g_ovRam ? 1 : 0);
    SaveInt(L"OvRamPct", g_ovRamPct ? 1 : 0);
    SaveInt(L"OvRamMb", g_ovRamMb ? 1 : 0);
    SaveInt(L"OvGpu", g_ovGpu ? 1 : 0);
    SaveInt(L"OvVram", g_ovVram ? 1 : 0);
    SaveInt(L"OvVramPct", g_ovVramPct ? 1 : 0);
    SaveInt(L"OvVramMb", g_ovVramMb ? 1 : 0);
    SaveInt(L"OvFps", g_ovFps ? 1 : 0);
    SaveInt(L"OvLatency", g_ovLatency ? 1 : 0);
    SaveInt(L"OvCpuMethod", g_ovCpuMethod);
    SaveInt(L"OvLatencyMethod", g_ovLatMethod);
    SaveString(L"OvSeparator", g_ovSeparator);
    SaveString(L"OvOrder", JoinOvOrder(g_ovOrder));
    SaveInt(L"DoubleClick", g_dblAction);
    SaveInt(L"OvLayout", g_ovLayout);
    SaveInt(L"OvLimitStyle", g_ovLimitStyle);
    SaveInt(L"OvFgOnly", g_ovFgOnly ? 1 : 0);
    SaveInt(L"OvLocked", g_ovLocked ? 1 : 0);
    SaveInt(L"OvLockNoBg", g_ovLockNoBg ? 1 : 0);
    SaveInt(L"OvInterval", g_ovIntervalMs);
    SaveInt(L"OvFontSize", g_ovFontSize);
    SaveInt(L"OvOpacity", g_ovOpacity);
    SaveString(L"OvTextColor", Hex6(g_ovTextColor));
    SaveString(L"OvOutlineColor", Hex6(g_ovOutlineColor));
    SaveString(L"OvBgColor", Hex6(g_ovBgColor));
    SaveInt(L"OvX", g_ovX);
    SaveInt(L"OvY", g_ovY);
    SaveString(L"OvMonitor", g_ovMonitor);
}

static void SaveWindowState() {
    SaveInt(L"Borderless", g_borderless ? 1 : 0);
    SaveInt(L"Locked", g_locked ? 1 : 0);
    SaveInt(L"HideTaskbar", g_hideTaskbar ? 1 : 0);
    SaveInt(L"MouseClip", g_mouseClip ? 1 : 0);
}

// 啟動時把所有設定 (含預設值) 都寫進設定檔，讓檔案一開始就是完整的
static void SaveAllSettings() {
    SaveInt(L"CpuEnabled", g_cpuEnabled ? 1 : 0);
    SaveInt(L"CpuMode", g_mode);
    SaveInt(L"Ratio", g_ratio);
    SaveInt(L"Eco", g_eco ? 1 : 0);
    SaveInt(L"ShowTip", g_showTip ? 1 : 0);
    SaveInt(L"CpuPriority", g_cfgCpuPrio);
    SaveString(L"CpuAffinityMask", U64ToStr(g_cfgAffMask));
    SaveString(L"CpuTopology", g_topoSig);
    SaveString(L"Language", LangName(g_langSetting));
    SaveInt(L"GpuPriority", g_cfgGpuPrio);
    SaveInt(L"IoPriority", g_cfgIoPrio);
    SaveWindowState();
    SaveInt(L"AutoStart", g_autoStart ? 1 : 0);
    SaveInt(L"AutoUpdate", g_autoUpdate ? 1 : 0);
    SaveInt(L"UpdateHours", g_updHours);
    SaveInt(L"MouseClipMargin", g_mouseClipMargin);
    SaveInt(L"MouseClipBorderless", g_mouseClipBorderless ? 1 : 0);
    SaveInt(L"LockStyle", g_lockStyle);
    SaveString(L"ClientPath", GetCachedPath());
    SaveString(L"ClientArgs", GetCachedArgs());
    SaveOverlaySettings();
    SaveInt(L"ImageMaster", g_imgMaster ? 1 : 0);
    ImgSaveMissing();
    TmrSaveMissing();
    MagSaveMissing();
    MkSaveMissing();
    MirSaveMissing();
}

// ini 的 MouseClipMargin：預設 15，範圍 0 ~ 200。每次啟動與每次從選單開啟「限制滑鼠移動範圍」時重新讀取
static void LoadMouseClipMargin() {
    int v = (int)GetPrivateProfileIntW(L"Settings", L"MouseClipMargin", 15, g_iniPath.c_str());
    g_mouseClipMargin = std::max(0, std::min(200, v));
    g_mouseClipBorderless = (GetPrivateProfileIntW(L"Settings", L"MouseClipBorderless", 0, g_iniPath.c_str()) != 0);
}

static void LoadSettings() {
    g_iniPath = ExeDir() + L"\\ClientManager.ini";
    int rawMode = (int)GetPrivateProfileIntW(L"Settings", L"CpuMode", 2, g_iniPath.c_str());
    int enabled = (int)GetPrivateProfileIntW(L"Settings", L"CpuEnabled", 0, g_iniPath.c_str());
    int ratio = (int)GetPrivateProfileIntW(L"Settings", L"Ratio", 95, g_iniPath.c_str());
    int eco = (int)GetPrivateProfileIntW(L"Settings", L"Eco", 1, g_iniPath.c_str());
    if (rawMode < 1 || rawMode > 3) rawMode = 2;
    if (ratio < 1 || ratio > 99) ratio = 95;
    g_cpuEnabled = (enabled != 0);
    g_mode = rawMode;
    g_ratio = ratio;
    g_eco = (eco != 0);
    g_showTip = (GetPrivateProfileIntW(L"Settings", L"ShowTip", 1, g_iniPath.c_str()) != 0);
    g_cfgCpuPrio = std::max(0, std::min(6, (int)GetPrivateProfileIntW(L"Settings", L"CpuPriority", 0, g_iniPath.c_str())));
    g_cfgGpuPrio = std::max(0, std::min(6, (int)GetPrivateProfileIntW(L"Settings", L"GpuPriority", 0, g_iniPath.c_str())));
    g_cfgIoPrio = std::max(0, std::min(4, (int)GetPrivateProfileIntW(L"Settings", L"IoPriority", 0, g_iniPath.c_str())));
    g_borderless = (GetPrivateProfileIntW(L"Settings", L"Borderless", 0, g_iniPath.c_str()) != 0);
    g_locked = (GetPrivateProfileIntW(L"Settings", L"Locked", 0, g_iniPath.c_str()) != 0);
    g_hideTaskbar = (GetPrivateProfileIntW(L"Settings", L"HideTaskbar", 0, g_iniPath.c_str()) != 0);
    g_mouseClip = (GetPrivateProfileIntW(L"Settings", L"MouseClip", 0, g_iniPath.c_str()) != 0);
    g_lockStyle = (GetPrivateProfileIntW(L"Settings", L"LockStyle", 0, g_iniPath.c_str()) != 0) ? 1 : 0;
    LoadMouseClipMargin();
    std::vector<wchar_t> buf(32768);
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"ClientPath", L"", buf.data(), (DWORD)buf.size(), g_iniPath.c_str());
    SetCachedPath(buf.data());
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"CpuAffinityMask", L"0", buf.data(), 64, g_iniPath.c_str());
    g_cfgAffMask = StrToU64(buf.data());
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"CpuTopology", L"", buf.data(), 512, g_iniPath.c_str());
    if (g_cfgAffMask != 0 && g_topoSig != buf.data()) {   // 設定檔是在不同的 CPU / 核心配置下存的：親和性不能直接沿用
        g_cfgAffMask = 0;
        g_affReset = true;
    }
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"Language", L"auto", buf.data(), 32, g_iniPath.c_str());
    g_langSetting = LangFromName(buf.data());
    LoadOverlaySettings();
    ImgLoadSettings();
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"ClientArgs", L"", buf.data(), (DWORD)buf.size(), g_iniPath.c_str());
    {
        std::wstring raw = buf.data();
        std::wstring clean = StripLoginArgs(raw);
        {
            std::lock_guard<std::mutex> lk(g_pathMtx);
            g_cachedArgs = clean;
        }
        if (clean != raw) SaveString(L"ClientArgs", clean);   // 設定檔裡若已有登入參數，立刻清除
    }
}

static void SetCfg(std::atomic<int>& v, const wchar_t* key, int val) {
    v = val;
    SaveInt(key, val);
}

static void SetMode(int m) {
    g_mode = m;
    SaveInt(L"CpuMode", m);
    WakeEngine();
}

