// ClientManager 模組：設定視窗：放大鏡頁
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  放大鏡頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)，做法同圖片置頂頁
//  視窗大小 = 擷取範圍 x 倍率，超過上限時自動縮小擷取範圍
// ---------------------------------------------------------------------------
static void MagNotifyDlg() {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_MAGCHANGED, 0, 0);
}

static std::wstring MagNum(int v) {
    wchar_t b[24];
    wsprintfW(b, L"%d", v);
    return b;
}

static std::wstring MagUnitText(const wchar_t* fmt, int v) {
    wchar_t b[48];
    wsprintfW(b, fmt, v);
    return b;
}

static void MagUpdateSwatch(HWND dlg, SetCtx* c) {
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, SD_M_CROSSCOLOR, b, 32);
    bool ok = false;
    unsigned int v = ParseHexColor(b, 0, &ok);
    COLORREF col = ok ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (c->magSw) DeleteObject(c->magSw);
    c->magSw = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, SD_M_CROSSSW), NULL, TRUE);
}

static void MagPageLoadSize(HWND dlg) {
    int w = MagWinSize(), r = MagEffRange();
    wchar_t b[256];
    wsprintfW(b, T(S_MAG_RANGE_ACTUAL), r, r);   // 實際的擷取範圍 (超過視窗大小上限時會比設定的小)
    std::wstring s = b;
    wsprintfW(b, T(S_MAG_SIZE_FMT), w, w, g_mag.maxSize);
    s += L"\n";
    s += b;
    wsprintfW(b, T(S_MAG_GAP_ACTUAL), MagEffGap());   // 實際與滑鼠的距離 (可能比設定的距離大)
    s += L"\n";
    s += b;
    SetDlgItemTextW(dlg, SD_M_SIZE, s.c_str());
    NoteFitLayout(dlg);
}

static void MagPageLoad(HWND dlg, SetCtx* c) {
    DlgSetChecked(dlg, SD_M_MASTER, g_mag.master);
    ImgSetEditText(dlg, SD_M_RANGE, MagNum(g_mag.range));
    ComboSelectValue(dlg, SD_M_ZOOM, g_mag.zoom10, MagZoomText(g_mag.zoom10));
    ComboSelectValue(dlg, SD_M_ALGO, g_mag.smooth, L"?");
    ImgSetEditText(dlg, SD_M_GAP, MagNum(g_mag.gap));
    ComboSelectValue(dlg, SD_M_FPS, g_mag.fps, MagUnitText(L"%d fps", g_mag.fps));
    DlgSetChecked(dlg, SD_M_CROSS, g_mag.cross);
    ImgSetEditText(dlg, SD_M_CROSSCOLOR, HexColorText(g_mag.crossColor));
    MagUpdateSwatch(dlg, c);
    ComboSelectValue(dlg, SD_M_CROSSW, g_mag.crossWidth, MagUnitText(L"%d px", g_mag.crossWidth));
    DlgSetChecked(dlg, SD_M_INFO, g_mag.info);
    DlgSetChecked(dlg, SD_M_AVOID, g_mag.avoid);
    DlgSetChecked(dlg, SD_M_PICK, g_mag.pick);
    EnableWindow(GetDlgItem(dlg, SD_M_PICK), g_mag.info);   // 取色模式要有座標與色碼視窗
    EnableWindow(GetDlgItem(dlg, SD_M_CROSSCOLOR), g_mag.cross);
    EnableWindow(GetDlgItem(dlg, SD_M_CROSSW), g_mag.cross);
    MagPageLoadSize(dlg);
}

// 超過視窗大小上限時縮小擷取範圍 (倍率不變)；回傳 true = 有縮小
static bool MagClampRange() {
    int eff = MagEffRange();
    if (g_mag.range <= eff) return false;
    g_mag.range = eff;
    return true;
}

// 輸入欄位 (擷取範圍 / 與滑鼠的距離 / 十字準線顏色) 的內容套用到設定；格式不對的欄位還原成目前的值
static void MagPageApplyEdits(HWND dlg, SetCtx* c) {
    bool changed = false;
    BOOL ok = FALSE;
    UINT rv = GetDlgItemInt(dlg, SD_M_RANGE, &ok, FALSE);
    if (ok) {
        int r = (int)std::max<UINT>((UINT)kMagMinRange, std::min<UINT>((UINT)kMagMaxRange, rv));
        if (r != g_mag.range) {
            g_mag.range = r;
            changed = true;
        }
    }
    UINT gv = GetDlgItemInt(dlg, SD_M_GAP, &ok, FALSE);
    if (ok) {
        int g = (int)std::min<UINT>(200, gv);
        if (g != g_mag.gap) {
            g_mag.gap = g;
            changed = true;
        }
    }
    wchar_t cb[32];
    cb[0] = 0;
    GetDlgItemTextW(dlg, SD_M_CROSSCOLOR, cb, 32);
    bool cok = false;
    unsigned int cv = ParseHexColor(cb, g_mag.crossColor, &cok);
    if (cok && cv != g_mag.crossColor) {
        g_mag.crossColor = cv;
        changed = true;
    }
    if (MagClampRange()) changed = true;
    if (changed) {
        MagSync();
    }
    MagPageLoad(dlg, c);   // 顯示修正後的實際數值
}

static bool MagPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_M_MASTER || id > SD_M_PICK) return false;
    if (id == SD_M_CROSSCOLOR && code == EN_CHANGE) {
        MagUpdateSwatch(dlg, c);
        return true;
    }
    if (id == SD_M_CROSSSW) return true;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_M_MASTER:
        if (click) {
            g_mag.master = DlgChecked(dlg, id);
            MagSync();
        }
        break;
    case SD_M_ZOOM:
        if (sel) {
            g_mag.zoom10 = std::max(kMagMinZoom10, std::min(kMagMaxZoom10, ComboValue(dlg, id, g_mag.zoom10)));
            MagClampRange();
            MagSync();
            MagPageLoad(dlg, c);
        }
        break;
    case SD_M_ALGO:
        if (sel) {
            g_mag.smooth = ComboValue(dlg, id, g_mag.smooth) == 1 ? 1 : 0;
            MagSync();
        }
        break;
    case SD_M_FPS:
        if (sel) {
            g_mag.fps = std::max(5, std::min(60, ComboValue(dlg, id, g_mag.fps)));
            MagSync();
        }
        break;
    case SD_M_CROSS:
        if (click) {
            g_mag.cross = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_M_CROSSCOLOR), g_mag.cross);
            EnableWindow(GetDlgItem(dlg, SD_M_CROSSW), g_mag.cross);
            MagSync();
        }
        break;
    case SD_M_CROSSW:
        if (sel) {
            g_mag.crossWidth = std::max(1, std::min(5, ComboValue(dlg, id, g_mag.crossWidth)));
            MagSync();
        }
        break;
    case SD_M_INFO:
        if (click) {
            g_mag.info = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_M_PICK), g_mag.info);
            MagSync();
        }
        break;
    case SD_M_PICK:
        if (click) {
            g_mag.pick = DlgChecked(dlg, id);
            MagSync();
        }
        break;
    case SD_M_AVOID:
        if (click) {
            g_mag.avoid = DlgChecked(dlg, id);
            MagSync();
            MagPageLoad(dlg, c);   // 更新「實際與滑鼠距離」
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) MagPageApplyEdits(dlg, c);
        break;
    }
    return true;
}

static void MagPageInit(HWND dlg, SetCtx* c) {
    for (int k = 0; k < kMagZoomPresetCount; ++k) ComboAdd(dlg, SD_M_ZOOM, MagZoomText(kMagZoomPresets[k]).c_str(), kMagZoomPresets[k]);
    ComboAdd(dlg, SD_M_ALGO, T(S_MAG_ALGO_NN), 0);
    ComboAdd(dlg, SD_M_ALGO, T(S_MAG_ALGO_SMOOTH), 1);
    for (int k = 0; k < kMagFpsPresetCount; ++k) ComboAdd(dlg, SD_M_FPS, MagUnitText(L"%d fps", kMagFpsPresets[k]).c_str(), kMagFpsPresets[k]);
    for (int k = 1; k <= 5; ++k) ComboAdd(dlg, SD_M_CROSSW, MagUnitText(L"%d px", k).c_str(), k);
    SendDlgItemMessageW(dlg, SD_M_RANGE, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_M_GAP, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_M_CROSSCOLOR, EM_LIMITTEXT, 7, 0);
    MagPageLoad(dlg, c);
}
