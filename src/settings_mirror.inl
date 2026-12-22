// ClientManager 模組：設定視窗：畫面鏡像頁
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// 切換頁面：只顯示該頁的控制項。效能監控頁開啟期間監控畫面固定顯示 (預覽)；
// 診斷記錄只在「關於」頁顯示期間收集 (不寫入檔案)。
// ---------------------------------------------------------------------------
//  畫面鏡像頁：所有項目都先存在暫存值 (g_mirPend)，按「確定 / 套用」才生效並寫入 ini；按「取消」全部捨棄
// ---------------------------------------------------------------------------
static MirCfg& MirPG(SetCtx* c) {
    c->mirSel = std::max(0, std::min(g_mirPendCount - 1, c->mirSel));
    return g_mirPend[c->mirSel];
}

static std::wstring MirComboSelText(HWND dlg, int id) {
    LRESULT sel = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
    wchar_t b[64];
    b[0] = 0;
    if (sel >= 0) SendDlgItemMessageW(dlg, id, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)b);
    return b;
}

static void MirPageFillSel(HWND dlg, SetCtx* c) {
    c->mirSel = std::max(0, std::min(g_mirPendCount - 1, c->mirSel));
    HWND cb = GetDlgItem(dlg, SD_R_SEL);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    for (int k = 0; k < g_mirPendCount; ++k) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUPN), k + 1);
        std::wstring s = b;
        if (!g_mirPend[k].name.empty()) {
            s += L" - ";
            s += g_mirPend[k].name;
        }
        ComboAdd(dlg, SD_R_SEL, s.c_str(), k);
    }
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)c->mirSel, 0);
}

static void MirPageLoadInfo(HWND dlg, SetCtx* c) {
    const MirCfg& g = MirPG(c);
    int dw, dh;
    MirDestSize(g.sw, g.sh, g.zoom100, &dw, &dh);
    wchar_t b[300];
    wsprintfW(b, T(S_MIR_INFO_FMT), dw, dh);
    std::wstring s = b;
    if (g.scaleMode == 1) {
        s += L"\n";
        if (g.refW > 0 && g.refH > 0) {
            wsprintfW(b, T(S_MIR_REF_FMT), g.refW, g.refH);
            s += b;
        } else {
            s += T(S_MIR_REF_NONE);
        }
    }
    if (g_mirExcl) {
        s += L"\n";
        s += T(S_MIR_EXCL_STATUS);
    }
    if (g.scaleMode != 1) s += L"\n ";   // 固定像素模式補一個空行：行數與「依比例」相同，切換時版面不跳動
    ImgSetEditText(dlg, SD_R_INFO, s);
    NoteFitLayout(dlg);
}

static void MirPageLoad(HWND dlg, SetCtx* c, bool refillSel = true) {
    const MirCfg& g = MirPG(c);
    DlgSetChecked(dlg, SD_R_MASTER, g_mirPendMaster);
    if (refillSel) MirPageFillSel(dlg, c);   // 組別清單：只有組別增減 / 改名 / 換組時才需要重建
    EnableWindow(GetDlgItem(dlg, SD_R_ADD), g_mirPendCount < kMirGroups);   // 新增 / 刪除：有上限、至少保留 1 組
    EnableWindow(GetDlgItem(dlg, SD_R_DEL), g_mirPendCount > 1);
    DlgSetChecked(dlg, SD_R_ENABLE, g.enabled);
    ImgSetEditText(dlg, SD_R_NAME, g.name);
    ImgSetEditInt(dlg, SD_R_SX, g.sx, false);
    ImgSetEditInt(dlg, SD_R_SY, g.sy, false);
    ImgSetEditInt(dlg, SD_R_SW, g.sw, false);
    ImgSetEditInt(dlg, SD_R_SH, g.sh, false);
    ComboSelectValue(dlg, SD_R_SCALEMODE, g.scaleMode, L"?");
    ImgSetEditInt(dlg, SD_R_DX, g.dx, true);
    ImgSetEditInt(dlg, SD_R_DY, g.dy, true);
    ImgSetEditText(dlg, SD_R_ZOOM, MirZoomText(g.zoom100) + L"x");
    ComboSelectValue(dlg, SD_R_ALGO, g.smooth, L"?");
    wchar_t ob[32];
    wsprintfW(ob, L"%d%%", g.opacity);
    ComboSelectValue(dlg, SD_R_OPACITY, g.opacity, ob);
    DlgSetChecked(dlg, SD_R_TOPMOST, g.topmost);
    DlgSetChecked(dlg, SD_R_THROUGH, g.through);
    DlgSetChecked(dlg, SD_R_BORDER, g.border);
    wsprintfW(ob, L"%d fps", g.fps);
    ImgSetEditText(dlg, SD_R_FPS, ob);
    DlgSetChecked(dlg, SD_R_ONLYCHG, g.onlyChanged);
    MirPageLoadInfo(dlg, c);
}

// 輸入欄位的內容寫入暫存值；格式不對的欄位還原成目前的值。修改來源座標時，比例基準改成目前遊戲客戶區的大小 (輸入的座標就是以它為準)
static void MirPageApplyEdits(HWND dlg, SetCtx* c) {
    MirCfg& g = MirPG(c);
    wchar_t buf[64];
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_R_NAME, buf, 41);
    bool nameChanged = (g.name != buf);
    g.name = buf;
    BOOL ok = FALSE;
    bool srcChanged = false;
    auto num = [&](int id, int* v, int lo, int hi, bool sg, bool isSrc) {
        UINT u = GetDlgItemInt(dlg, id, &ok, sg ? TRUE : FALSE);
        if (!ok) return;
        int n = std::max(lo, std::min(hi, (int)u));
        if (n != *v) {
            *v = n;
            if (isSrc) srcChanged = true;
        }
    };
    num(SD_R_SX, &g.sx, 0, 100000, false, true);
    num(SD_R_SY, &g.sy, 0, 100000, false, true);
    num(SD_R_SW, &g.sw, 1, 7680, false, true);
    num(SD_R_SH, &g.sh, 1, 7680, false, true);
    num(SD_R_DX, &g.dx, -100000, 100000, true, false);
    num(SD_R_DY, &g.dy, -100000, 100000, true, false);
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_R_ZOOM, buf, 32);
    g.zoom100 = MirParseZoom(buf, g.zoom100);
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_R_FPS, buf, 32);
    {
        int f = _wtoi(buf);
        if (f >= 1) g.fps = std::min(60, f);
    }
    if (srcChanged) {
        HWND gh = MirGameWindow();
        POINT org;
        int cw = 0, ch = 0;
        if (gh && !IsIconic(gh) && MirClient(gh, &org, &cw, &ch)) {
            g.refW = cw;
            g.refH = ch;
        }
    }
    MirPageLoad(dlg, c, nameChanged);   // 顯示修正後的實際數值 (組別清單只有改名時才重建)
}

static bool MirPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_R_MASTER || id > SD_R_INFO) return false;
    if (id == SD_R_INFO) return true;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    MirCfg& g = MirPG(c);
    switch (id) {
    case SD_R_MASTER:
        if (click) g_mirPendMaster = DlgChecked(dlg, id);
        break;
    case SD_R_ADD:
        if (click) {
            MirPageApplyEdits(dlg, c);
            if (g_mirPendCount < kMirGroups) {
                MirSetDefaults(g_mirPend[g_mirPendCount]);
                c->mirSel = g_mirPendCount;
                ++g_mirPendCount;
                MirPageLoad(dlg, c);
            }
        }
        break;
    case SD_R_DEL:
        if (click && g_mirPendCount > 1) {
            int i = c->mirSel;
            wchar_t lb[64];
            wsprintfW(lb, T(S_IMG_GROUPN), i + 1);
            std::wstring label = lb;
            if (!g.name.empty()) label += L" - " + g.name;
            wchar_t mb[512];
            wsprintfW(mb, T(S_GRP_DEL_CONFIRM), label.c_str());
            if (MessageBoxW(dlg, mb, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                for (int k = i; k < g_mirPendCount - 1; ++k) g_mirPend[k] = g_mirPend[k + 1];
                --g_mirPendCount;
                MirSetDefaults(g_mirPend[g_mirPendCount]);
                c->mirSel = std::min(i, g_mirPendCount - 1);
                MirPageLoad(dlg, c);
            }
        }
        break;
    case SD_R_SEL:
        if (sel) {
            int ns = ComboValue(dlg, id, c->mirSel);   // 先讀取新選的組別 (套用輸入時會重新載入此頁，下拉選單會被重設回舊的選擇)
            MirPageApplyEdits(dlg, c);   // 再套用上一組還沒套用的輸入
            c->mirSel = std::max(0, std::min(g_mirPendCount - 1, ns));
            MirPageLoad(dlg, c);
        }
        break;
    case SD_R_ENABLE:
        if (click) g.enabled = DlgChecked(dlg, id);
        break;
    case SD_R_SCALEMODE:
        if (sel) {
            g.scaleMode = ComboValue(dlg, id, g.scaleMode) == 1 ? 1 : 0;
            if (g.scaleMode == 1 && g.refW <= 0) {   // 還沒有基準：用目前遊戲客戶區的大小
                HWND gh = MirGameWindow();
                POINT org;
                int cw = 0, ch = 0;
                if (gh && !IsIconic(gh) && MirClient(gh, &org, &cw, &ch)) {
                    g.refW = cw;
                    g.refH = ch;
                }
            }
            MirPageLoadInfo(dlg, c);
        }
        break;
    case SD_R_EDIT:
        if (click) {
            MirPageApplyEdits(dlg, c);
            if (MirEditBegin(MirPG(c), c->mirSel)) ShowWindow(dlg, SW_HIDE);   // 編輯期間先隱藏設定視窗
        }
        break;
    case SD_R_ALGO:
        if (sel) g.smooth = ComboValue(dlg, id, g.smooth) == 1 ? 1 : 0;
        break;
    case SD_R_OPACITY:
        if (sel) g.opacity = std::max(5, std::min(100, ComboValue(dlg, id, g.opacity)));
        break;
    case SD_R_TOPMOST:
        if (click) g.topmost = DlgChecked(dlg, id);
        break;
    case SD_R_THROUGH:
        if (click) g.through = DlgChecked(dlg, id);
        break;
    case SD_R_BORDER:
        if (click) g.border = DlgChecked(dlg, id);
        break;
    case SD_R_ONLYCHG:
        if (click) g.onlyChanged = DlgChecked(dlg, id);
        break;
    case SD_R_ZOOM:
        if (sel) {
            g.zoom100 = MirParseZoom(MirComboSelText(dlg, id).c_str(), g.zoom100);
            MirPageLoadInfo(dlg, c);
        } else if (code == CBN_KILLFOCUS) {
            MirPageApplyEdits(dlg, c);
        }
        break;
    case SD_R_FPS:
        if (sel) {
            int f = _wtoi(MirComboSelText(dlg, id).c_str());
            if (f >= 1) g.fps = std::min(60, f);
        } else if (code == CBN_KILLFOCUS) {
            MirPageApplyEdits(dlg, c);
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) MirPageApplyEdits(dlg, c);
        break;
    }
    return true;
}

// 編輯模式結束：儲存座標時寫入暫存值，再把設定視窗顯示回來
static void MirPageEditDone(HWND dlg, SetCtx* c, bool saved) {
    if (saved && g_mirEdResultGroup >= 0 && g_mirEdResultGroup < g_mirPendCount) {
        MirCfg& g = g_mirPend[g_mirEdResultGroup];
        g.sx = g_mirEdResult.sx;
        g.sy = g_mirEdResult.sy;
        g.sw = g_mirEdResult.sw;
        g.sh = g_mirEdResult.sh;
        g.refW = g_mirEdResult.refW;
        g.refH = g_mirEdResult.refH;
        g.dx = g_mirEdResult.dx;
        g.dy = g_mirEdResult.dy;
    }
    MirPageLoad(dlg, c);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
}

// 目前暫存值和已生效的設定是否不同
static bool MirPendDiffers() {
    if (g_mirPendMaster != g_mirMaster || g_mirPendCount != g_mirCount) return true;
    for (int i = 0; i < g_mirCount; ++i) {
        if (!MirCfgEqual(g_mirPend[i], g_mir[i])) return true;
    }
    return false;
}

// 「確定 / 套用」：暫存值生效並寫入 ini
static void MirCommit() {
    if (!MirPendDiffers()) return;
    g_mirMaster = g_mirPendMaster;
    g_mirCount = g_mirPendCount;
    for (int i = 0; i < kMirGroups; ++i) g_mir[i] = g_mirPend[i];
    MirSaveAll();
    MirSync();
}

static void MirPageInit(HWND dlg, SetCtx* c) {
    if (!c->keep) {   // 開啟視窗時，暫存值 = 目前生效的設定
        g_mirPendMaster = g_mirMaster;
        g_mirPendCount = g_mirCount;
        for (int i = 0; i < kMirGroups; ++i) g_mirPend[i] = g_mir[i];
        c->mirSel = 0;
    }
    ComboAdd(dlg, SD_R_SCALEMODE, T(S_MIR_SM_FIXED), 0);
    ComboAdd(dlg, SD_R_SCALEMODE, T(S_MIR_SM_PROP), 1);
    ComboAdd(dlg, SD_R_ALGO, T(S_MAG_ALGO_NN), 0);
    ComboAdd(dlg, SD_R_ALGO, T(S_MAG_ALGO_SMOOTH), 1);
    for (int k = 0; k < kMirOpacityPresetCount; ++k) {
        wchar_t b[16];
        wsprintfW(b, L"%d%%", kMirOpacityPresets[k]);
        ComboAdd(dlg, SD_R_OPACITY, b, kMirOpacityPresets[k]);
    }
    for (int k = 0; k < kMirZoomPresetCount; ++k) SendDlgItemMessageW(dlg, SD_R_ZOOM, CB_ADDSTRING, 0, (LPARAM)(MirZoomText(kMirZoomPresets[k]) + L"x").c_str());
    for (int k = 0; k < kMirFpsPresetCount; ++k) {
        wchar_t b[24];
        wsprintfW(b, L"%d fps", kMirFpsPresets[k]);
        SendDlgItemMessageW(dlg, SD_R_FPS, CB_ADDSTRING, 0, (LPARAM)b);
    }
    SendDlgItemMessageW(dlg, SD_R_NAME, EM_LIMITTEXT, 40, 0);
    SendDlgItemMessageW(dlg, SD_R_SX, EM_LIMITTEXT, 6, 0);
    SendDlgItemMessageW(dlg, SD_R_SY, EM_LIMITTEXT, 6, 0);
    SendDlgItemMessageW(dlg, SD_R_SW, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_R_SH, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_R_DX, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_R_DY, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_R_ZOOM, CB_LIMITTEXT, 8, 0);
    SendDlgItemMessageW(dlg, SD_R_FPS, CB_LIMITTEXT, 8, 0);
    MirPageLoad(dlg, c);
}

