// ClientManager 模組：設定視窗：勾選框與下拉箭頭依目前的顯示縮放自己繪製
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// 內建勾選框的圖形固定用程式啟動時的 DPI，之後改顯示縮放不會跟著變，放大時勾勾也會偏左；
// 只接手「畫」的部分，勾選、鍵盤、通知仍由原本的按鈕處理。

// 畫一個勾選框圖形 (先放大 4 倍畫再縮小，邊緣較平順)
static void SdCkGlyph(HDC dc, int x, int y, int s, int dpi, bool checked, bool disabled, bool pressed) {
    const int k = 4, big = s * k;
    HDC m = CreateCompatibleDC(dc);
    HBITMAP bm = CreateCompatibleBitmap(dc, big, big);
    HGDIOBJ oldBm = SelectObject(m, bm);
    RECT r = { 0, 0, big, big };
    HBRUSH frame = CreateSolidBrush(disabled ? RGB(190, 190, 190) : RGB(64, 64, 64));
    HBRUSH fill = CreateSolidBrush((disabled || pressed) ? GetSysColor(COLOR_BTNFACE) : GetSysColor(COLOR_WINDOW));
    FillRect(m, &r, frame);
    InflateRect(&r, -std::max(1, dpi / 96) * k, -std::max(1, dpi / 96) * k);
    FillRect(m, &r, fill);
    if (checked) {
        LOGBRUSH lb = { BS_SOLID, disabled ? GetSysColor(COLOR_GRAYTEXT) : RGB(0, 0, 0), 0 };
        HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, (DWORD)(big * 12 / 100), &lb, 0, NULL);
        HGDIOBJ oldPen = SelectObject(m, pen);
        const POINT p[3] = { { big * 23 / 100, big * 51 / 100 }, { big * 41 / 100, big * 69 / 100 }, { big * 77 / 100, big * 31 / 100 } };   // 左右、上下置中
        Polyline(m, p, 3);
        SelectObject(m, oldPen);
        DeleteObject(pen);
    }
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, NULL);
    StretchBlt(dc, x, y, s, s, m, 0, 0, big, big, SRCCOPY);
    DeleteObject(frame);
    DeleteObject(fill);
    SelectObject(m, oldBm);
    DeleteObject(bm);
    DeleteDC(m);
}

static int SdCkSize(int dpi) { return MulDiv(13, dpi, 96); }

static void SdCkPaint(HWND h, HDC out) {
    RECT rc;
    GetClientRect(h, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    HDC dc = CreateCompatibleDC(out);
    HBITMAP bm = CreateCompatibleBitmap(out, rc.right, rc.bottom);
    HGDIOBJ oldBm = SelectObject(dc, bm);
    HBRUSH bk = (HBRUSH)SendMessageW(GetParent(h), WM_CTLCOLORSTATIC, (WPARAM)dc, (LPARAM)h);
    FillRect(dc, &rc, bk ? bk : GetSysColorBrush(COLOR_BTNFACE));
    HGDIOBJ oldFont = SelectObject(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
    const int dpi = WindowDpi(GetParent(h)), s = SdCkSize(dpi);
    const bool disabled = !IsWindowEnabled(h);
    const int state = (int)SendMessageW(h, BM_GETSTATE, 0, 0);
    SdCkGlyph(dc, 0, (rc.bottom - s) / 2, s, dpi, SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED, disabled, (state & BST_PUSHED) != 0);

    wchar_t text[512];
    text[0] = 0;
    GetWindowTextW(h, text, 512);
    const LONG style = GetWindowLongW(h, GWL_STYLE);
    const LRESULT ui = SendMessageW(h, WM_QUERYUISTATE, 0, 0);
    UINT fmt = (style & BS_MULTILINE) ? DT_WORDBREAK : DT_SINGLELINE;
    if (ui & UISF_HIDEACCEL) fmt |= DT_HIDEPREFIX;
    RECT tr = { s + MulDiv(5, dpi, 96), 0, rc.right, rc.bottom };
    RECT need = tr;
    DrawTextW(dc, text, -1, &need, fmt | DT_CALCRECT);
    const int th = need.bottom - need.top;
    tr.top = std::max(0, (int)(rc.bottom - th) / 2);
    tr.bottom = tr.top + th;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
    DrawTextW(dc, text, -1, &tr, fmt);
    if (GetFocus() == h && !(ui & UISF_HIDEFOCUS)) {
        RECT fr = { tr.left - 1, tr.top, std::min(rc.right, need.right + 1), std::min(rc.bottom, tr.bottom) };
        SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
        DrawFocusRect(dc, &fr);
    }
    BitBlt(out, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBm);
    DeleteObject(bm);
    DeleteDC(dc);
}

static LRESULT CALLBACK SdCkProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC old = (WNDPROC)GetPropW(h, L"SdCk");
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        SdCkPaint(h, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        SdCkPaint(h, (HDC)wp);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case BM_SETCHECK:
    case BM_SETSTATE:
    case WM_SETTEXT:
    case WM_ENABLE: {   // 原本的按鈕會直接畫上去：暫時當成不可見讓它不畫，再由 WM_PAINT 畫
        const LONG st = GetWindowLongW(h, GWL_STYLE);
        if (st & WS_VISIBLE) SetWindowLongW(h, GWL_STYLE, st & ~WS_VISIBLE);
        const LRESULT r = CallWindowProcW(old, h, msg, wp, lp);
        if (st & WS_VISIBLE) SetWindowLongW(h, GWL_STYLE, GetWindowLongW(h, GWL_STYLE) | WS_VISIBLE);
        InvalidateRect(h, NULL, FALSE);
        return r;
    }
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_CAPTURECHANGED:
    case WM_UPDATEUISTATE:
    case WM_SETFONT:
    case BM_CLICK: {   // 這些可能會通知父視窗，不更動視窗樣式，畫完原本的再蓋上去
        const LRESULT r = CallWindowProcW(old, h, msg, wp, lp);
        if (IsWindow(h) && !(msg == WM_MOUSEMOVE && GetCapture() != h)) {
            InvalidateRect(h, NULL, FALSE);
            UpdateWindow(h);
        }
        return r;
    }
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)old);
        RemovePropW(h, L"SdCk");
        break;
    }
    return CallWindowProcW(old, h, msg, wp, lp);
}

// ---- 下拉選單的箭頭：內建的固定用啟動時的捲軸寬度，和展開清單的捲軸不一樣寬，改縮放後重畫成一樣寬 ----
static int SdCbArrowWidth(int dpi) {
    typedef int(WINAPI * Fn)(int, UINT);
    static Fn fn = (Fn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetSystemMetricsForDpi");
    return fn ? fn(SM_CXVSCROLL, (UINT)dpi) : GetSystemMetrics(SM_CXVSCROLL);
}

static void SdCbPaint(HWND h, WNDPROC old, HDC out) {
    RECT rc;
    GetClientRect(h, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return;
    HDC dc = CreateCompatibleDC(out);
    HBITMAP bm = CreateCompatibleBitmap(out, rc.right, rc.bottom);
    HGDIOBJ oldBm = SelectObject(dc, bm);
    FillRect(dc, &rc, GetSysColorBrush(IsWindowEnabled(h) ? COLOR_WINDOW : COLOR_BTNFACE));
    CallWindowProcW(old, h, WM_PAINT, (WPARAM)dc, 0);   // 邊框和文字照原本的畫法
    COMBOBOXINFO ci;
    ci.cbSize = sizeof(ci);
    if (GetComboBoxInfo(h, &ci)) {
        RECT b = ci.rcButton;
        b.left = b.right - SdCbArrowWidth(WindowDpi(GetParent(h)));
        UINT st = DFCS_SCROLLCOMBOBOX;
        if (!IsWindowEnabled(h)) st |= DFCS_INACTIVE;
        else if (SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0) && GetKeyState(VK_LBUTTON) < 0) st |= DFCS_PUSHED;
        // 原本的按鈕比較寬時 (縮放調小)，多出的部分先填成底色；選取中的藍色要跟著往右補滿
        const int nl = ci.rcButton.left;   // 原本按鈕的左緣
        const COLORREF hl = GetSysColor(COLOR_HIGHLIGHT);
        const int mid = rc.bottom / 2;
        int xr = -1;
        if (b.left > nl) {
            for (int x = nl - 1; x >= 0 && x >= nl - 8; --x)
                if (GetPixel(dc, x, mid) == hl) { xr = x; break; }
        }
        FillRect(dc, &ci.rcButton, GetSysColorBrush(IsWindowEnabled(h) ? COLOR_WINDOW : COLOR_BTNFACE));
        if (xr >= 0) {
            RECT f = { xr + 1, mid, b.left - (nl - (xr + 1)), mid + 1 };   // 和原本一樣，與按鈕之間留同樣的空隙
            while (f.top > 0 && GetPixel(dc, xr, f.top - 1) == hl) --f.top;
            while (f.bottom < rc.bottom && GetPixel(dc, xr, f.bottom) == hl) ++f.bottom;
            FillRect(dc, &f, GetSysColorBrush(COLOR_HIGHLIGHT));
        }
        DrawFrameControl(dc, &b, DFC_SCROLL, st);
    }
    BitBlt(out, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBm);
    DeleteObject(bm);
    DeleteDC(dc);
}

static LRESULT CALLBACK SdCbProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC old = (WNDPROC)GetPropW(h, L"SdCb");
    switch (msg) {
    case WM_PAINT: {
        if (wp) break;
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        SdCbPaint(h, old, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case WM_CHAR:
    case WM_MOUSEWHEEL:
    case WM_CAPTURECHANGED:
    case WM_COMMAND:
    case CB_SETCURSEL:
    case CB_SELECTSTRING:
    case CB_RESETCONTENT:
    case CB_DELETESTRING:
    case CB_SHOWDROPDOWN: {   // 這些會讓原本的控制項直接畫上去：畫完再重畫一次
        const LRESULT r = CallWindowProcW(old, h, msg, wp, lp);
        if (IsWindow(h) && !(msg == WM_MOUSEMOVE && GetCapture() != h)) {
            InvalidateRect(h, NULL, FALSE);
            UpdateWindow(h);
        }
        return r;
    }
    case WM_NCDESTROY:
        SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)old);
        RemovePropW(h, L"SdCb");
        break;
    }
    return CallWindowProcW(old, h, msg, wp, lp);
}

static BOOL CALLBACK SdCkEnum(HWND h, LPARAM) {
    wchar_t cls[16];
    cls[0] = 0;
    GetClassNameW(h, cls, 16);
    if (lstrcmpiW(cls, L"ComboBox") == 0) {   // 箭頭寬度已經相符時不接手
        if (SdCbArrowWidth(WindowDpi(GetParent(h))) != GetSystemMetrics(SM_CXVSCROLL) && !GetPropW(h, L"SdCb")) {
            SetPropW(h, L"SdCb", (HANDLE)GetWindowLongPtrW(h, GWLP_WNDPROC));
            SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)SdCbProc);
        }
        return TRUE;
    }
    const LONG t = GetWindowLongW(h, GWL_STYLE) & BS_TYPEMASK;
    if (lstrcmpiW(cls, L"Button") == 0 && (t == BS_AUTOCHECKBOX || t == BS_CHECKBOX) && !GetPropW(h, L"SdCk")) {
        SetPropW(h, L"SdCk", (HANDLE)GetWindowLongPtrW(h, GWLP_WNDPROC));
        SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)SdCkProc);
    }
    return TRUE;
}

// 勾選清單 (核心親和性) 的勾選圖示也用同一個圖形
static void SdCkListImages(HWND dlg, HWND lv) {
    const int dpi = WindowDpi(dlg), s = SdCkSize(dpi);
    HIMAGELIST il = ImageList_Create(s, s, ILC_COLOR24, 2, 0);
    if (!il) return;
    HDC screen = GetDC(lv);
    for (int i = 0; i < 2; ++i) {
        HDC m = CreateCompatibleDC(screen);
        HBITMAP bm = CreateCompatibleBitmap(screen, s, s);
        HGDIOBJ old = SelectObject(m, bm);
        SdCkGlyph(m, 0, 0, s, dpi, i == 1, false, false);
        SelectObject(m, old);
        ImageList_Add(il, bm, NULL);
        DeleteObject(bm);
        DeleteDC(m);
    }
    ReleaseDC(lv, screen);
    HIMAGELIST prev = ListView_SetImageList(lv, il, LVSIL_STATE);
    if (prev) ImageList_Destroy(prev);
}

static void SdCheckInit(HWND dlg) {
    EnumChildWindows(dlg, SdCkEnum, 0);
    HWND lv = GetDlgItem(dlg, SD_P_AFF);
    if (lv) SdCkListImages(dlg, lv);
}
