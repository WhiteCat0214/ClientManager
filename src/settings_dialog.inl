// ClientManager 模組：設定視窗：主視窗 (側邊選單、版面範本、對話框程序)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
static void SelectPage(HWND dlg, SetCtx* c, int page) {
    if (page < 0 || page >= SP_COUNT) page = 0;
    SdScrollHold hold;
    if (page != c->page) {   // 換頁時回到最上面
        SdScrollStop();
        g_sdScPos = 0;
    }
    c->page = page;
    SendDlgItemMessageW(dlg, SD_NAV, LB_SETCURSEL, (WPARAM)(page == SP_MKX ? SP_MK : page), 0);   // 進階頁沒有自己的分類項目：維持「滑鼠鍵」反白
    for (size_t i = 0; i < c->pageOf.size(); ++i) {
        int pg = c->pageOf[i].second;
        if (pg < 0) continue;
        bool show = (pg >= 1000) ? TmrPgVisible(c, c->pageOf[i].first, pg, page) : (pg == page);   // 1000 + n = 倒數/計時器頁的第 n 個標籤頁，1100 + n = 第 n 個標籤頁且只在倒數模式顯示
        HWND h = GetDlgItem(dlg, c->pageOf[i].first);
        if (h) ShowWindow(h, show ? SW_SHOWNA : SW_HIDE);
    }
    if (page == SP_IMG) ImgPageApplySource(dlg, c);   // 圖片 / 文字便利貼專用的欄位依來源顯示
    bool mon = (page == SP_MON), about = (page == SP_ABOUT);
    if (mon != g_monPreview) {
        g_monPreview = mon;
        OverlayRefresh();
    }
    if (about != g_ovDebug) {
        g_ovDebug = about;
        if (about) {
            ClearDebugText();
            if (g_monWake) SetEvent(g_monWake);
            UpdateAboutLog(dlg, c);
        }
    }
    NoteFitLayout(dlg);   // 分頁框與說明框依目前顯示的內容排版
}

// 效能監控頁的即時預覽：控制項內容套用到畫面 (不寫入 ini)。沒打完的色碼沿用目前的顏色
static void MonLivePreview(HWND dlg) {
    OvSettings s;
    ReadMonDlg(dlg, s, false);
    if (OvEqual(s, CaptureOv())) return;
    ApplyOvSettings(s);
    OverlayRefresh();
}

// 效能監控頁：「啟用監控」與「鎖定位置」並排，間距和右側留白相同
static void MonSpreadChecks(HWND dlg) {
    static const int ids[2] = { MD_ENABLE, MD_LOCK };
    HWND h[2], edge = GetDlgItem(dlg, MD_RESETPOS);
    RECT r[2], er;
    int w[2];
    if (!edge) return;
    for (int k = 0; k < 2; ++k) {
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
    }
    GetWindowRect(edge, &er);   // 「重置位置」的右緣 = 分頁內容的右緣
    MapWindowPoints(NULL, dlg, (POINT*)&er, 2);
    const int gap = std::max(0, ((int)er.right - (int)r[0].left - w[0] - w[1]) / 2);
    SetWindowPos(h[0], NULL, r[0].left, r[0].top, w[0], r[0].bottom - r[0].top, SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos(h[1], NULL, r[0].left + w[0] + gap, r[0].top, w[1], r[0].bottom - r[0].top, SWP_NOZORDER | SWP_NOACTIVATE);
}

// 文字含方框的寬 (像素)
static int CheckWidth(HWND dlg, HWND h) {
    wchar_t text[128];
    text[0] = 0;
    GetWindowTextW(h, text, 128);
    RECT tr = { 0, 0, 0, 0 };
    HDC dc = GetDC(h);
    HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
    DrawTextW(dc, text, -1, &tr, DT_CALCRECT | DT_SINGLELINE);
    SelectObject(dc, old);
    ReleaseDC(h, dc);
    return tr.right + MulDiv(18, WindowDpi(dlg), 96);
}

static RECT CtlRect(HWND dlg, HWND h) {
    RECT r = { 0, 0, 0, 0 };
    GetWindowRect(h, &r);
    MapWindowPoints(NULL, dlg, (POINT*)&r, 2);
    return r;
}

// 效能監控「顯示項目」：三欄依各欄最寬的文字分配，欄與欄的間距相同，第三欄到群組框內的右緣
static void MonSpreadItems(HWND dlg) {
    static const int ids[3][6] = { { MD_CPU, MD_RAM, MD_GPU, MD_VRAM, MD_FPS, MD_LAT },
                                   { MD_CPU_PCT, MD_RAM_PCT, MD_VRAM_PCT, 0, 0, 0 },
                                   { MD_CPU_ACT, MD_RAM_ACT, MD_VRAM_ACT, 0, 0, 0 } };
    HWND first = GetDlgItem(dlg, MD_CPU), last = GetDlgItem(dlg, MD_CPU_ACT);
    if (!first || !last) return;
    int w[3] = { 0, 0, 0 };
    for (int c = 0; c < 3; ++c) {
        for (int id : ids[c]) {
            if (id) w[c] = std::max(w[c], CheckWidth(dlg, GetDlgItem(dlg, id)));
        }
    }
    const int left = CtlRect(dlg, first).left, right = CtlRect(dlg, last).right;
    const int gap = std::max(0, (right - left - w[0] - w[1] - w[2]) / 2);
    const int x[3] = { left, left + w[0] + gap, right - w[2] };
    for (int c = 0; c < 3; ++c) {
        for (int id : ids[c]) {
            if (!id) continue;
            HWND h = GetDlgItem(dlg, id);
            const RECT r = CtlRect(dlg, h);
            SetWindowPos(h, NULL, x[c], r.top, w[c], r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

// 計時工具頂部 2x2 開關：右欄左緣相同，兩欄的間距和右側留白相同 (和效能監控一樣)
static void TmrSpreadChecks(HWND dlg) {
    static const int ids[4] = { SD_T_ENABLE, SD_T_FGONLY, SD_T_LOCK, SD_T_GEAR };
    HWND h[4], name = GetDlgItem(dlg, SD_T_NAME);
    int w[4];
    if (!name) return;
    for (int k = 0; k < 4; ++k) {
        h[k] = GetDlgItem(dlg, ids[k]);
        if (!h[k]) return;
        w[k] = CheckWidth(dlg, h[k]);
    }
    const int left = CtlRect(dlg, h[0]).left, right = CtlRect(dlg, name).right;
    const int wl = std::max(w[0], w[1]), wr = std::max(w[2], w[3]);
    const int x = left + wl + std::max(0, (right - left - wl - wr) / 2);
    for (int k = 0; k < 4; ++k) {
        const RECT r = CtlRect(dlg, h[k]);
        SetWindowPos(h[k], NULL, k < 2 ? left : x, r.top, w[k], r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

// 效能監控頁：以目前的監控設定初始化控制項
static void MonPageInit(HWND dlg, SetCtx* c) {
    const OvSettings& s = c->monBase;
    DlgSetChecked(dlg, MD_CPU, s.cpu);
    DlgSetChecked(dlg, MD_CPU_PCT, s.cpuPct);
    DlgSetChecked(dlg, MD_CPU_ACT, s.cpuGhz);
    DlgSetChecked(dlg, MD_RAM, s.ram);
    DlgSetChecked(dlg, MD_RAM_PCT, s.ramPct);
    DlgSetChecked(dlg, MD_RAM_ACT, s.ramMb);
    DlgSetChecked(dlg, MD_GPU, s.gpu);
    DlgSetChecked(dlg, MD_VRAM, s.vram);
    DlgSetChecked(dlg, MD_VRAM_PCT, s.vramPct);
    DlgSetChecked(dlg, MD_VRAM_ACT, s.vramMb);
    DlgSetChecked(dlg, MD_FPS, s.fps);
    DlgSetChecked(dlg, MD_ENABLE, s.enabled);
    DlgSetChecked(dlg, MD_LAT, s.latency);
    DlgSetChecked(dlg, MD_LOCKNOBG, s.lockNoBg);
    DlgSetChecked(dlg, MD_FGONLY, s.fgOnly);
    DlgSetChecked(dlg, MD_LOCK, s.locked);
    ComboAdd(dlg, MD_LAYOUT, T(S_MON_VERT), 0);
    ComboAdd(dlg, MD_LAYOUT, T(S_MON_HORZ), 1);
    SendDlgItemMessageW(dlg, MD_LAYOUT, CB_SETCURSEL, (WPARAM)(s.layout == 1 ? 1 : 0), 0);
    SetDlgItemTextW(dlg, MD_SEP, s.separator.c_str());
    SendDlgItemMessageW(dlg, MD_SEP, EM_LIMITTEXT, 12, 0);
    EnableWindow(GetDlgItem(dlg, MD_SEP), s.layout == 1);   // 分隔文字只有橫式用得到
    ComboAdd(dlg, MD_LIMSTYLE, T(S_MON_LS_TEXT), 0);
    ComboAdd(dlg, MD_LIMSTYLE, T(S_MON_LS_SOLID), 1);
    ComboAdd(dlg, MD_LIMSTYLE, T(S_MON_LS_HOLLOW), 2);
    SendDlgItemMessageW(dlg, MD_LIMSTYLE, CB_SETCURSEL, (WPARAM)((s.limitStyle >= 0 && s.limitStyle <= 2) ? s.limitStyle : 0), 0);
    ComboAdd(dlg, MD_METHOD, T(S_METHOD_CYC), 0);
    ComboAdd(dlg, MD_METHOD, T(S_METHOD_TIME), 1);
    ComboAdd(dlg, MD_METHOD, T(S_METHOD_EST), 2);
    SendDlgItemMessageW(dlg, MD_METHOD, CB_SETCURSEL, (WPARAM)((s.cpuMethod >= 0 && s.cpuMethod <= 2) ? s.cpuMethod : 0), 0);
    ComboAdd(dlg, MD_LATMETHOD, T(S_LAT_SAMPLE), 0);
    ComboAdd(dlg, MD_LATMETHOD, T(S_LAT_SMOOTH), 1);
    SendDlgItemMessageW(dlg, MD_LATMETHOD, CB_SETCURSEL, (WPARAM)(s.latMethod == 1 ? 1 : 0), 0);
    for (size_t i = 0; i < s.order.size(); ++i) {
        LRESULT idx = SendDlgItemMessageW(dlg, MD_ORDER, LB_ADDSTRING, 0, (LPARAM)kOvItemNames[s.order[i]]);
        SendDlgItemMessageW(dlg, MD_ORDER, LB_SETITEMDATA, (WPARAM)idx, (LPARAM)s.order[i]);
    }
    MakeDragList(GetDlgItem(dlg, MD_ORDER));   // 可用滑鼠拖曳調整顯示順序
    ComboFill(dlg, MD_INTERVAL, kOvIntervals, kOvIntervalCount, s.intervalMs, 2);
    ComboFill(dlg, MD_FONT, kOvFontSizes, kOvFontCount, s.fontSize, 0);
    ComboFill(dlg, MD_OPACITY, kOvOpacities, kOvOpacityCount, s.opacity, 1);
    SetDlgItemTextW(dlg, MD_TEXTCOLOR, Hex6(s.textColor).c_str());
    SetDlgItemTextW(dlg, MD_OUTLINE, Hex6(s.outlineColor).c_str());
    SetDlgItemTextW(dlg, MD_BGCOLOR, Hex6(s.bgColor).c_str());
    static const int editIds[3] = { MD_TEXTCOLOR, MD_OUTLINE, MD_BGCOLOR };
    for (int i = 0; i < 3; ++i) {
        SendDlgItemMessageW(dlg, editIds[i], EM_LIMITTEXT, 7, 0);
        UpdateSwatch(dlg, c, i);
    }
}

// 設定視窗的下拉式選單不顯示焦點框 (反白的選取項目外面的虛線框)：永遠維持「隱藏焦點框」的狀態，不會因為按了鍵盤而重新出現
static WNDPROC g_cmbOldProc = NULL;
static LRESULT CALLBACK NoFocusComboProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_UPDATEUISTATE) {
        WORD act = LOWORD(wp), fl = HIWORD(wp);
        if (act == UIS_CLEAR) fl &= (WORD)~UISF_HIDEFOCUS;
        else if (act == UIS_INITIALIZE) {
            act = UIS_SET;
            fl = UISF_HIDEFOCUS;
        } else fl |= UISF_HIDEFOCUS;
        if (act == UIS_CLEAR && fl == 0) return 0;
        wp = MAKEWPARAM(act, fl);
    }
    return CallWindowProcW(g_cmbOldProc, h, msg, wp, lp);
}

static BOOL CALLBACK HideComboFocusEnum(HWND h, LPARAM) {
    wchar_t cls[32];
    if (GetClassNameW(h, cls, 32) && lstrcmpiW(cls, L"ComboBox") == 0) {
        WNDPROC cur = (WNDPROC)GetWindowLongPtrW(h, GWLP_WNDPROC);
        if (cur != NoFocusComboProc) {
            if (!g_cmbOldProc) g_cmbOldProc = cur;
            SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)NoFocusComboProc);
        }
        SendMessageW(h, WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
    }
    return TRUE;
}

static void SetupSettingsDlg(HWND dlg, SetCtx* c) {
    EnumChildWindows(dlg, HideComboFocusEnum, 0);
    // 左側選單
    static const int navText[SP_COUNT] = { S_CAT_WINDOW, S_CAT_PRIO, S_CAT_CPU, S_M_MON, S_M_IMG, S_M_TMR, S_M_MAG, S_M_MK, S_M_MIR, S_M_DYE, S_CAT_OTHER, S_ABOUT_TITLE, S_M_MKX };
    for (int i = 0; i < kSpNavCount; ++i) SendDlgItemMessageW(dlg, SD_NAV, LB_ADDSTRING, 0, (LPARAM)T(navText[i]));
    // 遊戲視窗
    ComboAdd(dlg, SD_W_LOCKSTYLE, T(S_LOCKSTYLE_0), 0);
    ComboAdd(dlg, SD_W_LOCKSTYLE, T(S_LOCKSTYLE_1), 1);
    SendDlgItemMessageW(dlg, SD_W_MARGIN, EM_LIMITTEXT, 3, 0);
    // 染色小幫手：可選的按鍵
    {
        std::vector<int> vks = { VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_INSERT, VK_DELETE, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT };
        for (int v = VK_F1; v <= VK_F12; ++v) vks.push_back(v);
        for (int v = 'A'; v <= 'Z'; ++v) vks.push_back(v);
        for (int v = '0'; v <= '9'; ++v) vks.push_back(v);
        static const int sym[] = { VK_OEM_3, VK_OEM_MINUS, VK_OEM_PLUS, VK_OEM_4, VK_OEM_6, VK_OEM_5, VK_OEM_1, VK_OEM_7, VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2 };
        for (size_t k = 0; k < sizeof(sym) / sizeof(sym[0]); ++k) vks.push_back(sym[k]);
        for (int v = VK_NUMPAD0; v <= VK_NUMPAD9; ++v) vks.push_back(v);
        static const int pad[] = { VK_MULTIPLY, VK_ADD, VK_SUBTRACT, VK_DECIMAL, VK_DIVIDE };
        for (size_t k = 0; k < sizeof(pad) / sizeof(pad[0]); ++k) vks.push_back(pad[k]);
        vks.push_back(VK_PAUSE);
        vks.push_back(VK_SCROLL);
        ComboAdd(dlg, SD_D_MOVE, L"SetCursorPos", 0);
        ComboAdd(dlg, SD_D_MOVE, L"SendInput", 1);
        for (int i = 0; i < 4; ++i)
            for (size_t k = 0; k < vks.size(); ++k) ComboAdd(dlg, SD_D_KEY0 + i, DyeKeyName(vks[k]).c_str(), vks[k]);
    }
    // 優先權 / 親和性 (由高到低)
    for (int lv = 6; lv >= 1; --lv) {
        ComboAdd(dlg, SD_P_CPU, PrioName(lv), lv);
        ComboAdd(dlg, SD_P_GPU, PrioName(lv), lv);
    }
    for (int lv = 4; lv >= 1; --lv) ComboAdd(dlg, SD_P_IO, IoName(lv), lv);
    {
        HWND lv = GetDlgItem(dlg, SD_P_AFF);
        ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        RECT rc;
        GetClientRect(lv, &rc);
        LVCOLUMNW col;
        ZeroMemory(&col, sizeof(col));
        col.mask = LVCF_WIDTH;
        col.cx = std::max<int>(50, (int)rc.right - GetSystemMetrics(SM_CXVSCROLL) - 4);
        SendMessageW(lv, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        int row = 0;
        for (int i = 0; i < g_coreCount && i < 64; ++i) {
            if (!((g_maskAll >> i) & 1)) continue;
            wchar_t label[200];
            std::wstring ct = CoreTypeText(i);
            wsprintfW(label, T(S_CORE_ITEM), i, ct.c_str());
            LVITEMW it;
            ZeroMemory(&it, sizeof(it));
            it.mask = LVIF_TEXT | LVIF_PARAM;
            it.iItem = row;
            it.pszText = label;
            it.lParam = i;
            SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
            ++row;
        }
    }
    // CPU 限制
    ComboAdd(dlg, SD_C_COND, T(S_C_ALWAYS), 1);
    ComboAdd(dlg, SD_C_COND, T(S_C_MIN), 2);
    ComboAdd(dlg, SD_C_COND, T(S_C_BG), 3);
    for (int i = 0; i < kRatioCount; ++i) ComboAdd(dlg, SD_C_RATIO, ComboLabel(1, kRatios[i]).c_str(), kRatios[i]);
    // 其他
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_SETTINGS), 0);
    ComboAdd(dlg, SD_O_DBL, T(S_M_TOGGLE), 1);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_TASKBAR), 2);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_CPU), 3);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MON), 4);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_IMG), 5);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_TMR), 6);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MAG), 7);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MK), 8);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MIR), 9);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_DYE), 10);
    static const int updText[6] = { S_UPD_H1, S_UPD_H3, S_UPD_H6, S_UPD_H12, S_UPD_H24, S_UPD_H168 };
    for (int k = 0; k < 6; ++k) ComboAdd(dlg, SD_O_UPDFREQ, T(updText[k]), kUpdHours[k]);
    ComboAdd(dlg, SD_O_LANG, T(S_L_AUTO), UL_AUTO);
    for (int l = UL_ZHTW; l <= UL_KO; ++l) ComboAdd(dlg, SD_O_LANG, LangLabel(l), l);
    LoadSetVals(dlg, c->base);
    MonPageInit(dlg, c);
    ImgPageInit(dlg, c);
    TmrPageInit(dlg, c);
    TmrConsumeSelReq(dlg, c);
    MagPageInit(dlg, c);
    MkPageInit(dlg);
    MkxPageInit(dlg);
    MirPageInit(dlg, c);
    // 關於：診斷記錄用等寬字型、連結用底線字型
    c->font = CreateFontW(-MulDiv(9, WindowDpi(dlg), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    if (c->font) SendDlgItemMessageW(dlg, AB_LOG, WM_SETFONT, (WPARAM)c->font, TRUE);
    SendDlgItemMessageW(dlg, AB_TEXT, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);   // 說明文字的左邊和上方的版本、連結對齊
    {
        HFONT base = (HFONT)SendMessageW(dlg, WM_GETFONT, 0, 0);
        LOGFONTW lf;
        if (base && GetObjectW(base, sizeof(lf), &lf)) {
            lf.lfUnderline = TRUE;
            c->linkFont = CreateFontIndirectW(&lf);
            if (c->linkFont) SendDlgItemMessageW(dlg, AB_LINK, WM_SETFONT, (WPARAM)c->linkFont, TRUE);
        }
    }
    SetTimer(dlg, TIMER_SD_LOG, 1000, NULL);   // 診斷記錄每秒更新一次 (只在「關於」頁)
    SelectPage(dlg, c, c->page);
    SetFocus(GetDlgItem(dlg, SD_NAV));
}

// ---------------------------------------------------------------------------
//  左側分頁清單的提示：滑鼠停在任一項目上顯示完整名稱 (較長的語言在清單裡會被截成「...」)
// ---------------------------------------------------------------------------
static HWND g_navTip = NULL;
static WNDPROC g_navPrev = NULL;
static int g_navTipItem = -1;

static void NavTipInfo(HWND list, TOOLINFOW& ti) {
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.uFlags = TTF_IDISHWND | TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT;
    ti.hwnd = GetParent(list);
    ti.uId = (UINT_PTR)list;
}

// 滑鼠停留的項目改變：重畫原本和新的兩列 (非目前頁面的項目有淺色底色)
static void NavHover(HWND list, int idx) {
    const int old = g_navTipItem;
    g_navTipItem = idx;
    for (int i : { old, idx }) {
        RECT r;
        if (i >= 0 && SendMessageW(list, LB_GETITEMRECT, (WPARAM)i, (LPARAM)&r) != LB_ERR) InvalidateRect(list, &r, FALSE);
    }
}

static void NavTipHide(HWND list) {
    if (g_navTipItem < 0) return;
    NavHover(list, -1);
    TOOLINFOW ti;
    NavTipInfo(list, ti);
    SendMessageW(g_navTip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
}

static void NavTipMove(HWND list, POINT pt) {
    const LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
    const int idx = (int)LOWORD(hit);
    RECT r;
    if (HIWORD(hit) || SendMessageW(list, LB_GETITEMRECT, (WPARAM)idx, (LPARAM)&r) == LB_ERR || !PtInRect(&r, pt)) {
        NavTipHide(list);
        return;
    }
    if (idx == g_navTipItem) return;
    wchar_t text[128];
    text[0] = 0;
    if (SendMessageW(list, LB_GETTEXTLEN, (WPARAM)idx, 0) >= 128) return;
    SendMessageW(list, LB_GETTEXT, (WPARAM)idx, (LPARAM)text);
    TOOLINFOW ti;
    NavTipInfo(list, ti);
    ti.lpszText = text;
    SendMessageW(g_navTip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    POINT at = { pt.x, r.bottom };   // 顯示在該項目下方
    ClientToScreen(list, &at);
    SendMessageW(g_navTip, TTM_TRACKPOSITION, 0, MAKELPARAM(at.x + 8, at.y + 2));
    SendMessageW(g_navTip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    NavHover(list, idx);
}

static LRESULT CALLBACK NavListProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT te = { sizeof(te), TME_LEAVE, h, 0 };
        TrackMouseEvent(&te);
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        NavTipMove(h, pt);
    } else if (msg == WM_MOUSELEAVE || msg == WM_LBUTTONDOWN) {
        NavTipHide(h);
    }
    return CallWindowProcW(g_navPrev, h, msg, wp, lp);
}

static void NavTipInit(HWND dlg) {
    HWND list = GetDlgItem(dlg, SD_NAV);
    if (!list) return;
    g_navTipItem = -1;
    g_navTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                               0, 0, 0, 0, dlg, NULL, g_hInst, NULL);
    if (!g_navTip) return;
    TOOLINFOW ti;
    NavTipInfo(list, ti);
    ti.lpszText = (LPWSTR)L"";
    SendMessageW(g_navTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    g_navPrev = (WNDPROC)SetWindowLongPtrW(list, GWLP_WNDPROC, (LONG_PTR)NavListProc);
}

// 設定視窗的工作列按鈕右下角的小圖示：白色齒輪 + 1 px 深色描邊 (16 px，依 DPI 放大)
static HICON MakeGearIcon(int sz) {
    if (!ImgEnsureGdip()) return NULL;
    Gdiplus::Bitmap bmp(sz, sz, PixelFormat32bppARGB);
    Gdiplus::Graphics gfx(&bmp);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
    float fs = (float)sz, c = fs / 2.0f;
    const int teeth = 8;
    const float pi = 3.14159265359f, pi2 = 6.28318530718f;
    float ro = fs * 0.46f, ri = fs * 0.35f, step = pi2 / (float)teeth;   // 齒短而寬、角是圓的；外圍留 0.5 px 給描邊
    std::vector<Gdiplus::PointF> pts;
    const int samples = 16;   // 每個齒取樣的點數
    for (int k = 0; k < teeth; ++k) {
        for (int j = 0; j < samples; ++j) {
            // 以齒中心為 0，d = 與齒中心的角度距離 (單位：一個齒的週期)，範圍 -0.5 ~ 0.5
            float d = ((float)j + 0.5f) / (float)samples - 0.5f;
            float ad = std::fabs(d);
            float r;
            if (ad <= 0.22f) r = ro;                      // 齒頂 (平的)
            else if (ad >= 0.36f) r = ri;                 // 齒根
            else {                                        // 圓滑的過渡，齒的角不會尖
                float t = (ad - 0.22f) / 0.14f;
                r = ro - (ro - ri) * (1.0f - std::cos(pi * t)) / 2.0f;
            }
            float a = ((float)k + d + 0.5f) * step;
            pts.push_back(Gdiplus::PointF(c + r * std::cos(a), c + r * std::sin(a)));
        }
    }
    Gdiplus::GraphicsPath gear;
    gear.AddPolygon(pts.data(), (INT)pts.size());
    Gdiplus::SolidBrush fg(Gdiplus::Color(255, 250, 250, 250));
    gfx.FillPath(&fg, &gear);
    Gdiplus::Pen outline(Gdiplus::Color(255, 30, 34, 40), std::max(1.0f, fs / 16.0f));   // 1 px 深色描邊 (16 px 時)
    outline.SetLineJoin(Gdiplus::LineJoinRound);
    gfx.DrawPath(&outline, &gear);
    float rh = fs * 0.17f;   // 中心圓：填滿深色
    Gdiplus::SolidBrush hole(Gdiplus::Color(255, 30, 34, 40));
    gfx.FillEllipse(&hole, c - rh, c - rh, rh * 2.0f, rh * 2.0f);
    HICON h = NULL;
    bmp.GetHICON(&h);
    return h;
}

static int g_gearTries = 0;   // 開啟設定視窗後，每 250 ms 重新套用一次齒輪 (最多 12 次)，確保工作列按鈕建立後一定設定得到

static void SettingsApplyGearBadge(HWND dlg) {
    if (!g_tbl3) {
        ITaskbarList3* tl = NULL;
        if (FAILED(CoCreateInstance(__uuidof(TaskbarList), NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl))) || !tl) return;
        if (FAILED(tl->HrInit())) {
            tl->Release();
            return;
        }
        g_tbl3 = tl;
    }
    if (!g_gearIcon) g_gearIcon = MakeGearIcon(std::max(16, MulDiv(16, OverlayDpi(), 96)));
    if (!g_gearIcon) return;
    wchar_t title[64];
    title[0] = 0;
    GetWindowTextW(dlg, title, 64);
    g_tbl3->SetOverlayIcon(dlg, g_gearIcon, title);
}

// 重新建立設定視窗：變更語言、顯示縮放或解析度改變時使用 (保留位置、目前頁面、選擇的組別與尚未套用的內容)
static void SettingsReopen(HWND dlg, SetCtx* c) {
    RECT r;
    if (!IsIconic(dlg) && GetWindowRect(dlg, &r)) {
        c->pos.x = r.left;
        c->pos.y = r.top;
        c->hasPos = true;
    }
    c->carry.clear();
    for (int i = 0; i < kStagedCount && i < (int)c->shown.size(); ++i) {
        std::wstring v = StagedGet(dlg, kStaged[i]);
        if (v != c->shown[i]) c->carry.push_back(std::make_pair(i, v));
    }
    c->keep = true;   // 各頁選擇的組別一併保留 (暫存狀態不受影響)
    c->reopen = true;
    EndDialog(dlg, IDRETRY);
}

static void SettingsRebuild(HWND dlg, SetCtx* c) {
    // 開著子對話框 (選色、訊息框等)、正在畫面上編輯，或還按著滑鼠 (拖曳視窗中) 時，等結束後再重新建立
    if (!IsWindowVisible(dlg) || !IsWindowEnabled(dlg) || GetAsyncKeyState(VK_LBUTTON) < 0) {
        SetTimer(dlg, TIMER_SD_LANG, 300, NULL);
        return;
    }
    KillTimer(dlg, TIMER_SD_LANG);
    // 即時預覽的頁面：先套用輸入中的內容
    ImgPageApplyEdits(dlg, c);
    TmrPageApplyEdits(dlg, c);
    MagPageApplyEdits(dlg, c);
    MkPageApplyEdits(dlg);
    MirPageApplyEdits(dlg, c);   // 輸入中的內容套用到預覽 (尚未儲存)
    TmrRefreshDefaults();        // 換語言時，輸入框裡舊語言的預設文字不要寫回去
    SettingsReopen(dlg, c);
}

static INT_PTR CALLBACK SettingsDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    SetCtx* c = (SetCtx*)GetWindowLongPtrW(dlg, GWLP_USERDATA);
    if (SdScrollMsg(dlg, msg, wp, lp)) return TRUE;
    if (g_msgTaskbarBtn && msg == g_msgTaskbarBtn) {   // 工作列按鈕建立好了：疊上齒輪圖示
        SettingsApplyGearBadge(dlg);
        return TRUE;
    }
    if (g_dragListMsg && msg == g_dragListMsg && c && lp) {
        DRAGLISTINFO* di = (DRAGLISTINFO*)lp;
        HWND lb = di->hWnd;
        int count = (int)SendMessageW(lb, LB_GETCOUNT, 0, 0);
        LRESULT res = 0;
        auto itemAt = [&](POINT pt) -> int {
            int it = LBItemFromPt(lb, pt, TRUE);
            if (it < 0) {   // 清單的空白處 = 放到最後
                POINT p = pt;
                ScreenToClient(lb, &p);
                RECT rc;
                GetClientRect(lb, &rc);
                if (PtInRect(&rc, p)) it = count;
            }
            return it;
        };
        switch (di->uNotification) {
        case DL_BEGINDRAG:
            c->dragIdx = LBItemFromPt(lb, di->ptCursor, TRUE);
            res = (c->dragIdx >= 0) ? TRUE : FALSE;
            break;
        case DL_DRAGGING: {
            int it = itemAt(di->ptCursor);
            ShowInsertLine(lb, c, it);
            res = (it >= 0) ? DL_MOVECURSOR : DL_STOPCURSOR;
            break;
        }
        case DL_DROPPED: {
            int it = itemAt(di->ptCursor);
            ShowInsertLine(lb, c, -1);
            if (it >= 0 && c->dragIdx >= 0) ListMove(lb, c->dragIdx, it);
            c->dragIdx = -1;
            PostMessageW(dlg, WM_SD_MKPUB, 0, 0);   // 順序改變：更新監控預覽
            break;
        }
        case DL_CANCELDRAG:
            ShowInsertLine(lb, c, -1);
            c->dragIdx = -1;
            break;
        }
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, res);
        return TRUE;
    }
    switch (msg) {
    case WM_INITDIALOG:
        c = (SetCtx*)lp;
        SetWindowLongPtrW(dlg, GWLP_USERDATA, (LONG_PTR)c);
        g_setDlg = dlg;
        g_sdReady = false;
        // 先移到原本的位置 (換到不同縮放的螢幕時系統會先自動放大)，之後的排版才用正確的大小
        if (c->hasPos) SetWindowPos(dlg, NULL, c->pos.x, c->pos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        SendDlgItemMessageW(dlg, SD_NAV, LB_SETITEMHEIGHT, 0, MulDiv(24, WindowDpi(dlg), 96));
        NavTipInit(dlg);
        g_monDlgHwnd = dlg;
        {   // 工作列 / Alt+Tab / 標題列使用程式圖示 (和通知區域圖示同一個圖示檔，依大小各載入一次，共用的圖示不需要釋放)
            HICON big = g_iconNormal;   // 大圖示 (工作列 / Alt+Tab) 和通知區域用同一張 32x32 的圖，顏色才會一致 (圖示檔裡 48 / 64 的版本顏色比較深)
            HICON smallIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
            if (!big) big = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_SHARED);
            if (!smallIcon) smallIcon = g_iconNormal;
            if (big) SendMessageW(dlg, WM_SETICON, ICON_BIG, (LPARAM)big);
            if (smallIcon) SendMessageW(dlg, WM_SETICON, ICON_SMALL, (LPARAM)smallIcon);
        }
        MirUpdateVisibility();   // 設定視窗開啟 (之後前景改變會再判斷一次)
        SetupSettingsDlg(dlg, c);
        StagedRestore(dlg, c);
        TmrFixSepGap(dlg, c);
        MonSpreadChecks(dlg);
        MonSpreadItems(dlg);
        TmrSpreadChecks(dlg);
        TmrFixTestRow(dlg);
        NoteLayoutInit(dlg, c);
        // 程式以系統管理員身分執行時，系統預設會擋掉 TaskbarButtonCreated 訊息 (UIPI)，要明確允許；
        // 另外在視窗顯示後的前幾秒定時重試，工作列按鈕建立前呼叫 SetOverlayIcon 不會有效果
        if (g_msgTaskbarBtn) ChangeWindowMessageFilterEx(dlg, g_msgTaskbarBtn, MSGFLT_ALLOW, NULL);
        g_gearTries = 0;
        SettingsApplyGearBadge(dlg);
        SetTimer(dlg, TIMER_SD_GEAR, 250, NULL);
        SdCheckInit(dlg);
        SdScrollFit(dlg, c);   // 螢幕放不下時改成可捲動
        g_sdReady = true;
        return FALSE;   // 焦點已自行設定
    case WM_SD_LANG:
        if (c) SettingsRebuild(dlg, c);
        return TRUE;
    case WM_DPICHANGED:      // 顯示縮放改變 (或拖到縮放不同的螢幕)
    case WM_DISPLAYCHANGE:   // 解析度改變
        if (c && g_sdReady) SetTimer(dlg, TIMER_SD_LANG, 300, NULL);   // 稍後整個重新排版
        break;               // 系統的預設處理照常進行
    case WM_SD_SELPAGE:
        if (c) {
            SelectPage(dlg, c, (int)wp);
            if ((int)wp == SP_TMR) TmrConsumeSelReq(dlg, c);
        }
        return TRUE;
    case WM_SD_TMRCHANGED:
        if (c) TmrPageLoad(dlg, c);
        return TRUE;
    case WM_SD_MAGCHANGED:
        if (c) MagPageLoad(dlg, c);
        return TRUE;
    case WM_SD_MIRCHANGED:
        if (c) MirPageLoad(dlg, c);
        return TRUE;
    case WM_SD_MIREDIT:
        if (c) MirPageEditDone(dlg, c, wp != 0);
        return TRUE;
    case WM_SD_DYEEDIT:   // 染色小幫手的畫面編輯結束：儲存時把座標填回設定頁，再顯示設定視窗
        if (wp != 0) {
            for (int i = 0; i < 6; ++i) SetDlgItemInt(dlg, SD_D_GEO0 + i, (UINT)g_dyeEdResult[i], TRUE);
        }
        ShowWindow(dlg, SW_SHOW);
        SetForegroundWindow(dlg);
        return TRUE;
    case WM_SD_MKCHANGED:
        MkPageLoad(dlg);
        return TRUE;

    case WM_SD_IMGCHANGED:
        if (c) {
            int w = (int)wp;
            if (w <= -100) {   // 滑鼠點了畫面上未鎖定的圖片 / 便利貼：選擇組別切換成該組 (wp = -100 - 組別)
                int gi = -100 - w;
                if (gi >= 0 && gi < g_imgCount && gi != c->imgSel) {
                    ImgPageApplyEdits(dlg, c);
                    c->imgSel = gi;
                    ImgPageLoad(dlg, c);
                }
            } else if (w < 0) {
                ImgPageLoad(dlg, c);
            } else if (w == c->imgSel) {
                ImgPageLoadGeom(dlg, c);
            }
        }
        return TRUE;
    case WM_MEASUREITEM: {   // 左側選單：每一項的高度
        MEASUREITEMSTRUCT* mi = (MEASUREITEMSTRUCT*)lp;
        if (mi->CtlID != SD_NAV) break;
        mi->itemHeight = (UINT)MulDiv(24, WindowDpi(dlg), 96);
        return TRUE;
    }
    case WM_DRAWITEM: {   // 左側選單：選取項目用反白色，文字垂直置中
        const DRAWITEMSTRUCT* di = (const DRAWITEMSTRUCT*)lp;
        if (di->CtlID != SD_NAV) break;
        if ((int)di->itemID < 0) return TRUE;
        bool sel = (di->itemState & ODS_SELECTED) != 0;
        FillRect(di->hDC, &di->rcItem, GetSysColorBrush(sel ? COLOR_HIGHLIGHT : COLOR_WINDOW));
        if (!sel && (int)di->itemID == g_navTipItem) {   // 滑鼠停留：反白色混入視窗底色的淺色
            const COLORREF a = GetSysColor(COLOR_HIGHLIGHT), b = GetSysColor(COLOR_WINDOW);
            HBRUSH hb = CreateSolidBrush(RGB((GetRValue(a) + GetRValue(b) * 7) / 8, (GetGValue(a) + GetGValue(b) * 7) / 8,
                                             (GetBValue(a) + GetBValue(b) * 7) / 8));
            FillRect(di->hDC, &di->rcItem, hb);
            DeleteObject(hb);
        }
        wchar_t txt[128] = L"";
        SendMessageW(di->hwndItem, LB_GETTEXT, (WPARAM)di->itemID, (LPARAM)txt);
        HFONT f = (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0);
        HGDIOBJ old = f ? SelectObject(di->hDC, f) : NULL;
        SetBkMode(di->hDC, TRANSPARENT);
        SetTextColor(di->hDC, GetSysColor(sel ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
        RECT tr = di->rcItem;
        tr.left += MulDiv(8, WindowDpi(dlg), 96);
        tr.right -= MulDiv(4, WindowDpi(dlg), 96);
        DrawTextW(di->hDC, txt, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (old) SelectObject(di->hDC, old);
        // 左側選單不畫鍵盤焦點框 (選取的項目已經用反白顯示)
        return TRUE;
    }
    case WM_TIMER:
        if (wp == TIMER_SD_GEAR) {   // 齒輪圖示重試
            SettingsApplyGearBadge(dlg);
            if (++g_gearTries >= 12) KillTimer(dlg, TIMER_SD_GEAR);
            return TRUE;
        }
        if (wp == TIMER_SD_LANG) {   // 重新建立視窗 (新語言 / 新縮放)
            if (c) SettingsRebuild(dlg, c);
            return TRUE;
        }
        if (c && c->page == SP_ABOUT) UpdateAboutLog(dlg, c);
        return TRUE;
    case WM_CTLCOLORSTATIC: {
        int id = GetDlgCtrlID((HWND)lp);
        if (c && id == SD_I_COLORSW && c->imgSw) return (INT_PTR)c->imgSw;
        if (c && id == SD_I_NBGSW && c->noteSw[0]) return (INT_PTR)c->noteSw[0];
        if (c && id == SD_I_NFGSW && c->noteSw[1]) return (INT_PTR)c->noteSw[1];
        if (c && id == SD_I_NBCSW && c->noteSw[2]) return (INT_PTR)c->noteSw[2];
        if (c && id == SD_M_CROSSSW && c->magSw) return (INT_PTR)c->magSw;
        if (c && id == SD_T_MTEXTSW && c->tmSw[0]) return (INT_PTR)c->tmSw[0];
        if (c && id == SD_T_MOLSW && c->tmSw[1]) return (INT_PTR)c->tmSw[1];
        if (c && id == SD_T_MBGSW && c->tmSw[2]) return (INT_PTR)c->tmSw[2];
        if (HBRUSH cb = ClkSwatchBrush(id)) return (INT_PTR)cb;
        if (c && id == MD_TEXTSWATCH && c->sw[0]) return (INT_PTR)c->sw[0];
        if (c && id == MD_OUTSWATCH && c->sw[1]) return (INT_PTR)c->sw[1];
        if (c && id == MD_BGSWATCH && c->sw[2]) return (INT_PTR)c->sw[2];
        if (id == SD_D_HIDENOTE) {   // 染色小幫手頁的隱藏提示：紅色文字
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(200, 0, 0));
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
        }
        if (id == AB_LINK) {   // 連結：藍色文字
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(0, 102, 204));
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    }
    case WM_SETCURSOR:   // 連結：滑鼠變成手形
        if ((HWND)wp == GetDlgItem(dlg, AB_LINK) && IsWindowVisible((HWND)wp)) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32649)));   // IDC_HAND
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
            return TRUE;
        }
        break;
    case WM_SD_MKPUB:
        MkPublish();
        if (c && g_sdReady) MonLivePreview(dlg);
        return TRUE;
    case WM_LBUTTONDOWN:   // 點空白處 (含說明文字、群組框)：取消輸入框的焦點
        DlgDropEditFocus(dlg);
        break;
    case WM_COMMAND: {
        PostMessageW(dlg, WM_SD_MKPUB, 0, 0);   // 這次操作處理完後，更新輸入執行緒用的滑鼠鍵設定
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (lp && (code == CBN_CLOSEUP || code == CBN_SELCHANGE)) InvalidateRect((HWND)lp, NULL, FALSE);   // 清單收合後重畫箭頭
        if (lp && code == STN_CLICKED && PickSwatchColor(dlg, id)) return TRUE;   // 點任何一個顏色色塊 (要在各頁的處理之前)
        if (c && g_sdReady && lp && code == EN_CHANGE) ColorEditPreview(dlg, id, (HWND)lp);   // 色碼打完整就更新畫面上的預覽
        if (c && code == EN_CHANGE) ClkSwatchOnEdit(dlg, id);   // 時鐘外觀的色碼框：色塊跟著輸入變色 (同樣要在前面)
        if (c && ImgPageCommand(dlg, c, id, code)) return TRUE;   // 圖片置頂頁
        if (c && TmrPageCommand(dlg, c, id, code)) return TRUE;   // 倒數/計時器頁
        if (c && MagPageCommand(dlg, c, id, code)) return TRUE;   // 放大鏡頁
        if (c && code == BN_CLICKED && id == SD_K_ADV) {   // 滑鼠鍵頁：輸入方式進階設定
            SelectPage(dlg, c, SP_MKX);
            return TRUE;
        }
        if (c && code == BN_CLICKED && id == SD_X_BACK) {   // 進階頁：回到滑鼠鍵頁
            SelectPage(dlg, c, SP_MK);
            return TRUE;
        }
        if (id == SD_D_GEORESET && code == BN_CLICKED) {   // 恢復預設座標 (按「套用」才生效)
            for (int i = 0; i < 6; ++i) SetDlgItemInt(dlg, SD_D_GEO0 + i, (UINT)kDyeGeoDef[i], TRUE);
            return TRUE;
        }
        if (id == SD_D_GEOEDIT && code == BN_CLICKED) {   // 在畫面上編輯：用設定頁目前的數值 (不是已生效的數值) 當起點
            int v[6];
            for (int i = 0; i < 6; ++i) {
                BOOL ok = FALSE;
                int g = (int)GetDlgItemInt(dlg, SD_D_GEO0 + i, &ok, TRUE);
                v[i] = ok ? std::min(std::max(g, kDyeGeoLo[i]), kDyeGeoHi[i]) : kDyeGeoDef[i];
            }
            ShowWindow(dlg, SW_HIDE);   // 先隱藏設定視窗，才不會蓋住要偵測的色盤；編輯期間也維持隱藏
            Sleep(80);
            if (!DyeEditBegin(v)) {
                ShowWindow(dlg, SW_SHOW);
                SetForegroundWindow(dlg);
            }
            return TRUE;
        }
        if (id == SD_D_RESET && code == BN_CLICKED) {   // 染色小幫手頁：恢復預設按鍵 (按「套用」才生效)
            for (int i = 0; i < 4; ++i) ComboSelectValue(dlg, SD_D_KEY0 + i, kDyeKeyDef[i], DyeKeyName(kDyeKeyDef[i]));
            return TRUE;
        }
        if (c && MirPageCommand(dlg, c, id, code)) return TRUE;   // 畫面鏡像頁
        if (c && MkxPageCommand(dlg, id, code)) return TRUE;      // 滑鼠鍵 (輸入方式) 頁
        if (MkPageCommand(dlg, id, code)) return TRUE;   // 滑鼠鍵頁
        if (id == SD_NAV && code == LBN_SELCHANGE) {
            int sel = (int)SendDlgItemMessageW(dlg, SD_NAV, LB_GETCURSEL, 0, 0);
            if (c && sel >= 0 && sel != c->page) SelectPage(dlg, c, sel);
            return TRUE;
        }
        if (id == MD_LAYOUT && code == CBN_SELCHANGE) {
            EnableWindow(GetDlgItem(dlg, MD_SEP), ComboValue(dlg, MD_LAYOUT, 0) == 1);
            return TRUE;
        }
        if (code == EN_CHANGE && c) {
            if (id == MD_TEXTCOLOR) UpdateSwatch(dlg, c, 0);
            else if (id == MD_OUTLINE) UpdateSwatch(dlg, c, 1);
            else if (id == MD_BGCOLOR) UpdateSwatch(dlg, c, 2);
            return TRUE;
        }
        if (id == SD_W_RESET && code == BN_CLICKED) {   // 重置視窗大小和位置：立即執行 (和選單相同)
            HandleCommand(ID_RESET);
            if (c) {
                c->base.borderless = g_borderless;
                DlgSetChecked(dlg, SD_W_BORDERLESS, g_borderless);
            }
            return TRUE;
        }
        if ((id == SD_P_ALL || id == SD_P_P || id == SD_P_PNOHT || id == SD_P_E) && code == BN_CLICKED) {
            unsigned long long m = (unsigned long long)g_maskAll;
            if (id == SD_P_P) m = (unsigned long long)g_maskP;
            else if (id == SD_P_PNOHT) m = (unsigned long long)g_maskPnoHT;
            else if (id == SD_P_E) m = (unsigned long long)g_maskE;
            AffListSet(GetDlgItem(dlg, SD_P_AFF), m);
            return TRUE;
        }
        if (id == MD_RESETPOS) {
            g_ovX = 20;
            g_ovY = 20;
            g_ovMonitor.clear();
            g_ovPosDirty = true;
            OverlayRefresh();
            return TRUE;
        }
        if (id == AB_LINK && code == 0) {   // STN_CLICKED
            OpenUrl(APP_URL_WSTR);
            return TRUE;
        }
        if (id == SD_O_UPDCHK && code == BN_CLICKED) {
            UpdCheckNow(true);
            return TRUE;
        }
        if (id == AB_COPY) {
            CopyTextToClipboard(dlg, BuildDebugText());   // 立即複製目前的記錄
            return TRUE;
        }
        if (id == AB_PAUSE && c) {
            c->paused = !c->paused;
            SetDlgItemTextW(dlg, AB_PAUSE, T(c->paused ? S_DLG_AUTO_UPDATE : S_DLG_STOP_UPDATE));
            if (!c->paused) UpdateAboutLog(dlg, c);
            return TRUE;
        }
        if (id == MD_APPLY && c) {
            ImgPageApplyEdits(dlg, c);
            TmrPageApplyEdits(dlg, c);
            MagPageApplyEdits(dlg, c);
            MkPageApplyEdits(dlg);
            MirPageApplyEdits(dlg, c);
            bool lc = false;
            bool okc = CommitSettings(dlg, c, &lc);
            if (okc && lc) {   // 變更語言後重新建立視窗，套用新語言
                SettingsReopen(dlg, c);
            }
            return TRUE;
        }
        if (id == IDOK && c) {
            if (DlgDropEditFocus(dlg)) return TRUE;   // 在輸入框按 Enter：只取消焦點，不關閉視窗
            ImgPageApplyEdits(dlg, c);
            TmrPageApplyEdits(dlg, c);
            MagPageApplyEdits(dlg, c);
            MkPageApplyEdits(dlg);
            MirPageApplyEdits(dlg, c);
            bool lc = false;
            if (!CommitSettings(dlg, c, &lc)) return TRUE;
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        if (id == IDCANCEL) {
            g_sdReady = false;                   // 之後才送達的訊息不可以再套用預覽
            if (c) ApplyOvSettings(c->before);   // 監控設定回復到開啟視窗之前的狀態
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    case WM_DESTROY:
        g_sdReady = false;
        SdScrollEnd();
        KillTimer(dlg, TIMER_SD_LOG);
        if (c) {
            for (int i = 0; i < 3; ++i) {
                if (c->sw[i]) DeleteObject(c->sw[i]);
                c->sw[i] = NULL;
            }
            if (c->imgSw) DeleteObject(c->imgSw);
            c->imgSw = NULL;
            for (int k = 0; k < 3; ++k) {
                if (c->noteSw[k]) DeleteObject(c->noteSw[k]);
                c->noteSw[k] = NULL;
            }
            if (c->magSw) DeleteObject(c->magSw);
            c->magSw = NULL;
            for (int i = 0; i < 4; ++i) {
                if (c->tmSw[i]) DeleteObject(c->tmSw[i]);
                c->tmSw[i] = NULL;
            }
            TmrPreviewStop(dlg);
            ClkSwatchFree();
            for (int i = 0; i < kTmrCount; ++i) {   // 關閉設定視窗時，停止測試中的訊息 / 音效
                if (g_tmrRun[i].sndTest) TmrSoundStop(i);
                if (g_tmrRun[i].msgTest) TmrStopAlarm(i);
            }
            if (c->font) {
                DeleteObject(c->font);
                c->font = NULL;
            }
            if (c->linkFont) {
                DeleteObject(c->linkFont);
                c->linkFont = NULL;
            }
        }
        g_monDlgHwnd = NULL;
        g_setDlg = NULL;
        g_monPreview = false;
        g_ovDebug = false;
        break;
    }
    return FALSE;
}

// 說明文字整理成條列：每個句子一項 (以「。」或英文句點分開；括號 / 引號內的不分)
static std::wstring NoteBullets(const std::wstring& src) {
    std::wstring out, cur;
    int depth = 0;
    for (size_t i = 0; i <= src.size(); ++i) {
        const wchar_t ch = i < src.size() ? src[i] : L'\n';
        bool end = (ch == L'\n');
        if (!end) {
            cur += ch;
            if (ch == L'(' || ch == L'（' || ch == L'「') ++depth;
            else if ((ch == L')' || ch == L'）' || ch == L'」') && depth > 0) --depth;
            else if (depth == 0 && ch == L'。') end = true;
            else if (depth == 0 && ch == L'.' && i + 1 < src.size() && src[i + 1] == L' ') {
                const size_t n = cur.size();
                end = !(n >= 4 && (cur.compare(n - 4, 4, L"e.g.") == 0 || cur.compare(n - 4, 4, L"i.e.") == 0));
            }
        }
        if (!end) continue;
        depth = 0;
        size_t a = 0;
        while (a < cur.size() && (cur[a] == L' ' || cur[a] == L'•')) ++a;
        if (a < cur.size()) {
            if (!out.empty()) out += L"\r\n";
            out += L"• " + cur.substr(a);
        }
        cur.clear();
    }
    return out;
}

static void BuildSettingsTemplate(std::vector<WORD>& t, SetCtx* c) {
    const WORD BTN = 0x0080, EDT = 0x0081, STC = 0x0082, LST = 0x0083, CMB = 0x0085, NOID = 0xFFFF;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | DS_SETFOREGROUND | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    t.push_back((WORD)(style & 0xFFFF));
    t.push_back((WORD)(style >> 16));
    t.push_back(0);
    t.push_back(0x0004);            // 擴充樣式：WS_EX_APPWINDOW (0x00040000)，設定視窗開啟時在工作列顯示圖示，方便 Alt+Tab 切換
    size_t cditPos = t.size();
    t.push_back(0);                 // 控制項數量 (稍後填入)
    t.push_back(0);
    t.push_back(0);                 // x, y
    t.push_back((WORD)Lay::DlgW);
    t.push_back((WORD)Lay::DlgH);   // cx, cy (對話框單位)
    t.push_back(0);                 // 選單
    t.push_back(0);                 // 類別
    TmplStr(t, T(S_SET_TITLE));
    t.push_back(9);                 // 字型大小
    TmplStr(t, L"Segoe UI");

    int n = 0;
    WORD autoId = SD_AUTO_BASE;
    // 一般控制項：page = 所屬頁面 (-1 = 每頁都顯示)；頁面內容的 x 座標以 8 ~ 322 計算，這裡再往右移 (留出左側選單的位置)
    auto raw = [&](int page, DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) {
        if (id == NOID) id = autoId++;
        TmplItem(t, WS_CHILD | WS_VISIBLE | st, (short)x, (short)y, (short)cx, (short)cy, id, cls, text);
        ++n;
        c->pageOf.push_back(std::make_pair(id, page));
    };
    const int OX = 86;
    auto pg = [&](int page, DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) {
        raw(page, st, x + OX, y, cx, cy, id, cls, text);
    };
    const DWORD CHK = BS_AUTOCHECKBOX | WS_TABSTOP;
    const DWORD COMBO = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST;
    const DWORD HEXEDIT = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | ES_UPPERCASE;
    const DWORD HEXEDIT_PLAIN = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL;
    const DWORD LISTBOX = LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_BORDER | WS_TABSTOP;
    // 頁面下方的「說明」框 (top ~ bottom)；文字放在唯讀多行框，放不下時可捲動
    g_noteFits.clear();
    g_noteReady = false;
    auto noteBox = [&](int page, int x, int top, int cx, int bottom, WORD id, const std::wstring& text, WORD resBox = 0, WORD resText = 0) {
        NoteFit f = NoteFit();
        f.box = autoId++;
        if (id == NOID) id = autoId++;
        f.text = id;
        f.maxBottom = bottom;
        f.resBox = resBox;
        f.resText = resText;
        f.page = page;
        f.pending = NoteBullets(text);
        g_noteFits.push_back(f);
        pg(page, BS_GROUPBOX, x, top, cx, bottom - top, f.box, BTN, T(S_NOTE_GROUP));
        pg(page, ES_MULTILINE | ES_READONLY | WS_VSCROLL, x + 6, top + 12, cx - 10, bottom - top - 19, id, EDT, L"");
    };

    // 左側選單
    raw(-1, LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_BORDER | WS_TABSTOP, 8, 8, 78, Lay::PageBottom - 8, SD_NAV, LST, L"");   // 自行繪製：文字垂直置中

    // ---- 遊戲視窗 ----
    auto win = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_WINDOW, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int wg1 = 6;                      // 群組框「遊戲視窗」頂端
        const int wa1 = wg1 + Top;              // 無邊框
        const int wa2 = wa1 + Row;              // 鎖定
        const int wa3 = wa2 + Row;              // 鎖定方式 (標籤 + 下拉選單)
        const int wa4 = wa3 + Row;              // 隱藏遊戲工作列
        const int wa5 = wa4 + Row;              // 重置視窗大小及位置 (按鈕)
        const int wa6 = wa5 + Row;              // 說明文字
        const int we1 = wa6 + NoteDY + Note2 + BotPadNote;   // 群組框底端 (最後一項是說明文字)
        const int wg2 = we1 + Gap;              // 群組框「滑鼠」頂端
        const int wb1 = wg2 + Top;              // 限制滑鼠移動範圍
        const int wb2 = wb1 + Row;              // 邊距
        const int wb3 = wb2 + Row;              // 在遊戲視窗邊緣限制
        const int wb4 = wb3 + Row;              // 說明文字
        const int we2 = wb4 + NoteDY + Note2 + BotPadNote;   // 群組框底端 (最後一項是說明文字)
        const int subX = InX + 10;              // 子選項的標籤 x (縮排)
        const int subCtlX = 102;                // 鎖定方式下拉選單的 x
        win(BS_GROUPBOX, PageX, wg1, PageW, we1 - wg1, NOID, BTN, T(S_G_WINDOW));
        win(CHK, InX, wa1, InW, ChkH, SD_W_BORDERLESS, BTN, T(S_BORDERLESS));
        win(CHK, InX, wa2, InW, ChkH, SD_W_LOCK, BTN, T(S_M_LOCK));
        win(SS_LEFT, subX, wa3 + LblDY, subCtlX - subX - 2, LblH, NOID, STC, T(S_LOCKSTYLE));
        win(COMBO, subCtlX, wa3, InR - subCtlX, 80, SD_W_LOCKSTYLE, CMB, L"");
        win(CHK, InX, wa4, InW, ChkH, SD_W_HIDETB, BTN, T(S_M_HIDE_TASKBAR));
        win(BS_PUSHBUTTON | WS_TABSTOP, InX, wa5, 170, BtnH, SD_W_RESET, BTN, T(S_M_RESET));
        win(SS_LEFT, InX, wa6 + NoteDY, InW, Note2, NOID, STC, T(S_NOTE_WINDOWED));
        win(BS_GROUPBOX, PageX, wg2, PageW, we2 - wg2, NOID, BTN, T(S_G_MOUSE));
        win(CHK, InX, wb1, InW, ChkH, SD_W_CLIP, BTN, T(S_M_MOUSE_CLIP));
        win(SS_LEFT, subX, wb2 + LblDY, 104, LblH, NOID, STC, T(S_CLIP_MARGIN));
        win(HEXEDIT_PLAIN | ES_NUMBER, subX + 108, wb2, 36, ChkH, SD_W_MARGIN, EDT, L"");
        win(SS_LEFT, subX + 150, wb2 + LblDY, 60, LblH, NOID, STC, T(S_CLIP_RANGE));
        win(CHK, InX, wb3, InW, ChkH, SD_W_CLIPBL, BTN, T(S_CLIP_BL));
        win(SS_LEFT, InX, wb4 + NoteDY, InW, Note2, NOID, STC, T(S_TIP_FULLSCREEN));
    }

    // ---- 優先權 / 親和性 ----
    auto pri = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_PRIO, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int lvH = 184;                    // 核心清單的高
        const int btnW = (InW - Gap) / 2;       // 兩欄按鈕各自的寬
        const int pg1 = 6;                      // 群組框「優先權」頂端
        const int pa1 = pg1 + Top;              // CPU 優先權
        const int pa2 = pa1 + Row;              // GPU 優先權
        const int pa3 = pa2 + Row;              // I/O 優先權
        const int pe1 = pa3 + ChkH + BotPad;    // 群組框底端
        const int pg2 = pe1 + Gap;              // 群組框「CPU 親和性」頂端
        const int pb1 = pg2 + Top;              // 按鈕第 1 列
        const int pb2 = pb1 + Row;              // 按鈕第 2 列
        const int plv = pb2 + Row;              // 核心清單
        const int pe2 = plv + lvH + BotPad;     // 群組框底端
        const int ptip = pe2 + Gap;             // 「在工具提示顯示目前狀態」(在群組框外，靠左對齊群組框)
        pri(BS_GROUPBOX, PageX, pg1, PageW, pe1 - pg1, NOID, BTN, T(S_G_PRIO));
        pri(SS_LEFT, InX, pa1 + LblDY, CtlX - InX - 4, LblH, NOID, STC, T(S_M_CPUPRIO));
        pri(COMBO, CtlX, pa1, InR - CtlX, 100, SD_P_CPU, CMB, L"");
        pri(SS_LEFT, InX, pa2 + LblDY, CtlX - InX - 4, LblH, NOID, STC, T(S_M_GPUPRIO));
        pri(COMBO, CtlX, pa2, InR - CtlX, 100, SD_P_GPU, CMB, L"");
        pri(SS_LEFT, InX, pa3 + LblDY, CtlX - InX - 4, LblH, NOID, STC, T(S_M_IOPRIO));
        pri(COMBO, CtlX, pa3, InR - CtlX, 100, SD_P_IO, CMB, L"");
        pri(BS_GROUPBOX, PageX, pg2, PageW, pe2 - pg2, NOID, BTN, T(S_M_CPUAFF));
        pri(BS_PUSHBUTTON | WS_TABSTOP, InX, pb1, btnW, BtnH, SD_P_ALL, BTN, T(S_AFF_ALL));
        if (g_hybrid) {
            pri(BS_PUSHBUTTON | WS_TABSTOP, InR - btnW, pb1, btnW, BtnH, SD_P_P, BTN, T(S_AFF_P));
            pri(BS_PUSHBUTTON | WS_TABSTOP, InX, pb2, btnW, BtnH, SD_P_PNOHT, BTN, TS(S_AFF_PNOHT).c_str());
            pri(BS_PUSHBUTTON | WS_TABSTOP, InR - btnW, pb2, btnW, BtnH, SD_P_E, BTN, T(S_AFF_E));
        } else if (g_maskPnoHT != g_maskAll) {
            pri(BS_PUSHBUTTON | WS_TABSTOP, InR - btnW, pb1, btnW, BtnH, SD_P_PNOHT, BTN, TS(S_AFF_NOHT).c_str());   // 有超執行緒 / SMT 的一般 CPU
        }
        {
            TmplItemCls(t, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                        (short)(InX + OX), (short)plv, (short)InW, (short)lvH, SD_P_AFF, L"SysListView32", L"");
            ++n;
            c->pageOf.push_back(std::make_pair((WORD)SD_P_AFF, (int)SP_PRIO));
        }
        pri(CHK, PageX, ptip, PageW, ChkH, SD_P_TIP, BTN, T(S_M_TIPSHOW));
    }

    // ---- CPU 限制 ----
    auto cpu = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_CPU, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int cg1 = 6;                      // 群組框「CPU 限制」頂端
        const int ca1 = cg1 + Top;              // 啟用
        const int ca2 = ca1 + Row;              // 節能模式
        const int ca3 = ca2 + Row;              // 限制條件
        const int ca4 = ca3 + Row;              // 限制比例
        const int ce1 = ca4 + ChkH + BotPad;    // 群組框底端
        cpu(BS_GROUPBOX, PageX, cg1, PageW, ce1 - cg1, NOID, BTN, T(S_M_LIMIT));
        cpu(CHK, InX, ca1, InW, ChkH, SD_C_ENABLE, BTN, T(S_M_ENABLE));
        cpu(CHK, InX, ca2, InW, ChkH, SD_C_ECO, BTN, T(S_M_ECO));
        cpu(SS_LEFT, InX, ca3 + LblDY, CtlX - InX - 4, LblH, NOID, STC, T(S_M_COND));
        cpu(COMBO, CtlX, ca3, InR - CtlX, 80, SD_C_COND, CMB, L"");
        cpu(SS_LEFT, InX, ca4 + LblDY, CtlX - InX - 4, LblH, NOID, STC, T(S_M_RATIO));
        cpu(COMBO, CtlX, ca4, 90, 100, SD_C_RATIO, CMB, L"");
    }

    // ---- 效能監控 ----
    auto mon = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MON, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int mL = 212;                     // 「顯示項目」群組框的寬 (右邊緊接「顯示順序」群組框)
        const int mR = PageW - mL - Gap;        // 「顯示順序」群組框的寬
        const int cA = InX, cB = InX + 40, cC = InX + 86;   // 顯示項目的三欄：名稱 / 百分比 / 實際值
        const int cCw = PageX + mL - Pad - cC;  // 第三欄的寬 (到群組框內的右緣)
        const int dCtlX = 88;                   // 「顯示設定」的控制項欄 (標籤欄寬 68)
        const int sCtlX = dCtlX;                // 「外觀」的控制項欄：和「顯示設定」切齊
        const int me = PageTop;                 // 啟用監控
        const int mg1 = me + 2 * Row;           // 群組框「顯示項目」「顯示順序」(上面兩列是開關)
        const int m1 = mg1 + Top;               // 顯示項目的第 1 列 (共 6 列)
        const int me1 = m1 + 5 * Row + ChkH + BotPad;
        const int mg2 = me1 + Gap;              // 群組框「顯示設定」
        const int n1 = mg2 + Top;               // 第 1 列 (共 5 列)
        const int me2 = n1 + 4 * Row + ChkH + BotPad;
        const int mg3 = me2 + Gap;              // 群組框「外觀」
        const int s1 = mg3 + Top;               // 第 1 列 (共 6 列)
        const int me3 = s1 + 5 * Row + ChkH + BotPad;
        const int mo2 = me3 + Gap;              // 重設位置 (按鈕)
        // 開關 (最上方兩列)：啟用監控 + 鎖定位置 (水平位置由 MonSpreadChecks 依文字寬度調整)、僅在遊戲視窗於前景時顯示
        mon(CHK, PageX, me, PageW / 2, ChkH, MD_ENABLE, BTN, T(S_MON_ENABLE));
        mon(CHK, PageX + PageW / 2, me, PageW / 2, ChkH, MD_LOCK, BTN, T(S_MON_LOCK));
        mon(CHK, PageX, me + Row, PageW, ChkH, MD_FGONLY, BTN, T(S_MON_FGONLY_DLG));

        // 顯示項目 (左) 與顯示順序 (右，用滑鼠拖曳調整)
        mon(BS_GROUPBOX, PageX, mg1, mL, me1 - mg1, NOID, BTN, T(S_MON_ITEMS));
        mon(CHK, cA, m1, 38, ChkH, MD_CPU, BTN, L"CPU");
        mon(CHK, cB, m1, 44, ChkH, MD_CPU_PCT, BTN, T(S_MON_PCT));
        mon(CHK, cC, m1, cCw, ChkH, MD_CPU_ACT, BTN, T(S_MON_ACTUAL_GHZ));
        mon(CHK, cA, m1 + Row, 38, ChkH, MD_RAM, BTN, L"RAM");
        mon(CHK, cB, m1 + Row, 44, ChkH, MD_RAM_PCT, BTN, T(S_MON_PCT));
        mon(CHK, cC, m1 + Row, cCw, ChkH, MD_RAM_ACT, BTN, T(S_MON_ACTUAL_MB));
        mon(CHK, cA, m1 + 2 * Row, 100, ChkH, MD_GPU, BTN, L"GPU");
        mon(CHK, cA, m1 + 3 * Row, 38, ChkH, MD_VRAM, BTN, L"VRAM");
        mon(CHK, cB, m1 + 3 * Row, 44, ChkH, MD_VRAM_PCT, BTN, T(S_MON_PCT));
        mon(CHK, cC, m1 + 3 * Row, cCw, ChkH, MD_VRAM_ACT, BTN, T(S_MON_ACTUAL_MB));
        mon(CHK, cA, m1 + 4 * Row, 100, ChkH, MD_FPS, BTN, L"FPS");
        mon(CHK, cA, m1 + 5 * Row, 100, ChkH, MD_LAT, BTN, L"Latency");
        mon(BS_GROUPBOX, PageX + mL + Gap, mg1, mR, me1 - mg1, NOID, BTN, T(S_MON_ORDER));
        mon(LISTBOX, PageX + mL + Gap + Pad, m1, mR - Pad * 2, 5 * Row + ChkH, MD_ORDER, LST, L"");

        // 顯示設定：排列方式 (橫式可設定分隔文字)、更新頻率、CPU 使用率算法
        mon(BS_GROUPBOX, PageX, mg2, PageW, me2 - mg2, NOID, BTN, T(S_MON_DISPLAY));
        mon(SS_LEFT, InX, n1 + LblDY, dCtlX - InX - 4, LblH, NOID, STC, T(S_MON_LAYOUT));
        mon(COMBO, dCtlX, n1, 100, 80, MD_LAYOUT, CMB, L"");
        mon(SS_LEFT, InR - 72 - 2 - 44, n1 + LblDY, 44, LblH, NOID, STC, T(S_MON_SEPARATOR));
        mon(HEXEDIT_PLAIN, InR - 72, n1, 72, ChkH, MD_SEP, EDT, L"");
        mon(SS_LEFT, InX, n1 + Row + LblDY, dCtlX - InX - 4, LblH, NOID, STC, T(S_MON_INTERVAL));
        mon(COMBO, dCtlX, n1 + Row, InR - dCtlX, 80, MD_INTERVAL, CMB, L"");
        mon(SS_LEFT, InX, n1 + 2 * Row + LblDY, dCtlX - InX - 4, LblH, NOID, STC, T(S_MON_LIMITSTYLE));
        mon(COMBO, dCtlX, n1 + 2 * Row, InR - dCtlX, 80, MD_LIMSTYLE, CMB, L"");
        mon(SS_LEFT, InX, n1 + 3 * Row + LblDY, dCtlX - InX - 4, LblH, NOID, STC, T(S_MON_METHOD));
        mon(COMBO, dCtlX, n1 + 3 * Row, InR - dCtlX, 80, MD_METHOD, CMB, L"");
        mon(SS_LEFT, InX, n1 + 4 * Row + LblDY, dCtlX - InX - 4, LblH, NOID, STC, T(S_MON_LATMETHOD));
        mon(COMBO, dCtlX, n1 + 4 * Row, InR - dCtlX, 80, MD_LATMETHOD, CMB, L"");

        // 外觀
        mon(BS_GROUPBOX, PageX, mg3, PageW, me3 - mg3, NOID, BTN, T(S_MON_STYLE));
        mon(SS_LEFT, InX, s1 + LblDY, sCtlX - InX - 4, LblH, NOID, STC, T(S_MON_FONTSIZE));
        mon(COMBO, sCtlX, s1, 72, 80, MD_FONT, CMB, L"");
        mon(SS_LEFT, InX, s1 + Row + LblDY, sCtlX - InX - 4, LblH, NOID, STC, T(S_LBL_TEXTCOLOR));
        mon(HEXEDIT, sCtlX, s1 + Row, 52, ChkH, MD_TEXTCOLOR, EDT, L"");
        mon(WS_BORDER | SS_LEFT | SS_NOTIFY, sCtlX + 58, s1 + Row, 14, ChkH, MD_TEXTSWATCH, STC, L"");
        mon(SS_LEFT, InX, s1 + 2 * Row + LblDY, sCtlX - InX - 4, LblH, NOID, STC, T(S_LBL_OUTLINECOLOR));
        mon(HEXEDIT, sCtlX, s1 + 2 * Row, 52, ChkH, MD_OUTLINE, EDT, L"");
        mon(WS_BORDER | SS_LEFT | SS_NOTIFY, sCtlX + 58, s1 + 2 * Row, 14, ChkH, MD_OUTSWATCH, STC, L"");
        mon(SS_LEFT, InX, s1 + 3 * Row + LblDY, sCtlX - InX - 4, LblH, NOID, STC, T(S_MON_OPACITY));
        mon(COMBO, sCtlX, s1 + 3 * Row, 72, 80, MD_OPACITY, CMB, L"");
        mon(SS_LEFT, InX, s1 + 4 * Row + LblDY, sCtlX - InX - 4, LblH, NOID, STC, T(S_LBL_BGCOLOR));
        mon(HEXEDIT, sCtlX, s1 + 4 * Row, 52, ChkH, MD_BGCOLOR, EDT, L"");
        mon(WS_BORDER | SS_LEFT | SS_NOTIFY, sCtlX + 58, s1 + 4 * Row, 14, ChkH, MD_BGSWATCH, STC, L"");
        mon(CHK, InX, s1 + 5 * Row, InW, ChkH, MD_LOCKNOBG, BTN, T(S_MON_LOCKNOBG));

        // 其他
        mon(BS_PUSHBUTTON | WS_TABSTOP, PageX + PageW - 86, mo2, 86, BtnH, MD_RESETPOS, BTN, T(S_MON_RESETPOS));
    }

    // ---- 圖片置頂 ----
    auto img = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_IMG, st, x, y, cx, cy, id, cls, text); };
    const DWORD NUMEDIT = HEXEDIT_PLAIN | ES_NUMBER;
    {
        using namespace Lay;
        const int iCtlX = 80;                   // 輸入欄位的 x (標籤欄寬 60)
        const int aW = ImgColR - iCtlX;         // 圖片模式下不透明度 / 縮放 / 層級的寬：右緣和 Y 輸入框對齊
        const int noteW = 130 + 14 - iCtlX;     // 便利貼的文字大小 / 不透明度 / 層級：右緣和顏色色塊對齊
        const DWORD LBL = SS_LEFT | SS_CENTERIMAGE;   // 標籤與同一列的輸入欄位同高，文字垂直置中
        const int imgBottom = ImgRow(11) + BtnH + BotPad;   // 圖片模式的群組框下緣 (便利貼模式在 ImgPageApplySource 調整)
        const int swX = InR - 14;               // 顏色色塊靠右對齊
        const int edX = swX - 4 - 46;           // 顏色輸入框
        const int hashX = edX - 2 - 8;          // 「#」
        const int brX = InR - 50;               // 「瀏覽」按鈕
        img(CHK, PageX, PageTop, PageW, ChkH, SD_I_MASTER, BTN, T(S_IMG_MASTER));
        img(BS_GROUPBOX, PageX, ImgG, PageW, imgBottom - ImgG, SD_IMG_GROUP, BTN, T(S_IMG_GROUPBOX));
        // 每一列的高度相同 (列距 Row)，文字標籤與輸入欄位同高並垂直置中；輸入欄位的左邊對齊 x = iCtlX。相同類別的項目放在一起：
        //   位置與大小 → (圖片) 縮放 / 翻轉 / 旋轉 / GIF，(便利貼) 文字 / 背景 / 邊框 → 層級與顯示條件 → 重設放在最下面；說明文字在群組框下方。
        //   圖片與文字便利貼共用列位置 (ImgRow(k) 是第 k 列的 y)；層級 / 僅前景顯示 / 重設按鈕的位置依來源調整 (見 ImgPageApplySource)。
        img(LBL, InX, ImgRow(0), 60, ChkH, NOID, STC, T(S_IMG_SEL));
        img(COMBO, iCtlX, ImgRow(0), 150, 120, SD_I_SEL, CMB, L"");
        img(BS_PUSHBUTTON | WS_TABSTOP, InR - 38 * 2 - Gap, ImgRow(0), 38, BtnH, SD_I_ADD, BTN, T(S_GRP_ADD));
        img(BS_PUSHBUTTON | WS_TABSTOP, InR - 38, ImgRow(0), 38, BtnH, SD_I_DEL, BTN, T(S_GRP_DEL));
        img(CHK, InX, ImgRow(1), ImgColB - InX - Gap, ChkH, SD_I_ENABLE, BTN, T(S_IMG_ENABLE));
        img(CHK, ImgColB, ImgRow(1), InR - ImgColB, ChkH, SD_I_LOCK, BTN, T(S_IMG_LOCK));
        img(CHK, InX, ImgRow(1) + Row, InW, ChkH, SD_I_FGONLY, BTN, T(S_MON_FGONLY_DLG));
        img(LBL, InX, ImgRow(2), 60, ChkH, NOID, STC, T(S_IMG_NAME));
        img(HEXEDIT_PLAIN, iCtlX, ImgRow(2), InR - iCtlX, ChkH, SD_I_NAME, EDT, L"");
        img(LBL, InX, ImgRow(3), 60, ChkH, NOID, STC, T(S_IMG_SRC));
        img(COMBO, iCtlX, ImgRow(3), 150, 80, SD_I_SRC, CMB, L"");
        img(LBL, hashX, ImgRow(3), 8, ChkH, SD_I_LHASH, STC, L"#");
        img(HEXEDIT_PLAIN, edX, ImgRow(3), 46, ChkH, SD_I_COLOR, EDT, L"");
        img(WS_BORDER | SS_LEFT | SS_NOTIFY, swX, ImgRow(3), 14, ChkH, SD_I_COLORSW, STC, L"");
        img(LBL, InX, ImgRow(4), 60, ChkH, SD_I_LPATH, STC, T(S_IMG_PATH));
        img(HEXEDIT_PLAIN, iCtlX, ImgRow(4), brX - Gap - iCtlX, ChkH, SD_I_PATH, EDT, L"");
        img(BS_PUSHBUTTON | WS_TABSTOP, brX, ImgRow(4), 50, BtnH, SD_I_BROWSE, BTN, T(S_IMG_BROWSE));
        img(LBL, InX, ImgRow(5), 10, ChkH, NOID, STC, L"X");
        img(HEXEDIT_PLAIN, 28, ImgRow(5), 40, ChkH, SD_I_X, EDT, L"");
        img(LBL, 78, ImgRow(5), 10, ChkH, NOID, STC, L"Y");
        img(HEXEDIT_PLAIN, 90, ImgRow(5), 40, ChkH, SD_I_Y, EDT, L"");
        img(LBL, 142, ImgRow(5), 22, ChkH, NOID, STC, T(S_IMG_W));
        img(NUMEDIT, 166, ImgRow(5), 40, ChkH, SD_I_W, EDT, L"");
        img(LBL, 216, ImgRow(5), 22, ChkH, NOID, STC, T(S_IMG_H));
        img(NUMEDIT, 240, ImgRow(5), 40, ChkH, SD_I_H, EDT, L"");
        img(LBL, InX, ImgRow(6), 62, ChkH, SD_I_LOPACITY, STC, T(S_IMG_OPACITY));
        img(NUMEDIT, iCtlX, ImgRow(6), aW, ChkH, SD_I_OPACITY, EDT, L"");
        img(LBL, ImgColB, ImgRow(6), 36, ChkH, SD_I_LOPHINT, STC, L"(5 ~ 100)");
        img(LBL, InX, ImgRow(7), 62, ChkH, SD_I_LSCALE, STC, T(S_IMG_SCALE));
        img(NUMEDIT, iCtlX, ImgRow(7), aW, ChkH, SD_I_SCALE, EDT, L"");
        img(CHK, ImgColB, ImgRow(7), InR - ImgColB, ChkH, SD_I_KEEPRATIO, BTN, T(S_IMG_KEEPRATIO));
        img(CHK, InX, ImgRow(8), 94, ChkH, SD_I_FLIP, BTN, T(S_IMG_FLIP));
        img(LBL, ImgColB, ImgRow(8), 48, ChkH, SD_I_LROT, STC, T(S_IMG_ROT));
        img(COMBO, ImgColB + 54, ImgRow(8), 56, 80, SD_I_ROT, CMB, L"");
        img(LBL, InX, ImgRow(6), 52, ChkH, SD_I_NL3, STC, T(S_NOTE_FONT));
        img(COMBO, iCtlX, ImgRow(6), 150, 120, SD_I_NFONT, CMB, L"");     // 和「圖片來源」同寬
        img(LBL, InX, ImgRow(7), 52, ChkH, SD_I_NL4, STC, T(S_NOTE_FSIZE));
        img(COMBO, iCtlX, ImgRow(7), noteW, 120, SD_I_NSIZE, CMB, L"");
        img(CHK, InX, ImgRow(9), 94, ChkH, SD_I_GIFPAUSE, BTN, T(S_IMG_GIFPAUSE));
        img(LBL, ImgColB, ImgRow(9), 52, ChkH, SD_I_LGIF, STC, T(S_IMG_GIFSPEED));
        img(COMBO, ImgColB + 54, ImgRow(9), 56, 100, SD_I_GIFSPEED, CMB, L"");
        img(LBL, InX, ImgRow(8), 52, ChkH, SD_I_NL2, STC, T(S_NOTE_FG));
        img(HEXEDIT_PLAIN, iCtlX, ImgRow(8), 46, ChkH, SD_I_NFG, EDT, L"");
        img(WS_BORDER | SS_LEFT | SS_NOTIFY, 130, ImgRow(8), 14, ChkH, SD_I_NFGSW, STC, L"");
        img(CHK, ImgNoteB, ImgRow(8), InR - ImgNoteB, ChkH, SD_I_NWRAP, BTN, T(S_NOTE_WRAP));
        img(LBL, InX, ImgRow(10), 52, ChkH, SD_I_LZ, STC, T(S_IMG_Z));
        img(COMBO, iCtlX, ImgRow(10), aW, 120, SD_I_Z, CMB, L"");
        img(LBL, ImgColB, ImgRow(10), InR - ImgColB, ChkH, SD_I_LZH, STC, T(S_IMG_ZHINT));
        img(LBL, InX, ImgRow(9), 52, ChkH, SD_I_NL1, STC, T(S_NOTE_BG));
        img(HEXEDIT_PLAIN, iCtlX, ImgRow(9), 46, ChkH, SD_I_NBG, EDT, L"");
        img(WS_BORDER | SS_LEFT | SS_NOTIFY, 130, ImgRow(9), 14, ChkH, SD_I_NBGSW, STC, L"");
        img(BS_PUSHBUTTON | WS_TABSTOP, ImgNoteB, ImgRow(9), 60, BtnH, SD_I_NRAND, BTN, T(S_NOTE_RANDOM));
        img(LBL, InX, ImgRow(10), 52, ChkH, SD_I_NL5, STC, T(S_NOTE_BORDER));
        img(COMBO, iCtlX, ImgRow(10), noteW, 120, SD_I_NBORDER, CMB, L"");
        img(LBL, ImgNoteB, ImgRow(10), 26, ChkH, SD_I_NL6, STC, T(S_NOTE_BWIDTH));
        img(COMBO, ImgNoteB + 28, ImgRow(10), 44, 120, SD_I_NBWIDTH, CMB, L"");
        img(BS_PUSHBUTTON | WS_TABSTOP, InX, ImgRow(11), 130, BtnH, SD_I_RESETSIZE, BTN, T(S_IMG_RESETSIZE));
        img(LBL, InX, ImgRow(11), 52, ChkH, SD_I_NL7, STC, T(S_NOTE_BCOLOR));
        img(HEXEDIT_PLAIN, iCtlX, ImgRow(11), 46, ChkH, SD_I_NBCOLOR, EDT, L"");
        img(WS_BORDER | SS_LEFT | SS_NOTIFY, 130, ImgRow(11), 14, ChkH, SD_I_NBCSW, STC, L"");
        img(LBL, ImgNoteB, ImgRow(11), InR - ImgNoteB, ChkH, SD_I_NL8, STC, T(S_NOTE_BAUTO));
        noteBox(SP_IMG, PageX, imgBottom + Gap, PageW, PageBottom, SD_I_LNOTE, T(S_IMG_NOTE));
        g_noteFits.back().follow = SD_IMG_GROUP;
    }

    // ---- 倒數/計時器 ----
    auto tmr = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_TMR, st, x, y, cx, cy, id, cls, text); };
    auto tb = [&](int tab, DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(1000 + tab, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int tCtlX = 80;                   // 輸入欄位的 x (標籤欄寬 60)
        const int tSel = PageTop + Row;         // 組別選單那一列
        auto TR = [&](int k) { return TmrBody + k * Row; };   // 分頁內容的第 k 列
        // 基本分頁的下半段 (依模式顯示倒數或鬧鐘)：分隔線 -> 第 1 列
        const int tSep = TR(8) + NoteDY + Note2 + Gap;
        const int tD0 = tSep + 2 + Gap * 2;
        const int tFrameB = tD0 + 4 * Row + ChkH + TmrPad;    // 分頁框下緣 (最高的分頁：倒數模式)
        const int tFrameH = tFrameB - TmrFrameY;
        const int tNote = tFrameB + Gap;                       // 說明框 (實際位置依分頁框的高度自動調整)
        tmr(CHK, PageX, PageTop, PageW, ChkH, SD_T_MASTER, BTN, T(S_TMR_MASTER));
        tmr(SS_LEFT, PageX, tSel + LblDY, 60, LblH, NOID, STC, T(S_TMR_SEL));
        tmr(COMBO, 70, tSel, 170, 120, SD_T_SEL, CMB, L"");
        tmr(BS_PUSHBUTTON | WS_TABSTOP, PageX + PageW - 38 * 2 - Gap, tSel, 38, BtnH, SD_T_ADD, BTN, T(S_GRP_ADD));
        tmr(BS_PUSHBUTTON | WS_TABSTOP, PageX + PageW - 38, tSel, 38, BtnH, SD_T_DEL, BTN, T(S_GRP_DEL));
        {   // 標籤列 (自己畫的經典樣式)：連同頁面的外框一起，中間用區域挖空，內容的控制項疊在上面
            TmrRegisterTabBar();
            TmplItemCls(t, WS_CHILD | WS_VISIBLE, (short)(PageX + OX), (short)TmrFrameY, (short)PageW, (short)tFrameH, SD_T_TAB, L"ClientManagerTabBar", L"");
            ++n;
            c->pageOf.push_back(std::make_pair((WORD)SD_T_TAB, (int)SP_TMR));
        }
        // 一組音效設定 (結束音效 / 預先提醒音效)：y0 = 第一列的位置；回傳下一個可用的 y
        auto sndset = [&](int tab, int set, int y0, bool withLoop) -> int {
            const int brX = InR - 76;           // 「瀏覽」按鈕
            tb(tab, CHK, InX, y0, InW, ChkH, (WORD)TSND(set, 0), BTN, T(S_TMR_SND_FILE));
            tb(tab, COMBO, InX + 10, y0 + Row, InR - (InX + 10), 80, (WORD)TSND(set, 11), CMB, L"");
            y0 += Row;   // 來源選單多一列，下面照舊
            tb(tab, HEXEDIT_PLAIN, InX + 10, y0 + Row, brX - Gap - (InX + 10), ChkH, (WORD)TSND(set, 1), EDT, L"");
            tb(tab, BS_PUSHBUTTON | WS_TABSTOP, brX, y0 + Row, 76, BtnH, (WORD)TSND(set, 2), BTN, T(S_IMG_BROWSE));
            tb(tab, CHK, InX, y0 + 2 * Row, InW, ChkH, (WORD)TSND(set, 3), BTN, T(S_TMR_SND_TTS));
            tb(tab, SS_LEFT, InX + 10, y0 + 3 * Row + LblDY, 64, LblH, NOID, STC, T(S_TMR_TTS_TEXT));
            tb(tab, HEXEDIT_PLAIN, 92, y0 + 3 * Row, InR - 92, ChkH, (WORD)TSND(set, 4), EDT, L"");
            tb(tab, SS_LEFT, InX + 10, y0 + 4 * Row + LblDY, 64, LblH, NOID, STC, T(S_TMR_VOICE));
            tb(tab, COMBO, 92, y0 + 4 * Row, InR - 92, 150, (WORD)TSND(set, 5), CMB, L"");
            tb(tab, SS_LEFT, InX + 10, y0 + 5 * Row + LblDY, 64, LblH, NOID, STC, T(S_TMR_RATE));
            tb(tab, COMBO, 92, y0 + 5 * Row, 140, 120, (WORD)TSND(set, 6), CMB, L"");
            tb(tab, SS_LEFT, InX, y0 + 6 * Row + LblDY, 74, LblH, NOID, STC, T(S_TMR_VOL));
            tb(tab, COMBO, 92, y0 + 6 * Row, 100, 120, (WORD)TSND(set, 7), CMB, L"");
            int y = y0 + 7 * Row;
            if (withLoop) {
                tb(tab, CHK, InX, y, InW, ChkH, (WORD)TSND(set, 8), BTN, T(S_TMR_LOOP));
                y += Row;
            }
            tb(tab, BS_PUSHBUTTON | WS_TABSTOP, InX, y, 90, BtnH, (WORD)TSND(set, 9), BTN, T(S_TMR_SND_TEST));
            return y + BtnH + Gap;
        };
        // 基本 (tb(100, ...) = 只在倒數模式顯示，tb(200, ...) = 只在鬧鐘模式顯示)。每一列的間距都是 Row
        tb(0, CHK, InX, TR(0), tCtlX - InX - Gap, ChkH, SD_T_ENABLE, BTN, T(S_TMR_ENABLE));
        tb(0, CHK, tCtlX, TR(0), InR - tCtlX, ChkH, SD_T_LOCK, BTN, T(S_TMR_LOCK));
        tb(0, CHK, InX, TR(1), tCtlX - InX - Gap, ChkH, SD_T_FGONLY, BTN, T(S_MON_FGONLY_DLG));
        tb(0, CHK, tCtlX, TR(1), InR - tCtlX, ChkH, SD_T_GEAR, BTN, T(S_TMR_GEAR));
        tb(0, SS_LEFT, InX, TR(2) + LblDY, 60, LblH, NOID, STC, T(S_TMR_NAME));
        tb(0, HEXEDIT_PLAIN, tCtlX, TR(2), InR - tCtlX, ChkH, SD_T_NAME, EDT, L"");
        tb(0, SS_LEFT, InX, TR(3) + LblDY, 60, LblH, NOID, STC, T(S_TMR_MODE));
        tb(0, COMBO, tCtlX, TR(3), InR - tCtlX, 60, SD_T_MODE, CMB, L"");
        tb(0, SS_LEFT, InX, TR(4) + LblDY, 60, LblH, NOID, STC, T(S_TMR_M_FACE));
        tb(0, COMBO, tCtlX, TR(4), InR - tCtlX, 150, SD_T_MFACE, CMB, L"");
        tb(0, SS_LEFT, InX, TR(5) + LblDY, 60, LblH, NOID, STC, T(S_TMR_FONT));
        tb(0, COMBO, tCtlX, TR(5), 100, 100, SD_T_FONT, CMB, L"");
        tb(0, SS_LEFT, InX, TR(6) + LblDY, 62, LblH, NOID, STC, T(S_TMR_BGOP));
        tb(0, COMBO, tCtlX, TR(6), 100, 120, SD_T_BGOP, CMB, L"");
        pg(1700, CHK, InX, TR(7), InW, ChkH, SD_T_MINI, BTN, T(S_TMR_MINI));
        pg(1700, SS_LEFT, InX + 10, TR(8) + NoteDY, InW - 10, Note2, NOID, STC, T(S_TMR_MININOTE));
        {   // 時鐘 (1400 + 標籤頁 = 時鐘、1500 + = 只在數字時鐘、1600 + = 只在指針時鐘)
            const int cR = InX + (InW + Gap) / 2;   // 同一列第二欄
            pg(1400, SS_ETCHEDHORZ, InX, TR(7) + 1, InW, 2, NOID, STC, L"");
            const int c0 = TR(7) + 2 + Gap * 2;
            pg(1400, SS_LEFT, InX, c0 + LblDY, 60, LblH, NOID, STC, T(S_CLK_TIME));
            pg(1400, COMBO, tCtlX, c0, InR - tCtlX, 60, SD_T_CLKTIME, CMB, L"");
            pg(1400, SS_LEFT, InX, c0 + Row + LblDY, 60, LblH, NOID, STC, T(S_CLK_STYLE));
            pg(1400, COMBO, tCtlX, c0 + Row, InR - tCtlX, 60, SD_T_CLKSTYLE, CMB, L"");
            {   // 時間 / 日期 / 星期格式、日期與星期的位置
                static const int lab[4] = { S_CLK_TFMT, S_CLK_DFMT, S_CLK_WFMT, S_CLK_DPOS };
                static const int ids[4] = { SD_T_CLKTFMT, SD_T_CLKDFMT, SD_T_CLKWFMT, SD_T_CLKDATEPOS };
                static const int lids[4] = { 0, SD_T_CLKDFMTL, SD_T_CLKWFMTL, SD_T_CLKDPOSL };
                for (int k = 0; k < 4; ++k) {
                    pg(1400, SS_LEFT, InX, c0 + (2 + k) * Row + LblDY, tCtlX - InX - 1, LblH, k ? (WORD)lids[k] : NOID, STC, T(lab[k]));
                    pg(1400, COMBO, tCtlX, c0 + (2 + k) * Row, InR - tCtlX, 150, (WORD)ids[k], CMB, L"");
                }
            }
            pg(1400, SS_LEFT, InX, c0 + 6 * Row + LblDY, 60, LblH, NOID, STC, T(S_CLK_DEC));   // 秒數小數與校正秒數同一行
            pg(1400, COMBO, tCtlX, c0 + 6 * Row, 62, 60, SD_T_CLKDEC, CMB, L"");
            pg(1400, SS_LEFT, InX, c0 + 7 * Row + LblDY, 62, LblH, NOID, STC, T(S_CLK_ADJ));
            pg(1400, HEXEDIT_PLAIN, tCtlX, c0 + 7 * Row, 62, ChkH, SD_T_CLKADJ, EDT, L"");
            pg(1400, SS_LEFT, tCtlX + 66, c0 + 7 * Row + LblDY, InR - tCtlX - 66, LblH, NOID, STC, T(S_CLK_ADJ_HINT));
            // 時鐘外觀分頁：左欄樣式 / 數值 / 開關，右欄顏色
            {
                const int lx = InX + 52, lw = 86;                  // 左欄控制項
                const int colW = 122;                              // 右欄寬 (標籤起點 ~ 色塊右緣)
                const int rl = lx + lw + (PageX + PageW - (lx + lw) - colW) / 2;   // 置中：和左欄、分頁右邊界的距離相等
                const int hx = rl + 62, swx = rl + 108;            // 右欄色碼框、色塊
                auto lab = [&](int row, int sid) { pg(1601, SS_LEFT, InX, TR(row) + LblDY, 50, LblH, NOID, STC, T(sid)); };
                auto cmb = [&](int row, int id) { pg(1601, COMBO, lx, TR(row), lw, 110, (WORD)id, CMB, L""); };
                auto color = [&](int row, int sid, int edit, int sw) {
                    pg(1601, SS_LEFT, rl, TR(row) + LblDY, hx - rl - 2, LblH, NOID, STC, T(sid));
                    pg(1601, HEXEDIT_PLAIN, hx, TR(row), 42, ChkH, (WORD)edit, EDT, L"");
                    pg(1601, WS_BORDER | SS_LEFT | SS_NOTIFY, swx, TR(row), 14, ChkH, (WORD)sw, STC, L"");
                };
                auto number = [&](int row, int sid, int edit) {
                    lab(row, sid);
                    pg(1601, HEXEDIT_PLAIN, lx, TR(row), 46, ChkH, (WORD)edit, EDT, L"");
                    pg(1601, SS_LEFT, lx + 50, TR(row) + LblDY, 16, LblH, NOID, STC, L"px");
                };
                lab(0, S_CLK_PRESET);
                pg(1601, COMBO, lx, TR(0), InR - lx, 110, SD_T_CLKPRESET, CMB, L"");
                lab(1, S_CLK_COLORS);
                pg(1601, COMBO, lx, TR(1), InR - lx, 110, SD_T_CLKCOLORS, CMB, L"");
                number(2, S_CLK_SIZE, SD_T_CLKSIZE);
                lab(3, S_CLK_FRAME);
                cmb(3, SD_T_CLKFRAME);
                color(3, S_CLK_FRAMEC, SD_T_CLKFRAMEC, SD_T_CLKFRAMECSW);
                number(4, S_CLK_FRAMEW, SD_T_CLKFRAMEW);
                lab(5, S_CLK_BGTYPE);
                cmb(5, SD_T_CLKBG);
                color(5, S_CLK_BGC, SD_T_CLKBGC, SD_T_CLKBGCSW);
                lab(6, S_CLK_IMG);
                pg(1601, HEXEDIT_PLAIN, lx, TR(6), hx - 4 - lx, ChkH, SD_T_CLKIMG, EDT, L"");
                pg(1601, BS_PUSHBUTTON | WS_TABSTOP, hx, TR(6), 60, BtnH, SD_T_CLKIMGBR, BTN, T(S_IMG_BROWSE));
                lab(7, S_CLK_TICKS);
                cmb(7, SD_T_CLKTICKS);
                color(7, S_CLK_TICKC, SD_T_CLKTICKC, SD_T_CLKTICKCSW);
                lab(8, S_CLK_NUMS);
                cmb(8, SD_T_CLKNUMS);
                color(8, S_CLK_NUMC, SD_T_CLKNUMC, SD_T_CLKNUMCSW);
                lab(9, S_CLK_HANDS);
                cmb(9, SD_T_CLKHANDS);
                color(9, S_CLK_HANDC, SD_T_CLKHANDC, SD_T_CLKHANDCSW);
                pg(1601, CHK, InX, TR(10), 68, ChkH, SD_T_CLKSHOWSEC, BTN, T(S_CLK_SHOWSEC));
                pg(1601, CHK, InX + 72, TR(10), rl - (InX + 72) - 2, ChkH, SD_T_CLKSMOOTH, BTN, T(S_CLK_SMOOTH));
                color(10, S_CLK_SEC, SD_T_CLKSEC, SD_T_CLKSECSW);
                pg(1601, CHK, InX, TR(11), 120, ChkH, SD_T_CLKHUB, BTN, T(S_CLK_HUB));
                color(11, S_CLK_HUBC, SD_T_CLKHUBC, SD_T_CLKHUBCSW);
            }
        }
        {   // 整點報時 (1800 = 共用、1810 = 敲鐘、1820 = 音效、1830 = 朗讀)
            const int cR = InX + (InW + Gap) / 2;
            const int playW = 40, cmbW = InR - tCtlX - playW - Gap, brX = InR - 56;
            auto label = [&](int page, int row, int sid) { pg(page, SS_LEFT, InX, TR(row) + LblDY, 62, LblH, NOID, STC, T(sid)); };
            auto source = [&](int page, int row, int cmb, int play, int edit, int br) {   // 來源選單 + 試聽，下一列是路徑 + 瀏覽
                pg(page, COMBO, tCtlX, TR(row), cmbW, 80, (WORD)cmb, CMB, L"");
                pg(page, BS_PUSHBUTTON | WS_TABSTOP, InR - playW, TR(row), playW, BtnH, (WORD)play, BTN, T(S_CHM_PLAY));
                pg(page, HEXEDIT_PLAIN, tCtlX, TR(row + 1), brX - Gap - tCtlX, ChkH, (WORD)edit, EDT, L"");
                pg(page, BS_PUSHBUTTON | WS_TABSTOP, brX, TR(row + 1), 56, BtnH, (WORD)br, BTN, T(S_IMG_BROWSE));
            };
            auto range = [&](int page, int row, int from, int to) {
                pg(page, COMBO, tCtlX, TR(row), 50, 150, (WORD)from, CMB, L"");
                pg(page, SS_LEFT, tCtlX + 55, TR(row) + LblDY, 8, LblH, NOID, STC, L"~");
                pg(page, COMBO, tCtlX + 66, TR(row), 50, 150, (WORD)to, CMB, L"");
            };
            pg(1800, CHK, InX, TR(0), (InW - Gap) / 2, ChkH, SD_T_CHON, BTN, T(S_CHM_ON));
            pg(1800, CHK, cR, TR(0), InR - cR, ChkH, SD_T_CHHALF, BTN, T(S_CHM_HALF));
            label(1800, 1, S_CHM_TYPE);
            pg(1800, COMBO, tCtlX, TR(1), InR - tCtlX, 60, SD_T_CHTYPE, CMB, L"");
            label(1800, 2, S_TMR_VOL);
            pg(1800, COMBO, tCtlX, TR(2), 100, 120, SD_T_CHVOL, CMB, L"");
            label(1800, 3, S_CHM_RANGE);
            range(1800, 3, SD_T_CHFROM, SD_T_CHTO);
            label(1810, 4, S_CHM_BELL);
            source(1810, 4, SD_T_CHBELL, SD_T_CHBELLPLAY, SD_T_CHBELLPATH, SD_T_CHBELLBR);
            label(1810, 6, S_CHM_GAP);
            pg(1810, COMBO, tCtlX, TR(6), 100, 120, SD_T_CHGAP, CMB, L"");
            label(1820, 4, S_CHM_DEFSND);
            source(1820, 4, SD_T_CHDEF, SD_T_CHDEFPLAY, SD_T_CHDEFPATH, SD_T_CHDEFBR);
            pg(1820, SS_LEFT, InX, TR(6) + LblDY, InW, LblH, NOID, STC, T(S_CHM_RULES));
            pg(1820, LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_BORDER | WS_VSCROLL | WS_TABSTOP, InX, TR(7), InW, 4 * Row - Space, SD_T_CHLIST, LST, L"");
            {
                const int bw = (InW - 3 * Gap) / 4;
                static const int ids[4] = { SD_T_CHADD, SD_T_CHDEL, SD_T_CHUP, SD_T_CHDOWN };
                static const int txt[4] = { S_GRP_ADD, S_GRP_DEL, S_CHM_UP, S_CHM_DOWN };
                for (int k = 0; k < 4; ++k) pg(1820, BS_PUSHBUTTON | WS_TABSTOP, InX + k * (bw + Gap), TR(11), bw, BtnH, (WORD)ids[k], BTN, T(txt[k]));
            }
            label(1820, 12, S_CHM_RULETIME);
            range(1820, 12, SD_T_CHRFROM, SD_T_CHRTO);
            label(1820, 13, S_CHM_RULESND);
            source(1820, 13, SD_T_CHRSND, SD_T_CHRPLAY, SD_T_CHRPATH, SD_T_CHRBR);
            label(1830, 4, S_CHM_TEXT);
            pg(1830, HEXEDIT_PLAIN, tCtlX, TR(4), brX - Gap - tCtlX, ChkH, SD_T_CHTEXT, EDT, L"");
            pg(1830, BS_PUSHBUTTON | WS_TABSTOP, brX, TR(4), 56, BtnH, SD_T_CHTEXTDEF, BTN, T(S_CHM_DEF_BTN));
            label(1830, 5, S_CHM_HALFTEXT);
            pg(1830, HEXEDIT_PLAIN, tCtlX, TR(5), brX - Gap - tCtlX, ChkH, SD_T_CHHALFTEXT, EDT, L"");
            pg(1830, BS_PUSHBUTTON | WS_TABSTOP, brX, TR(5), 56, BtnH, SD_T_CHHALFDEF, BTN, T(S_CHM_DEF_BTN));
            label(1830, 6, S_TMR_VOICE);
            pg(1830, COMBO, tCtlX, TR(6), InR - tCtlX, 150, SD_T_CHVOICE, CMB, L"");
            label(1830, 7, S_TMR_RATE);
            pg(1830, COMBO, tCtlX, TR(7), 140, 120, SD_T_CHRATE, CMB, L"");
            {   // 測試按鈕接在各報時方式最後一列的下面 (敲鐘、音效、朗讀)
                const auto tests = [&](int page, int row, int hour, int half) {
                    pg(page, BS_PUSHBUTTON | WS_TABSTOP, InX, TR(row), 92, BtnH, (WORD)hour, BTN, T(S_CHM_TEST));
                    pg(page, BS_PUSHBUTTON | WS_TABSTOP, InX + 96, TR(row), 92, BtnH, (WORD)half, BTN, T(S_CHM_TESTHALF));
                };
                tests(1810, 7, SD_T_CHTEST, SD_T_CHTESTHALF);
                tests(1820, 15, SD_T_CHTEST_S, SD_T_CHTESTHALF_S);
                tests(1830, 8, SD_T_CHTEST_T, SD_T_CHTESTHALF_T);
            }
        }
        tb(100, SS_ETCHEDHORZ, InX, tSep, InW, 2, NOID, STC, L"");
        tb(100, SS_LEFT, InX, tD0 + LblDY, 60, LblH, NOID, STC, T(S_TMR_DUR));
        tb(100, NUMEDIT, tCtlX, tD0, 30, ChkH, SD_T_H, EDT, L"");
        tb(100, SS_LEFT, 113, tD0 + LblDY, 16, LblH, NOID, STC, T(S_TMR_H));
        tb(100, NUMEDIT, 132, tD0, 30, ChkH, SD_T_M, EDT, L"");
        tb(100, SS_LEFT, 165, tD0 + LblDY, 16, LblH, NOID, STC, T(S_TMR_MIN));
        tb(100, NUMEDIT, 184, tD0, 30, ChkH, SD_T_S, EDT, L"");
        tb(100, SS_LEFT, 217, tD0 + LblDY, 16, LblH, NOID, STC, T(S_TMR_SEC));
        tb(100, SS_LEFT, InX, tD0 + Row + LblDY, 60, LblH, NOID, STC, T(S_TMR_PRESET));
        for (int k = 0; k < 5; ++k) tb(100, BS_PUSHBUTTON | WS_TABSTOP, tCtlX + k * 48, tD0 + Row, 42, BtnH, (WORD)(SD_T_PRE0 + k), BTN, L"");
        tb(100, SS_LEFT, InX, tD0 + 2 * Row + LblDY, 60, LblH, NOID, STC, T(S_TMR_RUNMODE));
        tb(100, COMBO, tCtlX, tD0 + 2 * Row, InR - tCtlX, 60, SD_T_RUNMODE, CMB, L"");
        tb(100, SS_LEFT, InX, tD0 + 3 * Row + LblDY, 138, LblH, NOID, STC, T(S_TMR_REPEAT));
        tb(100, NUMEDIT, 158, tD0 + 3 * Row, 40, ChkH, SD_T_REPEAT, EDT, L"");
        tb(100, CHK, InX, tD0 + 4 * Row, InW, ChkH, SD_T_NOTIFYEACH, BTN, T(S_TMR_NOTIFYEACH));
        tb(200, SS_ETCHEDHORZ, InX, tSep, InW, 2, NOID, STC, L"");
        tb(200, SS_LEFT, InX, tD0 + LblDY, 60, LblH, NOID, STC, T(S_CLK_TIME));
        tb(200, COMBO, tCtlX, tD0, InR - tCtlX, 60, SD_T_ALBASE, CMB, L"");
        tb(200, SS_LEFT, InX, tD0 + Row + LblDY, 60, LblH, NOID, STC, T(S_TMR_ALARM_TIME));
        tb(200, COMBO, tCtlX, tD0 + Row, 36, 120, SD_T_AH, CMB, L"");
        tb(200, SS_LEFT, 119, tD0 + Row + LblDY, 6, LblH, NOID, STC, L":");
        tb(200, COMBO, 128, tD0 + Row, 36, 120, SD_T_AM, CMB, L"");
        tb(200, SS_LEFT, 167, tD0 + Row + LblDY, 6, LblH, NOID, STC, L":");
        tb(200, COMBO, 176, tD0 + Row, 36, 120, SD_T_AS, CMB, L"");
        tb(200, SS_LEFT, 218, tD0 + Row + LblDY, InR - 218, LblH, NOID, STC, T(S_TMR_ALARM_24H));
        tb(200, SS_LEFT, InX, tD0 + 2 * Row + LblDY, 60, LblH, NOID, STC, T(S_TMR_ALARM_REP));
        tb(200, COMBO, tCtlX, tD0 + 2 * Row, InR - tCtlX, 60, SD_T_AREP, CMB, L"");
        for (int k = 0; k < 7; ++k) tb(200, CHK, InX + k * 43, tD0 + 3 * Row, 40, ChkH, (WORD)(SD_T_AD0 + k), BTN, L"");
        tb(200, SS_LEFT, InX, tD0 + 4 * Row + LblDY, 62, LblH, NOID, STC, T(S_CLK_ADJ));
        tb(200, HEXEDIT_PLAIN, tCtlX, tD0 + 4 * Row, 62, ChkH, SD_T_ALADJ, EDT, L"");
        tb(200, SS_LEFT, tCtlX + 66, tD0 + 4 * Row + LblDY, InR - tCtlX - 66, LblH, NOID, STC, T(S_CLK_ADJ_HINT));
        // 預先提醒
        tb(1, SS_LEFT, InX, TR(0) + LblDY, 210, LblH, (WORD)SD_T_PRELBL, STC, T(S_TMR_PRESEC));
        tb(1, NUMEDIT, 230, TR(0), 36, ChkH, SD_T_PRESEC, EDT, L"");
        tb(1, SS_LEFT, InX, TR(1) + LblDY, 210, LblH, NOID, STC, T(S_TMR_PREFLASH));
        tb(1, NUMEDIT, 230, TR(1), 36, ChkH, SD_T_PREFLASH, EDT, L"");
        tb(1, SS_LEFT, InX, TR(2) + LblDY, 60, LblH, NOID, STC, T(S_TMR_PRE_MSG));
        tb(1, HEXEDIT_PLAIN, 92, TR(2), InR - 92, ChkH, SD_T_PMSG, EDT, L"");
        tb(1, BS_PUSHBUTTON | WS_TABSTOP, InX, TR(3), 100, BtnH, SD_T_PMTEST, BTN, T(S_TMR_TEST_MSG));
        noteBox(1900, PageX, tNote, PageW, PageBottom, NOID, std::wstring(T(S_TMR_SIZE_NOTE)) + L"\n" + T(S_CLK_NOTE) + L"\n" + T(S_NOTE_IMMEDIATE));   // 倒數、碼表
        noteBox(1910, PageX, tNote, PageW, PageBottom, NOID,   // 鬧鐘、時鐘 (有校正秒數)
                std::wstring(T(S_TMR_SIZE_NOTE)) + L"\n" + T(S_CLK_NOTE) + L"\n" + T(S_ERINN_NOTE) + L"\n" + T(S_NOTE_IMMEDIATE));
        noteBox(1601, PageX, tNote, PageW, PageBottom, NOID, std::wstring(T(S_TMR_SIZE_NOTE)) + L"\n" + T(S_CLK_NOTE) + L"\n" + T(S_NOTE_IMMEDIATE));
        noteBox(1800, PageX, tNote, PageW, PageBottom, NOID, std::wstring(T(S_CHM_NOTE)) + L"\n" + T(S_CHM_VARS) + L"\n" + T(S_TTS_VARS) + L"\n" + T(S_NOTE_IMMEDIATE));
        sndset(1, 1, TR(4), false);
        noteBox(1001, PageX, tNote, PageW, PageBottom, NOID, std::wstring(T(S_TMR_PRE_NOTE)) + L"\n" + T(S_CHM_VARS) + L"\n" + T(S_TTS_VARS) + L"\n" + T(S_VARS_ERINN) + L"\n" + T(S_TMR_SND_NOTE) + L"\n" + T(S_NOTE_IMMEDIATE));
        // 結束通知 (字型在基本分頁)
        tb(2, SS_LEFT, InX, TR(0) + LblDY, 60, LblH, NOID, STC, T(S_TMR_MSG_TEXT));
        tb(2, HEXEDIT_PLAIN, tCtlX, TR(0), InR - tCtlX, ChkH, SD_T_MSG, EDT, L"");
        tb(2, SS_LEFT, InX, TR(1) + LblDY, 60, LblH, NOID, STC, T(S_TMR_MSG_POS));
        tb(2, COMBO, tCtlX, TR(1), 150, 60, SD_T_MPOS, CMB, L"");
        tb(2, BS_PUSHBUTTON | WS_TABSTOP, InR - 78, TR(1), 78, BtnH, SD_T_MRESET, BTN, T(S_TMR_POS_RESET));
        tb(2, SS_LEFT, InX, TR(2) + LblDY, 60, LblH, NOID, STC, T(S_TMR_M_SIZE));
        tb(2, COMBO, tCtlX, TR(2), 130 + 14 - tCtlX, 120, SD_T_MSIZE, CMB, L"");
        tb(2, SS_LEFT, InX, TR(3) + LblDY, 60, LblH, NOID, STC, T(S_TMR_M_TEXTC));
        tb(2, HEXEDIT_PLAIN, tCtlX, TR(3), 46, ChkH, SD_T_MTEXT, EDT, L"");
        tb(2, WS_BORDER | SS_LEFT | SS_NOTIFY, 130, TR(3), 14, ChkH, SD_T_MTEXTSW, STC, L"");
        tb(2, SS_LEFT, InX, TR(4) + LblDY, 60, LblH, NOID, STC, T(S_TMR_M_OUTLINE));
        tb(2, HEXEDIT_PLAIN, tCtlX, TR(4), 46, ChkH, SD_T_MOLC, EDT, L"");
        tb(2, WS_BORDER | SS_LEFT | SS_NOTIFY, 130, TR(4), 14, ChkH, SD_T_MOLSW, STC, L"");
        tb(2, COMBO, 152, TR(4), 60, 60, SD_T_MOL, CMB, L"");
        tb(2, SS_LEFT, InX, TR(5) + LblDY, 60, LblH, NOID, STC, T(S_TMR_M_BG));
        tb(2, HEXEDIT_PLAIN, tCtlX, TR(5), 46, ChkH, SD_T_MBG, EDT, L"");
        tb(2, WS_BORDER | SS_LEFT | SS_NOTIFY, 130, TR(5), 14, ChkH, SD_T_MBGSW, STC, L"");
        tb(2, SS_LEFT, InX, TR(6) + LblDY, 60, LblH, NOID, STC, T(S_TMR_M_OPACITY));
        tb(2, COMBO, tCtlX, TR(6), 130 + 14 - tCtlX, 120, SD_T_MOPA, CMB, L"");
        tb(2, SS_LEFT, InX, TR(7) + LblDY, 132, Chk2H - LblDY, NOID, STC, T(S_TMR_M_DUR));
        tb(2, NUMEDIT, 152, TR(7), 36, ChkH, SD_T_MDUR, EDT, L"");
        tb(2, BS_PUSHBUTTON | WS_TABSTOP, InX, TR(7) + Chk2H + Space, 100, BtnH, SD_T_MTEST, BTN, T(S_TMR_M_TEST));
        noteBox(1002, PageX, tNote, PageW, PageBottom, NOID, std::wstring(T(S_TMR_M_NOTE)) + L"\n" + T(S_CHM_VARS) + L"\n" + T(S_VARS_ERINN) + L"\n" + T(S_NOTE_IMMEDIATE));
        // 結束音效
        sndset(3, 0, TmrBody, true);
        noteBox(1003, PageX, tNote, PageW, PageBottom, NOID, std::wstring(T(S_CHM_VARS)) + L"\n" + T(S_TTS_VARS) + L"\n" + T(S_VARS_ERINN) + L"\n" + T(S_TMR_SND_NOTE) + L"\n" + T(S_NOTE_IMMEDIATE));
    }

    // ---- 放大鏡 ----
    auto mag = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MAG, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int labW = Ctl2X - InX - 4;       // 標籤的寬
        const int numW = 36;                    // 數字輸入框的寬
        const int swR = 64;                     // 下拉選單的寬：右緣和顏色色塊對齊
        const int hintX = Ctl2X + numW + 6;     // 輸入框右邊的範圍提示
        const int ag1 = PageTop;                // 群組框「放大鏡」
        const int a1 = ag1 + Top;               // 啟用 (共 8 列)
        const int ae1 = a1 + 7 * Row + ChkH + BotPad;
        const int ag2 = ae1 + Gap;              // 群組框「實際數值」(高度依文字行數自動調整)
        const int resT = ag2 + Top;             // 實際數值的文字
        const int resH = 28;                    // 文字高度的初始值 (實際高度在 NoteFitLayout 依內容計算)
        const int ae2 = resT + resH + BotPad;
        const int ag3 = ae2 + Gap;              // 群組框「輔助」
        const int b1 = ag3 + Top;               // 十字線 (共 5 列)
        const int ae3 = b1 + 4 * Row + ChkH + BotPad;
        mag(BS_GROUPBOX, PageX, ag1, PageW, ae1 - ag1, NOID, BTN, T(S_MAG_G_MAIN));
        mag(CHK, InX, a1, InW, ChkH, SD_M_MASTER, BTN, T(S_MAG_MASTER));
        mag(CHK, InX, a1 + Row, InW, ChkH, SD_M_FGONLY, BTN, T(S_MON_FGONLY_DLG));
        mag(SS_LEFT, InX, a1 + 2 * Row + LblDY, labW, LblH, NOID, STC, T(S_MAG_RANGE));
        mag(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, a1 + 2 * Row, numW, ChkH, SD_M_RANGE, EDT, L"");
        mag(SS_LEFT, hintX, a1 + 2 * Row + LblDY, 60, LblH, NOID, STC, L"(10 ~ 200)");
        mag(SS_LEFT, InX, a1 + 3 * Row + LblDY, labW, LblH, NOID, STC, T(S_MAG_ZOOM));
        mag(COMBO, Ctl2X, a1 + 3 * Row, swR, 120, SD_M_ZOOM, CMB, L"");
        mag(SS_LEFT, InX, a1 + 4 * Row + LblDY, labW, LblH, NOID, STC, T(S_MAG_GAP));
        mag(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, a1 + 4 * Row, numW, ChkH, SD_M_GAP, EDT, L"");
        mag(SS_LEFT, hintX, a1 + 4 * Row + LblDY, 60, LblH, NOID, STC, L"(0 ~ 200)");
        mag(CHK, InX, a1 + 5 * Row, InW, ChkH, SD_M_AVOID, BTN, T(S_MAG_AVOID));
        mag(SS_LEFT, InX, a1 + 6 * Row + LblDY, labW, LblH, NOID, STC, T(S_MAG_ALGO));
        mag(COMBO, Ctl2X, a1 + 6 * Row, InR - Ctl2X, 60, SD_M_ALGO, CMB, L"");
        mag(SS_LEFT, InX, a1 + 7 * Row + LblDY, labW, LblH, NOID, STC, T(S_MAG_FPS));
        mag(COMBO, Ctl2X, a1 + 7 * Row, swR, 60, SD_M_FPS, CMB, L"");
        mag(BS_GROUPBOX, PageX, ag2, PageW, ae2 - ag2, SD_RES_MAG, BTN, T(S_MAG_G_RESULT));
        mag(SS_LEFT, InX, resT, InW, resH, SD_M_SIZE, STC, L"");
        mag(BS_GROUPBOX, PageX, ag3, PageW, ae3 - ag3, NOID, BTN, T(S_MAG_G_AID));
        mag(CHK, InX, b1, InW, ChkH, SD_M_CROSS, BTN, T(S_MAG_CROSS));
        mag(SS_LEFT, InX + 10, b1 + Row + LblDY, labW - 10, LblH, NOID, STC, T(S_MAG_CROSS_COLOR));
        mag(HEXEDIT, Ctl2X, b1 + Row, 46, ChkH, SD_M_CROSSCOLOR, EDT, L"");
        mag(WS_BORDER | SS_LEFT | SS_NOTIFY, Ctl2X + swR - 14, b1 + Row, 14, ChkH, SD_M_CROSSSW, STC, L"");
        mag(SS_LEFT, InX + 10, b1 + 2 * Row + LblDY, labW - 10, LblH, NOID, STC, T(S_MAG_CROSS_WIDTH));
        mag(COMBO, Ctl2X, b1 + 2 * Row, swR, 80, SD_M_CROSSW, CMB, L"");
        mag(CHK, InX, b1 + 3 * Row, InW, ChkH, SD_M_INFO, BTN, T(S_MAG_INFO));
        mag(CHK, InX, b1 + 4 * Row, InW, ChkH, SD_M_PICK, BTN, T(S_MAG_PICK));
        noteBox(SP_MAG, PageX, ae3 + Gap, PageW, PageBottom, NOID, T(S_MAG_NOTE), SD_RES_MAG, SD_M_SIZE);
    }

    // ---- 滑鼠鍵 ----
    auto mk = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MK, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int labW = Ctl2X - InX - 4;       // 標籤的寬
        const int numW = 44;                    // 數字輸入框的寬
        const int hintX = Ctl2X + numW + 6;     // 輸入框右邊的範圍提示
        const int kg1 = PageTop;                // 群組框「滑鼠鍵」
        const int ka1 = kg1 + Top;              // 啟用
        const int ka2 = ka1 + Row;              // 按鍵組合
        const int ka3 = ka2 + Row;              // 只在遊戲視窗啟用
        const int ke1 = ka3 + ChkH + BotPad;
        const int kg2 = ke1 + Gap;              // 群組框「長按加速」
        const int kb1 = kg2 + Top;              // 長按判定時間
        const int kb2 = kb1 + Row;              // 起始速度
        const int kb3 = kb2 + Row;              // 加速度
        const int kb4 = kb3 + Row;              // 最高速度
        const int kb5 = kb4 + Row;              // 曲線
        const int ke2 = kb5 + ChkH + BotPad;
        const int kg3 = ke2 + Gap;              // 群組框「修飾鍵」
        const int kc1 = kg3 + Top;              // 啟用修飾鍵
        const int kc2 = kc1 + Row;              // 慢速
        const int kc3 = kc2 + Row;              // 快速
        const int ke3 = kc3 + ChkH + BotPad;
        const int kNote = ke3 + Gap;            // 說明框 (高度依內容自動調整)
        const int kBtn = PageBottom - BtnH;     // 最下面一列的按鈕
        mk(BS_GROUPBOX, PageX, kg1, PageW, ke1 - kg1, NOID, BTN, T(S_MK_G_MAIN));
        mk(CHK, InX, ka1, InW, ChkH, SD_K_MASTER, BTN, T(S_MK_MASTER));
        mk(SS_LEFT, InX, ka2 + LblDY, labW, LblH, NOID, STC, T(S_MK_KEYSET));
        mk(COMBO, Ctl2X, ka2, InR - Ctl2X, 60, SD_K_SET, CMB, L"");
        mk(CHK, InX, ka3, InW, ChkH, SD_K_GAMEONLY, BTN, T(S_MK_GAMEONLY));
        mk(BS_GROUPBOX, PageX, kg2, PageW, ke2 - kg2, NOID, BTN, T(S_MK_G_HOLD));
        mk(SS_LEFT, InX, kb1 + LblDY, labW, LblH, NOID, STC, T(S_MK_HOLD_MS));
        mk(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, kb1, numW, ChkH, SD_K_HOLD, EDT, L"");
        mk(SS_LEFT, hintX, kb1 + LblDY, 100, LblH, NOID, STC, L"(50 ~ 2000)");
        mk(SS_LEFT, InX, kb2 + LblDY, labW, LblH, NOID, STC, T(S_MK_START));
        mk(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, kb2, numW, ChkH, SD_K_START, EDT, L"");
        mk(SS_LEFT, hintX, kb2 + LblDY, 100, LblH, NOID, STC, L"(10 ~ 3000)");
        mk(SS_LEFT, InX, kb3 + LblDY, labW, LblH, NOID, STC, T(S_MK_ACCEL));
        mk(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, kb3, numW, ChkH, SD_K_ACCEL, EDT, L"");
        mk(SS_LEFT, hintX, kb3 + LblDY, 100, LblH, NOID, STC, L"(0 ~ 20000)");
        mk(SS_LEFT, InX, kb4 + LblDY, labW, LblH, NOID, STC, T(S_MK_MAX));
        mk(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, kb4, numW, ChkH, SD_K_MAX, EDT, L"");
        mk(SS_LEFT, hintX, kb4 + LblDY, 100, LblH, NOID, STC, L"(50 ~ 10000)");
        mk(SS_LEFT, InX, kb5 + LblDY, labW, LblH, NOID, STC, T(S_MK_CURVE));
        mk(COMBO, Ctl2X, kb5, 90, 60, SD_K_CURVE, CMB, L"");
        mk(BS_GROUPBOX, PageX, kg3, PageW, ke3 - kg3, NOID, BTN, T(S_MK_G_MOD));
        mk(CHK, InX, kc1, InW, ChkH, SD_K_MODS, BTN, T(S_MK_MOD_ENABLE));
        mk(SS_LEFT, InX + 10, kc2 + LblDY, labW - 10, LblH, NOID, STC, T(S_MK_SLOW));
        mk(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, kc2, numW, ChkH, SD_K_SLOW, EDT, L"");
        mk(SS_LEFT, hintX, kc2 + LblDY, 100, LblH, NOID, STC, L"(5 ~ 100)");
        mk(SS_LEFT, InX + 10, kc3 + LblDY, labW - 10, LblH, NOID, STC, T(S_MK_FAST));
        mk(HEXEDIT_PLAIN | ES_NUMBER, Ctl2X, kc3, numW, ChkH, SD_K_FAST, EDT, L"");
        mk(SS_LEFT, hintX, kc3 + LblDY, 100, LblH, NOID, STC, L"(100 ~ 1000)");
        noteBox(SP_MK, PageX, kNote, PageW, kBtn - Gap, NOID, T(S_MK_NOTE));
        mk(BS_PUSHBUTTON | WS_TABSTOP, PageX + PageW - 120, kBtn, 120, BtnH, SD_K_ADV, BTN, T(S_MK_ADV));   // 輸入方式進階設定：右下角，和進階頁的「返回」按鈕同一列
    }

    // ---- 滑鼠鍵 (輸入方式) ----
    auto mkx = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MKX, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int xCtlX = 130;                  // 「輸入方式」下拉選單的 x (標籤欄寬 110)
        const int xg1 = PageTop;                // 群組框「輸入方式」
        const int xa1 = xg1 + Top;              // 攔截輸入 (兩行)
        const int xa2 = xa1 + Chk2H + Space;    // 模擬輸入
        const int xa3 = xa2 + Row;              // 寬鬆判斷 (兩行)
        const int xa4 = xa3 + Chk2H + Space;    // 移動方式
        const int xe1 = xa4 + ChkH + BotPad;
        const int xg2 = xe1 + Gap;              // 群組框「診斷」
        const int xb1 = xg2 + Top;              // 偵錯訊息
        const int xe2 = xb1 + ChkH + BotPad;
        const int xNote = xe2 + Gap;            // 說明框 (高度依內容自動調整)
        const int xBtn = PageBottom - BtnH;     // 最下面一列的按鈕
        mkx(BS_GROUPBOX, PageX, xg1, PageW, xe1 - xg1, NOID, BTN, T(S_MKX_G_INPUT));
        mkx(CHK | BS_MULTILINE, InX, xa1, InW, Chk2H, SD_X_INTERCEPT, BTN, T(S_MKX_INTERCEPT));
        mkx(CHK | BS_MULTILINE, InX, xa2, InW, ChkH, SD_X_SIM, BTN, T(S_MKX_SIM));
        mkx(CHK | BS_MULTILINE, InX, xa3, InW, Chk2H, SD_X_LOOSE, BTN, T(S_MKX_LOOSE));
        mkx(SS_LEFT, InX, xa4 + LblDY, xCtlX - InX - 4, LblH, NOID, STC, T(S_MKX_MOVE));
        mkx(COMBO, xCtlX, xa4, InR - xCtlX, 60, SD_X_MOVE, CMB, L"");
        mkx(BS_GROUPBOX, PageX, xg2, PageW, xe2 - xg2, NOID, BTN, T(S_MKX_G_DIAG));
        mkx(CHK | BS_MULTILINE, InX, xb1, InW, ChkH, SD_X_DEBUG, BTN, T(S_MKX_DEBUG));
        noteBox(SP_MKX, PageX, xNote, PageW, xBtn - Gap, NOID, T(S_MKX_NOTE));
        mkx(BS_PUSHBUTTON | WS_TABSTOP, PageX, xBtn, 120, BtnH, SD_X_BACK, BTN, T(S_MKX_BACK));   // 回到滑鼠鍵頁
    }


    // ---- 畫面鏡像 ----
    auto mir = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MIR, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int rCtlX = 80;                   // 輸入欄位的 x (標籤欄寬 60)
        const int colW = 74;                    // X / Y / 寬 / 高 四欄的間距 (來源與目標兩個群組框共用)
        const int numW = 48;                    // 這些輸入框的寬 (全部一樣)
        const int rm = PageTop;                 // 啟用畫面鏡像
        const int rg1 = rm + Row;               // 群組框「鏡像組別」
        const int p1 = rg1 + Top;               // 組別選單
        const int p2 = p1 + Row;                // 啟用此組
        const int p3 = p2 + Row;                // 名稱
        const int re1 = p3 + ChkH + BotPad;
        const int rg2 = re1 + Gap;              // 群組框「來源」
        const int q1 = rg2 + Top;               // X / Y / 寬 / 高
        const int q2 = q1 + Row;                // 縮放演算法 + 在畫面上編輯
        const int re2 = q2 + ChkH + BotPad;
        const int rg3 = re2 + Gap;              // 群組框「目標」
        const int d1 = rg3 + Top;               // X / Y
        const int d2 = d1 + Row;                // 縮放
        const int d3 = d2 + Row;                // 縮放演算法
        const int d4 = d3 + Row;                // 不透明度
        const int d5 = d4 + Row;                // 更新頻率
        const int d6 = d5 + Row;                // 只在畫面有變化時更新 (和上面兩項一樣受演算法影響)
        const int d7 = d6 + Row;                // 穿透 / 邊框
        const int re3 = d7 + ChkH + BotPad;
        const int rg5 = re3 + Gap;              // 群組框「實際數值」(高度依文字行數自動調整)
        const int resT = rg5 + Top;
        const int resH = 30;                    // 文字高度的初始值 (實際高度在 NoteFitLayout 依內容計算)
        const int re5 = resT + resH + BotPad;
        mir(CHK, PageX, rm, PageW, ChkH, SD_R_MASTER, BTN, T(S_MIR_MASTER));
        mir(BS_GROUPBOX, PageX, rg1, PageW, re1 - rg1, NOID, BTN, T(S_MIR_G_GROUP));
        mir(SS_LEFT, InX, p1 + LblDY, 60, LblH, NOID, STC, T(S_IMG_SEL));
        mir(COMBO, rCtlX, p1, 150, 120, SD_R_SEL, CMB, L"");
        mir(BS_PUSHBUTTON | WS_TABSTOP, InR - 38 * 2 - Gap, p1, 38, BtnH, SD_R_ADD, BTN, T(S_GRP_ADD));
        mir(BS_PUSHBUTTON | WS_TABSTOP, InR - 38, p1, 38, BtnH, SD_R_DEL, BTN, T(S_GRP_DEL));
        mir(CHK, InX, p2, 130, ChkH, SD_R_ENABLE, BTN, T(S_IMG_ENABLE));
        mir(SS_LEFT, InX, p3 + LblDY, 60, LblH, NOID, STC, T(S_IMG_NAME));
        mir(HEXEDIT_PLAIN, rCtlX, p3, InR - rCtlX, ChkH, SD_R_NAME, EDT, L"");
        mir(BS_GROUPBOX, PageX, rg2, PageW, re2 - rg2, NOID, BTN, T(S_MIR_G_SRC));
        mir(SS_LEFT, InX, q1 + LblDY, 12, LblH, NOID, STC, L"X");
        mir(NUMEDIT, InX + 16, q1, numW, ChkH, SD_R_SX, EDT, L"");
        mir(SS_LEFT, InX + colW, q1 + LblDY, 12, LblH, NOID, STC, L"Y");
        mir(NUMEDIT, InX + colW + 16, q1, numW, ChkH, SD_R_SY, EDT, L"");
        mir(SS_LEFT, InX + colW * 2, q1 + LblDY, 14, LblH, NOID, STC, T(S_MIR_W));
        mir(NUMEDIT, InX + colW * 2 + 16, q1, numW, ChkH, SD_R_SW, EDT, L"");
        mir(SS_LEFT, InX + colW * 3, q1 + LblDY, 14, LblH, NOID, STC, T(S_MIR_H));
        mir(NUMEDIT, InX + colW * 3 + 16, q1, numW, ChkH, SD_R_SH, EDT, L"");
        mir(SS_LEFT, InX, q2 + LblDY, 62, LblH, NOID, STC, T(S_MIR_SCALE_MODE));
        mir(COMBO, rCtlX, q2, 100, 60, SD_R_SCALEMODE, CMB, L"");
        mir(BS_PUSHBUTTON | WS_TABSTOP, InR - 118, q2, 118, BtnH, SD_R_EDIT, BTN, T(S_MIR_EDIT));
        mir(BS_GROUPBOX, PageX, rg3, PageW, re3 - rg3, NOID, BTN, T(S_MIR_G_DST));
        mir(SS_LEFT, InX, d1 + LblDY, 12, LblH, NOID, STC, L"X");
        mir(HEXEDIT_PLAIN, InX + 16, d1, numW, ChkH, SD_R_DX, EDT, L"");
        mir(SS_LEFT, InX + colW, d1 + LblDY, 12, LblH, NOID, STC, L"Y");
        mir(HEXEDIT_PLAIN, InX + colW + 16, d1, numW, ChkH, SD_R_DY, EDT, L"");
        mir(SS_LEFT, InX, d2 + LblDY, 62, LblH, NOID, STC, T(S_MAG_ZOOM));
        mir(COMBO, rCtlX, d2, 60, 120, SD_R_ZOOM, CMB, L"");
        mir(SS_LEFT, InX, d3 + LblDY, 62, LblH, NOID, STC, T(S_MAG_ALGO));
        mir(COMBO, rCtlX, d3, 140, 60, SD_R_ALGO, CMB, L"");
        mir(SS_LEFT, InX, d4 + LblDY, 62, LblH, NOID, STC, T(S_IMG_OPACITY));
        mir(COMBO, rCtlX, d4, 60, 120, SD_R_OPACITY, CMB, L"");
        mir(SS_LEFT, InX, d5 + LblDY, 62, LblH, NOID, STC, T(S_MAG_FPS));
        mir(COMBO, rCtlX, d5, 60, 120, SD_R_FPS, CMB, L"");
        mir(CHK, InX, d6, InW, ChkH, SD_R_ONLYCHG, BTN, T(S_MIR_ONLYCHG));
        mir(CHK, InX, d7, colW - Gap, ChkH, SD_R_THROUGH, BTN, T(S_MIR_THROUGH));
        mir(CHK, InX + colW, d7, InR - (InX + colW), ChkH, SD_R_BORDER, BTN, T(S_MIR_BORDER));   // 和上面的 Y 對齊
        mir(BS_GROUPBOX, PageX, rg5, PageW, re5 - rg5, SD_RES_MIR, BTN, T(S_MAG_G_RESULT));
        mir(SS_LEFT, InX, resT, InW, resH, SD_R_INFO, STC, L"");
        noteBox(SP_MIR, PageX, re5 + Gap, PageW, PageBottom, NOID, T(S_MIR_NOTE), SD_RES_MIR, SD_R_INFO);
    }

    // ---- 染色小幫手 ----
    auto dye = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_DYE, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int labW = Ctl2X - InX - 4;       // 標籤的寬
        const int btnW = (InW - Gap) / 2;       // 兩欄按鈕各自的寬
        const int colR = InR - btnW;            // 右欄的起點
        const int subL = InX + 8;               // 左欄的標籤 (縮排)
        const int subR = colR + 8;              // 右欄的標籤 (縮排)
        const int dg1 = PageTop;                // 群組框「快捷鍵」
        const int dk0 = dg1 + Top;              // 第 1 個快捷鍵 (共 4 列)
        const int dBlk = dk0 + 4 * Row;         // 攔截快捷鍵
        const int dRst = dBlk + Row;            // 還原預設按鍵 (按鈕)
        const int de1 = dRst + BtnH + BotPad;
        const int dg2 = de1 + Gap;              // 群組框「移動方式」
        const int dm1 = dg2 + Top;
        const int de2 = dm1 + ChkH + BotPad;
        const int dg3 = de2 + Gap;              // 群組框「按鈕座標」
        const int dt1 = dg3 + Top;              // 小標題「部位按鈕」
        const int dp1 = dt1 + Row;              // 部位 X0 / Y0
        const int dp2 = dp1 + Row;              // 部位 X1 / DY
        const int dt2 = dp2 + Row;              // 小標題「選擇顏色按鈕」
        const int ds1 = dt2 + Row;              // 選色 X / Y
        const int dbt = ds1 + Row;              // 重設 / 在畫面上編輯 (按鈕)
        const int de3 = dbt + BtnH + BotPad;
        const int dNote = de3 + Gap;            // 說明框 (高度依內容自動調整)
        const int dHint = PageBottom - LblH;    // 紅字提示的初始位置 (實際位置緊接在說明框下方)；說明框最多長到這一行的上方
        dye(BS_GROUPBOX, PageX, dg1, PageW, de1 - dg1, NOID, BTN, T(S_DYE_G_KEYS));
        static const int dyeKeyText[4] = { S_DYE_START, S_DYE_PREV, S_DYE_NEXT, S_DYE_STOP };
        for (int i = 0; i < 4; ++i) {
            dye(SS_LEFT, InX, dk0 + i * Row + LblDY, labW, LblH, NOID, STC, T(dyeKeyText[i]));
            dye(COMBO, Ctl2X, dk0 + i * Row, 90, 120, (WORD)(SD_D_KEY0 + i), CMB, L"");
        }
        dye(CHK, InX, dBlk, InW, ChkH, SD_D_BLOCK, BTN, T(S_DYE_BLOCK));
        dye(BS_PUSHBUTTON | WS_TABSTOP, InX, dRst, 140, BtnH, SD_D_RESET, BTN, T(S_DYE_KEYRESET));
        dye(BS_GROUPBOX, PageX, dg2, PageW, de2 - dg2, NOID, BTN, T(S_DYE_G_MOVE));
        dye(SS_LEFT, InX, dm1 + LblDY, labW, LblH, NOID, STC, T(S_DYE_MOVE));
        dye(COMBO, Ctl2X, dm1, InR - Ctl2X, 60, SD_D_MOVE, CMB, L"");
        // 按鈕座標：一個分類框，裡面分「部位按鈕」「選擇顏色按鈕」兩段 (小標題用文字)，兩欄 (左欄標籤 + 輸入框、右欄標籤 + 輸入框)，輸入框大小一致；
        // 兩欄的起點和下面兩個按鈕的起點對齊
        dye(BS_GROUPBOX, PageX, dg3, PageW, de3 - dg3, NOID, BTN, T(S_DYE_G_BTNS));
        dye(SS_LEFT, InX, dt1 + LblDY, InW, LblH, NOID, STC, T(S_DYE_G_PART));
        dye(SS_LEFT, subL, dp1 + LblDY, 80, LblH, NOID, STC, T(S_DYE_PX0));
        dye(HEXEDIT_PLAIN, subL + 82, dp1, 44, ChkH, (WORD)SD_D_GEO0, EDT, L"");
        dye(SS_LEFT, subR, dp1 + LblDY, 62, LblH, NOID, STC, T(S_DYE_PY0));
        dye(HEXEDIT_PLAIN, subR + 64, dp1, 44, ChkH, (WORD)SD_D_GEO2, EDT, L"");
        dye(SS_LEFT, subL, dp2 + LblDY, 80, LblH, NOID, STC, T(S_DYE_PX1));
        dye(HEXEDIT_PLAIN, subL + 82, dp2, 44, ChkH, (WORD)SD_D_GEO1, EDT, L"");
        dye(SS_LEFT, subR, dp2 + LblDY, 62, LblH, NOID, STC, T(S_DYE_PDY));
        dye(HEXEDIT_PLAIN, subR + 64, dp2, 44, ChkH, (WORD)SD_D_GEO3, EDT, L"");
        dye(SS_LEFT, InX, dt2 + LblDY, InW, LblH, NOID, STC, T(S_DYE_G_SEL));
        dye(SS_LEFT, subL, ds1 + LblDY, 80, LblH, NOID, STC, L"X");
        dye(HEXEDIT_PLAIN, subL + 82, ds1, 44, ChkH, (WORD)SD_D_GEO4, EDT, L"");
        dye(SS_LEFT, subR, ds1 + LblDY, 62, LblH, NOID, STC, L"Y");
        dye(HEXEDIT_PLAIN, subR + 64, ds1, 44, ChkH, (WORD)SD_D_GEO5, EDT, L"");
        dye(BS_PUSHBUTTON | WS_TABSTOP, InX, dbt, btnW, BtnH, SD_D_GEORESET, BTN, T(S_DYE_GEORESET));
        dye(BS_PUSHBUTTON | WS_TABSTOP, colR, dbt, btnW, BtnH, SD_D_GEOEDIT, BTN, T(S_MIR_EDIT));
        noteBox(SP_DYE, PageX, dNote, PageW, dHint - Gap, NOID, T(S_DYE_KEYNOTE));
        g_noteFits.back().below = SD_D_HIDENOTE;   // 紅字提示緊接在說明框的下一行 (位置在 NoteFitLayout 依說明框的高度調整)
        dye(SS_LEFT, PageX, dHint, PageW, LblH, SD_D_HIDENOTE, STC, DyeHiddenNote());   // 紅字提示：從小幫手的齒輪開設定、小幫手被暫時隱藏時才有文字
    }

    // ---- 其他 ----
    auto oth = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_OTHER, st, x, y, cx, cy, id, cls, text); };
    {
        using namespace Lay;
        const int labW = Ctl2X - InX - 4;       // 標籤的寬
        const int og1 = PageTop;                // 群組框「其他」
        const int oa1 = og1 + Top;              // 開機自動啟動
        const int oa2 = oa1 + Row;              // 連點兩下圖示的動作
        const int oe1 = oa2 + ChkH + BotPad;
        const int og2 = oe1 + Gap;              // 群組框「語言」
        const int ob1 = og2 + Top;              // 語言
        const int oe2 = ob1 + ChkH + BotPad;
        const int og3 = oe2 + Gap;              // 群組框「自動更新」
        const int oc1 = og3 + Top;              // 自動檢查更新
        const int oc2 = oc1 + Row;              // 立即檢查 (按鈕)
        const int oe3 = oc2 + BtnH + BotPad;
        oth(BS_GROUPBOX, PageX, og1, PageW, oe1 - og1, NOID, BTN, T(S_CAT_OTHER));
        oth(CHK, InX, oa1, InW, ChkH, SD_O_AUTOSTART, BTN, T(S_AUTOSTART));
        oth(SS_LEFT, InX, oa2 + LblDY, labW, LblH, NOID, STC, T(S_M_DBLCLICK));
        oth(COMBO, Ctl2X, oa2, InR - Ctl2X, 100, SD_O_DBL, CMB, L"");
        oth(BS_GROUPBOX, PageX, og2, PageW, oe2 - og2, NOID, BTN, T(S_M_LANG));
        oth(SS_LEFT, InX, ob1 + LblDY, labW, LblH, NOID, STC, T(S_M_LANG));
        oth(COMBO, Ctl2X, ob1, InR - Ctl2X, 100, SD_O_LANG, CMB, L"");
        oth(BS_GROUPBOX, PageX, og3, PageW, oe3 - og3, NOID, BTN, T(S_UPD_GROUP));
        oth(CHK, InX, oc1, Ctl2X - InX - Gap, ChkH, SD_O_AUTOUPD, BTN, T(S_UPD_AUTO));
        oth(COMBO, Ctl2X, oc1, InR - Ctl2X, 100, SD_O_UPDFREQ, CMB, L"");
        oth(BS_PUSHBUTTON | WS_TABSTOP, InX, oc2, 140, BtnH, SD_O_UPDCHK, BTN, T(S_UPD_CHECK));
    }

    // ---- 關於 ----
    auto abt = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_ABOUT, st, x, y, cx, cy, id, cls, text); };
    std::wstring verText = L"Mabinogi Client Manager  v" APP_VERSION_WSTR;
    std::wstring aboutText = T(S_ABOUT_TEXT);   // 說明文字放在唯讀的編輯框 (放不下時才出現捲軸)，換行要用 CRLF
    for (size_t p = 0; (p = aboutText.find(L'\n', p)) != std::wstring::npos; p += 2) aboutText.insert(p, 1, L'\r');
    const DWORD LOGEDIT = ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL | WS_BORDER | WS_TABSTOP;
    {
        using namespace Lay;
        const int txtH = 120;                   // 說明文字的高 (以繁體中文的行數為準，較長的語言用捲軸)
        const int ag1 = PageTop;                // 群組框「關於」
        const int aVer = ag1 + Top;             // 版本
        const int aLnk = aVer + 12;             // GitHub 連結 (緊接在版本的下一行)
        const int aTxt = aLnk + Row;            // 說明文字
        const int ae1 = aTxt + txtH + BotPad;
        const int ag2 = ae1 + Gap;              // 群組框「診斷」
        const int aLog = ag2 + Top;             // 診斷記錄
        const int logH = PageBottom - BotPad - BtnH - Space - aLog;   // 診斷記錄的高 (填滿到頁面下緣)
        const int aBtn = aLog + logH + Space;   // 複製 / 停止更新 (按鈕)
        const int ae2 = aBtn + BtnH + BotPad;   // 群組框底端 (= PageBottom)
        abt(BS_GROUPBOX, PageX, ag1, PageW, ae1 - ag1, NOID, BTN, T(S_ABOUT_GROUP));
        abt(SS_LEFT, InX, aVer, InW, LblH, NOID, STC, verText.c_str());
        abt(SS_LEFT | SS_NOTIFY, InX, aLnk, 175, LblH, AB_LINK, STC, APP_URL_WSTR);   // 版本號下一行：GitHub 連結 (點了開啟網址)
        abt(ES_MULTILINE | ES_READONLY | WS_VSCROLL, InX, aTxt, InW, txtH, AB_TEXT, EDT, L"");
        g_aboutPending = aboutText;
        abt(BS_GROUPBOX, PageX, ag2, PageW, ae2 - ag2, NOID, BTN, T(S_MON_DEBUG));
        abt(LOGEDIT, InX, aLog, InW, logH, AB_LOG, EDT, L"");
        abt(BS_PUSHBUTTON | WS_TABSTOP, InX, aBtn, 50, BtnH, AB_COPY, BTN, T(S_DLG_COPY));
        abt(BS_PUSHBUTTON | WS_TABSTOP, InX + 50 + Gap, aBtn, 64, BtnH, AB_PAUSE, BTN, T(S_DLG_STOP_UPDATE));
    }


    // ---- 確定 / 取消 / 套用 (每頁都顯示) ----
    raw(-1, BS_DEFPUSHBUTTON | WS_TABSTOP, 256, Lay::BtnRowY, 48, Lay::BtnH, IDOK, BTN, T(S_DLG_OK));
    raw(-1, BS_PUSHBUTTON | WS_TABSTOP, 308, Lay::BtnRowY, 48, Lay::BtnH, IDCANCEL, BTN, T(S_DLG_CANCEL));
    raw(-1, BS_PUSHBUTTON | WS_TABSTOP, 360, Lay::BtnRowY, 48, Lay::BtnH, MD_APPLY, BTN, T(S_DLG_APPLY));
    t[cditPos] = (WORD)n;
}

static void ShowSettingsDialog(int page = -1) {
    if (g_setDlg) {
        if (page >= 0) PostMessageW(g_setDlg, WM_SD_SELPAGE, (WPARAM)page, 0);
        SetForegroundWindow(g_setDlg);
        return;
    }
    if (g_monDlgOpen) return;   // 視窗正在重建或還原中
    SetCtx ctx;
    ctx.before = CaptureOv();   // 開啟視窗時的監控設定 (按取消時回復)
    ctx.sw[0] = ctx.sw[1] = ctx.sw[2] = NULL;
    ctx.imgSw = NULL;
    ctx.noteSw[0] = ctx.noteSw[1] = ctx.noteSw[2] = NULL;
    ctx.magSw = NULL;
    ctx.tmSw[0] = ctx.tmSw[1] = ctx.tmSw[2] = ctx.tmSw[3] = NULL;
    ctx.tmrSel = 0;
    ctx.tmrTab = 0;
    ctx.dragIdx = -1;
    ctx.insertPos = -1;
    ctx.page = (page >= 0 && page < SP_COUNT) ? page : SP_WINDOW;
    ctx.imgSel = 0;
    ctx.mirSel = 0;
    ctx.font = NULL;
    ctx.linkFont = NULL;
    ctx.paused = false;
    ctx.reopen = false;
    ctx.hasPos = false;
    ctx.keep = false;
    if (!g_dragListMsg) g_dragListMsg = RegisterWindowMessageW(L"commctrl_DragListMsg");
    if (!g_msgTaskbarBtn) g_msgTaskbarBtn = RegisterWindowMessageW(L"TaskbarButtonCreated");
    g_monDlgOpen = true;
    DyeHideForSettings();
    g_magBack = g_mag;
    g_mkBack = g_mk;
    ImgStageBegin();   // 圖片置頂 / 計時工具：開始暫存
    TmrStageBegin();
    MirStageBegin();
    INT_PTR dlgResult = IDCANCEL;
    for (;;) {
        ctx.monBase = CaptureOv();
        ctx.base = CaptureSetVals();
        ctx.lastLog.clear();
        ctx.reopen = false;
        ctx.pageOf.clear();
        ctx.insertPos = -1;
        std::vector<WORD> t;
        BuildSettingsTemplate(t, &ctx);
        INT_PTR r = DialogBoxIndirectParamW(g_hInst, (LPCDLGTEMPLATEW)t.data(), g_hWnd, SettingsDlgProc, (LPARAM)&ctx);
        dlgResult = r;
        if (!(r == IDRETRY && ctx.reopen)) break;
    }
    // 「確定」時已寫入 ini，這裡只結束暫存狀態；「取消」時回到上次套用的內容
    if (dlgResult == IDOK) {
        g_imgStage.on = false;
        g_tmrStage.on = false;
        g_mirStage.on = false;
    } else {
        ImgStageCancel();
        TmrStageCancel();
        MirStageCancel();
    }
    g_monDlgOpen = false;
    DyeShowAfterSettings();
    g_monPreview = false;
    if (dlgResult != IDOK) {   // 取消：放大鏡 / 滑鼠鍵回復成上次套用的內容
        g_mag = g_magBack;
        g_mk = g_mkBack;
        MagSync();
        MkSync();
    }
    g_mirPreview = false;
    MirUpdateVisibility();
    g_ovDebug = false;
    OverlayRefresh();   // 關閉後依「僅在遊戲視窗於前景時顯示」等設定重新判斷
}

