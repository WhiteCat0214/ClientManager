// ClientManager 模組：聲音執行緒 (計時工具的音效檔與朗讀)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。

// ---------------------------------------------------------------------------
// 開啟音效檔、第一次播放、建立語音都可能花上幾十到幾百毫秒，所以全部在專用的執行緒上做。
//   * 介面執行緒用 SndPost 交代工作後立刻返回；工作依交代的順序執行
//   * MCI 裝置與 SAPI 語音物件只在聲音執行緒上使用 (兩者都要求同一個執行緒)
//   * 結果用訊息通知主視窗：播放完畢、檔案無法播放
#define WM_SND_CALL   (WM_APP + 53)   // 聲音執行緒：執行一個函式
#define WM_SND_DONE   (WM_APP + 54)   // 主視窗：音效檔播放完畢 (wp = 計時器編號)
#define WM_SND_FAILED (WM_APP + 55)   // 主視窗：檔案無法播放，已改用系統提示音

static const int kSndSlots = 10;            // 和計時器組數相同
static const UINT_PTR kSndTtsTimer = 1;     // 聲音執行緒：朗讀循環的檢查

struct SndReq {            // 一次播放需要的資料 (從設定複製過來，聲音執行緒不讀設定)
    bool file, tts;
    std::wstring path, text, voice;
    int rate, volume;
};

struct SndSlot {           // 只在聲音執行緒上使用
    bool open[2];
    UINT id[2];
    std::wstring path[2];
    ISpVoice* voice[2];
    std::wstring voiceId[2];
    SndReq req;            // 最近一次播放的內容
    int set;               // 最近一次播放的音效組別
    bool loop;
};

static SndSlot g_snd[kSndSlots];
static std::thread g_sndThread;
static HWND g_sndWnd = NULL;   // NULL = 執行緒沒有啟動，SndPost 直接在呼叫端執行

static std::wstring SndAlias(int i, int set) {
    wchar_t b[24];
    wsprintfW(b, L"cmtmr%d_%d", i, set);
    return b;
}

static void SndCommand(const wchar_t* verb, int i, int set) {
    wchar_t b[64];
    wsprintfW(b, L"%s %s", verb, SndAlias(i, set).c_str());
    mciSendStringW(b, NULL, 0, NULL);
}

static void SndCloseSet(int i, int set) {
    SndSlot& s = g_snd[i];
    if (!s.open[set]) return;
    SndCommand(L"stop", i, set);
    SndCommand(L"close", i, set);
    s.open[set] = false;
    s.path[set].clear();
}

// 確保檔案已經開啟 (換了檔案才重新開啟)；回傳 false = 無法讀取
static bool SndEnsureFile(int i, int set, const std::wstring& path) {
    SndSlot& s = g_snd[i];
    if (s.open[set] && s.path[set] == path) return true;
    SndCloseSet(i, set);
    std::wstring a = SndAlias(i, set);
    std::wstring cmd = L"open \"" + path + L"\" type mpegvideo alias " + a;
    MCIERROR er = mciSendStringW(cmd.c_str(), NULL, 0, NULL);
    if (er != 0) {
        SndDbgLog(L"MCI open (mpegvideo) 失敗 error=%lu path=[%ls]，改用副檔名決定裝置", (unsigned long)er, path.c_str());
        cmd = L"open \"" + path + L"\" alias " + a;   // 讓系統依副檔名決定裝置 (wav 等)
        er = mciSendStringW(cmd.c_str(), NULL, 0, NULL);
        if (er != 0) {
            SndDbgLog(L"MCI open 失敗 error=%lu path=[%ls]", (unsigned long)er, path.c_str());
            return false;
        }
    }
    SndDbgLog(L"MCI open 成功 alias=%ls path=[%ls]", a.c_str(), path.c_str());
    s.open[set] = true;
    s.path[set] = path;
    s.id[set] = (UINT)mciGetDeviceIDW(a.c_str());
    return true;
}

static bool SndPlayFile(int i, int set, const std::wstring& path, int volume) {
    if (!SndEnsureFile(i, set, path)) return false;
    std::wstring a = SndAlias(i, set);
    wchar_t b[128];
    wsprintfW(b, L"setaudio %s volume to %d", a.c_str(), volume * 10);   // 0 ~ 1000
    mciSendStringW(b, NULL, 0, NULL);
    wsprintfW(b, L"play %s from 0 notify", a.c_str());
    MCIERROR er = mciSendStringW(b, NULL, 0, g_sndWnd ? g_sndWnd : g_hWnd);
    if (er != 0) {
        SndDbgLog(L"MCI play 失敗 error=%lu alias=%ls", (unsigned long)er, a.c_str());
        SndCloseSet(i, set);
        return false;
    }
    SndDbgLog(L"MCI play 開始 alias=%ls (volume=%d)", a.c_str(), volume);
    return true;
}

// 讓語音物件使用指定的發音人。空白 = 系統預設：重新建立物件 (新物件一定是系統預設的發音人，
// 否則 ISpVoice 會一直保留上一次設定的發音人，「預設」就會跟著之前的選擇變化)
static bool SndEnsureVoice(int i, int set, const std::wstring& id) {
    SndSlot& s = g_snd[i];
    if (s.voice[set] && id == s.voiceId[set]) return true;
    if (s.voice[set] && id.empty()) {
        s.voice[set]->Release();
        s.voice[set] = NULL;
    }
    if (!s.voice[set]) {
        if (FAILED(CoCreateInstance(__uuidof(SpVoice), NULL, CLSCTX_ALL, __uuidof(ISpVoice), (void**)&s.voice[set]))) {
            s.voice[set] = NULL;
            return false;
        }
        s.voiceId[set].clear();
    }
    if (!id.empty() && id != s.voiceId[set]) {
        ISpObjectToken* tok = NULL;
        if (SUCCEEDED(CoCreateInstance(__uuidof(SpObjectToken), NULL, CLSCTX_ALL, __uuidof(ISpObjectToken), (void**)&tok)) && tok) {
            if (SUCCEEDED(tok->SetId(NULL, id.c_str(), FALSE))) s.voice[set]->SetVoice(tok);
            tok->Release();
        }
    }
    s.voiceId[set] = id;
    return true;
}

static void SndSpeak(int i, int set) {
    SndSlot& s = g_snd[i];
    if (!SndEnsureVoice(i, set, s.req.voice)) {
        SndDbgLog(L"SAPI 無法建立語音物件 (計時器%d 音效組=%d)", i + 1, set);
        return;
    }
    s.voice[set]->SetRate((long)s.req.rate);
    s.voice[set]->SetVolume((USHORT)s.req.volume);
    HRESULT hr = s.voice[set]->Speak(s.req.text.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, NULL);
    SndDbgLog(L"SAPI Speak hr=0x%08X (計時器%d 音效組=%d)：%ls", (unsigned)hr, i + 1, set, s.req.text.c_str());
}

static void SndDoStop(int i) {
    SndSlot& s = g_snd[i];
    s.loop = false;
    for (int k = 0; k < 2; ++k) {
        if (s.open[k]) SndCommand(L"stop", i, k);
        if (s.voice[k]) s.voice[k]->Speak(NULL, SPF_PURGEBEFORESPEAK, NULL);
    }
}

// 關閉音效檔並釋放語音物件：視窗關閉、刪除組別、結束程式時
static void SndDoClose(int i) {
    SndDoStop(i);
    SndSlot& s = g_snd[i];
    for (int k = 0; k < 2; ++k) {
        SndCloseSet(i, k);
        if (s.voice[k]) {
            s.voice[k]->Release();
            s.voice[k] = NULL;
        }
        s.voiceId[k].clear();
    }
}

static void SndDoPlay(int i, int set, const SndReq& req, bool loop) {
    SndSlot& s = g_snd[i];
    for (int k = 0; k < 2; ++k) {
        if (s.open[k]) SndCommand(L"stop", i, k);
    }
    s.req = req;
    s.set = set;
    s.loop = loop;
    bool fallback = false;
    UINT beep = set == 0 ? MB_ICONEXCLAMATION : MB_ICONASTERISK;
    if (req.file) {
        if (req.path.empty()) SndBeep(beep, L"TmrSoundPlay (路徑留空)");   // 沒有指定檔案：系統預設提示音
        else if (!SndPlayFile(i, set, req.path, req.volume)) fallback = true;
    }
    if (req.tts) SndSpeak(i, set);
    if (fallback) {   // 檔案遺失或無法讀取：改用系統提示音並提示
        SndBeep(beep, L"TmrSoundPlay (檔案無法播放的備援)");
        PostMessageW(g_hWnd, WM_SND_FAILED, 0, 0);
    }
    if (loop && req.tts && g_sndWnd) SetTimer(g_sndWnd, kSndTtsTimer, 200, NULL);
}

// 朗讀循環：上一次念完了就再念一次；沒有要循環的就停掉計時器
static void SndTtsLoop() {
    bool any = false;
    for (int i = 0; i < kSndSlots; ++i) {
        SndSlot& s = g_snd[i];
        if (!s.loop || !s.req.tts || !s.voice[s.set]) continue;
        any = true;
        SPVOICESTATUS st;
        ZeroMemory(&st, sizeof(st));
        if (SUCCEEDED(s.voice[s.set]->GetStatus(&st, NULL)) && (st.dwRunningState & SPRS_DONE)) SndSpeak(i, s.set);
    }
    if (!any) KillTimer(g_sndWnd, kSndTtsTimer);
}

// 音效檔播放結束 (MM_MCINOTIFY)：循環播放時重新播放
static void SndOnMci(WPARAM wp, LPARAM lp) {
    SndDbgLog(L"MM_MCINOTIFY flag=%lu deviceId=%lu", (unsigned long)wp, (unsigned long)lp);
    for (int i = 0; i < kSndSlots; ++i) {
        SndSlot& s = g_snd[i];
        for (int k = 0; k < 2; ++k) {
            if (!s.open[k] || (LPARAM)s.id[k] != lp) continue;
            if (wp != MCI_NOTIFY_SUCCESSFUL) return;   // 被我們自己停止 / 取代
            if (s.loop && s.set == k) {
                wchar_t b[96];
                wsprintfW(b, L"play %s from 0 notify", SndAlias(i, k).c_str());
                if (mciSendStringW(b, NULL, 0, g_sndWnd) != 0) SndCloseSet(i, k);
            } else {
                PostMessageW(g_hWnd, WM_SND_DONE, (WPARAM)i, 0);   // 保持開啟，下次不用重新開啟
            }
            return;
        }
    }
}

static LRESULT CALLBACK SndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SND_CALL: {
        std::function<void()>* fn = (std::function<void()>*)lp;
        (*fn)();
        delete fn;
        return 0;
    }
    case MM_MCINOTIFY:
        SndOnMci(wp, lp);
        return 0;
    case WM_TIMER:
        if (wp == kSndTtsTimer) SndTtsLoop();
        return 0;
    case WM_CLOSE:
        for (int i = 0; i < kSndSlots; ++i) SndDoClose(i);
        DestroyWindow(h);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void SndPost(const std::function<void()>& fn) {
    if (g_sndWnd) {
        std::function<void()>* p = new std::function<void()>(fn);
        if (!PostMessageW(g_sndWnd, WM_SND_CALL, 0, (LPARAM)p)) delete p;
    } else {
        fn();
    }
}

static void SndThreadStart() {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"MabinogiClientManagerSound";
    if (!RegisterClassExW(&wc)) return;
    HANDLE ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ready) return;
    g_sndThread = std::thread([ready] {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        g_sndWnd = CreateWindowExW(0, L"MabinogiClientManagerSound", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInst, NULL);
        bool ok = g_sndWnd != NULL;
        SetEvent(ready);
        if (ok) {
            MSG m;
            while (GetMessageW(&m, NULL, 0, 0) > 0) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
        }
        if (SUCCEEDED(hr)) CoUninitialize();
    });
    WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
}

// 結束：交代過的工作做完後關閉所有音效
static void SndThreadStop() {
    if (!g_sndThread.joinable()) return;
    if (g_sndWnd) PostMessageW(g_sndWnd, WM_CLOSE, 0, 0);
    g_sndThread.join();
    g_sndWnd = NULL;
}
