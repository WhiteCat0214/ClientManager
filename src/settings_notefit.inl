// ClientManager 模組：設定視窗：說明框自動排版 (「說明」/「實際數值」框依內容調整高度，含關於頁的說明文字捲軸)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---- 「說明」/「實際數值」框依內容調整高度 ----

struct NoteCtl { HWND h; RECT r; };      // 控制項與它原本的位置 (視窗內座標)
struct NoteFit {
    WORD box, text;                      // 說明框與文字
    int maxBottom;                       // 說明框下緣上限 (對話框單位)
    WORD resBox, resText;                // 上方的「實際數值」框 (0 = 沒有)
    int page;                            // pageOf 的頁碼 (1000 + n = 計時工具第 n 個標籤頁)
    WORD follow;                         // 說明框緊接在這個群組框下方 (0 = 固定位置)
    WORD below;                          // 緊接在說明框下方的一行文字 (0 = 沒有)
    std::vector<NoteCtl> above;          // 有「實際數值」框的頁面：說明框以外的控制項 (一起重新排列)
    NoteCtl cBox, cText, cResBox, cResText, cBelow;
    std::wstring pending;                // 還沒填入的說明文字 (建立控制項時先留空，第一次排版才填)
};
static std::vector<NoteFit> g_noteFits;
static bool g_noteReady = false;
static SetCtx* g_noteCtx = NULL;
static std::wstring g_aboutPending;   // 「關於」頁還沒填入的說明文字

static NoteCtl NoteCtlOf(HWND dlg, WORD id) {
    NoteCtl n;
    n.h = GetDlgItem(dlg, id);
    SetRectEmpty(&n.r);
    GetWindowRect(n.h, &n.r);
    MapWindowPoints(NULL, dlg, (POINT*)&n.r, 2);
    return n;
}

// 位置沒有改變時不動作 (避免閃爍)
static bool NotePlace(HWND dlg, const NoteCtl& n, int top, int height) {
    RECT now = NoteCtlOf(dlg, (WORD)GetDlgCtrlID(n.h)).r;
    if (now.top == top && now.bottom - now.top == height) return false;
    SetWindowPos(n.h, NULL, n.r.left, top, n.r.right - n.r.left, height, SWP_NOZORDER | SWP_NOACTIVATE);
    return true;
}

static int NoteDluY(HWND dlg, int v) {
    RECT r = { 0, 0, 0, v };
    MapDialogRect(dlg, &r);
    return r.bottom;
}

// 「關於」頁的說明文字：放得下時不顯示捲軸，放不下 (例如英文較長) 才顯示
static void AboutTextFit(HWND dlg) {
    HWND h = GetDlgItem(dlg, AB_TEXT);
    if (!h) return;
    ShowScrollBar(h, SB_VERT, FALSE);
    HDC dc = GetDC(h);
    HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(h, dc);
    RECT r;
    GetWindowRect(h, &r);
    const int need = (int)SendMessageW(h, EM_GETLINECOUNT, 0, 0) * tm.tmHeight + 2;
    if (need > r.bottom - r.top) ShowScrollBar(h, SB_VERT, TRUE);
}

static bool TmrPgInFrame(SetCtx* c, int pg);   // settings_timer.inl

static void NoteFitLayout(HWND dlg) {
    if (!g_noteReady) return;
    SdScrollHold hold(true);
    bool moved = false;
    const int pad = NoteDluY(dlg, 7);   // 說明框：框內最後一個元件到下緣 (與上緣到第一個元件視覺上等距)
    const int rpad = NoteDluY(dlg, Lay::BotPad);   // 「實際數值」框：文字到下緣 (與其他群組框的底部留白相同)
    const int gap = NoteDluY(dlg, Lay::Gap);       // 框與框的間距 (與其他群組框相同)
    for (size_t i = 0; i < g_noteFits.size(); ++i) {
        NoteFit& f = g_noteFits[i];
        if (f.page < 1000 && f.page != g_noteCtx->page) continue;   // 只排目前這一頁，其他頁切換過去時 (SelectPage) 才排
        int above = 0;   // 有「實際數值」框的頁面：排版後說明框上方內容的下緣
        if (f.resBox) {
            wchar_t buf[1024];
            buf[0] = 0;
            GetWindowTextW(f.cResText.h, buf, 1024);
            HDC dc = GetDC(f.cResText.h);
            HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(f.cResText.h, WM_GETFONT, 0, 0));
            RECT tr = { 0, 0, f.cResText.r.right - f.cResText.r.left, 0 };
            DrawTextW(dc, buf[0] ? buf : L" ", -1, &tr, DT_CALCRECT | DT_WORDBREAK);
            SelectObject(dc, old);
            ReleaseDC(f.cResText.h, dc);
            const int resBottom = f.cResBox.r.bottom;
            const int delta = (f.cResText.r.top - f.cResBox.r.top) + tr.bottom + rpad - (resBottom - f.cResBox.r.top);


            // 分列：群組框以外的控制項依上緣分組；每個群組框的第一列之外，其餘各列前面的間距可調整
            std::vector<int> rows;
            std::vector<bool> isBox(f.above.size(), false);
            for (size_t k = 0; k < f.above.size(); ++k) {
                wchar_t cls[16];
                cls[0] = 0;
                GetClassNameW(f.above[k].h, cls, 16);
                isBox[k] = lstrcmpiW(cls, L"Button") == 0 && (GetWindowLongW(f.above[k].h, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX;
                if (!isBox[k]) rows.push_back(f.above[k].r.top);
            }
            std::sort(rows.begin(), rows.end());
            std::vector<int> starts;
            for (size_t k = 0; k < rows.size(); ++k)
                if (starts.empty() || rows[k] - starts.back() > NoteDluY(dlg, 6)) starts.push_back(rows[k]);
            std::vector<bool> flex(starts.size(), true);
            if (!flex.empty()) flex[0] = false;
            for (size_t k = 0; k < f.above.size(); ++k) {
                if (!isBox[k]) continue;
                for (size_t r = 0; r < starts.size(); ++r)
                    if (starts[r] >= f.above[k].r.top) { flex[r] = false; break; }
            }
            int flexN = 0, bottom0 = 0;
            for (size_t r = 0; r < flex.size(); ++r) flexN += flex[r] ? 1 : 0;
            for (size_t k = 0; k < f.above.size(); ++k) {
                if (!isBox[k]) continue;
                const int b = f.above[k].r.bottom + (f.above[k].r.bottom >= resBottom ? delta : 0);
                if (b > bottom0) bottom0 = b;
            }
            // 列距固定 (Lay::Row)，不依剩餘高度伸縮，每一頁的列距才會一致；說明放不下時說明框自己出現捲軸
            (void)flexN; (void)bottom0;
            const int extra = 0;
            auto shiftAt = [&](int y) {
                int v = y >= resBottom ? delta : 0;
                for (size_t r = 0; r < starts.size(); ++r)
                    if (flex[r] && starts[r] <= y) v += extra;
                return v;
            };
            for (size_t k = 0; k < f.above.size(); ++k) {
                const NoteCtl& n = f.above[k];
                const int id = GetDlgCtrlID(n.h);
                const int nt = n.r.top + shiftAt(n.r.top);
                int nh = n.r.bottom - n.r.top;
                if (isBox[k]) nh = n.r.bottom + shiftAt(n.r.bottom) - nt;
                if (id == f.resBox) nh = (f.cResText.r.top - f.cResBox.r.top) + tr.bottom + rpad;
                if (id == f.resText) nh = tr.bottom;
                if (isBox[k] && nt + nh > above) above = nt + nh;
                wchar_t cls[16];
                cls[0] = 0;
                GetClassNameW(n.h, cls, 16);
                if (lstrcmpiW(cls, L"ComboBox") == 0) {   // 下拉選單只移動位置，高度含清單不可改
                    if (NoteCtlOf(dlg, (WORD)id).r.top != nt) {
                        SetWindowPos(n.h, NULL, n.r.left, nt, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                        moved = true;
                    }
                } else {
                    moved |= NotePlace(dlg, n, nt, nh);
                }
            }
        }
        // 說明：依換行後的行數；超過下緣上限時才顯示捲軸
        int top = above ? above + gap : f.cBox.r.top;
        if (f.follow) top = NoteCtlOf(dlg, f.follow).r.bottom + gap;
        if (f.page >= 1000) {   // 計時工具：分頁框縮到目前內容的高度，說明放在框外下方
            if (!(GetWindowLongW(f.cBox.h, GWL_STYLE) & WS_VISIBLE)) continue;   // 不是目前的標籤頁
            int bottom = 0;   // 四個分頁共用同一個框高：取所有分頁 (含目前沒顯示的列) 最下面的控制項
            for (size_t k = 0; k < g_noteCtx->pageOf.size(); ++k) {
                const WORD id = g_noteCtx->pageOf[k].first;
                if (g_noteCtx->pageOf[k].second < 1000) continue;
                if (!TmrPgInFrame(g_noteCtx, g_noteCtx->pageOf[k].second)) continue;
                bool isNote = false;
                for (size_t m = 0; m < g_noteFits.size(); ++m)
                    if (id == g_noteFits[m].box || id == g_noteFits[m].text) isNote = true;
                if (isNote) continue;
                NoteCtl n = NoteCtlOf(dlg, id);
                if (n.h && n.r.bottom > bottom) bottom = n.r.bottom;
            }
            if (bottom) {
                NoteCtl frame = NoteCtlOf(dlg, SD_T_TAB);
                const int frameBottom = bottom + NoteDluY(dlg, Lay::TmrPad);
                moved |= NotePlace(dlg, frame, frame.r.top, frameBottom - frame.r.top);
                top = frameBottom + gap;
            }
        }
        if (!f.pending.empty()) {   // 這個說明框第一次顯示
            SetWindowTextW(f.cText.h, f.pending.c_str());
            f.pending.clear();
        }
        const int head = f.cText.r.top - f.cBox.r.top;
        const int room = NoteDluY(dlg, f.maxBottom) - top - head - pad;
        HWND h = f.cText.h;
        ShowScrollBar(h, SB_VERT, FALSE);
        HDC dc = GetDC(h);
        HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
        TEXTMETRICW tm;
        GetTextMetricsW(dc, &tm);
        SelectObject(dc, old);
        ReleaseDC(h, dc);
        int need = (int)SendMessageW(h, EM_GETLINECOUNT, 0, 0) * tm.tmHeight + 2;
        const bool scroll = need > room;
        const int textH = scroll ? room : need;
        moved |= NotePlace(dlg, f.cText, top + head, textH);
        moved |= NotePlace(dlg, f.cBox, top, head + textH + pad);
        if (f.below) moved |= NotePlace(dlg, f.cBelow, top + head + textH + pad + gap, f.cBelow.r.bottom - f.cBelow.r.top);
        if (scroll) ShowScrollBar(h, SB_VERT, TRUE);
    }
    if (g_noteCtx->page == SP_ABOUT && !g_aboutPending.empty()) {
        SetDlgItemTextW(dlg, AB_TEXT, g_aboutPending.c_str());
        g_aboutPending.clear();
    }
    AboutTextFit(dlg);
    if (moved) RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

// 視窗建立後記下原本位置 (之後的排版都由原本位置計算)
static void NoteLayoutInit(HWND dlg, SetCtx* c) {
    g_noteCtx = c;
    const std::vector<std::pair<WORD, int> >& pageOf = c->pageOf;
    for (size_t i = 0; i < g_noteFits.size(); ++i) {
        NoteFit& f = g_noteFits[i];
        f.cBox = NoteCtlOf(dlg, f.box);
        f.cText = NoteCtlOf(dlg, f.text);
        if (f.below) f.cBelow = NoteCtlOf(dlg, f.below);
        f.above.clear();
        if (!f.resBox) continue;
        f.cResBox = NoteCtlOf(dlg, f.resBox);
        f.cResText = NoteCtlOf(dlg, f.resText);
        int page = -1;
        for (size_t k = 0; k < pageOf.size(); ++k)
            if (pageOf[k].first == f.resBox) page = pageOf[k].second;
        for (size_t k = 0; k < pageOf.size(); ++k) {
            const WORD id = pageOf[k].first;
            if (pageOf[k].second != page || id == f.box || id == f.text) continue;
            NoteCtl n = NoteCtlOf(dlg, id);
            if (n.h) f.above.push_back(n);
        }
    }
    g_noteReady = true;
    NoteFitLayout(dlg);
}
