// ClientManager 模組：計時工具浮層的 Ctrl 縮放 (倒計時 / 正計時 / 鬧鐘 / 時鐘共用)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  * 未鎖定、滑鼠在浮層上並按住 Ctrl：顯示邊框與 8 個控制點；放開 Ctrl 或滑鼠離開就隱藏
//  * 浮層收不到鍵盤訊息：滑鼠移到浮層上才啟動 50 毫秒的偵測計時器，離開後就停掉
//  * 拖曳控制點只改一個數值 (文字大小，或指針時鐘的錶盤大小)，版面照原本的方式重排，所以比例固定
// ---------------------------------------------------------------------------
enum { kSizeL = 1, kSizeT = 2, kSizeR = 4, kSizeB = 8 };   // 控制點 = 它控制的邊
static const int kSizeHandles[8] = { kSizeL | kSizeT, kSizeT, kSizeR | kSizeT, kSizeR, kSizeR | kSizeB, kSizeB, kSizeL | kSizeB, kSizeL };

static POINT TmrHandlePos(int edges, int W, int H, float s) {   // 控制點的中心
    const int m = (int)(3.0f * s + 0.5f);
    POINT p;
    p.x = (edges & kSizeL) ? m : ((edges & kSizeR) ? W - 1 - m : W / 2);
    p.y = (edges & kSizeT) ? m : ((edges & kSizeB) ? H - 1 - m : H / 2);
    return p;
}

static void TmrDrawSizeFrame(Gdiplus::Graphics& g, int W, int H, float s) {
    const Gdiplus::GraphicsState st = g.Save();
    g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
    Gdiplus::SolidBrush hit(Gdiplus::Color(1, 0, 0, 0));   // 透明的地方也要點得到 (指針時鐘的四個角)
    g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    g.FillRectangle(&hit, 0, 0, W, H);
    Gdiplus::Pen pen(Gdiplus::Color(255, 80, 180, 255), 1.0f);
    g.DrawRectangle(&pen, 0, 0, W - 1, H - 1);
    const float h = 3.0f * s;
    Gdiplus::SolidBrush fill(Gdiplus::Color(255, 255, 255, 255));
    for (int k = 0; k < 8; ++k) {
        const POINT p = TmrHandlePos(kSizeHandles[k], W, H, s);
        g.FillRectangle(&fill, (float)p.x - h, (float)p.y - h, h * 2.0f, h * 2.0f);
        g.DrawRectangle(&pen, (float)p.x - h, (float)p.y - h, h * 2.0f, h * 2.0f);
    }
    g.Restore(st);
}

// 客戶區座標 (px, py) 在哪一個控制點上；0 = 不在任何控制點上
static int TmrSizeHit(int i, int px, int py) {
    const TmrRun& r = g_tmrRun[i];
    if (!r.frameOn) return 0;
    RECT cr;
    GetClientRect(r.hwnd, &cr);
    const float s = (float)WindowDpi(r.hwnd) / 96.0f;
    const int grab = (int)(5.0f * s + 0.5f);
    for (int k = 0; k < 8; ++k) {
        const POINT p = TmrHandlePos(kSizeHandles[k], cr.right, cr.bottom, s);
        if (abs(px - p.x) <= grab && abs(py - p.y) <= grab) return kSizeHandles[k];
    }
    return 0;
}

static LPCWSTR TmrSizeCursor(int e) {
    if (e == kSizeL || e == kSizeR) return MAKEINTRESOURCEW(32644);                              // IDC_SIZEWE
    if (e == kSizeT || e == kSizeB) return MAKEINTRESOURCEW(32645);                              // IDC_SIZENS
    if (e == (kSizeL | kSizeT) || e == (kSizeR | kSizeB)) return MAKEINTRESOURCEW(32642);        // IDC_SIZENWSE
    return MAKEINTRESOURCEW(32643);                                                              // IDC_SIZENESW
}

// 拖曳中：依被拖的邊固定住對邊，算出大小為 W x H 的視窗左上角
static POINT TmrSizeAnchor(int i, int W, int H) {
    const TmrRun& r = g_tmrRun[i];
    const RECT& a = r.szRect;
    POINT p;
    p.x = (r.szEdge & kSizeL) ? a.right - W : ((r.szEdge & kSizeR) ? a.left : (a.left + a.right - W) / 2);
    p.y = (r.szEdge & kSizeT) ? a.bottom - H : ((r.szEdge & kSizeB) ? a.top : (a.top + a.bottom - H) / 2);
    return p;
}

static int* TmrSizeValue(int i) {
    TmrCfg& c = g_tmr[i];
    return (c.mode == 3 && c.clkStyle == 1) ? &c.clkSize : &c.fontPt;
}

static void TmrSizeApply(int i, int value) {
    TmrRun& r = g_tmrRun[i];
    const bool dial = (TmrSizeValue(i) == &g_tmr[i].clkSize);
    const int lo = dial ? kClkSizeMin : kTmrFontMin, hi = dial ? kClkSizeMax : kTmrFontMax;
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromRect(&r.szRect, MONITOR_DEFAULTTONEAREST), &mi)) return;
    const int ww = mi.rcWork.right - mi.rcWork.left, wh = mi.rcWork.bottom - mi.rcWork.top;
    int v = std::max(lo, std::min(hi, value));
    for (int tries = 0; tries < 8; ++tries) {
        *TmrSizeValue(i) = v;
        if (dial) {   // 外框粗細不超過新大小的 1/10 (從拖曳前的粗細算，拖小再拖大不會一直變細)
            g_tmr[i].clkFrameW = r.szStartFrameW;
            ClkClampFrame(g_tmr[i]);
        }
        r.lastSig.clear();
        TmrRender(i, true);
        if ((r.drawW <= ww && r.drawH <= wh) || v <= lo) break;   // 最大不超過螢幕的工作區
        const double f = std::min((double)ww / r.drawW, (double)wh / r.drawH);
        v = std::max(lo, std::min(v - 1, (int)(v * f)));
    }
}

static void TmrSizeBegin(int i, int edges) {
    TmrRun& r = g_tmrRun[i];
    if (!GetWindowRect(r.hwnd, &r.szRect)) return;
    GetCursorPos(&r.szPt);
    r.szStart = *TmrSizeValue(i);
    r.szStartFrameW = g_tmr[i].clkFrameW;
    r.szEdge = edges;
    SetCapture(r.hwnd);
}

static void TmrSizeDrag(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!r.szEdge) return;
    POINT p;
    GetCursorPos(&p);
    const double w0 = std::max(1L, r.szRect.right - r.szRect.left), h0 = std::max(1L, r.szRect.bottom - r.szRect.top);
    const double fx = (w0 + ((r.szEdge & kSizeR) ? p.x - r.szPt.x : ((r.szEdge & kSizeL) ? r.szPt.x - p.x : 0))) / w0;
    const double fy = (h0 + ((r.szEdge & kSizeB) ? p.y - r.szPt.y : ((r.szEdge & kSizeT) ? r.szPt.y - p.y : 0))) / h0;
    const bool hor = (r.szEdge & (kSizeL | kSizeR)) != 0, ver = (r.szEdge & (kSizeT | kSizeB)) != 0;
    const double f = (hor && ver) ? (fabs(fx - 1.0) > fabs(fy - 1.0) ? fx : fy) : (hor ? fx : fy);   // 角落：取變化較大的方向
    const int v = (int)(r.szStart * std::max(0.0, f) + 0.5);
    if (v != *TmrSizeValue(i)) TmrSizeApply(i, v);
}

static void TmrSizeEnd(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!r.szEdge) return;
    r.szEdge = 0;
    TmrCfg& c = g_tmr[i];
    TmrSavePosOf(r.hwnd, c.monitor, c.x, c.y);
    TmrSaveAll(i);      // 設定視窗開啟中：暫存，等「套用 / 確定」(和拖曳移動一樣)
    TmrNotifyDlg();     // 設定頁的大小欄位同步
    r.lastSig.clear();
    TmrRender(i, true);
    if (r.msgHwnd) TmrPlaceMsg(i);
}

// 滑鼠在未鎖定的浮層上移動：開始偵測 Ctrl
static void TmrSizeWatch(int i) {
    if (!g_tmr[i].locked && g_hWnd && !g_tmrRun[i].frameOn) SetTimer(g_hWnd, TIMER_TMRSIZE, 50, NULL);
}

static void TmrSizePoll() {
    POINT p;
    GetCursorPos(&p);
    const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool any = false;
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        RECT wr;
        if (!r.hwnd || !GetWindowRect(r.hwnd, &wr)) continue;
        const bool inside = PtInRect(&wr, p) != 0;
        if (inside || r.szEdge) any = true;
        const bool want = !g_tmr[i].locked && (r.szEdge != 0 || (ctrl && inside));
        if (want != r.frameOn) {
            r.frameOn = want;
            r.lastSig.clear();
            TmrRender(i, true);
        }
    }
    if (!any) KillTimer(g_hWnd, TIMER_TMRSIZE);
}

// ---------------------------------------------------------------------------
//  指針時鐘的尺寸提示：按住 Ctrl (出現縮放邊框) 時顯示在錶盤正下方，空間不夠改在正上方
// ---------------------------------------------------------------------------
static LRESULT CALLBACK SizeTipProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;   // 不攔截滑鼠
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void TmrSizeTipDestroy(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.tipHwnd) DestroyWindow(r.tipHwnd);
    r.tipHwnd = NULL;
}

static void TmrSizeTipUpdate(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    RECT wr;
    if (!r.hwnd || !r.frameOn || c.mode != 3 || c.clkStyle != 1 || !GetWindowRect(r.hwnd, &wr)) {
        TmrSizeTipDestroy(i);
        return;
    }
    if (!r.tipHwnd) {
        static bool registered = false;
        if (!registered) {
            WNDCLASSW wc;
            ZeroMemory(&wc, sizeof(wc));
            wc.lpfnWndProc = SizeTipProc;
            wc.hInstance = g_hInst;
            wc.lpszClassName = L"CMTimerSizeTip";
            registered = RegisterClassW(&wc) != 0;
        }
        r.tipHwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"CMTimerSizeTip", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
        if (!r.tipHwnd) return;
    }
    wchar_t num[48];
    wsprintfW(num, L": %d x %d px", c.clkSize, c.clkSize);
    const std::wstring text = std::wstring(T(S_CLK_SIZE)) + num;
    const int dpi = WindowDpi(r.hwnd);
    Gdiplus::FontFamily ffUser(c.msgFont.c_str()), ffDef(L"Segoe UI");
    const Gdiplus::FontFamily* ff = (ffUser.GetLastStatus() == Gdiplus::Ok) ? &ffUser : &ffDef;
    Gdiplus::Font font(ff, (Gdiplus::REAL)MulDiv(13, dpi, 96), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::RectF box;
    {
        Gdiplus::Bitmap mb(1, 1, PixelFormat32bppARGB);
        Gdiplus::Graphics mg(&mb);
        mg.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), &box);
    }
    const int W = (int)ceilf(box.Width) + MulDiv(12, dpi, 96), H = (int)ceilf(box.Height) + MulDiv(6, dpi, 96);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST), &mi)) return;
    const int gap = MulDiv(4, dpi, 96);
    POINT dst;
    dst.x = std::max((int)mi.rcWork.left, std::min((int)(wr.left + wr.right - W) / 2, (int)mi.rcWork.right - W));
    dst.y = wr.bottom + gap;
    if (dst.y + H > mi.rcWork.bottom) dst.y = wr.top - gap - H;
    HDC screen = GetDC(NULL);
    void* bits = NULL;
    HBITMAP dib = CreateDib32(screen, W, H, &bits);
    if (dib) {
        ZeroMemory(bits, (size_t)W * (size_t)H * 4);
        {
            Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Gdiplus::Graphics g(&bmp);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
            Gdiplus::SolidBrush bg(Gdiplus::Color(235, 20, 22, 32)), fg(Gdiplus::Color(255, 255, 255, 255));   // 和畫面編輯框相同的配色
            g.FillRectangle(&bg, 0, 0, W, H);
            g.DrawString(text.c_str(), -1, &font, Gdiplus::PointF((float)MulDiv(6, dpi, 96), (float)MulDiv(3, dpi, 96)), &fg);
            g.Flush(Gdiplus::FlushIntentionSync);
        }
        HDC mem = CreateCompatibleDC(screen);
        HGDIOBJ old = SelectObject(mem, dib);
        SIZE size = { W, H };
        POINT src = { 0, 0 };
        BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(r.tipHwnd, screen, &dst, &size, mem, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mem, old);
        DeleteDC(mem);
        DeleteObject(dib);
        SetWindowPos(r.tipHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    ReleaseDC(NULL, screen);
}
