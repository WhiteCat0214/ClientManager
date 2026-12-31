// ClientManager 模組：計時工具的「時鐘」(數字 / 指針，現實時間 / 愛爾琳時間)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  * 沿用計時工具的置頂分層視窗；設定在 TmrCfg 的 clk* 欄位
//  * 愛爾琳時間：現實 36 分鐘 = 愛爾琳 1 天 (40 倍速)，以台灣時間 (UTC+8) 的 00:00 = 愛爾琳 00:00 對時，不受電腦時區影響
//  * 更新用的計時器是一次性的：每次算出下一次需要更新的時刻 (整秒 / 下一個愛爾琳分鐘)，沒有時鐘時不存在
//  * 指針時鐘分成「錶盤」(ClkDrawFace，內容沒變時沿用快取) 和「指針」(ClkDrawHands)，日後可改用圖片外觀
// ---------------------------------------------------------------------------
static const LONGLONG kClkSecT = 10000000LL;          // 1 秒 (FILETIME 單位)
static const LONGLONG kClkDayT = 864000000000LL;      // 1 天
static const LONGLONG kClkErinnMinT = 15000000LL;     // 愛爾琳 1 分鐘 = 現實 1.5 秒

// 高精度的系統時間 (UTC，FILETIME 數值)
static LONGLONG ClkUtcNow() {
    typedef VOID (WINAPI* Fn)(LPFILETIME);
    static Fn precise = (Fn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetSystemTimePreciseAsFileTime");
    FILETIME ft;
    if (precise) precise(&ft);
    else GetSystemTimeAsFileTime(&ft);
    return ((LONGLONG)ft.dwHighDateTime << 32) | (LONGLONG)ft.dwLowDateTime;
}

// UTC 時刻 -> 愛爾琳時間 (一天之內的時刻，FILETIME 單位)；adjustTenths = 校正的現實時間 (0.1 秒)
static LONGLONG ClkErinnOfDay(LONGLONG utc, int adjustTenths) {
    const LONGLONG tw = utc + 8LL * 3600 * kClkSecT + (LONGLONG)adjustTenths * (kClkSecT / 10);
    return ((tw % kClkDayT) * 40) % kClkDayT;
}

static LONGLONG ClkLocal(LONGLONG utc) {
    FILETIME a, b;
    a.dwLowDateTime = (DWORD)(utc & 0xFFFFFFFFLL);
    a.dwHighDateTime = (DWORD)(utc >> 32);
    if (!FileTimeToLocalFileTime(&a, &b)) return utc;
    return ((LONGLONG)b.dwHighDateTime << 32) | (LONGLONG)b.dwLowDateTime;
}

// 距離下一次需要更新畫面還有幾毫秒
static int ClkDelayMs(const TmrCfg& c, LONGLONG utc) {
    if (c.clkTime == 1) {   // 愛爾琳：只顯示到分鐘
        const LONGLONG tw = utc + 8LL * 3600 * kClkSecT + (LONGLONG)c.clkAdjust * (kClkSecT / 10);
        return (int)((kClkErinnMinT - tw % kClkErinnMinT) / 10000) + 5;
    }
    if (c.clkStyle == 0 ? c.clkDec > 0 : (c.clkSmooth && c.clkShowSec)) return 30;   // 有小數 / 平滑移動：約每秒 30 次
    return (int)((kClkSecT - utc % kClkSecT) / 10000) + 5;         // 其餘：對齊整秒
}

static void TmrClockArm() {
    if (!g_hWnd) return;
    const LONGLONG utc = ClkUtcNow();
    int best = 0;
    for (int i = 0; i < g_tmrCount; ++i) {
        if (!g_tmrRun[i].hwnd || g_tmr[i].mode != 3) continue;
        const int d = ClkDelayMs(g_tmr[i], utc);
        if (!best || d < best) best = d;
    }
    if (best) SetTimer(g_hWnd, TIMER_CLOCK, (UINT)std::max(10, best), NULL);
    else KillTimer(g_hWnd, TIMER_CLOCK);
}

static void TmrChimeCheck(int i);   // tmr_chime.inl

static void TmrClockTick() {
    for (int i = 0; i < g_tmrCount; ++i) {
        if (!g_tmrRun[i].hwnd || g_tmr[i].mode != 3) continue;
        TmrRender(i, false);
        TmrChimeCheck(i);
    }
    TmrClockArm();
}

// ---------------------------------------------------------------------------
//  指針時鐘的造型
// ---------------------------------------------------------------------------
struct ClkPreset { int frame, ticks, nums, hands, colors; };
static const int kClkPresetCount = 5;
static const ClkPreset kClkPresets[kClkPresetCount] = {
    { 0, 1, 3, 0, 0 },   // 簡約
    { 0, 0, 1, 2, 3 },   // 經典
    { 3, 2, 2, 1, 1 },   // 現代
    { 1, 0, 0, 1, 2 },   // 清晰
    { 3, 3, 3, 0, 1 },   // 極簡
};

// 目前的部件組合是哪一個預設造型；-1 = 自訂
static int ClkPresetOf(const TmrCfg& c) {
    for (int k = 0; k < kClkPresetCount; ++k) {
        const ClkPreset& p = kClkPresets[k];
        if (c.clkFrame == p.frame && c.clkTicks == p.ticks && c.clkNums == p.nums && c.clkHands == p.hands && c.clkColors == p.colors && c.clkBgType == kClkBgSolid &&
            c.clkFrameW == std::min(ClkFrameDefW(p.frame), ClkFrameMaxW(c.clkSize)) && c.clkHub && c.clkShowSec) return k;
    }
    return -1;
}

// 套用配色：各部位換成該配色的顏色；k = 4 (自訂) 保留目前的顏色
static void ClkApplyColors(TmrCfg& c, int k) {
    c.clkColors = std::max(0, std::min(4, k));
    if (c.clkColors == 4) return;
    const ClkPalette& p = ClkPaletteOf(c.clkColors);
    c.clkFrameC = p.frame;
    c.clkBgC = p.bg;
    c.clkTickC = p.tick;
    c.clkNumC = p.num;
    c.clkHandC = p.hand;
    c.clkSec = p.sec;
    c.clkHubC = p.hub;
}

static void ClkApplyPreset(TmrCfg& c, int k) {
    if (k < 0 || k >= kClkPresetCount) return;
    const ClkPreset& p = kClkPresets[k];
    c.clkFrame = p.frame;
    c.clkFrameW = ClkFrameDefW(p.frame);
    c.clkTicks = p.ticks;
    c.clkNums = p.nums;
    c.clkHands = p.hands;
    ClkClampFrame(c);
    c.clkBgType = kClkBgSolid;
    c.clkHub = true;
    c.clkShowSec = true;
    ClkApplyColors(c, p.colors);
}

static Gdiplus::Color ClkColor(unsigned rgb, int a = 255) {
    return Gdiplus::Color((BYTE)a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF), (BYTE)(rgb & 0xFF));
}

// ---- 背景圖片：載入後複製一份 (不鎖住原檔)，太大的先縮到最長邊 2048 ----
struct ClkImageCache { Gdiplus::Bitmap* bmp; std::wstring path; };
static ClkImageCache g_clkImg[kTmrCount];

static void ClkFreeImage(int i) {
    delete g_clkImg[i].bmp;
    g_clkImg[i].bmp = NULL;
    g_clkImg[i].path.clear();
}

static Gdiplus::Bitmap* ClkImage(int i, const std::wstring& path) {
    ClkImageCache& e = g_clkImg[i];
    if (e.path == path) return e.bmp;   // 讀不到的檔案也記住，不重複嘗試
    ClkFreeImage(i);
    e.path = path;
    if (path.empty()) return NULL;
    Gdiplus::Bitmap src(path.c_str());
    if (src.GetLastStatus() != Gdiplus::Ok || !src.GetWidth() || !src.GetHeight()) return NULL;
    const double f = std::min(1.0, 2048.0 / (double)std::max(src.GetWidth(), src.GetHeight()));
    const int w = std::max(1, (int)(src.GetWidth() * f)), h = std::max(1, (int)(src.GetHeight() * f));
    e.bmp = new Gdiplus::Bitmap(w, h, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(e.bmp);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.DrawImage(&src, 0, 0, w, h);
    return e.bmp;
}

// 圖片等比填滿整個錶盤 (多出的部分裁掉)，再依錶盤形狀填色 (邊緣平滑)；alpha = 背景透明度換算的不透明度
static void ClkFillImage(Gdiplus::Graphics& g, Gdiplus::Bitmap& img, const Gdiplus::GraphicsPath& shape, int size, int alpha) {
    Gdiplus::Bitmap tmp(size, size, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics t(&tmp);
        t.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        t.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        const float iw = (float)img.GetWidth(), ih = (float)img.GetHeight();
        const float k = std::max((float)size / iw, (float)size / ih);
        Gdiplus::ImageAttributes at;
        Gdiplus::ColorMatrix m = { { { 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 0, 1, 0, 0 }, { 0, 0, 0, (float)alpha / 255.0f, 0 }, { 0, 0, 0, 0, 1 } } };
        at.SetColorMatrix(&m);
        at.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
        t.DrawImage(&img, Gdiplus::RectF(((float)size - iw * k) / 2.0f, ((float)size - ih * k) / 2.0f, iw * k, ih * k), 0.0f, 0.0f, iw, ih, Gdiplus::UnitPixel, &at);
    }
    Gdiplus::TextureBrush br(&tmp, Gdiplus::WrapModeClamp);
    g.FillPath(&br, &shape);
}

// 錶盤：背景、外框、刻度、數字
static void ClkDrawFace(Gdiplus::Graphics& g, const TmrCfg& c, int i, int size, float scale) {
    const float R = (float)size / 2.0f;
    const int faceA = std::max(1, 255 * (100 - std::max(0, std::min(100, c.bgTransp))) / 100);
    const float fw = (c.clkFrame == 3) ? 0.0f : std::min((float)c.clkFrameW * scale, R * 0.4f);
    const float in = 0.5f + fw / 2.0f;   // 外框筆畫的中心離邊緣的距離
    Gdiplus::GraphicsPath shape;
    if (c.clkFrame == 2) TmrRoundRect(shape, in, in, (float)size - in * 2.0f, (float)size - in * 2.0f, R * 0.3f);
    else shape.AddEllipse(in, in, (float)size - in * 2.0f, (float)size - in * 2.0f);
    {   // 沒有背景或全透明時仍留 1 的不透明度，才點得到、拖得動
        Gdiplus::SolidBrush hit(Gdiplus::Color(1, 0, 0, 0));
        g.FillPath(&hit, &shape);
    }
    if (c.clkBgType != kClkBgNone) {
        Gdiplus::Bitmap* img = (c.clkBgType == kClkBgImage) ? ClkImage(i, c.clkImage) : NULL;
        if (img) {
            ClkFillImage(g, *img, shape, size, faceA);
        } else {   // 純色；圖片讀不到時也用背景顏色
            Gdiplus::SolidBrush face(ClkColor(c.clkBgC, faceA));
            g.FillPath(&face, &shape);
        }
    }
    if (fw > 0.0f) {
        Gdiplus::Pen pen(ClkColor(c.clkFrameC), fw);
        g.DrawPath(&pen, &shape);
    }
    const float rt = R - 0.5f - fw - R * 0.035f;   // 刻度的外緣
    if (c.clkTicks == 0 || c.clkTicks == 1) {
        Gdiplus::Pen thin(ClkColor(c.clkTickC), std::max(1.0f, R * 0.012f)), bold(ClkColor(c.clkTickC), std::max(1.5f, R * 0.035f));
        for (int k = 0; k < 60; ++k) {
            const bool big = (k % 5) == 0;
            if (!big && c.clkTicks == 1) continue;
            const float a = (float)k * 6.2831853f / 60.0f, sn = sinf(a), cs = -cosf(a);
            const float r0 = rt - R * (big ? 0.12f : 0.055f);
            g.DrawLine(big ? &bold : &thin, R + sn * r0, R + cs * r0, R + sn * rt, R + cs * rt);
        }
    } else if (c.clkTicks == 2) {
        Gdiplus::SolidBrush tb(ClkColor(c.clkTickC));
        for (int k = 0; k < 12; ++k) {
            const float a = (float)k * 6.2831853f / 12.0f, rd = std::max(1.5f, R * ((k % 3) == 0 ? 0.045f : 0.028f));
            const float x = R + sinf(a) * (rt - R * 0.05f), y = R - cosf(a) * (rt - R * 0.05f);
            g.FillEllipse(&tb, x - rd, y - rd, rd * 2.0f, rd * 2.0f);
        }
    }
    if (c.clkNums <= 2) {
        Gdiplus::SolidBrush nb(ClkColor(c.clkNumC));
        static const wchar_t* const roman[12] = { L"XII", L"I", L"II", L"III", L"IV", L"V", L"VI", L"VII", L"VIII", L"IX", L"X", L"XI" };
        Gdiplus::FontFamily ffUser(c.msgFont.c_str()), ffDef(L"Segoe UI");
        const Gdiplus::FontFamily* ff = (ffUser.GetLastStatus() == Gdiplus::Ok) ? &ffUser : &ffDef;
        const int style = ff->IsStyleAvailable(Gdiplus::FontStyleBold) ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
        Gdiplus::Font font(ff, std::max(6.0f, R * (c.clkNums == 1 ? 0.14f : 0.18f)), style, Gdiplus::UnitPixel);
        Gdiplus::StringFormat fmt;
        fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsNoClip);
        const float rn = rt - R * (c.clkTicks == 3 ? 0.14f : 0.26f);
        for (int k = 0; k < 12; ++k) {
            if (c.clkNums == 2 && (k % 3) != 0) continue;
            wchar_t b[8];
            if (c.clkNums == 1) lstrcpyW(b, roman[k]);
            else wsprintfW(b, L"%d", k == 0 ? 12 : k);
            const float a = (float)k * 6.2831853f / 12.0f;
            g.DrawString(b, -1, &font, Gdiplus::PointF(R + sinf(a) * rn, R - cosf(a) * rn), &fmt, &nb);
        }
    }
}

// 一根指針：從中心往 12 點方向畫，再旋轉 deg 度
static void ClkDrawHand(Gdiplus::Graphics& g, int style, float R, float deg, float len, float tail, float w, const Gdiplus::Color& col) {
    const Gdiplus::GraphicsState st = g.Save();
    g.TranslateTransform(R, R);
    g.RotateTransform(deg);
    Gdiplus::SolidBrush b(col);
    if (style == 1) {          // 粗棒 (圓頭)
        Gdiplus::GraphicsPath p;
        TmrRoundRect(p, -w, -len, w * 2.0f, len + tail, w);
        g.FillPath(&b, &p);
    } else if (style == 2) {   // 尖頭菱形
        Gdiplus::PointF pt[4] = { Gdiplus::PointF(0.0f, -len), Gdiplus::PointF(w * 1.8f, -len * 0.32f), Gdiplus::PointF(0.0f, tail), Gdiplus::PointF(-w * 1.8f, -len * 0.32f) };
        g.FillPolygon(&b, pt, 4);
    } else {                   // 細線；尾端配重 = 細線加上尾端的圓
        Gdiplus::Pen pen(col, w * (style == 3 ? 1.4f : 1.0f));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        const float t = (style == 3) ? tail * 1.6f : tail;
        g.DrawLine(&pen, 0.0f, t, 0.0f, -len);
        if (style == 3) {
            const float rd = w * 1.7f;
            g.FillEllipse(&b, -rd, t - rd, rd * 2.0f, rd * 2.0f);
        }
    }
    g.Restore(st);
}

// 指針與中心軸蓋；秒針角度 < 0 = 不畫
static void ClkDrawHands(Gdiplus::Graphics& g, const TmrCfg& c, int size, float hDeg, float mDeg, float sDeg) {
    const float R = (float)size / 2.0f;
    const Gdiplus::Color ink = ClkColor(c.clkHandC), sec = ClkColor(c.clkSec);
    const float thick = (c.clkHands == 1) ? 1.6f : 1.0f;
    ClkDrawHand(g, c.clkHands, R, hDeg, R * 0.50f, R * 0.11f, std::max(1.2f, R * 0.030f * thick), ink);
    ClkDrawHand(g, c.clkHands, R, mDeg, R * 0.73f, R * 0.13f, std::max(1.0f, R * 0.020f * thick), ink);
    if (sDeg >= 0.0f) ClkDrawHand(g, c.clkHands == 3 ? 3 : 0, R, sDeg, R * 0.79f, R * 0.15f, std::max(1.0f, R * 0.012f), sec);
    const float hr = std::max(2.0f, R * (c.clkHub ? 0.07f : 0.025f));
    Gdiplus::SolidBrush hb(c.clkHub ? ClkColor(c.clkHubC) : ink);
    g.FillEllipse(&hb, R - hr, R - hr, hr * 2.0f, hr * 2.0f);
    if (c.clkHub && sDeg >= 0.0f) {   // 軸蓋中央是秒針的軸心
        Gdiplus::SolidBrush sb(sec);
        g.FillEllipse(&sb, R - hr * 0.45f, R - hr * 0.45f, hr * 0.9f, hr * 0.9f);
    }
}

struct ClkFaceCache { Gdiplus::Bitmap* bmp; std::wstring key; };
static ClkFaceCache g_clkFace[kTmrCount];

static void ClkFreeFace(int i) {
    delete g_clkFace[i].bmp;
    g_clkFace[i].bmp = NULL;
    g_clkFace[i].key.clear();
}

static void TmrClockFree(int i) {
    ClkFreeFace(i);
    ClkFreeImage(i);
}

static void ClkRenderAnalog(int i, bool force) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    const int dpi = WindowDpi(r.hwnd);
    const int size = std::max(32, MulDiv(c.clkSize, dpi, 96));
    const LONGLONG utc = ClkUtcNow();
    const bool erinn = (c.clkTime == 1);
    const LONGLONG t = erinn ? ClkErinnOfDay(utc, c.clkAdjust) : ClkLocal(utc) % kClkDayT;
    const int hh = (int)(t / (3600 * kClkSecT)), mm = (int)(t / (60 * kClkSecT) % 60);
    const float ss = (float)(t % (60 * kClkSecT)) / (float)kClkSecT;
    const float secShown = (c.clkSmooth && c.clkShowSec) ? ss : floorf(ss);
    const float sDeg = (erinn || !c.clkShowSec) ? -1.0f : secShown * 6.0f;                      // 愛爾琳時間不畫秒針
    const float mDeg = ((float)mm + (erinn ? 0.0f : secShown / 60.0f)) * 6.0f;
    const float hDeg = ((float)(hh % 12) + (float)mm / 60.0f) * 30.0f;

    wchar_t kb[200];
    wsprintfW(kb, L"%d|%d|%d|%d|%d|%d|%d|%u|%u|%u|%u|", size, c.bgTransp, c.clkFrame, c.clkTicks, c.clkNums, c.clkFrameW, c.clkBgType, c.clkFrameC, c.clkBgC, c.clkTickC, c.clkNumC);
    const std::wstring key = std::wstring(kb) + c.msgFont + L"|" + c.clkImage;
    wsprintfW(kb, L"|A%d|%d|%d|%d|%d|%u|%d|%u|%u", (int)(hDeg * 100.0f), (int)(mDeg * 100.0f), (int)(sDeg * 100.0f), c.clkHands, c.clkHub ? 1 : 0, c.clkSec, r.frameOn ? 1 : 0, c.clkHandC, c.clkHubC);
    const std::wstring sig = key + kb;
    if (!force && !r.posDirty && sig == r.lastSig) return;
    r.lastSig = sig;

    ClkFaceCache& fc = g_clkFace[i];
    if (!fc.bmp || fc.key != key) {
        ClkFreeFace(i);
        fc.bmp = new Gdiplus::Bitmap(size, size, PixelFormat32bppPARGB);
        Gdiplus::Graphics fg(fc.bmp);
        fg.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        fg.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        ClkDrawFace(fg, c, i, size, (float)dpi / 96.0f);
        fc.key = key;
    }
    r.nbtn = 0;
    ZeroMemory(&r.lapRect, sizeof(r.lapRect));
    HDC screen = GetDC(NULL);
    void* bits = NULL;
    HBITMAP dib = CreateDib32(screen, size, size, &bits);
    if (dib) {
        ZeroMemory(bits, (size_t)size * (size_t)size * 4);
        {
            Gdiplus::Bitmap bmp(size, size, size * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Gdiplus::Graphics g(&bmp);
            g.DrawImage(fc.bmp, 0, 0, size, size);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            ClkDrawHands(g, c, size, hDeg, mDeg, sDeg);
            if (r.frameOn) TmrDrawSizeFrame(g, size, size, (float)dpi / 96.0f);
            g.Flush(Gdiplus::FlushIntentionSync);
        }
        TmrBlit(i, screen, dib, size, size);
        DeleteObject(dib);
    }
    ReleaseDC(NULL, screen);
}

// ---------------------------------------------------------------------------
//  數字時鐘的格式
//  時間：0 跟隨系統、1 09:05、2 09:05:08、3 9:05、4 9:05:08、5 上午 09:05、6 上午 09:05:08、7 09:05 AM、8 09:05:08 AM
//  日期：0 不顯示、1 跟隨系統、2 ~ 10 (見 ClkDateText)；星期：0 不顯示、1 跟隨系統、2 ~ 6
// ---------------------------------------------------------------------------
static bool ClkTimeHasSec(int f) { return f == 2 || f == 4 || f == 6 || f == 8; }
static int ClkTimeNoSec(int f) { return ClkTimeHasSec(f) ? f - 1 : f; }   // 對應的無秒數格式

// 拆成「前綴 (上午)」「數字部分」「後綴 (AM)」：數字固定寬度排版，文字另外用小字
static void ClkTimeParts(int f, const SYSTEMTIME& st, std::wstring& pre, std::wstring& core, std::wstring& suf) {
    pre.clear();
    suf.clear();
    core.clear();
    if (f == 0) {   // 系統的時間格式 (不含秒)
        wchar_t b[80] = L"";
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, NULL, b, 80);
        const std::wstring s = b;
        const size_t first = s.find_first_of(L"0123456789"), last = s.find_last_of(L"0123456789");
        if (first == std::wstring::npos) {
            core = s;
            return;
        }
        pre = s.substr(0, first);
        core = s.substr(first, last + 1 - first);
        suf = s.substr(last + 1);
        while (!pre.empty() && pre.back() == L' ') pre.pop_back();
        while (!suf.empty() && suf.front() == L' ') suf.erase(0, 1);
        return;
    }
    const bool h12 = f >= 5, two = !(f == 3 || f == 4);
    const int h = h12 ? ((st.wHour % 12) ? (st.wHour % 12) : 12) : st.wHour;
    wchar_t b[32];
    wsprintfW(b, two ? L"%02d:%02d" : L"%d:%02d", h, (int)st.wMinute);
    core = b;
    if (ClkTimeHasSec(f)) {
        wsprintfW(b, L":%02d", (int)st.wSecond);
        core += b;
    }
    if (f == 5 || f == 6) pre = T(st.wHour < 12 ? S_CLK_AM : S_CLK_PM);
    else if (f >= 7) suf = st.wHour < 12 ? L"AM" : L"PM";
}

static std::wstring ClkDateText(int f, const SYSTEMTIME& st) {
    static const wchar_t* const mon[12] = { L"January", L"February", L"March", L"April", L"May", L"June", L"July", L"August", L"September", L"October", L"November", L"December" };
    const int y = st.wYear, m = st.wMonth, d = st.wDay;
    const wchar_t* name = mon[(m >= 1 && m <= 12) ? m - 1 : 0];
    wchar_t b[96] = L"";
    switch (f) {
    case 1: GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, NULL, b, 96, NULL); break;
    case 2: wsprintfW(b, L"%04d-%02d-%02d", y, m, d); break;
    case 3: wsprintfW(b, L"%04d/%02d/%02d", y, m, d); break;
    case 4: wsprintfW(b, L"%d/%d/%d", y, m, d); break;
    case 5: wsprintfW(b, L"%d年%02d月%02d日", y, m, d); break;
    case 6: wsprintfW(b, L"%d年%d月%d日", y, m, d); break;
    case 7: wsprintfW(b, L"%02d/%02d/%04d", m, d, y); break;
    case 8: wsprintfW(b, L"%02d/%02d/%04d", d, m, y); break;
    case 9: wsprintfW(b, L"%.3s %d, %d", name, d, y); break;
    case 10: wsprintfW(b, L"%s %d, %d", name, d, y); break;
    default: break;
    }
    return b;
}

static std::wstring ClkWeekText(int f, const SYSTEMTIME& st) {
    static const wchar_t* const zh[7] = { L"日", L"一", L"二", L"三", L"四", L"五", L"六" };
    static const wchar_t* const en[7] = { L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday" };
    const int w = st.wDayOfWeek % 7;
    wchar_t b[96] = L"";
    switch (f) {
    case 1: GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"dddd", b, 96, NULL); break;
    case 2: wsprintfW(b, L"(%s)", zh[w]); break;
    case 3: wsprintfW(b, L"(週%s)", zh[w]); break;
    case 4: wsprintfW(b, L"星期%s", zh[w]); break;
    case 5: wsprintfW(b, L"(%.3s)", en[w]); break;
    case 6: lstrcpyW(b, en[w]); break;
    default: break;
    }
    return b;
}

// ---------------------------------------------------------------------------
//  數字時鐘：[名稱] 圖示 [上午] 時:分[:秒[.小數]] [愛爾琳] [設定]，下面一行是日期
// ---------------------------------------------------------------------------
static void ClkRenderDigital(int i, bool force) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    const int dpi = WindowDpi(r.hwnd);
    const bool erinn = (c.clkTime == 1);
    const LONGLONG utc = ClkUtcNow();
    const LONGLONG local = ClkLocal(utc);
    const LONGLONG t = erinn ? ClkErinnOfDay(utc, c.clkAdjust) : local % kClkDayT;
    std::wstring ampm, timeStr, sufStr, dateStr;
    SYSTEMTIME st;
    TmrFtSt(local, st);   // 日期、星期用現實的日期
    SYSTEMTIME tm = st;
    tm.wHour = (WORD)(t / (3600 * kClkSecT));
    tm.wMinute = (WORD)(t / (60 * kClkSecT) % 60);
    tm.wSecond = (WORD)(t / kClkSecT % 60);
    const int tf = erinn ? ClkTimeNoSec(c.clkTimeFmt) : c.clkTimeFmt;   // 愛爾琳時間只顯示到分
    ClkTimeParts(tf, tm, ampm, timeStr, sufStr);
    if (ClkTimeHasSec(tf) && c.clkDec > 0) {
        wchar_t tb[16];
        const int cs = (int)(t / (kClkSecT / 100) % 100);
        if (c.clkDec == 1) wsprintfW(tb, L".%d", cs / 10);
        else wsprintfW(tb, L".%02d", cs);
        timeStr += tb;
    }
    if (!erinn) {   // 日期和星期之間固定一個半形空格
        dateStr = ClkDateText(c.clkDateFmt, st);
        const std::wstring week = ClkWeekText(c.clkWeekFmt, st);
        if (!week.empty()) dateStr += dateStr.empty() ? week : L" " + week;
    }
    const std::wstring nameStr = c.name.empty() ? std::wstring() : L"[" + c.name + L"]";
    const std::wstring tag = erinn ? T(S_CLK_ERINN_TAG) : L"";

    wchar_t pb[160];
    wsprintfW(pb, L"|D%d|%d|%d|%d|%d|%d|%d|%d|", dpi, c.fontPt, c.bgTransp, r.hot, r.down, r.frameOn ? 1 : 0, c.clkDatePos, c.showGear ? 1 : 0);
    const std::wstring sig = nameStr + L"|" + ampm + L"|" + timeStr + L"|" + sufStr + L"|" + dateStr + L"|" + tag + pb + c.msgFont;
    if (!force && !r.posDirty && sig == r.lastSig) return;
    r.lastSig = sig;

    const float s = (float)dpi / 96.0f;
    const int fontPx = std::max(9, MulDiv(c.fontPt, dpi, 72));
    Gdiplus::FontFamily ffUser(c.msgFont.c_str()), ffDef(L"Segoe UI");
    const Gdiplus::FontFamily* ff = (ffUser.GetLastStatus() == Gdiplus::Ok) ? &ffUser : &ffDef;
    const int bold = ff->IsStyleAvailable(Gdiplus::FontStyleBold) ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
    Gdiplus::Font font(ff, (Gdiplus::REAL)fontPx, bold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(ff, (Gdiplus::REAL)std::max(8, fontPx * 3 / 4), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
    fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces | Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::Bitmap mb(1, 1, PixelFormat32bppARGB);
    Gdiplus::Graphics mg(&mb);
    mg.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    auto measure = [&](const std::wstring& str, const Gdiplus::Font& f) -> float {
        if (str.empty()) return 0.0f;
        Gdiplus::RectF rc;
        mg.MeasureString(str.c_str(), (INT)str.size(), &f, Gdiplus::PointF(0.0f, 0.0f), &fmt, &rc);
        return rc.Width;
    };
    const float lineH = font.GetHeight(&mg), smallH = subFont.GetHeight(&mg);
    float inkShift = 0.0f;   // 和計時器一樣：用數字實際的字形上下置中
    {
        Gdiplus::GraphicsPath ip;
        ip.AddString(L"0", 1, ff, bold, (Gdiplus::REAL)fontPx, Gdiplus::PointF(0.0f, 0.0f), &fmt);
        Gdiplus::RectF ib;
        ip.GetBounds(&ib);
        if (ib.Height > 1.0f) inkShift = (ib.Y - (lineH - (ib.Y + ib.Height))) / 2.0f;
    }
    float cellW = 0.0f;   // 數字固定寬度，版面不會左右晃動
    for (wchar_t d = L'0'; d <= L'9'; ++d) cellW = std::max(cellW, measure(std::wstring(1, d), font));
    
    float timeW = 0.0f;
    for (size_t k = 0; k < timeStr.size(); ++k) {   // 系統格式的分隔符號可能不是冒號：逐字量寬度
        const wchar_t ch = timeStr[k];
        timeW += (ch >= L'0' && ch <= L'9') ? cellW : measure(std::wstring(1, ch), font);
    }
    const float pad = 6.0f * s, gap = 8.0f * s;
    const float btn = (float)fontPx * 1.15f, icS = (float)fontPx;
    const float nameW = measure(nameStr, font), ampmW = measure(ampm, subFont), tagW = measure(tag, subFont), dateW = measure(dateStr, subFont);
    const float xIcon = pad + (nameW > 0.0f ? nameW + 3.0f * s : 0.0f);
    const float xAmpm = xIcon + icS + gap * 0.6f;
    const float xTime = xAmpm + (ampmW > 0.0f ? ampmW + 4.0f * s : 0.0f);
    const float sufW = measure(sufStr, subFont);
    const float xSuf = xTime + timeW + 4.0f * s;
    const float xAfter = xTime + timeW + (sufW > 0.0f ? 4.0f * s + sufW : 0.0f);
    const float xTag = xAfter + 4.0f * s;
    const bool below = (dateW > 0.0f && c.clkDatePos == 1);   // 日期在下一行；否則接在時間右側
    const float xDate = xAfter + (tagW > 0.0f ? 4.0f * s + tagW : 0.0f) + gap;
    const float xBtn = (dateW > 0.0f && !below) ? xDate + dateW + gap : xDate;
    float width = c.showGear ? xBtn + btn + pad : xBtn - gap + pad;
    if (below) width = std::max(width, pad + dateW + pad);
    const float rowH = std::max(lineH, btn);
    const float height = pad + rowH + pad + (below ? smallH + pad * 0.3f : 0.0f);
    const int W = (int)ceilf(width), H = (int)ceilf(height);

    r.nbtn = c.showGear ? 1 : 0;
    r.btnId[0] = 4;
    r.btn[0].left = (LONG)floorf(xBtn);
    r.btn[0].top = (LONG)floorf(pad + (rowH - btn) / 2.0f);
    r.btn[0].right = (LONG)ceilf(xBtn + btn);
    r.btn[0].bottom = (LONG)ceilf(pad + (rowH - btn) / 2.0f + btn);
    ZeroMemory(&r.lapRect, sizeof(r.lapRect));

    HDC screen = GetDC(NULL);
    void* bits = NULL;
    HBITMAP dib = CreateDib32(screen, W, H, &bits);
    if (dib) {
        ZeroMemory(bits, (size_t)W * (size_t)H * 4);
        {
            Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Gdiplus::Graphics g(&bmp);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
            {
                Gdiplus::GraphicsPath bgp;
                TmrRoundRect(bgp, 0.0f, 0.0f, (float)W, (float)H, 8.0f * s);
                const int bgA = 255 * (100 - std::max(0, std::min(100, c.bgTransp))) / 100;
                Gdiplus::SolidBrush bg(Gdiplus::Color((BYTE)bgA, 30, 30, 30));
                g.FillPath(&bg, &bgp);
            }
            const float ty = pad + (rowH - lineH) / 2.0f - inkShift;
            const float sy = ty + (lineH - smallH) / 2.0f;
            const Gdiplus::Color gray(255, 190, 190, 190);
            Gdiplus::SolidBrush gb(gray), wb(Gdiplus::Color(255, 255, 255, 255));
            if (nameW > 0.0f) g.DrawString(nameStr.c_str(), (INT)nameStr.size(), &font, Gdiplus::PointF(pad, ty), &fmt, &gb);
            {   // 時鐘圖示：圓 + 時針、分針
                const float cx = xIcon + icS * 0.5f, cy = pad + rowH / 2.0f, rr = icS * 0.4f;
                Gdiplus::Pen ip(gray, std::max(1.2f, icS * 0.075f));
                g.DrawEllipse(&ip, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
                g.DrawLine(&ip, cx, cy, cx, cy - rr * 0.65f);
                g.DrawLine(&ip, cx, cy, cx + rr * 0.45f, cy);
            }
            if (!ampm.empty()) g.DrawString(ampm.c_str(), (INT)ampm.size(), &subFont, Gdiplus::PointF(xAmpm, sy), &fmt, &gb);
            float x = xTime;
            for (size_t k = 0; k < timeStr.size(); ++k) {
                const wchar_t ch = timeStr[k];
                const bool dig = (ch >= L'0' && ch <= L'9');
                const float adv = dig ? cellW : measure(std::wstring(1, ch), font);
                const float gw = dig ? measure(std::wstring(1, ch), font) : adv;
                g.DrawString(&ch, 1, &font, Gdiplus::PointF(x + (adv - gw) / 2.0f, ty), &fmt, &wb);
                x += adv;
            }
            if (!sufStr.empty()) g.DrawString(sufStr.c_str(), (INT)sufStr.size(), &subFont, Gdiplus::PointF(xSuf, sy), &fmt, &gb);
            if (!tag.empty()) g.DrawString(tag.c_str(), (INT)tag.size(), &subFont, Gdiplus::PointF(xTag, sy), &fmt, &gb);
            if (!dateStr.empty()) g.DrawString(dateStr.c_str(), (INT)dateStr.size(), &subFont, below ? Gdiplus::PointF((width - dateW) / 2.0f, pad + rowH + pad * 0.3f) : Gdiplus::PointF(xDate, sy), &fmt, &gb);
            const float by = pad + (rowH - btn) / 2.0f;
            if (c.showGear && r.hot == 4) {
                Gdiplus::GraphicsPath hp;
                TmrRoundRect(hp, xBtn, by, btn, btn, 4.0f * s);
                Gdiplus::SolidBrush hb(Gdiplus::Color(r.down == 4 ? 110 : 55, 255, 255, 255));
                g.FillPath(&hb, &hp);
            }
            if (c.showGear) TmrDrawGear(g, xBtn, by, btn, r.hot == 4 ? 255 : 225);
            if (r.frameOn) TmrDrawSizeFrame(g, W, H, s);
            g.Flush(Gdiplus::FlushIntentionSync);
        }
        TmrBlit(i, screen, dib, W, H);
        DeleteObject(dib);
    }
    ReleaseDC(NULL, screen);
}

static void TmrClockRender(int i, bool force) {
    if (g_tmr[i].clkStyle == 1) {
        ClkRenderAnalog(i, force);
    } else {
        TmrClockFree(i);
        ClkRenderDigital(i, force);
    }
}

// 浮層按右鍵 (鎖定時要按住 Ctrl)：啟用此組、鎖定位置、開啟設定 (各模式共用)
static void TmrContextMenu(int i) {
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING | (g_tmr[i].enabled ? MF_CHECKED : 0), 2, T(S_TMR_ENABLE));
    AppendMenuW(m, MF_STRING | (g_tmr[i].locked ? MF_CHECKED : 0), 3, T(S_TMR_LOCK));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 1, T(S_IMG_CTX_SETTINGS));
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hWnd);   // 時鐘視窗不取得焦點，選單的擁有者用主視窗
    const int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, g_hWnd, NULL);
    PostMessageW(g_hWnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (cmd == 1) PostMessageW(g_hWnd, WM_TMR_OPENSET, (WPARAM)i, 0);
    if (cmd == 2 || cmd == 3) {   // 和設定頁的勾選框相同；設定視窗開啟中 = 暫存，等「套用 / 確定」
        TmrCfg& c = g_tmr[i];
        if (cmd == 2) c.enabled = !c.enabled;
        else c.locked = !c.locked;
        TmrSaveAll(i);
        if (cmd == 2) {
            TmrSync(i);   // 停用：關閉浮層
        } else {
            g_tmrRun[i].lastSig.clear();
            TmrRender(i, true);
            TmrRescheduleTick();   // 鎖定：需要定時檢查滑鼠位置 (點擊穿透)
        }
        TmrNotifyDlg();
    }
}
