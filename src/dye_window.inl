// ClientManager 模組：染色小幫手：視窗 (繪製 / 提示 / 按鍵 / 視窗程序)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
static int DyeRowY(int n) { return 204 + n * 28; }
// 右側各模式的設定列：一般 = 符合後選取 (第 0 列)；近似 = 排序、公式、距離、最少符合、符合後選取；自動 = 部位 x2、最少符合、重試、符合後選取
static int DyeRowNeed() { return g_dye.mode == DYE_MODE_AUTO ? 2 : 3; }
static int DyeRowClick() { return g_dye.mode == DYE_MODE_NORMAL ? 0 : 4; }   // 右側設定區的每一列 (和左側共用同一組列：列高 24、間距 28)
static const int kDyeTryVal[4] = { 10, 30, 100, 0 };

static int DyeS(int v) { return MulDiv(v, g_dyeDpi, 96); }

static bool DyeBtnActive(int id) {
    if (id >= DB_NEAR0 && id <= DB_ALGO2) return g_dye.mode == DYE_MODE_NEAR;
    if (id >= DB_PART0 && id <= DB_PART5) return g_dye.mode == DYE_MODE_AUTO;
    if (id >= DB_TRY0 && id <= DB_TRY3) return g_dye.mode == DYE_MODE_AUTO;
    if (id >= DB_NEED2 && id <= DB_NEED4) return g_dye.mode == DYE_MODE_AUTO || g_dye.mode == DYE_MODE_NEAR;
    if (id >= DB_HIST0 && id <= DB_HIST9) return id - DB_HIST0 < g_dye.histN;
    if (id == DB_TRASH) return g_dye.histN > 0;
    return true;   // 「符合之後選取顏色」在每個模式都可以用
}

static bool DyeBtnEnabled(int id) {
    if (id == DB_NEXT) return DyeNavEnabled(true);
    if (id == DB_PREV) return DyeNavEnabled(false);
    if (id == DB_M2) return g_dye.count != 1;                                     // 單一選色沒有自動挑選
    if (id >= DB_CUR1 && id <= DB_CUR4) return g_dye.count != 1;                  // 單一選色只有一個取樣點
    if (id == DB_NEAR1) return g_dye.count != 1;                                  // 單一選色沒有「最多接近色」
    if (id >= DB_NEED2 && id <= DB_NEED4) {                                       // 單一選色沒有「最少符合」；近似模式只有「自訂接近色」用得到
        if (g_dye.count == 1) return false;
        if (g_dye.mode == DYE_MODE_NEAR && g_dye.nearMode != 2) return false;
        return true;
    }
    return true;
}

static RECT DyeRect(int id) {   // 未縮放的版面 (客戶區座標)
    RECT r = { 0, 0, 0, 0 };
    if (id == DB_CLOSE) { r.left = kDyeW - 12 - 22; r.top = 4; r.right = kDyeW - 12; r.bottom = 26; }
    else if (id == DB_SET) { r.left = kDyeW - 12 - 22 - 26; r.top = 4; r.right = r.left + 22; r.bottom = 26; }
    else if (id == DB_SWATCH) { r.left = 12; r.top = 64; r.right = 122; r.bottom = 116; }
    else if (id == DB_PICK) { r.left = 238; r.top = 92; r.right = 316; r.bottom = 116; }
    else if (id == DB_TYPE1) { r.left = 412; r.top = 36; r.right = 478; r.bottom = 60; }
    else if (id == DB_TYPE5) { r.left = 482; r.top = 36; r.right = 548; r.bottom = 60; }
    else if (id >= DB_M0 && id <= DB_M2) { r.left = 340; r.right = 548; r.top = 92 + (id - DB_M0) * 28; r.bottom = r.top + 24; }
    else if (id >= DB_FAV0 && id <= DB_FAV10) { r.left = 12 + (id - DB_FAV0) * 28; r.right = r.left + 24; r.top = 148; r.bottom = 172; }
    else if (id >= DB_HIST0 && id <= DB_HIST9) { r.left = 12 + (id - DB_HIST0) * 28; r.right = r.left + 24; r.top = 204; r.bottom = 228; }
    else if (id == DB_TRASH) { r.left = 12 + g_dye.histN * 28; r.right = r.left + 24; r.top = 204; r.bottom = 228; }
    else if (id >= DB_CUR0 && id <= DB_CUR4) { r.left = 12 + (id - DB_CUR0) * 62; r.right = r.left + 56; r.top = 260; r.bottom = 296; }
    else if (id == DB_STARTSTOP) { r.left = 12; r.top = 304; r.right = 152; r.bottom = 340; }
    else if (id == DB_PREV) { r.left = 158; r.top = 304; r.right = 234; r.bottom = 340; }
    else if (id == DB_NEXT) { r.left = 240; r.top = 304; r.right = 316; r.bottom = 340; }
    else if (id >= DB_NEAR0 && id <= DB_NEAR2) { r.left = 340 + (id - DB_NEAR0) * 71; r.right = r.left + 66; r.top = DyeRowY(0); r.bottom = r.top + 24; }
    else if (id >= DB_ALGO0 && id <= DB_ALGO2) { r.left = 340 + (id - DB_ALGO0) * 71; r.right = r.left + 66; r.top = DyeRowY(1); r.bottom = r.top + 24; }
    else if (id == DB_ACLICK) { r.left = 506; r.top = DyeRowY(DyeRowClick()) + 1; r.right = 548; r.bottom = r.top + 22; }
    else if (id >= DB_PART0 && id <= DB_PART5) {
        int i = id - DB_PART0;
        r.left = 416 + (i % 3) * 45; r.right = r.left + 41; r.top = DyeRowY(i / 3); r.bottom = r.top + 24;
    }
    else if (id >= DB_NEED2 && id <= DB_NEED4) { r.left = 416 + (id - DB_NEED2) * 45; r.right = r.left + 41; r.top = DyeRowY(DyeRowNeed()); r.bottom = r.top + 24; }
    else if (id >= DB_TRY0 && id <= DB_TRY3) { r.left = 416 + (id - DB_TRY0) * 34; r.right = r.left + 30; r.top = DyeRowY(3); r.bottom = r.top + 24; }
    return r;
}

static RECT DyeRectS(int id) {
    RECT r = DyeRect(id);
    r.left = DyeS(r.left);
    r.top = DyeS(r.top);
    r.right = DyeS(r.right);
    r.bottom = DyeS(r.bottom);
    return r;
}

static int DyeHitTest(int x, int y) {
    for (int id = 1; id < DB__COUNT; ++id) {
        if (!DyeBtnActive(id)) continue;
        RECT r = DyeRectS(id);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return id;
    }
    return 0;
}

// 「接近距離」輸入框顯示目前的距離 (整數，三種公式共用)
static void DyeSyncDistEdit() {
    if (!g_dyeEdit2) return;
    wchar_t b[16];
    wsprintfW(b, L"%d", g_dye.nearDist);
    g_dyeSetEdit = true;
    SetWindowTextW(g_dyeEdit2, b);
    g_dyeSetEdit = false;
}

static void DyeLayoutEdits() {
    if (g_dyeEdit) SetWindowPos(g_dyeEdit, NULL, DyeS(132), DyeS(92), DyeS(100), DyeS(24), SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_dyeEdit2) {
        SetWindowPos(g_dyeEdit2, NULL, DyeS(416), DyeS(DyeRowY(2)), DyeS(60), DyeS(24), SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(g_dyeEdit2, g_dye.mode == DYE_MODE_NEAR ? SW_SHOWNA : SW_HIDE);       // 近似模式一律顯示，只有「自訂接近色」可以輸入
        EnableWindow(g_dyeEdit2, g_dye.nearMode == 2);
    }
}

static void DyeSetTarget(int rgb, bool updateEdit) {
    g_dye.target = rgb & 0xFFFFFF;
    DyeSaveAll();
    if (updateEdit && g_dyeEdit) {
        wchar_t b[16];
        DyeHex(g_dye.target, b);
        g_dyeSetEdit = true;
        SetWindowTextW(g_dyeEdit, b);
        g_dyeSetEdit = false;
    }
    if (g_dyeWnd) InvalidateRect(g_dyeWnd, NULL, FALSE);
}

static void DyeMakeFonts() {
    if (g_dyeFont) DeleteObject(g_dyeFont);
    if (g_dyeFontS) DeleteObject(g_dyeFontS);
    g_dyeFont = CreateFontW(-DyeS(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft JhengHei UI");
    g_dyeFontS = CreateFontW(-DyeS(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft JhengHei UI");
    if (g_dyeEdit) SendMessageW(g_dyeEdit, WM_SETFONT, (WPARAM)g_dyeFont, TRUE);
    if (g_dyeEdit2) SendMessageW(g_dyeEdit2, WM_SETFONT, (WPARAM)g_dyeFont, TRUE);
}

static COLORREF DyeTextOn(int rgb) {
    int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    return (r * 299 + g * 587 + b * 114) / 1000 > 140 ? RGB(0, 0, 0) : RGB(255, 255, 255);
}

static COLORREF DyeRgb(int c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }

static void DyeFill(HDC dc, const RECT& rc, COLORREF col) {
    HBRUSH b = CreateSolidBrush(col);
    FillRect(dc, &rc, b);
    DeleteObject(b);
}

static void DyeText(HDC dc, const wchar_t* s, RECT rc, UINT fmt, COLORREF col, HFONT font) {
    HGDIOBJ of = SelectObject(dc, font);
    SetTextColor(dc, col);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &rc, fmt);
    SelectObject(dc, of);
}

static void DyeDrawBtn(HDC dc, const RECT& rc, COLORREF fill, COLORREF border, const wchar_t* text, COLORREF txt, HFONT font, bool allowHot = true) {
    if (allowHot && fill == RGB(253, 253, 253) && g_dyeTipId > 0 && g_dyeTipId < DB__COUNT) {   // 白色按鈕：滑鼠移上去時變淡藍色底與藍色外框
        const RECT hot = DyeRectS(g_dyeTipId);
        if (EqualRect(&hot, &rc)) {
            fill = RGB(229, 239, 251);
            border = RGB(120, 170, 230);
        }
    }
    DyeFill(dc, rc, border);
    RECT in = rc;
    InflateRect(&in, -1, -1);
    DyeFill(dc, in, fill);
    if (text && *text) {
        RECT t = rc;
        InflateRect(&t, -DyeS(3), 0);
        DyeText(dc, text, t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, txt, font);
    }
}

// 正方形顏色方塊：灰色外框、裡面一層白色、再來才是顏色；顏色等於目標色時外框變淡藍色 (往外擴一圈，不影響白框與色塊的大小)
static void DyeDrawSquare(HDC dc, const RECT& rc, int rgb, bool selected) {
    const COLORREF blue = RGB(110, 185, 255);
    if (selected) {
        RECT o = rc;
        InflateRect(&o, DyeS(1), DyeS(1));
        DyeFill(dc, o, blue);
    }
    DyeFill(dc, rc, selected ? blue : RGB(150, 150, 150));
    RECT in = rc;
    InflateRect(&in, -DyeS(1), -DyeS(1));
    DyeFill(dc, in, RGB(255, 255, 255));
    InflateRect(&in, -DyeS(2), -DyeS(2));
    DyeFill(dc, in, DyeRgb(rgb));
}

// 以 (cx, cy) 這個「像素邊界」為中心畫一個左右、上下完全對稱的粗 X (每個象限用同一組方塊，鏡射過去)
static void DyeDrawBoldX(HDC dc, int cx, int cy, int d, COLORREF col, int u, bool thick = true) {
    HBRUSH br = CreateSolidBrush(col);
    for (int k = 0; k < d; ++k) {
        const int ks[3][2] = { { k, k }, { k + 1, k }, { k, k + 1 } };
        for (int s = 0; s < (thick ? 3 : 1); ++s) {
            for (int q = 0; q < 4; ++q) {
                int sx = (q & 1) ? 1 : -1, sy = (q & 2) ? 1 : -1;
                int a0 = ks[s][0] * u, b0 = ks[s][1] * u;
                RECT r;
                r.left = sx > 0 ? cx + a0 : cx - a0 - u;
                r.right = r.left + u;
                r.top = sy > 0 ? cy + b0 : cy - b0 - u;
                r.bottom = r.top + u;
                FillRect(dc, &r, br);
            }
        }
    }
    DeleteObject(br);
}

// 清除全部歷史：灰框白底的方塊裡一個紅色的 X
static void DyeDrawTrash(HDC dc, const RECT& rc) {
    DyeFill(dc, rc, RGB(150, 150, 150));
    RECT in = rc;
    InflateRect(&in, -1, -1);
    DyeFill(dc, in, RGB(255, 255, 255));
    DyeDrawBoldX(dc, (rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2, 4, RGB(220, 40, 40), std::max(1, DyeS(1)));
}

static void DyeDrawSwitch(HDC dc, const RECT& rc, bool on) {
    if (!ImgEnsureGdip()) return;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float x = (float)rc.left, y = (float)rc.top, w = (float)(rc.right - rc.left), h = (float)(rc.bottom - rc.top);
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, h, h, 90.0f, 180.0f);
    path.AddArc(x + w - h, y, h, h, 270.0f, 180.0f);
    path.CloseFigure();
    Gdiplus::SolidBrush bg(on ? Gdiplus::Color(255, 64, 64, 255) : Gdiplus::Color(255, 150, 150, 150));
    g.FillPath(&bg, &path);
    float pad = (float)DyeS(3), d = h - 2.0f * pad;
    float kx = on ? x + w - d - pad : x + pad;
    Gdiplus::SolidBrush knob(Gdiplus::Color(255, 255, 255, 255));
    g.FillEllipse(&knob, kx, y + pad, d, d);
}

// 依狀態文字長度決定視窗高度：「狀態」分類框永遠顯示，內容有幾行就長多高
static void DyeRelayout(HWND h) {
    const std::wstring st = DyeStatusText();
    HDC dc = GetDC(h);
    HGDIOBJ of = SelectObject(dc, g_dyeFont);
    RECT r2 = { 0, 0, DyeS(kDyeW - 24 - 20), 0 };
    DrawTextW(dc, st.c_str(), -1, &r2, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    g_dyeStatH = r2.bottom + DyeS(50);   // 分類框上下與文字的距離相同 + 框底與視窗邊緣的距離
    SelectObject(dc, of);
    ReleaseDC(h, dc);
    int wantW = DyeS(kDyeW), wantH = DyeS(kDyeH0) + g_dyeStatH;
    RECT wr;
    GetWindowRect(h, &wr);
    if (wr.right - wr.left != wantW || wr.bottom - wr.top != wantH)
        SetWindowPos(h, NULL, 0, 0, wantW, wantH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// 色塊的提示文字：色碼 / 刪除所有歷史記錄 (自己畫的小視窗，滑鼠停在色塊上 0.4 秒後顯示)
static bool DyeTipText(int id, wchar_t* out, int n) {
    int rgb = -1;
    out[0] = 0;
    if (id == DB_SWATCH) { lstrcpynW(out, T(S_DYE_TIP_SWATCH), n); return true; }
    if (id == DB_SET) { lstrcpynW(out, T(S_DYE_SETTIP), n); return true; }
    if (id >= DB_M0 && id <= DB_M2) { lstrcpynW(out, T(S_DYE_TIP_MODE0 + (id - DB_M0)), n); return true; }
    if (id >= DB_ALGO0 && id <= DB_ALGO2) { lstrcpynW(out, T(S_DYE_TIP_ALGO0 + (id - DB_ALGO0)), n); return true; }
    if (id >= DB_NEAR0 && id <= DB_NEAR2) { lstrcpynW(out, T(S_DYE_TIP_NEAR0 + (id - DB_NEAR0)), n); return true; }
    if (id >= DB_FAV0 && id <= DB_FAV10) rgb = g_dye.fav[id - DB_FAV0];
    else if (id >= DB_HIST0 && id <= DB_HIST9) {
        if (id - DB_HIST0 < g_dye.histN) rgb = g_dye.hist[id - DB_HIST0];
    } else if (id >= DB_CUR0 && id <= DB_CUR4) {
        if (id - DB_CUR0 < g_dyeSt.curN) rgb = (int)g_dyeSt.cur[id - DB_CUR0];
    } else if (id == DB_TRASH && g_dye.histN > 0) {
        lstrcpynW(out, T(S_DYE_TRASHTIP), n);
        return true;
    }
    if (rgb < 0) return false;
    DyeHex(rgb, out);
    return true;
}

static LRESULT CALLBACK DyeTipProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        DyeFill(dc, rc, RGB(255, 255, 225));
        HBRUSH fb = CreateSolidBrush(RGB(118, 118, 118));
        FrameRect(dc, &rc, fb);
        DeleteObject(fb);
        InflateRect(&rc, -DyeS(6), -DyeS(3));
        DyeText(dc, g_dyeTipText, rc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX, RGB(0, 0, 0), g_dyeFont);
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void DyeHideTip() {
    if (g_dyeTipWnd && IsWindowVisible(g_dyeTipWnd)) ShowWindow(g_dyeTipWnd, SW_HIDE);
}

static void DyeShowTip() {
    if (!g_dyeTipWnd) return;
    HDC dc = GetDC(g_dyeTipWnd);
    HGDIOBJ of = SelectObject(dc, g_dyeFont);
    RECT m = { 0, 0, DyeS(280), 0 };   // 說明文字最寬 280，超過就換行
    DrawTextW(dc, g_dyeTipText, -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, of);
    ReleaseDC(g_dyeTipWnd, dc);
    int w = m.right + DyeS(12), hgt = m.bottom + DyeS(6);
    POINT cp;
    GetCursorPos(&cp);
    int x = cp.x + DyeS(14), y = cp.y + DyeS(22);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST), &mi)) {
        if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
        if (y + hgt > mi.rcWork.bottom) y = cp.y - hgt - DyeS(8);
    }
    SetWindowPos(g_dyeTipWnd, HWND_TOPMOST, x, y, w, hgt, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_dyeTipWnd, NULL, TRUE);
}

static void DyeDrawTitleIcon(HDC dc, int x, int y, int sz);   // 定義在工作列圖示的程式碼旁

// 選項按鈕：選中 = 藍底白字，不可用 = 反灰
static void DyeDrawChoice(HDC dc, int id, const wchar_t* text, bool on) {
    RECT r = DyeRectS(id);
    if (!DyeBtnEnabled(id)) DyeDrawBtn(dc, r, RGB(235, 235, 235), RGB(210, 210, 210), text, RGB(160, 160, 160), g_dyeFont);
    else DyeDrawBtn(dc, r, on ? RGB(64, 64, 255) : RGB(253, 253, 253), on ? RGB(64, 64, 255) : RGB(172, 172, 172), text, on ? RGB(255, 255, 255) : RGB(0, 0, 0), g_dyeFont);
}

// 標題列按鈕 (設定 / 關閉) 滑鼠移上去時的外框
static void DyeDrawHot(HDC dc, RECT r) {
    DyeFill(dc, r, RGB(229, 239, 251));
    HBRUSH fb = CreateSolidBrush(RGB(120, 170, 230));
    FrameRect(dc, &r, fb);
    DeleteObject(fb);
}

static void DyeDrawGear(HDC dc, int cx, int cy, int rad, COLORREF color, int width) {
    const int teeth = 8;
    POINT p[teeth * 4];
    const double step = 2.0 * 3.14159265358979 / teeth;
    const double at[4] = { -0.30, -0.17, 0.17, 0.30 };   // 齒根、齒頂、齒頂、齒根 (以一個齒距為 1)
    for (int i = 0; i < teeth; ++i) {
        for (int k = 0; k < 4; ++k) {
            double a = (i + at[k]) * step, r = (k == 1 || k == 2) ? rad : rad * 0.72;
            p[i * 4 + k].x = cx + (LONG)floor(cos(a) * r + 0.5);
            p[i * 4 + k].y = cy + (LONG)floor(sin(a) * r + 0.5);
        }
    }
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Polygon(dc, p, teeth * 4);
    int in = std::max(2, rad * 3 / 10);
    Ellipse(dc, cx - in, cy - in, cx + in + 1, cy + in + 1);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static void DyePaint(HWND h) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(h, &ps);
    RECT cr;
    GetClientRect(h, &cr);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, cr.right, cr.bottom);
    HGDIOBJ ob = SelectObject(dc, bmp);
    const COLORREF kBg = RGB(243, 243, 243), kBtn = RGB(253, 253, 253), kBord = RGB(172, 172, 172), kText = RGB(0, 0, 0), kWhite = RGB(255, 255, 255);
    const COLORREF kDisFill = RGB(235, 235, 235), kDisBord = RGB(210, 210, 210), kDisText = RGB(160, 160, 160), kGray = RGB(110, 110, 110);
    DyeFill(dc, cr, kBg);

    // 標題列 (自己畫：不論是否為前景都維持相同顏色，關閉鈕與下面的內容靠右對齊)
    RECT tb = { 0, 0, cr.right, DyeS(kDyeTitleH) };
    DyeFill(dc, tb, kWhite);
    RECT tl = { 0, DyeS(kDyeTitleH) - 1, cr.right, DyeS(kDyeTitleH) };
    DyeFill(dc, tl, RGB(222, 222, 222));
    int ic = DyeS(18);
    DyeDrawTitleIcon(dc, DyeS(12), (DyeS(kDyeTitleH) - ic) / 2, ic);
    RECT tt = { DyeS(12) + ic + DyeS(6), 0, DyeS(300), DyeS(kDyeTitleH) };
    DyeText(dc, T(S_DYE_TITLE), tt, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kText, g_dyeFont);
    if (g_dyeTipId == DB_CLOSE) DyeDrawHot(dc, DyeRectS(DB_CLOSE));
    if (g_dyeTipId == DB_SET) DyeDrawHot(dc, DyeRectS(DB_SET));
    {
        RECT x = DyeRectS(DB_CLOSE);
        DyeDrawBoldX(dc, (x.left + x.right) / 2, (x.top + x.bottom) / 2, std::max(4, DyeS(5)), RGB(120, 120, 120), std::max(1, DyeS(1)), false);
    }

    {   // 詳細設定：空心齒輪
        RECT g = DyeRectS(DB_SET);
        DyeDrawGear(dc, (g.left + g.right) / 2, (g.top + g.bottom) / 2, std::max(7, DyeS(8)), RGB(120, 120, 120), std::max(1, DyeS(1)));
    }

    // 左半邊：目標顏色
    const UINT lf = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX;
    const UINT lv = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
    { RECT r = { DyeS(12), DyeS(36), DyeS(316), DyeS(60) }; DyeText(dc, T(S_DYE_TARGET), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(132), DyeS(64), DyeS(316), DyeS(88) }; DyeText(dc, T(S_DYE_COLORCODE), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(12), DyeS(120), DyeS(330), DyeS(144) }; DyeText(dc, T(S_DYE_FAVTITLE), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(12), DyeS(176), DyeS(330), DyeS(200) }; DyeText(dc, T(S_DYE_HISTTITLE), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(12), DyeS(232), DyeS(330), DyeS(256) }; DyeText(dc, T(S_DYE_CURTITLE), r, lv, kText, g_dyeFont); }

    wchar_t hx[16], t[64];
    DyeHex(g_dye.target, hx);
    DyeDrawBtn(dc, DyeRectS(DB_SWATCH), DyeRgb(g_dye.target), kBord, hx, DyeTextOn(g_dye.target), g_dyeFont);
    DyeDrawBtn(dc, DyeRectS(DB_PICK), kBtn, kBord, T(S_DYE_PICK), kText, g_dyeFont);
    // 常用色 / 歷史色
    for (int i = 0; i < kDyeFavN; ++i) DyeDrawSquare(dc, DyeRectS(DB_FAV0 + i), g_dye.fav[i], g_dye.fav[i] == g_dye.target);
    if (g_dye.histN == 0) {
        RECT r = { DyeS(12), DyeS(204), DyeS(120), DyeS(228) };
        DyeText(dc, T(S_DYE_NONE), r, lv, kGray, g_dyeFont);
    } else {
        for (int i = 0; i < g_dye.histN; ++i) DyeDrawSquare(dc, DyeRectS(DB_HIST0 + i), g_dye.hist[i], g_dye.hist[i] == g_dye.target);
        DyeDrawTrash(dc, DyeRectS(DB_TRASH));
    }
    // 目前挑選顏色 (遊戲下方 1~5 的取樣色)，還沒有挑選時顯示「無」
    for (int i = 0; i < 5; ++i) {
        RECT r = DyeRectS(DB_CUR0 + i);
        if (i < g_dyeSt.curN) {
            int c = (int)g_dyeSt.cur[i];
            DyeHex(c, hx);
            DyeDrawBtn(dc, r, DyeRgb(c), kBord, hx, DyeTextOn(c), g_dyeFontS);
        } else if (g_dye.count == 1 && i > 0) {   // 單一選色：第 2~5 個反灰
            DyeDrawBtn(dc, r, kDisFill, kDisBord, T(S_DYE_NONE), kDisText, g_dyeFont);
        } else {
            DyeDrawBtn(dc, r, kBtn, kBord, T(S_DYE_NONE), kGray, g_dyeFont, false);   // 還沒有挑選：點了沒反應，不做 hover 樣式
        }
    }
    // 開始 / 停止、上一個、下一個
    DyeDrawBtn(dc, DyeRectS(DB_STARTSTOP), kBtn, kBord, T(g_dyeBusy ? S_DYE_STOP : S_DYE_START), kText, g_dyeFont);
    for (int k = 0; k < 2; ++k) {
        int id = k ? DB_NEXT : DB_PREV;
        bool en = DyeBtnEnabled(id);
        DyeDrawBtn(dc, DyeRectS(id), en ? kBtn : kDisFill, en ? kBord : kDisBord, T(k ? S_DYE_NEXT : S_DYE_PREV), en ? kText : kDisText, g_dyeFont);
    }

    // 右半邊：染劑類型、選擇模式、各模式的設定
    { RECT r = { DyeS(340), DyeS(36), DyeS(410), DyeS(60) }; DyeText(dc, T(S_DYE_TYPELBL), r, lv, kText, g_dyeFont); }
    DyeDrawChoice(dc, DB_TYPE1, T(S_DYE_TYPE1), g_dye.count == 1);
    DyeDrawChoice(dc, DB_TYPE5, T(S_DYE_TYPE5), g_dye.count != 1);
    { RECT r = { DyeS(340), DyeS(64), DyeS(548), DyeS(88) }; DyeText(dc, T(S_DYE_SELMODE), r, lv, kText, g_dyeFont); }
    for (int i = 0; i < 3; ++i) DyeDrawChoice(dc, DB_M0 + i, T(S_DYE_MODE0 + i), g_dye.mode == i);
    {
        RECT r = { DyeS(340), DyeS(176), DyeS(548), DyeS(200) };
        DyeText(dc, T(g_dye.mode == DYE_MODE_NEAR ? S_DYE_NEARSET : (g_dye.mode == DYE_MODE_AUTO ? S_DYE_AUTOSET : S_DYE_NORMALSET)), r, lv, kText, g_dyeFont);
    }
    // 符合之後選取顏色：一般模式在第 0 列，近似模式與自動挑選在最後一列
    {
        int rc = DyeRowClick();
        RECT r = { DyeS(340), DyeS(DyeRowY(rc)), DyeS(500), DyeS(DyeRowY(rc) + 24) };
        DyeText(dc, T(S_DYE_AUTOCLICK), r, lv, kText, g_dyeFont);
    }
    DyeDrawSwitch(dc, DyeRectS(DB_ACLICK), g_dye.autoClick != 0);
    if (g_dye.mode == DYE_MODE_NEAR) {
        for (int i = 0; i < 3; ++i) DyeDrawChoice(dc, DB_NEAR0 + i, T(S_DYE_NEAR0 + i), g_dye.nearMode == i);
        for (int i = 0; i < 3; ++i) DyeDrawChoice(dc, DB_ALGO0 + i, T(S_DYE_ALGO0 + i), g_dye.nearAlgo == i);
        // 接近距離與最少符合一律顯示，只有「自訂接近色」時才能使用，其他時候反灰
        const bool custom = g_dye.nearMode == 2;
        RECT l = { DyeS(340), DyeS(DyeRowY(2)), DyeS(414), DyeS(DyeRowY(2) + 24) };
        DyeText(dc, T(S_DYE_NEARDIST), l, lv, custom ? kText : kDisText, g_dyeFont);
        lstrcpyW(t, L"(1 ~ 100)");
        RECT rg = { DyeS(482), DyeS(DyeRowY(2)), DyeS(548), DyeS(DyeRowY(2) + 24) };
        DyeText(dc, t, rg, lv, custom ? kGray : kDisText, g_dyeFont);
        RECT l3 = { DyeS(340), DyeS(DyeRowY(3)), DyeS(414), DyeS(DyeRowY(3) + 24) };
        DyeText(dc, T(S_DYE_NEED), l3, lv, DyeBtnEnabled(DB_NEED2) ? kText : kDisText, g_dyeFont);
        for (int i = 0; i < 3; ++i) {
            wsprintfW(t, T(S_DYE_NEEDFMT), i + 2);
            DyeDrawChoice(dc, DB_NEED2 + i, t, g_dye.nearNeed == i + 2);
        }
    } else if (g_dye.mode == DYE_MODE_AUTO) {
        RECT l2 = { DyeS(340), DyeS(DyeRowY(0)), DyeS(414), DyeS(DyeRowY(0) + 24) };
        DyeText(dc, T(S_DYE_PARTSEL), l2, lv, kText, g_dyeFont);
        for (int i = 0; i < 6; ++i) {
            t[0] = (wchar_t)(L'A' + i);
            t[1] = 0;
            DyeDrawChoice(dc, DB_PART0 + i, t, g_dye.autoPart == i);
        }
        RECT l3 = { DyeS(340), DyeS(DyeRowY(2)), DyeS(414), DyeS(DyeRowY(2) + 24) };
        DyeText(dc, T(S_DYE_NEED), l3, lv, kText, g_dyeFont);
        for (int i = 0; i < 3; ++i) {
            wsprintfW(t, T(S_DYE_NEEDFMT), i + 2);
            DyeDrawChoice(dc, DB_NEED2 + i, t, g_dye.autoNeed == i + 2);
        }
        RECT l4 = { DyeS(340), DyeS(DyeRowY(3)), DyeS(414), DyeS(DyeRowY(3) + 24) };
        DyeText(dc, T(S_DYE_TRYSEL), l4, lv, kText, g_dyeFont);
        for (int i = 0; i < 4; ++i) {
            if (kDyeTryVal[i] == 0) lstrcpyW(t, T(S_DYE_UNLIM));
            else wsprintfW(t, L"%d", kDyeTryVal[i]);
            DyeDrawChoice(dc, DB_TRY0 + i, t, g_dye.autoMaxTry == kDyeTryVal[i]);
        }
    }

    // 狀態：分類框永遠顯示，文字上下與框線的距離相同
    const std::wstring st = DyeStatusText();
    {
        const int gap = DyeS(12);
        RECT box = { DyeS(12), DyeS(kDyeH0) + DyeS(8), DyeS(kDyeW - 12), DyeS(kDyeH0) + g_dyeStatH - DyeS(18) };
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(190, 190, 190));
        HGDIOBJ op = SelectObject(dc, pen);
        HGDIOBJ ob2 = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, box.left, box.top, box.right, box.bottom);
        SelectObject(dc, ob2);
        SelectObject(dc, op);
        DeleteObject(pen);
        // 標題 (蓋住框線)
        HGDIOBJ of = SelectObject(dc, g_dyeFont);
        SIZE sz;
        GetTextExtentPoint32W(dc, T(S_DYE_STATUSBOX), lstrlenW(T(S_DYE_STATUSBOX)), &sz);
        SelectObject(dc, of);
        RECT cap = { box.left + DyeS(8), box.top - sz.cy / 2, box.left + DyeS(8) + sz.cx + DyeS(8), box.top + sz.cy / 2 + 1 };
        DyeFill(dc, cap, kBg);
        RECT ct = { cap.left + DyeS(4), cap.top, cap.right, cap.bottom };
        DyeText(dc, T(S_DYE_STATUSBOX), ct, lv, kText, g_dyeFont);
        RECT tx = { box.left + DyeS(10), box.top + gap, box.right - DyeS(10), box.bottom - gap };
        DyeText(dc, st.c_str(), tx, DT_LEFT | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX, kText, g_dyeFont);
    }

    // 外框
    HBRUSH fb = CreateSolidBrush(RGB(140, 140, 140));
    FrameRect(dc, &cr, fb);
    DeleteObject(fb);

    BitBlt(wdc, 0, 0, cr.right, cr.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

static void DyePickColor() {
    static COLORREF custom[16];
    CHOOSECOLORW cc;
    ZeroMemory(&cc, sizeof(cc));
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = g_dyeWnd;
    cc.rgbResult = DyeRgb(g_dye.target);
    cc.lpCustColors = custom;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&cc)) DyeSetTarget((GetRValue(cc.rgbResult) << 16) | (GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult), true);
}

static void DyeOnClick(int id, bool right) {
    if (id == 0 || !DyeBtnEnabled(id)) return;
    if (right) {
        if (id == DB_SWATCH) {   // 在目標顏色上按右鍵：立刻把這個顏色加入歷史色彩
            DyePushHistory(g_dye.target);
            DyeSaveAll();
            InvalidateRect(g_dyeWnd, NULL, FALSE);
        } else if (id >= DB_FAV0 && id <= DB_FAV10) {
            // 右鍵：把目前的目標色存入這一格，舊顏色暫存在記憶體；
            // 再按一次右鍵時，如果這格的顏色就是目標色，就把舊顏色還原 (避免誤存)
            int k = id - DB_FAV0;
            if (g_dye.fav[k] != g_dye.target) {
                g_dyeFavOld[k] = g_dye.fav[k];
                g_dyeFavOldValid[k] = true;
                g_dye.fav[k] = g_dye.target;
            } else if (g_dyeFavOldValid[k]) {
                g_dye.fav[k] = g_dyeFavOld[k];
                g_dyeFavOldValid[k] = false;
            }
            DyeSaveAll();
            InvalidateRect(g_dyeWnd, NULL, FALSE);
        } else if (id >= DB_HIST0 && id <= DB_HIST9) {   // 右鍵：刪除這一筆歷史色
            int k = id - DB_HIST0;
            for (int i = k; i + 1 < g_dye.histN; ++i) g_dye.hist[i] = g_dye.hist[i + 1];
            if (g_dye.histN > 0) g_dye.hist[--g_dye.histN] = -1;
            DyeSaveAll();
            InvalidateRect(g_dyeWnd, NULL, FALSE);
        }
        return;
    }
    if (id == DB_CLOSE) {
        DestroyWindow(g_dyeWnd);
        return;
    }
    if (id == DB_SET) {
        g_dyeFromGear = true;   // 這時畫面就在設定視窗上：提示放在設定頁裡
        ShowSettingsDialog(SP_DYE);
        g_dyeFromGear = false;
        return;
    }
    if (id == DB_SWATCH) {
        DyePickColor();
        return;
    }
    if (id == DB_PICK) {   // 隨機：把目標顏色換成隨機的顏色
        static bool seeded = false;
        if (!seeded) {
            srand((unsigned)GetTickCount() ^ (unsigned)(UINT_PTR)g_dyeWnd);
            seeded = true;
        }
        DyeSetTarget(((rand() & 0xFF) << 16) | ((rand() & 0xFF) << 8) | (rand() & 0xFF), true);
        return;
    }
    if (id == DB_TYPE1 || id == DB_TYPE5) {
        if (g_dye.count != (id == DB_TYPE1 ? 1 : 5)) {   // 取樣點數不同，舊的搜尋結果不能再用
            g_dyeSt.valid = false;
            g_dyeSt.hits.clear();
            g_dyeSt.curN = 0;
            g_dyeSt.idx = 0;
            DyeStatus(-1);   // 狀態文字也回到初始訊息
        }
        g_dye.count = id == DB_TYPE1 ? 1 : 5;
        if (g_dye.count == 1) {   // 單一選色：沒有自動挑選，近似模式也沒有「最多接近色」
            if (g_dye.mode == DYE_MODE_AUTO) g_dye.mode = DYE_MODE_NORMAL;
            if (g_dye.nearMode == 1) g_dye.nearMode = 0;
        }
    }
    else if (id >= DB_M0 && id <= DB_M2) g_dye.mode = id - DB_M0;
    else if (id >= DB_FAV0 && id <= DB_FAV10) {
        DyeSetTarget(g_dye.fav[id - DB_FAV0], true);
        return;
    } else if (id >= DB_HIST0 && id <= DB_HIST9) {
        DyeSetTarget(g_dye.hist[id - DB_HIST0], true);
        return;
    } else if (id == DB_TRASH) {
        g_dye.histN = 0;
        for (int i = 0; i < kDyeSlots; ++i) g_dye.hist[i] = -1;
    } else if (id >= DB_CUR0 && id <= DB_CUR4) {
        if (id - DB_CUR0 < g_dyeSt.curN) DyeSetTarget((int)g_dyeSt.cur[id - DB_CUR0], true);
        return;
    } else if (id >= DB_NEAR0 && id <= DB_NEAR2) g_dye.nearMode = id - DB_NEAR0;
    else if (id >= DB_ALGO0 && id <= DB_ALGO2) {
        g_dye.nearAlgo = id - DB_ALGO0;
        DyeSyncDistEdit();
    }
    else if (id == DB_ACLICK) g_dye.autoClick = g_dye.autoClick ? 0 : 1;
    else if (id >= DB_PART0 && id <= DB_PART5) g_dye.autoPart = id - DB_PART0;
    else if (id >= DB_NEED2 && id <= DB_NEED4) {
        if (g_dye.mode == DYE_MODE_AUTO) g_dye.autoNeed = id - DB_NEED2 + 2;
        else g_dye.nearNeed = id - DB_NEED2 + 2;
    }
    else if (id >= DB_TRY0 && id <= DB_TRY3) g_dye.autoMaxTry = kDyeTryVal[id - DB_TRY0];
    else if (id == DB_STARTSTOP) DyeCommand(g_dyeBusy ? 4 : 1);
    else if (id == DB_PREV) DyeCommand(3);
    else if (id == DB_NEXT) DyeCommand(2);
    DyeSaveAll();
    DyeLayoutEdits();
    InvalidateRect(g_dyeWnd, NULL, FALSE);
}

// ---- 工作列圖示：主程式圖示 + 右下角疊上「染色劑」小圖示 (做法同設定視窗的齒輪) ----
static const int kDyeIconW = 22, kDyeIconH = 21;
static const unsigned kDyeIconPx[kDyeIconW * kDyeIconH] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0xFFCBFBFB, 0xFF474747, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757, 0xFFA9A9A9,
    0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0xFF474747, 0xFF898989, 0xFF676767, 0xFF474747, 0xFFCBFBFB,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757, 0xFF474747, 0xFF474747,
    0xFF474747, 0xFF898989, 0xFF676767, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF898989, 0xFF898989, 0xFF898989, 0xFF898989, 0xFF676767,
    0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757,
    0xFF898989, 0xFFFBFBFB, 0xFFFBFBFB, 0xFFFBFBFB, 0xFF676767, 0xFF474747, 0xFFCBFBFB, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF898989, 0xFFFBFBFB, 0xFFFBFBFB,
    0xFFFBFBFB, 0xFFFBFBFB, 0xFF676767, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0xFFCBFBFB, 0xFF575757, 0xFFFBDBA9, 0xFFFBFBFB, 0xFFDB5777, 0xFFDB5777, 0xFFDB5777, 0xFFDB5777,
    0xFFDB5777, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFFBFB99,
    0xFFFBFBFB, 0xFFFB9925, 0xFFFB7735, 0xFFFB5735, 0xFFFB4747, 0xFFDB4757, 0xFF474747, 0xFFCBFBFB,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757, 0xFFFBFBA9, 0xFFFBFB99, 0xFFFBCB25, 0xFFFBA925,
    0xFFFB8925, 0xFFEB6735, 0xFFCB4747, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFF474747, 0xFFFBFBA9, 0xFFFBFB99, 0xFFEBEB25, 0xFFEBDB25, 0xFFFBB925, 0xFFEB9925, 0xFFB93535,
    0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFDBFBA9, 0xFFEBFBA9,
    0xFFEBEB25, 0xFFEBEB25, 0xFFEBDB25, 0xFFEBCB25, 0xFFB97715, 0xFF474747, 0xFFCBFBFB, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFA9FBA9, 0xFFCBFBA9, 0xFF89EB15, 0xFFCBEB25, 0xFFEBEB25,
    0xFFEBEB25, 0xFFB99915, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFF474747, 0xFF99FB99, 0xFF15DB15, 0xFF67EB15, 0xFF99EB15, 0xFFDBEB25, 0xFFB9A915, 0xFF474747,
    0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF67B967,
    0xFF15CB15, 0xFF25DB15, 0xFF77EB15, 0xFF89A925, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF678967, 0xFF477735, 0xFFFBFBFB, 0xFF479935,
    0xFF579935, 0xFF575757, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFF575757, 0xFF898989, 0xFF676767, 0xFF474747, 0xFF474747, 0xFF474747, 0xFF474747, 0xFFCBFBFB,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFA9A9A9, 0xFF777777,
    0xFF474747, 0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF474747, 0xFF474747, 0xFFCBFBFB, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
static HICON g_dyeBadgeIcon = NULL;
static int g_dyeBadgeTries = 0;

static void DyeDrawTitleIcon(HDC dc, int x, int y, int sz) {
    if (!ImgEnsureGdip()) return;
    Gdiplus::Bitmap src(kDyeIconW, kDyeIconH, kDyeIconW * 4, PixelFormat32bppARGB, (BYTE*)kDyeIconPx);
    Gdiplus::Graphics gfx(dc);
    gfx.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float sc = (float)sz / (float)std::max(kDyeIconW, kDyeIconH);
    float dw = kDyeIconW * sc, dh = kDyeIconH * sc;
    gfx.DrawImage(&src, Gdiplus::RectF((float)x + ((float)sz - dw) / 2.0f, (float)y + ((float)sz - dh) / 2.0f, dw, dh), 0.0f, 0.0f, (float)kDyeIconW, (float)kDyeIconH, Gdiplus::UnitPixel);
}

static HICON MakeDyeIcon(int sz) {
    if (!ImgEnsureGdip()) return NULL;
    Gdiplus::Bitmap src(kDyeIconW, kDyeIconH, kDyeIconW * 4, PixelFormat32bppARGB, (BYTE*)kDyeIconPx);
    Gdiplus::Bitmap bmp(sz, sz, PixelFormat32bppARGB);
    Gdiplus::Graphics gfx(&bmp);
    gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
    gfx.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float sc = (float)sz / (float)std::max(kDyeIconW, kDyeIconH);
    float dw = kDyeIconW * sc, dh = kDyeIconH * sc;
    gfx.DrawImage(&src, Gdiplus::RectF(((float)sz - dw) / 2.0f, ((float)sz - dh) / 2.0f, dw, dh), 0.0f, 0.0f, (float)kDyeIconW, (float)kDyeIconH, Gdiplus::UnitPixel);
    HICON h = NULL;
    bmp.GetHICON(&h);
    return h;
}

static void DyeApplyBadge(HWND h) {
    if (!g_tbl3) {
        ITaskbarList3* tl = NULL;
        if (FAILED(CoCreateInstance(__uuidof(TaskbarList), NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl))) || !tl) return;
        if (FAILED(tl->HrInit())) {
            tl->Release();
            return;
        }
        g_tbl3 = tl;
    }
    if (!g_dyeBadgeIcon) g_dyeBadgeIcon = MakeDyeIcon(std::max(16, MulDiv(16, OverlayDpi(), 96)));
    if (!g_dyeBadgeIcon) return;
    wchar_t title[64];
    title[0] = 0;
    GetWindowTextW(h, title, 64);
    g_tbl3->SetOverlayIcon(h, g_dyeBadgeIcon, title);
}

// HEX / 數字輸入框：支援 Ctrl+A 全選；HEX 輸入框取得焦點時自動全選
static LRESULT CALLBACK DyeEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    const bool isHex = (h == g_dyeEdit);
    switch (msg) {
    case WM_CHAR:
        if (wp == 1) {   // Ctrl+A
            SendMessageW(h, EM_SETSEL, 0, -1);
            return 0;
        }
        break;
    case WM_SETFOCUS:
        if (isHex) {
            LRESULT r = CallWindowProcW(g_dyeEditProc, h, msg, wp, lp);
            SendMessageW(h, EM_SETSEL, 0, -1);
            return r;
        }
        break;
    case WM_LBUTTONDOWN:
        if (isHex && GetFocus() != h) {   // 第一下點擊只取得焦點並全選 (不讓點擊位置取消選取)
            SetFocus(h);
            return 0;
        }
        break;
    }
    return CallWindowProcW(g_dyeEditProc, h, msg, wp, lp);
}

static LRESULT CALLBACK DyeKbProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && lp && g_dyeWnd && IsWindowVisible(g_dyeWnd)) {   // 隱藏時 (設定視窗開啟中) 按鍵不作用
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        bool down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN), up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
        // 不過濾「注入」的按鍵：透過 Parsec / 遠端桌面操作時，按鍵都是注入的
        if ((down || up) && k->vkCode < 256) {
            DWORD vk = k->vkCode;
            if (up) {
                g_dyeKeyDown[vk] = false;
                if (g_dyeKeyEat[vk]) {   // 攔截的按鍵：放開也不傳給遊戲
                    g_dyeKeyEat[vk] = false;
                    return 1;
                }
            } else {
                const bool first = !g_dyeKeyDown[vk];
                g_dyeKeyDown[vk] = true;
                if ((int)vk == g_dyeKey[0] || (int)vk == g_dyeKey[1] || (int)vk == g_dyeKey[2] || (int)vk == g_dyeKey[3]) {
                    HWND gh = MirGameWindow(), fg = GetForegroundWindow();
                    bool ok = gh && fg == gh;
                    if (!ok && fg == g_dyeWnd) {   // 在小幫手視窗上也可用 (不在輸入框內打字時)
                        HWND f = GetFocus();
                        ok = f != g_dyeEdit && f != g_dyeEdit2;
                    }
                    if (ok && first) PostMessageW(g_dyeWnd, WM_DYE_KEY, (WPARAM)vk, 0);
                    if (ok && g_dyeKeyBlock) {   // 攔截 (含長按的重複按鍵)
                        g_dyeKeyEat[vk] = true;
                        return 1;
                    }
                }
            }
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);   // 沒有攔截的按鍵一律放行
}

static UINT DyeGetDpi(HWND h) {
    static pfnGetDpiForWindow fn = (pfnGetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && h) {
        UINT d = fn(h);
        if (d) return d;
    }
    return 96;
}

static LRESULT CALLBACK DyeWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_msgTaskbarBtn && msg == g_msgTaskbarBtn) {   // 工作列按鈕建立好了：疊上染色劑圖示
        DyeApplyBadge(h);
        return 0;
    }
    switch (msg) {
    case WM_CREATE: {
        g_dyeDpi = (int)DyeGetDpi(h);
        {   // 工作列 / Alt+Tab 使用程式圖示 (同設定視窗)；右下角的染色劑小圖示由 DyeApplyBadge 疊上
            HICON big = g_iconNormal;
            HICON smallIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
            if (!big) big = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_SHARED);
            if (!smallIcon) smallIcon = g_iconNormal;
            if (big) SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)big);
            if (smallIcon) SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)smallIcon);
            if (g_msgTaskbarBtn) ChangeWindowMessageFilterEx(h, g_msgTaskbarBtn, MSGFLT_ALLOW, NULL);   // 以系統管理員身分執行時，要明確允許這個訊息
            g_dyeBadgeTries = 0;
            SetTimer(h, 3, 250, NULL);
        }
        g_dyeEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)1001, g_hInst, NULL);
        SendMessageW(g_dyeEdit, EM_SETLIMITTEXT, 7, 0);
        g_dyeEdit2 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | ES_NUMBER, 0, 0, 10, 10, h, (HMENU)1002, g_hInst, NULL);
        SendMessageW(g_dyeEdit2, EM_SETLIMITTEXT, 3, 0);
        g_dyeEditProc = (WNDPROC)SetWindowLongPtrW(g_dyeEdit, GWLP_WNDPROC, (LONG_PTR)DyeEditProc);
        SetWindowLongPtrW(g_dyeEdit2, GWLP_WNDPROC, (LONG_PTR)DyeEditProc);
        {
            static bool tipReg = false;
            if (!tipReg) {
                WNDCLASSW tc;
                ZeroMemory(&tc, sizeof(tc));
                tc.lpfnWndProc = DyeTipProc;
                tc.hInstance = g_hInst;
                tc.hCursor = LoadCursor(NULL, IDC_ARROW);
                tc.lpszClassName = L"CMDyeTipWnd";
                RegisterClassW(&tc);
                tipReg = true;
            }
            g_dyeTipWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"CMDyeTipWnd", L"", WS_POPUP,
                                          0, 0, 10, 10, h, NULL, g_hInst, NULL);
        }
        DyeMakeFonts();
        DyeLayoutEdits();
        wchar_t b[16];
        DyeHex(g_dye.target, b);
        g_dyeSetEdit = true;
        SetWindowTextW(g_dyeEdit, b);
        g_dyeSetEdit = false;
        DyeSyncDistEdit();
        DyeRelayout(h);
        SetTimer(h, 1, 400, NULL);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) {   // 有別的最上層視窗 (例如遊戲) 蓋在上面時，才抬回最上層 (沒有被蓋住就不動，避免閃爍)
            if (IsWindowVisible(h) && !IsIconic(h) && GetWindow(h, GW_HWNDPREV) != NULL)
                SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        } else if (wp == 2) {   // 提示：滑鼠停在同一個色塊上夠久了
            KillTimer(h, 2);
            POINT cp;
            GetCursorPos(&cp);
            ScreenToClient(h, &cp);
            if (g_dyeTipId && DyeHitTest(cp.x, cp.y) == g_dyeTipId && DyeTipText(g_dyeTipId, g_dyeTipText, 400)) DyeShowTip();
        } else if (wp == 3) {   // 工作列圖示的小圖示：工作列按鈕建立前設定沒有效果，開啟後前幾秒重試
            DyeApplyBadge(h);
            if (++g_dyeBadgeTries >= 12) KillTimer(h, 3);
        }
        return 0;
    case WM_MOUSEMOVE: {
        if (!g_dyeTrack) {
            TRACKMOUSEEVENT te;
            ZeroMemory(&te, sizeof(te));
            te.cbSize = sizeof(te);
            te.dwFlags = TME_LEAVE;
            te.hwndTrack = h;
            TrackMouseEvent(&te);
            g_dyeTrack = true;
        }
        int id = DyeHitTest((short)LOWORD(lp), (short)HIWORD(lp));
        if (id != g_dyeTipId) {
            g_dyeTipId = id;
            InvalidateRect(h, NULL, FALSE);   // 滑鼠移到不同按鈕：重畫 mouseover 樣式
            DyeHideTip();
            KillTimer(h, 2);
            wchar_t tb[400];
            if (id && DyeTipText(id, tb, 400)) SetTimer(h, 2, 400, NULL);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_dyeTrack = false;
        if (g_dyeTipId != 0) InvalidateRect(h, NULL, FALSE);
        g_dyeTipId = 0;
        KillTimer(h, 2);
        DyeHideTip();
        return 0;
    case WM_DPICHANGED:
        g_dyeDpi = HIWORD(wp);
        DyeMakeFonts();
        DyeLayoutEdits();
        SetWindowPos(h, NULL, ((const RECT*)lp)->left, ((const RECT*)lp)->top, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
        DyeRelayout(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE && !g_dyeSetEdit) {
            wchar_t b[16];
            if (LOWORD(wp) == 1001) {
                GetWindowTextW(g_dyeEdit, b, 16);
                int rgb;
                if (DyeParseHex(b, &rgb)) DyeSetTarget(rgb, false);
            } else if (LOWORD(wp) == 1002) {   // 接近距離：整數 1 ~ 100
                GetWindowTextW(g_dyeEdit2, b, 16);
                int v = _wtoi(b);
                if (v >= 1 && v <= 100) {
                    g_dye.nearDist = v;
                    DyeSaveAll();
                }
            }
        }
        return 0;
    case WM_NCHITTEST: {   // 標題列與沒有按鈕的空白處都可以拖曳視窗
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(h, &pt);
        RECT cr;
        GetClientRect(h, &cr);
        if (pt.x < 0 || pt.y < 0 || pt.x >= cr.right || pt.y >= cr.bottom) return HTCLIENT;
        return DyeHitTest(pt.x, pt.y) == 0 ? HTCAPTION : HTCLIENT;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        DyePaint(h);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(h);
        KillTimer(h, 2);
        DyeHideTip();
        DyeOnClick(DyeHitTest((short)LOWORD(lp), (short)HIWORD(lp)), false);
        return 0;
    case WM_RBUTTONDOWN:
        KillTimer(h, 2);
        DyeHideTip();
        DyeOnClick(DyeHitTest((short)LOWORD(lp), (short)HIWORD(lp)), true);
        return 0;
    case WM_DYE_STATUS:
        DyeRelayout(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_DYE_KEY: {
        int vk = (int)wp;
        if (vk == g_dyeKey[0]) DyeCommand(g_dyeBusy ? 4 : 1);
        else if (vk == g_dyeKey[2]) DyeCommand(2);
        else if (vk == g_dyeKey[1]) DyeCommand(3);
        else if (vk == g_dyeKey[3]) DyeCommand(4);
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: {
        KillTimer(h, 1);
        KillTimer(h, 2);
        KillTimer(h, 3);
        if (g_tbl3) g_tbl3->SetOverlayIcon(h, NULL, L"");
        RECT wr;
        if (GetWindowRect(h, &wr)) {   // 記錄所在螢幕與相對於該螢幕左上角的偏移
            HMONITOR hm = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
            MONITORINFOEXW mi;
            ZeroMemory(&mi, sizeof(mi));
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(hm, (MONITORINFO*)&mi)) {
                g_dyeMonitor = mi.szDevice;
                g_dye.winX = std::max(0, (int)(wr.left - mi.rcMonitor.left));
                g_dye.winY = std::max(0, (int)(wr.top - mi.rcMonitor.top));
                SaveString(L"DyeMonitor", g_dyeMonitor);
                SaveInt(L"DyeWindowX", g_dye.winX);
                SaveInt(L"DyeWindowY", g_dye.winY);
            }
        }
        g_dyeCancel = true;
        if (g_dyeHook) {
            UnhookWindowsHookEx(g_dyeHook);
            g_dyeHook = NULL;
        }
        g_dyeEdit = NULL;
        g_dyeEdit2 = NULL;
        if (g_dyeTipWnd) DestroyWindow(g_dyeTipWnd);
        g_dyeTipWnd = NULL;
        g_dyeTrack = false;
        g_dyeWnd = NULL;
        DyeHiddenNoteRefresh();   // 設定頁開著時，把紅字提示清掉
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void DyeShowAfterSettings() {
    if (!g_dyeWnd) return;
    ShowWindow(g_dyeWnd, SW_SHOWNA);
    SetWindowPos(g_dyeWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);   // 遊戲也是最上層視窗，要主動抬到它上面
    UpdateWindow(g_dyeWnd);
    g_dyeBadgeTries = 0;   // 工作列按鈕重新建立：再疊一次小圖示
    SetTimer(g_dyeWnd, 3, 300, NULL);
}

static void DyeHideForSettings() {
    if (!g_dyeWnd || !IsWindowVisible(g_dyeWnd)) return;
    if (g_dyeBusy) DyeCommand(4);
    DyeHideTip();
    g_dyeTipId = 0;
    KillTimer(g_dyeWnd, 2);
    ShowWindow(g_dyeWnd, SW_HIDE);
    if (!g_dyeFromGear) ShowToast(T(S_DYE_HIDDENTIP));   // 從右鍵選單等處開設定：視線在工作列圖示，用浮動提示
}

// 設定頁「染色小幫手」最上面的紅字提示：小幫手開著、被設定視窗暫時隱藏時才有文字
static const wchar_t* DyeHiddenNote() { return g_dyeWnd ? T(S_DYE_HIDDEN) : L""; }
static void DyeHiddenNoteRefresh() {
    if (g_setDlg) SetDlgItemTextW(g_setDlg, SD_D_HIDENOTE, DyeHiddenNote());
}

static void DyeKeysChanged() {
    if (!g_dyeWnd) return;
    DyeRelayout(g_dyeWnd);
    InvalidateRect(g_dyeWnd, NULL, FALSE);
}

static void DyeOpen() {
    if (g_dyeWnd) {
        if (g_monDlgOpen) {   // 設定視窗開啟中：維持隱藏
            DyeHiddenNoteRefresh();   // 設定頁已經開著：更新頁內的紅字
            if (!g_dyeFromGear) ShowToast(T(S_DYE_HIDDENTIP));
            return;
        }
        ShowWindow(g_dyeWnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_dyeWnd);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = DyeWndProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hIcon = g_iconNormal;
        wc.lpszClassName = L"CMDyeHelperWnd";
        RegisterClassW(&wc);
        reg = true;
    }
    // 位置：DyeMonitor 螢幕的左上角 + (DyeWindowX, DyeWindowY)；螢幕不存在時退回主螢幕，超出螢幕時修正到螢幕內 (同其他疊加視窗)
    int x, y;
    if (g_dye.winX == kDyeAuto || g_dye.winY == kDyeAuto) {
        // 第一次開啟：放在遊戲所在螢幕 (沒有遊戲就用主螢幕) 工作區的正中間
        HWND gh = MirGameWindow();
        HMONITOR mon = gh ? MonitorFromWindow(gh, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            int ww = DyeS(kDyeW), wh = DyeS(kDyeH0 + 30);
            x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - ww) / 2;
            y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - wh) / 2;
        } else {
            x = 100;
            y = 100;
        }
    } else {
        RECT rc = MonitorRectByName(g_dyeMonitor);
        x = std::max<LONG>(std::min<LONG>(rc.left + g_dye.winX, rc.right - 60), rc.left);
        y = std::max<LONG>(std::min<LONG>(rc.top + g_dye.winY, rc.bottom - 30), rc.top);
    }
    ZeroMemory(g_dyeKeyDown, sizeof(g_dyeKeyDown));
    ZeroMemory(g_dyeKeyEat, sizeof(g_dyeKeyEat));
    g_dyeCancel = false;
    // 不使用「排除在擷取之外」：那樣視窗在遠端串流 (Parsec / Chrome 遠端桌面) 的畫面中會看不到
    g_dyeWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_APPWINDOW, L"CMDyeHelperWnd", T(S_DYE_TITLE), WS_POPUP,
                               x, y, 100, 100, NULL, NULL, g_hInst, NULL);
    if (!g_dyeWnd) return;
    if (g_monDlgOpen) {   // 設定視窗關閉後才顯示
        DyeHiddenNoteRefresh();
        if (!g_dyeFromGear) ShowToast(T(S_DYE_HIDDENTIP));
    }
    else DyeShowAfterSettings();
    if (!g_dyeHook) g_dyeHook = SetWindowsHookExW(WH_KEYBOARD_LL, DyeKbProc, g_hInst, 0);
}

static void DyeLangChanged() {
    if (!g_dyeWnd) return;
    SetWindowTextW(g_dyeWnd, T(S_DYE_TITLE));
    DyeHideTip();
    DyeRelayout(g_dyeWnd);
    InvalidateRect(g_dyeWnd, NULL, FALSE);
    DyeApplyBadge(g_dyeWnd);
}

static void DyeToggle() {
    if (g_dyeWnd) DestroyWindow(g_dyeWnd);
    else DyeOpen();
}

static void DyeShutdown() {
    g_dyeCancel = true;
    if (g_dyeThread) {
        WaitForSingleObject(g_dyeThread, 3000);
        CloseHandle(g_dyeThread);
        g_dyeThread = NULL;
    }
    if (g_dyeWnd) DestroyWindow(g_dyeWnd);
    if (g_dyeHook) {
        UnhookWindowsHookEx(g_dyeHook);
        g_dyeHook = NULL;
    }
    if (g_dyeFont) DeleteObject(g_dyeFont);
    if (g_dyeFontS) DeleteObject(g_dyeFontS);
    g_dyeFont = g_dyeFontS = NULL;
    if (g_dyeBadgeIcon) {
        DestroyIcon(g_dyeBadgeIcon);
        g_dyeBadgeIcon = NULL;
    }
}

