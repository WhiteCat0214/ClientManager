// ClientManager 模組：設定視窗：滑鼠鍵 (輸入方式) 頁
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  滑鼠鍵 (輸入方式) 頁：攔截 / 旁聽、遠端控制相容選項、游標移動方式、診斷。和滑鼠鍵頁一樣，變更後立即生效並儲存
// ---------------------------------------------------------------------------
enum MkxDlgIds { SD_X_INTERCEPT = 7100, SD_X_SIM, SD_X_LOOSE, SD_X_MOVE, SD_X_DEBUG, SD_X_BACK };

static void MkxPageLoad(HWND dlg) {
    DlgSetChecked(dlg, SD_X_INTERCEPT, g_mk.intercept);
    DlgSetChecked(dlg, SD_X_SIM, g_mk.acceptSim);
    DlgSetChecked(dlg, SD_X_LOOSE, g_mk.looseExt);
    ComboSelectValue(dlg, SD_X_MOVE, g_mk.moveMode, L"?");
    DlgSetChecked(dlg, SD_X_DEBUG, g_mk.debug);
    EnableWindow(GetDlgItem(dlg, SD_X_LOOSE), g_mk.acceptSim);   // 只對模擬的按鍵有意義
}

static bool MkxPageCommand(HWND dlg, int id, int code) {
    if (id < SD_X_INTERCEPT || id > SD_X_DEBUG) return false;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_X_INTERCEPT:
        if (click) {
            g_mk.intercept = DlgChecked(dlg, id);
            MkSync();   // 攔截 = 低階鍵盤勾點；不攔截 = Raw Input 旁聽
        }
        break;
    case SD_X_SIM:
        if (click) {
            g_mk.acceptSim = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_X_LOOSE), g_mk.acceptSim);
        }
        break;
    case SD_X_LOOSE:
        if (click) {
            g_mk.looseExt = DlgChecked(dlg, id);
        }
        break;
    case SD_X_MOVE:
        if (sel) {
            g_mk.moveMode = ComboValue(dlg, id, g_mk.moveMode) == 1 ? 1 : 0;
        }
        break;
    case SD_X_DEBUG:
        if (click) {
            g_mk.debug = DlgChecked(dlg, id);
        }
        break;
    }
    return true;
}

static void MkxPageInit(HWND dlg) {
    ComboAdd(dlg, SD_X_MOVE, T(S_MKX_MOVE_0), 0);
    ComboAdd(dlg, SD_X_MOVE, T(S_MKX_MOVE_1), 1);
    MkxPageLoad(dlg);
}
