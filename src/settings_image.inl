// ClientManager 模組：設定視窗：圖片置頂頁
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  圖片置頂頁：此頁的變更即時預覽，按「套用 / 確定」才寫入 ini，按「取消」還原 (見 ImgStageBegin)；
//  圖片被拖曳 / 縮放 / 方向鍵微調後，ImgNotifyDlg 會通知這裡更新位置與大小欄位
// ---------------------------------------------------------------------------
// 層級的下拉選單：依目前的組數重建 (1 ~ 組數)
static void ImgPageFillZ(HWND dlg) {
    SendDlgItemMessageW(dlg, SD_I_Z, CB_RESETCONTENT, 0, 0);
    for (int k = 0; k < g_imgCount; ++k) {
        wchar_t b[16];
        wsprintfW(b, L"%d", k + 1);
        ComboAdd(dlg, SD_I_Z, b, k);
    }
}

static void ImgPageFillSel(HWND dlg, SetCtx* c) {
    if (c->imgSel >= g_imgCount) c->imgSel = g_imgCount - 1;
    HWND cb = GetDlgItem(dlg, SD_I_SEL);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    for (int k = 0; k < g_imgCount; ++k) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUPN), k + 1);
        std::wstring s = b;
        if (!g_img[k].name.empty()) {
            s += L" - ";
            s += g_img[k].name;
        }
        ComboAdd(dlg, SD_I_SEL, s.c_str(), k);
    }
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)c->imgSel, 0);
}

// 只在內容不同時才更新欄位，避免打斷使用者正在輸入的欄位
static void ImgSetEditInt(HWND dlg, int id, int v, bool isSigned) {
    BOOL ok = FALSE;
    int cur = (int)GetDlgItemInt(dlg, id, &ok, isSigned ? TRUE : FALSE);
    if (ok && cur == v) return;
    SetDlgItemInt(dlg, id, (UINT)v, isSigned ? TRUE : FALSE);
}

static void ImgSetEditText(HWND dlg, int id, const std::wstring& s) {
    wchar_t b[1100];
    b[0] = 0;
    GetDlgItemTextW(dlg, id, b, 1100);
    if (s == b) return;
    SetDlgItemTextW(dlg, id, s.c_str());
}

static void ImgPageLoadGeom(HWND dlg, SetCtx* c) {
    int i = c->imgSel;
    bool known = ImgProbe(i);   // 沒有載入時 (沒啟用 / 總開關關閉) 也探測圖片大小，縮放與寬 / 高欄位照樣可以設定
    const ImgGroup& g = g_img[i];
    int dw, dh;
    ImgDispSize(i, &dw, &dh);
    ImgSetEditInt(dlg, SD_I_OPACITY, g.opacity, false);
    ImgSetEditInt(dlg, SD_I_SCALE, g.scale, false);
    ImgSetEditInt(dlg, SD_I_X, g.x, true);
    ImgSetEditInt(dlg, SD_I_Y, g.y, true);
    ImgSetEditInt(dlg, SD_I_W, dw, false);
    ImgSetEditInt(dlg, SD_I_H, dh, false);
    EnableWindow(GetDlgItem(dlg, SD_I_SCALE), known && g.keepRatio);   // 不等比例時，改用寬 / 高欄位
    DlgSetChecked(dlg, SD_I_KEEPRATIO, g.keepRatio);
    EnableWindow(GetDlgItem(dlg, SD_I_KEEPRATIO), known);
    EnableWindow(GetDlgItem(dlg, SD_I_W), known);
    EnableWindow(GetDlgItem(dlg, SD_I_H), known);
}

// 自訂顏色的色塊預覽：隨輸入即時更新，格式不對時顯示灰色
// 依輸入框的 16 進位色碼更新旁邊的色塊
static void UpdateColorSwatch(HWND dlg, int editId, int swatchId, HBRUSH* brush) {
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, editId, b, 32);
    bool ok = false;
    unsigned int v = ParseHexColor(b, 0, &ok);
    COLORREF col = ok ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (*brush) DeleteObject(*brush);
    *brush = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, swatchId), NULL, TRUE);
}

static void ImgUpdateSwatch(HWND dlg, SetCtx* c) { UpdateColorSwatch(dlg, SD_I_COLOR, SD_I_COLORSW, &c->imgSw); }

// 隨機的淡色系顏色 (色相隨機、低飽和、高亮度)，回傳 0xRRGGBB
static unsigned int NoteRandomPastel() {
    static bool seeded = false;
    if (!seeded) {
        srand((unsigned int)GetTickCount64() ^ (unsigned int)(UINT_PTR)&seeded);
        seeded = true;
    }
    double h = (double)(rand() % 360), sat = 0.40 + (rand() % 21) / 100.0, lum = 0.82 + (rand() % 9) / 100.0;
    double c = (1.0 - std::fabs(2.0 * lum - 1.0)) * sat;
    double hp = h / 60.0;
    double x = c * (1.0 - std::fabs(std::fmod(hp, 2.0) - 1.0));
    double r1 = 0, g1 = 0, b1 = 0;
    if (hp < 1) { r1 = c; g1 = x; }
    else if (hp < 2) { r1 = x; g1 = c; }
    else if (hp < 3) { g1 = c; b1 = x; }
    else if (hp < 4) { g1 = x; b1 = c; }
    else if (hp < 5) { r1 = x; b1 = c; }
    else { r1 = c; b1 = x; }
    double m = lum - c / 2.0;
    unsigned int r = (unsigned int)std::floor((r1 + m) * 255.0 + 0.5), g = (unsigned int)std::floor((g1 + m) * 255.0 + 0.5), b = (unsigned int)std::floor((b1 + m) * 255.0 + 0.5);
    return (r << 16) | (g << 8) | b;
}

// 文字便利貼的色塊預覽 (背景色 / 文字色 / 邊框顏色)：隨輸入即時更新，格式不對時顯示灰色；邊框顏色空白 = 自動，顯示實際使用的顏色
static void ImgUpdateNoteSwatches(HWND dlg, SetCtx* c) {
    static const int edits[3] = { SD_I_NBG, SD_I_NFG, SD_I_NBCOLOR };
    static const int sws[3] = { SD_I_NBGSW, SD_I_NFGSW, SD_I_NBCSW };
    for (int k = 0; k < 3; ++k) {
        wchar_t b[32];
        b[0] = 0;
        GetDlgItemTextW(dlg, edits[k], b, 32);
        bool ok = false;
        unsigned int v = ParseHexColor(b, 0, &ok);
        COLORREF col = RGB(200, 200, 200);
        if (ok) col = RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
        else if (k == 2 && b[0] == 0) {
            unsigned int a = NoteBorderRgb(g_img[c->imgSel]);
            col = RGB((a >> 16) & 0xFF, (a >> 8) & 0xFF, a & 0xFF);
        }
        if (c->noteSw[k]) DeleteObject(c->noteSw[k]);
        c->noteSw[k] = CreateSolidBrush(col);
        InvalidateRect(GetDlgItem(dlg, sws[k]), NULL, TRUE);
    }
}

// 依目前組別的來源，顯示圖片專用或文字便利貼專用的欄位 (只在圖片置頂頁顯示時處理)
enum { SD_RES_MAG = 7950, SD_RES_MIR = 7951, SD_IMG_GROUP = 7952 };   // 排版時需要找到的群組框
static void NoteFitLayout(HWND dlg);

static void ImgPageApplySource(HWND dlg, SetCtx* c) {
    if (c->page != SP_IMG) return;
    SdScrollHold hold;
    int src = g_img[c->imgSel].source;
    bool note = (src == 4);
    static const int imgOnly[] = { SD_I_SCALE, SD_I_LSCALE, SD_I_KEEPRATIO, SD_I_FLIP, SD_I_ROT, SD_I_LROT, SD_I_GIFPAUSE, SD_I_GIFSPEED, SD_I_LGIF };
    static const int rulerOnly[] = { SD_I_COLOR, SD_I_COLORSW, SD_I_LHASH };   // 顏色只有內建料理尺 (來源 0 ~ 2) 才顯示
    static const int noteOnly[] = { SD_I_NBG, SD_I_NBGSW, SD_I_NFG, SD_I_NFGSW, SD_I_NFONT, SD_I_NSIZE, SD_I_NWRAP, SD_I_NBORDER,
                                    SD_I_NBWIDTH, SD_I_NBCOLOR, SD_I_NBCSW, SD_I_NL1, SD_I_NL2, SD_I_NL3, SD_I_NL4, SD_I_NL5,
                                    SD_I_NL6, SD_I_NL7, SD_I_NL8, SD_I_NRAND };
    for (size_t k = 0; k < sizeof(imgOnly) / sizeof(imgOnly[0]); ++k) {
        HWND h = GetDlgItem(dlg, imgOnly[k]);
        if (h) ShowWindow(h, note ? SW_HIDE : SW_SHOWNA);
    }
    for (size_t k = 0; k < sizeof(rulerOnly) / sizeof(rulerOnly[0]); ++k) {
        HWND h = GetDlgItem(dlg, rulerOnly[k]);
        if (h) ShowWindow(h, (src <= 2) ? SW_SHOWNA : SW_HIDE);
    }
    for (size_t k = 0; k < sizeof(noteOnly) / sizeof(noteOnly[0]); ++k) {
        HWND h = GetDlgItem(dlg, noteOnly[k]);
        if (h) ShowWindow(h, note ? SW_SHOWNA : SW_HIDE);
    }
    SetDlgItemTextW(dlg, SD_I_LPATH, note ? T(S_NOTE_PATH) : T(S_IMG_PATH));
    SetDlgItemTextW(dlg, SD_I_RESETSIZE, note ? T(S_NOTE_RESETSIZE) : T(S_IMG_RESETSIZE));
    // 圖片與便利貼共用的控制項，位置不同 (便利貼多了文字 / 背景 / 邊框，層級與重設往下排)；單位是對話框單位，第 k 列的 y 是 Lay::ImgRow(k)。
    // x 要加上頁面內容的位移 86 (見建立控制項處的 OX)
    struct Mv { int id, h, x, w, y, xNote, wNote, yNote; };
    const int aW = Lay::ImgColR - 80, noteW = 130 + 14 - 80;
    const Mv mv[] = {
        { SD_I_LOPACITY, Lay::ChkH, Lay::InX, 62, Lay::ImgRow(6), Lay::InX, 62, Lay::ImgRow(12) },
        { SD_I_OPACITY, Lay::ChkH, 80, aW, Lay::ImgRow(6), 80, noteW, Lay::ImgRow(12) },
        { SD_I_LOPHINT, Lay::ChkH, Lay::ImgColB, 36, Lay::ImgRow(6), Lay::ImgNoteB, 36, Lay::ImgRow(12) },
        { SD_I_LZ, Lay::ChkH, Lay::InX, 52, Lay::ImgRow(10), Lay::InX, 52, Lay::ImgRow(13) },
        { SD_I_Z, 120, 80, aW, Lay::ImgRow(10), 80, noteW, Lay::ImgRow(13) },
        { SD_I_LZH, Lay::ChkH, Lay::ImgColB, Lay::InR - Lay::ImgColB, Lay::ImgRow(10), Lay::ImgNoteB, Lay::InR - Lay::ImgNoteB, Lay::ImgRow(13) },
        { SD_I_FGONLY, Lay::ChkH, Lay::InX, Lay::InW, Lay::ImgRow(11), Lay::InX, Lay::InW, Lay::ImgRow(14) },
        { SD_I_RESETSIZE, Lay::BtnH, Lay::InX, 130, Lay::ImgRow(12), Lay::InX, 130, Lay::ImgRow(15) },
    };
    bool moved = false;
    for (size_t k = 0; k < sizeof(mv) / sizeof(mv[0]); ++k) {
        HWND h = GetDlgItem(dlg, mv[k].id);
        if (!h) continue;
        const int y = note ? mv[k].yNote : mv[k].y;
        RECT want;
        want.left = (note ? mv[k].xNote : mv[k].x) + 86;
        want.top = y;
        want.right = want.left + (note ? mv[k].wNote : mv[k].w);
        want.bottom = y + mv[k].h;
        MapDialogRect(dlg, &want);
        RECT cur;
        GetWindowRect(h, &cur);
        MapWindowPoints(NULL, dlg, (POINT*)&cur, 2);
        if (cur.left == want.left && cur.top == want.top && cur.right - cur.left == want.right - want.left) continue;
        SetWindowPos(h, NULL, want.left, want.top, want.right - want.left, want.bottom - want.top, SWP_NOZORDER | SWP_NOACTIVATE);
        moved = true;
    }
    // Tab 順序跟著畫面上的位置：便利貼的不透明度 / 層級 / 前景 / 重設排在邊框之後
    const int chain[] = { SD_I_OPACITY, SD_I_Z, SD_I_FGONLY, SD_I_RESETSIZE };
    const int after[] = { note ? SD_I_NL8 : SD_I_H, note ? SD_I_OPACITY : SD_I_GIFSPEED, SD_I_Z, SD_I_FGONLY };
    for (int k = 0; k < 4; ++k)
        SetWindowPos(GetDlgItem(dlg, chain[k]), GetDlgItem(dlg, after[k]), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOREDRAW);
    // 群組框高度：剛好包住最下面的重設按鈕 (便利貼的欄位較多，框較高)
    HWND grp = GetDlgItem(dlg, SD_IMG_GROUP);
    if (grp) {
        RECT want = { 0, Lay::ImgG, 0, (note ? Lay::ImgRow(15) : Lay::ImgRow(12)) + Lay::BtnH + Lay::BotPad };
        MapDialogRect(dlg, &want);
        RECT cur;
        GetWindowRect(grp, &cur);
        if (cur.bottom - cur.top != want.bottom - want.top) {
            SetWindowPos(grp, NULL, 0, 0, cur.right - cur.left, want.bottom - want.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            moved = true;
        }
    }
    if (moved) RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    NoteFitLayout(dlg);
}

static void ImgPageLoad(HWND dlg, SetCtx* c) {
    EnableWindow(GetDlgItem(dlg, SD_I_ADD), g_imgCount < kImgGroups);   // 新增 / 刪除：有上限、至少保留 1 組
    EnableWindow(GetDlgItem(dlg, SD_I_DEL), g_imgCount > 1);
    int i = c->imgSel;
    const ImgGroup& g = g_img[i];
    DlgSetChecked(dlg, SD_I_MASTER, g_imgMaster);
    ImgPageFillSel(dlg, c);
    DlgSetChecked(dlg, SD_I_ENABLE, g.enabled);
    DlgSetChecked(dlg, SD_I_LOCK, g.locked);
    ImgSetEditText(dlg, SD_I_NAME, g.name);
    ComboSelectValue(dlg, SD_I_SRC, g.source, L"?");
    ImgSetEditText(dlg, SD_I_PATH, g.source == 4 ? g.notePath : g.path);
    DlgSetChecked(dlg, SD_I_NWRAP, g.noteWrap);
    ImgSetEditText(dlg, SD_I_NBG, Hex6(g.noteBg));
    ImgSetEditText(dlg, SD_I_NFG, Hex6(g.noteFg));
    ImgSetEditText(dlg, SD_I_NBCOLOR, g.noteBorderAuto ? std::wstring() : Hex6(g.noteBorderC));
    {
        HWND cb = GetDlgItem(dlg, SD_I_NFONT);
        int idx = (int)SendMessageW(cb, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)g.noteFont.c_str());
        if (idx < 0) idx = (int)SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)g.noteFont.c_str());
        SendMessageW(cb, CB_SETCURSEL, (WPARAM)idx, 0);
    }
    ComboSelectValue(dlg, SD_I_NSIZE, g.noteFontPt, ComboLabel(0, g.noteFontPt));
    ComboSelectValue(dlg, SD_I_NBORDER, g.noteBorder, L"?");
    ComboSelectValue(dlg, SD_I_NBWIDTH, g.noteBorderW, L"?");
    ImgUpdateNoteSwatches(dlg, c);
    DlgSetChecked(dlg, SD_I_FLIP, g.flipH);
    ComboSelectValue(dlg, SD_I_ROT, g.rot, L"?");
    ComboSelectValue(dlg, SD_I_Z, g.z, L"?");
    DlgSetChecked(dlg, SD_I_FGONLY, g.fgOnly);
    DlgSetChecked(dlg, SD_I_GIFPAUSE, g.gifPaused);
    ComboSelectValue(dlg, SD_I_GIFSPEED, g.gifSpeed, ComboLabel(1, g.gifSpeed));
    ImgPageLoadGeom(dlg, c);
    // 白色 / 黑色時顯示實際使用的顏色 (只是顯示，不會寫入 RulerColor)；選回自訂顏色時恢復成使用者設定的值
    ImgSetEditText(dlg, SD_I_COLOR, Hex6(g.source == 0 ? 0xFFFFFFu : (g.source == 1 ? 0x000000u : g.rulerColor)));
    ImgUpdateSwatch(dlg, c);
    EnableWindow(GetDlgItem(dlg, SD_I_COLOR), g.source == 2);
    bool file = (g.source == 3 || g.source == 4);
    EnableWindow(GetDlgItem(dlg, SD_I_PATH), file);
    EnableWindow(GetDlgItem(dlg, SD_I_BROWSE), file);
    bool anim = (g.frames > 1) || (ImgProbe(c->imgSel) && g.source == 3 && g.probeFrames > 1 && ImgIsPlaceholder(g));   // GIF 設定只有動態圖片才能使用 (沒載入時用探測到的影格數)
    EnableWindow(GetDlgItem(dlg, SD_I_GIFPAUSE), anim);
    EnableWindow(GetDlgItem(dlg, SD_I_GIFSPEED), anim);
    ImgPageApplySource(dlg, c);
}

// 把輸入欄位的內容 (名稱 / 路徑 / 不透明度 / 縮放 / 位置 / 大小) 套用到目前選擇的組別；只處理和目前不同的欄位
static void ImgPageApplyEdits(HWND dlg, SetCtx* c) {
    int i = c->imgSel;
    ImgGroup& g = g_img[i];
    bool changed = false, nameChanged = false, pathChanged = false;
    wchar_t buf[1100];
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_I_NAME, buf, 41);
    if (g.name != buf) {
        g.name = buf;
        nameChanged = changed = true;
    }
    if (g.source == 3 || g.source == 4) {
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_PATH, buf, 1000);
        std::wstring p = buf;
        if (p.size() >= 2 && p.front() == L'"' && p.back() == L'"') p = p.substr(1, p.size() - 2);   // 貼上「複製為路徑」時會帶引號
        std::wstring& dst = (g.source == 4) ? g.notePath : g.path;
        if (p != dst) {
            static bool s_asking = false;   // 跳出詢問視窗時焦點會移動，避免重複觸發
            int sc = 100;
            bool apply = true;
            if (g.source == 3 && !p.empty() && !s_asking) {
                s_asking = true;
                apply = ImgConfirmLarge(dlg, i, p, &sc);
                s_asking = false;
            }
            if (!apply) {
                ImgSetEditText(dlg, SD_I_PATH, dst);   // 取消：還原成原本的路徑
            } else {
                dst = p;
                if (g.source == 3) {   // 換了一張圖片：不要沿用上一張的縮放比例
                    g.scale = sc;
                    g.scaleH = sc;
                }
                pathChanged = changed = true;
            }
        }
    }
    if (g.source == 4) {   // 文字便利貼：背景色 / 文字色 / 邊框顏色 (格式不對時還原；邊框顏色空白 = 自動)
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_NBG, buf, 16);
        bool cok = false;
        unsigned int cv = ParseHexColor(buf, g.noteBg, &cok);
        if (!cok) ImgSetEditText(dlg, SD_I_NBG, Hex6(g.noteBg));
        else if (cv != g.noteBg) {
            g.noteBg = cv;
            changed = true;
        }
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_NFG, buf, 16);
        cok = false;
        cv = ParseHexColor(buf, g.noteFg, &cok);
        if (!cok) ImgSetEditText(dlg, SD_I_NFG, Hex6(g.noteFg));
        else if (cv != g.noteFg) {
            g.noteFg = cv;
            changed = true;
        }
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_NBCOLOR, buf, 16);
        if (buf[0] == 0) {
            if (!g.noteBorderAuto) {
                g.noteBorderAuto = true;
                changed = true;
            }
        } else {
            cok = false;
            cv = ParseHexColor(buf, g.noteBorderC, &cok);
            if (!cok) {
                ImgSetEditText(dlg, SD_I_NBCOLOR, g.noteBorderAuto ? std::wstring() : Hex6(g.noteBorderC));
            } else if (g.noteBorderAuto || cv != g.noteBorderC) {
                g.noteBorderAuto = false;
                g.noteBorderC = cv;
                changed = true;
            }
        }
    }
    if (g.source == 2) {   // 自訂顏色：RRGGBB，格式不對時還原成目前的顏色
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_COLOR, buf, 16);
        bool cok = false;
        unsigned int cv = ParseHexColor(buf, g.rulerColor, &cok);
        if (!cok) {
            ImgSetEditText(dlg, SD_I_COLOR, Hex6(g.rulerColor));
        } else if (cv != g.rulerColor) {
            g.rulerColor = cv;
            changed = true;
        }
    }
    BOOL ok = FALSE;
    UINT ov = GetDlgItemInt(dlg, SD_I_OPACITY, &ok, FALSE);
    if (ok) {
        int o = (int)std::max<UINT>(5, std::min<UINT>(100, ov));
        if (o != g.opacity) {
            g.opacity = o;
            changed = true;
        }
    }
    if (g.source == 4) {   // 文字便利貼：寬 / 高各自獨立 (文字大小不變)
        UINT w = GetDlgItemInt(dlg, SD_I_W, &ok, FALSE);
        if (ok && (int)w != g.noteW) {
            g.noteW = (int)std::min<UINT>(w, 20000);
            changed = true;
        }
        UINT h = GetDlgItemInt(dlg, SD_I_H, &ok, FALSE);
        if (ok && (int)h != g.noteH) {
            g.noteH = (int)std::min<UINT>(h, 20000);
            changed = true;
        }
    } else if (ImgProbe(i)) {
        int dw, dh, bw, bh;
        ImgDispSize(i, &dw, &dh);
        ImgBaseSize(i, &bw, &bh);
        UINT sc = GetDlgItemInt(dlg, SD_I_SCALE, &ok, FALSE);
        if (g.keepRatio && ok && (int)sc != g.scale) {
            g.scale = (int)std::min<UINT>(sc, 100000);
            changed = true;
        } else {
            UINT w = GetDlgItemInt(dlg, SD_I_W, &ok, FALSE);
            if (ok && (int)w != dw) {
                g.scale = (int)std::min<double>(100000.0, (double)w * 100.0 / bw + 0.5);   // 等比例時寬 / 高會維持圖片的長寬比；否則只改寬
                changed = true;
            } else {
                UINT h = GetDlgItemInt(dlg, SD_I_H, &ok, FALSE);
                if (ok && (int)h != dh) {
                    int hs = (int)std::min<double>(100000.0, (double)h * 100.0 / bh + 0.5);
                    if (g.keepRatio) g.scale = hs;
                    else g.scaleH = hs;   // 長寬不等比例：只改高
                    changed = true;
                }
            }
        }
    }
    int xv = (int)GetDlgItemInt(dlg, SD_I_X, &ok, TRUE);
    if (ok && xv != g.x) {
        g.x = xv;
        changed = true;
    }
    int yv = (int)GetDlgItemInt(dlg, SD_I_Y, &ok, TRUE);
    if (ok && yv != g.y) {
        g.y = yv;
        changed = true;
    }
    if (!changed) return;
    ImgSaveAll(i);
    ImgSync(i, pathChanged);
    if (nameChanged) ImgPageFillSel(dlg, c);
    ImgPageLoad(dlg, c);   // 顯示修正後 (例如超出螢幕範圍) 的實際數值
}

// 處理圖片置頂頁的控制項；回傳 true = 已處理
static bool ImgPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_I_MASTER || id > SD_I_NLAST) return false;
    int i = c->imgSel;
    ImgGroup& g = g_img[i];
    if (id == SD_I_COLOR && code == EN_CHANGE) {
        ImgUpdateSwatch(dlg, c);
        return true;
    }
    if ((id == SD_I_NBG || id == SD_I_NFG || id == SD_I_NBCOLOR) && code == EN_CHANGE) {
        ImgUpdateNoteSwatches(dlg, c);
        return true;
    }
    if (id == SD_I_COLORSW || id == SD_I_NBGSW || id == SD_I_NFGSW || id == SD_I_NBCSW) return true;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_I_MASTER:
        if (click) {
            g_imgMaster = DlgChecked(dlg, id);
            ImgSyncAll();
        }
        break;
    case SD_I_ADD:
        if (click) {
            ImgPageApplyEdits(dlg, c);
            int n = ImgAddGroup();
            if (n >= 0) {
                c->imgSel = n;
                ImgPageFillSel(dlg, c);
                ImgPageFillZ(dlg);
                ImgPageLoad(dlg, c);
            }
        }
        break;
    case SD_I_DEL:
        if (click) {
            wchar_t lb[64];
            wsprintfW(lb, T(S_IMG_GROUPN), i + 1);
            std::wstring label = lb;
            if (!g.name.empty()) label += L" - " + g.name;
            wchar_t mb[512];
            wsprintfW(mb, T(S_GRP_DEL_CONFIRM), label.c_str());
            if (MessageBoxW(dlg, mb, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                ImgDeleteGroup(i);
                c->imgSel = std::min(i, g_imgCount - 1);
                ImgPageFillSel(dlg, c);
                ImgPageFillZ(dlg);
                ImgPageLoad(dlg, c);
            }
        }
        break;
    case SD_I_SEL:
        if (sel) {
            int ns = ComboValue(dlg, id, c->imgSel);   // 先讀取新選的組別 (套用輸入時會重新載入此頁，下拉選單會被重設回舊的選擇)
            ImgPageApplyEdits(dlg, c);   // 再套用上一組還沒套用的輸入
            c->imgSel = std::max(0, std::min(g_imgCount - 1, ns));
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_ENABLE:
        if (click) {
            g.enabled = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, true);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_LOCK:
        if (click) {
            g.locked = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_SRC:
        if (sel) {
            int oldSrc = g.source;
            g.source = ComboValue(dlg, id, g.source);
            if (g.source == 3 && oldSrc != 3) {   // 換成自選圖片：不要沿用內建料理尺等來源的縮放比例；圖片太大時先詢問
                int sc = 100;
                if (!ImgConfirmLarge(dlg, i, g.path, &sc)) {
                    g.source = oldSrc;
                    ImgPageLoad(dlg, c);
                    break;
                }
                g.scale = sc;
                g.scaleH = sc;
            }
            ImgSaveAll(i);
            ImgSync(i, true);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_BROWSE:
        if (click && g.source == 4) {
            std::wstring p = g.notePath;
            if (NoteBrowse(dlg, p)) {
                g.notePath = p;
                ImgSaveAll(i);
                ImgSync(i, true);
                ImgPageLoad(dlg, c);
            }
        } else if (click) {
            std::wstring p = g.path;
            if (ImgBrowse(dlg, p)) {
                int sc = 100;
                bool apply = true;
                if (p != g.path || g.source != 3) {   // 換了一張圖片：不要沿用上一張的縮放比例；太大時先詢問
                    apply = ImgConfirmLarge(dlg, i, p, &sc);
                    if (apply) {
                        g.scale = sc;
                        g.scaleH = sc;
                    }
                }
                if (apply) {
                    g.path = p;
                    g.source = 3;
                    ImgSaveAll(i);
                    ImgSync(i, true);
                    ImgPageLoad(dlg, c);
                }
            }
        }
        break;
    case SD_I_FLIP:
        if (click) {
            g.flipH = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_ROT:
        if (sel) {
            g.rot = ComboValue(dlg, id, g.rot);
            ImgSync(i, false);   // 旋轉 90 / 270 度時寬高互換，位置也會跟著修正
            ImgSaveAll(i);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    case SD_I_Z:
        if (sel) ImgSetZ(i, ComboValue(dlg, id, g.z));
        break;
    case SD_I_FGONLY:
        if (click) {
            g.fgOnly = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_GIFPAUSE:
        if (click) {
            g.gifPaused = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSchedule(i);
        }
        break;
    case SD_I_GIFSPEED:
        if (sel) {
            g.gifSpeed = ComboValue(dlg, id, g.gifSpeed);
            ImgSaveAll(i);
            ImgSchedule(i);
        }
        break;
    case SD_I_KEEPRATIO:
        if (click) {
            g.keepRatio = DlgChecked(dlg, id);
            g.scaleH = g.scale;   // 取消時維持目前的大小；勾選時寬 / 高都以寬為準
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_NRAND:
        if (click) {
            g.noteBg = NoteRandomPastel();
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_NWRAP:
        if (click) {
            g.noteWrap = DlgChecked(dlg, id);
            g.scrollX = 0;
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    case SD_I_NFONT:
        if (sel) {
            wchar_t b[128];
            b[0] = 0;
            LRESULT cs = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
            if (cs >= 0) SendDlgItemMessageW(dlg, id, CB_GETLBTEXT, (WPARAM)cs, (LPARAM)b);
            if (b[0]) {
                g.noteFont = b;
                ImgSaveAll(i);
                ImgSync(i, false);
            }
        }
        break;
    case SD_I_NSIZE:
        if (sel) {
            g.noteFontPt = ComboValue(dlg, id, g.noteFontPt);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_NBORDER:
    case SD_I_NBWIDTH:
        if (sel) {
            if (id == SD_I_NBORDER) g.noteBorder = ComboValue(dlg, id, g.noteBorder);
            else g.noteBorderW = ComboValue(dlg, id, g.noteBorderW);
            ImgSync(i, false);   // 邊框樣式不同，文字區的內縮與最小大小也不同
            ImgSaveAll(i);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    case SD_I_RESETSIZE:
        if (click && g.source == 4) {
            NoteResetStyle(g);   // 大小與背景色 / 文字色 / 字型 / 邊框等樣式都回到預設
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoad(dlg, c);
        } else if (click) {
            g.scale = 100;
            g.scaleH = 100;
            ImgSync(i, false);
            ImgSaveAll(i);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) ImgPageApplyEdits(dlg, c);
        break;
    }
    return true;
}

static int CALLBACK NoteFontEnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lp) {
    std::set<std::wstring>* s = (std::set<std::wstring>*)lp;
    if (lf->lfFaceName[0] && lf->lfFaceName[0] != L'@') s->insert(lf->lfFaceName);   // @ 開頭是直排字型
    return 1;
}

static void ImgPageInit(HWND dlg, SetCtx* c) {
    if (!c->keep || c->imgSel >= g_imgCount) c->imgSel = 0;
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_W), 0);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_B), 1);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_C), 2);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_F), 3);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_N), 4);
    {   // 文字便利貼：字型 (列出系統上所有的字型，不重複、排序)、字體大小、邊框樣式、邊框粗細
        std::set<std::wstring> faces;
        LOGFONTW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.lfCharSet = DEFAULT_CHARSET;
        HDC fdc = GetDC(NULL);
        EnumFontFamiliesExW(fdc, &lf, NoteFontEnumProc, (LPARAM)&faces, 0);
        ReleaseDC(NULL, fdc);
        for (std::set<std::wstring>::const_iterator it = faces.begin(); it != faces.end(); ++it)
            SendDlgItemMessageW(dlg, SD_I_NFONT, CB_ADDSTRING, 0, (LPARAM)it->c_str());
        for (int k = 0; k < kOvFontCount; ++k) ComboAdd(dlg, SD_I_NSIZE, ComboLabel(0, kOvFontSizes[k]).c_str(), kOvFontSizes[k]);
        const StrId bs[8] = { S_NOTE_BS0, S_NOTE_BS1, S_NOTE_BS2, S_NOTE_BS3, S_NOTE_BS4, S_NOTE_BS5, S_NOTE_BS6, S_NOTE_BS7 };
        for (int k = 0; k < 8; ++k) ComboAdd(dlg, SD_I_NBORDER, T(bs[k]), k);
        ComboAdd(dlg, SD_I_NBWIDTH, T(S_NOTE_BS0), 0);   // 0 = 無
        for (int k = 1; k <= 6; ++k) {
            wchar_t b[8];
            wsprintfW(b, L"%d px", k);
            ComboAdd(dlg, SD_I_NBWIDTH, b, k);
        }
    }
    static const int rots[4] = { 0, 90, 180, 270 };
    for (int k = 0; k < 4; ++k) {
        wchar_t b[16];
        wsprintfW(b, L"%d\u00B0", rots[k]);
        ComboAdd(dlg, SD_I_ROT, b, rots[k]);
    }
    ImgPageFillZ(dlg);
    static const int speeds[] = { 25, 50, 75, 100, 150, 200, 300 };
    for (int k = 0; k < (int)(sizeof(speeds) / sizeof(speeds[0])); ++k) ComboAdd(dlg, SD_I_GIFSPEED, ComboLabel(1, speeds[k]).c_str(), speeds[k]);
    SendDlgItemMessageW(dlg, SD_I_COLOR, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NBG, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NFG, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NBCOLOR, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NAME, EM_LIMITTEXT, 40, 0);
    SendDlgItemMessageW(dlg, SD_I_PATH, EM_LIMITTEXT, 1000, 0);
    SendDlgItemMessageW(dlg, SD_I_OPACITY, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_I_SCALE, EM_LIMITTEXT, 5, 0);
    SendDlgItemMessageW(dlg, SD_I_W, EM_LIMITTEXT, 5, 0);
    SendDlgItemMessageW(dlg, SD_I_H, EM_LIMITTEXT, 5, 0);
    SendDlgItemMessageW(dlg, SD_I_X, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_Y, EM_LIMITTEXT, 7, 0);
    ImgPageLoad(dlg, c);
}

