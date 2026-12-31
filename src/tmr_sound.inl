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
#define WM_SND_PREVIEW_DONE (WM_APP + 56)   // 主視窗：設定頁的試聽播完了 (wp = 試聽編號)

static const int kSndSlots = 10;            // 和計時器組數相同
static const UINT_PTR kSndTtsTimer = 1;     // 聲音執行緒：朗讀循環的檢查
static const UINT_PTR kSndPrevTimer = 2;    // 聲音執行緒：設定頁的試聽是否播完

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

// ---- 內建音效 (內嵌在 exe 的資源)：設定裡寫成 "builtin:名稱"，播放前解壓到暫存資料夾 (MCI 只能播檔案) ----
struct SndBuiltin { const wchar_t* token; const wchar_t* file; int res; };
static const int kSndBuiltins = 3;
static const SndBuiltin kSndBuiltin[kSndBuiltins] = {   // 資源編號和 ClientManager.rc 一致
    { L"builtin:g1", L"g1_bell.wav", 301 },
    { L"builtin:tara", L"tara_campanile.wav", 302 },
    { L"builtin:alarm", L"alarm.wav", 303 },
};
static bool g_sndExtracted[kSndBuiltins];   // 這次執行已經解壓過 (只在聲音執行緒上使用)

static std::wstring SndTempDir() {
    wchar_t t[MAX_PATH + 1];
    DWORD n = GetTempPathW(MAX_PATH, t);
    if (!n || n > MAX_PATH) return L"";
    return std::wstring(t) + L"ClientManager_snd\\";
}

// 設定裡的音效 -> 實際要開啟的檔案；內建音效解壓失敗時回傳空字串
static std::wstring SndResolve(const std::wstring& path) {
    for (int k = 0; k < kSndBuiltins; ++k) {
        if (path != kSndBuiltin[k].token) continue;
        const std::wstring dir = SndTempDir();
        if (dir.empty()) return L"";
        const std::wstring file = dir + kSndBuiltin[k].file;
        if (g_sndExtracted[k] && GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES) return file;
        HRSRC res = FindResourceW(g_hInst, MAKEINTRESOURCEW(kSndBuiltin[k].res), MAKEINTRESOURCEW(10));   // 10 = RT_RCDATA
        HGLOBAL h = res ? LoadResource(g_hInst, res) : NULL;
        const void* data = h ? LockResource(h) : NULL;
        const DWORD size = res ? SizeofResource(g_hInst, res) : 0;
        if (!data || !size) return L"";
        CreateDirectoryW(dir.c_str(), NULL);
        HANDLE out = CreateFileW(file.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
        if (out == INVALID_HANDLE_VALUE) return L"";
        DWORD done = 0;
        const BOOL ok = WriteFile(out, data, size, &done, NULL);
        CloseHandle(out);
        if (!ok || done != size) return L"";
        g_sndExtracted[k] = true;
        return file;
    }
    return path;
}

// 結束程式時刪掉解壓的檔案
static void SndCleanupTemp() {
    const std::wstring dir = SndTempDir();
    if (dir.empty()) return;
    bool any = false;
    for (int k = 0; k < kSndBuiltins; ++k) {
        if (!g_sndExtracted[k]) continue;
        DeleteFileW((dir + kSndBuiltin[k].file).c_str());
        g_sndExtracted[k] = false;
        any = true;
    }
    if (any) RemoveDirectoryW(dir.c_str());
}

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
    const std::wstring file = SndResolve(path);
    if (file.empty()) return false;
    std::wstring cmd = L"open \"" + file + L"\" type mpegvideo alias " + a;
    MCIERROR er = mciSendStringW(cmd.c_str(), NULL, 0, NULL);
    if (er != 0) {
        SndDbgLog(L"MCI open (mpegvideo) 失敗 error=%lu path=[%ls]，改用副檔名決定裝置", (unsigned long)er, path.c_str());
        cmd = L"open \"" + file + L"\" alias " + a;   // 讓系統依副檔名決定裝置 (wav 等)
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
static bool SndMakeVoice(ISpVoice*& voice, std::wstring& cur, const std::wstring& id) {
    if (voice && id == cur) return true;
    if (voice && id.empty()) {
        voice->Release();
        voice = NULL;
    }
    if (!voice) {
        if (FAILED(CoCreateInstance(__uuidof(SpVoice), NULL, CLSCTX_ALL, __uuidof(ISpVoice), (void**)&voice))) {
            voice = NULL;
            return false;
        }
        cur.clear();
    }
    if (!id.empty() && id != cur) {
        ISpObjectToken* tok = NULL;
        if (SUCCEEDED(CoCreateInstance(__uuidof(SpObjectToken), NULL, CLSCTX_ALL, __uuidof(ISpObjectToken), (void**)&tok)) && tok) {
            if (SUCCEEDED(tok->SetId(NULL, id.c_str(), FALSE))) voice->SetVoice(tok);
            tok->Release();
        }
    }
    cur = id;
    return true;
}

static bool SndEnsureVoice(int i, int set, const std::wstring& id) { return SndMakeVoice(g_snd[i].voice[set], g_snd[i].voiceId[set], id); }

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

// ---- 整點報時：和鬧鐘 / 倒數的音效分開，可以同時播放 ----
// 敲鐘的間隔比鐘聲短，輪流使用幾個裝置，讓前一下的餘音和下一下重疊
static const int kChimeAlias = 4;
static const UINT_PTR kSndChimeTimer = 100;   // 100 + 組別

struct ChimeReq {
    bool tts;                  // true = 朗讀 text；false = 播放 path (空白 = 系統提示音)
    std::wstring path, text, voice;
    int vol, count, gap;       // 音量、敲幾下、間隔 (毫秒)
    int rate;                  // 朗讀語速
};
struct ChimeSlot {             // 只在聲音執行緒上使用
    ChimeReq req;
    int left, next;
    bool open[kChimeAlias];
    ISpVoice* voice;
    std::wstring voiceId;
};
static ChimeSlot g_chm[kSndSlots];

static std::wstring SndChimeAlias(int i, int k) {
    wchar_t b[24];
    wsprintfW(b, L"cmchm%d_%d", i, k);
    return b;
}

static void SndDoChimeStop(int i) {
    ChimeSlot& s = g_chm[i];
    s.left = 0;
    if (g_sndWnd) KillTimer(g_sndWnd, kSndChimeTimer + i);
    for (int k = 0; k < kChimeAlias; ++k) {
        if (!s.open[k]) continue;
        const std::wstring a = SndChimeAlias(i, k);
        mciSendStringW((L"stop " + a).c_str(), NULL, 0, NULL);
        mciSendStringW((L"close " + a).c_str(), NULL, 0, NULL);
        s.open[k] = false;
    }
    s.next = 0;
    if (s.voice) s.voice->Speak(NULL, SPF_PURGEBEFORESPEAK, NULL);
}

static bool SndChimeOne(int i) {
    ChimeSlot& s = g_chm[i];
    if (s.req.path.empty()) return false;
    const int k = s.next;
    s.next = (s.next + 1) % kChimeAlias;
    const std::wstring a = SndChimeAlias(i, k);
    if (!s.open[k]) {
        const std::wstring file = SndResolve(s.req.path);
        if (file.empty()) return false;
        if (mciSendStringW((L"open \"" + file + L"\" type mpegvideo alias " + a).c_str(), NULL, 0, NULL) != 0 &&
            mciSendStringW((L"open \"" + file + L"\" alias " + a).c_str(), NULL, 0, NULL) != 0) {
            SndDbgLog(L"報時音效開啟失敗 path=[%ls]", file.c_str());
            return false;
        }
        s.open[k] = true;
    }
    wchar_t b[128];
    wsprintfW(b, L"setaudio %s volume to %d", a.c_str(), s.req.vol * 10);
    mciSendStringW(b, NULL, 0, NULL);
    wsprintfW(b, L"play %s from 0", a.c_str());
    const MCIERROR er = mciSendStringW(b, NULL, 0, NULL);
    SndDbgLog(L"報時音效播放 alias=%ls error=%lu 剩餘=%d path=[%ls]", a.c_str(), (unsigned long)er, s.left - 1, s.req.path.c_str());
    return er == 0;
}

static void SndChimeStep(int i) {
    ChimeSlot& s = g_chm[i];
    if (s.left <= 0) {
        KillTimer(g_sndWnd, kSndChimeTimer + i);
        return;
    }
    if (!SndChimeOne(i)) {   // 沒有指定檔案或無法播放：系統提示音 (只響一次)
        const bool failed = !s.req.path.empty();
        SndBeep(MB_ICONASTERISK, L"整點報時");
        if (failed) PostMessageW(g_hWnd, WM_SND_FAILED, 0, 0);
        s.left = 0;
    } else {
        --s.left;
    }
    if (s.left > 0 && g_sndWnd) SetTimer(g_sndWnd, kSndChimeTimer + i, (UINT)s.req.gap, NULL);
    else if (g_sndWnd) KillTimer(g_sndWnd, kSndChimeTimer + i);
}

static void SndDoChime(int i, const ChimeReq& req) {
    SndDoChimeStop(i);
    ChimeSlot& s = g_chm[i];
    s.req = req;
    if (req.tts) {
        if (!SndMakeVoice(s.voice, s.voiceId, req.voice)) return;
        s.voice->SetRate((long)req.rate);
        s.voice->SetVolume((USHORT)req.vol);
        s.voice->Speak(req.text.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, NULL);
        return;
    }
    s.left = std::max(1, req.count);
    SndChimeStep(i);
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
    SndDoChimeStop(i);
    if (g_chm[i].voice) {
        g_chm[i].voice->Release();
        g_chm[i].voice = NULL;
        g_chm[i].voiceId.clear();
    }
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

// ---- 設定頁的試聽：播完時通知主視窗，按鈕名稱才能恢復 ----
static struct {
    WPARAM token;
    bool chime;          // true = 整點報時的試聽 / 測試
    int i, set;
    ULONGLONG start;
} g_prev;

static bool SndAliasPlaying(const std::wstring& a) {
    wchar_t st[32] = L"";
    return mciSendStringW((L"status " + a + L" mode").c_str(), st, 32, NULL) == 0 && lstrcmpiW(st, L"playing") == 0;
}
static bool SndSpeaking(ISpVoice* v) {
    SPVOICESTATUS st;
    ZeroMemory(&st, sizeof(st));
    return v && SUCCEEDED(v->GetStatus(&st, NULL)) && !(st.dwRunningState & SPRS_DONE);
}

static bool SndPreviewBusy() {
    const ULONGLONG age = GetTickCount64() - g_prev.start;
    if (age < 300) return true;   // 剛開始，裝置 / 語音可能還沒回報
    if (g_prev.chime) {
        ChimeSlot& s = g_chm[g_prev.i];
        if (s.req.tts) return SndSpeaking(s.voice);
        if (s.left > 0) return true;   // 還有下一下要敲
        for (int k = 0; k < kChimeAlias; ++k) {
            if (s.open[k] && SndAliasPlaying(SndChimeAlias(g_prev.i, k))) return true;
        }
        return s.req.path.empty() && age < 1000;   // 系統提示音沒有結束通知
    }
    SndSlot& s = g_snd[g_prev.i];
    const int set = g_prev.set;
    if (s.loop && s.set == set) return true;   // 循環播放：按停止為止
    if (s.req.file && !s.req.path.empty() && s.open[set] && SndAliasPlaying(SndAlias(g_prev.i, set))) return true;
    if (s.req.tts && SndSpeaking(s.voice[set])) return true;
    return s.req.file && s.req.path.empty() && age < 1000;
}

static void SndPreviewTick() {
    if (SndPreviewBusy()) return;
    KillTimer(g_sndWnd, kSndPrevTimer);
    PostMessageW(g_hWnd, WM_SND_PREVIEW_DONE, g_prev.token, 0);
}

// 在送出播放之後呼叫 (同一條執行緒上依序執行)
static void SndDoPreviewWatch(WPARAM token, bool chime, int i, int set) {
    g_prev.token = token;
    g_prev.chime = chime;
    g_prev.i = i;
    g_prev.set = set;
    g_prev.start = GetTickCount64();
    if (g_sndWnd) SetTimer(g_sndWnd, kSndPrevTimer, 150, NULL);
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
        else if (wp == kSndPrevTimer) SndPreviewTick();
        else if (wp >= kSndChimeTimer && wp < kSndChimeTimer + kSndSlots) SndChimeStep((int)(wp - kSndChimeTimer));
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
    SndCleanupTemp();
}
