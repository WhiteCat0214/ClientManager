// ClientManager 模組：設定視窗「計時工具」的整點報時分頁與音效來源選單
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。

static void TmrPageLoad(HWND dlg, SetCtx* c);

// ---- 顏色欄位：色碼框 + 色塊 (點色塊開系統調色盤) ----
struct SwatchPair { int sw, edit; };
static const SwatchPair kSwatches[] = {
    { MD_TEXTSWATCH, MD_TEXTCOLOR }, { MD_OUTSWATCH, MD_OUTLINE }, { MD_BGSWATCH, MD_BGCOLOR },          // 效能監控
    { SD_I_COLORSW, SD_I_COLOR }, { SD_I_NFGSW, SD_I_NFG }, { SD_I_NBGSW, SD_I_NBG }, { SD_I_NBCSW, SD_I_NBCOLOR },   // 圖片置頂 / 便利貼
    { SD_M_CROSSSW, SD_M_CROSSCOLOR },                                                                    // 放大鏡
    { SD_T_MTEXTSW, SD_T_MTEXT }, { SD_T_MOLSW, SD_T_MOLC }, { SD_T_MBGSW, SD_T_MBG },                   // 計時工具訊息
    { SD_T_CLKFRAMECSW, SD_T_CLKFRAMEC }, { SD_T_CLKBGCSW, SD_T_CLKBGC }, { SD_T_CLKTICKCSW, SD_T_CLKTICKC }, { SD_T_CLKNUMCSW, SD_T_CLKNUMC },
    { SD_T_CLKHANDCSW, SD_T_CLKHANDC }, { SD_T_CLKSECSW, SD_T_CLKSEC }, { SD_T_CLKHUBCSW, SD_T_CLKHUBC },   // 時鐘外觀
};
static const int kClkSwatches = 7, kClkSwatchFirst = 11;   // kSwatches 裡時鐘外觀的起點
static HBRUSH g_clkBrush[kClkSwatches];

static HBRUSH ClkSwatchBrush(int sw) {
    for (int k = 0; k < kClkSwatches; ++k) {
        if (kSwatches[kClkSwatchFirst + k].sw == sw) return g_clkBrush[k];
    }
    return NULL;
}
static void ClkSwatchUpdate(HWND dlg, int k) {
    UpdateColorSwatch(dlg, kSwatches[kClkSwatchFirst + k].edit, kSwatches[kClkSwatchFirst + k].sw, &g_clkBrush[k]);
}
static bool ClkSwatchOnEdit(HWND dlg, int edit) {
    for (int k = 0; k < kClkSwatches; ++k) {
        if (kSwatches[kClkSwatchFirst + k].edit == edit) {
            ClkSwatchUpdate(dlg, k);
            return true;
        }
    }
    return false;
}
static void ClkSwatchFree() {
    for (int k = 0; k < kClkSwatches; ++k) {
        if (g_clkBrush[k]) DeleteObject(g_clkBrush[k]);
        g_clkBrush[k] = NULL;
    }
}

// 輸入中的色碼是否已經完整 (便利貼外框色空白 = 自動，也算)
static bool ColorEditReady(HWND dlg, int edit) {
    for (size_t k = 0; k < sizeof(kSwatches) / sizeof(kSwatches[0]); ++k) {
        if (kSwatches[k].edit != edit) continue;
        wchar_t b[32];
        b[0] = 0;
        GetDlgItemTextW(dlg, edit, b, 32);
        bool ok = false;
        ParseHexColor(b, 0, &ok);
        return ok || (!b[0] && edit == SD_I_NBCOLOR);
    }
    return false;
}

// 色碼打完整就立即套用到預覽 (和離開欄位走同一條路)，游標位置不動
static void ColorEditPreview(HWND dlg, int id, HWND edit) {
    static bool busy = false;
    if (busy || GetFocus() != edit || !ColorEditReady(dlg, id)) return;
    busy = true;
    DWORD from = 0, to = 0;
    SendMessageW(edit, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
    SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(id, EN_KILLFOCUS), (LPARAM)edit);
    SendMessageW(edit, EM_SETSEL, from, to);
    busy = false;
}

// 目前焦點在輸入框時取消焦點 (觸發離開欄位的套用)。回傳 false = 焦點不在輸入框
static bool DlgDropEditFocus(HWND dlg) {
    HWND f = GetFocus();
    wchar_t cls[16];
    cls[0] = 0;
    if (!f || GetParent(f) != dlg || !GetClassNameW(f, cls, 16) || lstrcmpiW(cls, L"Edit") != 0) return false;
    SetFocus(dlg);
    if (GetFocus() == f) SetFocus(NULL);   // 對話框把焦點還給原本的欄位時
    return true;
}

// 點色塊：開系統調色盤，選好後寫回色碼框，並照「輸入完成」套用 (更新預覽)
static bool PickSwatchColor(HWND dlg, int sw) {
    for (size_t k = 0; k < sizeof(kSwatches) / sizeof(kSwatches[0]); ++k) {
        if (kSwatches[k].sw != sw) continue;
        HWND edit = GetDlgItem(dlg, kSwatches[k].edit);
        if (!edit || !IsWindowEnabled(edit)) return true;   // 欄位反灰時不開
        wchar_t b[32];
        b[0] = 0;
        GetWindowTextW(edit, b, 32);
        const unsigned cur = ParseHexColor(b, 0xFFFFFFu);
        static COLORREF custom[16];
        CHOOSECOLORW cc;
        ZeroMemory(&cc, sizeof(cc));
        cc.lStructSize = sizeof(cc);
        cc.hwndOwner = dlg;
        cc.rgbResult = RGB((cur >> 16) & 0xFF, (cur >> 8) & 0xFF, cur & 0xFF);
        cc.lpCustColors = custom;
        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (!ChooseColorW(&cc)) return true;
        const unsigned v = ((unsigned)GetRValue(cc.rgbResult) << 16) | ((unsigned)GetGValue(cc.rgbResult) << 8) | (unsigned)GetBValue(cc.rgbResult);
        SetWindowTextW(edit, Hex6(v).c_str());
        SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kSwatches[k].edit, EN_KILLFOCUS), (LPARAM)edit);
        return true;
    }
    return false;
}
static void TmrFillTimeFormats(HWND dlg, const TmrCfg& g);   // settings_timer.inl
static void TmrPageApplyEdits(HWND dlg, SetCtx* c);
static int g_chimeRule = 0;   // 時段清單目前選的規則

// ---- 測試播放 / 試聽：一顆按鈕切換「播放」與「停止」 ----
static int g_prevBtn = 0;         // 播放中的按鈕 (0 = 沒有)
static int g_prevGroup = 0;       // 哪一組
static WPARAM g_prevToken = 0;    // 用來分辨過期的「播完」通知

static void TmrPreviewLabels(HWND dlg) {
    static const int ids[11] = { TSND(0, 9), TSND(1, 9), SD_T_CHBELLPLAY, SD_T_CHDEFPLAY, SD_T_CHRPLAY,
                                 SD_T_CHTEST, SD_T_CHTEST_S, SD_T_CHTEST_T, SD_T_CHTESTHALF, SD_T_CHTESTHALF_S, SD_T_CHTESTHALF_T };
    static const int idle[11] = { S_TMR_SND_TEST, S_TMR_SND_TEST, S_CHM_PLAY, S_CHM_PLAY, S_CHM_PLAY,
                                  S_CHM_TEST, S_CHM_TEST, S_CHM_TEST, S_CHM_TESTHALF, S_CHM_TESTHALF, S_CHM_TESTHALF };
    for (int k = 0; k < 11; ++k) {
        const bool on = (ids[k] == g_prevBtn);
        SetDlgItemTextW(dlg, ids[k], T(on ? (k < 2 ? S_TMR_SND_STOPPLAY : S_TMR_SND_STOP) : idle[k]));
    }
}

static void TmrPreviewStop(HWND dlg) {
    if (!g_prevBtn) return;
    if (g_prevBtn == TSND(0, 9) || g_prevBtn == TSND(1, 9)) TmrSoundStop(g_prevGroup);
    else TmrChimeStop(g_prevGroup);
    g_prevBtn = 0;
    ++g_prevToken;
    TmrPreviewLabels(dlg);
}

// 按下按鈕：播放中 = 停止；否則停掉別的試聽，回傳 true 讓呼叫端開始播放
static bool TmrPreviewToggle(HWND dlg, int id) {
    const bool wasOn = (g_prevBtn == id);
    TmrPreviewStop(dlg);
    return !wasOn;
}

// 已經開始播放：按鈕改成「停止」，並請聲音執行緒播完時通知
static void TmrPreviewStarted(HWND dlg, int id, int group, bool chime, int set) {
    g_prevBtn = id;
    g_prevGroup = group;
    const WPARAM token = ++g_prevToken;
    SndPost([token, chime, group, set] { SndDoPreviewWatch(token, chime, group, set); });
    TmrPreviewLabels(dlg);
}

// 主視窗收到「播完了」
static void TmrPreviewDone(WPARAM token) {
    if (token != g_prevToken || !g_prevBtn) return;
    if (g_prevBtn == TSND(0, 9) || g_prevBtn == TSND(1, 9)) g_tmrRun[g_prevGroup].sndTest = false;
    g_prevBtn = 0;
    if (g_setDlg) TmrPreviewLabels(g_setDlg);
}

// ---- 音效來源：系統提示音 / 內建音效 / 自訂檔案 ----
static const int kSndSrcCustom = 4;

static int TmrSrcOf(const std::wstring& path) {
    if (path.empty()) return 0;
    for (int k = 0; k < kSndBuiltins; ++k) {
        if (path == kSndBuiltin[k].token) return k + 1;
    }
    return kSndSrcCustom;
}

static void TmrSrcFill(HWND dlg, int id) {
    static const int s[5] = { S_SND_SRC_BEEP, S_SND_SRC_G1, S_SND_SRC_TARA, S_SND_SRC_ALARM, S_SND_SRC_FILE };
    for (int k = 0; k < 5; ++k) ComboAdd(dlg, id, T(s[k]), k);
}

// 顯示目前的來源；路徑欄只有「自訂檔案」時顯示內容並可以編輯
static void TmrSrcShow(HWND dlg, int comboId, int editId, int browseId, const std::wstring& path, bool on) {
    const int src = TmrSrcOf(path);
    ComboSelectValue(dlg, comboId, src, L"?");
    ImgSetEditText(dlg, editId, src == kSndSrcCustom ? path : std::wstring());
    EnableWindow(GetDlgItem(dlg, comboId), on);
    EnableWindow(GetDlgItem(dlg, editId), on && src == kSndSrcCustom);
    EnableWindow(GetDlgItem(dlg, browseId), on && src == kSndSrcCustom);
}

// 使用者在選單選了一個來源；回傳 true = path 有改變。選「自訂檔案」會立刻開啟選檔視窗，取消就維持原本的
static bool TmrSrcPick(HWND dlg, int comboId, std::wstring& path) {
    const int v = ComboValue(dlg, comboId, 0);
    std::wstring p = path;
    if (v == kSndSrcCustom) {
        if (TmrSrcOf(path) != kSndSrcCustom) p.clear();
        if (!TmrBrowseSound(dlg, p)) return false;
    } else if (v >= 1 && v <= kSndBuiltins) {
        p = kSndBuiltin[v - 1].token;
    } else {
        p.clear();
    }
    if (p == path) return false;
    path = p;
    return true;
}

// 路徑欄的內容 (去掉「複製為路徑」的引號)；只有「自訂檔案」時才套用
static bool TmrSrcApplyEdit(HWND dlg, int editId, std::wstring& path) {
    if (TmrSrcOf(path) != kSndSrcCustom) return false;
    wchar_t buf[1024];
    buf[0] = 0;
    GetDlgItemTextW(dlg, editId, buf, 1000);
    std::wstring p = buf;
    if (p.size() >= 2 && p.front() == L'"' && p.back() == L'"') p = p.substr(1, p.size() - 2);
    if (p == path) return false;
    path = p;
    return true;
}

static std::wstring TmrSrcName(const std::wstring& path) {
    static const int s[4] = { S_SND_SRC_BEEP, S_SND_SRC_G1, S_SND_SRC_TARA, S_SND_SRC_ALARM };
    const int src = TmrSrcOf(path);
    if (src != kSndSrcCustom) return T(s[src]);
    const size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? path : path.substr(p + 1);
}

// ---- 整點報時分頁 ----
static const int kTmrRateText[8] = { S_TMR_RATE_N2, S_TMR_RATE_N1, S_TMR_RATE_0, S_TMR_RATE_1, S_TMR_RATE_2, S_TMR_RATE_3, S_TMR_RATE_4, S_TMR_RATE_5 };   // 語速 -2 ~ 5

static void TmrChimeFillCombos(HWND dlg, SetCtx* c) {
    static const int types[3] = { S_CHM_T_BELL, S_CHM_T_SOUND, S_CHM_T_TTS };
    for (int k = 0; k < 3; ++k) ComboAdd(dlg, SD_T_CHTYPE, T(types[k]), k);
    for (int v = 100; v >= 10; v -= 10) ComboAdd(dlg, SD_T_CHVOL, ComboLabel(1, v).c_str(), v);
    for (int ms = 1000; ms <= 6000; ms += 500) {
        wchar_t b[32];
        wsprintfW(b, L"%d.%d %s", ms / 1000, ms % 1000 / 100, T(S_CHM_SECONDS));
        ComboAdd(dlg, SD_T_CHGAP, b, ms);
    }
    TmrSrcFill(dlg, SD_T_CHBELL);
    TmrSrcFill(dlg, SD_T_CHDEF);
    TmrSrcFill(dlg, SD_T_CHRSND);
    ComboAdd(dlg, SD_T_CHVOICE, T(S_TMR_VOICE_DEF), 0);
    for (size_t k = 0; k < c->voices.size(); ++k) ComboAdd(dlg, SD_T_CHVOICE, c->voices[k].second.c_str(), (int)k + 1);
    for (int v = -2; v <= 5; ++v) ComboAdd(dlg, SD_T_CHRATE, T(kTmrRateText[v + 2]), v);
    for (int m = 0; m < 24 * 60; m += 30) {   // 時段的起訖：每半小時一個選項
        static const int times[4] = { SD_T_CHFROM, SD_T_CHTO, SD_T_CHRFROM, SD_T_CHRTO };
        for (int k = 0; k < 4; ++k) ComboAdd(dlg, times[k], TmrHm(m).c_str(), m);
    }
    static const int limits[][2] = { { SD_T_CHTEXT, 200 }, { SD_T_CHHALFTEXT, 200 },
                                     { SD_T_CHBELLPATH, 1000 }, { SD_T_CHDEFPATH, 1000 }, { SD_T_CHRPATH, 1000 } };
    for (size_t k = 0; k < sizeof(limits) / sizeof(limits[0]); ++k) SendDlgItemMessageW(dlg, limits[k][0], EM_LIMITTEXT, (WPARAM)limits[k][1], 0);
}

static std::wstring TmrRuleLabel(const TmrRule& r) { return TmrHm(r.from) + L" ~ " + TmrHm(r.to) + L"    " + TmrSrcName(r.sound); }

static void TmrChimeLoad(HWND dlg, SetCtx* c) {
    const TmrChime& h = g_tmr[c->tmrSel].chime;
    DlgSetChecked(dlg, SD_T_CHON, h.on);
    DlgSetChecked(dlg, SD_T_CHHALF, h.half);
    ComboSelectValue(dlg, SD_T_CHTYPE, h.type, L"?");
    ComboSelectValue(dlg, SD_T_CHVOL, h.vol, ComboLabel(1, h.vol));
    ComboSelectValue(dlg, SD_T_CHFROM, h.from, TmrHm(h.from));
    ComboSelectValue(dlg, SD_T_CHTO, h.to, TmrHm(h.to));
    ComboSelectValue(dlg, SD_T_CHGAP, h.gap, std::to_wstring(h.gap) + L" ms");
    TmrSrcShow(dlg, SD_T_CHBELL, SD_T_CHBELLPATH, SD_T_CHBELLBR, h.bell, true);
    TmrSrcShow(dlg, SD_T_CHDEF, SD_T_CHDEFPATH, SD_T_CHDEFBR, h.def, true);
    // 時段清單
    const int n = (int)h.rules.size();
    g_chimeRule = std::max(0, std::min(g_chimeRule, n - 1));
    HWND lb = GetDlgItem(dlg, SD_T_CHLIST);
    SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    for (int k = 0; k < n; ++k) SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)TmrRuleLabel(h.rules[(size_t)k]).c_str());
    if (n) SendMessageW(lb, LB_SETCURSEL, (WPARAM)g_chimeRule, 0);
    const bool has = n > 0;
    if (has) {
        const TmrRule& sr = h.rules[(size_t)g_chimeRule];
        ComboSelectValue(dlg, SD_T_CHRFROM, sr.from, TmrHm(sr.from));
        ComboSelectValue(dlg, SD_T_CHRTO, sr.to, TmrHm(sr.to));
    } else {   // 沒有規則：不顯示時間
        SendDlgItemMessageW(dlg, SD_T_CHRFROM, CB_SETCURSEL, (WPARAM)-1, 0);
        SendDlgItemMessageW(dlg, SD_T_CHRTO, CB_SETCURSEL, (WPARAM)-1, 0);
    }
    TmrSrcShow(dlg, SD_T_CHRSND, SD_T_CHRPATH, SD_T_CHRBR, has ? h.rules[(size_t)g_chimeRule].sound : std::wstring(), has);
    static const int needRule[3] = { SD_T_CHRFROM, SD_T_CHRTO, SD_T_CHRPLAY };
    for (int k = 0; k < 3; ++k) EnableWindow(GetDlgItem(dlg, needRule[k]), has);
    EnableWindow(GetDlgItem(dlg, SD_T_CHADD), n < kChimeRules);
    EnableWindow(GetDlgItem(dlg, SD_T_CHDEL), has);
    EnableWindow(GetDlgItem(dlg, SD_T_CHUP), has && g_chimeRule > 0);
    EnableWindow(GetDlgItem(dlg, SD_T_CHDOWN), has && g_chimeRule < n - 1);
    // 朗讀
    ImgSetEditText(dlg, SD_T_CHTEXT, h.text);
    ImgSetEditText(dlg, SD_T_CHHALFTEXT, h.halfText);
    int sel = h.voice.empty() ? 0 : -1;
    for (size_t k = 0; k < c->voices.size(); ++k) {
        if (c->voices[k].first == h.voice) sel = (int)k + 1;
    }
    ComboSelectValue(dlg, SD_T_CHVOICE, sel, h.voice);
    ComboSelectValue(dlg, SD_T_CHRATE, h.rate, T(kTmrRateText[h.rate + 2]));
}

// 輸入框的內容寫回設定 (不儲存)；回傳 true = 有改變
static bool TmrChimeApplyEdits(HWND dlg, SetCtx* c) {
    TmrChime& h = g_tmr[c->tmrSel].chime;
    const TmrChime before = h;
    wchar_t buf[256];
    auto text = [&](int id) -> std::wstring {
        buf[0] = 0;
        GetDlgItemTextW(dlg, id, buf, 201);
        return buf;
    };
    const std::wstring t = text(SD_T_CHTEXT), ht = text(SD_T_CHHALFTEXT);
    h.text = t;
    h.halfText = ht;
    if (t.empty()) {   // 清空 = 發音人語系的預設
        h.text = TtsDefaultText(S_CHM_DEF_TEXT, h.voice);
        ImgSetEditText(dlg, SD_T_CHTEXT, h.text);
    }
    if (ht.empty()) {
        h.halfText = TtsDefaultText(S_CHM_DEF_TEXT, h.voice);
        ImgSetEditText(dlg, SD_T_CHHALFTEXT, h.halfText);
    }
    TmrSrcApplyEdit(dlg, SD_T_CHBELLPATH, h.bell);
    TmrSrcApplyEdit(dlg, SD_T_CHDEFPATH, h.def);
    if (g_chimeRule >= 0 && g_chimeRule < (int)h.rules.size()) {
        TmrRule& r = h.rules[(size_t)g_chimeRule];
        TmrSrcApplyEdit(dlg, SD_T_CHRPATH, r.sound);
    }
    return !(h == before);
}

static void TmrChimeCommand(HWND dlg, SetCtx* c, int id, int code) {
    const int i = c->tmrSel;
    TmrChime& h = g_tmr[i].chime;
    const bool click = (code == BN_CLICKED), sel = (code == CBN_SELCHANGE);
    const bool hasRule = g_chimeRule >= 0 && g_chimeRule < (int)h.rules.size();
    bool changed = false;
    switch (id) {
    case SD_T_CHBELLPATH: case SD_T_CHDEFPATH: case SD_T_CHRPATH:
    case SD_T_CHTEXT: case SD_T_CHHALFTEXT:
        if (code != EN_KILLFOCUS) return;
        changed = TmrChimeApplyEdits(dlg, c);
        break;
    case SD_T_CHFROM: if (sel) { h.from = ComboValue(dlg, id, h.from); changed = true; } break;
    case SD_T_CHTO: if (sel) { h.to = ComboValue(dlg, id, h.to); changed = true; } break;
    case SD_T_CHRFROM: if (sel && hasRule) { h.rules[(size_t)g_chimeRule].from = ComboValue(dlg, id, 0); changed = true; } break;
    case SD_T_CHRTO: if (sel && hasRule) { h.rules[(size_t)g_chimeRule].to = ComboValue(dlg, id, 0); changed = true; } break;
    case SD_T_CHON: if (click) { h.on = DlgChecked(dlg, id); changed = true; } break;
    case SD_T_CHHALF: if (click) { h.half = DlgChecked(dlg, id); changed = true; } break;
    case SD_T_CHTYPE: if (sel) { TmrPreviewStop(dlg); h.type = ComboValue(dlg, id, h.type); changed = true; } break;
    case SD_T_CHVOL: if (sel) { h.vol = ComboValue(dlg, id, h.vol); changed = true; } break;
    case SD_T_CHGAP: if (sel) { h.gap = ComboValue(dlg, id, h.gap); changed = true; } break;
    case SD_T_CHVOICE:
        if (sel) {
            const std::wstring old = h.voice;
            const int d = ComboValue(dlg, id, 0);
            if (d == 0) h.voice.clear();
            else if (d >= 1 && d <= (int)c->voices.size()) h.voice = c->voices[(size_t)d - 1].first;
            if (h.voice != old) {   // 仍是預設的朗讀文字跟著發音人語系
                const int from = TtsVoiceLang(old), to = TtsVoiceLang(h.voice);
                if (VoiceLangRefresh(h.text, S_CHM_DEF_TEXT, from, to)) ImgSetEditText(dlg, SD_T_CHTEXT, h.text);
                if (VoiceLangRefresh(h.halfText, S_CHM_DEF_TEXT, from, to)) ImgSetEditText(dlg, SD_T_CHHALFTEXT, h.halfText);
            }
            changed = true;
        }
        break;
    case SD_T_CHRATE: if (sel) { h.rate = std::max(-2, std::min(5, ComboValue(dlg, id, h.rate))); changed = true; } break;
    case SD_T_CHBELL: if (sel) { changed = TmrSrcPick(dlg, id, h.bell); if (!changed) TmrPageLoad(dlg, c); } break;
    case SD_T_CHDEF: if (sel) { changed = TmrSrcPick(dlg, id, h.def); if (!changed) TmrPageLoad(dlg, c); } break;
    case SD_T_CHRSND: if (sel && hasRule) { changed = TmrSrcPick(dlg, id, h.rules[(size_t)g_chimeRule].sound); if (!changed) TmrPageLoad(dlg, c); } break;
    case SD_T_CHBELLBR: case SD_T_CHDEFBR: case SD_T_CHRBR: {
        if (!click || (id == SD_T_CHRBR && !hasRule)) return;
        std::wstring& path = id == SD_T_CHBELLBR ? h.bell : (id == SD_T_CHDEFBR ? h.def : h.rules[(size_t)g_chimeRule].sound);
        std::wstring p = path;
        if (TmrBrowseSound(dlg, p)) {
            path = p;
            changed = true;
        }
        break;
    }
    case SD_T_CHTEXTDEF: case SD_T_CHHALFDEF:   // 恢復預設：用目前發音人語系的範本
        if (!click) return;
        (id == SD_T_CHTEXTDEF ? h.text : h.halfText) = TtsDefaultText(S_CHM_DEF_TEXT, h.voice);
        changed = true;
        break;
    case SD_T_CHLIST:
        if (code == LBN_SELCHANGE) {
            const int k = (int)SendDlgItemMessageW(dlg, SD_T_CHLIST, LB_GETCURSEL, 0, 0);
            if (k >= 0 && k != g_chimeRule) {
                TmrPageApplyEdits(dlg, c);   // 先套用上一條規則還沒套用的輸入
                g_chimeRule = k;
                TmrPageLoad(dlg, c);
            }
        }
        return;
    case SD_T_CHADD:
        if (click && (int)h.rules.size() < kChimeRules) {
            TmrRule r;
            r.from = 6 * 60;
            r.to = 11 * 60 + 30;
            r.sound = h.def;
            h.rules.push_back(r);
            g_chimeRule = (int)h.rules.size() - 1;
            changed = true;
        }
        break;
    case SD_T_CHDEL:
        if (click && hasRule) {
            h.rules.erase(h.rules.begin() + g_chimeRule);
            changed = true;
        }
        break;
    case SD_T_CHUP:
    case SD_T_CHDOWN: {
        const int to = g_chimeRule + (id == SD_T_CHUP ? -1 : 1);
        if (click && hasRule && to >= 0 && to < (int)h.rules.size()) {
            std::swap(h.rules[(size_t)g_chimeRule], h.rules[(size_t)to]);
            g_chimeRule = to;
            changed = true;
        }
        break;
    }
    case SD_T_CHTEST: case SD_T_CHTESTHALF: case SD_T_CHTEST_S: case SD_T_CHTESTHALF_S: case SD_T_CHTEST_T: case SD_T_CHTESTHALF_T: case SD_T_CHBELLPLAY: case SD_T_CHDEFPLAY: case SD_T_CHRPLAY:
        if (!click || (id == SD_T_CHRPLAY && !hasRule) || !TmrPreviewToggle(dlg, id)) return;
        TmrPageApplyEdits(dlg, c);
        if (id == SD_T_CHTEST || id == SD_T_CHTEST_S || id == SD_T_CHTEST_T) TmrChimeTest(i, false);
        else if (id == SD_T_CHTESTHALF || id == SD_T_CHTESTHALF_S || id == SD_T_CHTESTHALF_T) TmrChimeTest(i, true);
        else TmrChimePreview(i, id == SD_T_CHBELLPLAY ? h.bell : (id == SD_T_CHDEFPLAY ? h.def : h.rules[(size_t)g_chimeRule].sound));
        TmrPreviewStarted(dlg, id, i, true, 0);
        return;
    default: return;
    }
    if (!changed) return;
    if (id == SD_T_CHON && !h.on) TmrChimeStop(i);
    TmrSaveAll(i);
    TmrPageLoad(dlg, c);
}
