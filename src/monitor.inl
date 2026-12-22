// ClientManager 模組：效能監控 (取樣執行緒 / FPS / PDH / 延遲 / 疊加視窗)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ===========================================================================
//  效能監控 (疊加視窗)：取樣執行緒 / FPS (ETW) / 繪製 / 選單
// ===========================================================================
struct OvSample {
    bool game;
    bool cpuOk, ghzOk, ramOk, gpuOk, vramOk, vramMbOk, fpsOk, latOk;
    double cpu, ghz, ramPct, ramMb, gpu, vramPct, vramMb, fps, lat;
};

// 等同 PROCESS_MEMORY_COUNTERS_EX2：PrivateWorkingSetSize 就是工作管理員「記憶體」欄位的「私有工作集」
struct PmcEx2 {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
    SIZE_T PrivateUsage;
    SIZE_T PrivateWorkingSetSize;
    ULONG64 SharedCommitUsage;
};

static std::mutex g_ovMtx;
static OvSample g_ovSample;
static std::thread g_monThread;
static std::atomic<bool> g_monRun(true);
static std::map<unsigned long long, unsigned long long> g_adapterVram;   // 顯示卡 LUID -> 專用顯示記憶體 (bytes)
static std::wstring g_ovLastSig;
static bool g_ovPosDirty = true;

static ULONGLONG FtToU64(const FILETIME& f) {
    return ((ULONGLONG)f.dwHighDateTime << 32) | (ULONGLONG)f.dwLowDateTime;
}

// ---------------------------------------------------------------------------
//  顯示卡專用顯示記憶體總量 (DXGI)
// ---------------------------------------------------------------------------
static void InitAdapterVram() {
    IDXGIFactory1* f = NULL;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f)) || !f) return;
    for (UINT i = 0;; ++i) {
        IDXGIAdapter1* a = NULL;
        if (f->EnumAdapters1(i, &a) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 d;
        if (SUCCEEDED(a->GetDesc1(&d))) {
            unsigned long long key = ((unsigned long long)(unsigned int)d.AdapterLuid.HighPart << 32) | (unsigned long long)d.AdapterLuid.LowPart;
            g_adapterVram[key] = (unsigned long long)d.DedicatedVideoMemory;
        }
        a->Release();
    }
    f->Release();
}

// ---------------------------------------------------------------------------
//  效能計數器 (PDH)：CPU 時脈 / GPU 使用率 / 專用顯示記憶體
// ---------------------------------------------------------------------------
struct PdhResult {
    bool sysOk;
    double sysUtil, sysTime;   // 診斷用：整體 CPU 的 % Processor Utility / % Processor Time
    bool ghzOk;
    double ghz;
    bool gpuOk;
    double gpu;
    bool vramOk;
    double vramBytes;
    bool luidOk;
    unsigned long long luid;
};

typedef std::vector<std::pair<std::wstring, double> > CounterArray;

static bool ReadCounterArray(PDH_HCOUNTER h, CounterArray& out) {
    DWORD size = 0, count = 0;
    PDH_STATUS st = PdhGetFormattedCounterArrayW(h, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, NULL);
    if (st == PDH_CSTATUS_NO_INSTANCE || st == PDH_NO_DATA) return true;   // 沒有任何符合的實例
    if (st != PDH_MORE_DATA) return false;
    std::vector<BYTE> buf(size);
    PDH_FMT_COUNTERVALUE_ITEM_W* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
    st = PdhGetFormattedCounterArrayW(h, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items);
    if (st != ERROR_SUCCESS) return false;
    for (DWORD i = 0; i < count; ++i) {
        DWORD cs = items[i].FmtValue.CStatus;
        if (cs == PDH_CSTATUS_VALID_DATA || cs == PDH_CSTATUS_NEW_DATA)
            out.push_back(std::make_pair(std::wstring(items[i].szName), items[i].FmtValue.doubleValue));
    }
    return true;
}

static bool ParseLuid(const std::wstring& name, unsigned long long* key) {
    size_t p = name.find(L"luid_0x");
    if (p == std::wstring::npos) return false;
    wchar_t* end = NULL;
    unsigned long hi = wcstoul(name.c_str() + p + 7, &end, 16);
    if (!end || wcsncmp(end, L"_0x", 3) != 0) return false;
    unsigned long lo = wcstoul(end + 3, NULL, 16);
    *key = ((unsigned long long)hi << 32) | (unsigned long long)lo;
    return true;
}

// 每次取樣建立一個新的查詢 (GPU 的計數器實例會隨行程變動)，連續收集兩次才能算出速率
static void PdhSampleAll(DWORD pid, unsigned long long aff, bool wantGhz, bool wantGpu, bool wantVram, bool wantSys, PdhResult& r) {
    ZeroMemory(&r, sizeof(r));
    PDH_HQUERY q = NULL;
    if (PdhOpenQueryW(NULL, 0, &q) != ERROR_SUCCESS) return;
    PDH_HCOUNTER hPerf = NULL, hFreq = NULL, hGpu = NULL, hMem = NULL, hSysU = NULL, hSysT = NULL;
    wchar_t path[256];
    if (wantSys) {   // 整體 CPU 的 Utility / Time (「估算」算法與診斷用)
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Utility", 0, &hSysU) != ERROR_SUCCESS) hSysU = NULL;
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Time", 0, &hSysT) != ERROR_SUCCESS) hSysT = NULL;
    }
    if (wantGhz) {
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(*)\\% Processor Performance", 0, &hPerf) != ERROR_SUCCESS) hPerf = NULL;
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(*)\\Processor Frequency", 0, &hFreq) != ERROR_SUCCESS) hFreq = NULL;
    }
    if (wantGpu) {
        wsprintfW(path, L"\\GPU Engine(pid_%lu_*)\\Utilization Percentage", (unsigned long)pid);
        if (PdhAddEnglishCounterW(q, path, 0, &hGpu) != ERROR_SUCCESS) hGpu = NULL;
    }
    if (wantVram) {
        wsprintfW(path, L"\\GPU Process Memory(pid_%lu_*)\\Dedicated Usage", (unsigned long)pid);
        if (PdhAddEnglishCounterW(q, path, 0, &hMem) != ERROR_SUCCESS) hMem = NULL;
    }
    PdhCollectQueryData(q);
    if (hPerf || hGpu || hSysU) {
        Sleep(200);
        PdhCollectQueryData(q);
    }
    if (hSysU || hSysT) {
        PDH_FMT_COUNTERVALUE fv2;
        DWORD ty2 = 0;
        bool suOk = false, stOk = false;
        if (hSysU && PdhGetFormattedCounterValue(hSysU, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &ty2, &fv2) == ERROR_SUCCESS) {
            r.sysUtil = fv2.doubleValue;
            suOk = true;
        }
        if (hSysT && PdhGetFormattedCounterValue(hSysT, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &ty2, &fv2) == ERROR_SUCCESS) {
            r.sysTime = fv2.doubleValue;
            stOk = true;
        }
        r.sysOk = suOk && stOk;
    }
    if (hPerf && hFreq) {
        CounterArray perf, freq;
        if (ReadCounterArray(hPerf, perf) && ReadCounterArray(hFreq, freq)) {
            std::map<std::wstring, double> fm(freq.begin(), freq.end());
            double sum = 0;
            int n = 0;
            for (size_t i = 0; i < perf.size(); ++i) {
                const std::wstring& nm = perf[i].first;
                size_t comma = nm.find(L',');
                if (comma == std::wstring::npos || nm.find(L'_') != std::wstring::npos) continue;   // 略過 _Total
                int idx = _wtoi(nm.c_str() + comma + 1);
                if (idx < 0 || idx >= 64 || !((aff >> idx) & 1)) continue;   // 只算遊戲可使用的核心
                std::map<std::wstring, double>::iterator it = fm.find(nm);
                if (it == fm.end()) continue;
                sum += it->second * perf[i].second / 100.0;   // 額定頻率 (MHz) x 效能百分比
                ++n;
            }
            if (n) {
                r.ghz = sum / n / 1000.0;
                r.ghzOk = true;
            }
        }
    }
    if (hGpu) {
        CounterArray a;
        if (ReadCounterArray(hGpu, a)) {
            double mx = 0;   // 同工作管理員：取各引擎中最高的
            for (size_t i = 0; i < a.size(); ++i) mx = std::max(mx, a[i].second);
            r.gpu = mx;
            r.gpuOk = true;
        }
    }
    if (hMem) {
        CounterArray a;
        if (ReadCounterArray(hMem, a)) {
            double best = 0;
            for (size_t i = 0; i < a.size(); ++i) {
                if (a[i].second >= best) {
                    best = a[i].second;
                    r.luidOk = ParseLuid(a[i].first, &r.luid);
                }
            }
            r.vramBytes = best;
            r.vramOk = true;
        }
    }
    PdhCloseQuery(q);
}

// ---------------------------------------------------------------------------
//  FPS：ETW (事件追蹤) 監聽 Present 事件，與 PresentMon 相同的來源
//  目前支援：Direct3D 9 (Microsoft-Windows-D3D9) 與 DXGI (Direct3D 10 / 11 / 12)
//  預留：DXVK (Vulkan) 需要再加入 DxgKrnl 的呈現事件，等實際換成 DXVK 時在你的機器上驗證後補上
// ---------------------------------------------------------------------------
static const GUID kGuidD3D9 = { 0x783ACA0A, 0x790E, 0x4D7F, { 0x84, 0x51, 0xAA, 0x85, 0x05, 0x11, 0xC6, 0xB9 } };
static const GUID kGuidDXGI = { 0xCA11C036, 0x0102, 0x4A2D, { 0xA6, 0xAD, 0xF0, 0x3C, 0xFE, 0xD5, 0xD3, 0xC9 } };
static const wchar_t kEtwName[] = L"ClientManagerFpsSession";
static TRACEHANDLE g_etwSession = 0;
static std::thread g_etwThread;
static std::atomic<unsigned long long> g_fpsD3d9(0);
static std::atomic<unsigned long long> g_fpsDxgi(0);
static std::mutex g_etwDbgMtx;
static std::map<unsigned long long, unsigned long long> g_etwSeen;   // 診斷用：(提供者 << 32 | 事件編號) -> 次數

static void WINAPI EtwCallback(PEVENT_RECORD r) {
    if (r->EventHeader.ProcessId != g_fpsPid) return;
    USHORT id = r->EventHeader.EventDescriptor.Id;
    int prov = 0;
    if (IsEqualGUID(r->EventHeader.ProviderId, kGuidD3D9)) {
        prov = 1;
        if (id == 1) g_fpsD3d9++;    // D3D9 Present 開始
    } else if (IsEqualGUID(r->EventHeader.ProviderId, kGuidDXGI)) {
        prov = 2;
        if (id == 42) g_fpsDxgi++;   // DXGI Present 開始
    }
    if (g_ovDebug && prov) {
        std::lock_guard<std::mutex> lk(g_etwDbgMtx);
        g_etwSeen[((unsigned long long)prov << 32) | (unsigned long long)id]++;
    }
}

static void FillTraceProps(std::vector<BYTE>& buf) {
    ZeroMemory(buf.data(), buf.size());
    EVENT_TRACE_PROPERTIES* p = (EVENT_TRACE_PROPERTIES*)buf.data();
    p->Wnode.BufferSize = (ULONG)buf.size();
    p->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    p->Wnode.ClientContext = 1;   // 使用 QPC 時間戳
    p->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    p->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
}

static bool StartFps() {
    if (g_etwThread.joinable()) return true;
    std::vector<BYTE> buf(sizeof(EVENT_TRACE_PROPERTIES) + sizeof(kEtwName));
    FillTraceProps(buf);
    ULONG st = StartTraceW(&g_etwSession, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data());
    if (st == ERROR_ALREADY_EXISTS) {   // 上次異常結束留下的 session：先停掉再重建
        FillTraceProps(buf);
        ControlTraceW(0, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data(), EVENT_TRACE_CONTROL_STOP);
        FillTraceProps(buf);
        st = StartTraceW(&g_etwSession, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data());
    }
    if (st != ERROR_SUCCESS) {
        g_etwSession = 0;
        return false;
    }
    EnableTraceEx2(g_etwSession, &kGuidD3D9, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, 0xFFFFFFFFFFFFFFFFULL, 0, 0, NULL);
    EnableTraceEx2(g_etwSession, &kGuidDXGI, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, 0xFFFFFFFFFFFFFFFFULL, 0, 0, NULL);
    g_etwThread = std::thread([]() {
        EVENT_TRACE_LOGFILEW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.LoggerName = (LPWSTR)kEtwName;
        lf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD | PROCESS_TRACE_MODE_RAW_TIMESTAMP;
        lf.EventRecordCallback = EtwCallback;
        TRACEHANDLE h = OpenTraceW(&lf);
        if (h == INVALID_PROCESSTRACE_HANDLE) return;
        ProcessTrace(&h, 1, NULL, NULL);
        CloseTrace(h);
    });
    return true;
}

static void StopFps() {
    if (g_etwSession) {
        std::vector<BYTE> buf(sizeof(EVENT_TRACE_PROPERTIES) + sizeof(kEtwName));
        FillTraceProps(buf);
        ControlTraceW(g_etwSession, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data(), EVENT_TRACE_CONTROL_STOP);
        g_etwSession = 0;
    }
    if (g_etwThread.joinable()) g_etwThread.join();
}

static void UpdateFpsSession() {
    if (g_ovEnabled && g_ovFps) StartFps();
    else StopFps();
}

// 診斷：在監控設定視窗勾選「診斷記錄」時統計收到的事件，顯示在視窗的記錄區塊 (不寫入檔案)，用來確認 FPS 的事件編號
static std::mutex g_dbgMtx;
static std::string g_cpuDbg;   // CPU / PDH 診斷 (監控執行緒寫入，設定視窗讀取)
static std::string g_latDbg;   // 網路延遲診斷
static std::vector<std::string> g_mkDbgLines;   // 滑鼠鍵診斷：最近的按鍵事件 (只在 UI 執行緒讀寫，最多 60 行，不寫入檔案)

// 目前的診斷記錄 (不寫入檔案，只顯示在監控設定視窗，可按「複製」)
static std::wstring BuildDebugText() {
    std::string out;
    {
        std::lock_guard<std::mutex> lk(g_dbgMtx);
        out += g_cpuDbg;
        out += g_latDbg;
    }
    if (!g_mkDbgLines.empty()) {   // 滑鼠鍵診斷 (設定：滑鼠鍵 (輸入方式) > 記錄按鍵事件)
        out += "mouse keys: recent key events\r\n";
        for (size_t i = 0; i < g_mkDbgLines.size(); ++i) out += "  " + g_mkDbgLines[i] + "\r\n";
    }
    if (!g_clipDbg.empty()) {   // 滑鼠範圍限制：遊戲最後一次為前景時的判斷細節 (這個函式只在 UI 執行緒呼叫)
        char b[96];
        snprintf(b, sizeof(b), "  (state when the game was last in the foreground, %llu s ago)\r\n", (unsigned long long)((GetTickCount64() - g_clipDbgTick) / 1000));
        out += g_clipDbg + b;
    }
    {
        std::lock_guard<std::mutex> lk(g_etwDbgMtx);
        if (!g_etwSeen.empty()) out += "fps: ETW events seen\r\n";
        for (std::map<unsigned long long, unsigned long long>::iterator it = g_etwSeen.begin(); it != g_etwSeen.end(); ++it) {
            char b[128];
            snprintf(b, sizeof(b), "  provider=%s eventId=%u count=%llu\r\n", (it->first >> 32) == 1 ? "D3D9" : "DXGI",
                     (unsigned)(it->first & 0xFFFFFFFF), it->second);
            out += b;
        }
    }
    if (out.empty()) return L"(no data yet - enable the monitor and run the game)\r\n";
    std::wstring w;
    for (size_t i = 0; i < out.size(); ++i) w += (wchar_t)(unsigned char)out[i];
    return w;
}

// ---------------------------------------------------------------------------
//  取樣執行緒：只取樣「有勾選」的項目；沒有啟用監控或遊戲沒開時完全休眠
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
//  CPU 週期數 (週期法)：使用率 = 行程的 CPU 週期增量 / (經過時間 x 邏輯核心數 x CPU 額定頻率)
// ---------------------------------------------------------------------------
typedef BOOL (WINAPI* pfnQueryProcessCycleTime)(HANDLE, PULONG64);

static DWORD ReadNominalMhz() {
    DWORD v = 0, sz = sizeof(v);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, NULL, &v, &sz) == ERROR_SUCCESS) return v;
    return 0;
}

// ---------------------------------------------------------------------------
//  網路延遲：同資源監視器「TCP 連線」的延遲 (TCP 延伸統計的平滑往返時間)
//  只看遊戲行程的連線，排除連接埠 80 / 443 與聊天伺服器 (chatip / chatport)；
//  已登入分流後取連接埠 >= 11000 的連線，登入畫面 (尚未分流) 則使用啟動參數的 logip / logport
// ---------------------------------------------------------------------------
static std::set<unsigned long long> g_estatsOn;   // 監控執行緒專用：已開啟延伸統計的連線

static std::wstring ArgValue(const std::wstring& args, const std::wstring& key) {
    size_t pos = 0;
    while ((pos = args.find(key, pos)) != std::wstring::npos) {
        if (pos == 0 || args[pos - 1] == L' ') {
            size_t b = pos + key.size();
            size_t e = args.find(L' ', b);
            return args.substr(b, e == std::wstring::npos ? std::wstring::npos : e - b);
        }
        pos += key.size();
    }
    return L"";
}

static DWORD ParseIpv4(const std::wstring& s) {
    unsigned part[4] = { 0, 0, 0, 0 };
    int idx = 0;
    bool any = false;
    for (size_t i = 0; i < s.size(); ++i) {
        wchar_t c = s[i];
        if (c >= L'0' && c <= L'9') {
            part[idx] = part[idx] * 10 + (unsigned)(c - L'0');
            any = true;
            if (part[idx] > 255) return 0;
        } else if (c == L'.' && any && idx < 3) {
            ++idx;
            any = false;
        } else {
            return 0;
        }
    }
    if (idx != 3 || !any) return 0;
    return part[0] | (part[1] << 8) | (part[2] << 16) | (part[3] << 24);   // 與 TCP 表一致 (網路位元組順序)
}

struct TcpCand {
    MIB_TCPROW row;
    int rport;
    int tag;   // 0 = 其他、1 = 網頁 (80 / 443)、2 = 聊天、3 = 登入、4 = 遊戲 (連接埠 >= 11000)
};

static bool ReadTcpRtt(MIB_TCPROW row, TCP_ESTATS_PATH_ROD_v0* rod) {
    unsigned long long key = ((unsigned long long)row.dwRemoteAddr << 32) | ((unsigned long long)(row.dwRemotePort & 0xFFFF) << 16) | (unsigned long long)(row.dwLocalPort & 0xFFFF);
    if (g_estatsOn.find(key) == g_estatsOn.end()) {
        TCP_ESTATS_PATH_RW_v0 rw;
        rw.EnableCollection = TRUE;
        if (SetPerTcpConnectionEStats(&row, TcpConnectionEstatsPath, (PUCHAR)&rw, 0, sizeof(rw), 0) != NO_ERROR) return false;
        g_estatsOn.insert(key);
    }
    ZeroMemory(rod, sizeof(*rod));
    return GetPerTcpConnectionEStats(&row, TcpConnectionEstatsPath, NULL, 0, 0, NULL, 0, 0, (PUCHAR)rod, 0, sizeof(*rod)) == NO_ERROR;
}

static bool SampleLatency(DWORD pid, const std::wstring& args, DWORD* outMs, std::string* dbg) {
    ULONG size = 0;
    GetExtendedTcpTable(NULL, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0);
    if (size == 0) return false;
    std::vector<BYTE> buf(size + 1024);
    ULONG sz2 = (ULONG)buf.size();
    PMIB_TCPTABLE_OWNER_PID tbl = (PMIB_TCPTABLE_OWNER_PID)buf.data();
    if (GetExtendedTcpTable(tbl, &sz2, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) != NO_ERROR) return false;
    DWORD chatIp = ParseIpv4(ArgValue(args, L"chatip:"));
    int chatPort = _wtoi(ArgValue(args, L"chatport:").c_str());
    DWORD logIp = ParseIpv4(ArgValue(args, L"logip:"));
    int logPort = _wtoi(ArgValue(args, L"logport:").c_str());
    std::vector<TcpCand> cands;
    for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
        const MIB_TCPROW_OWNER_PID& r = tbl->table[i];
        if (r.dwOwningPid != pid || r.dwState != MIB_TCP_STATE_ESTAB) continue;
        TcpCand c;
        ZeroMemory(&c, sizeof(c));
        c.row.dwState = r.dwState;
        c.row.dwLocalAddr = r.dwLocalAddr;
        c.row.dwLocalPort = r.dwLocalPort;
        c.row.dwRemoteAddr = r.dwRemoteAddr;
        c.row.dwRemotePort = r.dwRemotePort;
        c.rport = (int)(((r.dwRemotePort & 0xFF) << 8) | ((r.dwRemotePort >> 8) & 0xFF));
        if (c.rport == 80 || c.rport == 443) c.tag = 1;
        else if (chatPort && c.rport == chatPort && r.dwRemoteAddr == chatIp) c.tag = 2;
        else if (logPort && c.rport == logPort && r.dwRemoteAddr == logIp) c.tag = 3;
        else if (c.rport >= 11000) c.tag = 4;
        else c.tag = 0;
        cands.push_back(c);
    }
    int pick = -1;   // 已分流：第一條連接埠 >= 11000 的連線；登入畫面：登入伺服器的連線
    for (size_t i = 0; i < cands.size() && pick < 0; ++i) if (cands[i].tag == 4) pick = (int)i;
    for (size_t i = 0; i < cands.size() && pick < 0; ++i) if (cands[i].tag == 3) pick = (int)i;
    bool ok = false;
    if (pick >= 0) {
        TCP_ESTATS_PATH_ROD_v0 rod;
        if (ReadTcpRtt(cands[pick].row, &rod) && rod.CountRtt != 0) {   // CountRtt = 0：還沒有量到往返時間
            // 取樣方式 (OvLatencyMethod)：0 = 最近一次樣本值 (預設)，1 = 平滑往返時間；另一個值為 0 時互相替代
            DWORD v = (g_ovLatMethod == 1) ? rod.SmoothedRtt : rod.SampleRtt;
            if (v == 0) v = (g_ovLatMethod == 1) ? rod.SampleRtt : rod.SmoothedRtt;
            *outMs = v;
            ok = true;
        }
    }
    if (dbg) {   // 診斷：列出遊戲行程的所有連線與各自的往返時間
        static const char* const kTag[5] = { "other", "web", "chat", "login", "game" };
        std::string out = std::string("latency: ESTABLISHED connections of the game process (shown value of the picked one = ") +
                          (g_ovLatMethod == 1 ? "smoothed RTT" : "latest sample") + ")\r\n";
        char b[256];
        snprintf(b, sizeof(b), "  args: chat=%lu.%lu.%lu.%lu:%d login=%lu.%lu.%lu.%lu:%d\r\n",
                 (unsigned long)(chatIp & 255), (unsigned long)((chatIp >> 8) & 255), (unsigned long)((chatIp >> 16) & 255), (unsigned long)((chatIp >> 24) & 255), chatPort,
                 (unsigned long)(logIp & 255), (unsigned long)((logIp >> 8) & 255), (unsigned long)((logIp >> 16) & 255), (unsigned long)((logIp >> 24) & 255), logPort);
        out += b;
        for (size_t i = 0; i < cands.size(); ++i) {
            const TcpCand& c = cands[i];
            DWORD a = c.row.dwRemoteAddr;
            TCP_ESTATS_PATH_ROD_v0 rod;
            bool have = ReadTcpRtt(c.row, &rod);
            if (have) {
                snprintf(b, sizeof(b), "  %s%lu.%lu.%lu.%lu:%d [%s] smoothed=%lu sample=%lu min=%lu max=%lu count=%lu\r\n", (int)i == pick ? "-> " : "   ",
                         (unsigned long)(a & 255), (unsigned long)((a >> 8) & 255), (unsigned long)((a >> 16) & 255), (unsigned long)((a >> 24) & 255),
                         c.rport, kTag[c.tag], (unsigned long)rod.SmoothedRtt, (unsigned long)rod.SampleRtt, (unsigned long)rod.MinRtt, (unsigned long)rod.MaxRtt, (unsigned long)rod.CountRtt);
            } else {
                snprintf(b, sizeof(b), "  %s%lu.%lu.%lu.%lu:%d [%s] (no RTT statistics)\r\n", (int)i == pick ? "-> " : "   ",
                         (unsigned long)(a & 255), (unsigned long)((a >> 8) & 255), (unsigned long)((a >> 16) & 255), (unsigned long)((a >> 24) & 255), c.rport, kTag[c.tag]);
            }
            out += b;
        }
        if (cands.empty()) out += "  (no connections)\r\n";
        *dbg = out;
    }
    return ok;
}

static void PostOverlaySample(const OvSample& s) {
    {
        std::lock_guard<std::mutex> lk(g_ovMtx);
        g_ovSample = s;
    }
    if (g_hWnd) PostMessageW(g_hWnd, WM_UI_OVERLAY, 0, 0);
}

static void MonitorThread() {
    DWORD curPid = 0;
    HANDLE hProc = NULL;
    ULONGLONG lastProc = 0, lastWall = 0;
    bool cpuPrimed = false;
    ULONG64 lastCyc = 0;
    ULONGLONG lastWallC = 0;
    bool cycPrimed = false;
    pfnQueryProcessCycleTime fnCycle = (pfnQueryProcessCycleTime)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "QueryProcessCycleTime");
    DWORD nominalMhz = ReadNominalMhz();
    unsigned long long lastD3d9 = 0, lastDxgi = 0;
    ULONGLONG lastFpsTick = 0;
    bool fpsSeen = false;
    bool lastFpsOk = false;
    double lastFps = 0;
    bool adaptersInit = false;
    bool lastWasNone = false;
    OvSample none;
    ZeroMemory(&none, sizeof(none));
    while (g_monRun) {
        DWORD pid = g_gamePid;
        if ((!g_ovEnabled && !g_ovDebug) || pid == 0) {
            if (hProc) {
                CloseHandle(hProc);
                hProc = NULL;
            }
            curPid = 0;
            if (!lastWasNone) {
                PostOverlaySample(none);
                lastWasNone = true;
            }
            WaitForSingleObject(g_monWake, INFINITE);
            continue;
        }
        lastWasNone = false;
        if (pid != curPid) {
            if (hProc) CloseHandle(hProc);
            hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
            if (!hProc) hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            curPid = pid;
            cpuPrimed = false;
            cycPrimed = false;
            g_estatsOn.clear();
            lastD3d9 = lastDxgi = 0;
            g_fpsD3d9 = 0;
            g_fpsDxgi = 0;
            fpsSeen = false;
            lastFpsOk = false;
            lastFpsTick = GetTickCount64();
        }
        ULONGLONG t0 = GetTickCount64();
        OvSample s;
        ZeroMemory(&s, sizeof(s));
        s.game = true;

        // CPU 使用率 (以全部邏輯核心為 100%)。算法 (ini 的 OvCpuMethod)：
        //   0 = 週期法 (預設)：行程 CPU 週期數增量 / (經過時間 x 邏輯核心數 x CPU 額定頻率)
        //   1 = 時間法：行程 CPU 時間增量 / (經過時間 x 邏輯核心數)
        //   2 = 估算：時間法 x (整體 % Processor Utility / 整體 % Processor Time)
        // 每種算法都量測，某種算法取不到資料時才有資料可以退回
        DWORD ncpuAll = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        if (ncpuAll == 0) ncpuAll = 1;
        bool cycOk = false, timeOk = false, pdhSysOk = false;
        double cycPct = 0, timePct = 0, pdhSysU = 0, pdhSysT = 0;
        if (hProc && (g_ovCpu || g_ovDebug)) {
            FILETIME nowFt;
            GetSystemTimeAsFileTime(&nowFt);
            ULONGLONG wall = FtToU64(nowFt);
            ULONG64 cyc = 0;
            if (fnCycle && nominalMhz > 0 && fnCycle(hProc, &cyc)) {
                if (cycPrimed && wall > lastWallC) {
                    double dt = (double)(wall - lastWallC) / 1.0e7;
                    double capacity = dt * (double)ncpuAll * (double)nominalMhz * 1.0e6;
                    cycPct = (double)(cyc - lastCyc) * 100.0 / capacity;
                    cycOk = true;
                }
                lastCyc = cyc;
                lastWallC = wall;
                cycPrimed = true;
            }
            FILETIME c, e, k, u;
            if (GetProcessTimes(hProc, &c, &e, &k, &u)) {
                ULONGLONG proc = FtToU64(k) + FtToU64(u);
                if (cpuPrimed && wall > lastWall) {
                    timePct = (double)(proc - lastProc) * 100.0 / ((double)(wall - lastWall) * (double)ncpuAll);
                    timeOk = true;
                }
                lastProc = proc;
                lastWall = wall;
                cpuPrimed = true;
            }
        }

        // RAM：私有工作集，與工作管理員相同；比例以全部實體記憶體為基準
        if (hProc && g_ovRam) {
            PmcEx2 pm;
            ZeroMemory(&pm, sizeof(pm));
            pm.cb = sizeof(pm);
            MEMORYSTATUSEX ms;
            ZeroMemory(&ms, sizeof(ms));
            ms.dwLength = sizeof(ms);
            if (GetProcessMemoryInfo(hProc, (PROCESS_MEMORY_COUNTERS*)&pm, sizeof(pm)) && pm.PrivateWorkingSetSize > 0 &&
                GlobalMemoryStatusEx(&ms) && ms.ullTotalPhys > 0) {
                s.ramMb = (double)pm.PrivateWorkingSetSize / 1048576.0;
                s.ramPct = (double)pm.PrivateWorkingSetSize * 100.0 / (double)ms.ullTotalPhys;
                s.ramOk = true;
            }
        }

        // CPU 時脈 / GPU 使用率 / 專用顯示記憶體：效能計數器
        bool wantGhz = g_ovCpu && g_ovCpuGhz;
        bool wantGpu = g_ovGpu;
        bool wantVram = g_ovVram;
        bool wantSysPdh = (g_ovCpu && g_ovCpuMethod == 2) || g_ovDebug;   // 估算算法與診斷用
        if (wantGhz || wantGpu || wantVram || wantSysPdh) {
            if (wantVram && !adaptersInit) {
                InitAdapterVram();
                adaptersInit = true;
            }
            unsigned long long aff = (unsigned long long)g_maskAll;
            DWORD_PTR pm = 0, sm = 0;
            if (hProc && GetProcessAffinityMask(hProc, &pm, &sm) && pm) aff = (unsigned long long)pm;
            PdhResult r;
            PdhSampleAll(pid, aff, wantGhz, wantGpu, wantVram, wantSysPdh, r);
            pdhSysOk = r.sysOk;
            pdhSysU = r.sysUtil;
            pdhSysT = r.sysTime;
            s.ghzOk = r.ghzOk;
            s.ghz = r.ghz;
            s.gpuOk = r.gpuOk;
            s.gpu = r.gpu;
            if (r.vramOk) {
                s.vramMb = r.vramBytes / 1048576.0;
                s.vramMbOk = true;
                if (r.luidOk) {
                    std::map<unsigned long long, unsigned long long>::iterator it = g_adapterVram.find(r.luid);
                    if (it != g_adapterVram.end() && it->second >= (256ULL << 20)) {   // 內顯沒有專用顯示記憶體：比例顯示 --
                        s.vramPct = r.vramBytes * 100.0 / (double)it->second;
                        s.vramOk = true;
                    }
                }
            }
        }

        if (g_ovDebug) {
            char b[512];
            snprintf(b, sizeof(b), "cpu: method=%d  cycles=%s %.2f%%  time=%s %.2f%%  nominalMHz=%lu logicalCPUs=%lu\r\n",
                     (int)g_ovCpuMethod, cycOk ? "ok" : "n/a", cycPct, timeOk ? "ok" : "n/a", timePct,
                     (unsigned long)nominalMhz, (unsigned long)ncpuAll);
            std::string line = b;
            snprintf(b, sizeof(b), "cpu: system(_Total) utility=%s%.2f%% time=%s%.2f%%\r\n", pdhSysOk ? "" : "n/a ", pdhSysU, pdhSysOk ? "" : "n/a ", pdhSysT);
            line += b;
            if (pdhSysOk && pdhSysT > 0.0 && timeOk) {
                snprintf(b, sizeof(b), "cpu: estimate = process time%% x system utility / system time = %.2f%%\r\n", timePct * pdhSysU / pdhSysT);
                line += b;
            }
            std::lock_guard<std::mutex> lk(g_dbgMtx);
            g_cpuDbg = line;
        }

        // 依選定的算法採用 CPU 使用率 (取不到時依序退回：週期法 -> 時間法)
        if (g_ovCpu) {
            int method = g_ovCpuMethod;
            bool done = false;
            double v = 0;
            if (method == 2 && pdhSysOk && timeOk) {   // 估算：行程時間 x (系統 Utility / 系統 Time)
                double ratio = (pdhSysT > 0.5) ? pdhSysU / pdhSysT : 1.0;
                v = timePct * std::max(0.2, std::min(5.0, ratio));
                done = true;
            }
            if (!done && method != 1 && cycOk) { v = cycPct; done = true; }
            if (!done && timeOk) { v = timePct; done = true; }
            if (done) {
                s.cpu = std::max(0.0, std::min(100.0, v));
                s.cpuOk = true;
            }
        }

        // FPS：兩次取樣之間收到的 Present 事件數 / 經過時間
        if (g_ovFps) {
            ULONGLONG now = GetTickCount64();
            unsigned long long d9 = g_fpsD3d9, dx = g_fpsDxgi;
            double dt = (double)(now - lastFpsTick) / 1000.0;
            if (dt >= 0.2) {
                unsigned long long n9 = d9 - lastD3d9, nx = dx - lastDxgi;
                unsigned long long n = n9 ? n9 : nx;
                if (n) fpsSeen = true;
                if (fpsSeen) {
                    lastFps = (double)n / dt;
                    lastFpsOk = true;
                }
                lastD3d9 = d9;
                lastDxgi = dx;
                lastFpsTick = now;
            }
            s.fps = lastFps;
            s.fpsOk = lastFpsOk;
        }

        // 網路延遲：只在顯示該項目時才查詢連線表
        if (g_ovLatency || g_ovDebug) {
            DWORD ms = 0;
            std::string latDbg;
            if (SampleLatency(pid, GetCachedArgs(), &ms, g_ovDebug ? &latDbg : NULL)) {
                s.lat = (double)ms;
                s.latOk = true;
            }
            if (g_ovDebug) {
                std::lock_guard<std::mutex> lk(g_dbgMtx);
                g_latDbg = latDbg.empty() ? std::string("latency: (no data)\r\n") : latDbg;
            }
        }

        PostOverlaySample(s);

        ULONGLONG el = GetTickCount64() - t0;
        ULONGLONG iv = (ULONGLONG)(int)g_ovIntervalMs;
        DWORD wait = (el >= iv) ? 50 : (DWORD)(iv - el);
        WaitForSingleObject(g_monWake, wait);
    }
    if (hProc) CloseHandle(hProc);
}

// ---------------------------------------------------------------------------
//  顯示文字
// ---------------------------------------------------------------------------
static std::wstring Thousands(unsigned long v) {
    wchar_t b[32];
    wsprintfW(b, L"%lu", v);
    std::wstring s = b, r;
    int n = (int)s.size();
    for (int i = 0; i < n; ++i) {
        r += s[i];
        int rem = n - 1 - i;
        if (rem > 0 && rem % 3 == 0) r += L',';
    }
    return r;
}

static std::wstring FmtPct(double v) {
    int tenths = (int)(v * 10.0 + 0.5);   // 以 0.1% 為單位四捨五入
    wchar_t b[32];
    if (tenths % 10 == 0) wsprintfW(b, L"%d%%", tenths / 10);              // 整數：不顯示小數
    else wsprintfW(b, L"%d.%d%%", tenths / 10, tenths % 10);               // 非整數：顯示到小數第一位
    return b;
}

static std::wstring FmtGhz(double g) {
    int h = (int)(g * 100.0 + 0.5);
    wchar_t b[32];
    wsprintfW(b, L"%d.%02d GHz", h / 100, h % 100);
    return b;
}

static std::wstring FmtMb(double mb) {
    return Thousands((unsigned long)(mb + 0.5)) + L" MB";
}

// 「限制中」的標示：文字裡放這個佔位字元，RenderOverlay 會在這個位置畫出 ⚠ 符號 (大小與文字相同，與文字上下對齊)
static const wchar_t kOvWarnMark = (wchar_t)0xE000;
static bool ImgEnsureGdip();

// 在文字遮罩 (白字黑底) 上畫出 ⚠：圓角三角形 + 挖空的驚嘆號，用 GDI+ 抗鋸齒
static void DrawWarnMask(HDC dc, int x, int y, int w, int h, int type) {
	  if (type == 0) { // 實心樣式
        if (!ImgEnsureGdip()) return;
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float pw = std::max(1.2f, h * 0.12f);   // 加粗的線寬，讓三角形的角變圓
        Gdiplus::PointF tri[3] = { Gdiplus::PointF(x + w * 0.5f, y + pw * 0.5f), Gdiplus::PointF(x + w - pw * 0.5f, y + h - pw * 0.5f), Gdiplus::PointF(x + pw * 0.5f, y + h - pw * 0.5f) };
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), pw);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        g.FillPolygon(&white, tri, 3);
        g.DrawPolygon(&pen, tri, 3);
        Gdiplus::SolidBrush black(Gdiplus::Color(255, 0, 0, 0));
        float cx = x + w * 0.5f;
        g.FillRectangle(&black, cx - h * 0.065f, y + h * 0.38f, h * 0.13f, h * 0.28f);
        g.FillEllipse(&black, cx - h * 0.075f, y + h * 0.72f, h * 0.15f, h * 0.15f);
        g.Flush(Gdiplus::FlushIntentionSync);
    } else { // 空心樣式
        if (!ImgEnsureGdip()) return;
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float pw = std::max(1.2f, h * 0.12f);   // 外框線寬 (原本 0.12，空心後稍微細一點比較清爽)
        Gdiplus::PointF tri[3] = { Gdiplus::PointF(x + w * 0.5f, y + pw * 0.5f), Gdiplus::PointF(x + w - pw * 0.5f, y + h - pw * 0.5f), Gdiplus::PointF(x + pw * 0.5f, y + h - pw * 0.5f) };
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), pw);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&pen, tri, 3);   // 只畫外框，不再 FillPolygon
        float cx = x + w * 0.5f;
        g.FillRectangle(&white, cx - h * 0.055f, y + h * 0.40f, h * 0.11f, h * 0.24f);   // 驚嘆號的桿 (白色)
        g.FillEllipse(&white, cx - h * 0.065f, y + h * 0.69f, h * 0.13f, h * 0.13f);     // 驚嘆號的點 (白色)
        g.Flush(Gdiplus::FlushIntentionSync);
    }
}

static bool HasAnyOverlayItem() {
    return (g_ovCpu && (g_ovCpuPct || g_ovCpuGhz)) || (g_ovRam && (g_ovRamPct || g_ovRamMb)) || g_ovGpu ||
           (g_ovVram && (g_ovVramPct || g_ovVramMb)) || g_ovFps || g_ovLatency;
}

// 順序：CPU (限制中時在後面加註)、RAM、GPU、VRAM、FPS；標籤固定為英文
static void BuildOverlayLines(const OvSample& s, std::vector<std::wstring>& lines) {
    const std::wstring none = L"--";
    std::wstring txt[OVI_COUNT];
    if (g_ovCpu && (g_ovCpuPct || g_ovCpuGhz)) {
        std::wstring v;
        if (g_ovCpuPct) v += s.cpuOk ? FmtPct(s.cpu) : none;
        if (g_ovCpuPct && g_ovCpuGhz) v += L" / ";
        if (g_ovCpuGhz) v += s.ghzOk ? FmtGhz(s.ghz) : none;
        std::wstring it = L"CPU: " + v;
        if (g_throttleOn || g_monPreview) {   // 限制中 (設定視窗預覽時一律顯示，方便挑選樣式)
            if (g_ovLimitStyle == 0) it += L" " + std::wstring(T(S_OV_LIMITING));   // 以文字顯示：(限制中)
            else it += L" " + std::wstring(1, kOvWarnMark);                         // 以繪製的 ⚠ 符號顯示 (實心 / 空心)
        }
        txt[OVI_CPU] = it;
    }
    if (g_ovRam && (g_ovRamPct || g_ovRamMb)) {
        std::wstring v;
        if (g_ovRamPct) v += s.ramOk ? FmtPct(s.ramPct) : none;
        if (g_ovRamPct && g_ovRamMb) v += L" / ";
        if (g_ovRamMb) v += s.ramOk ? FmtMb(s.ramMb) : none;
        txt[OVI_RAM] = L"RAM: " + v;
    }
    if (g_ovGpu) txt[OVI_GPU] = L"GPU: " + (s.gpuOk ? FmtPct(s.gpu) : none);
    if (g_ovVram && (g_ovVramPct || g_ovVramMb)) {
        std::wstring v;
        if (g_ovVramPct) v += s.vramOk ? FmtPct(s.vramPct) : none;
        if (g_ovVramPct && g_ovVramMb) v += L" / ";
        if (g_ovVramMb) v += s.vramMbOk ? FmtMb(s.vramMb) : none;
        txt[OVI_VRAM] = L"VRAM: " + v;
    }
    if (g_ovFps) {
        wchar_t b[32];
        wsprintfW(b, L"%d", (int)(s.fps + 0.5));
        txt[OVI_FPS] = L"FPS: " + (s.fpsOk ? std::wstring(b) : none);
    }
    if (g_ovLatency) {
        wchar_t b[32];
        wsprintfW(b, L"%lu ms", (unsigned long)(s.lat + 0.5));
        txt[OVI_LAT] = L"Latency: " + (s.latOk ? std::wstring(b) : none);
    }
    std::vector<std::wstring> items;
    for (size_t k = 0; k < g_ovOrder.size(); ++k) {   // 依設定的順序排列
        int id = g_ovOrder[k];
        if (id >= 0 && id < OVI_COUNT && !txt[id].empty()) items.push_back(txt[id]);
    }
    if (items.empty()) return;
    if (g_ovLayout == 1) {
        // 分隔文字為空：只用一個空格分隔 (A B)；有文字時前後各一個空格 (A | B)
        std::wstring sep = g_ovSeparator.empty() ? std::wstring(L" ") : (L" " + g_ovSeparator + L" ");
        std::wstring all;
        for (size_t i = 0; i < items.size(); ++i) {
            if (i) all += sep;
            all += items[i];
        }
        lines.push_back(all);
    } else {
        lines = items;
    }
}

// ---------------------------------------------------------------------------
//  疊加視窗：置頂、不搶焦點、逐像素透明；未鎖定時可拖曳，鎖定時滑鼠穿透
// ---------------------------------------------------------------------------
typedef UINT (WINAPI* pfnGetDpiForWindow)(HWND);

static int OverlayDpi() {
    static pfnGetDpiForWindow fn = (pfnGetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && g_ovHwnd) {
        UINT d = fn(g_ovHwnd);
        if (d) return (int)d;
    }
    return 96;
}

struct MonEnum { std::wstring name; RECT rc; bool found; };

static BOOL CALLBACK MonEnumProc(HMONITOR hm, HDC, LPRECT, LPARAM lp) {
    MonEnum* e = (MonEnum*)lp;
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hm, (MONITORINFO*)&mi) && e->name == mi.szDevice) {
        e->rc = mi.rcMonitor;
        e->found = true;
        return FALSE;
    }
    return TRUE;
}

static RECT MonitorRectByName(const std::wstring& name) {
    MonEnum e;
    e.name = name;
    e.found = false;
    ZeroMemory(&e.rc, sizeof(e.rc));
    if (!name.empty()) EnumDisplayMonitors(NULL, NULL, MonEnumProc, (LPARAM)&e);
    if (e.found) return e.rc;
    POINT pt;
    pt.x = 0;
    pt.y = 0;
    HMONITOR hm = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(hm, &mi);
    return mi.rcMonitor;
}

// 螢幕不見 (拔掉) 時退回主螢幕，並確保視窗左上角在螢幕內
static POINT OverlayPos() {
    RECT rc = MonitorRectByName(g_ovMonitor);
    POINT p;
    LONG x = std::min<LONG>(rc.left + g_ovX, rc.right - 60);
    LONG y = std::min<LONG>(rc.top + g_ovY, rc.bottom - 30);
    p.x = std::max<LONG>(x, rc.left);
    p.y = std::max<LONG>(y, rc.top);
    return p;
}

static void SaveOverlayPos() {
    RECT wr;
    if (!g_ovHwnd || !GetWindowRect(g_ovHwnd, &wr)) return;
    HMONITOR hm = MonitorFromWindow(g_ovHwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hm, (MONITORINFO*)&mi)) return;
    g_ovMonitor = mi.szDevice;
    g_ovX = std::max(0, (int)(wr.left - mi.rcMonitor.left));
    g_ovY = std::max(0, (int)(wr.top - mi.rcMonitor.top));
    if (!g_monDlgOpen) SaveOverlaySettings();   // 設定視窗開啟期間，到按下「確定」才寫入 ini
}

static bool InsideRounded(int x, int y, int w, int h, int r) {
    if (r <= 0) return true;
    int cx = (x < r) ? r : (x >= w - r ? w - r - 1 : x);
    int cy = (y < r) ? r : (y >= h - r ? h - r - 1 : y);
    int dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

static HBITMAP CreateDib32(HDC dc, int w, int h, void** bits) {
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;   // 由上而下
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(dc, &bi, DIB_RGB_COLORS, bits, NULL, 0);
}

// 設定視窗開啟時，如果沒有遊戲或沒有啟用監控，用示範數值預覽外觀
static OvSample DemoSample() {
    OvSample s;
    ZeroMemory(&s, sizeof(s));
    s.game = true;
    s.cpuOk = s.ghzOk = s.ramOk = s.gpuOk = s.vramOk = s.vramMbOk = s.fpsOk = s.latOk = true;
    s.cpu = 12.3;
    s.ghz = 5.31;
    s.ramPct = 8.1;
    s.ramMb = 5312;
    s.gpu = 38;
    s.vramPct = 26.8;
    s.vramMb = 3296;
    s.fps = 144;
    s.lat = 52;
    return s;
}

// 繪製流程：以 GDI 把白色文字畫到灰階遮罩 -> 膨脹出外框遮罩 -> 依文字色 / 外框色 / 背景合成預乘 Alpha 的 ARGB
static void RenderOverlay(bool force) {
    if (!g_ovHwnd) return;
    OvSample s;
    {
        std::lock_guard<std::mutex> lk(g_ovMtx);
        s = g_ovSample;
    }
    if (g_monPreview && (!g_ovEnabled || !s.game)) s = DemoSample();
    std::vector<std::wstring> lines;
    BuildOverlayLines(s, lines);
    if (lines.empty()) return;

    int dpi = OverlayDpi();
    bool locked = g_ovLocked;
    // 背景：「鎖定時無背景」開啟時，鎖定 = 無背景、未鎖定 = 淺黑色半透明 (方便拖曳)；關閉時一律使用自訂背景色
    int bgMode = g_ovLockNoBg ? (locked ? 0 : 1) : 2;
    unsigned textC = g_ovTextColor, outC = g_ovOutlineColor, bgC = g_ovBgColor;
    int opacity = g_ovOpacity, fontPt = g_ovFontSize;

    std::wstring sig;
    for (size_t i = 0; i < lines.size(); ++i) {
        sig += lines[i];
        sig += L"\n";
    }
    wchar_t pb[200];
    wsprintfW(pb, L"|%d|%d|%d|%d|%u|%u|%u|%d|%d|%d", dpi, fontPt, bgMode, (int)g_ovLayout, textC, outC, bgC, opacity, locked ? 1 : 0, (int)g_ovLimitStyle);
    sig += pb;
    if (!force && !g_ovPosDirty && sig == g_ovLastSig) return;
    g_ovLastSig = sig;

    int fontPx = std::max(8, MulDiv(fontPt, dpi, 72));
    int orad = std::max(1, std::min(3, fontPx / 12));   // 外框粗細 (像素)
    int pad = orad + 6;

    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    HFONT font = CreateFontW(-fontPx, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(mem, font);
    TEXTMETRICW tm;
    ZeroMemory(&tm, sizeof(tm));
    GetTextMetricsW(mem, &tm);
    int lineH = (int)tm.tmHeight + 2;
    // ⚠ 符號：上下對齊一般文字 (數字 0 的上緣到基線)，不是對齊 y 之類的下伸部
    int capUp = (int)(fontPx * 0.7f), capH = (int)(fontPx * 0.7f);
    {
        GLYPHMETRICS gm;
        ZeroMemory(&gm, sizeof(gm));
        MAT2 mat;
        ZeroMemory(&mat, sizeof(mat));
        mat.eM11.value = 1;
        mat.eM22.value = 1;
        if (GetGlyphOutlineW(mem, L'0', GGO_METRICS, &gm, 0, NULL, &mat) != GDI_ERROR && gm.gmBlackBoxY > 0) {
            capUp = (int)gm.gmptGlyphOrigin.y;   // 基線到上緣的距離
            capH = (int)gm.gmBlackBoxY;           // 上緣到下緣的高度
        }
    }
    int symH = std::max(8, capH), symW = (int)(symH * 1.12f);
    auto lineW = [&](const std::wstring& ln) -> int {   // 一行的寬度：文字 + 每個 ⚠ 符號
        int wsum = 0;
        size_t pos = 0;
        for (;;) {
            size_t k = ln.find(kOvWarnMark, pos);
            std::wstring seg = ln.substr(pos, k == std::wstring::npos ? std::wstring::npos : k - pos);
            SIZE sz;
            sz.cx = 0;
            sz.cy = 0;
            if (!seg.empty()) GetTextExtentPoint32W(mem, seg.c_str(), (int)seg.size(), &sz);
            wsum += (int)sz.cx;
            if (k == std::wstring::npos) break;
            wsum += symW;
            pos = k + 1;
        }
        return wsum;
    };
    int maxW = 0;
    for (size_t i = 0; i < lines.size(); ++i) maxW = std::max(maxW, lineW(lines[i]));
    int w = maxW + pad * 2;
    int h = lineH * (int)lines.size() + pad * 2;

    // 1) 文字遮罩 (白字畫在黑底上，灰階抗鋸齒；以綠色通道當覆蓋率)
    void* maskBits = NULL;
    HBITMAP hMask = CreateDib32(mem, w, h, &maskBits);
    HGDIOBJ oldBmp = SelectObject(mem, hMask);
    ZeroMemory(maskBits, (size_t)w * (size_t)h * 4);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(255, 255, 255));
    for (size_t i = 0; i < lines.size(); ++i) {
        int lx = pad, ly = pad + (int)i * lineH;
        size_t pos = 0;
        for (;;) {
            size_t k = lines[i].find(kOvWarnMark, pos);
            std::wstring seg = lines[i].substr(pos, k == std::wstring::npos ? std::wstring::npos : k - pos);
            if (!seg.empty()) {
                TextOutW(mem, lx, ly, seg.c_str(), (int)seg.size());
                SIZE sz;
                sz.cx = 0;
                sz.cy = 0;
                GetTextExtentPoint32W(mem, seg.c_str(), (int)seg.size(), &sz);
                lx += (int)sz.cx;
            }
            if (k == std::wstring::npos) break;
            // ⚠：上緣對齊數字的上緣、下緣對齊基線
            int baseline = ly + (int)tm.tmAscent;
            int symTop = baseline - capUp - std::max(1, symH / 10);   // 往上移約 10% 的符號高度，至少 1px
            GdiFlush();
            DrawWarnMask(mem, lx, symTop, symW, symH, g_ovLimitStyle == 2 ? 1 : 0);   // 0 = 實心，1 = 空心
            lx += symW;
            pos = k + 1;
        }
    }
    GdiFlush();

    size_t npx = (size_t)w * (size_t)h;
    std::vector<unsigned char> m(npx), o(npx);
    const unsigned* src = (const unsigned*)maskBits;
    for (size_t i = 0; i < npx; ++i) m[i] = (unsigned char)((src[i] >> 8) & 0xFF);

    // 2) 外框遮罩：把文字遮罩向外膨脹 orad 像素 (圓形範圍)
    std::vector<std::pair<int, int> > kernel;
    for (int dy = -orad; dy <= orad; ++dy)
        for (int dx = -orad; dx <= orad; ++dx)
            if (dx * dx + dy * dy <= orad * orad + 1) kernel.push_back(std::make_pair(dx, dy));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned char mx = 0;
            for (size_t k = 0; k < kernel.size(); ++k) {
                int nx = x + kernel[k].first, ny = y + kernel[k].second;
                if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                unsigned char v = m[(size_t)ny * (size_t)w + (size_t)nx];
                if (v > mx) mx = v;
            }
            o[(size_t)y * (size_t)w + (size_t)x] = mx;
        }
    }

    // 3) 合成 (預乘 Alpha)：背景 <- 外框 <- 文字
    void* finalBits = NULL;
    HBITMAP hFinal = CreateDib32(mem, w, h, &finalBits);
    unsigned tr = (textC >> 16) & 0xFF, tg = (textC >> 8) & 0xFF, tb = textC & 0xFF;
    unsigned orr = (outC >> 16) & 0xFF, og = (outC >> 8) & 0xFF, ob = outC & 0xFF;
    unsigned bgA = 0, bgR = 0, bgG = 0, bgB = 0;
    if (bgMode == 1) {
        bgA = 90;   // 淺黑色半透明
    } else if (bgMode == 2) {
        bgA = 190;
        bgR = (bgC >> 16) & 0xFF;
        bgG = (bgC >> 8) & 0xFF;
        bgB = bgC & 0xFF;
    }
    unsigned pbR = bgR * bgA / 255, pbG = bgG * bgA / 255, pbB = bgB * bgA / 255;
    int corner = bgA ? std::min(fontPx / 2, 10) : 0;   // 背景圓角
    unsigned* dst = (unsigned*)finalBits;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t i = (size_t)y * (size_t)w + (size_t)x;
            unsigned at = m[i], ao = o[i];
            unsigned aoUnder = ao * (255 - at) / 255;
            unsigned Al = at + aoUnder;
            unsigned Pr = (tr * at + orr * aoUnder) / 255;
            unsigned Pg = (tg * at + og * aoUnder) / 255;
            unsigned Pb = (tb * at + ob * aoUnder) / 255;
            unsigned ba = 0, qr = 0, qg = 0, qb = 0;
            if (bgA && InsideRounded(x, y, w, h, corner)) {
                ba = bgA;
                qr = pbR;
                qg = pbG;
                qb = pbB;
            }
            unsigned outA = Al + ba * (255 - Al) / 255;
            unsigned outR = Pr + qr * (255 - Al) / 255;
            unsigned outG = Pg + qg * (255 - Al) / 255;
            unsigned outB = Pb + qb * (255 - Al) / 255;
            if (outA > 255) outA = 255;
            outR = std::min(outR, outA);
            outG = std::min(outG, outA);
            outB = std::min(outB, outA);
            dst[i] = (outA << 24) | (outR << 16) | (outG << 8) | outB;
        }
    }

    // 4) 更新逐像素透明視窗
    HDC memF = CreateCompatibleDC(screen);
    HGDIOBJ oldF = SelectObject(memF, hFinal);
    POINT ptSrc;
    ptSrc.x = 0;
    ptSrc.y = 0;
    SIZE size;
    size.cx = w;
    size.cy = h;
    POINT ptDst;
    POINT* pDst = NULL;
    if (g_ovPosDirty) {
        ptDst = OverlayPos();
        pDst = &ptDst;
        g_ovPosDirty = false;
    }
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)(255 * opacity / 100);
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(g_ovHwnd, screen, pDst, &size, memF, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(memF, oldF);
    DeleteDC(memF);
    SelectObject(mem, oldBmp);
    SelectObject(mem, oldFont);
    DeleteObject(hMask);
    DeleteObject(hFinal);
    DeleteObject(font);
    DeleteDC(mem);
    ReleaseDC(NULL, screen);
}

static bool IsTaskbarClass(HWND w) {
    wchar_t cls[64];
    cls[0] = 0;
    GetClassNameW(w, cls, 64);
    return _wcsicmp(cls, L"Shell_TrayWnd") == 0 || _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
           _wcsicmp(cls, L"TaskListThumbnailWnd") == 0 || _wcsicmp(cls, L"TaskListOverlayWnd") == 0 ||
           _wcsicmp(cls, L"XamlExplorerHostIslandWindow") == 0;
}

static void RaiseOverlay() {
    if (g_ovHwnd) SetWindowPos(g_ovHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// 是否有「工作列 / 縮圖預覽 / 遊戲視窗」蓋在監控視窗上面 (Z 順序比我們高，而且和我們有重疊)
static bool OverlayCovered() {
    RECT me;
    if (!g_ovHwnd || !GetWindowRect(g_ovHwnd, &me)) return false;
    DWORD gp = g_gamePid;
    int guard = 0;
    for (HWND w = GetWindow(g_ovHwnd, GW_HWNDPREV); w && guard < 300; w = GetWindow(w, GW_HWNDPREV), ++guard) {
        if (!IsWindowVisible(w)) continue;
        RECT r, inter;
        if (!GetWindowRect(w, &r) || !IntersectRect(&inter, &me, &r)) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (IsTaskbarClass(w) || (gp && pid == gp)) return true;
    }
    return false;
}

// 顯示規則：
//   * 設定視窗顯示「效能監控」頁期間固定顯示 (預覽)，不受「只在遊戲前景時顯示」影響
//   * 平常：啟用監控且遊戲執行中才顯示；遊戲最小化時隱藏
//   * 「只在遊戲前景時顯示」：前景不是遊戲就隱藏；但前景是本工具 (選單) 或工作列 / 縮圖預覽時維持原狀，避免閃爍
//   * 顯示期間每 40 毫秒檢查一次有沒有被工作列等視窗蓋住，被蓋住才立刻重新置頂
static void UpdateOverlayVisibility() {
    ImgUpdateVisibility();   // 圖片置頂也依前景視窗 / 遊戲狀態更新 (同樣的時機)
    MirUpdateVisibility();   // 畫面鏡像：遊戲在前景時才鏡像
    if (!g_ovHwnd) return;
    bool want = false;
    DWORD gp = g_gamePid;
    if (g_monPreview) {
        want = HasAnyOverlayItem();
    } else if (g_ovEnabled && gp && HasAnyOverlayItem()) {
        want = true;
        if (g_gameHwnd && IsIconic(g_gameHwnd)) want = false;
        if (want && g_ovFgOnly) {
            HWND fg = GetForegroundWindow();
            DWORD fgPid = 0;
            if (fg) GetWindowThreadProcessId(fg, &fgPid);
            if (fg && (fgPid == GetCurrentProcessId() || IsTaskbarClass(fg))) return;   // 維持目前狀態
            want = (fgPid == gp);
        }
    }
    bool vis = IsWindowVisible(g_ovHwnd) != 0;
    if (want && !vis) {
        RenderOverlay(true);
        ShowWindow(g_ovHwnd, SW_SHOWNA);
        RaiseOverlay();
        SetTimer(g_ovHwnd, 3, 40, NULL);
    } else if (!want && vis) {
        KillTimer(g_ovHwnd, 3);
        ShowWindow(g_ovHwnd, SW_HIDE);
    } else if (want && vis) {
        if (OverlayCovered()) RaiseOverlay();
    }
}

static void ApplyOverlayLockStyle() {
    if (!g_ovHwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(g_ovHwnd, GWL_EXSTYLE);
    if (g_ovLocked) ex |= WS_EX_TRANSPARENT;   // 鎖定：滑鼠穿透
    else ex &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_ovHwnd, GWL_EXSTYLE, ex);
}

static LRESULT CALLBACK OverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST:
        return g_ovLocked ? HTCLIENT : HTCAPTION;   // 未鎖定：整個視窗都可拖曳
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        if (!g_ovLocked) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32646)));   // IDC_SIZEALL
            return TRUE;
        }
        break;
    case WM_EXITSIZEMOVE:
        SaveOverlayPos();
        g_ovLastSig.clear();
        RenderOverlay(true);   // 移到不同縮放的螢幕時，依新的 DPI 重繪
        return 0;
    case WM_DPICHANGED:
        g_ovLastSig.clear();
        RenderOverlay(true);
        return 0;
    case WM_TIMER:
        if (wp == 3 && IsWindowVisible(hwnd) && OverlayCovered()) RaiseOverlay();   // 被工作列等視窗蓋住時立刻奪回置頂
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 工作列縮圖預覽 (Aero Peek) 會把其他視窗暫時隱藏；排除之後監控視窗不會跟著消失
static void ExcludeFromPeek(HWND h) {
    typedef HRESULT (WINAPI* pfnDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE m = LoadLibraryW(L"dwmapi.dll");
    if (!m) return;
    pfnDwmSetWindowAttribute fn = (pfnDwmSetWindowAttribute)GetProcAddress(m, "DwmSetWindowAttribute");
    if (fn) {
        BOOL v = TRUE;
        fn(h, 12 /* DWMWA_EXCLUDED_FROM_PEEK */, &v, sizeof(v));
    }
}

static void CreateOverlayWindow() {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OverlayProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"MabinogiClientManagerOverlay";
    RegisterClassExW(&wc);
    POINT p = OverlayPos();
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (g_ovLocked) ex |= WS_EX_TRANSPARENT;
    g_ovHwnd = CreateWindowExW(ex, L"MabinogiClientManagerOverlay", L"ClientManagerOverlay", WS_POPUP, p.x, p.y, 10, 10, NULL, NULL, g_hInst, NULL);
    if (g_ovHwnd) ExcludeFromPeek(g_ovHwnd);
}

static void StartMonitor() {
    g_monRun = true;
    g_monThread = std::thread(MonitorThread);
}

static void StopMonitor() {
    g_monRun = false;
    if (g_monWake) SetEvent(g_monWake);
    if (g_monThread.joinable()) g_monThread.join();
}

