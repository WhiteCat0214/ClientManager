// ClientManager 模組：時鐘的整點 / 半點報時，以及系統時間改變時的處理
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  * 只有「時鐘模式 + 現實時間」的組別會報時；停用 (沒有顯示) 的時鐘不報時
//  * 跟著時鐘的更新計時器檢查：和上一次檢查之間跨過整點 / 半點才報時。
//    間隔超過 3 秒 (睡眠、休眠、系統卡住) 或時間往回調，錯過的不補報
//  * 播放在聲音執行緒 (tmr_sound.inl)，和鬧鐘 / 倒數的音效分開
// ---------------------------------------------------------------------------

// minute 是否在 [from, to] 之內 (含頭尾)；from > to = 跨午夜
static bool TmrChimeInRange(int minute, int from, int to) {
    return from <= to ? (minute >= from && minute <= to) : (minute >= from || minute <= to);
}

// 特定時段音效：清單中較上面的優先；都不符合用預設音效
static std::wstring TmrChimeSoundAt(const TmrChime& h, int minute) {
    for (size_t k = 0; k < h.rules.size(); ++k) {
        if (TmrChimeInRange(minute, h.rules[k].from, h.rules[k].to)) return h.rules[k].sound;
    }
    return h.def;
}

// 朗讀內容：參數依發音人語系帶入 (tts_text.inl)
static std::wstring TmrChimeText(const TmrChime& h, int hour, bool half) {
    std::wstring s = half ? h.halfText : h.text;
    if (s.empty()) s = T(S_CHM_DEF_TEXT);
    TtsExpand(s, hour * 3600 + (half ? 1800 : 0), TtsVoiceLang(h.voice));
    return s;
}

// 依設定報一次
static void TmrChimePlay(int i, int hour, bool half) {
    const TmrChime& h = g_tmr[i].chime;
    ChimeReq q;
    q.tts = (h.type == 2);
    q.vol = h.vol;
    q.gap = h.gap;
    q.rate = h.rate;
    q.count = 1;
    if (h.type == 0) {          // 敲鐘：幾點敲幾下 (12 小時制)，半點敲一下
        q.path = h.bell;
        q.count = half ? 1 : ((hour % 12) ? (hour % 12) : 12);
    } else if (h.type == 1) {   // 音效：依時段
        q.path = TmrChimeSoundAt(h, hour * 60 + (half ? 30 : 0));
    } else {
        q.text = TmrChimeText(h, hour, half);
        q.voice = h.voice;
    }
    SndDbgLog(L"整點報時 計時器%d 方式=%d 時=%d 半點=%d", i + 1, h.type, hour, half ? 1 : 0);
    SndPost([i, q] { SndDoChime(i, q); });
}

// 試聽一個音效 (鐘聲 / 預設音效 / 時段音效)
static void TmrChimePreview(int i, const std::wstring& path) {
    ChimeReq q;
    q.tts = false;
    q.vol = g_tmr[i].chime.vol;
    q.gap = 0;
    q.rate = 0;
    q.count = 1;
    q.path = path;
    SndPost([i, q] { SndDoChime(i, q); });
}

static void TmrChimeStop(int i) {
    SndPost([i] { SndDoChimeStop(i); });
}

// 「測試整點 / 半點報時」：以現在的鐘點報一次
static void TmrChimeTest(int i, bool half) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    TmrChimePlay(i, st.wHour, half);
}

// 時鐘更新時檢查是否剛跨過整點 / 半點
static void TmrChimeCheck(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (c.mode != 3 || c.clkTime != 0 || !c.chime.on) {
        r.chimeLast = 0;
        return;
    }
    const LONGLONG now = ClkLocal(ClkUtcNow()), last = r.chimeLast, halfHour = 18000000000LL;
    r.chimeLast = now;
    if (!last || now <= last || now - last > 30000000LL) return;
    const LONGLONG edge = now - now % halfHour;   // 最近一次的整點 / 半點
    if (edge <= last) return;
    const int minute = (int)(edge % kClkDayT / 600000000LL);
    const bool half = (minute % 60) != 0;
    if (half && !c.chime.half) return;
    if (!TmrChimeInRange(minute, c.chime.from, c.chime.to)) return;   // 報時時段外不報 (優先於時段音效)
    TmrChimePlay(i, minute / 60, half);
}

// 系統時間被修改，或從睡眠 / 休眠恢復：重新計算下一次的報時與愛爾琳鬧鐘
static void TmrTimeChanged() {
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        r.chimeLast = 0;
        if (!r.hwnd) continue;
        const TmrCfg& c = g_tmr[i];
        // 愛爾琳鬧鐘重新計算；一次性且時刻已過 (睡眠中錯過) 的維持原狀，由計時器照「錯過不補響」處理
        if (c.mode == 2 && c.alarmBase == 1 && c.alarmOn && !(TmrAlarmOnce(c) && c.alarmAt != 0 && c.alarmAt <= TmrLocalNow())) TmrAlarmRearm(i, true);
        r.lastSig.clear();
        TmrRender(i, false);
    }
    TmrRescheduleTick();
}
