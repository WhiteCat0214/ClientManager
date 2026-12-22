// ClientManager 模組：圖片與便利貼的視窗處理 (Ctrl 暫時不穿透、視窗程序、選單)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---- 鎖定時的滑鼠處理 ----
// 按住 Ctrl 且滑鼠在圖片 / 便利貼上時，視窗暫時不穿透：便利貼可用滾輪 / 捲動條捲動，圖片與便利貼都可以按右鍵叫出選單；
// 其餘情況讓點擊與滾輪穿透給遊戲。不使用滑鼠勾點：只在有「鎖定且顯示中」的視窗時，以 50 ms 的計時器檢查滑鼠位置與 Ctrl 鍵。
static bool g_noteHoverOn = false;

static void NoteHoverAt(POINT pt, bool ctrl) {
    for (int i = 0; i < g_imgCount; ++i) {
        ImgGroup& g = g_img[i];
        if (!g.hwnd || !g.shown || !ImgIsLocked(i)) continue;
        RECT wr;
        bool inside = GetWindowRect(g.hwnd, &wr) && PtInRect(&wr, pt);
        bool pass = !(g.sbDrag || (ctrl && inside));
        if (pass != g.notePass) {
            g.notePass = pass;
            ImgApplyStyle(i);
        }
        if (g.source == 4) {   // 便利貼：按住 Ctrl 且滑鼠在上面時才顯示捲動條
            bool hv = g.sbDrag != 0 || (ctrl && inside);
            if (hv != g.noteHover) {
                g.noteHover = hv;
                if (g.noteVOn || g.noteHOn) NoteRender(i);
            }
        }
    }
}

static void NoteHoverPoll() {
    POINT pt;
    GetCursorPos(&pt);
    NoteHoverAt(pt, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
}

// 有「鎖定且顯示中」的圖片 / 便利貼才需要定時檢查；沒有就停止，並恢復穿透
static void NoteHookUpdate() {
    bool any = false;
    for (int i = 0; i < g_imgCount; ++i) {
        const ImgGroup& g = g_img[i];
        if (g.hwnd && g.shown && ImgIsLocked(i)) any = true;
    }
    if (any) {
        if (!g_noteHoverOn && g_hWnd) {
            SetTimer(g_hWnd, 23, 50, NULL);
            g_noteHoverOn = true;
        }
        return;
    }
    if (g_noteHoverOn) {
        KillTimer(g_hWnd, 23);
        g_noteHoverOn = false;
    }
    for (int i = 0; i < g_imgCount; ++i) {
        ImgGroup& g = g_img[i];
        if (g.hwnd && !g.notePass) {
            g.notePass = true;
            ImgApplyStyle(i);
        }
        g.noteHover = false;
    }
}

// ---- 編輯用的輸入視窗：蓋在文字區上，裡面是原生多行輸入框 + 我們自己畫的細捲動條 ----
static bool g_noteClassReg = false;
static WNDPROC g_noteEditOld = NULL;
static const wchar_t* const kNoteEditClass = L"MabinogiClientManagerNoteEdit";
static const UINT WM_NOTE_EDITCMD = WM_APP + 41;   // wp = 1 儲存並完成，2 取消

static void NoteEditRect(int i, RECT* sr, int* viewW, int* viewH) {
    const ImgGroup& g = g_img[i];
    int il, it, ir, ib;
    NoteInsets(g, &il, &it, &ir, &ib);
    int tw = std::max(1, g.noteW - il - ir), th = std::max(1, g.noteH - it - ib);
    POINT p = ImgScreenPos(i);
    sr->left = p.x + il;
    sr->top = p.y + it;
    sr->right = sr->left + tw;
    sr->bottom = sr->top + th;
    *viewW = std::max(1, tw - kNoteGut);
    *viewH = std::max(1, th - kNoteGut);
}

static HWND NoteEditMakeCtl(int i);

// 便利貼紙：編輯視窗蓋住的範圍會碰到右下角的折角方塊，用視窗外形把折角方塊挖掉，讓底下的便利貼露出來
static void NoteEditApplyRegion(int i, int w, int h) {
    ImgGroup& g = g_img[i];
    int key = 0, fold = 0, il = 0, it = 0, ir = 0, ib = 0;
    if (g.noteBorder == 3) {
        fold = std::min(18, std::min(g.noteW, g.noteH) / 3);
        NoteInsets(g, &il, &it, &ir, &ib);
        key = ((g.noteW & 0x7FF) << 18) | ((g.noteH & 0x7FF) << 5) | 1;
    }
    if (key == g.noteEditRgnKey) return;
    g.noteEditRgnKey = key;
    if (!key) {
        SetWindowRgn(g.noteEdit, NULL, TRUE);
        return;
    }
    HRGN all = CreateRectRgn(0, 0, w, h);
    HRGN cut = CreateRectRgn(g.noteW - fold - il, g.noteH - fold - it, w + fold, h + fold);
    CombineRgn(all, all, cut, RGN_DIFF);
    DeleteObject(cut);
    SetWindowRgn(g.noteEdit, all, TRUE);   // 區域由系統接管，不用自己刪除
}
static std::wstring NoteEditGetText(const ImgGroup& g);
static int NoteEditMeasureW(const ImgGroup& g);

static void NoteEditReposition(int i) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return;
    if (g.noteEditBg != g.noteBg) {   // 編輯中改了背景色 (例如按「隨機」)：輸入視窗的底色也要換
        HBRUSH nb = CreateSolidBrush(NoteRef(g.noteBg));
        HBRUSH ob = g.noteBrush;
        g.noteBrush = nb;
        g.noteEditBg = g.noteBg;
        if (ob) DeleteObject(ob);
        if (g.noteEditCtl) InvalidateRect(g.noteEditCtl, NULL, TRUE);
    }
    if (g.noteEditFg != g.noteFg) {
        g.noteEditFg = g.noteFg;
        if (g.noteEditCtl) InvalidateRect(g.noteEditCtl, NULL, TRUE);
    }
    if (g.noteEditFont != g.noteFont || g.noteEditPt != g.noteFontPt) {   // 編輯中改了字型 / 字體大小
        HFONT nf = NoteMakeFont(g);
        HFONT of = g.noteHFont;
        g.noteHFont = nf;
        g.noteEditFont = g.noteFont;
        g.noteEditPt = g.noteFontPt;
        if (g.noteEditCtl) SendMessageW(g.noteEditCtl, WM_SETFONT, (WPARAM)nf, TRUE);
        if (of) DeleteObject(of);
        g.noteEditDirty = true;
    }
    if (g.noteEditCtl && g.noteEditWrap != g.noteWrap) {   // 編輯中切換了自動換行：用新的樣式重建輸入框 (保留文字、選取範圍與捲動位置)
        std::wstring t = NoteEditGetText(g);
        DWORD sa = 0, sb = 0;
        SendMessageW(g.noteEditCtl, EM_GETSEL, (WPARAM)&sa, (LPARAM)&sb);
        int first = (int)SendMessageW(g.noteEditCtl, EM_GETFIRSTVISIBLELINE, 0, 0);
        HWND old = g.noteEditCtl;
        g.noteEditCtl = NULL;
        DestroyWindow(old);
        HWND ctl = NoteEditMakeCtl(i);
        if (ctl) {
            SetWindowTextW(ctl, t.c_str());
            SendMessageW(ctl, EM_SETSEL, (WPARAM)sa, (LPARAM)sb);
            SendMessageW(ctl, EM_LINESCROLL, 0, (LPARAM)first);
            g.noteEditTotW = g.noteWrap ? 0 : NoteEditMeasureW(g);
            g.noteEditDirty = false;
        }
    }
    RECT sr;
    int vw, vh;
    NoteEditRect(i, &sr, &vw, &vh);
    int nw = sr.right - sr.left, nh = sr.bottom - sr.top;
    RECT cur;
    GetWindowRect(g.noteEdit, &cur);
    bool same = cur.left == sr.left && cur.top == sr.top && (cur.right - cur.left) == nw && (cur.bottom - cur.top) == nh;
    if (!same) {   // 位置 / 大小沒變 (例如滑鼠只是在標題列圖示之間移動) 就不重畫，避免捲動條閃爍
        SetWindowPos(g.noteEdit, NULL, sr.left, sr.top, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
        if (g.noteEditCtl) SetWindowPos(g.noteEditCtl, NULL, 0, 0, vw, vh, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(g.noteEdit, NULL, FALSE);
    }
    NoteEditApplyRegion(i, nw, nh);
}

static std::wstring NoteEditGetText(const ImgGroup& g) {
    if (!g.noteEditCtl) return std::wstring();
    int n = GetWindowTextLengthW(g.noteEditCtl);
    std::wstring t((size_t)n + 1, L'\0');
    n = GetWindowTextW(g.noteEditCtl, &t[0], n + 1);
    t.resize((size_t)std::max(0, n));
    return t;
}

static int NoteEditAveW(const ImgGroup& g) {
    HDC dc = GetDC(g.noteEditCtl);
    HGDIOBJ of = SelectObject(dc, g.noteHFont);
    TEXTMETRICW tm;
    ZeroMemory(&tm, sizeof(tm));
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, of);
    ReleaseDC(g.noteEditCtl, dc);
    return std::max(1, (int)tm.tmAveCharWidth);
}

// 不換行時：最寬一行的寬度 (水平捲動條用)
static int NoteEditMeasureW(const ImgGroup& g) {
    std::wstring t = NoteEditGetText(g);
    HDC dc = GetDC(g.noteEditCtl);
    HGDIOBJ of = SelectObject(dc, g.noteHFont);
    RECT rc;
    rc.left = rc.top = 0;
    rc.right = 1;
    rc.bottom = 0;
    if (!t.empty()) DrawTextW(dc, t.c_str(), (int)t.size(), &rc, DT_CALCRECT | DT_NOPREFIX | DT_EXPANDTABS | DT_EDITCONTROL | DT_LEFT | DT_TOP);
    SelectObject(dc, of);
    ReleaseDC(g.noteEditCtl, dc);
    return (int)(rc.right - rc.left);
}

struct NoteEditSb {
    int first, total, visible, hx, htot;
    RECT vTrack, vThumb, hTrack, hThumb;   // 輸入視窗的座標
    bool vOn, hOn;
};

static void NoteEditSbInfo(const ImgGroup& g, int vw, int vh, NoteEditSb* s) {
    ZeroMemory(s, sizeof(*s));
    if (!g.noteEditCtl) return;
    s->first = (int)SendMessageW(g.noteEditCtl, EM_GETFIRSTVISIBLELINE, 0, 0);
    s->total = std::max(1, (int)SendMessageW(g.noteEditCtl, EM_GETLINECOUNT, 0, 0));
    s->visible = std::max(1, vh / std::max(1, g.noteLineH));
    LRESULT idx = SendMessageW(g.noteEditCtl, EM_LINEINDEX, (WPARAM)s->first, 0);
    LRESULT pos = SendMessageW(g.noteEditCtl, EM_POSFROMCHAR, (WPARAM)std::max<LRESULT>(0, idx), 0);
    s->hx = std::max(0, -(int)(short)LOWORD(pos));
    s->htot = g.noteEditTotW;
    s->vOn = s->total > s->visible;
    s->hOn = !g.noteWrap && s->htot > vw;
    if (s->vOn) {
        int vlen = NoteBarCap(g, true, vh);
        int thumbH = std::min(vlen, std::max(16, (int)((long long)vlen * s->visible / s->total)));
        int range = s->total - s->visible;
        int ty = (int)((long long)(vlen - thumbH) * std::min(s->first, range) / std::max(1, range));
        SetRect(&s->vTrack, vw, 0, vw + kNoteGut, vlen);
        SetRect(&s->vThumb, vw, ty, vw + kNoteGut, ty + thumbH);
    }
    if (s->hOn) {
        int hlen = NoteBarCap(g, false, vw);
        int thumbW = std::min(hlen, std::max(16, (int)((long long)hlen * vw / s->htot)));
        int range = s->htot - vw;
        int tx = (int)((long long)(hlen - thumbW) * std::min(s->hx, range) / std::max(1, range));
        SetRect(&s->hTrack, 0, vh, hlen, vh + kNoteGut);
        SetRect(&s->hThumb, tx, vh, tx + thumbW, vh + kNoteGut);
    }
}

static void NoteEditEnd(int i) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return;
    if (g.noteEditCtl) {   // 記住捲動位置，結束後文字區停在同一個位置
        RECT sr;
        int vw, vh;
        NoteEditRect(i, &sr, &vw, &vh);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        g.scrollY = si.first * std::max(1, g.noteLineH);
        g.scrollX = g.noteWrap ? 0 : si.hx;
    }
    HWND ov = g.noteEdit;
    g.noteEdit = NULL;
    g.noteEditCtl = NULL;
    g.sbDrag = 0;
    g.noteHover = false;   // 結束編輯：捲動條先隱藏，滑鼠再移動時才顯示
    KillTimer(ov, 1);
    DestroyWindow(ov);
    if (g.noteBrush) {
        DeleteObject(g.noteBrush);
        g.noteBrush = NULL;
    }
    if (g.noteHFont) {
        DeleteObject(g.noteHFont);
        g.noteHFont = NULL;
    }
    NoteTipHide();
    NoteRender(i);
}

// 把輸入框的內容寫入文字檔；沒有路徑時先跳出儲存位置視窗。成功回傳 true
static bool NoteEditCommit(int i) {
    ImgGroup& g = g_img[i];
    std::wstring t = NoteEditGetText(g);
    std::wstring path = g.notePath;
    HWND owner = g.noteEdit ? g.noteEdit : g.hwnd;
    if (path.empty() && !NoteSaveDialog(owner, path)) return false;
    if (g.noteState == 0 && path == g.notePath) {   // 儲存前先檢查檔案有沒有被其他程式修改過 (修改時間或大小不同)
        FILETIME cft;
        ULONGLONG csz = 0;
        if (NoteStatFile(path, &cft, &csz) && (CompareFileTime(&cft, &g.noteMtime) != 0 || csz != g.noteSize)) {
            if (MessageBoxW(owner, T(S_NOTE_EXTCHG), L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) != IDYES) return false;
        }
    }
    int enc = g.noteEnc;
    bool lf = g.noteEolLF;
    if (g.noteState != 0 || path != g.notePath) {   // 新檔案：UTF-8、CRLF
        enc = 0;
        lf = false;
    }
    int used = enc;
    if (!NoteWriteFile(path, t, enc, lf, &used)) {
        std::wstring p = path;
        if (p.size() > 600) p.resize(600);
        wchar_t b[900];
        wsprintfW(b, T(S_NOTE_SAVEFAIL), p.c_str());
        Notify(b);
        return false;
    }
    if (used != enc) Notify(T(S_NOTE_ENCCHG), MB_ICONINFORMATION);
    g.noteText = t;
    g.noteEnc = used;
    g.noteEolLF = lf;
    g.noteState = 0;
    FILETIME ft;
    ULONGLONG sz = 0;
    if (NoteStatFile(path, &ft, &sz)) {
        g.noteMtime = ft;
        g.noteSize = sz;
    }
    if (path != g.notePath) {
        g.notePath = path;
        g.loadedSig = ImgSigOf(g);
        ImgPersistNotePath(i);
        ImgNotifyDlg(-1);   // 設定頁的路徑欄也要更新
    }
    return true;
}

// 使用者按下「儲存並完成」(save = true) 或「取消」(save = false)；回傳 false = 仍留在編輯中
static bool NoteEditFinish(int i, bool save) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return true;
    if (save) {
        if (!NoteEditCommit(i)) return false;
        NoteEditEnd(i);
        return true;
    }
    std::wstring cur = NoteEditGetText(g);
    std::wstring orig = (g.noteState == 0) ? g.noteText : std::wstring();
    if (cur != orig) {
        if (MessageBoxW(g.noteEdit, T(S_NOTE_ASK_DISCARD), L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) != IDYES) return false;
    }
    NoteEditEnd(i);
    return true;
}

// 鎖定 / 停用 / 切換來源 / 結束程式時還在編輯中：有路徑就自動儲存，沒有路徑且有內容就詢問
static bool NoteEditForceEnd(int i) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return true;
    std::wstring cur = NoteEditGetText(g);
    std::wstring orig = (g.noteState == 0) ? g.noteText : std::wstring();
    if (cur != orig) {
        if (!g.notePath.empty()) {
            NoteEditCommit(i);
        } else if (!cur.empty()) {
            std::wstring nm = g.name.empty() ? std::wstring(T(S_NOTE_TITLE)) : g.name;
            if (nm.size() > 60) nm.resize(60);
            wchar_t b[300];
            wsprintfW(b, T(S_NOTE_ASK_SAVE), nm.c_str());
            if (MessageBoxW(g.noteEdit, b, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) == IDYES) NoteEditCommit(i);
        }
    }
    NoteEditEnd(i);
    return true;
}

static LRESULT CALLBACK NoteEditCtlProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i >= 0 && i < kImgGroups && g_img[i].noteEditCtl == hwnd) {
        ImgGroup& g = g_img[i];
        switch (msg) {
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                PostMessageW(g.noteEdit, WM_NOTE_EDITCMD, 2, 0);
                return 0;
            }
            if ((wp == 'S' || wp == 's') && (GetKeyState(VK_CONTROL) & 0x8000)) {
                PostMessageW(g.noteEdit, WM_NOTE_EDITCMD, 1, 0);
                return 0;
            }
            if ((wp == 'A' || wp == 'a') && (GetKeyState(VK_CONTROL) & 0x8000)) {   // 多行輸入框本身不支援 Ctrl+A
                SendMessageW(hwnd, EM_SETSEL, 0, (LPARAM)-1);
                return 0;
            }
            break;
        case WM_CHAR:
            if (wp == 0x13 || wp == 0x1B || wp == 0x01) return 0;   // Ctrl+S / Esc / Ctrl+A 不要變成輸入的字元
            break;
        case WM_LBUTTONDOWN:
            ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成這一組
            break;
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            UINT lines = 3;
            SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
            if (lines == 0 || lines > 20) lines = 3;
            int n = (int)((long long)delta * (int)lines / WHEEL_DELTA);
            if (n == 0) n = delta > 0 ? 1 : -1;
            if (!g.noteWrap && (LOWORD(wp) & MK_SHIFT)) SendMessageW(hwnd, EM_LINESCROLL, (WPARAM)(-n), 0);
            else SendMessageW(hwnd, EM_LINESCROLL, 0, (LPARAM)(-n));
            return 0;
        }
        }
    }
    return CallWindowProcW(g_noteEditOld, hwnd, msg, wp, lp);
}

static LRESULT CALLBACK NoteEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kImgGroups || g_img[i].noteEdit != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    ImgGroup& g = g_img[i];
    RECT cr;
    GetClientRect(hwnd, &cr);
    int vw = std::max(1, (int)cr.right - kNoteGut), vh = std::max(1, (int)cr.bottom - kNoteGut);
    switch (msg) {
    case WM_ERASEBKGND:
        if (g.noteBrush) FillRect((HDC)wp, &cr, g.noteBrush);
        return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, NoteRef(g.noteFg));
        SetBkColor(dc, NoteRef(g.noteBg));
        return (LRESULT)g.noteBrush;
    }
    case WM_SETFOCUS:
        if (g.noteEditCtl) SetFocus(g.noteEditCtl);
        return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) g.noteEditDirty = true;
        return 0;
    case WM_NOTE_EDITCMD:
        NoteEditFinish(i, wp == 1);
        return 0;
    case WM_TIMER: {
        if (wp != 1) break;
        static int s_sig[5] = { -1, -1, -1, -1, -1 };
        if (g.noteEditDirty && !g.noteWrap) {
            g.noteEditTotW = NoteEditMeasureW(g);
            g.noteEditDirty = false;
        }
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        int sig[5] = { si.first, si.total, si.hx, si.htot, i };
        bool diff = false;
        for (int k = 0; k < 5; ++k) {
            if (sig[k] != s_sig[k]) diff = true;
            s_sig[k] = sig[k];
        }
        {   // 隱藏式捲動條：滑鼠在便利貼上 (或正在拖曳) 才顯示
            RECT wr;
            POINT cp;
            GetCursorPos(&cp);
            bool inside = g.hwnd && GetWindowRect(g.hwnd, &wr) && PtInRect(&wr, cp);
            if (!g.sbDrag && inside != g.noteHover) {
                g.noteHover = inside;
                diff = true;
            }
        }
        if (diff) InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        // 雙緩衝：先畫在記憶體位圖上再一次貼回，捲動時才不會閃爍
        HDC mdc = CreateCompatibleDC(dc);
        HBITMAP mbmp = CreateCompatibleBitmap(dc, std::max(1, (int)cr.right), std::max(1, (int)cr.bottom));
        HGDIOBJ mold = SelectObject(mdc, mbmp);
        if (g.noteBrush) FillRect(mdc, &cr, g.noteBrush);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        if ((si.vOn || si.hOn) && (g.noteHover || g.sbDrag)) {
            Gdiplus::Graphics gfx(mdc);
            gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::SolidBrush trackB(NoteCol(g.noteFg, 40)), thumbB(NoteCol(g.noteFg, 150));
            if (si.vOn) {
                Gdiplus::GraphicsPath tp, hp;
                TmrRoundRect(tp, (float)(si.vTrack.left + 2), (float)si.vTrack.top, 4.0f, (float)(si.vTrack.bottom - si.vTrack.top), 2.0f);
                TmrRoundRect(hp, (float)(si.vThumb.left + 2), (float)si.vThumb.top, 4.0f, (float)(si.vThumb.bottom - si.vThumb.top), 2.0f);
                gfx.FillPath(&trackB, &tp);
                gfx.FillPath(&thumbB, &hp);
            }
            if (si.hOn) {
                Gdiplus::GraphicsPath tp, hp;
                TmrRoundRect(tp, (float)si.hTrack.left, (float)(si.hTrack.top + 2), (float)(si.hTrack.right - si.hTrack.left), 4.0f, 2.0f);
                TmrRoundRect(hp, (float)si.hThumb.left, (float)(si.hThumb.top + 2), (float)(si.hThumb.right - si.hThumb.left), 4.0f, 2.0f);
                gfx.FillPath(&trackB, &tp);
                gfx.FillPath(&thumbB, &hp);
            }
        }
        BitBlt(dc, 0, 0, cr.right, cr.bottom, mdc, 0, 0, SRCCOPY);   // 輸入框是子視窗，會被排除在繪製範圍之外
        SelectObject(mdc, mold);
        DeleteObject(mbmp);
        DeleteDC(mdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成這一組
        POINT pt;
        pt.x = (short)LOWORD(lp);
        pt.y = (short)HIWORD(lp);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        bool shown = g.noteHover;   // 捲動條隱藏時不能操作
        if (shown && si.vOn && PtInRect(&si.vTrack, pt)) {
            g.sbDrag = 1;
            g.sbOff = PtInRect(&si.vThumb, pt) ? pt.y - si.vThumb.top : (si.vThumb.bottom - si.vThumb.top) / 2;
        } else if (shown && si.hOn && PtInRect(&si.hTrack, pt)) {
            g.sbDrag = 2;
            g.sbOff = PtInRect(&si.hThumb, pt) ? pt.x - si.hThumb.left : (si.hThumb.right - si.hThumb.left) / 2;
        } else {
            return 0;
        }
        SetCapture(hwnd);
        SendMessageW(hwnd, WM_MOUSEMOVE, 0, lp);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g.sbDrag || GetCapture() != hwnd) break;
        int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        if (g.sbDrag == 1 && si.vOn) {
            int range = (si.vTrack.bottom - si.vTrack.top) - (si.vThumb.bottom - si.vThumb.top), maxFirst = si.total - si.visible;
            int pos = std::max(0, std::min(range, my - g.sbOff));
            int target = range > 0 ? (int)((long long)pos * maxFirst / range) : 0;
            if (target != si.first) SendMessageW(g.noteEditCtl, EM_LINESCROLL, 0, (LPARAM)(target - si.first));
        } else if (g.sbDrag == 2 && si.hOn) {
            int range = (si.hTrack.right - si.hTrack.left) - (si.hThumb.right - si.hThumb.left), maxX = si.htot - vw;
            int pos = std::max(0, std::min(range, mx - g.sbOff));
            int target = range > 0 ? (int)((long long)pos * maxX / range) : 0;
            int chars = (target - si.hx) / NoteEditAveW(g);
            if (chars != 0) SendMessageW(g.noteEditCtl, EM_LINESCROLL, (WPARAM)chars, 0);
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (g.sbDrag) {
            g.sbDrag = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (g.noteEditCtl) return SendMessageW(g.noteEditCtl, msg, wp, lp);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void NoteEnsureClass() {
    if (g_noteClassReg) return;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = NoteEditProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = kNoteEditClass;
    RegisterClassExW(&wc);
    g_noteClassReg = true;
}

// 建立輸入框 (依目前的自動換行設定)：字型、字數上限、邊界、攔截 Ctrl+S / Esc / 滾輪的子類別化
static HWND NoteEditMakeCtl(int i) {
    ImgGroup& g = g_img[i];
    RECT sr;
    int vw, vh;
    NoteEditRect(i, &sr, &vw, &vh);
    DWORD st = WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | (g.noteWrap ? 0 : ES_AUTOHSCROLL);
    HWND ctl = CreateWindowExW(0, L"EDIT", L"", st, 0, 0, vw, vh, g.noteEdit, (HMENU)(INT_PTR)1, g_hInst, NULL);
    if (!ctl) return NULL;
    SendMessageW(ctl, WM_SETFONT, (WPARAM)g.noteHFont, FALSE);
    SendMessageW(ctl, EM_SETLIMITTEXT, (WPARAM)kNoteMaxChars, 0);
    SendMessageW(ctl, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    SetWindowLongPtrW(ctl, GWLP_USERDATA, (LONG_PTR)(i + 1));
    g_noteEditOld = (WNDPROC)SetWindowLongPtrW(ctl, GWLP_WNDPROC, (LONG_PTR)NoteEditCtlProc);
    g.noteEditCtl = ctl;
    g.noteEditWrap = g.noteWrap;
    g.noteEditBg = g.noteBg;
    g.noteEditFg = g.noteFg;
    g.noteEditFont = g.noteFont;
    g.noteEditPt = g.noteFontPt;
    return ctl;
}

static void NoteBeginEdit(int i) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd || g.noteEdit || ImgIsLocked(i) || g.noteTooBig) return;
    NoteEnsureClass();
    NoteLay L;
    NoteGetLayout(i, &L);
    g.noteLineH = L.lineH;
    RECT sr;
    int vw, vh;
    NoteEditRect(i, &sr, &vw, &vh);
    g.noteBrush = CreateSolidBrush(NoteRef(g.noteBg));
    g.noteHFont = NoteMakeFont(g);
    g.noteEditRgnKey = 0;
    g.noteEdit = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kNoteEditClass, L"", WS_POPUP | WS_CLIPCHILDREN,
                                 sr.left, sr.top, sr.right - sr.left, sr.bottom - sr.top, g.hwnd, NULL, g_hInst, (LPVOID)(LONG_PTR)(i + 1));
    if (!g.noteEdit) {
        DeleteObject(g.noteBrush);
        DeleteObject(g.noteHFont);
        g.noteBrush = NULL;
        g.noteHFont = NULL;
        return;
    }
    g.noteEditCtl = NoteEditMakeCtl(i);
    if (!g.noteEditCtl) {
        HWND ov = g.noteEdit;
        g.noteEdit = NULL;
        DestroyWindow(ov);
        DeleteObject(g.noteBrush);
        DeleteObject(g.noteHFont);
        g.noteBrush = NULL;
        g.noteHFont = NULL;
        return;
    }
    std::wstring init = (g.noteState == 0) ? g.noteText : std::wstring();
    SetWindowTextW(g.noteEditCtl, init.c_str());
    SendMessageW(g.noteEditCtl, EM_LINESCROLL, (WPARAM)(g.noteWrap ? 0 : g.scrollX / NoteEditAveW(g)), (LPARAM)(g.scrollY / std::max(1, g.noteLineH)));
    SendMessageW(g.noteEditCtl, EM_SETSEL, 0, 0);
    g.noteEditTotW = g.noteWrap ? 0 : NoteEditMeasureW(g);
    g.noteEditDirty = false;
    g.sbDrag = 0;
    NoteTipHide();
    ShowWindow(g.noteEdit, SW_SHOW);
    SetForegroundWindow(g.noteEdit);
    SetFocus(g.noteEditCtl);
    SetTimer(g.noteEdit, 1, 50, NULL);
    NoteRender(i);   // 標題列圖示換成「儲存 / 取消」
}

// ---- 便利貼視窗的訊息處理 ----
static int NoteZone(const ImgGroup& g, int px, int py, int w, int h, int* icon) {
    *icon = -1;
    int m = 0;
    if (px < kNoteM) m |= 1;
    if (px >= w - kNoteM) m |= 2;
    if (py < kNoteEdge) m |= 4;
    if (py >= h - kNoteM) m |= 8;
    if (m) return m;   // 邊緣 / 四角：1 左、2 右、4 上、8 下
    if (py < kNoteTop) {
        POINT pt;
        pt.x = px;
        pt.y = py;
        for (int k = 0; k < g.noteIconN; ++k) {
            if (PtInRect(&g.noteIconRc[k], pt)) {
                *icon = k;
                return 32;   // 圖示
            }
        }
        return 16;   // 標題列 (拖曳移動)
    }
    return 64;   // 本體
}

static int ZoneCursorId(int m) {
    if (m == 1 || m == 2) return 32644;    // IDC_SIZEWE
    if (m == 4 || m == 8) return 32645;    // IDC_SIZENS
    if (m == 5 || m == 10) return 32642;   // IDC_SIZENWSE (左上 / 右下)
    if (m == 6 || m == 9) return 32643;    // IDC_SIZENESW (右上 / 左下)
    return 32646;                          // IDC_SIZEALL
}

static void NoteIconAction(int i, int kind) {
    if (kind == 3) {   // 以系統預設的程式開啟文字檔
        if (!g_img[i].notePath.empty()) ShellExecuteW(NULL, L"open", g_img[i].notePath.c_str(), NULL, NULL, SW_SHOWNORMAL);
        return;
    }
    if (kind == 0) NoteBeginEdit(i);
    else if (kind == 1) NoteEditFinish(i, true);
    else if (kind == 2) NoteEditFinish(i, false);
}

static LRESULT NoteProc(int i, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
static void ImgSync(int i, bool notify);


// 圖片 / 便利貼按右鍵 (鎖定時要按住 Ctrl)：停用此組、鎖定 / 解除鎖定、重設大小、開啟設定 (誤選了擋住畫面的圖片時，可以直接停用)
static void ImgContextMenu(int i, HWND hwnd) {
    ImgGroup& g = g_img[i];
    ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成這一組
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, 1, T(S_IMG_CTX_DISABLE));
    AppendMenuW(m, MF_STRING, 2, g.locked ? T(S_IMG_CTX_UNLOCK) : T(S_IMG_CTX_LOCK));
    AppendMenuW(m, MF_STRING, 3, T(S_IMG_CTX_RESET));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 4, T(S_IMG_CTX_SETTINGS));
    POINT pt;
    GetCursorPos(&pt);
    HWND owner = g_hWnd;   // 鎖定的視窗不能取得焦點，選單的擁有者改用主視窗 (與托盤選單相同)
    SetForegroundWindow(owner);
    int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, owner, NULL);
    PostMessageW(owner, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (cmd == 1) {
        PostMessageW(g_hWnd, WM_COMMAND, (WPARAM)(ID_IMG_GROUP_BASE + i), 0);   // 與托盤選單的「啟用第 N 組」相同，會切換啟用狀態
    } else if (cmd == 2) {
        g.locked = !g.locked;
        ImgPersistSwitch(i, &ImgCfg::locked, L"Locked");
        ImgSync(i, false);
        ImgNotifyDlg(-1);
    } else if (cmd == 3) {
        if (g.source == 4) {
            g.noteW = kNoteDefW;
            g.noteH = kNoteDefH;
        } else {
            g.scale = 100;
            g.scaleH = 100;
        }
        ImgSaveAll(i);
        ImgSync(i, false);
        ImgNotifyDlg(-1);
    } else if (cmd == 4) {
        PostMessageW(g_hWnd, WM_COMMAND, (WPARAM)ID_IMG_SETTINGS, 0);
    }
}

static LRESULT NoteProc(int i, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ImgGroup& g = g_img[i];
    bool locked = ImgIsLocked(i);
    switch (msg) {
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return (locked || g.noteEdit) ? MA_NOACTIVATE : MA_ACTIVATE;   // 編輯中：點標題列 / 邊緣不搶走輸入框的焦點
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR: {
        if (locked) break;
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(hwnd, &p);
        RECT cr;
        GetClientRect(hwnd, &cr);
        int icon;
        int z = NoteZone(g, p.x, p.y, cr.right, cr.bottom, &icon);
        int cur = 32512;   // IDC_ARROW
        if (z < 16) cur = ZoneCursorId(z);
        else if (z == 32) cur = 32649;   // IDC_HAND
        else if (z == 16) cur = 32646;   // IDC_SIZEALL
        SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(cur)));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        int px = (short)LOWORD(lp), py = (short)HIWORD(lp);
        if (locked) {   // 鎖定：只有捲動條會收到滑鼠
            if (NoteBarPress(i, px, py)) SetCapture(hwnd);
            return 0;
        }
        ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成被點的這一組
        RECT cr;
        GetClientRect(hwnd, &cr);
        int icon;
        int z = NoteZone(g, px, py, cr.right, cr.bottom, &icon);
        if (!g.noteEdit) {
            SetForegroundWindow(hwnd);   // 取得鍵盤焦點 (方向鍵微調)
            SetFocus(hwnd);
        }
        if (z == 32) {
            g.noteDown = icon;
            SetCapture(hwnd);
            NoteRender(i);
            return 0;
        }
        if (z == 64) {
            if (NoteBarPress(i, px, py)) SetCapture(hwnd);
            return 0;
        }
        POINT c;
        GetCursorPos(&c);
        POINT p = ImgScreenPos(i);
        g_imgDrag.idx = i;
        g_imgDrag.cur0 = c;
        g_imgDrag.abs0 = p;
        if (z < 16) {   // 邊緣縮放：記下起始的位置與大小
            g_imgDrag.mode = 3;
            g_imgDrag.sx = (z & 2) ? 1 : ((z & 1) ? -1 : 0);
            g_imgDrag.sy = (z & 8) ? 1 : ((z & 4) ? -1 : 0);
            g_imgDrag.anchor.x = g.noteW;
            g_imgDrag.anchor.y = g.noteH;
            g_imgDrag.mon = g.monitor;
            g_imgDrag.monRc = MonitorRectByName(g.monitor);
        } else {
            g_imgDrag.mode = 1;
        }
        SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int px = (short)LOWORD(lp), py = (short)HIWORD(lp);
        if (g.sbDrag) {
            NoteBarDrag(i, g.sbDrag == 1 ? py : px);
            return 0;
        }
        if (g_imgDrag.mode && g_imgDrag.idx == i) {
            POINT c;
            GetCursorPos(&c);
            if (g_imgDrag.mode == 1) {
                LONG ax = g_imgDrag.abs0.x + (c.x - g_imgDrag.cur0.x);
                LONG ay = g_imgDrag.abs0.y + (c.y - g_imgDrag.cur0.y);
                POINT ctr;
                ctr.x = ax + g.noteW / 2;
                ctr.y = ay + g.noteH / 2;
                HMONITOR hm = MonitorFromPoint(ctr, MONITOR_DEFAULTTONEAREST);   // 以便利貼中心所在的螢幕為準
                MONITORINFOEXW mi;
                ZeroMemory(&mi, sizeof(mi));
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(hm, (MONITORINFO*)&mi)) {
                    g.monitor = mi.szDevice;
                    g.x = (int)(ax - mi.rcMonitor.left);
                    g.y = (int)(ay - mi.rcMonitor.top);
                }
                ImgClamp(i);
                ImgPlaceWindow(i);
            } else if (g_imgDrag.mode == 3) {
                // 縮放只改寬高 (文字大小不變)：對側的邊固定不動，大小不超出螢幕
                int dx = c.x - g_imgDrag.cur0.x, dy = c.y - g_imgDrag.cur0.y;
                int w0 = g_imgDrag.anchor.x, h0 = g_imgDrag.anchor.y;
                int left0 = g_imgDrag.abs0.x, top0 = g_imgDrag.abs0.y;
                int nw = w0, nh = h0;
                if (g_imgDrag.sx > 0) nw += dx;
                else if (g_imgDrag.sx < 0) nw -= dx;
                if (g_imgDrag.sy > 0) nh += dy;
                else if (g_imgDrag.sy < 0) nh -= dy;
                int minW, minH;
                NoteMinSize(g, &minW, &minH);
                const RECT& mr = g_imgDrag.monRc;
                int maxW = (g_imgDrag.sx > 0) ? (mr.right - left0) : (g_imgDrag.sx < 0 ? (left0 + w0 - mr.left) : w0);
                int maxH = (g_imgDrag.sy > 0) ? (mr.bottom - top0) : (g_imgDrag.sy < 0 ? (top0 + h0 - mr.top) : h0);
                nw = std::max(minW, std::min(std::max(minW, maxW), nw));
                nh = std::max(minH, std::min(std::max(minH, maxH), nh));
                g.noteW = nw;
                g.noteH = nh;
                g.monitor = g_imgDrag.mon;
                g.x = ((g_imgDrag.sx < 0) ? left0 + w0 - nw : left0) - mr.left;
                g.y = ((g_imgDrag.sy < 0) ? top0 + h0 - nh : top0) - mr.top;
                NoteClamp(i);
                NoteRender(i);
            }
            return 0;
        }
        if (!locked) {   // 滑鼠移到圖示上：反白 + 提示
            RECT cr;
            GetClientRect(hwnd, &cr);
            int icon;
            int z = NoteZone(g, px, py, cr.right, cr.bottom, &icon);
            int hot = (z == 32) ? icon : -1;
            bool enter = !g.noteHover && !g.noteEdit;   // 滑鼠進入便利貼：顯示捲動條 (編輯中由輸入視窗的計時器判斷)
            if (enter) {
                g.noteHover = true;
                SetTimer(hwnd, 2, 50, NULL);   // 滑鼠離開後隱藏捲動條 (見 WM_TIMER)
            }
            if (hot != g.noteHot || enter) {
                bool hotChanged = (hot != g.noteHot);
                g.noteHot = hot;
                NoteRender(i);
                if (!hotChanged) {
                } else if (hot >= 0) {
                    RECT r = g.noteIconRc[hot];
                    POINT tl;
                    tl.x = r.left;
                    tl.y = r.top;
                    ClientToScreen(hwnd, &tl);
                    RECT sr;
                    sr.left = tl.x;
                    sr.top = tl.y;
                    sr.right = tl.x + (r.right - r.left);
                    sr.bottom = tl.y + (r.bottom - r.top);
                    int kind = g.noteIconKind[hot];
                    NoteTipShow(sr, kind == 0 ? T(S_NOTE_TIP_EDIT) : (kind == 1 ? T(S_NOTE_TIP_SAVE) : (kind == 2 ? T(S_NOTE_TIP_CANCEL) : T(S_NOTE_TIP_OPEN))));
                } else {
                    NoteTipHide();
                }
            }
            TRACKMOUSEEVENT tme;
            ZeroMemory(&tme, sizeof(tme));
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
        }
        return 0;
    }
    case WM_RBUTTONUP:
        if (!locked || (GetKeyState(VK_CONTROL) & 0x8000)) {
            ImgContextMenu(i, hwnd);
            return 0;
        }
        break;
    case WM_MOUSELEAVE:   // 只處理圖示的反白與提示；捲動條的隱藏由計時器判斷
        if (g.noteHot >= 0) {
            g.noteHot = -1;
            NoteTipHide();
            NoteRender(i);
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED: {
        int down = g.noteDown;
        g.noteDown = -1;
        if (g.sbDrag) {
            g.sbDrag = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (locked) NoteHoverPoll();   // 放開後依滑鼠位置決定要不要恢復穿透
            return 0;
        }
        if (g_imgDrag.mode && g_imgDrag.idx == i) {
            g_imgDrag.mode = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            ImgSaveGeom(i);
            ImgNotifyDlg(i);
            return 0;
        }
        if (down >= 0) {
            if (GetCapture() == hwnd) ReleaseCapture();
            int kind = -1;
            if (msg == WM_LBUTTONUP && down < g.noteIconN) {
                POINT p;
                p.x = (short)LOWORD(lp);
                p.y = (short)HIWORD(lp);
                if (PtInRect(&g.noteIconRc[down], p)) kind = g.noteIconKind[down];
            }
            NoteRender(i);
            if (kind >= 0) NoteIconAction(i, kind);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (g.noteEdit) break;
        if (!locked && !g.noteHover) {   // 用滾輪捲動時，滑鼠一定在便利貼上：維持顯示捲動條
            g.noteHover = true;
            SetTimer(hwnd, 2, 50, NULL);
        }
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        POINT p;
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &p);
        bool horiz = (LOWORD(wp) & MK_SHIFT) != 0 || (!IsRectEmpty(&g.hTrack) && PtInRect(&g.hTrack, p));
        if (g.noteWrap) horiz = false;
        NoteWheel(i, delta, horiz);
        return 0;
    }
    case WM_KEYDOWN: {   // 未鎖定、焦點在外框時：方向鍵以 1 像素微調位置 (按住 Shift 為 10 像素)
        if (locked || g.noteEdit) break;
        int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
        int dx = 0, dy = 0;
        if (wp == VK_LEFT) dx = -step;
        else if (wp == VK_RIGHT) dx = step;
        else if (wp == VK_UP) dy = -step;
        else if (wp == VK_DOWN) dy = step;
        else break;
        g.x += dx;
        g.y += dy;
        ImgClamp(i);
        ImgPlaceWindow(i);
        ImgSaveGeom(i);
        ImgNotifyDlg(i);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) {
            NoteCheckFile(i);
            return 0;
        }
        if (wp == 2) {   // 未鎖定、未編輯時：滑鼠離開便利貼後隱藏捲動條
            RECT wr;
            POINT cp;
            GetCursorPos(&cp);
            if (g.sbDrag && !g.noteEdit && !locked) return 0;
            if (g.noteEdit || locked || !(GetWindowRect(hwnd, &wr) && PtInRect(&wr, cp))) {
                KillTimer(hwnd, 2);
                if (!g.noteEdit && !locked) {
                    g.noteHover = false;
                    g.noteHot = -1;
                    NoteTipHide();
                    NoteRender(i);
                }
            }
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK ImgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kImgGroups || g_img[i].hwnd != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    ImgGroup& g = g_img[i];
    if (g.source == 4) return NoteProc(i, hwnd, msg, wp, lp);   // 文字便利貼
    switch (msg) {
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return ImgIsLocked(i) ? MA_NOACTIVATE : MA_ACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (!ImgIsLocked(i)) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            RECT cr;
            GetClientRect(hwnd, &cr);
            int zone = ImgIsPlaceholder(g) ? 0 : ImgEdgeZone(p.x, p.y, cr.right, cr.bottom);
            int cur = zone ? ZoneCursorId(zone) : 32646;   // 邊緣：縮放用的游標；圖片上：IDC_SIZEALL
            SetCursor(LoadCursor(NULL, MAKEINTRESOURCE(cur)));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN: {
        if (ImgIsLocked(i)) return 0;
        ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成被點的這一組
        POINT c;
        GetCursorPos(&c);
        RECT cr;
        GetClientRect(hwnd, &cr);
        int zone = ImgIsPlaceholder(g) ? 0 : ImgEdgeZone((short)LOWORD(lp), (short)HIWORD(lp), cr.right, cr.bottom);
        SetForegroundWindow(hwnd);   // 取得鍵盤焦點 (方向鍵微調)
        SetFocus(hwnd);
        POINT p = ImgScreenPos(i);
        int dw, dh;
        ImgDispSize(i, &dw, &dh);
        g_imgDrag.idx = i;
        g_imgDrag.cur0 = c;
        if (zone) {
            g_imgDrag.mode = 2;
            g_imgDrag.sx = (zone & 2) ? 1 : ((zone & 1) ? -1 : 0);   // 0 = 這個方向不動 (拖曳上下 / 左右邊緣)
            g_imgDrag.sy = (zone & 8) ? 1 : ((zone & 4) ? -1 : 0);
            g_imgDrag.anchor.x = (g_imgDrag.sx > 0) ? p.x : (g_imgDrag.sx < 0 ? p.x + dw : p.x + dw / 2);   // 對側的邊 / 角固定不動 (沒有動的方向以中心為準)
            g_imgDrag.anchor.y = (g_imgDrag.sy > 0) ? p.y : (g_imgDrag.sy < 0 ? p.y + dh : p.y + dh / 2);
            g_imgDrag.abs0 = p;
            g_imgDrag.mon = g.monitor;
            g_imgDrag.monRc = MonitorRectByName(g.monitor);
        } else {
            g_imgDrag.mode = 1;
            g_imgDrag.abs0 = p;
        }
        SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g_imgDrag.mode || g_imgDrag.idx != i) break;
        POINT c;
        GetCursorPos(&c);
        if (g_imgDrag.mode == 1) {
            LONG ax = g_imgDrag.abs0.x + (c.x - g_imgDrag.cur0.x);
            LONG ay = g_imgDrag.abs0.y + (c.y - g_imgDrag.cur0.y);
            int dw, dh;
            ImgDispSize(i, &dw, &dh);
            POINT ctr;
            ctr.x = ax + dw / 2;
            ctr.y = ay + dh / 2;
            HMONITOR hm = MonitorFromPoint(ctr, MONITOR_DEFAULTTONEAREST);   // 以圖片中心所在的螢幕為準
            MONITORINFOEXW mi;
            ZeroMemory(&mi, sizeof(mi));
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(hm, (MONITORINFO*)&mi)) {
                g.monitor = mi.szDevice;
                g.x = (int)(ax - mi.rcMonitor.left);
                g.y = (int)(ay - mi.rcMonitor.top);
            }
            ImgClamp(i);
            ImgPlaceWindow(i);
        } else if (!g.keepRatio) {
            // 長寬不等比例：寬 / 高各自依游標到對側邊的距離決定，沒有拖曳的方向維持原樣
            int bw, bh;
            ImgBaseSize(i, &bw, &bh);
            const RECT& mr = g_imgDrag.monRc;
            int mw = mr.right - mr.left, mh = mr.bottom - mr.top;
            int nsx = g.scale, nsy = g.scaleH;
            if (g_imgDrag.sx != 0) {
                long long wpx = (long long)(c.x - g_imgDrag.anchor.x) * g_imgDrag.sx;
                if (bw <= mw) wpx = std::min<long long>(wpx, g_imgDrag.sx > 0 ? mr.right - g_imgDrag.anchor.x : g_imgDrag.anchor.x - mr.left);
                nsx = (int)std::floor((double)wpx * 100.0 / bw + 0.5);
                nsx = std::max(ImgAxisMin(bw), std::min(ImgAxisMax(bw), nsx));
            }
            if (g_imgDrag.sy != 0) {
                long long hpx = (long long)(c.y - g_imgDrag.anchor.y) * g_imgDrag.sy;
                if (bh <= mh) hpx = std::min<long long>(hpx, g_imgDrag.sy > 0 ? mr.bottom - g_imgDrag.anchor.y : g_imgDrag.anchor.y - mr.top);
                nsy = (int)std::floor((double)hpx * 100.0 / bh + 0.5);
                nsy = std::max(ImgAxisMin(bh), std::min(ImgAxisMax(bh), nsy));
            }
            g.scale = nsx;
            g.scaleH = nsy;
            int dw, dh;
            ImgDispSize(i, &dw, &dh);
            int nx = (g_imgDrag.sx > 0) ? g_imgDrag.anchor.x : (g_imgDrag.sx < 0 ? g_imgDrag.anchor.x - dw : g_imgDrag.abs0.x);
            int ny = (g_imgDrag.sy > 0) ? g_imgDrag.anchor.y : (g_imgDrag.sy < 0 ? g_imgDrag.anchor.y - dh : g_imgDrag.abs0.y);
            g.monitor = g_imgDrag.mon;
            g.x = nx - mr.left;
            g.y = ny - mr.top;
            ImgClamp(i);
            ImgRender(i, true);
        } else {
            // 等比例縮放：四角 = 把游標相對於對角的位移投影到圖片的對角線方向；邊緣 = 只看垂直於該邊的距離
            int bw, bh;
            ImgBaseSize(i, &bw, &bh);
            double vx = (double)(c.x - g_imgDrag.anchor.x) * g_imgDrag.sx;
            double vy = (double)(c.y - g_imgDrag.anchor.y) * g_imgDrag.sy;
            double s;
            if (g_imgDrag.sx != 0 && g_imgDrag.sy != 0) s = (vx * bw + vy * bh) / ((double)bw * bw + (double)bh * bh);
            else if (g_imgDrag.sx != 0) s = vx / bw;
            else s = vy / bh;
            int ns = (int)std::floor(s * 100.0 + 0.5);
            ns = std::max(ImgMinScale(i), std::min(ImgMaxScale(i), ns));
            const RECT& mr = g_imgDrag.monRc;
            int mw = mr.right - mr.left, mh = mr.bottom - mr.top;
            if (bw <= mw && bh <= mh) {   // 受限制時，縮放不得超出螢幕範圍
                long long roomW, roomH;
                if (g_imgDrag.sx > 0) roomW = mr.right - g_imgDrag.anchor.x;
                else if (g_imgDrag.sx < 0) roomW = g_imgDrag.anchor.x - mr.left;
                else roomW = 2LL * std::min<long long>(g_imgDrag.anchor.x - mr.left, mr.right - g_imgDrag.anchor.x);
                if (g_imgDrag.sy > 0) roomH = mr.bottom - g_imgDrag.anchor.y;
                else if (g_imgDrag.sy < 0) roomH = g_imgDrag.anchor.y - mr.top;
                else roomH = 2LL * std::min<long long>(g_imgDrag.anchor.y - mr.top, mr.bottom - g_imgDrag.anchor.y);
                long long fit = std::min(roomW * 100 / bw, roomH * 100 / bh);
                if (ns > fit) ns = (int)std::max<long long>(ImgMinScale(i), fit);
            }
            g.scale = ns;
            int dw, dh;
            ImgDispSize(i, &dw, &dh);
            int nx = (g_imgDrag.sx > 0) ? g_imgDrag.anchor.x : (g_imgDrag.sx < 0 ? g_imgDrag.anchor.x - dw : g_imgDrag.anchor.x - dw / 2);
            int ny = (g_imgDrag.sy > 0) ? g_imgDrag.anchor.y : (g_imgDrag.sy < 0 ? g_imgDrag.anchor.y - dh : g_imgDrag.anchor.y - dh / 2);
            g.monitor = g_imgDrag.mon;
            g.x = nx - mr.left;
            g.y = ny - mr.top;
            ImgClamp(i);
            ImgRender(i, true);
        }
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (g_imgDrag.mode && g_imgDrag.idx == i) {
            int mode = g_imgDrag.mode;
            g_imgDrag.mode = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (mode == 2) ImgRender(i, false);   // 縮放結束：以正常品質重繪
            ImgSaveGeom(i);
            ImgNotifyDlg(i);
        }
        return 0;
    case WM_RBUTTONUP:   // 右鍵選單 (停用此組 / 鎖定 / 重設大小 / 開啟設定)；鎖定時要按住 Ctrl
        if (!ImgIsLocked(i) || (GetKeyState(VK_CONTROL) & 0x8000)) {
            ImgContextMenu(i, hwnd);
            return 0;
        }
        break;
    case WM_KEYDOWN: {   // 未鎖定時：方向鍵以 1 像素微調位置 (按住 Shift 為 10 像素)
        if (ImgIsLocked(i)) break;
        int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
        int dx = 0, dy = 0;
        if (wp == VK_LEFT) dx = -step;
        else if (wp == VK_RIGHT) dx = step;
        else if (wp == VK_UP) dy = -step;
        else if (wp == VK_DOWN) dy = step;
        else break;
        g.x += dx;
        g.y += dy;
        ImgClamp(i);
        ImgPlaceWindow(i);
        ImgSaveGeom(i);
        ImgNotifyDlg(i);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) {
            KillTimer(hwnd, 1);
            if (g.frames > 1 && g.shown) {
                g.frame = (g.frame + 1) % g.frames;
                ImgRender(i, false);
                ImgSchedule(i);
            }
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool ImgEnsureWindow(int i) {
    ImgGroup& g = g_img[i];
    if (g.hwnd) return true;
    if (!g_imgClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ImgProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerImage";
        RegisterClassExW(&wc);
        g_imgClassReg = true;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
    if (ImgIsLocked(i)) ex |= WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerImage", L"ClientManagerImage", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, (LPVOID)(INT_PTR)(i + 1));
    if (!h) return false;
    g.hwnd = h;
    g.shown = false;
    ExcludeFromPeek(h);
    return true;
}

// 把這一組的狀態 (啟用 / 顯示 / 鎖定 / 圖片 / 位置大小...) 套用到視窗。notify = true (使用者操作) 時，圖片載入失敗會提示
static void ImgSync(int i, bool notify) {
    ImgGroup& g = g_img[i];
    if (!(g.enabled && g_imgMaster)) {   // 不需要顯示的組別不保留視窗與圖片 (省記憶體)
        ImgDestroy(i);
        return;
    }
    if (g.source != 4 || ImgIsLocked(i)) NoteEditForceEnd(i);   // 便利貼：鎖定 / 切換來源時結束編輯
    if (!ImgEnsureGdip() || !ImgEnsureWindow(i)) return;
    if (!g.loaded || g.loadedSig != ImgSigOf(g)) {
        bool ok = ImgLoad(i);
        if (!ok && notify && !(g.source == 3 && g.path.empty())) {
            std::wstring p = g.path;
            if (p.size() > 600) p.resize(600);
            wchar_t b[1100];
            wsprintfW(b, T(S_IMG_LOADFAIL), i + 1, p.c_str());
            Notify(b);
        }
    }
    ImgClamp(i);
    ImgApplyStyle(i);
    if (g.shown) ImgRender(i, false);
    ImgSetShown(i, ImgWantShow(i));
    ImgSchedule(i);
}

static void ImgSyncAll() {
    for (int i = 0; i < g_imgCount; ++i) ImgSync(i, false);
    ImgUpdateVisibility();
    ImgRaiseAll();
}

static void ImgShutdown() {
    for (int i = 0; i < kImgGroups; ++i) ImgDestroy(i);
    if (g_hWnd) KillTimer(g_hWnd, 9);
    if (g_gdipOn) {
        Gdiplus::GdiplusShutdown(g_gdipToken);
        g_gdipOn = false;
    }
}

// 層級：把這一組移到指定的層級，原本在那個層級的組別換到這一組原本的層級
static void ImgSetZ(int i, int newZ) {
    if (newZ < 0 || newZ >= g_imgCount || g_img[i].z == newZ) return;
    int old = g_img[i].z;
    for (int j = 0; j < g_imgCount; ++j) {
        if (j != i && g_img[j].z == newZ) {
            g_img[j].z = old;
            if (!g_imgStage) SaveIntS(ImgSec(j), L"Z", old);
        }
    }
    g_img[i].z = newZ;
    if (!g_imgStage) SaveIntS(ImgSec(i), L"Z", newZ);
    ImgRaiseAll();
}

// 新增一組 (放在最後、最上層)；回傳新組別的編號，已經達到上限時回傳 -1
static int ImgAddGroup() {
    if (g_imgCount >= kImgGroups) return -1;
    int i = g_imgCount;
    ImgSetDefaults(i);
    g_img[i].enabled = true;
    g_img[i].z = g_imgCount;
    ++g_imgCount;
    if (!g_imgStage) SaveInt(L"ImageCount", g_imgCount);
    ImgSaveAll(i);
    ImgSync(i, true);
    ImgRaiseAll();
    return i;
}

// 刪除第 k 組：後面的組別往前遞補，層級也跟著補齊；至少保留 1 組。
// 這一組與後面的組別先釋放視窗與圖片 (位移後重新建立)，設定則整組搬移
static void ImgDeleteGroup(int k) {
    if (g_imgCount <= 1 || k < 0 || k >= g_imgCount) return;
    int zk = g_img[k].z;
    g_imgDrag.mode = 0;
    for (int j = k; j < g_imgCount; ++j) ImgDestroy(j);
    for (int j = k; j < g_imgCount - 1; ++j) g_img[j] = g_img[j + 1];
    int last = g_imgCount - 1;
    ImgSetDefaults(last);
    --g_imgCount;
    for (int j = 0; j < g_imgCount; ++j) {
        if (g_img[j].z > zk) g_img[j].z--;
    }
    if (!g_imgStage) WritePrivateProfileStringW(ImgSec(last).c_str(), NULL, NULL, g_iniPath.c_str());   // 刪掉最後一個 [ImageN] 區段
    for (int j = 0; j < g_imgCount; ++j) ImgSaveAll(j);   // 編號與層級都可能變了
    if (!g_imgStage) SaveInt(L"ImageCount", g_imgCount);
    ImgSyncAll();
}

// 「取消」或關閉設定視窗：回到基準值，只重建有變更的組別
static void ImgStageCancel() {
    if (!g_imgStage) return;
    g_imgDrag.mode = 0;
    bool changed[kImgGroups];
    for (int i = 0; i < kImgGroups; ++i) {
        bool was = i < g_imgBaseCount, is = i < g_imgCount;
        changed[i] = was != is || (was && (g_img[i].uid != g_imgBase[i].uid || !ImgCfgSame(g_img[i], g_imgBase[i])));
    }
    for (int i = 0; i < kImgGroups; ++i) {
        if (changed[i]) ImgDestroy(i);   // 便利貼還在編輯時，先存檔 / 詢問
    }
    for (int i = 0; i < kImgGroups; ++i) {
        if (!changed[i]) continue;
        if (i < g_imgBaseCount) static_cast<ImgCfg&>(g_img[i]) = g_imgBase[i];
        else ImgSetDefaults(i);
    }
    g_imgCount = g_imgBaseCount;
    g_imgMaster = g_imgBaseMaster;
    g_imgStage = false;
    if (IsWindow(g_hWnd)) ImgSyncAll();   // 結束程式中就不用重建視窗
}

static bool ImgBrowse(HWND owner, std::wstring& path) {
    wchar_t file[MAX_PATH * 2];
    file[0] = 0;
    if (!path.empty()) lstrcpynW(file, path.c_str(), MAX_PATH * 2);
    std::wstring filter = T(S_IMG_FILTER);
    filter.push_back(L'\0');
    filter += L"*.jpg;*.jpeg;*.png;*.gif";
    filter.push_back(L'\0');
    filter.push_back(L'\0');
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    path = file;
    return true;
}

