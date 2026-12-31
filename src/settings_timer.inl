// ClientManager 模組：設定視窗：計時工具頁
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  倒數/計時器頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)，做法同圖片置頂頁
//  上方：全域開關與計時器選擇；下方用標籤頁分成「基本」「預先提醒」「結束通知」「結束音效」
//  音效設定有兩組 (結束音效、預先提醒音效)，各自獨立，控制項的編號為 TSND(組別, 項目)
// ---------------------------------------------------------------------------

static void SelectPage(HWND dlg, SetCtx* c, int page);
static const int kTmrTabText[4] = { S_TMR_TAB_BASIC, S_TMR_TAB_PRE, S_TMR_TAB_MSG, S_TMR_TAB_SND };

// 正計時模式沒有預先提醒 / 結束通知 / 結束音效：只顯示「基本」標籤；倒數與鬧鐘顯示全部 4 個
static void TmrUpdateTabs(HWND dlg, SetCtx* c) {
    HWND tab = GetDlgItem(dlg, SD_T_TAB);
    const TmrCfg& g = g_tmr[c->tmrSel];
    // 正計時只有「基本」；時鐘是「基本」，指針時鐘再加「指針外觀」
    // 時鐘：基本、(指針時鐘) 指針外觀、(現實時間) 整點報時
    const bool analog = (g.clkStyle == 1), real = (g.clkTime == 0);
    const int want = (g.mode == 1) ? 1 : (g.mode == 3 ? 1 + (analog ? 1 : 0) + (real ? 1 : 0) : 4);
    SendMessageW(tab, TMT_SETTEXT, 1, (LPARAM)T(g.mode == 3 ? (analog ? S_CLK_TAB : S_CHM_TAB) : S_TMR_TAB_PRE));
    SendMessageW(tab, TMT_SETTEXT, 2, (LPARAM)T(g.mode == 3 ? S_CHM_TAB : S_TMR_TAB_MSG));
    SendMessageW(tab, TMT_SETCOUNT, (WPARAM)want, 0);
    if (c->tmrTab >= want) {   // 目前顯示的標籤頁被隱藏了：回到「基本」
        c->tmrTab = 0;
        SendMessageW(tab, TMT_SETSEL, 0, 0);
        SelectPage(dlg, c, c->page);
    }
}

// 分頁框的高度要不要算進這個控制項：只看「模式」，同一模式的各分頁 (含各種樣式 / 報時方式) 取最高的一個，切換時高度不變
static bool TmrPgInFrame(SetCtx* c, int pg) {
    const int mode = g_tmr[c->tmrSel].mode;
    if (pg >= 1900) return false;                // 說明框
    if (pg >= 1800) return mode == 3;            // 整點報時
    if (pg >= 1700) return mode != 3;            // 微型化
    if (pg >= 1400) return mode == 3;            // 時鐘
    if (pg >= 1200) return mode == 2;            // 鬧鐘
    if (pg >= 1100) return mode == 0;            // 倒數
    return (mode == 3 || mode == 1) ? pg == 1000 : true;   // 共用欄位；碼表與時鐘只算基本頁的共用欄位
}

// 「啟用此組」「鎖定位置」「顯示設定圖示」依文字寬度在版面寬度平均分配 (左右貼齊欄位，間距相等)
static void TmrSpreadChecks(HWND dlg) {
    static const int ids[3] = { SD_T_ENABLE, SD_T_LOCK, SD_T_GEAR };
    HWND h[3];
    RECT r[3], span;
    int w[3], total = 0;
    for (int k = 0; k < 3; ++k) {
        h[k] = GetDlgItem(dlg, ids[k]);
        if (!h[k]) return;
        GetWindowRect(h[k], &r[k]);
        MapWindowPoints(NULL, dlg, (POINT*)&r[k], 2);
        wchar_t text[128];
        text[0] = 0;
        GetWindowTextW(h[k], text, 128);
        RECT tr = { 0, 0, 0, 0 };
        HDC dc = GetDC(h[k]);
        HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(h[k], WM_GETFONT, 0, 0));
        DrawTextW(dc, text, -1, &tr, DT_CALCRECT | DT_SINGLELINE);
        SelectObject(dc, old);
        ReleaseDC(h[k], dc);
        w[k] = tr.right + MulDiv(18, WindowDpi(dlg), 96);   // 方框 + 方框與文字的間距
        total += w[k];
    }
    HWND name = GetDlgItem(dlg, SD_T_NAME);
    if (!name) return;
    GetWindowRect(name, &span);
    MapWindowPoints(NULL, dlg, (POINT*)&span, 2);
    const int left = r[0].left, gap = std::max(0, ((int)span.right - left - total) / 2);
    int x = left;
    for (int k = 0; k < 3; ++k) {
        const int px = (k == 2) ? (int)span.right - w[k] : x;
        SetWindowPos(h[k], NULL, px, r[k].top, w[k], r[k].bottom - r[k].top, SWP_NOZORDER | SWP_NOACTIVATE);
        x += w[k] + gap;
    }
}

// 結束通知的「測試」按鈕：說明文字只有一行時，和上一列的間距與其他列相同
static void TmrFixTestRow(HWND dlg) {
    HWND btn = GetDlgItem(dlg, SD_T_MTEST), edit = GetDlgItem(dlg, SD_T_MDUR);
    if (!btn || !edit) return;
    RECT b, e, row = { 0, 0, 0, 16 };   // 列距 (對話框單位)
    GetWindowRect(btn, &b);
    GetWindowRect(edit, &e);
    MapWindowPoints(NULL, dlg, (POINT*)&b, 2);
    MapWindowPoints(NULL, dlg, (POINT*)&e, 2);
    MapDialogRect(dlg, &row);
    int y = e.top + row.bottom;
    // 「顯示秒數」的說明換成兩行時 (其他語言)，按鈕排在文字下面
    for (HWND h = GetWindow(dlg, GW_CHILD); h; h = GetWindow(h, GW_HWNDNEXT)) {
        wchar_t text[256];
        text[0] = 0;
        GetWindowTextW(h, text, 256);
        if (lstrcmpW(text, T(S_TMR_M_DUR)) != 0) continue;
        RECT lr, tr;
        GetWindowRect(h, &lr);
        MapWindowPoints(NULL, dlg, (POINT*)&lr, 2);
        SetRect(&tr, 0, 0, lr.right - lr.left, 0);
        HDC dc = GetDC(h);
        HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
        DrawTextW(dc, text, -1, &tr, DT_CALCRECT | DT_WORDBREAK);
        SelectObject(dc, old);
        ReleaseDC(h, dc);
        y = std::max(y, (int)(lr.top + tr.bottom + (row.bottom - (e.bottom - e.top))));
        break;
    }
    SetWindowPos(btn, NULL, b.left, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// 分隔線上方的間距和下方相同：依實際內容把分隔線和它下面的欄位一起上移或下移 (視窗建立時做一次)
static void TmrFixSepGap(HWND dlg, SetCtx* c) {
    HWND note = NULL;   // 微型化的說明 (高度依語言可能是一行或兩行)
    for (size_t k = 0; k < c->pageOf.size(); ++k) {
        if (c->pageOf[k].second == 1700 && c->pageOf[k].first != SD_T_MINI) note = GetDlgItem(dlg, c->pageOf[k].first);
    }
    if (!note) return;
    RECT nr;
    GetWindowRect(note, &nr);
    MapWindowPoints(NULL, dlg, (POINT*)&nr, 2);
    wchar_t text[512];
    text[0] = 0;
    GetWindowTextW(note, text, 512);
    RECT tr = { 0, 0, nr.right - nr.left, 0 };
    HDC dc = GetDC(note);
    HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(note, WM_GETFONT, 0, 0));
    DrawTextW(dc, text, -1, &tr, DT_CALCRECT | DT_WORDBREAK);
    SelectObject(dc, old);
    ReleaseDC(note, dc);
    SetWindowPos(note, NULL, 0, 0, nr.right - nr.left, tr.bottom, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT bg;
    GetWindowRect(GetDlgItem(dlg, SD_T_BGOP), &bg);
    MapWindowPoints(NULL, dlg, (POINT*)&bg, 2);
    const int noteBottom = nr.top + tr.bottom - MulDiv(2, WindowDpi(dlg), 96);   // 扣掉字型下緣的空白
    static const int groups[3] = { 1100, 1200, 1400 };   // 倒數、鬧鐘、時鐘
    for (int n = 0; n < 3; ++n) {
        std::vector<std::pair<HWND, RECT> > ctl;
        int sepTop = -1, below = INT_MAX;
        for (size_t k = 0; k < c->pageOf.size(); ++k) {
            if (c->pageOf[k].second != groups[n]) continue;
            HWND h = GetDlgItem(dlg, c->pageOf[k].first);
            if (!h) continue;
            RECT r;
            GetWindowRect(h, &r);
            MapWindowPoints(NULL, dlg, (POINT*)&r, 2);
            ctl.push_back(std::make_pair(h, r));
            wchar_t cls[16];
            cls[0] = 0;
            GetClassNameW(h, cls, 16);
            if (lstrcmpiW(cls, L"Static") == 0 && (GetWindowLongW(h, GWL_STYLE) & SS_TYPEMASK) == SS_ETCHEDHORZ) sepTop = r.top;
        }
        for (size_t k = 0; k < ctl.size(); ++k) {
            if (ctl[k].second.top > sepTop + 2) below = std::min(below, (int)ctl[k].second.top);
        }
        if (sepTop < 0 || below == INT_MAX) continue;
        const int above = (groups[n] == 1400) ? (int)bg.bottom : noteBottom;   // 分隔線上方最後一個元件的下緣
        const int delta = above + (below - sepTop) - sepTop;
        for (size_t k = 0; k < ctl.size(); ++k) {
            SetWindowPos(ctl[k].first, NULL, ctl[k].second.left, ctl[k].second.top + delta, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

// 控制項在目前的狀態下是否要顯示 (pg 是 pageOf 的第二個值：1000 + n = 標籤頁 n，1100 + n = 只在倒數模式、1200 + n = 只在鬧鐘模式、1300 + n = 只在鬧鐘的「指定星期」，n 都是標籤頁)
static bool TmrPgVisible(SetCtx* c, WORD id, int pg, int page) {
    if (page != SP_TMR) return false;
    if (id >= SD_T_PRE0 && id <= SD_T_PRE4 && (size_t)(id - SD_T_PRE0) >= g_tmrPresetSec.size()) return false;   // 沒有設定的預設時間按鈕
    const TmrCfg& g = g_tmr[c->tmrSel];
    if (pg >= 1900) return c->tmrTab == 0 && (pg == 1910) == (g.mode >= 2);   // 基本頁的說明框：1910 = 有校正秒數的鬧鐘 / 時鐘
    if (pg >= 1800) {   // 整點報時
        if (g.mode != 3 || g.clkTime != 0 || c->tmrTab != (g.clkStyle == 1 ? 2 : 1)) return false;
        return pg == 1800 || g.chime.type == (pg - 1810) / 10;
    }
    if (pg >= 1700) return c->tmrTab == pg - 1700 && g.mode != 3;
    if (pg >= 1400) {   // 時鐘
        if (g.mode != 3 || c->tmrTab != pg % 100) return false;
        return pg >= 1600 ? g.clkStyle == 1 : (pg >= 1500 ? g.clkStyle == 0 : true);
    }
    if (g.mode == 3 && c->tmrTab != 0) return false;   // 時鐘的第 2 個分頁是「指針外觀」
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

static void TmrNotifyDlg() { NotifySettings(WM_SD_TMRCHANGED); }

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
    {   // 拖曳出來的大小可能不在清單裡：只暫時多一項顯示目前的值，清單本身不變
        HWND cb = GetDlgItem(dlg, SD_T_FONT);
        while (SendMessageW(cb, CB_GETCOUNT, 0, 0) > kOvFontCount) SendMessageW(cb, CB_DELETESTRING, kOvFontCount, 0);
    }
    ComboSelectValue(dlg, SD_T_FONT, g.fontPt, ComboLabel(0, g.fontPt));
    DlgSetChecked(dlg, SD_T_MINI, g.mini);
    // 預先提醒
    ImgSetEditInt(dlg, SD_T_PRESEC, g.mode == 2 ? (g.alarmBase == 1 ? g.alarmErPre : g.alarmPreMin) : g.preSec, false);   // 現實鬧鐘：提前幾分鐘；愛爾琳鬧鐘、倒數：剩餘幾秒
    SetWindowTextW(GetDlgItem(dlg, SD_T_PRELBL), T(g.mode == 2 && g.alarmBase == 0 ? S_TMR_PREMIN : S_TMR_PRESEC));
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
    ComboSelectValue(dlg, SD_T_ALBASE, g.alarmBase, L"?");
    ImgSetEditText(dlg, SD_T_ALADJ, TmrAdjText(g.clkAdjust));
    ComboSelectValue(dlg, SD_T_AREP, g.alarmRepeat, L"?");
    {   // 星期：「一次性」時全部勾選並反灰，「指定星期」時才可以選
        const bool erinn = (g.alarmBase == 1);   // 愛爾琳鬧鐘：一次性 / 每天，星期固定全選
        {   // 第二個選項的名稱：現實時間「指定星期」、愛爾琳時間「每天」
            HWND rep = GetDlgItem(dlg, SD_T_AREP);
            SendMessageW(rep, CB_DELETESTRING, 1, 0);
            ComboAdd(dlg, SD_T_AREP, T(erinn ? S_CLK_DAILY : S_TMR_ALARM_WEEK), 1);
            ComboSelectValue(dlg, SD_T_AREP, g.alarmRepeat, L"?");
        }
        bool weekly = (g.alarmRepeat == 1) && !erinn;
        EnableWindow(GetDlgItem(dlg, SD_T_AS), !erinn);
        EnableWindow(GetDlgItem(dlg, SD_T_ALADJ), erinn);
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
    ImgSetEditText(dlg, SD_T_MTEXT, Hex6(g.msgText));
    ImgSetEditText(dlg, SD_T_MOLC, Hex6(g.msgOutlineC));
    ImgSetEditText(dlg, SD_T_MBG, Hex6(g.msgBg));
    for (int k = 0; k < 3; ++k) TmrUpdateSwatch(dlg, c, k);
    ComboSelectValue(dlg, SD_T_MOPA, g.msgOpacity, ComboLabel(1, g.msgOpacity));
    ImgSetEditInt(dlg, SD_T_MDUR, g.msgDurSec, false);
    // 音效：結束音效 (組別 0) 與預先提醒音效 (組別 1)
    for (int set = 0; set < 2; ++set) {
        const TmrSnd& sn = g.snd[set];
        DlgSetChecked(dlg, TSND(set, 0), sn.file);
        TmrSrcShow(dlg, TSND(set, 11), TSND(set, 1), TSND(set, 2), sn.path, sn.file);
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
        EnableWindow(GetDlgItem(dlg, TSND(set, 4)), sn.tts);
        EnableWindow(GetDlgItem(dlg, TSND(set, 5)), sn.tts);
        EnableWindow(GetDlgItem(dlg, TSND(set, 6)), sn.tts);
    }
    // 時鐘
    ComboSelectValue(dlg, SD_T_CLKTIME, g.clkTime, L"?");
    ComboSelectValue(dlg, SD_T_CLKSTYLE, g.clkStyle, L"?");
    ImgSetEditText(dlg, SD_T_CLKADJ, TmrAdjText(g.clkAdjust));
    TmrFillTimeFormats(dlg, g);
    ComboSelectValue(dlg, SD_T_CLKDFMT, g.clkDateFmt, L"?");
    ComboSelectValue(dlg, SD_T_CLKWFMT, g.clkWeekFmt, L"?");
    ComboSelectValue(dlg, SD_T_CLKDEC, g.clkDec, L"?");
    ComboSelectValue(dlg, SD_T_CLKDATEPOS, g.clkDatePos, L"?");
    TmrChimeLoad(dlg, c);
    TmrPreviewLabels(dlg);
    DlgSetChecked(dlg, SD_T_GEAR, g.showGear);
    EnableWindow(GetDlgItem(dlg, SD_T_GEAR), !(g.mode == 3 && g.clkStyle == 1));   // 指針時鐘沒有齒輪
    {
        const int p = ClkPresetOf(g);
        ComboSelectValue(dlg, SD_T_CLKPRESET, p < 0 ? kClkPresetCount : p, T(S_CLK_CUSTOM));
    }
    ComboSelectValue(dlg, SD_T_CLKFRAME, g.clkFrame, L"?");
    ComboSelectValue(dlg, SD_T_CLKTICKS, g.clkTicks, L"?");
    ComboSelectValue(dlg, SD_T_CLKNUMS, g.clkNums, L"?");
    ComboSelectValue(dlg, SD_T_CLKHANDS, g.clkHands, L"?");
    ComboSelectValue(dlg, SD_T_CLKCOLORS, g.clkColors, L"?");
    {   // 各部位顏色
        const unsigned cols[kClkSwatches] = { g.clkFrameC, g.clkBgC, g.clkTickC, g.clkNumC, g.clkHandC, g.clkSec, g.clkHubC };
        for (int k = 0; k < kClkSwatches; ++k) {
            ImgSetEditText(dlg, kSwatches[kClkSwatchFirst + k].edit, Hex6(cols[k]));
            ClkSwatchUpdate(dlg, k);
        }
    }
    ImgSetEditInt(dlg, SD_T_CLKFRAMEW, g.clkFrameW, false);
    ComboSelectValue(dlg, SD_T_CLKBG, g.clkBgType, L"?");
    ImgSetEditText(dlg, SD_T_CLKIMG, g.clkImage);
    DlgSetChecked(dlg, SD_T_CLKSHOWSEC, g.clkShowSec);
    DlgSetChecked(dlg, SD_T_CLKHUB, g.clkHub);
    DlgSetChecked(dlg, SD_T_CLKSMOOTH, g.clkSmooth);
    ImgSetEditInt(dlg, SD_T_CLKSIZE, g.clkSize, false);
    // 依選項啟用 / 停用相關欄位
    {
        const bool clk = (g.mode == 3), erinn = (g.clkTime == 1);
        const bool digital = clk && g.clkStyle == 0;
        EnableWindow(GetDlgItem(dlg, SD_T_FONT), !(clk && g.clkStyle == 1));   // 指針時鐘的大小在「指針外觀」分頁
        EnableWindow(GetDlgItem(dlg, SD_T_CLKADJ), erinn);
        {   // 愛爾琳時間沒有日期與星期；兩者都不顯示時位置沒有作用
            const bool dates = digital && !erinn, pos = dates && (g.clkDateFmt != 0 || g.clkWeekFmt != 0);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKTFMT), digital);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKDFMT), dates);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKWFMT), dates);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKDATEPOS), pos);
        }
        EnableWindow(GetDlgItem(dlg, SD_T_CLKDEC), digital && !erinn && ClkTimeHasSec(g.clkTimeFmt));
        {   // 指針外觀：秒針、軸蓋、背景相關欄位的連動
            const bool sec = !erinn && g.clkShowSec;   // 愛爾琳時間不畫秒針
            EnableWindow(GetDlgItem(dlg, SD_T_CLKSHOWSEC), !erinn);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKSMOOTH), sec);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKSEC), sec);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKSECSW), sec);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKHUBC), g.clkHub);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKHUBCSW), g.clkHub);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKBGC), g.clkBgType == kClkBgSolid);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKBGCSW), g.clkBgType == kClkBgSolid);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKIMG), g.clkBgType == kClkBgImage);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKIMGBR), g.clkBgType == kClkBgImage);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKFRAMEW), g.clkFrame != 3);   // 外框 / 刻度 / 數字選「無」
            EnableWindow(GetDlgItem(dlg, SD_T_CLKFRAMEC), g.clkFrame != 3);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKFRAMECSW), g.clkFrame != 3);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKTICKC), g.clkTicks != 3);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKTICKCSW), g.clkTicks != 3);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKNUMC), g.clkNums != 3);
            EnableWindow(GetDlgItem(dlg, SD_T_CLKNUMCSW), g.clkNums != 3);
        }
    }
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
        if (g.mode == 2 && g.alarmBase == 1) {   // 愛爾琳鬧鐘的預先提醒單位是秒 (現實時間)
            const int sec = (int)std::min<UINT>(pr, 2000);
            if (sec != g.alarmErPre) {
                g.alarmErPre = sec;
                changed = alarmCh = true;
            }
        } else if (g.mode == 2) {   // 鬧鐘的預先提醒單位是分鐘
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
        if (TmrSrcApplyEdit(dlg, TSND(set, 1), sn.path)) changed = true;
        buf[0] = 0;
        GetDlgItemTextW(dlg, TSND(set, 4), buf, 200);
        std::wstring text = buf;
        if (text.empty()) {   // 清空 = 回到介面語言的預設
            text = TtsDefaultText(set == 0 ? S_TMR_DEFAULT_MSG : S_TMR_PRE_DEFAULT_MSG, sn.voice);
            ImgSetEditText(dlg, TSND(set, 4), text);
        }
        if (sn.ttsText != text) {
            sn.ttsText = text;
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
                ImgSetEditText(dlg, editIds[k], Hex6(*cur[k]));   // 格式不對時還原成目前的顏色
            } else if (v != *cur[k]) {
                *cur[k] = v;
                changed = true;
            }
        }
    }
    if (g.mode == 3 && TmrChimeApplyEdits(dlg, c)) changed = true;
    if (g.mode == 2 && g.alarmBase == 1) {   // 愛爾琳鬧鐘的校正秒數
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_T_ALADJ, buf, 16);
        const int adj = TmrAdjParse(buf, g.clkAdjust);
        if (adj != g.clkAdjust) {
            g.clkAdjust = adj;
            changed = true;
            TmrAlarmRearm(i, true);
        }
    }
    if (g.mode == 3) {
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_T_CLKADJ, buf, 16);
        const int adj = TmrAdjParse(buf, g.clkAdjust);
        if (adj != g.clkAdjust) {
            g.clkAdjust = adj;
            changed = true;
        }
        UINT sz = GetDlgItemInt(dlg, SD_T_CLKSIZE, &ok, FALSE);
        if (ok) {
            const int v = (int)std::max<UINT>(kClkSizeMin, std::min<UINT>(sz, kClkSizeMax));
            if (v != g.clkSize) {
                g.clkSize = v;
                changed = true;
            }
        }
        struct { int id; unsigned* v; } cols[kClkSwatches] = { { SD_T_CLKFRAMEC, &g.clkFrameC }, { SD_T_CLKBGC, &g.clkBgC }, { SD_T_CLKTICKC, &g.clkTickC },
            { SD_T_CLKNUMC, &g.clkNumC }, { SD_T_CLKHANDC, &g.clkHandC }, { SD_T_CLKSEC, &g.clkSec }, { SD_T_CLKHUBC, &g.clkHubC } };
        for (int k = 0; k < kClkSwatches; ++k) {
            buf[0] = 0;
            GetDlgItemTextW(dlg, cols[k].id, buf, 16);
            bool cok = false;
            const unsigned v = ParseHexColor(buf, *cols[k].v, &cok);
            if (cok && v != *cols[k].v) {
                *cols[k].v = v;
                g.clkColors = 4;   // 手動改顏色 = 自訂配色
                changed = true;
            }
        }
        {   // 外框粗細：上限是錶盤大小的 1/10 (錶盤改小時一起下修)
            const UINT fw = GetDlgItemInt(dlg, SD_T_CLKFRAMEW, &ok, FALSE);
            const int before = g.clkFrameW;
            if (ok) g.clkFrameW = (int)std::min<UINT>(fw, kClkSizeMax);
            ClkClampFrame(g);
            if (g.clkFrameW != before) changed = true;
            if (ok && (int)fw != g.clkFrameW) ImgSetEditInt(dlg, SD_T_CLKFRAMEW, g.clkFrameW, false);
        }
        wchar_t path[1024];
        path[0] = 0;
        GetDlgItemTextW(dlg, SD_T_CLKIMG, path, 1000);
        std::wstring p = path;
        if (p.size() >= 2 && p.front() == L'"' && p.back() == L'"') p = p.substr(1, p.size() - 2);
        if (p != g.clkImage) {
            g.clkImage = p;
            changed = true;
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
    case 11:
        if (sel) {
            if (TmrSrcPick(dlg, id, sn.path)) TmrSaveAll(i);
            TmrPageLoad(dlg, c);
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
            const std::wstring old = sn.voice;
            int d = ComboValue(dlg, id, 0);
            if (d == 0) sn.voice.clear();
            else if (d >= 1 && d <= (int)c->voices.size()) sn.voice = c->voices[(size_t)d - 1].first;
            if (sn.voice != old &&
                VoiceLangRefresh(sn.ttsText, set == 0 ? S_TMR_DEFAULT_MSG : S_TMR_PRE_DEFAULT_MSG, TtsVoiceLang(old), TtsVoiceLang(sn.voice))) {
                ImgSetEditText(dlg, TSND(set, 4), sn.ttsText);
            }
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
    case 9:   // 測試播放 / 停止播放
        if (click && TmrPreviewToggle(dlg, id)) {
            TmrPageApplyEdits(dlg, c);
            TmrSoundTest(i, set);
            TmrPreviewStarted(dlg, id, i, false, set);
        }
        break;
    default:   // 路徑、朗讀內容：離開欄位時套用
        if (code == EN_KILLFOCUS) TmrPageApplyEdits(dlg, c);
        break;
    }
    if (click || sel) {   // 音效設定有變：背景預熱新的檔案 / 語音，並預先準備好
        TmrWarm(i);
    }
}

// 格式選單的文字就是範例本身：2026/1/5 (星期一) 09:05:08
static SYSTEMTIME TmrSampleTime() {
    SYSTEMTIME st;
    ZeroMemory(&st, sizeof(st));
    st.wYear = 2026;
    st.wMonth = 1;
    st.wDay = 5;
    st.wDayOfWeek = 1;
    st.wHour = 9;
    st.wMinute = 5;
    st.wSecond = 8;
    return st;
}
static std::wstring TmrSystemLabel(const std::wstring& sample) { return std::wstring(T(S_CLK_SYS)) + L" (" + sample + L")"; }

// 時間格式：愛爾琳時間時不列出含秒數的選項
static void TmrFillTimeFormats(HWND dlg, const TmrCfg& g) {
    const bool erinn = (g.clkTime == 1);
    const SYSTEMTIME st = TmrSampleTime();
    SendDlgItemMessageW(dlg, SD_T_CLKTFMT, CB_RESETCONTENT, 0, 0);
    for (int f = 0; f < kClkTimeFmts; ++f) {
        if (erinn && ClkTimeHasSec(f)) continue;
        std::wstring pre, core, suf;
        ClkTimeParts(f, st, pre, core, suf);
        std::wstring s = (pre.empty() ? L"" : pre + L" ") + core + (suf.empty() ? L"" : L" " + suf);
        ComboAdd(dlg, SD_T_CLKTFMT, (f == 0 ? TmrSystemLabel(s) : s).c_str(), f);
    }
    ComboSelectValue(dlg, SD_T_CLKTFMT, erinn ? ClkTimeNoSec(g.clkTimeFmt) : g.clkTimeFmt, L"?");
}

static void TmrFillDateFormats(HWND dlg) {
    const SYSTEMTIME st = TmrSampleTime();
    ComboAdd(dlg, SD_T_CLKDFMT, T(S_CLK_NONE), 0);
    for (int f = 1; f < kClkDateFmts; ++f) ComboAdd(dlg, SD_T_CLKDFMT, (f == 1 ? TmrSystemLabel(ClkDateText(f, st)) : ClkDateText(f, st)).c_str(), f);
    ComboAdd(dlg, SD_T_CLKWFMT, T(S_CLK_NONE), 0);
    for (int f = 1; f < kClkWeekFmts; ++f) ComboAdd(dlg, SD_T_CLKWFMT, (f == 1 ? TmrSystemLabel(ClkWeekText(f, st)) : ClkWeekText(f, st)).c_str(), f);
}

// 時鐘的控制項
static void TmrClockCommand(HWND dlg, SetCtx* c, int id, int code) {
    const int i = c->tmrSel;
    TmrCfg& g = g_tmr[i];
    const bool click = (code == BN_CLICKED), sel = (code == CBN_SELCHANGE);
    if (id == SD_T_CLKADJ || id == SD_T_ALADJ || id == SD_T_CLKSIZE || id == SD_T_CLKSEC || id == SD_T_CLKFRAMEC || id == SD_T_CLKFRAMEW || id == SD_T_CLKBGC ||
        id == SD_T_CLKIMG || id == SD_T_CLKTICKC || id == SD_T_CLKNUMC || id == SD_T_CLKHANDC || id == SD_T_CLKHUBC) {
        if (code == EN_KILLFOCUS) TmrPageApplyEdits(dlg, c);
        return;
    }
    if (!click && !sel) return;
    const int v = sel ? ComboValue(dlg, id, 0) : 0;
    switch (id) {
    case SD_T_ALBASE:
        g.alarmBase = v;
        TmrAlarmTimeChanged(i);
        TmrSaveAll(i);
        TmrAlarmRearm(i, true);
        TmrSync(i);
        TmrPageLoad(dlg, c);
        return;
    case SD_T_CLKDATEPOS: g.clkDatePos = v; break;
    case SD_T_GEAR: g.showGear = DlgChecked(dlg, id); break;
    case SD_T_CLKTIME:
        g.clkTime = v;
        if (v == 1) g.clkTimeFmt = ClkTimeNoSec(g.clkTimeFmt);   // 愛爾琳時間沒有秒：換成對應的無秒數格式
        TmrChimeStop(i);
        break;
    case SD_T_CLKSTYLE: g.clkStyle = v; break;
    case SD_T_CLKTFMT: g.clkTimeFmt = v; break;
    case SD_T_CLKDFMT: g.clkDateFmt = v; break;
    case SD_T_CLKWFMT: g.clkWeekFmt = v; break;
    case SD_T_CLKDEC: g.clkDec = v; break;
    case SD_T_CLKPRESET: ClkApplyPreset(g, v); break;
    case SD_T_CLKFRAME:
        g.clkFrame = v;
        g.clkFrameW = ClkFrameDefW(v);   // 換樣式一律帶入該樣式的預設粗細 (無 = 0)
        ClkClampFrame(g);
        break;
    case SD_T_CLKBG: g.clkBgType = v; break;
    case SD_T_CLKSHOWSEC: g.clkShowSec = DlgChecked(dlg, id); break;
    case SD_T_CLKIMGBR: {
        std::wstring p = g.clkImage;
        if (!BrowseFile(dlg, T(S_CLK_IMG_FILTER), L"*.png;*.jpg;*.jpeg;*.bmp;*.gif", p)) return;
        g.clkImage = p;
        TmrClockFree(i);   // 同一個路徑也重新讀取
        g_tmrRun[i].lastSig.clear();
        break;
    }
    case SD_T_CLKTICKS: g.clkTicks = v; break;
    case SD_T_CLKNUMS: g.clkNums = v; break;
    case SD_T_CLKHANDS: g.clkHands = v; break;
    case SD_T_CLKCOLORS: ClkApplyColors(g, v); break;
    case SD_T_CLKHUB: g.clkHub = DlgChecked(dlg, id); break;
    case SD_T_CLKSMOOTH: g.clkSmooth = DlgChecked(dlg, id); break;
    default: return;
    }
    TmrSaveAll(i);
    TmrSync(i);
    TmrPageLoad(dlg, c);
    if (id == SD_T_CLKSTYLE || id == SD_T_CLKTIME) SelectPage(dlg, c, c->page);   // 欄位與分頁隨樣式改變
}

// 處理倒數/計時器頁的控制項；回傳 true = 已處理
static bool TmrPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    const bool clkId = (id >= SD_T_CLK0 && id <= SD_T_CLKLAST) || (id >= SD_T_AP0 && id <= SD_T_APLAST), chimeId = (id >= SD_T_CHIME0 && id <= SD_T_CHLAST);
    if (!clkId && !chimeId && (id < SD_T_MASTER || id > SD_T_LAST)) return false;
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
    if (chimeId) {
        TmrChimeCommand(dlg, c, id, code);
        if (id == SD_T_CHTYPE && code == CBN_SELCHANGE) SelectPage(dlg, c, c->page);   // 欄位隨報時方式改變
        return true;
    }
    if (clkId) {
        TmrClockCommand(dlg, c, id, code);
        return true;
    }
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
            TmrSyncAll();
        }
        break;
    case SD_T_SEL:
        if (sel) {
            int ns = ComboValue(dlg, id, c->tmrSel);   // 先讀取新選的組別 (套用輸入時會重新載入此頁，下拉選單會被重設回舊的選擇)
            TmrPageApplyEdits(dlg, c);   // 再套用上一組還沒套用的輸入
            TmrPreviewStop(dlg);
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
            if (v == (id == SD_T_AH ? g.alarmH : id == SD_T_AM ? g.alarmM : g.alarmS)) break;
            if (id == SD_T_AH) g.alarmH = std::max(0, std::min(23, v));
            else if (id == SD_T_AM) g.alarmM = std::max(0, std::min(59, v));
            else g.alarmS = std::max(0, std::min(59, v));
            TmrAlarmTimeChanged(i);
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
        if (sel && ComboValue(dlg, id, g.alarmRepeat) != g.alarmRepeat) {
            g.alarmRepeat = ComboValue(dlg, id, g.alarmRepeat);
            if (g.alarmRepeat == 1 && g.alarmDays == 0) g.alarmDays = 0x7F;   // 指定星期但一天都沒勾：預設每天
            TmrAlarmTimeChanged(i);
            TmrSaveAll(i);
            TmrAlarmRearm(i, true);
            TmrSync(i);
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
            SelectPage(dlg, c, c->page);   // 不同模式顯示的欄位不同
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
                TmrAlarmTimeChanged(i);
                TmrSaveAll(i);
                TmrAlarmRearm(i, true);
                TmrSync(i);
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
    ComboAdd(dlg, SD_T_MODE, T(S_TMR_MODE_CLK), 3);
    ComboAdd(dlg, SD_T_ALBASE, T(S_CLK_REAL), 0);
    ComboAdd(dlg, SD_T_ALBASE, T(S_CLK_ERINN), 1);
    TmrFillDateFormats(dlg);
    ComboAdd(dlg, SD_T_CLKDATEPOS, T(S_CLK_DPOS_RIGHT), 0);
    ComboAdd(dlg, SD_T_CLKDATEPOS, T(S_CLK_DPOS_BELOW), 1);
    SendDlgItemMessageW(dlg, SD_T_ALADJ, EM_LIMITTEXT, 7, 0);
    {   // 時鐘的下拉選單
        const auto fill = [&](int id, const int* strs, int n) {
            for (int k = 0; k < n; ++k) ComboAdd(dlg, id, T(strs[k]), k);
        };
        static const int tm[2] = { S_CLK_REAL, S_CLK_ERINN }, st[2] = { S_CLK_DIGITAL, S_CLK_ANALOG }, dec[3] = { S_CLK_DEC0, S_CLK_DEC1, S_CLK_DEC2 };
        static const int pr[kClkPresetCount] = { S_CLK_P0, S_CLK_P1, S_CLK_P2, S_CLK_P3, S_CLK_P4 };
        static const int fr[4] = { S_CLK_FR0, S_CLK_FR1, S_CLK_FR2, S_CLK_FR3 }, tk[4] = { S_CLK_TK0, S_CLK_TK1, S_CLK_TK2, S_CLK_FR3 };
        static const int nm[4] = { S_CLK_NM0, S_CLK_NM1, S_CLK_NM2, S_CLK_FR3 }, hd[4] = { S_CLK_HD0, S_CLK_HD1, S_CLK_HD2, S_CLK_HD3 };
        static const int co[5] = { S_CLK_CO0, S_CLK_CO1, S_CLK_CO2, S_CLK_CO3, S_CLK_CUSTOM }, bg[3] = { S_CLK_BG1, S_CLK_BG2, S_CLK_FR3 };
        fill(SD_T_CLKTIME, tm, 2);
        fill(SD_T_CLKSTYLE, st, 2);
        fill(SD_T_CLKDEC, dec, 3);
        fill(SD_T_CLKPRESET, pr, kClkPresetCount);
        fill(SD_T_CLKFRAME, fr, 4);
        fill(SD_T_CLKTICKS, tk, 4);
        fill(SD_T_CLKNUMS, nm, 4);
        fill(SD_T_CLKHANDS, hd, 4);
        fill(SD_T_CLKCOLORS, co, 5);
        fill(SD_T_CLKBG, bg, 3);   // 選單順序 = kClkBgSolid / Image / None
        for (int k = 0; k < kClkSwatches; ++k) SendDlgItemMessageW(dlg, kSwatches[kClkSwatchFirst + k].edit, EM_LIMITTEXT, 7, 0);
        SendDlgItemMessageW(dlg, SD_T_CLKFRAMEW, EM_LIMITTEXT, 3, 0);
        SendDlgItemMessageW(dlg, SD_T_CLKIMG, EM_LIMITTEXT, 1000, 0);
        SendDlgItemMessageW(dlg, SD_T_CLKADJ, EM_LIMITTEXT, 7, 0);
        SendDlgItemMessageW(dlg, SD_T_CLKSIZE, EM_LIMITTEXT, 4, 0);
    }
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
        EnumFontFamiliesExW(dc, &lf, NoteFontEnumProc, (LPARAM)&faces, 0);
        ReleaseDC(NULL, dc);
        for (std::set<std::wstring>::const_iterator it = faces.begin(); it != faces.end(); ++it)
            SendDlgItemMessageW(dlg, SD_T_MFACE, CB_ADDSTRING, 0, (LPARAM)it->c_str());
    }
    for (int k = 0; k < kOvFontCount; ++k) ComboAdd(dlg, SD_T_MSIZE, ComboLabel(0, kOvFontSizes[k]).c_str(), kOvFontSizes[k]);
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
    for (int set = 0; set < 2; ++set) TmrSrcFill(dlg, TSND(set, 11));
    TmrChimeFillCombos(dlg, c);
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

static void ImgNotifyDlg(int idx) { NotifySettings(WM_SD_IMGCHANGED, (WPARAM)idx); }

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

