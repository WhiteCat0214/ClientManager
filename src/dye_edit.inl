// ClientManager 模組：染色小幫手：在畫面上編輯座標
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  在畫面上編輯：設定部位按鈕 (DyePart) 與「選擇顏色」按鈕 (DyeSel) 的座標
//  一個涵蓋所有螢幕的分層視窗：深色半透明背景 (框內挖洞，看得到遊戲)，畫面上有三個框：
//    綠框 = 色盤 (只用來對位，不儲存)；藍框 1 = 部位按鈕 (X0 / X1 / Y0 / DY)；藍框 2 = 選擇顏色按鈕 (SelX / SelY)
//  座標都相對色盤內部左上角。橫幅、按鈕、標籤都是自己畫、自己處理點擊 (遠端桌面也能正常顯示)。
// ---------------------------------------------------------------------------
static const int kDyeEdMargin = 10;   // 線距離所屬藍框邊緣至少幾像素
static const int kDyeEdRing = 3;      // 框線粗細 (畫在範圍外側，範圍內部不被蓋住)
static const int kDyeEdTol = 4;       // 點選框線 / 線的容許範圍

struct DyeEdRect { int l, t, r, b; };   // [l, r) x [t, b)，相對色盤內部左上角

static bool g_dyeEditing = false;
static bool g_dyeEdClassReg = false;
static HWND g_dyeEdWnd = NULL;
static HDC g_dyeEdDc = NULL;
static HBITMAP g_dyeEdDib = NULL;
static HGDIOBJ g_dyeEdOldBmp = NULL;
static void* g_dyeEdBits = NULL;
static int g_dyeEdVX = 0, g_dyeEdVY = 0, g_dyeEdVW = 0, g_dyeEdVH = 0;   // 虛擬螢幕
static int g_dyeEdGX = 0, g_dyeEdGY = 0;       // 綠框 (色盤內部左上角) 的螢幕座標
static DyeEdRect g_dyeEdBox[2];                // 藍框 1 / 2
static int g_dyeEdV[6], g_dyeEdV0[6];          // 目前座標 / 開始時的座標：X0, X1, Y0, DY, SelX, SelY
static int g_dyeEdSel = 0;                     // 0 = 無，1 = 綠框，2 / 3 = 藍框 1 / 2，10 + k = 線 (k: 0 X0, 1 X1, 2 列1, 3 列2, 4 列3, 5 SelX, 6 SelY)
static bool g_dyeEdDirty = false;
static RECT g_dyeEdPanel = { 0, 0, 0, 0 };     // 橫幅 (螢幕座標)
static int g_dyeEdBarHot = 0, g_dyeEdBarDown = 0;   // 橫幅按鈕：1 = 儲存座標，2 = 取消，3 = 尋找色盤
static int g_dyeEdDrag = 0;                    // 拖曳中：0 = 無，1 = 框，2 = 線，3 = 橫幅
static POINT g_dyeEdAnchor = { 0, 0 };
static int g_dyeEdOrigG[2], g_dyeEdOrigV[6];
static POINT g_dyeEdPanelOrig = { 0, 0 };
static std::wstring g_dyeEdMsg;                // 橫幅下方的訊息 (找不到色盤等)

// 偵測遊戲的色盤 (和小幫手執行時用同一套偵測)：成功回傳色盤內部的螢幕範圍
// moveCursor = true：遊戲在背景時收不到滑鼠移動，會一直認為游標停在色盤上，畫出的取樣標記可能蓋住黑框，
//                    所以先把遊戲帶到前景，找不到時把游標移到客戶區角落再找 (呼叫前編輯視窗必須是隱藏的，游標才會移到遊戲上)
static bool DyeLocateWheel(RECT* out, int* err, bool moveCursor) {
    HWND gh = MirGameWindow();
    if (!gh) { *err = S_DYE_E_NOGAME; return false; }
    if (IsIconic(gh)) { *err = S_DYE_E_MIN; return false; }
    if (MirIsExclusive(gh)) { *err = S_DYE_E_EXCL; return false; }
    POINT org;
    int cw = 0, ch = 0;
    if (!MirClient(gh, &org, &cw, &ch)) { *err = S_DYE_E_NOGAME; return false; }
    if (moveCursor && GetForegroundWindow() != gh) {
        DyeFocusWindow(gh);
        Sleep(200);
    }
    DyeImg full;
    if (!DyeGrab(org.x, org.y, cw, ch, full)) { *err = S_DYE_E_CAP; return false; }
    int wx = 0, wy = 0;
    bool found = DyeFindWheel(full, &wx, &wy);
    for (int k = 0; moveCursor && !found && k < 4; ++k) {
        const int kIn = 24;
        DyeMove(org.x + ((k == 1 || k == 2) ? cw - kIn : kIn), org.y + ((k & 1) ? ch - kIn : kIn));
        Sleep(200);
        if (!DyeGrab(org.x, org.y, cw, ch, full)) { *err = S_DYE_E_CAP; return false; }
        found = DyeFindWheel(full, &wx, &wy);
    }
    if (!found) { *err = S_DYE_E_NOWHEEL; return false; }
    out->left = org.x + wx;
    out->top = org.y + wy;
    out->right = out->left + kDyeWheel;
    out->bottom = out->top + kDyeWheel;
    return true;
}

static bool DyeEdIntersect(const DyeEdRect& a, const DyeEdRect& b) {
    return a.l < b.r && b.l < a.r && a.t < b.b && b.t < a.b;
}

// 目前哪些框互相重疊 (bit0 = 藍框 1 與綠框，bit1 = 藍框 2 與綠框，bit2 = 兩個藍框)
static int DyeEdOverlapMask(const DyeEdRect* b) {
    const DyeEdRect g = { 0, 0, kDyeWheel, kDyeWheel };
    int m = 0;
    if (DyeEdIntersect(b[0], g)) m |= 1;
    if (DyeEdIntersect(b[1], g)) m |= 2;
    if (DyeEdIntersect(b[0], b[1])) m |= 4;
    return m;
}

// 依座標推算藍框 (實際按鈕範圍外擴 15px，右側不壓到色盤)：框永遠跟著線走，線往外推框就撐開、縮回框就縮小，格子大小一致
static void DyeEdBoxesFor(const int* v, DyeEdRect* out) {
    int xl = std::min(v[0], v[1]), xr = std::max(v[0], v[1]);
    out[0].l = xl - 40;
    out[0].r = xr + 33;
    out[0].t = v[2] - 29;
    out[0].b = v[2] + 2 * v[3] + 31;
    out[1].l = v[4] - 49;
    out[1].r = v[4] + 49;
    out[1].t = v[5] - 31;
    out[1].b = v[5] + 32;
}

static void DyeEdMakeBoxes() {
    DyeEdBoxesFor(g_dyeEdV, g_dyeEdBox);
}

static bool DyeEdValuesOk(const int* nv) {   // 範圍、框不會新碰到其他框
    for (int i = 0; i < 6; ++i) {
        if (nv[i] < kDyeGeoLo[i] || nv[i] > kDyeGeoHi[i]) return false;
    }
    DyeEdRect nb[2];
    DyeEdBoxesFor(nv, nb);
    return (DyeEdOverlapMask(nb) & ~DyeEdOverlapMask(g_dyeEdBox)) == 0;
}

static bool DyeEdParamOk(int p, int val) {   // 檢查把座標 p 改成 val 是否可行
    int nv[6];
    for (int i = 0; i < 6; ++i) nv[i] = g_dyeEdV[i];
    nv[p] = val;
    return DyeEdValuesOk(nv);
}

static void DyeEdParamSet(int p, int val) {
    g_dyeEdV[p] = val;
    DyeEdMakeBoxes();
    g_dyeEdDirty = true;
}

// 把座標 p 往 desired 移動，碰到其他框 / 範圍上限就停在最遠能到的位置
static void DyeEdParamToward(int p, int desired) {
    int cur = g_dyeEdV[p];
    if (desired == cur) return;
    if (DyeEdParamOk(p, desired)) {
        DyeEdParamSet(p, desired);
        return;
    }
    int n = std::abs(desired - cur), sg = desired > cur ? 1 : -1;
    int lo = 0, hi = n - 1;
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        if (DyeEdParamOk(p, cur + sg * mid)) lo = mid;
        else hi = mid - 1;
    }
    if (lo > 0) DyeEdParamSet(p, cur + sg * lo);
}

// 藍框整個平移 (框內所有座標一起變)
static bool DyeEdShiftOk(int k, int dx, int dy) {
    int nv[6];
    for (int i = 0; i < 6; ++i) nv[i] = g_dyeEdV[i];
    if (k == 0) { nv[0] += dx; nv[1] += dx; nv[2] += dy; }
    else { nv[4] += dx; nv[5] += dy; }
    return DyeEdValuesOk(nv);
}

static void DyeEdShiftApply(int k, int dx, int dy) {
    if (k == 0) { g_dyeEdV[0] += dx; g_dyeEdV[1] += dx; g_dyeEdV[2] += dy; }
    else { g_dyeEdV[4] += dx; g_dyeEdV[5] += dy; }
    DyeEdMakeBoxes();
    g_dyeEdDirty = true;
}

static void DyeEdBlueToward(int k, int wantDx, int wantDy) {   // wantDx / wantDy = 相對目前位置想移動的量
    for (int axis = 0; axis < 2; ++axis) {
        int want = axis == 0 ? wantDx : wantDy;
        if (!want) continue;
        int sg = want > 0 ? 1 : -1, n = std::abs(want);
        int lo = 0, hi = n;
        auto ok = [&](int t) { return axis == 0 ? DyeEdShiftOk(k, sg * t, 0) : DyeEdShiftOk(k, 0, sg * t); };
        if (ok(n)) lo = n;
        else {
            hi = n - 1;
            while (lo < hi) {
                int mid = (lo + hi + 1) / 2;
                if (ok(mid)) lo = mid;
                else hi = mid - 1;
            }
        }
        if (lo > 0) {
            if (axis == 0) DyeEdShiftApply(k, sg * lo, 0);
            else DyeEdShiftApply(k, 0, sg * lo);
        }
    }
}

static void DyeEdGreenTo(int gx, int gy) {   // 綠框整個色盤留在螢幕內；藍框相對位置不變，所以跟著走
    gx = std::max(g_dyeEdVX, std::min(gx, g_dyeEdVX + g_dyeEdVW - kDyeWheel));
    gy = std::max(g_dyeEdVY, std::min(gy, g_dyeEdVY + g_dyeEdVH - kDyeWheel));
    if (gx == g_dyeEdGX && gy == g_dyeEdGY) return;
    g_dyeEdGX = gx;
    g_dyeEdGY = gy;
    g_dyeEdDirty = true;
}

// ---- 點選判定 ----
static bool DyeEdNearFrame(const DyeEdRect& b, int x, int y) {   // 框線 (範圍邊緣) 左右各 kDyeEdTol 內
    bool outer = x >= b.l - kDyeEdTol && x < b.r + kDyeEdTol && y >= b.t - kDyeEdTol && y < b.b + kDyeEdTol;
    bool inner = x >= b.l + kDyeEdTol && x < b.r - kDyeEdTol && y >= b.t + kDyeEdTol && y < b.b - kDyeEdTol;
    return outer && !inner;
}

static bool DyeEdInside(const DyeEdRect& b, int x, int y) {
    return x >= b.l && x < b.r && y >= b.t && y < b.b;
}

// 螢幕座標 (sx, sy) 點到什麼：1 綠框，2 / 3 藍框，10 + k 線，0 = 空白
static int DyeEdHit(int sx, int sy) {
    int x = sx - g_dyeEdGX, y = sy - g_dyeEdGY;
    const DyeEdRect g = { 0, 0, kDyeWheel, kDyeWheel };
    // 1. 先看有沒有點中框線 (綠框優先)
    if (DyeEdNearFrame(g, x, y)) return 1;
    if (DyeEdNearFrame(g_dyeEdBox[0], x, y)) return 2;
    if (DyeEdNearFrame(g_dyeEdBox[1], x, y)) return 3;
    // 2. 框內：找線 (離得最近的)
    int best = 0, bestD = kDyeEdTol + 1;
    if (DyeEdInside(g_dyeEdBox[0], x, y)) {
        for (int k = 0; k < 2; ++k) {
            int d = std::abs(x - g_dyeEdV[k]);
            if (d < bestD) { bestD = d; best = 10 + k; }
        }
        for (int i = 0; i < 3; ++i) {
            int d = std::abs(y - (g_dyeEdV[2] + i * g_dyeEdV[3]));
            if (d < bestD) { bestD = d; best = 12 + i; }
        }
        if (best) return best;
        return 2;   // 3. 框內沒有命中線：選取整框
    }
    if (DyeEdInside(g_dyeEdBox[1], x, y)) {
        int d = std::abs(x - g_dyeEdV[4]);
        if (d < bestD) { bestD = d; best = 15; }
        d = std::abs(y - g_dyeEdV[5]);
        if (d < bestD) { bestD = d; best = 16; }
        return best ? best : 3;
    }
    if (DyeEdInside(g, x, y)) return 1;
    return 0;
}

// ---- 橫幅 ----
static RECT DyeEdBtnRect(int idx) {   // 橫幅內的按鈕 (螢幕座標)：右側由上而下
    int s = OverlayDpi();
    int bw = MulDiv(104, s, 96), bh = MulDiv(26, s, 96), pad = MulDiv(14, s, 96), top = MulDiv(12, s, 96), gap = MulDiv(8, s, 96);
    RECT r;
    r.right = g_dyeEdPanel.right - pad;
    r.left = r.right - bw;
    r.top = g_dyeEdPanel.top + top + (idx - 1) * (bh + gap);
    r.bottom = r.top + bh;
    return r;
}

static int DyeEdBtnHit(int sx, int sy) {
    POINT p = { sx, sy };
    for (int i = 1; i <= 3; ++i) {
        RECT r = DyeEdBtnRect(i);
        if (PtInRect(&r, p)) return i;
    }
    return 0;
}

static bool DyeEdChanged() {   // 藍框座標有沒有變動 (綠框移動不算)
    for (int i = 0; i < 6; ++i) {
        if (g_dyeEdV[i] != g_dyeEdV0[i]) return true;
    }
    return false;
}

// ---- 繪製 ----
static void DyeEdDrawLabel(Gdiplus::Graphics& gfx, const std::wstring& text, const RECT& box, Gdiplus::Color ring, int s, bool above = false) {
    // 預設放在框下方 (放不下改放上方)；above = true 時優先放在上方 (綠框用，才不會被藍框的標籤蓋住)，限制在螢幕內
    Gdiplus::Font f(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(12, s, 96), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::RectF tb;
    const Gdiplus::StringFormat* tf = Gdiplus::StringFormat::GenericTypographic();
    gfx.MeasureString(text.c_str(), -1, &f, Gdiplus::PointF(0.0f, 0.0f), tf, &tb);
    int padX = MulDiv(8, s, 96), padY = MulDiv(3, s, 96);
    int w = (int)tb.Width + 2 * padX, h = (int)tb.Height + 2 * padY;
    int x = box.left - g_dyeEdVX, y = box.bottom + kDyeEdRing + MulDiv(4, s, 96) - g_dyeEdVY;
    const int yAbove = box.top - kDyeEdRing - MulDiv(4, s, 96) - h - g_dyeEdVY;
    if (above) {
        if (yAbove >= 0) y = yAbove;
    } else if (y + h > g_dyeEdVH) {
        y = yAbove;
    }
    x = std::max(0, std::min(x, g_dyeEdVW - w));
    y = std::max(0, std::min(y, g_dyeEdVH - h));
    Gdiplus::SolidBrush bg(Gdiplus::Color(235, 22, 24, 34));
    Gdiplus::Pen bp(ring, 1.0f);
    gfx.FillRectangle(&bg, x, y, w, h);
    gfx.DrawRectangle(&bp, x, y, w - 1, h - 1);
    Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
    gfx.DrawString(text.c_str(), -1, &f, Gdiplus::PointF((Gdiplus::REAL)(x + padX), (Gdiplus::REAL)(y + padY)), tf, &white);
}

static void DyeEdDrawRing(Gdiplus::Graphics& gfx, const RECT& r, Gdiplus::Color c) {   // 框線畫在範圍外側
    int x = r.left - g_dyeEdVX, y = r.top - g_dyeEdVY, w = r.right - r.left, h = r.bottom - r.top, t = kDyeEdRing;
    Gdiplus::SolidBrush b(c);
    gfx.FillRectangle(&b, x - t, y - t, w + 2 * t, t);
    gfx.FillRectangle(&b, x - t, y + h, w + 2 * t, t);
    gfx.FillRectangle(&b, x - t, y, t, h);
    gfx.FillRectangle(&b, x + w, y, t, h);
}

static void DyeEdRender() {
    if (!g_dyeEdWnd || !g_dyeEdBits) return;
    const int vw = g_dyeEdVW, vh = g_dyeEdVH;
    const int s = OverlayDpi();
    unsigned* p = (unsigned*)g_dyeEdBits;
    std::fill(p, p + (size_t)vw * (size_t)vh, (120u << 24) | (5u << 16) | (7u << 8) | 11u);   // 深色背景 (10, 14, 24)，Alpha 120 (預乘後的值)
    {
        Gdiplus::Bitmap target(vw, vh, vw * 4, PixelFormat32bppPARGB, (BYTE*)g_dyeEdBits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        // 螢幕座標的三個框範圍
        RECT rg = { g_dyeEdGX, g_dyeEdGY, g_dyeEdGX + kDyeWheel, g_dyeEdGY + kDyeWheel }, rb[2];
        for (int k = 0; k < 2; ++k) {
            rb[k].left = g_dyeEdGX + g_dyeEdBox[k].l;
            rb[k].top = g_dyeEdGY + g_dyeEdBox[k].t;
            rb[k].right = g_dyeEdGX + g_dyeEdBox[k].r;
            rb[k].bottom = g_dyeEdGY + g_dyeEdBox[k].b;
        }
        // 框內挖洞：Alpha 1 (看起來全透明，但仍然可以點選，點擊不會穿到遊戲)
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        Gdiplus::SolidBrush hole(Gdiplus::Color(1, 0, 0, 0));
        const RECT* rs[3] = { &rg, &rb[0], &rb[1] };
        for (int i = 0; i < 3; ++i) gfx.FillRectangle(&hole, (int)rs[i]->left - g_dyeEdVX, (int)rs[i]->top - g_dyeEdVY, (int)(rs[i]->right - rs[i]->left), (int)(rs[i]->bottom - rs[i]->top));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        const Gdiplus::Color green(255, 60, 200, 90), blue(255, 70, 130, 255), yellow(255, 255, 230, 90), lineBlue(255, 130, 190, 255);
        const int sel = g_dyeEdSel;
        // 藍框內的線 (選取整框時全部變黃；選取某一條線時只有那條變黃)
        for (int k = 0; k < 2; ++k) {
            bool boxSel = (sel == 2 + k);
            Gdiplus::Pen normal(lineBlue, 1.0f), hi(yellow, 1.0f);
            int bl = rb[k].left - g_dyeEdVX, bt = rb[k].top - g_dyeEdVY, br = rb[k].right - g_dyeEdVX - 1, bb = rb[k].bottom - g_dyeEdVY - 1;
            auto vline = [&](int rx, bool on) { int x = g_dyeEdGX + rx - g_dyeEdVX; gfx.DrawLine(on ? &hi : &normal, x, bt, x, bb); };
            auto hline = [&](int ry, bool on) { int y = g_dyeEdGY + ry - g_dyeEdVY; gfx.DrawLine(on ? &hi : &normal, bl, y, br, y); };
            if (k == 0) {
                vline(g_dyeEdV[0], boxSel || sel == 10);
                vline(g_dyeEdV[1], boxSel || sel == 11);
                for (int i = 0; i < 3; ++i) hline(g_dyeEdV[2] + i * g_dyeEdV[3], boxSel || sel == 12 + i);
            } else {
                vline(g_dyeEdV[4], boxSel || sel == 15);
                hline(g_dyeEdV[5], boxSel || sel == 16);
            }
        }
        // 框線
        DyeEdDrawRing(gfx, rg, sel == 1 ? yellow : green);
        DyeEdDrawRing(gfx, rb[0], sel == 2 ? yellow : blue);
        DyeEdDrawRing(gfx, rb[1], sel == 3 ? yellow : blue);
        // 部位 A ~ F：放在交會點左上角，文字有深色底與外框
        {
            Gdiplus::Font lf(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(12, s, 96), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush lbg(Gdiplus::Color(225, 20, 24, 34)), lw(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::Pen lp(Gdiplus::Color(255, 110, 170, 255), 1.0f);
            Gdiplus::StringFormat sfc;
            sfc.SetAlignment(Gdiplus::StringAlignmentCenter);
            sfc.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            int sz = MulDiv(18, s, 96);
            for (int i = 0; i < 6; ++i) {
                int col = i / 3, row = i % 3;
                int px = g_dyeEdGX + g_dyeEdV[col] - g_dyeEdVX, py = g_dyeEdGY + g_dyeEdV[2] + row * g_dyeEdV[3] - g_dyeEdVY;
                int x = px - 1 - sz, y = py - 1 - sz;
                gfx.FillRectangle(&lbg, x, y, sz, sz);
                gfx.DrawRectangle(&lp, x, y, sz - 1, sz - 1);
                wchar_t ch[2] = { (wchar_t)(L'A' + i), 0 };
                gfx.DrawString(ch, -1, &lf, Gdiplus::RectF((Gdiplus::REAL)x, (Gdiplus::REAL)y, (Gdiplus::REAL)sz, (Gdiplus::REAL)sz), &sfc, &lw);
            }
        }
        // 框的標籤
        {
            wchar_t t[160];
            wsprintfW(t, T(S_DYEED_LBLPAL), g_dyeEdGX, g_dyeEdGY);
            DyeEdDrawLabel(gfx, t, rg, sel == 1 ? yellow : green, s, true);
            wsprintfW(t, T(S_DYEED_LBLPART), g_dyeEdV[0], g_dyeEdV[1], g_dyeEdV[2], g_dyeEdV[3]);
            DyeEdDrawLabel(gfx, t, rb[0], sel == 2 ? yellow : blue, s);
            wsprintfW(t, T(S_DYEED_LBLSEL), g_dyeEdV[4], g_dyeEdV[5]);
            DyeEdDrawLabel(gfx, t, rb[1], sel == 3 ? yellow : blue, s);
        }
        // 橫幅
        {
            const int px = g_dyeEdPanel.left - g_dyeEdVX, py = g_dyeEdPanel.top - g_dyeEdVY;
            const int pw = g_dyeEdPanel.right - g_dyeEdPanel.left, ph = g_dyeEdPanel.bottom - g_dyeEdPanel.top;
            Gdiplus::SolidBrush back(Gdiplus::Color(255, 32, 34, 46));
            Gdiplus::Pen border(Gdiplus::Color(255, 110, 116, 150), 1.0f);
            gfx.FillRectangle(&back, px, py, pw, ph);
            gfx.DrawRectangle(&border, px, py, pw - 1, ph - 1);
            int pad = MulDiv(14, s, 96), btnW = MulDiv(104, s, 96);
            Gdiplus::Font ftitle(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(10, s, 72), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::Font fbody(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(9, s, 72), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255)), grey(Gdiplus::Color(255, 190, 195, 215)), warn(Gdiplus::Color(255, 255, 120, 110));
            float textW = (float)std::max(40, pw - btnW - pad * 3);
            {
                Gdiplus::StringFormat sf;
                sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                gfx.DrawString(T(S_DYEED_TITLE), -1, &ftitle, Gdiplus::RectF((float)(px + pad), (float)(py + MulDiv(10, s, 96)), textW, (float)MulDiv(22, s, 96)), &sf, &white);
            }
            {
                Gdiplus::StringFormat sf;
                sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                std::wstring hint = T(S_DYEED_HINT);
                size_t from = 0;
                int line = 0;
                while (from <= hint.size()) {   // 一行一行畫 (每行不換行，太長時以刪節號收尾)
                    size_t nl = hint.find(L'\n', from);
                    std::wstring ln = hint.substr(from, nl == std::wstring::npos ? std::wstring::npos : nl - from);
                    gfx.DrawString(ln.c_str(), -1, &fbody, Gdiplus::RectF((float)(px + pad), (float)(py + MulDiv(34 + line * 17, s, 96)), textW, (float)MulDiv(18, s, 96)), &sf, &grey);
                    ++line;
                    if (nl == std::wstring::npos) break;
                    from = nl + 1;
                }
                if (!g_dyeEdMsg.empty()) gfx.DrawString(g_dyeEdMsg.c_str(), -1, &fbody, Gdiplus::RectF((float)(px + pad), (float)(py + MulDiv(34 + line * 17 + 2, s, 96)), textW, (float)MulDiv(18, s, 96)), &sf, &warn);
            }
            for (int i = 1; i <= 3; ++i) {   // 按鈕：一般 / 滑鼠移上 / 按下
                RECT r = DyeEdBtnRect(i);
                bool hot = (g_dyeEdBarHot == i), down = (g_dyeEdBarDown == i && hot);
                Gdiplus::SolidBrush bb(down ? Gdiplus::Color(255, 55, 58, 80) : hot ? Gdiplus::Color(255, 96, 102, 138) : Gdiplus::Color(255, 70, 74, 96));
                Gdiplus::Pen bp(Gdiplus::Color(255, 140, 146, 176), 1.0f);
                int bx = r.left - g_dyeEdVX, by = r.top - g_dyeEdVY, bw = r.right - r.left, bh = r.bottom - r.top;
                gfx.FillRectangle(&bb, bx, by, bw, bh);
                gfx.DrawRectangle(&bp, bx, by, bw - 1, bh - 1);
                Gdiplus::StringFormat sfc;
                sfc.SetAlignment(Gdiplus::StringAlignmentCenter);
                sfc.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                gfx.DrawString(i == 1 ? T(S_MIR_EDIT_SAVE) : i == 2 ? T(S_DLG_CANCEL) : T(S_DYEED_FIND), -1, &fbody, Gdiplus::RectF((float)bx, (float)by, (float)bw, (float)bh), &sfc, &white);
            }
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    HDC sdc = GetDC(NULL);
    POINT pos = { g_dyeEdVX, g_dyeEdVY };
    SIZE size = { vw, vh };
    POINT src = { 0, 0 };
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(g_dyeEdWnd, sdc, &pos, &size, g_dyeEdDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
}

static void DyeEdDestroy() {
    HWND w = g_dyeEdWnd;
    g_dyeEdWnd = NULL;
    if (w) {
        KillTimer(w, TIMER_DYEEDIT_REDRAW);
        DestroyWindow(w);
    }
    if (g_dyeEdDc) {
        if (g_dyeEdDib) SelectObject(g_dyeEdDc, g_dyeEdOldBmp);
        DeleteDC(g_dyeEdDc);
    }
    if (g_dyeEdDib) DeleteObject(g_dyeEdDib);
    g_dyeEdDc = NULL;
    g_dyeEdDib = NULL;
    g_dyeEdBits = NULL;
}

// 結束編輯 (save = true：記錄座標)，並通知設定視窗
static void DyeEditFinish(bool save) {
    if (!g_dyeEditing) return;
    if (save) {
        for (int i = 0; i < 6; ++i) g_dyeEdResult[i] = g_dyeEdV[i];
    }
    if (GetCapture() == g_dyeEdWnd) ReleaseCapture();
    DyeEdDestroy();
    g_dyeEditing = false;
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_DYEEDIT, save ? 1 : 0, 0);
}

// 取消 / Esc：有變動 (只計藍框座標，綠框移動不算) 時先確認是否放棄
static void DyeEdRequestCancel() {
    if (DyeEdChanged()) {
        if (MessageBoxW(g_dyeEdWnd, T(S_DYEED_CONFIRM), T(S_DYEED_TITLE), MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) != IDYES) return;
    }
    DyeEditFinish(false);
}

static void DyeEdFindPalette() {
    // 編輯視窗不會被擷取 (已排除在擷取之外)，但它蓋在遊戲上時遊戲收不到滑鼠移動，
    // 找不到時要移動游標才能讓遊戲的取樣標記消失：所以偵測的這一小段時間先隱藏，之後再顯示回來
    ShowWindow(g_dyeEdWnd, SW_HIDE);
    Sleep(80);
    RECT r;
    int err = 0;
    bool ok = DyeLocateWheel(&r, &err, true);
    ShowWindow(g_dyeEdWnd, SW_SHOWNA);
    SetWindowPos(g_dyeEdWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(g_dyeEdWnd);
    SetFocus(g_dyeEdWnd);
    if (ok) {
        g_dyeEdMsg.clear();
        DyeEdGreenTo(r.left, r.top);   // 藍框跟著移動
    } else {
        g_dyeEdMsg = T(err);   // 失敗：綠框維持原位
    }
    g_dyeEdDirty = true;
}

// 方向鍵微調選取的物件 (Shift = 10 像素)；線只回應它能動的方向
static void DyeEdNudge(int dx, int dy, bool shift) {
    int sel = g_dyeEdSel;
    if (sel == 1) {
        DyeEdGreenTo(g_dyeEdGX + dx, g_dyeEdGY + dy);
    } else if (sel == 2 || sel == 3) {
        DyeEdBlueToward(sel - 2, dx, dy);
    } else if (sel >= 10) {
        int step = shift ? 10 : 1;
        if (sel == 10 || sel == 11 || sel == 15) {   // 直線：只有左右
            if (!dx) return;
            int p = sel == 10 ? 0 : sel == 11 ? 1 : 4;
            DyeEdParamToward(p, g_dyeEdV[p] + (dx > 0 ? step : -step));
        } else {   // 橫線：只有上下
            if (!dy) return;
            int sg = dy > 0 ? 1 : -1;
            if (sel == 12) DyeEdParamToward(2, g_dyeEdV[2] + sg * step);                  // 第 1 條：Y0 (2、3 條一起平移)
            else if (sel == 13 || sel == 14) DyeEdParamToward(3, g_dyeEdV[3] + sg * step);   // 第 2 / 3 條：列距 DY (第 3 條 2px = DY 1)
            else DyeEdParamToward(5, g_dyeEdV[5] + sg * step);                            // SelY
        }
    }
}

static void DyeEdKey(WPARAM wp) {
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    int step = shift ? 10 : 1;
    if (wp == VK_ESCAPE) PostMessageW(g_dyeEdWnd, WM_DYEED_END, 0, 0);
    else if (wp == VK_LEFT) DyeEdNudge(-step, 0, shift);
    else if (wp == VK_RIGHT) DyeEdNudge(step, 0, shift);
    else if (wp == VK_UP) DyeEdNudge(0, -step, shift);
    else if (wp == VK_DOWN) DyeEdNudge(0, step, shift);
}

static void DyeEdDragMove(int sx, int sy) {
    int dx = sx - g_dyeEdAnchor.x, dy = sy - g_dyeEdAnchor.y;
    if (g_dyeEdDrag == 3) {   // 拖曳橫幅
        int w = g_dyeEdPanel.right - g_dyeEdPanel.left, h = g_dyeEdPanel.bottom - g_dyeEdPanel.top;
        int x = std::max(g_dyeEdVX, std::min((int)g_dyeEdPanelOrig.x + dx, g_dyeEdVX + g_dyeEdVW - w));
        int y = std::max(g_dyeEdVY, std::min((int)g_dyeEdPanelOrig.y + dy, g_dyeEdVY + g_dyeEdVH - h));
        g_dyeEdPanel.left = x;
        g_dyeEdPanel.top = y;
        g_dyeEdPanel.right = x + w;
        g_dyeEdPanel.bottom = y + h;
        g_dyeEdDirty = true;
    } else if (g_dyeEdDrag == 1) {
        if (g_dyeEdSel == 1) {
            DyeEdGreenTo(g_dyeEdOrigG[0] + dx, g_dyeEdOrigG[1] + dy);
        } else if (g_dyeEdSel == 2 || g_dyeEdSel == 3) {
            int k = g_dyeEdSel - 2, xi = k == 0 ? 0 : 4, yi = k == 0 ? 2 : 5;
            DyeEdBlueToward(k, g_dyeEdOrigV[xi] + dx - g_dyeEdV[xi], g_dyeEdOrigV[yi] + dy - g_dyeEdV[yi]);
        }
    } else if (g_dyeEdDrag == 2) {
        int sel = g_dyeEdSel;
        if (sel == 10) DyeEdParamToward(0, g_dyeEdOrigV[0] + dx);
        else if (sel == 11) DyeEdParamToward(1, g_dyeEdOrigV[1] + dx);
        else if (sel == 15) DyeEdParamToward(4, g_dyeEdOrigV[4] + dx);
        else if (sel == 16) DyeEdParamToward(5, g_dyeEdOrigV[5] + dy);
        else if (sel == 12) DyeEdParamToward(2, g_dyeEdOrigV[2] + dy);   // 第 1 條：Y0，第 2、3 條一起平移
        else if (sel == 13) {   // 第 2 條：DY = 拖曳位置 - Y0，第 3 條跟著動 (位移 2 倍)
            DyeEdParamToward(3, g_dyeEdOrigV[2] + g_dyeEdOrigV[3] + dy - g_dyeEdV[2]);
        } else if (sel == 14) {   // 第 3 條：DY = 四捨五入((拖曳位置 - Y0) / 2)，線以 2px 為一格
            int n = g_dyeEdOrigV[2] + 2 * g_dyeEdOrigV[3] + dy - g_dyeEdV[2];
            DyeEdParamToward(3, n >= 0 ? (n + 1) / 2 : -((-n + 1) / 2));
        }
    }
}

static LRESULT CALLBACK DyeEdProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ACTIVATE:   // 取得焦點時保持最上層 (遊戲也是最上層視窗時才不會被蓋住)
        if (LOWORD(wp) != WA_INACTIVE) SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;
    case WM_TIMER:   // 重畫合併：最多每 16 毫秒畫一次
        if (wp == TIMER_DYEEDIT_REDRAW && g_dyeEdDirty) {
            g_dyeEdDirty = false;
            DyeEdRender();
        }
        return 0;
    case WM_KEYDOWN:
        DyeEdKey(wp);
        return 0;
    case WM_SETCURSOR: {
        if (LOWORD(lp) != HTCLIENT) break;
        POINT p;
        GetCursorPos(&p);
        LPCWSTR cur = MAKEINTRESOURCEW(32512);   // 箭頭
        if (g_dyeEdDrag == 3 || (!g_dyeEdDrag && PtInRect(&g_dyeEdPanel, p))) cur = DyeEdBtnHit(p.x, p.y) ? MAKEINTRESOURCEW(32649) : MAKEINTRESOURCEW(32646);
        else {
            int hit = g_dyeEdDrag == 2 || g_dyeEdDrag == 1 ? g_dyeEdSel : DyeEdHit(p.x, p.y);
            if (hit == 10 || hit == 11 || hit == 15) cur = MAKEINTRESOURCEW(32644);   // 直線：左右
            else if (hit >= 12) cur = MAKEINTRESOURCEW(32645);                       // 橫線：上下
            else if (hit >= 1) cur = MAKEINTRESOURCEW(32646);                        // 框：移動
        }
        SetCursor(LoadCursorW(NULL, cur));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        int sx = g_dyeEdVX + (int)(short)LOWORD(lp), sy = g_dyeEdVY + (int)(short)HIWORD(lp);
        POINT pt = { sx, sy };
        int b = DyeEdBtnHit(sx, sy);
        if (b) {
            g_dyeEdBarDown = b;
            g_dyeEdBarHot = b;
            SetCapture(h);
            g_dyeEdDirty = true;
            return 0;
        }
        g_dyeEdAnchor = pt;
        if (PtInRect(&g_dyeEdPanel, pt)) {   // 橫幅的其他地方：拖曳移動橫幅
            g_dyeEdDrag = 3;
            g_dyeEdPanelOrig.x = g_dyeEdPanel.left;
            g_dyeEdPanelOrig.y = g_dyeEdPanel.top;
            SetCapture(h);
            return 0;
        }
        int hit = DyeEdHit(sx, sy);
        if (g_dyeEdSel != hit) {
            g_dyeEdSel = hit;   // 點到空白處：取消選取
            g_dyeEdDirty = true;
        }
        if (hit) {
            g_dyeEdDrag = hit >= 10 ? 2 : 1;
            g_dyeEdOrigG[0] = g_dyeEdGX;
            g_dyeEdOrigG[1] = g_dyeEdGY;
            for (int i = 0; i < 6; ++i) g_dyeEdOrigV[i] = g_dyeEdV[i];
            SetCapture(h);
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        int sx = g_dyeEdVX + (int)(short)LOWORD(lp), sy = g_dyeEdVY + (int)(short)HIWORD(lp);
        if (g_dyeEdDrag) {
            DyeEdDragMove(sx, sy);
        } else {
            int hot = g_dyeEdBarDown ? g_dyeEdBarHot : DyeEdBtnHit(sx, sy);
            if (g_dyeEdBarDown) hot = DyeEdBtnHit(sx, sy) == g_dyeEdBarDown ? g_dyeEdBarDown : 0;
            if (hot != g_dyeEdBarHot) {
                g_dyeEdBarHot = hot;
                g_dyeEdDirty = true;
            }
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        int sx = g_dyeEdVX + (int)(short)LOWORD(lp), sy = g_dyeEdVY + (int)(short)HIWORD(lp);
        if (g_dyeEdBarDown) {
            int b = g_dyeEdBarDown, over = DyeEdBtnHit(sx, sy);
            g_dyeEdBarDown = 0;
            g_dyeEdBarHot = over;
            g_dyeEdDirty = true;
            if (GetCapture() == h) ReleaseCapture();
            if (over == b) {
                if (b == 3) DyeEdFindPalette();
                else PostMessageW(h, WM_DYEED_END, b == 1 ? 1 : 0, 0);
            }
            return 0;
        }
        if (g_dyeEdDrag) {
            g_dyeEdDrag = 0;
            if (GetCapture() == h) ReleaseCapture();
        }
        return 0;
    }
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        return 0;
    case WM_DYEED_END:
        if (wp != 0) DyeEditFinish(true);
        else DyeEdRequestCancel();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// 開始編輯 (回傳 false = 無法進入)。v = 設定頁目前的 6 個座標：X0, X1, Y0, DY, SelX, SelY
static bool DyeEditBegin(const int v[6]) {
    if (g_dyeEditing) return false;
    if (!ImgEnsureGdip()) return false;
    if (!g_dyeEdClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DyeEdProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"MabinogiClientManagerDyeEdit";
        RegisterClassExW(&wc);
        g_dyeEdClassReg = true;
    }
    for (int i = 0; i < 6; ++i) g_dyeEdV[i] = g_dyeEdV0[i] = v[i];
    g_dyeEdVX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    g_dyeEdVY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    g_dyeEdVW = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    g_dyeEdVH = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (g_dyeEdVW < 1 || g_dyeEdVH < 1) return false;
    g_dyeEdSel = 0;
    g_dyeEdDrag = 0;
    g_dyeEdBarHot = 0;
    g_dyeEdBarDown = 0;
    g_dyeEdMsg.clear();
    // 綠框的起始位置：偵測色盤；找不到時放在遊戲畫面上常見的位置 (客戶區 161, 365)，連遊戲都沒有就放螢幕中央
    RECT wr;
    int err = 0;
    int gx, gy;
    if (DyeLocateWheel(&wr, &err, true)) {
        gx = wr.left;
        gy = wr.top;
    } else {
        g_dyeEdMsg = T(err);
        POINT org;
        int cw = 0, ch = 0;
        HWND gh = MirGameWindow();
        if (gh && !IsIconic(gh) && MirClient(gh, &org, &cw, &ch)) {
            gx = org.x + 161;
            gy = org.y + 365;
        } else {
            gx = g_dyeEdVX + (g_dyeEdVW - kDyeWheel) / 2;
            gy = g_dyeEdVY + (g_dyeEdVH - kDyeWheel) / 2;
        }
    }
    g_dyeEdGX = std::max(g_dyeEdVX, std::min(gx, g_dyeEdVX + g_dyeEdVW - kDyeWheel));
    g_dyeEdGY = std::max(g_dyeEdVY, std::min(gy, g_dyeEdVY + g_dyeEdVH - kDyeWheel));
    DyeEdMakeBoxes();
    // 橫幅：色盤所在螢幕的上方中央
    int s = OverlayDpi();
    int bw = MulDiv(720, s, 96), bh = MulDiv(136, s, 96);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    POINT gp = { g_dyeEdGX, g_dyeEdGY };
    RECT mr = { g_dyeEdVX, g_dyeEdVY, g_dyeEdVX + g_dyeEdVW, g_dyeEdVY + g_dyeEdVH };
    if (GetMonitorInfoW(MonitorFromPoint(gp, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcWork;
    bw = std::min(bw, (int)(mr.right - mr.left) - 20);
    g_dyeEdPanel.left = mr.left + ((mr.right - mr.left) - bw) / 2;
    g_dyeEdPanel.top = mr.top + MulDiv(12, s, 96);
    g_dyeEdPanel.right = g_dyeEdPanel.left + bw;
    g_dyeEdPanel.bottom = g_dyeEdPanel.top + bh;
    // 視窗 + 繪圖用的 32 位元影像
    HDC sdc = GetDC(NULL);
    g_dyeEdDc = CreateCompatibleDC(sdc);
    g_dyeEdDib = g_dyeEdDc ? CreateDib32(g_dyeEdDc, g_dyeEdVW, g_dyeEdVH, &g_dyeEdBits) : NULL;
    ReleaseDC(NULL, sdc);
    if (!g_dyeEdDib || !g_dyeEdBits) {
        DyeEdDestroy();
        return false;
    }
    g_dyeEdOldBmp = SelectObject(g_dyeEdDc, g_dyeEdDib);
    g_dyeEdWnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"MabinogiClientManagerDyeEdit", L"", WS_POPUP,
                                 g_dyeEdVX, g_dyeEdVY, g_dyeEdVW, g_dyeEdVH, NULL, NULL, g_hInst, NULL);
    if (!g_dyeEdWnd) {
        DyeEdDestroy();
        return false;
    }
    MagSetAffinity(g_dyeEdWnd);   // 不會被錄影 / 擷取到
    g_dyeEditing = true;
    DyeEdRender();
    SetWindowPos(g_dyeEdWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetTimer(g_dyeEdWnd, TIMER_DYEEDIT_REDRAW, 16, NULL);
    SetForegroundWindow(g_dyeEdWnd);   // 成為前景視窗：遊戲只有在前景時才處理滑鼠，所以編輯期間點擊不會穿到遊戲
    SetFocus(g_dyeEdWnd);
    return true;
}

static void DyeEditShutdown() {
    if (g_dyeEditing) DyeEditFinish(false);
}

struct DyeBox {
    int bx, by;
    unsigned cell[3][3];
    double score;   // 1.0 = 完整符合；< 1.0 = 被別的標記蓋住一部分 (寬鬆偵測)
};

// (x, y) 是否為一個 24x24 的取樣預覽框左上角
static bool DyeBoxAt(const DyeImg& im, int x, int y, DyeBox* out) {
    const unsigned WH = 0xFFFFFFu;
    if (im.at(x, y) != WH || im.at(x + 23, y) != WH || im.at(x, y + 23) != WH || im.at(x + 23, y + 23) != WH) return false;
    if (im.at(x + 1, y + 1) != 0 || im.at(x + 22, y + 22) != 0) return false;
    for (int i = 0; i < 24; ++i) {
        if (im.at(x + i, y) != WH || im.at(x + i, y + 23) != WH || im.at(x, y + i) != WH || im.at(x + 23, y + i) != WH) return false;
    }
    for (int i = 1; i <= 22; ++i) {
        if (im.at(x + i, y + 1) != 0 || im.at(x + i, y + 22) != 0 || im.at(x + 1, y + i) != 0 || im.at(x + 22, y + i) != 0) return false;
    }
    for (int i = 8; i <= 15; ++i) {   // 中心格外圍有一圈白框 (其他格之間沒有分隔線)
        if (im.at(x + i, y + 8) != WH || im.at(x + i, y + 15) != WH || im.at(x + 8, y + i) != WH || im.at(x + 15, y + i) != WH) return false;
    }
    out->bx = x;
    out->by = y;
    out->score = 1.0;
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) out->cell[j][i] = im.at(x + 2 + 7 * i + 3, y + 2 + 7 * j + 3);
    return true;
}

static void DyeFindBoxes(const DyeImg& im, std::vector<DyeBox>& out) {
    out.clear();
    for (int y = 0; y + kDyeBox <= im.h; ++y) {
        for (int x = 0; x + kDyeBox <= im.w; ++x) {
            if (im.at(x, y) != 0xFFFFFFu) continue;
            DyeBox b;
            if (DyeBoxAt(im, x, y, &b)) out.push_back(b);
        }
    }
}

// 預覽框的外白框 + 內黑框 (176 個像素) 符合的比例。取樣點靠得很近時，預覽框 / 游標圖示會互相蓋住一部分，
// 完整的特徵比對會失敗，用這個比例就能找到只被蓋住一部分的預覽框。
static double DyeBoxScore(const DyeImg& im, int x, int y) {
    if (x < 0 || y < 0 || x + kDyeBox > im.w || y + kDyeBox > im.h) return 0.0;
    const unsigned WH = 0xFFFFFFu;
    int ok = 0;
    for (int i = 0; i < 24; ++i) {
        ok += im.at(x + i, y) == WH;
        ok += im.at(x + i, y + 23) == WH;
    }
    for (int i = 1; i <= 22; ++i) {
        ok += im.at(x, y + i) == WH;
        ok += im.at(x + 23, y + i) == WH;
        ok += im.at(x + i, y + 1) == 0u;
        ok += im.at(x + i, y + 22) == 0u;
    }
    for (int i = 2; i <= 21; ++i) {
        ok += im.at(x + 1, y + i) == 0u;
        ok += im.at(x + 22, y + i) == 0u;
    }
    return ok / 176.0;
}

// 完整比對找到的數量不夠時，補上寬鬆比對找到的預覽框 (比例由高到低，且不和已找到的重疊)
static void DyeFindBoxesRelaxed(const DyeImg& im, std::vector<DyeBox>& boxes, int want) {
    struct Cand { double s; int x, y; };
    std::vector<Cand> cs;
    for (int y = 0; y + kDyeBox <= im.h; ++y)
        for (int x = 0; x + kDyeBox <= im.w; ++x) {
            double s = DyeBoxScore(im, x, y);
            if (s >= 0.55) {
                Cand c = { s, x, y };
                cs.push_back(c);
            }
        }
    std::sort(cs.begin(), cs.end(), [](const Cand& a, const Cand& b) { return a.s > b.s; });
    for (size_t i = 0; i < cs.size() && (int)boxes.size() < want; ++i) {
        bool dup = false;
        for (size_t j = 0; j < boxes.size(); ++j)
            if (abs(boxes[j].bx - cs[i].x) <= 10 && abs(boxes[j].by - cs[i].y) <= 10) {
                dup = true;
                break;
            }
        if (dup) continue;
        DyeBox b;
        b.bx = cs[i].x;
        b.by = cs[i].y;
        b.score = cs[i].s;
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) b.cell[j][k] = im.at(b.bx + 2 + 7 * k + 3, b.by + 2 + 7 * j + 3);
        boxes.push_back(b);
    }
}

// 乾淨色盤上，以 (sx, sy) 為中心的 3x3 鄰域與預覽框的 9 格相符的數量
static int DyePatchScore(const DyeImg& base, int sx, int sy, const DyeBox& b) {
    if (sx < 1 || sy < 1 || sx + 1 >= base.w || sy + 1 >= base.h) return -1;
    int n = 0;
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i)
            if (base.at(sx - 1 + i, sy - 1 + j) == b.cell[j][i]) ++n;
    return n;
}

// 五個取樣點排成遊戲下方 1~5 的順序：1 = 最靠中間的點，2~5 = 相對於 1 的左上、右上、左下、右下。
// 無法這樣分類時保持偵測到的順序。
static void DyeOrderOffs(std::vector<DyeOff>& offs) {
    if (offs.size() != 5) return;
    double cx = 0, cy = 0;
    for (int i = 0; i < 5; ++i) {
        cx += offs[i].dx;
        cy += offs[i].dy;
    }
    cx /= 5;
    cy /= 5;
    int c = 0;
    double best = 1e18;
    for (int i = 0; i < 5; ++i) {
        double d = (offs[i].dx - cx) * (offs[i].dx - cx) + (offs[i].dy - cy) * (offs[i].dy - cy);
        if (d < best) {
            best = d;
            c = i;
        }
    }
    int quad[4] = { -1, -1, -1, -1 };   // 左上、右上、左下、右下
    for (int i = 0; i < 5; ++i) {
        if (i == c) continue;
        int q = (offs[i].dy >= offs[c].dy ? 2 : 0) + (offs[i].dx >= offs[c].dx ? 1 : 0);
        if (quad[q] >= 0) return;   // 同一個象限有兩點，放棄排序
        quad[q] = i;
    }
    std::vector<DyeOff> r;
    r.push_back(offs[c]);
    for (int q = 0; q < 4; ++q) r.push_back(offs[quad[q]]);
    offs = r;
}

// ---- 色差 ----
struct DyeLab { double L, a, b; };

static double DyeSrgbLin(int v) {
    double c = v / 255.0;
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

// sRGB (D65) -> CIE Lab
static DyeLab DyeToLab(int rgb) {
    double r = DyeSrgbLin((rgb >> 16) & 255), g = DyeSrgbLin((rgb >> 8) & 255), b = DyeSrgbLin(rgb & 255);
    double X = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
    double Y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    double Z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883;
    double fx = X > 0.008856 ? cbrt(X) : (7.787 * X + 16.0 / 116.0);
    double fy = Y > 0.008856 ? cbrt(Y) : (7.787 * Y + 16.0 / 116.0);
    double fz = Z > 0.008856 ? cbrt(Z) : (7.787 * Z + 16.0 / 116.0);
    DyeLab l;
    l.L = 116.0 * fy - 16.0;
    l.a = 500.0 * (fx - fy);
    l.b = 200.0 * (fy - fz);
    return l;
}

// CIEDE2000 (kL = kC = kH = 1)
static double DyeDeltaE2000(const DyeLab& p, const DyeLab& q) {
    const double kPi = 3.14159265358979323846;
    const double k25_7 = 6103515625.0;   // 25^7
    double C1 = sqrt(p.a * p.a + p.b * p.b), C2 = sqrt(q.a * q.a + q.b * q.b);
    double Cb = (C1 + C2) / 2.0, Cb7 = pow(Cb, 7.0);
    double G = 0.5 * (1.0 - sqrt(Cb7 / (Cb7 + k25_7)));
    double a1 = (1.0 + G) * p.a, a2 = (1.0 + G) * q.a;
    double C1p = sqrt(a1 * a1 + p.b * p.b), C2p = sqrt(a2 * a2 + q.b * q.b);
    double h1 = atan2(p.b, a1), h2 = atan2(q.b, a2);
    if (h1 < 0) h1 += 2.0 * kPi;
    if (h2 < 0) h2 += 2.0 * kPi;
    double dL = q.L - p.L, dC = C2p - C1p, dh;
    if (C1p * C2p == 0.0) dh = 0.0;
    else {
        dh = h2 - h1;
        if (dh > kPi) dh -= 2.0 * kPi;
        else if (dh < -kPi) dh += 2.0 * kPi;
    }
    double dH = 2.0 * sqrt(C1p * C2p) * sin(dh / 2.0);
    double Lb = (p.L + q.L) / 2.0, Cbp = (C1p + C2p) / 2.0, hb;
    if (C1p * C2p == 0.0) hb = h1 + h2;
    else if (fabs(h1 - h2) <= kPi) hb = (h1 + h2) / 2.0;
    else hb = (h1 + h2 < 2.0 * kPi) ? (h1 + h2 + 2.0 * kPi) / 2.0 : (h1 + h2 - 2.0 * kPi) / 2.0;
    double T = 1.0 - 0.17 * cos(hb - kPi / 6.0) + 0.24 * cos(2.0 * hb) + 0.32 * cos(3.0 * hb + kPi / 30.0) - 0.20 * cos(4.0 * hb - 63.0 * kPi / 180.0);
    double dTheta = (30.0 * kPi / 180.0) * exp(-pow((hb * 180.0 / kPi - 275.0) / 25.0, 2.0));
    double Cbp7 = pow(Cbp, 7.0);
    double Rc = 2.0 * sqrt(Cbp7 / (Cbp7 + k25_7));
    double Sl = 1.0 + 0.015 * (Lb - 50.0) * (Lb - 50.0) / sqrt(20.0 + (Lb - 50.0) * (Lb - 50.0));
    double Sc = 1.0 + 0.045 * Cbp, Sh = 1.0 + 0.015 * Cbp * T;
    double Rt = -sin(2.0 * dTheta) * Rc;
    double x = dL / Sl, y = dC / Sc, z = dH / Sh;
    return sqrt(x * x + y * y + z * z + Rt * y * z);
}

// 兩個顏色的差距：algo 0 = RGB 歐氏距離，1 = redmean，2 = Lab ΔE (CIEDE2000)。labB 是 b 的 Lab (algo 2 時使用)
static double DyeColorDist(int algo, int a, int b, const DyeLab& labB) {
    if (algo == 2) return DyeDeltaE2000(DyeToLab(a), labB);
    int r1 = (a >> 16) & 255, g1 = (a >> 8) & 255, b1 = a & 255;
    int r2 = (b >> 16) & 255, g2 = (b >> 8) & 255, b2 = b & 255;
    double dr = r1 - r2, dg = g1 - g2, db = b1 - b2;
    if (algo == 1) {
        double rm = (r1 + r2) / 2.0;
        return sqrt((2.0 + rm / 256.0) * dr * dr + 4.0 * dg * dg + (2.0 + (255.0 - rm) / 256.0) * db * db);
    }
    return sqrt(dr * dr + dg * dg + db * db);
}

// 近似模式目前使用的距離門檻：以歐式距離為準 (自訂接近色用輸入的距離，其他排序方式用固定距離)，再換算成所選公式的尺度。
// Redmean：門檻 = 距離 x √3 (整數版的平方門檻 3 x 距離² 剛好是整數)；Lab ΔE：門檻 = 距離 / 4.5
static double DyeNearThreshold(const DyeCfg& c) {
    double v = c.nearMode == 2 ? (double)c.nearDist : kDyeNearFixedRGB;
    if (c.nearAlgo == 1) return v * sqrt(3.0);
    if (c.nearAlgo == 2) return v / 4.5;
    return v;
}

