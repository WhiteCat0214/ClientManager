// ClientManager 模組：設定視窗：滑鼠鍵頁
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  滑鼠鍵頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)，做法同放大鏡頁
// ---------------------------------------------------------------------------
static void MkNotifyDlg() {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_MKCHANGED, 0, 0);
}

static void MkPageLoad(HWND dlg) {
    DlgSetChecked(dlg, SD_K_MASTER, g_mk.master);
    ComboSelectValue(dlg, SD_K_SET, g_mk.keySet, L"?");
    DlgSetChecked(dlg, SD_K_GAMEONLY, g_mk.gameOnly);
    ImgSetEditText(dlg, SD_K_HOLD, MagNum(g_mk.holdMs));
    ImgSetEditText(dlg, SD_K_START, MagNum(g_mk.startSpeed));
    ImgSetEditText(dlg, SD_K_ACCEL, MagNum(g_mk.accel));
    ImgSetEditText(dlg, SD_K_MAX, MagNum(g_mk.maxSpeed));
    ComboSelectValue(dlg, SD_K_CURVE, g_mk.curve, L"?");
    DlgSetChecked(dlg, SD_K_MODS, g_mk.mods);
    ImgSetEditText(dlg, SD_K_SLOW, MagNum(g_mk.slowPct));
    ImgSetEditText(dlg, SD_K_FAST, MagNum(g_mk.fastPct));
    EnableWindow(GetDlgItem(dlg, SD_K_SLOW), g_mk.mods);
    EnableWindow(GetDlgItem(dlg, SD_K_FAST), g_mk.mods);
}

// 輸入欄位的內容套用到設定 (超出範圍的數值夾到範圍內，格式不對的欄位還原成目前的值)
static void MkPageApplyEdits(HWND dlg) {
    struct Item { int id; int* dst; int lo, hi; };
    Item items[] = {
        { SD_K_HOLD, &g_mk.holdMs, kMkHoldMin, kMkHoldMax },
        { SD_K_START, &g_mk.startSpeed, kMkStartMin, kMkStartMax },
        { SD_K_ACCEL, &g_mk.accel, kMkAccelMin, kMkAccelMax },
        { SD_K_MAX, &g_mk.maxSpeed, kMkMaxMin, kMkMaxMax },
        { SD_K_SLOW, &g_mk.slowPct, kMkSlowMin, kMkSlowMax },
        { SD_K_FAST, &g_mk.fastPct, kMkFastMin, kMkFastMax },
    };
    bool changed = false;
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        BOOL ok = FALSE;
        UINT v = GetDlgItemInt(dlg, items[i].id, &ok, FALSE);
        if (!ok) continue;
        int n = (int)std::max<UINT>((UINT)items[i].lo, std::min<UINT>((UINT)items[i].hi, v));
        if (n != *items[i].dst) {
            *items[i].dst = n;
            changed = true;
        }
    }
    if (changed) {
        MkSync();
    }
    MkPageLoad(dlg);   // 顯示修正後的實際數值
}

static bool MkPageCommand(HWND dlg, int id, int code) {
    if (id < SD_K_MASTER || id > SD_K_FAST) return false;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_K_MASTER:
        if (click) {
            g_mk.master = DlgChecked(dlg, id);
            MkSync();
        }
        break;
    case SD_K_SET:
        if (sel) {
            g_mk.keySet = std::max(0, std::min(2, ComboValue(dlg, id, g_mk.keySet)));
            MkSync();
        }
        break;
    case SD_K_GAMEONLY:
        if (click) {
            g_mk.gameOnly = DlgChecked(dlg, id);
            MkSync();
        }
        break;
    case SD_K_CURVE:
        if (sel) {
            g_mk.curve = ComboValue(dlg, id, g_mk.curve) == 1 ? 1 : 0;
        }
        break;
    case SD_K_MODS:
        if (click) {
            g_mk.mods = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_K_SLOW), g_mk.mods);
            EnableWindow(GetDlgItem(dlg, SD_K_FAST), g_mk.mods);
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) MkPageApplyEdits(dlg);
        break;
    }
    return true;
}

static void MkPageInit(HWND dlg) {
    ComboAdd(dlg, SD_K_SET, T(S_MK_SET_ARROWS), 0);
    ComboAdd(dlg, SD_K_SET, T(S_MK_SET_WASD), 1);
    ComboAdd(dlg, SD_K_SET, T(S_MK_SET_NUMPAD), 2);
    ComboAdd(dlg, SD_K_CURVE, T(S_MK_CURVE_LIN), 0);
    ComboAdd(dlg, SD_K_CURVE, T(S_MK_CURVE_EXP), 1);
    static const int editIds[] = { SD_K_HOLD, SD_K_START, SD_K_ACCEL, SD_K_MAX, SD_K_SLOW, SD_K_FAST };
    for (size_t i = 0; i < sizeof(editIds) / sizeof(editIds[0]); ++i) SendDlgItemMessageW(dlg, editIds[i], EM_LIMITTEXT, 5, 0);
    MkPageLoad(dlg);
}
