// ClientManager 模組：設定視窗：螢幕放不下時縮短視窗，頁面內容改成上下捲動 (左側選單和下方按鈕固定)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// 放得下時 g_sdScDlg 維持 NULL，這裡的函式都不做事。
// 版面程式一律以「沒有捲動」的座標計算：排版前用 SdScrollHold 暫時捲回最上面，排完再套用捲動位置與裁切。

#define WM_SD_SHOWCTL (WM_APP + 40)   // 用鍵盤移到畫面外的控制項時，捲到看得見 (wp = 控制項)

static HWND g_sdScDlg = NULL;
static bool g_sdReady = false;   // 設定視窗已建立並排版完成
static SetCtx* g_sdScCtx = NULL;
static int g_sdScPos = 0, g_sdScMax = 0, g_sdScHold = 0;
static int g_sdScTarget = 0;                  // 漸進捲動的目的地
static bool g_sdScAnim = false;
static int g_sdScFrom = 0;                    // 漸進捲動的起點
static double g_sdScStart = 0, g_sdScSlope = 0;   // 開始時間 (毫秒)、起始速度 (整段時間走的像素)
static const double kSdScMs = 220;            // 一次漸進捲動的時間
// 捲動中只移動看得見的控制項；隱藏的 (其他頁) 記下來，停下來後一次補移
static bool g_sdScFast = false;
static int g_sdScLag = 0;
static std::vector<HWND> g_sdScShown, g_sdScSkip;   // 捲動開始時看得見 / 隱藏的頁面控制項

static double SdScNow() {
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / f.QuadPart;
}

static int g_sdScTop = 0, g_sdScBottom = 0;   // 頁面內容可見範圍 (視窗內座標)
static int g_sdScLeft = 0;                    // 左側選單右緣；捲動時只重繪它右邊
// 內建控制項 (按鈕、文字、輸入框等) 的類別帶有 CS_PARENTDC：繪圖時直接用父視窗的裁切範圍，
// 自己的視窗區域 (SetWindowRgn) 會被忽略。捲動期間拿掉，設定視窗關閉時還原。
static std::vector<std::pair<HWND, ULONG_PTR> > g_sdScStyles;

// 只重繪頁面內容的可見範圍
static void SdScRedraw(UINT extra) {
    RECT v;
    GetClientRect(g_sdScDlg, &v);
    v.left = g_sdScLeft;
    v.top = g_sdScTop;
    v.bottom = g_sdScBottom;
    RedrawWindow(g_sdScDlg, &v, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | extra);
}

static RECT SdScRect(HWND h) {
    RECT r;
    GetWindowRect(h, &r);
    MapWindowPoints(NULL, g_sdScDlg, (POINT*)&r, 2);
    return r;
}

// 移動所有頁面控制項 (含隱藏的)
static void SdScMoveList(const std::vector<HWND>& list, int dy) {
    HDWP dwp = BeginDeferWindowPos((int)list.size());
    for (size_t k = 0; k < list.size(); ++k) {
        const RECT r = SdScRect(list[k]);
        const UINT f = SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS;
        if (dwp) dwp = DeferWindowPos(dwp, list[k], NULL, r.left, r.top + dy, 0, 0, f);
        else SetWindowPos(list[k], NULL, r.left, r.top + dy, 0, 0, f);
    }
    if (dwp) EndDeferWindowPos(dwp);
}

// 所有頁面控制項 (visible = 1 只要看得見的，0 只要隱藏的，-1 全部)
static void SdScCollect(std::vector<HWND>& out, int visible) {
    out.clear();
    for (size_t k = 0; k < g_sdScCtx->pageOf.size(); ++k) {
        if (g_sdScCtx->pageOf[k].second < 0) continue;
        HWND h = GetDlgItem(g_sdScDlg, g_sdScCtx->pageOf[k].first);
        if (h && (visible < 0 || ((GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE) != 0) == (visible == 1))) out.push_back(h);
    }
}

static void SdScMove(int dy) {
    if (g_sdScFast) {
        SdScMoveList(g_sdScShown, dy);
        g_sdScLag += dy;
        return;
    }
    std::vector<HWND> all;
    SdScCollect(all, -1);
    SdScMoveList(all, dy);
}

// 超出可見範圍的部分裁掉，才不會蓋到下方按鈕
static void SdScClip() {
    std::vector<HWND> all;
    if (!g_sdScFast) SdScCollect(all, -1);
    const std::vector<HWND>& list = g_sdScFast ? g_sdScShown : all;
    for (size_t k = 0; k < list.size(); ++k) {
        HWND h = list[k];
        const int id = GetDlgCtrlID(h);
        const RECT r = SdScRect(h);
        const int w = r.right - r.left, hh = r.bottom - r.top;
        const int top = std::max(0, g_sdScTop - (int)r.top);
        const int bot = std::max(top, std::min(hh, g_sdScBottom - (int)r.top));
        const bool clip = top > 0 || bot < hh;
        const INT_PTR key = clip ? (INT_PTR)(((top + 1) << 16) | (bot + 1)) : 0;
        if (key == (INT_PTR)GetPropW(h, L"SdClip")) continue;   // 裁切範圍沒有變
        if (clip) SetPropW(h, L"SdClip", (HANDLE)key);
        else RemovePropW(h, L"SdClip");
        if (id == SD_T_TAB) {   // 分頁框本身就有挖空的區域：記下可見範圍，由它合併計算 (見 TmrTabsRegion)
            SetPropW(h, L"SdTop", (HANDLE)(INT_PTR)(top + 1));
            SetPropW(h, L"SdBot", (HANDLE)(INT_PTR)(bot + 1));
            SendMessageW(h, WM_SIZE, 0, 0);
        } else {
            SetWindowRgn(h, clip ? CreateRectRgn(0, top, w, bot) : NULL, FALSE);
        }
    }
}

static void SdScFastBegin() {
    if (g_sdScFast || !g_sdScDlg) return;
    g_sdScLag = 0;
    SdScCollect(g_sdScShown, 1);
    SdScCollect(g_sdScSkip, 0);
    g_sdScFast = true;
}

static void SdScFastEnd() {
    if (!g_sdScFast) return;
    g_sdScFast = false;
    if (g_sdScLag) {
        SdScMoveList(g_sdScSkip, g_sdScLag);
        SdScClip();
    }
    g_sdScSkip.clear();
    g_sdScLag = 0;
}

// 看得見的控制項位置摘要：用來判斷排版前後有沒有變化
static unsigned SdScSignature() {
    std::vector<HWND> v;
    SdScCollect(v, 1);
    unsigned h = 2166136261u ^ (unsigned)g_sdScPos;
    for (size_t k = 0; k < v.size(); ++k) {
        const RECT r = SdScRect(v[k]);
        const int a[5] = { GetDlgCtrlID(v[k]), r.left, r.top, r.right, r.bottom };
        for (int i = 0; i < 5; ++i) h = (h ^ (unsigned)a[i]) * 16777619u;
    }
    return h;
}

// 依目前顯示的內容設定捲動範圍，並套用捲動位置 (呼叫時控制項在沒有捲動的位置)
// quietSig：不是 0 時，結果和它相同就不重畫
static void SdScApply(unsigned quietSig) {
    int bottom = g_sdScBottom;
    for (size_t k = 0; k < g_sdScCtx->pageOf.size(); ++k) {
        if (g_sdScCtx->pageOf[k].second < 0) continue;
        HWND h = GetDlgItem(g_sdScDlg, g_sdScCtx->pageOf[k].first);
        if (!h || !(GetWindowLongW(h, GWL_STYLE) & WS_VISIBLE)) continue;
        const RECT r = SdScRect(h);
        if (r.bottom > bottom) bottom = r.bottom;
    }
    g_sdScMax = bottom - g_sdScBottom;
    g_sdScPos = std::max(0, std::min(g_sdScPos, g_sdScMax));
    if (g_sdScPos) SdScMove(-g_sdScPos);
    SdScClip();
    SCROLLINFO si;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;   // 不需捲動的頁面捲軸停用但保留，視窗寬度不變
    si.nMax = bottom - g_sdScTop - 1;
    si.nPage = (UINT)(g_sdScBottom - g_sdScTop);
    si.nPos = g_sdScPos;
    SetScrollInfo(g_sdScDlg, SB_VERT, &si, TRUE);
    if (!quietSig || SdScSignature() != quietSig) SdScRedraw(0);
}

// 排版期間暫時捲回最上面 (可巢狀)
struct SdScrollHold {
    bool on;
    unsigned sig;
    // quiet：只調整版面 (不改文字或顯示狀態) 的排版用；版面沒變就不重畫，避免閃一下
    explicit SdScrollHold(bool quiet = false) : on(g_sdScDlg != NULL), sig(0) {
        if (on && g_sdScHold++ == 0) {
            SdScFastEnd();   // 排版前所有控制項要在一致的位置
            if (quiet) sig = SdScSignature();
            if (g_sdScPos) SdScMove(g_sdScPos);
        }
    }
    ~SdScrollHold() {
        if (on && --g_sdScHold == 0) SdScApply(sig);
    }
};

static void SdScrollStop() {
    if (g_sdScAnim && g_sdScDlg) KillTimer(g_sdScDlg, TIMER_SD_SCROLL);
    g_sdScAnim = false;
    SdScFastEnd();
}

static void SdScrollTo(int pos) {
    if (!g_sdScDlg) return;
    pos = std::max(0, std::min(pos, g_sdScMax));
    if (pos == g_sdScPos) return;
    if (g_sdScHold) {   // 正在排版：排完由 SdScApply 套用
        g_sdScPos = pos;
        return;
    }
    // 版面沒有變：直接移動差距，不用捲回最上面再捲下來
    const int dy = g_sdScPos - pos;
    RedrawWindow(g_sdScDlg, NULL, NULL, RDW_UPDATENOW | RDW_ALLCHILDREN);   // 搬移前先把還沒畫的畫完
    SdScMove(g_sdScPos - pos);
    g_sdScPos = pos;
    SdScClip();
    // 畫面上原有的內容整塊搬移 (含控制項)，不擦掉重畫，才不會閃爍
    RECT v;
    GetClientRect(g_sdScDlg, &v);
    v.left = g_sdScLeft;
    v.top = g_sdScTop;
    v.bottom = g_sdScBottom;
    HRGN upd = CreateRectRgn(0, 0, 0, 0);
    ScrollWindowEx(g_sdScDlg, 0, dy, &v, &v, upd, NULL, 0);
    SetScrollPos(g_sdScDlg, SB_VERT, pos, TRUE);
    RedrawWindow(g_sdScDlg, NULL, upd, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    DeleteObject(upd);
}

static LRESULT CALLBACK SdScCtlProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC old = (WNDPROC)GetPropW(h, L"SdProc");
    if (msg == WM_MOUSEWHEEL && g_sdScDlg) {
        wchar_t cls[16];
        cls[0] = 0;
        GetClassNameW(h, cls, 16);
        const LONG st = GetWindowLongW(h, GWL_STYLE);
        // 收合的下拉選單：滾輪捲頁面，避免捲動時不小心改到選項；沒有捲軸的說明框也交給頁面
        if ((lstrcmpiW(cls, L"ComboBox") == 0 && !SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0)) ||
            (lstrcmpiW(cls, L"Edit") == 0 && (st & ES_MULTILINE) && !(st & WS_VSCROLL))) {
            SendMessageW(g_sdScDlg, msg, wp, lp);
            return 0;
        }
    }
    if (msg == WM_SETFOCUS && g_sdScDlg && !(GetKeyState(VK_LBUTTON) & 0x8000)) PostMessageW(g_sdScDlg, WM_SD_SHOWCTL, (WPARAM)h, 0);
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)old);
        RemovePropW(h, L"SdProc");
        RemovePropW(h, L"SdClip");
        RemovePropW(h, L"SdTop");
        RemovePropW(h, L"SdBot");
    }
    return CallWindowProcW(old, h, msg, wp, lp);
}

static void SdScrollEnd() {
    g_sdScAnim = false;
    g_sdScFast = false;
    g_sdScSkip.clear();
    g_sdScLag = 0;
    for (size_t k = 0; k < g_sdScStyles.size(); ++k)
        if (IsWindow(g_sdScStyles[k].first)) SetClassLongPtrW(g_sdScStyles[k].first, GCL_STYLE, (LONG_PTR)g_sdScStyles[k].second);
    g_sdScStyles.clear();
    g_sdScDlg = NULL;
    g_sdScCtx = NULL;
    g_sdScPos = g_sdScMax = g_sdScHold = 0;
}

// 視窗建立並排版完成後呼叫：比螢幕工作區高才啟用捲動
static void SdScrollFit(HWND dlg, SetCtx* c) {
    SdScrollEnd();
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(dlg, MONITOR_DEFAULTTONEAREST), &mi)) return;
    RECT wr, before, after;
    GetWindowRect(dlg, &wr);
    const int workH = mi.rcWork.bottom - mi.rcWork.top;
    const int cut = (wr.bottom - wr.top) - workH;
    if (cut <= 0) {   // 放得下：只確保整個視窗在工作區內 (重新建立後大小可能變了)
        const int x = std::max((int)mi.rcWork.left, std::min((int)wr.left, (int)(mi.rcWork.right - (wr.right - wr.left))));
        const int y = std::max((int)mi.rcWork.top, std::min((int)wr.top, (int)(mi.rcWork.bottom - (wr.bottom - wr.top))));
        if (c->hasPos && (x != wr.left || y != wr.top)) SetWindowPos(dlg, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }

    GetClientRect(dlg, &before);
    SetWindowLongW(dlg, GWL_STYLE, GetWindowLongW(dlg, GWL_STYLE) | WS_VSCROLL);
    SetWindowPos(dlg, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    GetClientRect(dlg, &after);
    const int add = before.right - after.right;   // 捲軸占掉的寬度，視窗加寬補回來
    const int w = wr.right - wr.left + add;
    const int x = std::max((int)mi.rcWork.left, std::min((int)wr.left - add / 2, (int)mi.rcWork.right - w));
    SetWindowPos(dlg, NULL, x, mi.rcWork.top, w, workH, SWP_NOZORDER | SWP_NOACTIVATE);

    g_sdScDlg = dlg;
    g_sdScCtx = c;
    static const int btns[] = { IDOK, IDCANCEL, MD_APPLY };
    for (int k = 0; k < 3; ++k) {
        HWND h = GetDlgItem(dlg, btns[k]);
        const RECT r = SdScRect(h);
        SetWindowPos(h, NULL, r.left, r.top - cut, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    HWND nav = GetDlgItem(dlg, SD_NAV);
    RECT nr = SdScRect(nav);
    nr.bottom -= cut;
    SetWindowPos(nav, NULL, 0, 0, nr.right - nr.left, nr.bottom - nr.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT top = { 0, 0, 0, Lay::PageTop };
    MapDialogRect(dlg, &top);
    g_sdScTop = top.bottom;
    g_sdScBottom = SdScRect(nav).bottom;   // 可見範圍的下緣和左側選單的下緣對齊
    g_sdScLeft = SdScRect(nav).right;

    for (size_t k = 0; k < c->pageOf.size(); ++k) {
        if (c->pageOf[k].second < 0) continue;
        HWND h = GetDlgItem(dlg, c->pageOf[k].first);
        if (!h) continue;
        const ULONG_PTR cs = GetClassLongPtrW(h, GCL_STYLE);   // 同一類別只有第一個控制項會進到這裡
        if (cs & CS_PARENTDC) {
            g_sdScStyles.push_back(std::make_pair(h, cs));
            SetClassLongPtrW(h, GCL_STYLE, (LONG_PTR)(cs & ~(ULONG_PTR)CS_PARENTDC));
        }
        SetPropW(h, L"SdProc", (HANDLE)GetWindowLongPtrW(h, GWLP_WNDPROC));
        SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)SdScCtlProc);
    }
    SdScApply(0);
}

// 漸進捲動：照經過的時間算位置 (慢起、加速、再減速)，畫面慢時少畫幾步、總時間不變
static void SdScrollStep() {
    const double u = (SdScNow() - g_sdScStart) / kSdScMs;
    if (u >= 1) {
        SdScrollTo(g_sdScTarget);
        SdScrollStop();
        return;
    }
    const double d = g_sdScTarget - g_sdScFrom;
    const double p = g_sdScSlope * (u * u * u - 2 * u * u + u) + d * (3 * u * u - 2 * u * u * u);
    SdScrollTo(g_sdScFrom + (int)(p < 0 ? p - 0.5 : p + 0.5));
}

// 漸進捲到指定位置；捲動中再指定時，目的地累加並接續目前的速度
static void SdScrollSmooth(int delta) {
    const int to = std::max(0, std::min((g_sdScAnim ? g_sdScTarget : g_sdScPos) + delta, g_sdScMax));
    if (to == g_sdScPos) {
        SdScrollStop();
        return;
    }
    const double now = SdScNow();
    double speed = 0;   // 目前速度 (像素 / 毫秒)
    if (g_sdScAnim) {
        const double u = std::min(1.0, (now - g_sdScStart) / kSdScMs), d0 = g_sdScTarget - g_sdScFrom;
        speed = (g_sdScSlope * (3 * u * u - 4 * u + 1) + d0 * (6 * u - 6 * u * u)) / kSdScMs;
    }
    g_sdScFrom = g_sdScPos;
    g_sdScTarget = to;
    const double d = to - g_sdScFrom;
    double m = speed * kSdScMs;
    if (m * d < 0) m = 0;                              // 反方向：重新起步
    if (std::fabs(m) > 3 * std::fabs(d)) m = 3 * d;    // 不超過目的地
    g_sdScSlope = m;
    g_sdScStart = now;
    if (!g_sdScAnim) {
        g_sdScAnim = true;
        SdScFastBegin();
        SetTimer(g_sdScDlg, TIMER_SD_SCROLL, 10, NULL);   // 系統實際約每 16 毫秒一次
    }
}

// 設定視窗的捲動訊息；有處理時回傳 true
static bool SdScrollMsg(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    if (!g_sdScDlg || dlg != g_sdScDlg) return false;
    RECT line = { 0, 0, 0, Lay::Row };
    MapDialogRect(dlg, &line);
    const int page = g_sdScBottom - g_sdScTop;
    switch (msg) {
    case WM_VSCROLL: {
        if (lp) return false;   // 來自捲軸控制項，不是視窗的捲軸
        switch (LOWORD(wp)) {
        case SB_LINEUP: SdScrollSmooth(-line.bottom); break;
        case SB_LINEDOWN: SdScrollSmooth(line.bottom); break;
        case SB_PAGEUP: SdScrollSmooth(-page); break;
        case SB_PAGEDOWN: SdScrollSmooth(page); break;
        case SB_TOP: SdScrollSmooth(-g_sdScMax); break;
        case SB_BOTTOM: SdScrollSmooth(g_sdScMax); break;
        case SB_THUMBTRACK:   // 拖曳捲軸直接跟著走
        case SB_THUMBPOSITION:
            if (g_sdScAnim) SdScrollStop();
            if (!g_sdScFast) {
                SdScFastBegin();
                g_sdScStart = SdScNow();
            }
            SdScrollTo(HIWORD(wp));
            break;
        case SB_ENDSCROLL:    // 放開捲軸：補移隱藏的控制項
            if (!g_sdScAnim) SdScFastEnd();
            break;
        }
        return true;
    }
    case WM_MOUSEWHEEL:
        SdScrollSmooth(-GET_WHEEL_DELTA_WPARAM(wp) * (line.bottom * 3) / WHEEL_DELTA);
        return true;
    case WM_TIMER:
        if (wp != TIMER_SD_SCROLL) return false;
        SdScrollStep();
        return true;
    case WM_SD_SHOWCTL: {
        HWND h = (HWND)wp;
        if (!IsWindow(h) || GetParent(h) != dlg) return true;
        const int id = GetDlgCtrlID(h);
        SdScrollStop();
        for (size_t k = 0; k < g_sdScCtx->pageOf.size(); ++k) {
            if (g_sdScCtx->pageOf[k].first != id || g_sdScCtx->pageOf[k].second < 0) continue;
            const RECT r = SdScRect(h);
            if (r.top < g_sdScTop) SdScrollTo(g_sdScPos - (g_sdScTop - r.top));
            else if (r.bottom > g_sdScBottom) SdScrollTo(g_sdScPos + std::min(r.bottom - g_sdScBottom, r.top - g_sdScTop));
        }
        return true;
    }
    }
    return false;
}
