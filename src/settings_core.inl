// ClientManager 模組：設定視窗：共用的資料、暫存值、套用與還原
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  設定視窗：左側選單 (sidebar) 依設定種類分類，右側顯示該類別的設定
//  類別：遊戲視窗 / 優先權 / 親和性 / CPU 限制 / 效能監控 / 其他 / 關於
//  按「套用」或「確定」才會變更 (效能監控頁的語意同以前：套用 = 立即變更監控畫面但不寫入 ini，確定 = 寫入 ini，取消 = 回復)
// ---------------------------------------------------------------------------
enum SetDlgIds {
    SD_NAV = 6001,
    SD_W_BORDERLESS, SD_W_LOCK, SD_W_LOCKSTYLE, SD_W_HIDETB, SD_W_RESET, SD_W_CLIP, SD_W_MARGIN, SD_W_CLIPBL,
    SD_P_CPU, SD_P_GPU, SD_P_IO, SD_P_ALL, SD_P_P, SD_P_PNOHT, SD_P_E, SD_P_AFF, SD_P_TIP,
    SD_C_ENABLE, SD_C_ECO, SD_C_COND, SD_C_RATIO,
    SD_O_DBL, SD_O_LANG, SD_O_AUTOSTART, SD_O_AUTOUPD, SD_O_UPDCHK, SD_O_UPDFREQ,
    SD_AUTO_BASE = 6500     // 靜態文字 / 群組框的自動編號
};
enum { AB_LOG = 3001, AB_COPY, AB_PAUSE, AB_LINK, AB_TEXT };
enum ImgDlgIds {
    SD_I_MASTER = 6100, SD_I_SEL, SD_I_ENABLE, SD_I_LOCK, SD_I_NAME, SD_I_SRC, SD_I_PATH, SD_I_BROWSE,
    SD_I_OPACITY, SD_I_SCALE, SD_I_X, SD_I_Y, SD_I_W, SD_I_H, SD_I_FLIP, SD_I_ROT, SD_I_Z, SD_I_FGONLY, SD_I_GIFPAUSE, SD_I_GIFSPEED, SD_I_COLOR, SD_I_COLORSW, SD_I_RESETSIZE, SD_I_ADD, SD_I_DEL,
    SD_I_NBG, SD_I_NBGSW, SD_I_NFG, SD_I_NFGSW, SD_I_NFONT, SD_I_NSIZE, SD_I_NWRAP, SD_I_NBORDER, SD_I_NBWIDTH, SD_I_NBCOLOR, SD_I_NBCSW,   // 文字便利貼專用的欄位
    SD_I_LSCALE, SD_I_LROT, SD_I_LGIF, SD_I_LNOTE, SD_I_LPATH, SD_I_LHASH,   // 需要依來源隱藏 / 改字的靜態文字
    SD_I_NL1, SD_I_NL2, SD_I_NL3, SD_I_NL4, SD_I_NL5, SD_I_NL6, SD_I_NL7, SD_I_NL8, SD_I_KEEPRATIO, SD_I_NRAND, SD_I_LZ, SD_I_LZH, SD_I_LOPACITY, SD_I_LOPHINT, SD_I_NLAST
};
enum TmrDlgIds {
    SD_T_MASTER = 6200, SD_T_SEL, SD_T_ADD, SD_T_DEL, SD_T_TAB,
    SD_T_ENABLE, SD_T_LOCK, SD_T_FGONLY, SD_T_NAME, SD_T_MODE, SD_T_H, SD_T_M, SD_T_S,
    SD_T_PRE0, SD_T_PRE1, SD_T_PRE2, SD_T_PRE3, SD_T_PRE4,
    SD_T_RUNMODE, SD_T_REPEAT, SD_T_NOTIFYEACH, SD_T_FONT, SD_T_BGOP, SD_T_MINI,
    SD_T_PRESEC, SD_T_PRELBL, SD_T_PREFLASH, SD_T_PMSG, SD_T_PMTEST,
    SD_T_AH, SD_T_AM, SD_T_AS, SD_T_AREP, SD_T_AD0, SD_T_AD1, SD_T_AD2, SD_T_AD3, SD_T_AD4, SD_T_AD5, SD_T_AD6,
    SD_T_MSG, SD_T_MPOS, SD_T_MRESET, SD_T_MFACE, SD_T_MSIZE,
    SD_T_MTEXT, SD_T_MTEXTSW, SD_T_MOL, SD_T_MOLC, SD_T_MOLSW, SD_T_MBG, SD_T_MBGSW,
    SD_T_MOPA, SD_T_MDUR, SD_T_MTEST,
    SD_T_SND0 = 6260,   // 音效控制項：每一組 16 個編號，結束音效 6260 ~ 6270，預先提醒音效 6276 ~ 6286
    SD_T_LAST = 6291,
    // 時鐘的控制項 (編號另外放一段)
    SD_T_CLK0 = 6360,
    SD_T_CLKTIME = SD_T_CLK0, SD_T_CLKSTYLE, SD_T_CLKADJ, SD_T_CLKTFMT, SD_T_CLKDFMT, SD_T_CLKDEC,
    SD_T_CLKPRESET, SD_T_CLKFRAME, SD_T_CLKTICKS, SD_T_CLKNUMS, SD_T_CLKHANDS, SD_T_CLKCOLORS, SD_T_CLKSEC, SD_T_CLKSECSW,
    SD_T_CLKHUB, SD_T_CLKSMOOTH, SD_T_CLKSIZE,
    SD_T_CLKDATEPOS, SD_T_ALBASE, SD_T_ALADJ, SD_T_GEAR,
    SD_T_CLKWFMT, SD_T_CLKDFMTL, SD_T_CLKWFMTL, SD_T_CLKDPOSL,   // L = 左側標籤 (要跟著反灰)
    SD_T_CLKLAST = SD_T_CLKDPOSL,
    // 整點報時的控制項 (編號另外放一段)
    SD_T_CHIME0 = 8200,
    SD_T_CHON = SD_T_CHIME0, SD_T_CHHALF, SD_T_CHTYPE, SD_T_CHVOL, SD_T_CHFROM, SD_T_CHTO, SD_T_CHTEST, SD_T_CHSTOP,
    SD_T_CHBELL, SD_T_CHBELLPLAY, SD_T_CHBELLPATH, SD_T_CHBELLBR, SD_T_CHGAP,
    SD_T_CHDEF, SD_T_CHDEFPLAY, SD_T_CHDEFPATH, SD_T_CHDEFBR, SD_T_CHLIST, SD_T_CHADD, SD_T_CHDEL, SD_T_CHUP, SD_T_CHDOWN,
    SD_T_CHRFROM, SD_T_CHRTO, SD_T_CHRSND, SD_T_CHRPLAY, SD_T_CHRPATH, SD_T_CHRBR,
    SD_T_CHTEXT, SD_T_CHHALFTEXT, SD_T_CHVOICE, SD_T_CHTESTHALF,
    SD_T_CHTEST_S, SD_T_CHTESTHALF_S, SD_T_CHTEST_T, SD_T_CHTESTHALF_T,   // 音效 / 朗讀方式各有一組測試按鈕 (位置不同)
    SD_T_CHTEXTDEF, SD_T_CHHALFDEF,   // 朗讀文字的「恢復預設」
    SD_T_CHRATE,                      // 整點朗讀語速
    SD_T_CHLAST = SD_T_CHRATE,
    // 時鐘外觀分頁新增的控制項
    SD_T_AP0 = 8300,
    SD_T_CLKFRAMEC = SD_T_AP0, SD_T_CLKFRAMECSW, SD_T_CLKFRAMEW, SD_T_CLKBG, SD_T_CLKBGC, SD_T_CLKBGCSW, SD_T_CLKIMG, SD_T_CLKIMGBR,
    SD_T_CLKTICKC, SD_T_CLKTICKCSW, SD_T_CLKNUMC, SD_T_CLKNUMCSW, SD_T_CLKHANDC, SD_T_CLKHANDCSW, SD_T_CLKSHOWSEC, SD_T_CLKHUBC, SD_T_CLKHUBCSW,
    SD_T_APLAST = SD_T_CLKHUBCSW
};
#define TSND(set, idx) (SD_T_SND0 + (set) * 16 + (idx))   // 音效控制項：組別 (0 = 結束音效、1 = 預先提醒音效)、項目 (0 檔案、1 路徑、2 瀏覽、3 朗讀、4 朗讀內容、5 發音人、6 語速、7 音量、8 循環、9 測試、10 停止)

enum MagDlgIds {
    SD_M_MASTER = 6300, SD_M_RANGE, SD_M_ZOOM, SD_M_SIZE, SD_M_ALGO, SD_M_GAP, SD_M_FPS, SD_M_CROSS, SD_M_CROSSCOLOR, SD_M_CROSSSW, SD_M_CROSSW, SD_M_INFO, SD_M_AVOID, SD_M_PICK, SD_M_FGONLY
};

enum MkDlgIds {
    SD_K_MASTER = 6400, SD_K_SET, SD_K_GAMEONLY, SD_K_HOLD, SD_K_START, SD_K_ACCEL, SD_K_MAX, SD_K_CURVE, SD_K_MODS, SD_K_SLOW, SD_K_FAST, SD_K_ADV
};


enum MirDlgIds {
    SD_R_MASTER = 7000, SD_R_SEL, SD_R_ADD, SD_R_DEL, SD_R_ENABLE, SD_R_NAME, SD_R_SX, SD_R_SY, SD_R_SW, SD_R_SH, SD_R_SCALEMODE, SD_R_EDIT,
    SD_R_DX, SD_R_DY, SD_R_ZOOM, SD_R_ALGO, SD_R_OPACITY, SD_R_THROUGH, SD_R_BORDER, SD_R_FPS, SD_R_ONLYCHG, SD_R_INFO
};

// 染色小幫手的按鍵 (開始 / 上一個 / 下一個 / 停止)
static int g_dyeKey[4] = { VK_HOME, VK_PRIOR, VK_NEXT, VK_END };
static bool g_dyeFromGear = false;   // 設定視窗是從小幫手的齒輪按鈕開啟的
static int g_dyeKeyBlock = 0;   // 1 = 攔截快捷鍵 (不傳給遊戲)
static bool g_dyeKeyEat[256];   // 攔截中的按鍵：放開時也要吃掉
static const int kDyeKeyDef[4] = { VK_HOME, VK_PRIOR, VK_NEXT, VK_END };
static const wchar_t* const kDyeKeyIni[4] = { L"DyeKeyStart", L"DyeKeyPrev", L"DyeKeyNext", L"DyeKeyStop" };

// 按鍵名稱 (下拉選單與狀態訊息共用)
static std::wstring DyeKeyName(int vk) {
    switch (vk) {
    case VK_HOME: return L"Home";
    case VK_END: return L"End";
    case VK_PRIOR: return L"PageUp";
    case VK_NEXT: return L"PageDown";
    case VK_INSERT: return L"Insert";
    case VK_DELETE: return L"Delete";
    case VK_PAUSE: return L"Pause";
    case VK_SCROLL: return L"ScrollLock";
    case VK_OEM_3: return L"` (~)";
    case VK_OEM_MINUS: return L"- (Minus)";
    case VK_OEM_PLUS: return L"= (Equals)";
    case VK_OEM_4: return L"[";
    case VK_OEM_6: return L"]";
    case VK_OEM_5: return L"\\";
    case VK_OEM_1: return L";";
    case VK_OEM_7: return L"'";
    case VK_OEM_COMMA: return L",";
    case VK_OEM_PERIOD: return L".";
    case VK_OEM_2: return L"/";
    case VK_UP: return L"Up";
    case VK_DOWN: return L"Down";
    case VK_LEFT: return L"Left";
    case VK_RIGHT: return L"Right";
    case VK_MULTIPLY: return L"Num *";
    case VK_ADD: return L"Num +";
    case VK_SUBTRACT: return L"Num -";
    case VK_DECIMAL: return L"Num .";
    case VK_DIVIDE: return L"Num /";
    }
    wchar_t b[24];
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { b[0] = (wchar_t)vk; b[1] = 0; }
    else if (vk >= VK_F1 && vk <= VK_F24) wsprintfW(b, L"F%d", vk - VK_F1 + 1);
    else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) wsprintfW(b, L"Num %d", vk - VK_NUMPAD0);
    else wsprintfW(b, L"VK 0x%02X", vk);
    return b;
}
// 座標 (部位 X0 / X1 / Y0 / DY、選擇顏色 X / Y) 的範圍與設定檔名稱
static const int kDyeGeoLo[6] = { -4000, -4000, -4000, 1, -4000, -4000 };
static const int kDyeGeoHi[6] = { 4000, 4000, 4000, 4000, 4000, 4000 };
static const int kDyeGeoDef[6] = { -95, -38, 140, 40, 126, 478 };   // 預設座標
static const wchar_t* const kDyeGeoIni[6] = { L"DyePartX0", L"DyePartX1", L"DyePartY0", L"DyePartDY", L"DyeSelX", L"DyeSelY" };
static void DyeGeoGet(int v[6]);
static bool DyeEditBegin(const int v[6]);   // 在畫面上編輯座標 (回傳 false = 無法進入)
static int g_dyeEdResult[6];                // 按「儲存座標」後的結果 (X0, X1, Y0, DY, SelX, SelY)
static int DyeMoveGet();
static void DyeMoveSet(int v);
static void DyeGeoSet(int i, int val);
static void DyeHiddenNoteRefresh();       // 設定頁開著時更新紅字提示
static const wchar_t* DyeHiddenNote();   // 設定頁最上面的紅字提示 (小幫手被暫時隱藏時)
static void DyeKeysChanged();      // 按鍵變更後更新小幫手的狀態文字
static void DyeHideForSettings();  // 設定視窗開啟期間隱藏小幫手
static void DyeShowAfterSettings();

// 非監控頁的設定值 (視窗上的內容 / 開啟或上次套用時的基準值)
struct SetVals {
    bool borderless, lock, hideTb, clip, clipBl, tip, cpuEnabled, eco, autoStart, autoUpd;
    int lockStyle, margin, cpuPrio, gpuPrio, ioPrio, mode, ratio, dbl, lang, updHours;
    unsigned long long aff;
    int dyeKey[4];
    int dyeBlock, dyeMove, dyeGeo[6];
};

// 染色小幫手頁的控制項
enum { SD_D_KEY0 = 7600, SD_D_KEY1, SD_D_KEY2, SD_D_KEY3, SD_D_RESET, SD_D_BLOCK, SD_D_MOVE, SD_D_GEO0, SD_D_GEO1, SD_D_GEO2, SD_D_GEO3, SD_D_GEO4, SD_D_GEO5, SD_D_HIDENOTE, SD_D_GEORESET, SD_D_GEOEDIT };

struct SetCtx : MonDlgCtx {
    SetVals base;                 // 開啟 / 上次套用時的值：只有和它不同的項目才會被套用，不會蓋掉在視窗外 (選單、連點圖示) 做的變更
    OvSettings monBase;           // 監控頁：開啟 / 上次套用時的值
    int page;
    int imgSel;                   // 圖片置頂頁：目前選擇的組別 (0 ~ 9)
    int mirSel;                   // 畫面鏡像頁：目前選擇的組別 (0 ~ 9)
    HBRUSH imgSw;                 // 圖片置頂頁：自訂顏色的色塊預覽用的筆刷
    HBRUSH noteSw[3];             // 圖片置頂頁 (文字便利貼)：背景色 / 文字色 / 邊框顏色的色塊預覽用的筆刷
    HBRUSH magSw;                 // 放大鏡頁：十字準線顏色的色塊預覽用的筆刷
    int tmrSel, tmrTab;           // 倒數/計時器頁：目前選擇的計時器 (0 ~ 4) 與標籤頁 (0 = 基本，1 = 結束通知，2 = 音效)
    HBRUSH tmSw[4];               // 倒數/計時器頁：訊息的文字 / 外框 / 背景顏色、時鐘秒針顏色的色塊預覽用的筆刷
    std::vector<std::pair<std::wstring, std::wstring> > voices;   // 系統上的 SAPI 語音 (代碼, 名稱)
    bool reopen;                  // 變更語言後重新建立視窗
    bool hasPos;                  // 重新建立時沿用原本的位置
    POINT pos;
    bool keep;                                   // 這次是重新建立視窗：保留各頁選擇的組別與暫存值
    std::vector<std::wstring> shown;             // 需按「套用」的控制項：載入 / 上次套用時顯示的內容
    std::vector<std::pair<int, std::wstring> > carry;   // 重新建立視窗時要帶過去的未套用內容 (索引, 內容)
    std::vector<std::pair<WORD, int> > pageOf;   // 控制項 -> 所屬頁面 (-1 = 每頁都顯示)
    HFONT font;                   // 診斷記錄用的等寬字型
    HFONT linkFont;               // 連結用的底線字型
    bool paused;
    std::wstring lastLog;
};

// CPU 親和性清單顯示的遮罩：設定檔尚未設定時，顯示遊戲目前的實際值 (遊戲沒有執行時顯示全部核心)
static unsigned long long DialogAffMask() {
    unsigned long long m = g_cfgAffMask;
    if (m == 0) {
        std::vector<DWORD> pids = GetClientPids();
        if (!pids.empty()) {
            HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[0]);
            if (h) {
                DWORD_PTR pm = 0, sm = 0;
                if (GetProcessAffinityMask(h, &pm, &sm)) m = (unsigned long long)pm;
                CloseHandle(h);
            }
        }
    }
    m &= (unsigned long long)g_maskAll;
    if (m == 0) m = (unsigned long long)g_maskAll;
    return m;
}

static SetVals CaptureSetVals() {
    SetVals v;
    v.borderless = g_borderless;
    v.autoStart = g_autoStart;
    v.autoUpd = g_autoUpdate;
    v.updHours = g_updHours;
    v.lock = g_locked;
    v.hideTb = g_hideTaskbar;
    v.clip = g_mouseClip;
    v.clipBl = g_mouseClipBorderless;
    v.tip = g_showTip;
    v.cpuEnabled = g_cpuEnabled;
    v.eco = g_eco;
    v.lockStyle = g_lockStyle;
    v.margin = g_mouseClipMargin;
    v.cpuPrio = g_cfgCpuPrio;
    v.gpuPrio = g_cfgGpuPrio;
    v.ioPrio = g_cfgIoPrio;
    v.mode = g_mode;
    v.ratio = g_ratio;
    v.dbl = g_dblAction;
    v.lang = g_langSetting;
    v.aff = DialogAffMask();
    for (int i = 0; i < 4; ++i) v.dyeKey[i] = g_dyeKey[i];
    v.dyeBlock = g_dyeKeyBlock;
    v.dyeMove = DyeMoveGet();
    DyeGeoGet(v.dyeGeo);
    return v;
}

// 選取下拉選單中資料值為 value 的項目；沒有這個值時 (例如 ini 設成選單沒有的值) 多加一個項目保留原值
static void ComboSelectValue(HWND dlg, int id, int value, const std::wstring& labelIfMissing) {
    HWND cb = GetDlgItem(dlg, id);
    int n = (int)SendMessageW(cb, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < n; ++i) {
        if ((int)SendMessageW(cb, CB_GETITEMDATA, (WPARAM)i, 0) == value) {
            SendMessageW(cb, CB_SETCURSEL, (WPARAM)i, 0);
            return;
        }
    }
    ComboAdd(dlg, id, labelIfMissing.c_str(), value);
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)n, 0);
}

static void AffListSet(HWND lv, unsigned long long mask) {
    int n = (int)SendMessageW(lv, LVM_GETITEMCOUNT, 0, 0);
    for (int r = 0; r < n; ++r) {
        LVITEMW it;
        ZeroMemory(&it, sizeof(it));
        it.mask = LVIF_PARAM;
        it.iItem = r;
        if (!SendMessageW(lv, LVM_GETITEMW, 0, (LPARAM)&it)) continue;
        ListView_SetCheckState(lv, r, ((mask >> it.lParam) & 1) ? TRUE : FALSE);
    }
}

static unsigned long long AffListGet(HWND lv) {
    unsigned long long mask = 0;
    int n = (int)SendMessageW(lv, LVM_GETITEMCOUNT, 0, 0);
    for (int r = 0; r < n; ++r) {
        LVITEMW it;
        ZeroMemory(&it, sizeof(it));
        it.mask = LVIF_PARAM;
        it.iItem = r;
        if (!SendMessageW(lv, LVM_GETITEMW, 0, (LPARAM)&it)) continue;
        if (ListView_GetCheckState(lv, r)) mask |= (1ULL << it.lParam);
    }
    return mask;
}

// 把設定值顯示到視窗上
static void LoadSetVals(HWND dlg, const SetVals& v) {
    DlgSetChecked(dlg, SD_W_BORDERLESS, v.borderless);
    DlgSetChecked(dlg, SD_W_LOCK, v.lock);
    DlgSetChecked(dlg, SD_W_HIDETB, v.hideTb);
    DlgSetChecked(dlg, SD_W_CLIP, v.clip);
    DlgSetChecked(dlg, SD_W_CLIPBL, v.clipBl);
    ComboSelectValue(dlg, SD_W_LOCKSTYLE, v.lockStyle, L"?");
    SetDlgItemInt(dlg, SD_W_MARGIN, (UINT)v.margin, FALSE);
    ComboSelectValue(dlg, SD_P_CPU, v.cpuPrio, T(S_PRIO_UNSET));
    ComboSelectValue(dlg, SD_P_GPU, v.gpuPrio, T(S_PRIO_UNSET));
    ComboSelectValue(dlg, SD_P_IO, v.ioPrio, T(S_PRIO_UNSET));
    AffListSet(GetDlgItem(dlg, SD_P_AFF), v.aff);
    DlgSetChecked(dlg, SD_P_TIP, v.tip);
    DlgSetChecked(dlg, SD_C_ENABLE, v.cpuEnabled);
    DlgSetChecked(dlg, SD_C_ECO, v.eco);
    ComboSelectValue(dlg, SD_C_COND, v.mode, L"?");
    ComboSelectValue(dlg, SD_C_RATIO, v.ratio, ComboLabel(1, v.ratio));
    ComboSelectValue(dlg, SD_O_DBL, v.dbl, L"?");
    DlgSetChecked(dlg, SD_O_AUTOSTART, v.autoStart);
    DlgSetChecked(dlg, SD_O_AUTOUPD, v.autoUpd);
    ComboSelectValue(dlg, SD_O_UPDFREQ, v.updHours, L"?");
    ComboSelectValue(dlg, SD_O_LANG, v.lang, L"?");
    for (int i = 0; i < 4; ++i) ComboSelectValue(dlg, SD_D_KEY0 + i, v.dyeKey[i], DyeKeyName(v.dyeKey[i]));
    DlgSetChecked(dlg, SD_D_BLOCK, v.dyeBlock != 0);
    ComboSelectValue(dlg, SD_D_MOVE, v.dyeMove, L"?");
    for (int i = 0; i < 6; ++i) SetDlgItemInt(dlg, SD_D_GEO0 + i, (UINT)v.dyeGeo[i], TRUE);
}

// 讀取視窗上的設定值 (讀不到的項目沿用基準值)
static void ReadSetVals(HWND dlg, const SetVals& base, SetVals& w) {
    w = base;
    w.borderless = DlgChecked(dlg, SD_W_BORDERLESS);
    w.lock = DlgChecked(dlg, SD_W_LOCK);
    w.hideTb = DlgChecked(dlg, SD_W_HIDETB);
    w.clip = DlgChecked(dlg, SD_W_CLIP);
    w.clipBl = DlgChecked(dlg, SD_W_CLIPBL);
    w.lockStyle = ComboValue(dlg, SD_W_LOCKSTYLE, base.lockStyle);
    BOOL ok = FALSE;
    UINT m = GetDlgItemInt(dlg, SD_W_MARGIN, &ok, FALSE);
    w.margin = ok ? (int)std::min<UINT>(m, 200) : base.margin;
    w.cpuPrio = ComboValue(dlg, SD_P_CPU, base.cpuPrio);
    w.gpuPrio = ComboValue(dlg, SD_P_GPU, base.gpuPrio);
    w.ioPrio = ComboValue(dlg, SD_P_IO, base.ioPrio);
    w.aff = AffListGet(GetDlgItem(dlg, SD_P_AFF));
    w.tip = DlgChecked(dlg, SD_P_TIP);
    w.cpuEnabled = DlgChecked(dlg, SD_C_ENABLE);
    w.eco = DlgChecked(dlg, SD_C_ECO);
    w.mode = ComboValue(dlg, SD_C_COND, base.mode);
    w.ratio = ComboValue(dlg, SD_C_RATIO, base.ratio);
    w.dbl = ComboValue(dlg, SD_O_DBL, base.dbl);
    w.autoStart = DlgChecked(dlg, SD_O_AUTOSTART);
    w.autoUpd = DlgChecked(dlg, SD_O_AUTOUPD);
    w.updHours = ComboValue(dlg, SD_O_UPDFREQ, base.updHours);
    w.lang = ComboValue(dlg, SD_O_LANG, base.lang);
    for (int i = 0; i < 4; ++i) w.dyeKey[i] = ComboValue(dlg, SD_D_KEY0 + i, base.dyeKey[i]);
    w.dyeBlock = DlgChecked(dlg, SD_D_BLOCK) ? 1 : 0;
    w.dyeMove = ComboValue(dlg, SD_D_MOVE, base.dyeMove);
    for (int i = 0; i < 6; ++i) {
        BOOL ok = FALSE;
        int g = (int)GetDlgItemInt(dlg, SD_D_GEO0 + i, &ok, TRUE);
        w.dyeGeo[i] = ok ? std::min(std::max(g, kDyeGeoLo[i]), kDyeGeoHi[i]) : base.dyeGeo[i];
    }
}

// 套用非監控頁的設定：只處理和基準值 (b) 不同、而且和目前實際狀態不同的項目，直接沿用選單的處理流程。
// 回傳是否變更了語言。
static bool CommitSetVals(const SetVals& w, const SetVals& b) {
    // --- 遊戲視窗 ---
    if (w.lockStyle != b.lockStyle && w.lockStyle != g_lockStyle) {
        bool redo = g_locked && !GetGameWindows().empty();
        if (redo) HandleCommand(ID_LOCK);   // 先用舊的方式解除鎖定
        g_lockStyle = w.lockStyle;
        SaveInt(L"LockStyle", g_lockStyle);
        if (redo && !g_locked) HandleCommand(ID_LOCK);   // 再用新的方式鎖定
    }
    bool lockChange = (w.lock != b.lock && w.lock != g_locked);
    if (lockChange && !w.lock) HandleCommand(ID_LOCK);
    if (w.borderless != b.borderless && w.borderless != g_borderless) HandleCommand(ID_TOGGLE);
    if (lockChange && w.lock) HandleCommand(ID_LOCK);
    if (w.hideTb != b.hideTb && w.hideTb != g_hideTaskbar) HandleCommand(ID_HIDE_TASKBAR);
    bool clipOpt = false;
    if (w.margin != b.margin && w.margin != g_mouseClipMargin) {
        g_mouseClipMargin = w.margin;
        SaveInt(L"MouseClipMargin", g_mouseClipMargin);
        clipOpt = true;
    }
    if (w.clipBl != b.clipBl && w.clipBl != g_mouseClipBorderless) {
        g_mouseClipBorderless = w.clipBl;
        SaveInt(L"MouseClipBorderless", g_mouseClipBorderless ? 1 : 0);
        clipOpt = true;
    }
    if (w.clip != b.clip && w.clip != g_mouseClip) HandleCommand(ID_MOUSE_CLIP);
    else if (clipOpt && g_mouseClip) UpdateMouseClip();
    // --- 優先權 / 親和性 ---
    if (w.cpuPrio != b.cpuPrio && w.cpuPrio >= 1 && w.cpuPrio <= 6) HandleCommand(ID_PRIO_CPU_BASE + w.cpuPrio);
    if (w.gpuPrio != b.gpuPrio && w.gpuPrio >= 1 && w.gpuPrio <= 6) HandleCommand(ID_GPU_BASE + w.gpuPrio);
    if (w.ioPrio != b.ioPrio && w.ioPrio >= 1 && w.ioPrio <= 4) HandleCommand(ID_IO_BASE + w.ioPrio);
    if (w.aff != b.aff) {
        if (w.aff == 0) Notify(T(S_NEED_ONE_CORE));
        else SetAffMask(w.aff & (unsigned long long)g_maskAll);
    }
    if (w.tip != b.tip && w.tip != g_showTip) HandleCommand(ID_SHOWTIP);
    // --- CPU 限制 ---
    if (w.cpuEnabled != b.cpuEnabled && w.cpuEnabled != g_cpuEnabled) HandleCommand(ID_CPU_ENABLE);
    if (w.eco != b.eco && w.eco != g_eco) HandleCommand(ID_ECO);
    if (w.mode != b.mode && w.mode >= 1 && w.mode <= 3 && w.mode != g_mode) SetMode(w.mode);
    if (w.ratio != b.ratio && w.ratio >= 1 && w.ratio <= 99 && w.ratio != g_ratio) {
        g_ratio = w.ratio;
        SaveInt(L"Ratio", w.ratio);
        WakeEngine();
    }
    // --- 染色小幫手 ---
    bool keyChanged = false;
    for (int i = 0; i < 4; ++i) {
        if (w.dyeKey[i] == b.dyeKey[i] || w.dyeKey[i] == g_dyeKey[i]) continue;
        g_dyeKey[i] = w.dyeKey[i];
        SaveInt(kDyeKeyIni[i], g_dyeKey[i]);
        keyChanged = true;
    }
    if (keyChanged) DyeKeysChanged();
    if (w.dyeBlock != b.dyeBlock && w.dyeBlock != g_dyeKeyBlock) {
        g_dyeKeyBlock = w.dyeBlock;
        SaveInt(L"DyeKeyBlock", g_dyeKeyBlock);
        ZeroMemory(g_dyeKeyEat, sizeof(g_dyeKeyEat));
    }
    if (w.dyeMove != b.dyeMove && w.dyeMove >= 0 && w.dyeMove <= 1 && w.dyeMove != DyeMoveGet()) {
        DyeMoveSet(w.dyeMove);
        SaveInt(L"DyeMoveMode", w.dyeMove);
    }
    for (int i = 0; i < 6; ++i) {
        int cur[6];
        DyeGeoGet(cur);
        if (w.dyeGeo[i] == b.dyeGeo[i] || w.dyeGeo[i] == cur[i]) continue;
        DyeGeoSet(i, w.dyeGeo[i]);
        SaveInt(kDyeGeoIni[i], w.dyeGeo[i]);
    }
    // --- 其他 ---
    if (w.dbl != b.dbl && w.dbl >= 0 && w.dbl <= 10 && w.dbl != g_dblAction) HandleCommand(ID_DBL_BASE + w.dbl);
    if (w.autoUpd != b.autoUpd && w.autoUpd != g_autoUpdate) {
        g_autoUpdate = w.autoUpd;
        SaveInt(L"AutoUpdate", g_autoUpdate ? 1 : 0);
    }
    if (w.updHours != b.updHours && w.updHours != g_updHours && UpdHoursValid(w.updHours)) {
        g_updHours = w.updHours;
        SaveInt(L"UpdateHours", g_updHours);
        SetTimer(g_hWnd, TIMER_UPDATE, UpdEveryMs(), NULL);   // 新的間隔從現在起算
    }
    if (w.autoStart != b.autoStart && w.autoStart != g_autoStart) {
        if (AutoStartApply(w.autoStart)) {
            g_autoStart = w.autoStart;
            SaveInt(L"AutoStart", g_autoStart ? 1 : 0);
        } else {
            MessageBoxW(g_setDlg, T(S_AUTOSTART_FAIL), L"Mabinogi Client Manager", MB_OK | MB_ICONWARNING);
        }
    }
    bool langChanged = false;
    if (w.lang != b.lang && w.lang >= UL_AUTO && w.lang <= UL_KO && w.lang != g_langSetting) {
        HandleCommand(ID_LANG_BASE + w.lang);
        langChanged = true;
    }
    return langChanged;
}

// 監控設定是否有變 (位置不算：位置由拖曳決定，不在視窗上編輯)
static bool OvEqual(const OvSettings& a, const OvSettings& b) {
    return a.cpu == b.cpu && a.cpuPct == b.cpuPct && a.cpuGhz == b.cpuGhz && a.ram == b.ram && a.ramPct == b.ramPct && a.ramMb == b.ramMb &&
           a.gpu == b.gpu && a.vram == b.vram && a.vramPct == b.vramPct && a.vramMb == b.vramMb && a.fps == b.fps && a.latency == b.latency &&
           a.enabled == b.enabled && a.fgOnly == b.fgOnly && a.locked == b.locked && a.lockNoBg == b.lockNoBg &&
           a.layout == b.layout && a.limitStyle == b.limitStyle && a.intervalMs == b.intervalMs && a.fontSize == b.fontSize && a.opacity == b.opacity &&
           a.cpuMethod == b.cpuMethod && a.latMethod == b.latMethod && a.textColor == b.textColor && a.outlineColor == b.outlineColor &&
           a.bgColor == b.bgColor && a.separator == b.separator && a.order == b.order;
}

// 套用期間暫時停用設定視窗：避免提示視窗 (例如「遊戲未啟動」) 開著時又按到「套用」
struct DlgDisable {
    HWND h;
    explicit DlgDisable(HWND d) : h(d) { EnableWindow(h, FALSE); }
    ~DlgDisable() { EnableWindow(h, TRUE); }
};

// 套用視窗上的所有設定。save = true (按「確定」) 時，監控設定也寫入 ini。
// 回傳 false = 內容有誤 (已提示)，視窗維持開啟。
// ---- 需按「套用」的控制項：比對 / 帶過未套用的內容 (語言除外，以選單選的為準) ----
enum { SK_CHECK, SK_COMBO, SK_TEXT, SK_AFF, SK_ORDER };
struct StagedCtl { int id, kind; };
static const StagedCtl kStaged[] = {
    { SD_W_BORDERLESS, SK_CHECK }, { SD_W_LOCK, SK_CHECK }, { SD_W_LOCKSTYLE, SK_COMBO }, { SD_W_HIDETB, SK_CHECK },
    { SD_W_CLIP, SK_CHECK }, { SD_W_MARGIN, SK_TEXT }, { SD_W_CLIPBL, SK_CHECK },
    { SD_P_CPU, SK_COMBO }, { SD_P_GPU, SK_COMBO }, { SD_P_IO, SK_COMBO }, { SD_P_AFF, SK_AFF }, { SD_P_TIP, SK_CHECK },
    { SD_C_ENABLE, SK_CHECK }, { SD_C_ECO, SK_CHECK }, { SD_C_COND, SK_COMBO }, { SD_C_RATIO, SK_COMBO },
    { SD_O_DBL, SK_COMBO }, { SD_O_AUTOSTART, SK_CHECK }, { SD_O_AUTOUPD, SK_CHECK }, { SD_O_UPDFREQ, SK_COMBO },
    { SD_D_KEY0, SK_COMBO }, { SD_D_KEY1, SK_COMBO }, { SD_D_KEY2, SK_COMBO }, { SD_D_KEY3, SK_COMBO },
    { SD_D_BLOCK, SK_CHECK }, { SD_D_MOVE, SK_COMBO },
    { SD_D_GEO0, SK_TEXT }, { SD_D_GEO1, SK_TEXT }, { SD_D_GEO2, SK_TEXT }, { SD_D_GEO3, SK_TEXT }, { SD_D_GEO4, SK_TEXT }, { SD_D_GEO5, SK_TEXT },
    { MD_ENABLE, SK_CHECK }, { MD_CPU, SK_CHECK }, { MD_CPU_PCT, SK_CHECK }, { MD_CPU_ACT, SK_CHECK },
    { MD_RAM, SK_CHECK }, { MD_RAM_PCT, SK_CHECK }, { MD_RAM_ACT, SK_CHECK }, { MD_GPU, SK_CHECK },
    { MD_VRAM, SK_CHECK }, { MD_VRAM_PCT, SK_CHECK }, { MD_VRAM_ACT, SK_CHECK }, { MD_FPS, SK_CHECK }, { MD_LAT, SK_CHECK },
    { MD_ORDER, SK_ORDER }, { MD_LAYOUT, SK_COMBO }, { MD_SEP, SK_TEXT }, { MD_INTERVAL, SK_COMBO },
    { MD_LIMSTYLE, SK_COMBO }, { MD_METHOD, SK_COMBO }, { MD_LATMETHOD, SK_COMBO }, { MD_FONT, SK_COMBO },
    { MD_TEXTCOLOR, SK_TEXT }, { MD_OUTLINE, SK_TEXT }, { MD_OPACITY, SK_COMBO }, { MD_BGCOLOR, SK_TEXT },
    { MD_LOCKNOBG, SK_CHECK }, { MD_FGONLY, SK_CHECK }, { MD_LOCK, SK_CHECK },
};
static const int kStagedCount = (int)(sizeof(kStaged) / sizeof(kStaged[0]));

static std::wstring StagedGet(HWND dlg, const StagedCtl& s) {
    switch (s.kind) {
    case SK_CHECK: return DlgChecked(dlg, s.id) ? L"1" : L"0";
    case SK_COMBO: return std::to_wstring(ComboValue(dlg, s.id, -1));
    case SK_AFF: return std::to_wstring(AffListGet(GetDlgItem(dlg, s.id)));
    case SK_ORDER: {
        std::wstring r;
        int n = (int)SendDlgItemMessageW(dlg, s.id, LB_GETCOUNT, 0, 0);
        for (int i = 0; i < n; ++i) r += (wchar_t)(L'0' + (int)SendDlgItemMessageW(dlg, s.id, LB_GETITEMDATA, (WPARAM)i, 0));
        return r;
    }
    }
    wchar_t buf[64];
    buf[0] = 0;
    GetDlgItemTextW(dlg, s.id, buf, 64);
    return buf;
}

static void StagedPut(HWND dlg, const StagedCtl& s, const std::wstring& v) {
    switch (s.kind) {
    case SK_CHECK: DlgSetChecked(dlg, s.id, v == L"1"); break;
    case SK_COMBO: {
        int n = _wtoi(v.c_str());
        ComboSelectValue(dlg, s.id, n, s.id == SD_C_RATIO ? ComboLabel(1, n).c_str() : L"?");
        break;
    }
    case SK_AFF: AffListSet(GetDlgItem(dlg, s.id), wcstoull(v.c_str(), NULL, 10)); break;
    case SK_ORDER:
        SendDlgItemMessageW(dlg, s.id, LB_RESETCONTENT, 0, 0);
        for (size_t i = 0; i < v.size(); ++i) {
            int item = v[i] - L'0';
            LRESULT idx = SendDlgItemMessageW(dlg, s.id, LB_ADDSTRING, 0, (LPARAM)kOvItemNames[item]);
            SendDlgItemMessageW(dlg, s.id, LB_SETITEMDATA, (WPARAM)idx, (LPARAM)item);
        }
        break;
    default: SetDlgItemTextW(dlg, s.id, v.c_str()); break;
    }
}

static std::vector<std::wstring> StagedSnapshot(HWND dlg) {
    std::vector<std::wstring> v;
    for (int i = 0; i < kStagedCount; ++i) v.push_back(StagedGet(dlg, kStaged[i]));
    return v;
}

// 視窗載入完成後：記下顯示的內容，再放回重新建立前尚未套用的內容
static void StagedRestore(HWND dlg, SetCtx* c) {
    c->shown = StagedSnapshot(dlg);
    for (size_t i = 0; i < c->carry.size(); ++i) StagedPut(dlg, kStaged[c->carry[i].first], c->carry[i].second);
    c->carry.clear();
    EnableWindow(GetDlgItem(dlg, MD_SEP), ComboValue(dlg, MD_LAYOUT, 0) == 1);
}

static void SelectPage(HWND dlg, SetCtx* c, int page);

static bool CommitSettings(HWND dlg, SetCtx* c, bool* langChanged) {
    *langChanged = false;
    OvSettings ms;
    if (!ReadMonDlg(dlg, ms)) return false;
    SetVals want;
    ReadSetVals(dlg, c->base, want);
    for (int i = 0; i < 4; ++i) {
        for (int j = i + 1; j < 4; ++j) {
            if (want.dyeKey[i] != want.dyeKey[j]) continue;
            SelectPage(dlg, c, SP_DYE);
            MessageBoxW(dlg, T(S_DYE_KEYDUP), T(S_M_DYE), MB_OK | MB_ICONWARNING);
            return false;
        }
    }
    DlgDisable guard(dlg);
    if (!OvEqual(ms, c->monBase)) {
        ApplyOvSettings(ms);
        OverlayRefresh();   // 立即變更監控畫面，尚未寫入 ini
        c->monBase = ms;
    }
    SaveOverlaySettings();
    *langChanged = CommitSetVals(want, c->base);
    c->base = CaptureSetVals();
    LoadSetVals(dlg, c->base);
    c->shown = StagedSnapshot(dlg);
    c->before = CaptureOv();   // 已套用的內容：之後按「取消」回復到這裡
    ImgStageCommit();
    TmrStageCommit();
    MirStageCommit();
    MagSaveAll();
    MkSaveAll();
    g_magBack = g_mag;
    g_mkBack = g_mk;
    return true;
}

