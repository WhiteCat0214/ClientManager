// ClientManager 模組：設定視窗：計時工具頁
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  倒數/計時器頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)，做法同圖片置頂頁
//  上方：全域開關與計時器選擇；下方用標籤頁分成「基本」「預先提醒」「結束通知」「結束音效」
//  音效設定有兩組 (結束音效、預先提醒音效)，各自獨立，控制項的編號為 TSND(組別, 項目)
// ---------------------------------------------------------------------------
static const int kTmrMsgSizes[] = { 12, 14, 16, 18, 20, 24, 28, 32, 36, 48, 64, 72 };
static const int kTmrMsgSizeCount = (int)(sizeof(kTmrMsgSizes) / sizeof(kTmrMsgSizes[0]));
static const int kTmrRateText[8] = { S_TMR_RATE_N2, S_TMR_RATE_N1, S_TMR_RATE_0, S_TMR_RATE_1, S_TMR_RATE_2, S_TMR_RATE_3, S_TMR_RATE_4, S_TMR_RATE_5 };   // 語速 -2 ~ 5

static void SelectPage(HWND dlg, SetCtx* c, int page);
static const int kTmrTabText[4] = { S_TMR_TAB_BASIC, S_TMR_TAB_PRE, S_TMR_TAB_MSG, S_TMR_TAB_SND };

// 正計時模式沒有預先提醒 / 結束通知 / 結束音效：只顯示「基本」標籤；倒數與鬧鐘顯示全部 4 個
static void TmrUpdateTabs(HWND dlg, SetCtx* c) {
    HWND tab = GetDlgItem(dlg, SD_T_TAB);
    int want = (g_tmr[c->tmrSel].mode == 1) ? 1 : 4;   // 只有正計時 (碼錶) 沒有預先提醒 / 結束通知 / 結束音效
    SendMessageW(tab, TMT_SETCOUNT, (WPARAM)want, 0);
    if (c->tmrTab >= want) {   // 目前顯示的標籤頁被隱藏了：回到「基本」
        c->tmrTab = 0;
        SendMessageW(tab, TMT_SETSEL, 0, 0);
        SelectPage(dlg, c, c->page);
    }
}

// 控制項在目前的狀態下是否要顯示 (pg 是 pageOf 的第二個值：1000 + n = 標籤頁 n，1100 + n = 只在倒數模式、1200 + n = 只在鬧鐘模式、1300 + n = 只在鬧鐘的「指定星期」，n 都是標籤頁)
static bool TmrPgVisible(SetCtx* c, WORD id, int pg, int page) {
    if (page != SP_TMR) return false;
    if (id >= SD_T_PRE0 && id <= SD_T_PRE4 && (size_t)(id - SD_T_PRE0) >= g_tmrPresetSec.size()) return false;   // 沒有設定的預設時間按鈕
    if (pg >= 1300) return c->tmrTab == pg - 1300 && g_tmr[c->tmrSel].mode == 2 && g_tmr[c->tmrSel].alarmRepeat == 1;
    if (pg >= 1200) return c->tmrTab == pg - 1200 && g_tmr[c->tmrSel].mode == 2;
    if (pg >= 1100) return c->tmrTab == pg - 1100 && g_tmr[c->tmrSel].mode == 0;
    return c->tmrTab == pg - 1000;
}

// 切換模式 / 計時器後，重新決定各控制項的顯示 (正計時時隱藏倒數專用的項目)
static void TmrApplyVisibility(HWND dlg, SetCtx* c) {
    if (c->page != SP_TMR) return;
    for (size_t k = 0; k < c->pageOf.size(); ++k) {
        int pg = c->pageOf[k].second;
        if (pg < 1000) continue;
        HWND h = GetDlgItem(dlg, c->pageOf[k].first);
        if (h) ShowWindow(h, TmrPgVisible(c, c->pageOf[k].first, pg, SP_TMR) ? SW_SHOWNA : SW_HIDE);
    }
    NoteFitLayout(dlg);   // 顯示的列不同，分頁框高度跟著調整
}

static void TmrNotifyDlg() {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_TMRCHANGED, 0, 0);
}

static void TmrPageFillSel(HWND dlg, SetCtx* c) {
    HWND cb = GetDlgItem(dlg, SD_T_SEL);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    if (c->tmrSel >= g_tmrCount) c->tmrSel = g_tmrCount - 1;
    for (int k = 0; k < g_tmrCount; ++k) {
        wchar_t b[64];
        wsprintfW(b, T(S_TMR_GROUPN), k + 1);
        std::wstring s = b;
        if (!g_tmr[k].name.empty()) {
            s += L" - ";
            s += g_tmr[k].name;
        }
        ComboAdd(dlg, SD_T_SEL, s.c_str(), k);
    }
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)c->tmrSel, 0);
}

static void TmrUpdateSwatch(HWND dlg, SetCtx* c, int idx) {
    static const int editIds[3] = { SD_T_MTEXT, SD_T_MOLC, SD_T_MBG };
    static const int swIds[3] = { SD_T_MTEXTSW, SD_T_MOLSW, SD_T_MBGSW };
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, editIds[idx], b, 32);
    bool ok = false;
    unsigned int v = ParseHexColor(b, 0, &ok);
    COLORREF col = ok ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (c->tmSw[idx]) DeleteObject(c->tmSw[idx]);
    c->tmSw[idx] = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, swIds[idx]), NULL, TRUE);
}

static int CALLBACK TmrFontEnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lp) {
    std::set<std::wstring>* s = (std::set<std::wstring>*)lp;
    if (lf->lfFaceName[0] && lf->lfFaceName[0] != L'@') s->insert(lf->lfFaceName);   // @ 開頭是直排字型
    return 1;
}

static void TmrPageLoad(HWND dlg, SetCtx* c) {
    int i = c->tmrSel;
    const TmrCfg& g = g_tmr[i];
    DlgSetChecked(dlg, SD_T_MASTER, g_tmrMaster);
    TmrPageFillSel(dlg, c);
    TmrUpdateTabs(dlg, c);
    EnableWindow(GetDlgItem(dlg, SD_T_ADD), g_tmrCount < kTmrCount);   // 新增 / 刪除：有上限、至少保留 1 組
    EnableWindow(GetDlgItem(dlg, SD_T_DEL), g_tmrCount > 1);
    // 基本
    DlgSetChecked(dlg, SD_T_ENABLE, g.enabled);
    DlgSetChecked(dlg, SD_T_LOCK, g.locked);
    ImgSetEditText(dlg, SD_T_NAME, g.name);
    ComboSelectValue(dlg, SD_T_MODE, g.mode, L"?");
    ImgSetEditInt(dlg, SD_T_H, g.durSec / 3600, false);
    ImgSetEditInt(dlg, SD_T_M, g.durSec / 60 % 60, false);
    ImgSetEditInt(dlg, SD_T_S, g.durSec % 60, false);
    ComboSelectValue(dlg, SD_T_RUNMODE, g.runMode, L"?");
    ImgSetEditInt(dlg, SD_T_REPEAT, g.repeatMax, false);
    DlgSetChecked(dlg, SD_T_NOTIFYEACH, g.notifyEach);
    ComboSelectValue(dlg, SD_T_FONT, g.fontPt, ComboLabel(0, g.fontPt));
    DlgSetChecked(dlg, SD_T_MINI, g.mini);
    // 預先提醒
    ImgSetEditInt(dlg, SD_T_PRESEC, g.mode == 2 ? g.alarmPreMin : g.preSec, false);   // 鬧鐘：提前幾分鐘；倒數：剩餘幾秒
    SetWindowTextW(GetDlgItem(dlg, SD_T_PRELBL), T(g.mode == 2 ? S_TMR_PREMIN : S_TMR_PRESEC));
    ImgSetEditInt(dlg, SD_T_PREFLASH, g.preFlash, false);
    // 鬧鐘
    {
        wchar_t tb2[8];
        wsprintfW(tb2, L"%02d", g.alarmH);
        ComboSelectValue(dlg, SD_T_AH, g.alarmH, tb2);
        wsprintfW(tb2, L"%02d", g.alarmM);
        ComboSelectValue(dlg, SD_T_AM, g.alarmM, tb2);
        wsprintfW(tb2, L"%02d", g.alarmS);
        ComboSelectValue(dlg, SD_T_AS, g.alarmS, tb2);
    }
    ComboSelectValue(dlg, SD_T_AREP, g.alarmRepeat, L"?");
    {   // 星期：「一次性」時全部勾選並反灰，「指定星期」時才可以選
        bool weekly = (g.alarmRepeat == 1);
        for (int k = 0; k < 7; ++k) {
            DlgSetChecked(dlg, SD_T_AD0 + k, weekly ? (((g.alarmDays >> k) & 1) != 0) : true);
            EnableWindow(GetDlgItem(dlg, SD_T_AD0 + k), weekly);
        }
    }
    ComboSelectValue(dlg, SD_T_BGOP, g.bgTransp, ComboLabel(1, g.bgTransp));
    ImgSetEditText(dlg, SD_T_PMSG, g.preMsg);
    // 結束通知 (訊息)
    ImgSetEditText(dlg, SD_T_MSG, g.msg);
    ComboSelectValue(dlg, SD_T_MPOS, g.msgPos, L"?");
    {
        HWND cb = GetDlgItem(dlg, SD_T_MFACE);
        int idx = (int)SendMessageW(cb, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)g.msgFont.c_str());
        if (idx < 0) idx = (int)SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)g.msgFont.c_str());
        SendMessageW(cb, CB_SETCURSEL, (WPARAM)idx, 0);
    }
    ComboSelectValue(dlg, SD_T_MSIZE, g.msgSize, ComboLabel(0, g.msgSize));
    ComboSelectValue(dlg, SD_T_MOL, g.msgOutline, L"?");
    ImgSetEditText(dlg, SD_T_MTEXT, HexColorText(g.msgText));
    ImgSetEditText(dlg, SD_T_MOLC, HexColorText(g.msgOutlineC));
    ImgSetEditText(dlg, SD_T_MBG, HexColorText(g.msgBg));
    for (int k = 0; k < 3; ++k) TmrUpdateSwatch(dlg, c, k);
    ComboSelectValue(dlg, SD_T_MOPA, g.msgOpacity, ComboLabel(1, g.msgOpacity));
    ImgSetEditInt(dlg, SD_T_MDUR, g.msgDurSec, false);
    // 音效：結束音效 (組別 0) 與預先提醒音效 (組別 1)
    for (int set = 0; set < 2; ++set) {
        const TmrSnd& sn = g.snd[set];
        DlgSetChecked(dlg, TSND(set, 0), sn.file);
        ImgSetEditText(dlg, TSND(set, 1), sn.path);
        DlgSetChecked(dlg, TSND(set, 3), sn.tts);
        ImgSetEditText(dlg, TSND(set, 4), sn.ttsText);
        int sel = 0;   // 0 = 系統預設
        for (size_t k = 0; k < c->voices.size(); ++k) {
            if (c->voices[k].first == sn.voice) sel = (int)k + 1;
        }
        if (sel == 0 && !sn.voice.empty()) sel = 100000;   // 設定檔裡的語音這台電腦沒有：保留原值
        ComboSelectValue(dlg, TSND(set, 5), sel, sn.voice);
        {
            int ri = std::max(-2, std::min(5, sn.rate));
            ComboSelectValue(dlg, TSND(set, 6), ri, T(kTmrRateText[ri + 2]));
        }
        ComboSelectValue(dlg, TSND(set, 7), sn.volume, ComboLabel(1, sn.volume));
        if (set == 0) DlgSetChecked(dlg, TSND(0, 8), sn.loop);
        EnableWindow(GetDlgItem(dlg, TSND(set, 1)), sn.file);
        EnableWindow(GetDlgItem(dlg, TSND(set, 2)), sn.file);
        EnableWindow(GetDlgItem(dlg, TSND(set, 4)), sn.tts);
        EnableWindow(GetDlgItem(dlg, TSND(set, 5)), sn.tts);
        EnableWindow(GetDlgItem(dlg, TSND(set, 6)), sn.tts);
    }
    // 依選項啟用 / 停用相關欄位
    bool cd = (g.mode == 0);
    bool rep = cd && g.runMode == 1;
    EnableWindow(GetDlgItem(dlg, SD_T_H), cd);
    EnableWindow(GetDlgItem(dlg, SD_T_M), cd);
    EnableWindow(GetDlgItem(dlg, SD_T_S), cd);
    for (int k = 0; k < 5; ++k) EnableWindow(GetDlgItem(dlg, SD_T_PRE0 + k), cd && k < (int)g_tmrPresetSec.size());
    EnableWindow(GetDlgItem(dlg, SD_T_RUNMODE), cd);
    EnableWindow(GetDlgItem(dlg, SD_T_REPEAT), rep);
    EnableWindow(GetDlgItem(dlg, SD_T_NOTIFYEACH), rep);
    EnableWindow(GetDlgItem(dlg, SD_T_PRESEC), g.mode != 1);   // 預先提醒適用於倒數與鬧鐘
    EnableWindow(GetDlgItem(dlg, SD_T_PREFLASH), g.mode != 1);
    EnableWindow(GetDlgItem(dlg, SD_T_MRESET), g.msgPos == 2);   // 重置位置只有自訂位置才需要
    EnableWindow(GetDlgItem(dlg, SD_T_MOLC), g.msgOutline > 0);
    TmrApplyVisibility(dlg, c);
}

// 把輸入欄位的內容套用到目前選擇的計時器；只處理和目前不同的欄位
static void TmrPageApplyEdits(HWND dlg, SetCtx* c) {
    int i = c->tmrSel;
    TmrCfg& g = g_tmr[i];
    bool changed = false, nameCh = false, durCh = false, alarmCh = false;
    wchar_t buf[1100];
    BOOL ok = FALSE;
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_T_NAME, buf, 41);
    if (g.name != buf) {
        g.name = buf;
        nameCh = changed = true;
    }
    if (g.mode == 0) {
        BOOL okh = FALSE, okm = FALSE, oks = FALSE;
        UINT h = GetDlgItemInt(dlg, SD_T_H, &okh, FALSE);
        UINT m = GetDlgItemInt(dlg, SD_T_M, &okm, FALSE);
        UINT s = GetDlgItemInt(dlg, SD_T_S, &oks, FALSE);
        if (okh && okm && oks) {
            long long total = (long long)std::min<UINT>(h, 999) * 3600 + (long long)std::min<UINT>(m, 99999) * 60 + (long long)std::min<UINT>(s, 9999999);
            if (total < 1) total = 1;
            if (total > kTmrMaxSec) total = kTmrMaxSec;
            if ((int)total != g.durSec) {
                g.durSec = (int)total;
                durCh = changed = true;
            }
        }
    }
    UINT rp = GetDlgItemInt(dlg, SD_T_REPEAT, &ok, FALSE);
    if (ok && (int)std::min<UINT>(rp, 9999) != g.repeatMax) {
        g.repeatMax = (int)std::min<UINT>(rp, 9999);
        changed = true;
    }
    UINT pr = GetDlgItemInt(dlg, SD_T_PRESEC, &ok, FALSE);
    if (ok) {
        if (g.mode == 2) {   // 鬧鐘的預先提醒單位是分鐘
            int v = (int)std::min<UINT>(pr, 1440);
            if (v != g.alarmPreMin) {
                g.alarmPreMin = v;
                changed = alarmCh = true;
            }
        } else if ((int)std::min<UINT>(pr, 3600) != g.preSec) {
            g.preSec = (int)std::min<UINT>(pr, 3600);
            changed = true;
        }
    }
    UINT pf = GetDlgItemInt(dlg, SD_T_PREFLASH, &ok, FALSE);
    if (ok && (int)std::min<UINT>(pf, 3600) != g.preFlash) {
        g.preFlash = (int)std::min<UINT>(pf, 3600);
        changed = true;
    }
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_T_PMSG, buf, 200);
    if (g.preMsg != buf) {
        g.preMsg = buf;
        changed = true;
    }
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_T_MSG, buf, 200);
    if (g.msg != buf) {
        g.msg = buf;
        changed = true;
    }
    UINT md = GetDlgItemInt(dlg, SD_T_MDUR, &ok, FALSE);
    if (ok && (int)std::min<UINT>(md, 3600) != g.msgDurSec) {
        g.msgDurSec = (int)std::min<UINT>(md, 3600);
        changed = true;
    }
    for (int set = 0; set < 2; ++set) {
        TmrSnd& sn = g.snd[set];
        buf[0] = 0;
        GetDlgItemTextW(dlg, TSND(set, 1), buf, 1000);
        std::wstring p = buf;
        if (p.size() >= 2 && p.front() == L'"' && p.back() == L'"') p = p.substr(1, p.size() - 2);   // 貼上「複製為路徑」時會帶引號
        if (p != sn.path) {
            sn.path = p;
            changed = true;
        }
        buf[0] = 0;
        GetDlgItemTextW(dlg, TSND(set, 4), buf, 200);
        if (sn.ttsText != buf) {
            sn.ttsText = buf;
            changed = true;
        }
    }
    {
        static const int editIds[3] = { SD_T_MTEXT, SD_T_MOLC, SD_T_MBG };
        unsigned* cur[3] = { &g.msgText, &g.msgOutlineC, &g.msgBg };
        for (int k = 0; k < 3; ++k) {
            buf[0] = 0;
            GetDlgItemTextW(dlg, editIds[k], buf, 16);
            bool cok = false;
            unsigned int v = ParseHexColor(buf, *cur[k], &cok);
            if (!cok) {
                ImgSetEditText(dlg, editIds[k], HexColorText(*cur[k]));   // 格式不對時還原成目前的顏色
            } else if (v != *cur[k]) {
                *cur[k] = v;
                changed = true;
            }
        }
    }
    if (!changed) return;
    TmrSaveAll(i);
    if (durCh) TmrReset(i);   // 倒數時間改變：回到初始狀態
    TmrSync(i);
    if (alarmCh) TmrAlarmRearm(i, true);   // 鬧鐘的時間 / 預先提醒改變：重新計算下一次響鈴
    if (nameCh) TmrPageFillSel(dlg, c);
    TmrPageLoad(dlg, c);
}

// 音效控制項 (組別 set = 0 結束音效、1 預先提醒音效；idx = 項目編號)
static void TmrSndCommand(HWND dlg, SetCtx* c, int set, int idx, int code) {
    int i = c->tmrSel;
    TmrSnd& sn = g_tmr[i].snd[set];
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    int id = TSND(set, idx);
    switch (idx) {
    case 0:
        if (click) {
            sn.file = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case 2:
        if (click) {
            std::wstring p = sn.path;
            if (TmrBrowseSound(dlg, p)) {
                sn.path = p;
                TmrSaveAll(i);
                TmrPageLoad(dlg, c);
            }
        }
        break;
    case 3:
        if (click) {
            sn.tts = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case 5:
        if (sel) {
            int d = ComboValue(dlg, id, 0);
            if (d == 0) sn.voice.clear();
            else if (d >= 1 && d <= (int)c->voices.size()) sn.voice = c->voices[(size_t)d - 1].first;
            TmrSaveAll(i);
        }
        break;
    case 6:
        if (sel) {
            sn.rate = std::max(-2, std::min(5, ComboValue(dlg, id, sn.rate)));
            TmrSaveAll(i);
        }
        break;
    case 7:
        if (sel) {
            sn.volume = std::max(0, std::min(100, ComboValue(dlg, id, sn.volume)));
            TmrSaveAll(i);
        }
        break;
    case 8:
        if (click) {
            sn.loop = DlgChecked(dlg, id);
            TmrSaveAll(i);
        }
        break;
    case 9:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            TmrSoundTest(i, set);
        }
        break;
    case 10:
        if (click) TmrSoundStop(i);
        break;
    default:   // 路徑、朗讀內容：離開欄位時套用
        if (code == EN_KILLFOCUS) TmrPageApplyEdits(dlg, c);
        break;
    }
    if (click || sel) {   // 音效設定有變：背景預熱新的檔案 / 語音，並預先準備好
        TmrPrime();
        TmrWarm(i);
    }
}

// 處理倒數/計時器頁的控制項；回傳 true = 已處理
static bool TmrPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_T_MASTER || id > SD_T_LAST) return false;
    if (id == SD_T_TAB) {
        if (code == TMN_SEL) {   // 使用者按了另一個標籤
            c->tmrTab = (int)SendMessageW(GetDlgItem(dlg, SD_T_TAB), TMT_GETSEL, 0, 0);
            SelectPage(dlg, c, c->page);
        }
        return true;
    }
    if (code == EN_CHANGE) {
        if (id == SD_T_MTEXT) TmrUpdateSwatch(dlg, c, 0);
        else if (id == SD_T_MOLC) TmrUpdateSwatch(dlg, c, 1);
        else if (id == SD_T_MBG) TmrUpdateSwatch(dlg, c, 2);
        return true;
    }
    if (id == SD_T_MTEXTSW || id == SD_T_MOLSW || id == SD_T_MBGSW) return true;
    if (id >= SD_T_SND0) {
        int rel = id - SD_T_SND0;
        TmrSndCommand(dlg, c, rel / 16, rel % 16, code);
        return true;
    }
    int i = c->tmrSel;
    TmrCfg& g = g_tmr[i];
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_T_MASTER:
        if (click) {
            g_tmrMaster = DlgChecked(dlg, id);
            SaveInt(L"TimerMaster", g_tmrMaster ? 1 : 0);
            TmrSyncAll();
        }
        break;
    case SD_T_SEL:
        if (sel) {
            int ns = ComboValue(dlg, id, c->tmrSel);   // 先讀取新選的組別 (套用輸入時會重新載入此頁，下拉選單會被重設回舊的選擇)
            TmrPageApplyEdits(dlg, c);   // 再套用上一組還沒套用的輸入
            c->tmrSel = std::max(0, std::min(g_tmrCount - 1, ns));
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_ADD:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            int n = TmrAddGroup();
            if (n >= 0) {
                c->tmrSel = n;
                TmrPageLoad(dlg, c);
            }
        }
        break;
    case SD_T_DEL:
        if (click) {
            wchar_t lb[64];
            wsprintfW(lb, T(S_TMR_GROUPN), i + 1);
            std::wstring label = lb;
            if (!g.name.empty()) label += L" - " + g.name;
            wchar_t mb[512];
            wsprintfW(mb, T(S_GRP_DEL_CONFIRM), label.c_str());
            if (MessageBoxW(dlg, mb, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                TmrDeleteGroup(i);
                c->tmrSel = std::min(i, g_tmrCount - 1);
                TmrPageLoad(dlg, c);
            }
        }
        break;
    case SD_T_AH:
    case SD_T_AM:
    case SD_T_AS:
        if (sel) {
            int v = ComboValue(dlg, id, 0);
            if (id == SD_T_AH) g.alarmH = std::max(0, std::min(23, v));
            else if (id == SD_T_AM) g.alarmM = std::max(0, std::min(59, v));
            else g.alarmS = std::max(0, std::min(59, v));
            TmrSaveAll(i);
            TmrAlarmRearm(i, true);
            TmrSync(i);
        }
        break;
    case SD_T_BGOP:
        if (sel) {
            g.bgTransp = std::max(0, std::min(100, ComboValue(dlg, id, g.bgTransp)));
            TmrSaveAll(i);
            TmrSync(i);
        }
        break;
    case SD_T_AREP:
        if (sel) {
            g.alarmRepeat = ComboValue(dlg, id, g.alarmRepeat);
            if (g.alarmRepeat == 1 && g.alarmDays == 0) g.alarmDays = 0x7F;   // 指定星期但一天都沒勾：預設每天
            TmrSaveAll(i);
            TmrAlarmRearm(i, true);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_ENABLE:
        if (click) {
            g.enabled = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrSync(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_LOCK:
        if (click) {
            g.locked = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrRescheduleTick();   // 鎖定位置：非圖示的地方點擊穿透，需要定時檢查滑鼠的位置
        }
        break;
    case SD_T_MODE:
        if (sel) {
            g.mode = ComboValue(dlg, id, g.mode);
            TmrSaveAll(i);
            TmrReset(i);   // 切換模式：回到初始狀態
            TmrSync(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_RUNMODE:
        if (sel) {
            g.runMode = ComboValue(dlg, id, g.runMode);
            TmrSaveAll(i);
            TmrSync(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_NOTIFYEACH:
        if (click) {
            g.notifyEach = DlgChecked(dlg, id);
            TmrSaveAll(i);
        }
        break;
    case SD_T_FONT:
        if (sel) {
            g.fontPt = ComboValue(dlg, id, g.fontPt);
            TmrSaveAll(i);
            TmrSync(i);
        }
        break;
    case SD_T_MINI:
        if (click) {
            g.mini = DlgChecked(dlg, id);
            g_tmrRun[i].miniSuspended = false;
            TmrSaveAll(i);
            TmrSync(i);
        }
        break;
    case SD_T_PMTEST:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            TmrMsgTest(i, 1);   // 預先提醒的訊息 (格式沿用結束通知的設定)
        }
        break;
    case SD_T_MPOS:
        if (sel) {
            g.msgPos = ComboValue(dlg, id, g.msgPos);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_MRESET:
        if (click) {   // 自訂位置回到預設
            g.msgMonitor.clear();
            g.msgX = 400;
            g.msgY = 200;
            TmrSaveAll(i);
            if (g_tmrRun[i].msgHwnd) TmrPlaceMsg(i);
        }
        break;
    case SD_T_MFACE:
        if (sel) {
            wchar_t b[128];
            b[0] = 0;
            LRESULT cs = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
            if (cs >= 0) SendDlgItemMessageW(dlg, id, CB_GETLBTEXT, (WPARAM)cs, (LPARAM)b);
            if (b[0]) {
                g.msgFont = b;
                TmrSaveAll(i);
                TmrSync(i);   // 字型也套用到計時器視窗
            }
        }
        break;
    case SD_T_MSIZE:
        if (sel) {
            g.msgSize = ComboValue(dlg, id, g.msgSize);
            TmrSaveAll(i);
        }
        break;
    case SD_T_MOL:
        if (sel) {
            g.msgOutline = ComboValue(dlg, id, g.msgOutline);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_MOPA:
        if (sel) {
            g.msgOpacity = ComboValue(dlg, id, g.msgOpacity);
            TmrSaveAll(i);
        }
        break;
    case SD_T_MTEST:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            TmrMsgTest(i, 2);
        }
        break;
    default:
        if (id >= SD_T_AD0 && id <= SD_T_AD6) {   // 鬧鐘：星期幾要響
            if (click) {
                int bit = 1 << (id - SD_T_AD0);
                if (DlgChecked(dlg, id)) g.alarmDays |= bit;
                else g.alarmDays &= ~bit;
                TmrSaveAll(i);
                TmrAlarmRearm(i, true);
            }
        } else if (id >= SD_T_PRE0 && id <= SD_T_PRE4) {   // 預設時間：一鍵套用
            if (click) {
                size_t k = (size_t)(id - SD_T_PRE0);
                if (g.mode == 0 && k < g_tmrPresetSec.size()) {
                    g.durSec = g_tmrPresetSec[k];
                    TmrSaveAll(i);
                    TmrReset(i);
                    TmrSync(i);
                    TmrPageLoad(dlg, c);
                }
            }
        } else if (code == EN_KILLFOCUS) {   // 輸入欄位：離開欄位時套用
            TmrPageApplyEdits(dlg, c);
        }
        break;
    }
    return true;
}

static void TmrPageInit(HWND dlg, SetCtx* c) {
    if (!c->keep) c->tmrSel = 0;
    if (!c->keep) c->tmrTab = 0;
    {
        HWND tab = GetDlgItem(dlg, SD_T_TAB);
        for (int k = 0; k < 4; ++k) SendMessageW(tab, TMT_ADD, 0, (LPARAM)T(kTmrTabText[k]));
        SendMessageW(tab, TMT_SETSEL, (WPARAM)c->tmrTab, 0);
    }
    ComboAdd(dlg, SD_T_MODE, T(S_TMR_MODE_CD), 0);
    ComboAdd(dlg, SD_T_MODE, T(S_TMR_MODE_SW), 1);
    ComboAdd(dlg, SD_T_MODE, T(S_TMR_MODE_AL), 2);
    ComboAdd(dlg, SD_T_RUNMODE, T(S_TMR_RUN_ONCE), 0);
    ComboAdd(dlg, SD_T_RUNMODE, T(S_TMR_RUN_LOOP), 1);
    for (int k = 0; k < kOvFontCount; ++k) ComboAdd(dlg, SD_T_FONT, ComboLabel(0, kOvFontSizes[k]).c_str(), kOvFontSizes[k]);
    ComboAdd(dlg, SD_T_MPOS, T(S_TMR_POS_FOLLOW), 0);   // 下方
    ComboAdd(dlg, SD_T_MPOS, T(S_TMR_POS_RIGHT), 1);    // 右方
    ComboAdd(dlg, SD_T_MPOS, T(S_TMR_POS_CUSTOM), 2);   // 自訂螢幕位置
    {   // 訊息字型：列出系統上所有的字型 (不重複，排序)
        std::set<std::wstring> faces;
        LOGFONTW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.lfCharSet = DEFAULT_CHARSET;
        HDC dc = GetDC(NULL);
        EnumFontFamiliesExW(dc, &lf, TmrFontEnumProc, (LPARAM)&faces, 0);
        ReleaseDC(NULL, dc);
        for (std::set<std::wstring>::const_iterator it = faces.begin(); it != faces.end(); ++it)
            SendDlgItemMessageW(dlg, SD_T_MFACE, CB_ADDSTRING, 0, (LPARAM)it->c_str());
    }
    for (int k = 0; k < kTmrMsgSizeCount; ++k) ComboAdd(dlg, SD_T_MSIZE, ComboLabel(0, kTmrMsgSizes[k]).c_str(), kTmrMsgSizes[k]);
    ComboAdd(dlg, SD_T_MOL, T(S_TMR_OL_NONE), 0);
    ComboAdd(dlg, SD_T_MOL, T(S_TMR_OL_THIN), 1);
    ComboAdd(dlg, SD_T_MOL, T(S_TMR_OL_THICK), 2);
    for (int k = 0; k < kOvOpacityCount; ++k) ComboAdd(dlg, SD_T_MOPA, ComboLabel(1, kOvOpacities[k]).c_str(), kOvOpacities[k]);
    c->voices.clear();
    TmrEnumVoices(c->voices);
    for (int set = 0; set < 2; ++set) {   // 結束音效 / 預先提醒音效：發音人、語速 (-2 ~ 5，用文字表示)、音量
        ComboAdd(dlg, TSND(set, 5), T(S_TMR_VOICE_DEF), 0);
        for (size_t k = 0; k < c->voices.size(); ++k) ComboAdd(dlg, TSND(set, 5), c->voices[k].second.c_str(), (int)k + 1);
        for (int v = -2; v <= 5; ++v) ComboAdd(dlg, TSND(set, 6), T(kTmrRateText[v + 2]), v);
        for (int v = 100; v >= 10; v -= 10) ComboAdd(dlg, TSND(set, 7), ComboLabel(1, v).c_str(), v);
        SendDlgItemMessageW(dlg, TSND(set, 1), EM_LIMITTEXT, 1000, 0);
        SendDlgItemMessageW(dlg, TSND(set, 4), EM_LIMITTEXT, 200, 0);
    }
    for (int k = 0; k < 5; ++k) {   // 預設時間按鈕 (時間由設定檔的 TimerPresets 決定)
        HWND b = GetDlgItem(dlg, SD_T_PRE0 + k);
        if (k < (int)g_tmrPresetSec.size()) SetWindowTextW(b, TmrFmtPreset(g_tmrPresetSec[(size_t)k]).c_str());
        else ShowWindow(b, SW_HIDE);
    }
    SendDlgItemMessageW(dlg, SD_T_NAME, EM_LIMITTEXT, 40, 0);
    SendDlgItemMessageW(dlg, SD_T_H, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_T_M, EM_LIMITTEXT, 2, 0);
    SendDlgItemMessageW(dlg, SD_T_S, EM_LIMITTEXT, 2, 0);
    SendDlgItemMessageW(dlg, SD_T_REPEAT, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_T_PRESEC, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_T_PREFLASH, EM_LIMITTEXT, 4, 0);
    for (int v = 0; v < 24; ++v) {   // 鬧鐘時間：時 (0 ~ 23)、分、秒 (0 ~ 59) 都是下拉式選單
        wchar_t tb2[8];
        wsprintfW(tb2, L"%02d", v);
        ComboAdd(dlg, SD_T_AH, tb2, v);
    }
    for (int v = 0; v < 60; ++v) {
        wchar_t tb2[8];
        wsprintfW(tb2, L"%02d", v);
        ComboAdd(dlg, SD_T_AM, tb2, v);
        ComboAdd(dlg, SD_T_AS, tb2, v);
    }
    for (int v = 0; v <= 100; v += 10) ComboAdd(dlg, SD_T_BGOP, ComboLabel(1, v).c_str(), v);   // 背景透明度 0% ~ 100%
    ComboAdd(dlg, SD_T_AREP, T(S_TMR_ALARM_ONCE), 0);
    ComboAdd(dlg, SD_T_AREP, T(S_TMR_ALARM_WEEK), 1);
    for (int k = 0; k < 7; ++k) SetWindowTextW(GetDlgItem(dlg, SD_T_AD0 + k), T(S_TMR_DAY0 + k));
    SendDlgItemMessageW(dlg, SD_T_PMSG, EM_LIMITTEXT, 200, 0);
    SendDlgItemMessageW(dlg, SD_T_MSG, EM_LIMITTEXT, 200, 0);
    SendDlgItemMessageW(dlg, SD_T_MDUR, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_T_MTEXT, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_T_MOLC, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_T_MBG, EM_LIMITTEXT, 7, 0);
    TmrPageLoad(dlg, c);
}

// 從計時器視窗的設定按鈕開啟時，選取該計時器
static void TmrConsumeSelReq(HWND dlg, SetCtx* c) {
    if (g_tmrSelReq < 0) return;
    c->tmrSel = std::max(0, std::min(g_tmrCount - 1, g_tmrSelReq));
    g_tmrSelReq = -1;
    TmrPageLoad(dlg, c);
}

static void ImgNotifyDlg(int idx) {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_IMGCHANGED, (WPARAM)idx, 0);
}

// 記錄區塊正在被使用者操作 (選取文字 / 捲動) 時不更新內容
static bool AboutLogBusy(HWND ed) {
    DWORD selStart = 0, selEnd = 0;
    SendMessageW(ed, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
    if (GetFocus() == ed && selStart != selEnd) return true;
    SCROLLINFO si;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_POS;
    if (GetScrollInfo(ed, SB_VERT, &si) && si.nPos != 0) return true;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_POS;
    if (GetScrollInfo(ed, SB_HORZ, &si) && si.nPos != 0) return true;
    return false;
}

static void UpdateAboutLog(HWND dlg, SetCtx* c) {
    if (!c || c->paused) return;
    HWND ed = GetDlgItem(dlg, AB_LOG);
    if (AboutLogBusy(ed)) return;
    std::wstring txt = BuildDebugText();
    if (txt != c->lastLog) {
        c->lastLog = txt;
        SetWindowTextW(ed, txt.c_str());
    }
}

