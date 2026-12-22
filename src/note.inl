// ClientManager 模組：文字便利貼 (常數 / 繪製 / 捲動 / 文字檔 / 編輯)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ===========================================================================
//  文字便利貼 (來源 = 4)：常數、視窗四周的邊、大小限制、文字檔讀寫
// ===========================================================================
static const int kNoteM = 8;            // 未鎖定時，便利貼左 / 右 / 下方的外圈寬度 (兼作縮放區)
static const int kNoteTop = 24;         // 未鎖定時，便利貼上方的標題列高度
static const int kNoteEdge = 4;         // 標題列最上面這幾個像素是「上緣」縮放區
static const int kNoteIcon = 16;        // 標題列圖示的大小
static const int kNoteGut = 8;          // 細捲動條所在的窄欄寬度 (固定保留)
static const int kNoteDefW = 240, kNoteDefH = 160;   // 預設大小
static const int kNoteMaxChars = 50000; // 文字檔最多讀入的字數

static void NoteEditReposition(int i);
static bool NoteEditForceEnd(int i);
static void NoteHookUpdate();
static void NoteTipHide();

// 視窗四周多出來的邊：鎖定 = 0；未鎖定時圖片四周 kImgPad，便利貼左右下 kNoteM、上方 kNoteTop (標題列)
// 便利貼的膠帶 / 圖釘有一半在外面：鎖定 (沒有標題列) 時，視窗上方多留這麼多像素
static int NoteDecoTop(const ImgGroup& g) { return (g.noteBorder == 4 || g.noteBorder == 5) ? 8 : 0; }

static void ImgPads(int i, int* l, int* t, int* r, int* b) {
    const ImgGroup& g = g_img[i];
    if (ImgIsLocked(i)) {
        *l = *r = *b = 0;
        *t = (g.source == 4) ? NoteDecoTop(g) : 0;
        return;
    }
    if (g.source == 4) {
        *l = *r = *b = kNoteM;
        *t = kNoteTop;
        return;
    }
    *l = *t = *r = *b = kImgPad;
}

// 邊框樣式佔用的內縮 (文字與便利貼邊緣的距離)
// 便利貼紙：上緣深色橫條的高度 (粗細 x 3 像素，0 = 沒有橫條)
static int NoteBandH(const ImgGroup& g) { return std::min(18, g.noteBorderW * 3); }

// 文字區與邊緣的距離。下方與右方各有一條 8 px 的捲動條窄欄 (固定保留)，所以上方多留同樣的 8 px，讓文字可視範圍的上下邊界等高
static void NoteInsets(const ImgGroup& g, int* l, int* t, int* r, int* b) {
    int bw = g.noteBorderW;
    switch (g.noteBorder) {
    case 1: *l = *r = *b = bw + 6; *t = bw + 6 + kNoteGut; break;
    case 2: *l = *r = *b = bw + 8; *t = bw + 8 + kNoteGut; break;
    case 3: *l = 8; *t = std::max(13, NoteBandH(g) + 5); *r = 5; *b = 5; break;   // 捲動條窄欄的中心對齊右下角翻角方塊 (18 px) 的中心 (下方窄欄固定保留，不管有沒有自動換行)
    case 4: *l = 8; *t = 18; *r = 8; *b = 8; break;
    case 5: *l = 8; *t = 16; *r = 8; *b = 8; break;
    case 6: *l = *r = *b = bw + 9; *t = bw + 9 + kNoteGut; break;
    case 7: *l = *r = *b = bw * 3 + 7; *t = bw * 3 + 7 + kNoteGut; break;
    default: *l = *r = *b = 6; *t = 6 + kNoteGut; break;
    }
}

static void NoteMinSize(const ImgGroup& g, int* mw, int* mh) {
    int l, t, r, b;
    NoteInsets(g, &l, &t, &r, &b);
    *mw = std::max(60, l + r + kNoteGut + 24);
    *mh = std::max(40, t + b + 20 + kNoteGut);
}

// 修正大小與位置：便利貼必須完整位於所在螢幕內
static void NoteClamp(int i) {
    ImgGroup& g = g_img[i];
    RECT mon = MonitorRectByName(g.monitor);
    int mw = mon.right - mon.left, mh = mon.bottom - mon.top;
    int minW, minH;
    NoteMinSize(g, &minW, &minH);
    g.noteW = std::max(minW, std::min(std::max(minW, mw), g.noteW));
    g.noteH = std::max(minH, std::min(std::max(minH, mh), g.noteH));
    if (g.noteW <= mw) g.x = std::max(0, std::min(g.x, mw - g.noteW));
    if (g.noteH <= mh) g.y = std::max(0, std::min(g.y, mh - g.noteH));
}

// 「重設為預設」：便利貼的大小與外觀 (背景色 / 文字色 / 字型 / 字體大小 / 自動換行 / 邊框) 回到預設值；名稱、位置、不透明度、文字檔路徑不動
static void NoteResetStyle(ImgGroup& g) {
    g.noteW = kNoteDefW;
    g.noteH = kNoteDefH;
    g.noteBg = 0xFFF2A8u;
    g.noteFg = 0u;
    g.noteFont = L"Microsoft JhengHei";
    g.noteFontPt = 14;
    g.noteWrap = true;
    g.noteBorder = 3;
    g.noteBorderAuto = true;
    g.noteBorderC = 0u;
    g.noteBorderW = 1;
    g.scrollX = g.scrollY = 0;
}

static bool NoteStatFile(const std::wstring& path, FILETIME* ft, ULONGLONG* size) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return false;
    if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return false;
    *ft = d.ftLastWriteTime;
    *size = ((ULONGLONG)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    return true;
}

// 讀取文字檔：辨識 UTF-8 (含 / 不含 BOM)、UTF-16、其他視為 ANSI；換行一律轉成 \r\n；超過 kNoteMaxChars 字時只取前段
static bool NoteReadFile(const std::wstring& path, std::wstring& out, int* enc, bool* lf, bool* tooBig) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0) {
        CloseHandle(h);
        return false;
    }
    LONGLONG cap = (LONGLONG)kNoteMaxChars * 4 + 16;
    DWORD want = (DWORD)std::min<LONGLONG>(sz.QuadPart, cap);
    std::vector<BYTE> buf((size_t)want + 4);
    DWORD rd = 0;
    if (want > 0 && !ReadFile(h, buf.data(), want, &rd, NULL)) {
        CloseHandle(h);
        return false;
    }
    CloseHandle(h);
    bool truncated = sz.QuadPart > (LONGLONG)rd;
    std::wstring w;
    int e = 0;
    size_t off = 0;
    if (rd >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF) {
        e = 1;
        off = 3;
    } else if (rd >= 2 && buf[0] == 0xFF && buf[1] == 0xFE) {
        e = 2;
        off = 2;
    } else if (rd >= 2 && buf[0] == 0xFE && buf[1] == 0xFF) {
        e = 3;
        off = 2;
    }
    if (e == 2 || e == 3) {
        size_t n = (rd - off) / 2;
        w.resize(n);
        for (size_t k = 0; k < n; ++k) {
            unsigned a = buf[off + 2 * k], b = buf[off + 2 * k + 1];
            w[k] = (wchar_t)(e == 2 ? (a | (b << 8)) : ((a << 8) | b));
        }
    } else {
        const char* p = (const char*)buf.data() + off;
        int len = (int)(rd - off);
        if (len > 0) {
            int n = 0, useLen = len;
            if (e == 1) {
                n = MultiByteToWideChar(CP_UTF8, 0, p, len, NULL, 0);
            } else {
                for (int t = 0; t <= (truncated ? 3 : 0) && len - t > 0; ++t) {
                    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, len - t, NULL, 0);
                    if (n > 0) {
                        useLen = len - t;
                        break;
                    }
                }
            }
            if (n > 0) {
                w.resize((size_t)n);
                MultiByteToWideChar(CP_UTF8, 0, p, useLen, &w[0], n);
            } else {
                e = 4;
                n = MultiByteToWideChar(CP_ACP, 0, p, len, NULL, 0);
                if (n > 0) {
                    w.resize((size_t)n);
                    MultiByteToWideChar(CP_ACP, 0, p, len, &w[0], n);
                }
            }
        }
    }
    if (!w.empty() && w[0] == 0xFEFF) w.erase(0, 1);
    bool big = truncated;
    if ((int)w.size() > kNoteMaxChars) {
        w.resize((size_t)kNoteMaxChars);
        big = true;
    }
    if (big && !w.empty() && w[w.size() - 1] >= 0xD800 && w[w.size() - 1] <= 0xDBFF) w.resize(w.size() - 1);
    bool lfOnly = false;
    size_t pos = w.find(L'\n');
    if (pos != std::wstring::npos) lfOnly = (pos == 0 || w[pos - 1] != L'\r');
    out.clear();
    out.reserve(w.size() + w.size() / 16 + 8);
    for (size_t k = 0; k < w.size(); ++k) {
        wchar_t c = w[k];
        if (c == L'\r') {
            if (k + 1 < w.size() && w[k + 1] == L'\n') ++k;
            out += L"\r\n";
        } else if (c == L'\n') {
            out += L"\r\n";
        } else if (c == 0) {
            out.push_back(L' ');
        } else {
            out.push_back(c);
        }
    }
    *enc = e;
    *lf = lfOnly;
    *tooBig = big;
    return true;
}

// 寫入文字檔 (text 的換行是 \r\n)：enc / lf 沿用原檔；ANSI 無法表示全部文字時改存 UTF-8 (含 BOM)，實際使用的編碼回傳在 usedEnc
static bool NoteWriteFile(const std::wstring& path, const std::wstring& text, int enc, bool lf, int* usedEnc) {
    std::wstring t;
    if (lf) {
        t.reserve(text.size());
        for (size_t k = 0; k < text.size(); ++k) {
            if (text[k] == L'\r' && k + 1 < text.size() && text[k + 1] == L'\n') continue;
            t.push_back(text[k]);
        }
    } else {
        t = text;
    }
    std::string bytes;
    int use = enc;
    if (use == 4) {
        int n = t.empty() ? 0 : WideCharToMultiByte(CP_ACP, 0, t.c_str(), (int)t.size(), NULL, 0, NULL, NULL);
        BOOL usedDef = FALSE;
        if (n > 0) {
            bytes.resize((size_t)n);
            WideCharToMultiByte(CP_ACP, 0, t.c_str(), (int)t.size(), &bytes[0], n, NULL, &usedDef);
        }
        if (usedDef) {
            use = 1;
            bytes.clear();
        }
    }
    if (use == 2 || use == 3) {
        if (use == 2) bytes += "\xFF\xFE";
        else bytes += "\xFE\xFF";
        for (size_t k = 0; k < t.size(); ++k) {
            unsigned v = (unsigned)t[k];
            if (use == 2) {
                bytes.push_back((char)(v & 0xFF));
                bytes.push_back((char)((v >> 8) & 0xFF));
            } else {
                bytes.push_back((char)((v >> 8) & 0xFF));
                bytes.push_back((char)(v & 0xFF));
            }
        }
    } else if (use == 0 || use == 1) {
        if (use == 1) bytes += "\xEF\xBB\xBF";
        int n = t.empty() ? 0 : WideCharToMultiByte(CP_UTF8, 0, t.c_str(), (int)t.size(), NULL, 0, NULL, NULL);
        if (n > 0) {
            size_t base = bytes.size();
            bytes.resize(base + (size_t)n);
            WideCharToMultiByte(CP_UTF8, 0, t.c_str(), (int)t.size(), &bytes[base], n, NULL, NULL);
        }
    }
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = bytes.empty() ? TRUE : WriteFile(h, bytes.data(), (DWORD)bytes.size(), &wr, NULL);
    CloseHandle(h);
    if (!ok || wr != (DWORD)bytes.size()) return false;
    *usedEnc = use;
    return true;
}

// 重新讀取這一組的文字檔，更新狀態 (找不到檔案或尚未選擇時不算失敗，便利貼上會顯示提示)
static bool NoteLoadFile(int i) {
    ImgGroup& g = g_img[i];
    g.noteText.clear();
    g.noteTooBig = false;
    g.noteEnc = 0;
    g.noteEolLF = false;
    g.noteState = 1;
    g.noteMtime.dwLowDateTime = g.noteMtime.dwHighDateTime = 0;
    g.noteSize = 0;
    if (g.notePath.empty()) return true;
    FILETIME ft;
    ULONGLONG sz = 0;
    g.noteState = 2;
    if (!NoteStatFile(g.notePath, &ft, &sz)) return true;
    std::wstring t;
    int enc = 0;
    bool lf = false, big = false;
    if (!NoteReadFile(g.notePath, t, &enc, &lf, &big)) return true;
    g.noteText = t;
    g.noteEnc = enc;
    g.noteEolLF = lf;
    g.noteTooBig = big;
    g.noteState = 0;
    g.noteMtime = ft;
    g.noteSize = sz;
    return true;
}

static std::wstring ImgSigOf(const ImgGroup& g) {
    if (g.source == 4) return L"N|" + g.notePath;
    if (g.source == 3) return L"F|" + g.path;
    if (g.source == 2) return L"B2|" + HexColorText(g.rulerColor);
    return g.source == 1 ? L"B1" : L"B0";
}

static void ImgFreeImage(int i) {
    ImgGroup& g = g_img[i];
    if (g.bmp) {
        delete g.bmp;
        g.bmp = NULL;
    }
    if (g.stream) {
        g.stream->Release();
        g.stream = NULL;
    }
    g.srcW = g.srcH = 0;
    g.frames = 1;
    g.frame = 0;
    g.delays.clear();
    g.missing = false;
    g.loaded = false;
    g.loadedSig.clear();
}

static void ImgFreeDib(int i) {
    ImgGroup& g = g_img[i];
    if (g.dc && g.oldBmp) SelectObject(g.dc, g.oldBmp);
    if (g.dib) DeleteObject(g.dib);
    if (g.dc) DeleteDC(g.dc);
    g.dib = NULL;
    g.dc = NULL;
    g.oldBmp = NULL;
    g.bits = NULL;
    g.dibW = g.dibH = 0;
}

// 讀取圖片檔：整個檔案讀進記憶體後解碼，不會鎖住原始檔案 (檔案可以隨時移動 / 刪除)
static bool ImgLoadFile(int i, const std::wstring& path) {
    ImgGroup& g = g_img[i];
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 256LL * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)sz.QuadPart);
    if (!hg) {
        CloseHandle(h);
        return false;
    }
    void* p = GlobalLock(hg);
    DWORD rd = 0;
    BOOL ok = p ? ReadFile(h, p, (DWORD)sz.QuadPart, &rd, NULL) : FALSE;
    if (p) GlobalUnlock(hg);
    CloseHandle(h);
    if (!ok || rd != (DWORD)sz.QuadPart) {
        GlobalFree(hg);
        return false;
    }
    IStream* st = NULL;
    if (CreateStreamOnHGlobal(hg, TRUE, &st) != S_OK || !st) {   // TRUE：串流釋放時一併釋放記憶體
        GlobalFree(hg);
        return false;
    }
    Gdiplus::Bitmap* b = Gdiplus::Bitmap::FromStream(st, FALSE);
    if (!b || b->GetLastStatus() != Gdiplus::Ok) {
        delete b;
        st->Release();
        return false;
    }
    UINT w = b->GetWidth(), hgt = b->GetHeight();
    if (w == 0 || hgt == 0 || (unsigned long long)w * hgt > 50000000ULL) {   // 超過 5000 萬像素的圖片不載入 (記憶體用量)
        delete b;
        st->Release();
        return false;
    }
    UINT frames = 1;
    bool anim = false;
    UINT dimCount = b->GetFrameDimensionsCount();
    if (dimCount > 0) {
        std::vector<GUID> ids(dimCount);
        b->GetFrameDimensionsList(ids.data(), dimCount);
        if (IsEqualGUID(ids[0], Gdiplus::FrameDimensionTime)) {
            UINT n = b->GetFrameCount(&ids[0]);
            if (n > 1) {
                frames = n;
                anim = true;
            }
        }
    }
    std::vector<int> delays;
    if (anim) {
        UINT psz = b->GetPropertyItemSize(PropertyTagFrameDelay);
        if (psz > 0) {
            std::vector<BYTE> buf(psz);
            Gdiplus::PropertyItem* pi = (Gdiplus::PropertyItem*)buf.data();
            if (b->GetPropertyItem(PropertyTagFrameDelay, psz, pi) == Gdiplus::Ok) {
                const UINT* d = (const UINT*)pi->value;
                UINT cnt = pi->length / (UINT)sizeof(UINT);
                for (UINT k = 0; k < frames; ++k) delays.push_back((int)((k < cnt) ? d[k] : 10) * 10);   // 單位：1/100 秒
            }
        }
        if (delays.empty()) delays.assign(frames, 100);
    }
    Gdiplus::Bitmap* useBmp = b;
    IStream* useStream = st;
    if (!anim) {   // 靜態圖片：轉成 32bpp 預乘 Alpha 位圖，之後不再需要原始檔案的資料
        Gdiplus::Bitmap* pb = new Gdiplus::Bitmap((INT)w, (INT)hgt, PixelFormat32bppPARGB);
        bool good = (pb->GetLastStatus() == Gdiplus::Ok);
        if (good) {
            Gdiplus::Graphics gg(pb);
            gg.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            good = (gg.DrawImage(b, Gdiplus::Rect(0, 0, (INT)w, (INT)hgt), 0, 0, (INT)w, (INT)hgt, Gdiplus::UnitPixel) == Gdiplus::Ok);
        }
        delete b;
        st->Release();
        if (!good) {
            delete pb;
            return false;
        }
        useBmp = pb;
        useStream = NULL;
    }
    g.bmp = useBmp;
    g.stream = useStream;
    g.srcW = (int)w;
    g.srcH = (int)hgt;
    g.frames = (int)frames;
    g.frame = 0;
    g.delays = delays;
    return true;
}

// 載入這一組的圖片。成功回傳 true；失敗 (檔案遺失 / 無法解碼 / 尚未選擇) 時 missing = true，顯示占位框
static bool ImgLoad(int i) {
    ImgGroup& g = g_img[i];
    ImgFreeImage(i);
    g.loaded = true;
    g.loadedSig = ImgSigOf(g);
    if (g.source == 4) return NoteLoadFile(i);
    if (g.source != 3) {
        Gdiplus::Bitmap* b = ImgMakeRuler(g.source == 1 ? 0x000000u : (g.source == 2 ? g.rulerColor : 0xFFFFFFu));
        if (!b) {
            g.missing = true;
            return false;
        }
        g.bmp = b;
        g.srcW = kRulerW;
        g.srcH = kRulerH;
        g.missing = false;
        return true;
    }
    g.missing = true;
    if (g.path.empty()) return false;
    if (!ImgLoadFile(i, g.path)) return false;
    g.missing = false;
    return true;
}

static bool ImgIsPlaceholder(const ImgGroup& g) { return g.source != 4 && (g.missing || !g.bmp); }

// 旋轉後、縮放比例 100% 時的大小；占位框使用固定大小
static void ImgBaseSize(int i, int* bw, int* bh) {
    const ImgGroup& g = g_img[i];
    if (g.source == 4) {
        *bw = g.noteW;
        *bh = g.noteH;
        return;
    }
    int w = g.srcW, h = g.srcH;
    if (ImgIsPlaceholder(g)) {
        if (!g.hwnd && g.probeW > 0 && g.probeH > 0) {   // 群組沒有載入 (沒啟用 / 總開關關閉)：用設定頁探測到的大小
            w = g.probeW;
            h = g.probeH;
        } else {
            *bw = kImgPlaceholderW;
            *bh = kImgPlaceholderH;
            return;
        }
    }
    if (g.rot == 90 || g.rot == 270) std::swap(w, h);
    *bw = std::max(1, w);
    *bh = std::max(1, h);
}

// 垂直方向的縮放比例：等比例時與水平相同
static int ImgScaleV(const ImgGroup& g) { return g.keepRatio ? g.scale : g.scaleH; }

static void ImgDispSize(int i, int* w, int* h) {
    const ImgGroup& g = g_img[i];
    if (g.source == 4) {
        *w = g.noteW;
        *h = g.noteH;
        return;
    }
    int bw, bh;
    ImgBaseSize(i, &bw, &bh);
    if (ImgIsPlaceholder(g)) {
        *w = bw;
        *h = bh;
        return;
    }
    *w = std::max(1, MulDiv(bw, g.scale, 100));
    *h = std::max(1, MulDiv(bh, ImgScaleV(g), 100));
}

// 縮放比例下限：避免縮到看不見 (短邊至少 4 像素、長邊至少 24 像素，而且不低於 10%)
static int ImgMinScale(int i) {
    int bw, bh;
    ImgBaseSize(i, &bw, &bh);
    long long sh = std::min(bw, bh), lg = std::max(bw, bh);
    long long a = (100LL * kImgMinShort + sh - 1) / sh;
    long long b = (100LL * kImgMinLong + lg - 1) / lg;
    long long m = std::max<long long>(10, std::max(a, b));
    return (int)std::min<long long>(m, 100);   // 100% 一定允許
}

// 縮放比例上限：1000%，且縮放後的邊長與像素數不超過上限
static int ImgMaxScale(int i) {
    int bw, bh;
    ImgBaseSize(i, &bw, &bh);
    long long lg = std::max(bw, bh);
    long long m = 1000;
    m = std::min<long long>(m, 100LL * kImgMaxSide / lg);
    m = std::min<long long>(m, (long long)(std::sqrt((double)kImgMaxPixels / ((double)bw * (double)bh)) * 100.0));
    return (int)std::max<long long>(m, ImgMinScale(i));
}

static POINT ImgScreenPos(int i) {
    const ImgGroup& g = g_img[i];
    RECT mon = MonitorRectByName(g.monitor);
    POINT p;
    p.x = mon.left + g.x;
    p.y = mon.top + g.y;
    return p;
}

// 長寬不等比例時：單一方向的縮放比例範圍 (縮放後至少 kImgMinShort 像素，單邊不超過 kImgMaxSide)
static int ImgAxisMin(int base) { return (int)std::min<long long>(100, std::max<long long>(1, (100LL * kImgMinShort + base - 1) / base)); }
static int ImgAxisMax(int base) { return (int)std::max<long long>(ImgAxisMin(base), std::min<long long>(1000, 100LL * kImgMaxSide / base)); }

// 修正縮放比例與位置：圖片 (縮放後) 必須完整位於所在螢幕內；圖片本身 (100%) 比螢幕大時不限制位置
static void ImgClamp(int i) {
    ImgGroup& g = g_img[i];
    if (g.source == 4) {
        NoteClamp(i);
        return;
    }
    bool ph = ImgIsPlaceholder(g);
    int bw, bh;
    ImgBaseSize(i, &bw, &bh);
    int mn = ImgMinScale(i), mx = ImgMaxScale(i);
    if (!ph) {
        if (g.keepRatio) {
            g.scale = std::max(mn, std::min(mx, g.scale));
        } else {
            g.scale = std::max(ImgAxisMin(bw), std::min(ImgAxisMax(bw), g.scale));
            g.scaleH = std::max(ImgAxisMin(bh), std::min(ImgAxisMax(bh), g.scaleH));
            double px = (double)bw * g.scale / 100.0 * (double)bh * g.scaleH / 100.0;
            if (px > (double)kImgMaxPixels) {   // 像素數太多 (記憶體)：兩個方向一起縮小
                double f = std::sqrt((double)kImgMaxPixels / px);
                g.scale = std::max(ImgAxisMin(bw), (int)(g.scale * f));
                g.scaleH = std::max(ImgAxisMin(bh), (int)(g.scaleH * f));
            }
        }
    }
    RECT mon = MonitorRectByName(g.monitor);
    int mw = mon.right - mon.left, mh = mon.bottom - mon.top;
    if (bw > mw || bh > mh) {
        if (g.keepRatio) g.scaleH = g.scale;
        return;
    }
    if (!ph) {
        if (g.keepRatio) {
            int fit = (int)std::min<long long>(100LL * mw / bw, 100LL * mh / bh);
            if (g.scale > fit) g.scale = std::max(mn, fit);
        } else {
            g.scale = std::min(g.scale, std::max(ImgAxisMin(bw), (int)(100LL * mw / bw)));
            g.scaleH = std::min(g.scaleH, std::max(ImgAxisMin(bh), (int)(100LL * mh / bh)));
        }
    }
    if (g.keepRatio) g.scaleH = g.scale;
    int dw, dh;
    ImgDispSize(i, &dw, &dh);
    if (dw <= mw) g.x = std::max(0, std::min(g.x, mw - dw));
    if (dh <= mh) g.y = std::max(0, std::min(g.y, mh - dh));
}

static std::wstring ImgFileName(const std::wstring& p) {
    size_t k = p.find_last_of(L"\\/");
    return (k == std::wstring::npos) ? p : p.substr(k + 1);
}

// ---- 設定頁用：不載入圖片就取得大小 ----
// 只讀檔頭 (不解碼全部影格)：回傳圖片寬 / 高 / 影格數
static bool ImgProbeFile(const std::wstring& path, int* w, int* h, int* frames) {
    if (path.empty()) return false;
    Gdiplus::Image img(path.c_str());
    if (img.GetLastStatus() != Gdiplus::Ok) return false;
    UINT iw = img.GetWidth(), ih = img.GetHeight();
    if (iw == 0 || ih == 0) return false;
    int f = 1;
    UINT dimCount = img.GetFrameDimensionsCount();
    if (dimCount > 0) {
        std::vector<GUID> ids(dimCount);
        img.GetFrameDimensionsList(ids.data(), dimCount);
        if (IsEqualGUID(ids[0], Gdiplus::FrameDimensionTime)) {
            UINT n = img.GetFrameCount(&ids[0]);
            if (n > 1) f = (int)n;
        }
    }
    *w = (int)iw;
    *h = (int)ih;
    *frames = f;
    return true;
}

// 這一組的圖片大小是否已知：已載入、便利貼、內建料理尺，或自選圖片探測成功。沒有載入 (沒啟用 / 總開關關閉) 時也能設定縮放與大小
static bool ImgProbe(int i) {
    ImgGroup& g = g_img[i];
    if (g.source == 4 || !ImgIsPlaceholder(g)) return true;
    std::wstring sig = ImgSigOf(g);
    if (g.source != 3) {
        g.probeW = kRulerW;
        g.probeH = kRulerH;
        g.probeFrames = 1;
        g.probeSig = sig;
        return true;
    }
    if (g.probeSig == sig && g.probeW > 0) return true;
    g.probeW = g.probeH = 0;
    g.probeFrames = 1;
    g.probeSig = sig;
    if (g.path.empty() || !ImgEnsureGdip()) return false;
    int w = 0, h = 0, f = 1;
    if (!ImgProbeFile(g.path, &w, &h, &f)) return false;
    g.probeW = w;
    g.probeH = h;
    g.probeFrames = f;
    return true;
}

// 選了自選圖片後：圖片 (原始大小) 超過所在螢幕畫面的 1/4 時，詢問是否真的要套用，並提供「先縮小後套用」
// 回傳 false = 使用者取消 (不更換圖片)；*scale = 套用時的縮放比例 (100 = 原始大小)
static bool ImgConfirmLarge(HWND owner, int i, const std::wstring& path, int* scale) {
    *scale = 100;
    ImgGroup& g = g_img[i];
    int w = 0, h = 0, f = 1;
    if (path.empty() || !ImgEnsureGdip() || !ImgProbeFile(path, &w, &h, &f)) return true;
    if (g.rot == 90 || g.rot == 270) std::swap(w, h);
    RECT mon = MonitorRectByName(g.monitor);
    long long mw = std::max<long long>(1, mon.right - mon.left), mh = std::max<long long>(1, mon.bottom - mon.top);
    long long area = (long long)w * h;
    if (area * 4 <= mw * mh) return true;
    int sc = (int)std::floor(std::sqrt((double)(mw * mh) / 4.0 / (double)area) * 100.0);   // 縮小到約佔螢幕的 1/4 (面積)
    sc = std::max(1, std::min(sc, (int)std::min<long long>(100LL * mw / w, 100LL * mh / h)));   // 單邊也不超過螢幕
    wchar_t b[700];
    wsprintfW(b, T(S_IMG_LARGE_MSG), w, h, sc);
    int r = MessageBoxW(owner, b, L"Mabinogi Client Manager", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDYES) {
        *scale = sc;
        return true;
    }
    return r == IDNO;
}

// ===========================================================================
//  文字便利貼：繪製 (底色 + 邊框裝飾 + 文字 + 細捲動條 + 未鎖定時的標題列與外圈)
// ===========================================================================
static void TmrRoundRect(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r);

static Gdiplus::Color NoteCol(unsigned int rgb, int a) {
    return Gdiplus::Color((BYTE)a, (BYTE)((rgb >> 16) & 0xFF), (BYTE)((rgb >> 8) & 0xFF), (BYTE)(rgb & 0xFF));
}

static COLORREF NoteRef(unsigned int rgb) {
    return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

// 邊框顏色：自動 = 由背景色推算 (亮色加深、暗色提亮)
static unsigned int NoteBorderRgb(const ImgGroup& g) {
    if (!g.noteBorderAuto) return g.noteBorderC;
    int r = (g.noteBg >> 16) & 0xFF, gg = (g.noteBg >> 8) & 0xFF, b = g.noteBg & 0xFF;
    int lum = (r * 299 + gg * 587 + b * 114) / 1000;
    if (lum >= 90) {
        r = r * 70 / 100;
        gg = gg * 70 / 100;
        b = b * 70 / 100;
    } else {
        r += (255 - r) * 45 / 100;
        gg += (255 - gg) * 45 / 100;
        b += (255 - b) * 45 / 100;
    }
    return ((unsigned int)r << 16) | ((unsigned int)gg << 8) | (unsigned int)b;
}

static HFONT NoteMakeFont(const ImgGroup& g) {
    int px = std::max(6, MulDiv(g.noteFontPt, OverlayDpi(), 72));
    return CreateFontW(-px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, g.noteFont.empty() ? L"Microsoft JhengHei" : g.noteFont.c_str());
}

struct NoteLay {
    int tx, ty, tw, th;       // 文字區 (含右側 / 下方的捲動條窄欄)，本體座標
    int viewW, viewH;         // 實際顯示文字的範圍
    int totW, totH;           // 文字全部排完的大小
    int lineH;
    bool vbar, hbar;
};

// 捲動範圍 (像素)：以整行為單位，與編輯時的輸入框 (只顯示完整的行) 一致
static int NoteMaxScrollY(int totH, int viewH, int lineH) {
    int lh = std::max(1, lineH);
    int vis = std::max(1, viewH / lh), tot = (totH + lh - 1) / lh;
    return std::max(0, tot - vis) * lh;
}

// 計算文字區與文字大小；dc 必須已經選入字型
static void NoteLayout(const ImgGroup& g, HDC dc, const std::wstring& text, NoteLay* L) {
    int il, it, ir, ib;
    NoteInsets(g, &il, &it, &ir, &ib);
    L->tx = il;
    L->ty = it;
    L->tw = std::max(1, g.noteW - il - ir);
    L->th = std::max(1, g.noteH - it - ib);
    L->viewW = std::max(1, L->tw - kNoteGut);
    L->viewH = std::max(1, L->th - kNoteGut);   // 水平捲動條的窄欄固定保留：切換自動換行時，文字範圍不會改變
    TEXTMETRICW tm;
    ZeroMemory(&tm, sizeof(tm));
    GetTextMetricsW(dc, &tm);
    L->lineH = std::max(1, (int)(tm.tmHeight + tm.tmExternalLeading));
    RECT rc;
    rc.left = 0;
    rc.top = 0;
    rc.right = g.noteWrap ? L->viewW : 1;
    rc.bottom = 0;
    UINT fl = DT_CALCRECT | DT_NOPREFIX | DT_EXPANDTABS | DT_EDITCONTROL | DT_LEFT | DT_TOP | (g.noteWrap ? DT_WORDBREAK : 0);
    if (!text.empty()) DrawTextW(dc, text.c_str(), (int)text.size(), &rc, fl);
    L->totW = std::max(0, (int)(rc.right - rc.left));
    L->totH = std::max(L->lineH, (int)(rc.bottom - rc.top));
    L->vbar = (L->totH + L->lineH - 1) / L->lineH > std::max(1, L->viewH / L->lineH);
    L->hbar = !g.noteWrap && L->totW > L->viewW;
}

// 只需要版面 (不需要文字內容) 時使用：取得文字區的位置與行高
static void NoteGetLayout(int i, NoteLay* L) {
    const ImgGroup& g = g_img[i];
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    HFONT f = NoteMakeFont(g);
    HGDIOBJ of = SelectObject(dc, f);
    NoteLayout(g, dc, std::wstring(), L);
    SelectObject(dc, of);
    DeleteObject(f);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 細捲動條的長度上限 (便利貼紙樣式：要停在右下角的翻角方塊之前)；viewLen = 文字可視範圍的長度
static int NoteBarCap(const ImgGroup& g, bool vertical, int viewLen) {
    if (g.noteBorder != 3) return viewLen;
    int il, it, ir, ib;
    NoteInsets(g, &il, &it, &ir, &ib);
    // 折角方塊 18 px；捲動條離折角的距離 7 px，與另一條捲動條離便利貼邊緣的距離 (窄欄 8 px、捲動條寬 4 px 置中，離邊 5 + 2 = 7 px) 相同
    int cap = vertical ? (g.noteH - 25 - it) : (g.noteW - 25 - il);
    return std::max(16, std::min(viewLen, cap));
}

// 目前要顯示的文字；沒有檔案 / 找不到檔案時顯示提示 (hint = true，用較淡的顏色)
static std::wstring NoteShownText(const ImgGroup& g, bool* hint) {
    *hint = false;
    if (g.noteState == 0) return g.noteText;
    *hint = true;
    if (g.noteState == 2) {
        std::wstring fn = ImgFileName(g.notePath);
        if (fn.size() > 120) fn.resize(120);
        wchar_t tb[400];
        wsprintfW(tb, T(S_NOTE_MISSING), fn.c_str());
        return tb;
    }
    return T(S_NOTE_EMPTY);
}

static void NoteDrawBody(Gdiplus::Graphics& gfx, const ImgGroup& g, int W, int H) {
    unsigned int bc = NoteBorderRgb(g);
    float bw = (float)g.noteBorderW;
    float fw = (float)W, fh = (float)H;
    Gdiplus::SolidBrush bgb(NoteCol(g.noteBg, 255));
    switch (g.noteBorder) {
    case 1: {   // 細線框
        gfx.FillRectangle(&bgb, 0, 0, W, H);
        if (bw > 0.0f) {
            Gdiplus::Pen p(NoteCol(bc, 255), bw);
            gfx.DrawRectangle(&p, bw / 2.0f, bw / 2.0f, fw - bw, fh - bw);
        }
        break;
    }
    case 2: {   // 圓角卡片
        Gdiplus::GraphicsPath gp;
        TmrRoundRect(gp, 0.0f, 0.0f, fw, fh, 10.0f);
        gfx.FillPath(&bgb, &gp);
        Gdiplus::GraphicsPath gp2;
        TmrRoundRect(gp2, bw / 2.0f, bw / 2.0f, fw - bw, fh - bw, 10.0f - bw / 2.0f);
        if (bw > 0.0f) {
            Gdiplus::Pen p(NoteCol(bc, 230), bw);
            gfx.DrawPath(&p, &gp2);
        }
        Gdiplus::Pen hl(Gdiplus::Color(80, 255, 255, 255), 1.0f);
        gfx.DrawLine(&hl, 10.0f, bw + 1.5f, fw - 10.0f, bw + 1.5f);
        break;
    }
    case 3: {   // 便利貼紙：上緣黏貼條 + 右下角翻角
        float fold = std::min(18.0f, std::min(fw, fh) / 3.0f);
        Gdiplus::PointF pts[5] = { Gdiplus::PointF(0, 0), Gdiplus::PointF(fw, 0), Gdiplus::PointF(fw, fh - fold),
                                   Gdiplus::PointF(fw - fold, fh), Gdiplus::PointF(0, fh) };
        Gdiplus::GraphicsPath gp;
        gp.AddPolygon(pts, 5);
        gfx.FillPath(&bgb, &gp);
        int bandH = NoteBandH(g);   // 上緣深色橫條：高度由「粗細」決定 (0 = 沒有)
        if (bandH > 0) {
            Gdiplus::SolidBrush band(NoteCol(bc, 70));
            gfx.FillRectangle(&band, 0, 0, W, bandH);
        }
        Gdiplus::Pen edge(NoteCol(bc, 120), 1.0f);
        gfx.DrawPath(&edge, &gp);
        Gdiplus::PointF tri[3] = { Gdiplus::PointF(fw - fold, fh), Gdiplus::PointF(fw, fh - fold), Gdiplus::PointF(fw - fold, fh - fold) };
        Gdiplus::SolidBrush fb(NoteCol(bc, 200));
        gfx.FillPolygon(&fb, tri, 3);
        Gdiplus::Pen fe(NoteCol(bc, 255), 1.0f);
        gfx.DrawPolygon(&fe, tri, 3);
        break;
    }
    case 4: {   // 膠帶 (膠帶本身由 NoteDrawTape 另外畫，一半在便利貼外面)
        gfx.FillRectangle(&bgb, 0, 0, W, H);
        if (bw > 0.0f) {   // 外框線條：粗細可調，0 = 沒有
            Gdiplus::Pen p(NoteCol(bc, 150), bw);
            gfx.DrawRectangle(&p, bw / 2.0f, bw / 2.0f, fw - bw, fh - bw);
        }
        break;
    }
    case 5: {   // 圖釘 (圖釘本身由 NoteDrawPin 另外畫，一半在便利貼外面)
        gfx.FillRectangle(&bgb, 0, 0, W, H);
        if (bw > 0.0f) {   // 外框線條：粗細可調，0 = 沒有
            Gdiplus::Pen p(NoteCol(bc, 150), bw);
            gfx.DrawRectangle(&p, bw / 2.0f, bw / 2.0f, fw - bw, fh - bw);
        }
        break;
    }
    case 6: {   // 縫線
        gfx.FillRectangle(&bgb, 0, 0, W, H);
        Gdiplus::Pen outer(NoteCol(bc, 90), 1.0f);
        gfx.DrawRectangle(&outer, 0, 0, W - 1, H - 1);
        if (bw > 0.0f) {
            Gdiplus::Pen sp(NoteCol(bc, 255), bw);
            sp.SetDashStyle(Gdiplus::DashStyleDash);
            float in = 4.0f + bw / 2.0f;
            gfx.DrawRectangle(&sp, in, in, fw - 2.0f * in, fh - 2.0f * in);
        }
        break;
    }
    case 7: {   // 雙線
        gfx.FillRectangle(&bgb, 0, 0, W, H);
        Gdiplus::Pen o(NoteCol(bc, 255), bw + 1.0f);
        gfx.DrawRectangle(&o, (bw + 1.0f) / 2.0f, (bw + 1.0f) / 2.0f, fw - (bw + 1.0f), fh - (bw + 1.0f));
        Gdiplus::Pen in(NoteCol(bc, 255), 1.0f);
        float k = bw + 3.5f;
        gfx.DrawRectangle(&in, k, k, fw - 2.0f * k, fh - 2.0f * k);
        break;
    }
    default:   // 無邊框
        gfx.FillRectangle(&bgb, 0, 0, W, H);
        break;
    }
}

// 膠帶：中心在便利貼上緣 (一半在外面、一半在裡面)，微微傾斜；opacityPct 用在未鎖定時 (本體的不透明度之後才套用，所以這裡自己乘上)
static void NoteDrawTape(Gdiplus::Graphics& gfx, const ImgGroup& g, int W, int opacityPct) {
    unsigned int bc = NoteBorderRgb(g);
    float fw = (float)W, tw = std::min(64.0f, fw * 0.45f), th = 16.0f;
    int a = 190 * opacityPct / 100, la = 70 * opacityPct / 100;
    Gdiplus::GraphicsState st = gfx.Save();
    gfx.TranslateTransform(fw / 2.0f, 0.0f);
    gfx.RotateTransform(-3.0f);
    Gdiplus::SolidBrush tb(g.noteBorderAuto ? Gdiplus::Color(a, 255, 244, 190) : NoteCol(bc, a));
    gfx.FillRectangle(&tb, -tw / 2.0f, -th / 2.0f, tw, th);
    Gdiplus::Pen tp(Gdiplus::Color(la, 0, 0, 0), 1.0f);
    gfx.DrawLine(&tp, -tw / 2.0f, -th / 2.0f, tw / 2.0f, -th / 2.0f);
    gfx.DrawLine(&tp, -tw / 2.0f, th / 2.0f, tw / 2.0f, th / 2.0f);
    gfx.Restore(st);
}

// 圖釘：斜斜地釘在上緣，一半在便利貼外面、一半在裡面；針很短，看起來是插進紙裡。opacityPct 用在未鎖定時 (本體的不透明度之後才套用，所以這裡自己乘上)
static void NoteDrawPin(Gdiplus::Graphics& gfx, const ImgGroup& g, int W, int opacityPct) {
    int br = 205, bgc = 45, bb = 45;
    if (!g.noteBorderAuto) {
        br = (int)((g.noteBorderC >> 16) & 0xFF);
        bgc = (int)((g.noteBorderC >> 8) & 0xFF);
        bb = (int)(g.noteBorderC & 0xFF);
    }
    float tipX = (float)W / 2.0f - 3.0f, tipY = 10.0f;   // 針尖插進紙裡的位置
    for (int pass = 0; pass < 2; ++pass) {   // pass 0：陰影 (偏移到右下)，pass 1：本體
        Gdiplus::GraphicsState st = gfx.Save();
        gfx.TranslateTransform(tipX + (pass == 0 ? 2.5f : 0.0f), tipY + (pass == 0 ? 3.0f : 0.0f));
        gfx.RotateTransform(30.0f);
        if (pass == 0) {
            int sa = 60 * opacityPct / 100;
            Gdiplus::SolidBrush sh(Gdiplus::Color(sa, 0, 0, 0));
            Gdiplus::Pen shp(Gdiplus::Color(sa, 0, 0, 0), 1.6f);
            gfx.DrawLine(&shp, 0.0f, 0.0f, 0.0f, -6.0f);
            gfx.FillEllipse(&sh, -8.0f, -14.0f, 16.0f, 9.0f);
        } else {
            int a = 255 * opacityPct / 100, ha = 170 * opacityPct / 100;
            Gdiplus::Pen needleD(Gdiplus::Color(a, 90, 90, 90), 1.8f);
            Gdiplus::Pen needleL(Gdiplus::Color(a, 215, 215, 215), 0.8f);
            gfx.DrawLine(&needleD, 0.0f, 0.0f, 0.0f, -6.0f);
            gfx.DrawLine(&needleL, -0.4f, -0.5f, -0.4f, -6.0f);
            Gdiplus::SolidBrush side(Gdiplus::Color(a, br * 60 / 100, bgc * 60 / 100, bb * 60 / 100));
            gfx.FillEllipse(&side, -8.0f, -14.0f, 16.0f, 9.0f);   // 釘帽的厚度 (下層偏暗)
            Gdiplus::SolidBrush face(Gdiplus::Color(a, br, bgc, bb));
            gfx.FillEllipse(&face, -8.0f, -16.0f, 16.0f, 9.0f);   // 釘帽的面
            Gdiplus::SolidBrush inner(Gdiplus::Color(a, std::min(255, br + (255 - br) * 25 / 100), std::min(255, bgc + (255 - bgc) * 25 / 100), std::min(255, bb + (255 - bb) * 25 / 100)));
            gfx.FillEllipse(&inner, -5.0f, -14.8f, 10.0f, 5.6f);
            Gdiplus::SolidBrush hl(Gdiplus::Color(ha, 255, 255, 255));
            gfx.FillEllipse(&hl, -4.5f, -14.2f, 4.5f, 2.2f);   // 高光
        }
        gfx.Restore(st);
    }
}

// 細捲動條 (顯示用)；同時記錄位置 (視窗座標) 供滑鼠操作使用
static void NoteDrawBars(Gdiplus::Graphics& gfx, ImgGroup& g, const NoteLay& L, int ox, int oy) {
    SetRectEmpty(&g.vTrack);
    SetRectEmpty(&g.vThumb);
    SetRectEmpty(&g.hTrack);
    SetRectEmpty(&g.hThumb);
    Gdiplus::SolidBrush trackB(NoteCol(g.noteFg, 40)), thumbB(NoteCol(g.noteFg, 150));
    if (L.vbar) {
        int gx = ox + L.tx + L.viewW, y0 = oy + L.ty, trackH = NoteBarCap(g, true, L.viewH);
        int maxY = NoteMaxScrollY(L.totH, L.viewH, L.lineH);
        int thumbH = std::min(trackH, std::max(16, (int)((long long)trackH * L.viewH / L.totH)));
        int thumbY = y0 + (maxY > 0 ? (int)((long long)(trackH - thumbH) * g.scrollY / maxY) : 0);
        SetRect(&g.vTrack, gx, y0, gx + kNoteGut, y0 + trackH);
        SetRect(&g.vThumb, gx, thumbY, gx + kNoteGut, thumbY + thumbH);
        Gdiplus::GraphicsPath tp, hp;
        TmrRoundRect(tp, (float)(gx + 2), (float)y0, 4.0f, (float)trackH, 2.0f);
        TmrRoundRect(hp, (float)(gx + 2), (float)thumbY, 4.0f, (float)thumbH, 2.0f);
        gfx.FillPath(&trackB, &tp);
        gfx.FillPath(&thumbB, &hp);
    }
    if (L.hbar) {
        int gy = oy + L.ty + L.viewH, x0 = ox + L.tx, trackW = NoteBarCap(g, false, L.viewW);
        int maxX = L.totW - L.viewW;
        int thumbW = std::min(trackW, std::max(16, (int)((long long)trackW * L.viewW / L.totW)));
        int thumbX = x0 + (maxX > 0 ? (int)((long long)(trackW - thumbW) * g.scrollX / maxX) : 0);
        SetRect(&g.hTrack, x0, gy, x0 + trackW, gy + kNoteGut);
        SetRect(&g.hThumb, thumbX, gy, thumbX + thumbW, gy + kNoteGut);
        Gdiplus::GraphicsPath tp, hp;
        TmrRoundRect(tp, (float)x0, (float)(gy + 2), (float)trackW, 4.0f, 2.0f);
        TmrRoundRect(hp, (float)thumbX, (float)(gy + 2), (float)thumbW, 4.0f, 2.0f);
        gfx.FillPath(&trackB, &tp);
        gfx.FillPath(&thumbB, &hp);
    }
}

// 標題列圖示：0 = 編輯 (鉛筆)，1 = 儲存 (磁碟片)，2 = 取消 (叉)
static void NoteDrawIcon(Gdiplus::Graphics& gfx, int kind, int x, int y, bool hot, bool down) {
    if (hot || down) {
        Gdiplus::GraphicsPath gp;
        TmrRoundRect(gp, (float)x - 1.0f, (float)y - 1.0f, (float)kNoteIcon + 2.0f, (float)kNoteIcon + 2.0f, 3.0f);
        Gdiplus::SolidBrush hb(Gdiplus::Color(down ? 110 : 60, 255, 255, 255));
        gfx.FillPath(&hb, &gp);
    }
    float fx = (float)x, fy = (float)y;
    if (kind == 0) {
        Gdiplus::SolidBrush w(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::PointF body[4] = { Gdiplus::PointF(fx + 3.5f, fy + 11.5f), Gdiplus::PointF(fx + 11.0f, fy + 4.0f),
                                    Gdiplus::PointF(fx + 13.5f, fy + 6.5f), Gdiplus::PointF(fx + 6.0f, fy + 14.0f) };
        gfx.FillPolygon(&w, body, 4);
        Gdiplus::PointF tip[3] = { Gdiplus::PointF(fx + 3.5f, fy + 11.5f), Gdiplus::PointF(fx + 6.0f, fy + 14.0f), Gdiplus::PointF(fx + 2.5f, fy + 15.5f) };
        gfx.FillPolygon(&w, tip, 3);
        Gdiplus::SolidBrush cap(Gdiplus::Color(255, 255, 190, 120));
        Gdiplus::PointF cp[4] = { Gdiplus::PointF(fx + 11.5f, fy + 3.5f), Gdiplus::PointF(fx + 12.8f, fy + 2.2f),
                                  Gdiplus::PointF(fx + 15.0f, fy + 4.4f), Gdiplus::PointF(fx + 13.7f, fy + 5.7f) };
        gfx.FillPolygon(&cap, cp, 4);
    } else if (kind == 1) {
        Gdiplus::Pen pw(Gdiplus::Color(255, 160, 255, 160), 1.5f);
        gfx.DrawRectangle(&pw, fx + 2.5f, fy + 2.5f, 11.0f, 11.0f);
        Gdiplus::SolidBrush gb(Gdiplus::Color(255, 160, 255, 160));
        gfx.FillRectangle(&gb, fx + 5.0f, fy + 2.5f, 6.0f, 4.0f);
        gfx.FillRectangle(&gb, fx + 4.5f, fy + 9.0f, 7.0f, 4.5f);
    } else if (kind == 3) {   // 以外部程式開啟：視窗方塊 + 往上的箭頭
        Gdiplus::GraphicsPath gp;
        TmrRoundRect(gp, fx + 1.5f, fy + 1.5f, 13.0f, 13.0f, 2.0f);
        Gdiplus::Pen pw(Gdiplus::Color(255, 255, 255, 255), 1.4f);
        gfx.DrawPath(&pw, &gp);
        Gdiplus::SolidBrush wb(Gdiplus::Color(255, 255, 255, 255));
        gfx.FillRectangle(&wb, fx + 1.5f, fy + 1.5f, 13.0f, 3.5f);
        Gdiplus::Pen ap(Gdiplus::Color(255, 255, 255, 255), 1.6f);
        gfx.DrawLine(&ap, fx + 8.0f, fy + 13.0f, fx + 8.0f, fy + 7.5f);
        Gdiplus::PointF head[3] = { Gdiplus::PointF(fx + 5.0f, fy + 9.0f), Gdiplus::PointF(fx + 8.0f, fy + 6.0f), Gdiplus::PointF(fx + 11.0f, fy + 9.0f) };
        gfx.FillPolygon(&wb, head, 3);
    } else {
        Gdiplus::Pen pr(Gdiplus::Color(255, 255, 150, 150), 2.0f);
        gfx.DrawLine(&pr, fx + 3.5f, fy + 3.5f, fx + 12.5f, fy + 12.5f);
        gfx.DrawLine(&pr, fx + 12.5f, fy + 3.5f, fx + 3.5f, fy + 12.5f);
    }
}

static void NoteRender(int i) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd) return;
    bool unlocked = !ImgIsLocked(i);
    int pl, pt, pr, pb;
    ImgPads(i, &pl, &pt, &pr, &pb);
    int W = g.noteW, H = g.noteH;
    int ww = W + pl + pr, wh = H + pt + pb;
    if (!g.dc) {
        HDC sdc = GetDC(NULL);
        g.dc = CreateCompatibleDC(sdc);
        ReleaseDC(NULL, sdc);
        if (!g.dc) return;
    }
    if (!g.dib || g.dibW != ww || g.dibH != wh) {
        if (g.dib) {
            SelectObject(g.dc, g.oldBmp);
            DeleteObject(g.dib);
            g.dib = NULL;
            g.bits = NULL;
        }
        void* bits = NULL;
        g.dib = CreateDib32(g.dc, ww, wh, &bits);
        if (!g.dib || !bits) {
            if (g.dib) DeleteObject(g.dib);
            g.dib = NULL;
            g.bits = NULL;
            g.dibW = g.dibH = 0;
            return;
        }
        g.bits = bits;
        g.oldBmp = SelectObject(g.dc, g.dib);
        g.dibW = ww;
        g.dibH = wh;
    }
    // 1. 本體：底色與邊框裝飾
    {
        Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)g.bits);
        Gdiplus::Graphics gfx(&target);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        gfx.TranslateTransform((Gdiplus::REAL)pl, (Gdiplus::REAL)pt);
        NoteDrawBody(gfx, g, W, H);
        if (g.noteBorder == 4 && !unlocked) NoteDrawTape(gfx, g, W, 100);   // 未鎖定時，膠帶 / 圖釘最後才畫 (蓋在標題列上面)
        else if (g.noteBorder == 5 && !unlocked) NoteDrawPin(gfx, g, W, 100);
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    // 2. 文字 (編輯中由輸入視窗蓋住文字區，不需要畫)
    NoteLay L;
    {
        HFONT font = NoteMakeFont(g);
        HGDIOBJ oldFont = SelectObject(g.dc, font);
        bool hint = false;
        std::wstring text = NoteShownText(g, &hint);
        NoteLayout(g, g.dc, text, &L);
        g.noteTotW = L.totW;
        g.noteTotH = L.totH;
        g.noteViewW = L.viewW;
        g.noteViewH = L.viewH;
        g.noteLineH = L.lineH;
        g.scrollY = std::max(0, std::min(g.scrollY, NoteMaxScrollY(L.totH, L.viewH, L.lineH)));
        g.scrollY = g.scrollY / L.lineH * L.lineH;   // 以整行為單位
        g.scrollX = g.noteWrap ? 0 : std::max(0, std::min(g.scrollX, L.totW - L.viewW));
        if (!g.noteEdit) {
            int sv = SaveDC(g.dc);
            SetViewportOrgEx(g.dc, pl, pt, NULL);
            IntersectClipRect(g.dc, L.tx, L.ty, L.tx + L.viewW, L.ty + std::max(1, L.viewH / L.lineH) * L.lineH);   // 只顯示完整的行 (與編輯時相同)
            SetBkMode(g.dc, TRANSPARENT);
            COLORREF col = NoteRef(g.noteFg);
            if (hint) {
                int fr = (g.noteFg >> 16) & 0xFF, fg2 = (g.noteFg >> 8) & 0xFF, fb = g.noteFg & 0xFF;
                int br = (g.noteBg >> 16) & 0xFF, bg2 = (g.noteBg >> 8) & 0xFF, bb = g.noteBg & 0xFF;
                col = RGB((fr * 60 + br * 40) / 100, (fg2 * 60 + bg2 * 40) / 100, (fb * 60 + bb * 40) / 100);
            }
            SetTextColor(g.dc, col);
            RECT rc;
            rc.left = L.tx - g.scrollX;
            rc.top = L.ty - g.scrollY;
            rc.right = rc.left + (g.noteWrap ? L.viewW : L.totW + 8);
            rc.bottom = rc.top + L.totH + L.lineH;
            UINT fl = DT_NOPREFIX | DT_EXPANDTABS | DT_EDITCONTROL | DT_LEFT | DT_TOP | (g.noteWrap ? DT_WORDBREAK : 0);
            if (!text.empty()) DrawTextW(g.dc, text.c_str(), (int)text.size(), &rc, fl);
            RestoreDC(g.dc, sv);
            GdiFlush();
            // GDI 畫文字時不會維護 Alpha：文字區內整塊都是不透明的底色，直接補回 Alpha = 255
            for (int y = pt + L.ty; y < pt + L.ty + L.viewH && y < wh; ++y) {
                unsigned int* row = (unsigned int*)((BYTE*)g.bits + (size_t)y * ww * 4);
                for (int x = pl + L.tx; x < pl + L.tx + L.viewW && x < ww; ++x) row[x] |= 0xFF000000u;
            }
        }
        SelectObject(g.dc, oldFont);
        DeleteObject(font);
    }
    // 3. 細捲動條
    g.noteVOn = L.vbar;
    g.noteHOn = L.hbar;
    if (!g.noteEdit && (L.vbar || L.hbar) && (g.noteHover || g.sbDrag)) {   // 隱藏式：滑鼠在便利貼上 (鎖定時要按住 Ctrl) 才顯示
        Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)g.bits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        NoteDrawBars(gfx, g, L, pl, pt);
        gfx.Flush(Gdiplus::FlushIntentionSync);
    } else {
        SetRectEmpty(&g.vTrack);
        SetRectEmpty(&g.vThumb);
        SetRectEmpty(&g.hTrack);
        SetRectEmpty(&g.hThumb);
    }
    // 4. 不透明度：只作用在本體 (預乘 Alpha，所以四個通道一起乘)
    if (g.opacity < 100) {
        unsigned int op = (unsigned int)g.opacity;
        for (int y = unlocked ? pt : std::max(0, pt - NoteDecoTop(g)); y < pt + H && y < wh; ++y) {   // 鎖定時，上方外露的膠帶也要算進去
            unsigned int* row = (unsigned int*)((BYTE*)g.bits + (size_t)y * ww * 4);
            for (int x = pl; x < pl + W && x < ww; ++x) {
                unsigned int u = row[x];
                unsigned int a = ((u >> 24) * op + 50) / 100, r = (((u >> 16) & 0xFF) * op + 50) / 100;
                unsigned int gr = (((u >> 8) & 0xFF) * op + 50) / 100, b = ((u & 0xFF) * op + 50) / 100;
                row[x] = (a << 24) | (r << 16) | (gr << 8) | b;
            }
        }
    }
    // 5. 未鎖定：外圈 + 標題列 + 圖示
    g.noteIconN = 0;
    if (unlocked) {
        if (g.noteEdit) {
            g.noteIconKind[0] = 1;
            g.noteIconKind[1] = 2;
            g.noteIconN = 2;
        } else {
            if (!g.notePath.empty() && g.noteState == 0) g.noteIconKind[g.noteIconN++] = 3;   // 以預設程式開啟文字檔 (在編輯圖示的左邊)
            if (!g.noteTooBig) g.noteIconKind[g.noteIconN++] = 0;
        }
        int right = ww - kNoteM - 2;
        int iy = 4;   // 反白框 (圖示 + 上下各 1 px) 在 24 px 高的標題列裡上下置中
        for (int k = 0; k < g.noteIconN; ++k) {
            int rem = g.noteIconN - k;
            int x0 = right - rem * kNoteIcon - (rem - 1) * 3;
            SetRect(&g.noteIconRc[k], x0, iy, x0 + kNoteIcon, iy + kNoteIcon);
        }
        Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)g.bits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush cb(Gdiplus::Color(150, 20, 20, 20));
        gfx.FillRectangle(&cb, 0, 0, ww, pt);
        gfx.FillRectangle(&cb, 0, pt + H, ww, pb);
        gfx.FillRectangle(&cb, 0, pt, pl, H);
        gfx.FillRectangle(&cb, pl + W, pt, pr, H);
        Gdiplus::Pen op(Gdiplus::Color(150, 255, 255, 255), 1.0f);
        gfx.DrawRectangle(&op, pl - 1, pt - 1, W + 1, H + 1);
        // 標題：組別名稱 (空白時用預設名稱)；檔案過大時改顯示警告
        std::wstring title = g.name.empty() ? std::wstring(T(S_NOTE_TITLE)) : g.name;
        Gdiplus::Color tcol(235, 255, 255, 255);
        if (g.noteTooBig) {
            wchar_t tb[200];
            wsprintfW(tb, T(S_NOTE_TOOBIG), kNoteMaxChars);
            title = tb;
            tcol = Gdiplus::Color(255, 255, 200, 80);
        }
        int tl = kNoteM + 2;
        int trr = g.noteIconN > 0 ? g.noteIconRc[0].left - 4 : ww - kNoteM;
        if (trr > tl + 8) {
            Gdiplus::Font font(L"Segoe UI", 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::StringFormat sf;
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            Gdiplus::SolidBrush tbr(tcol);
            gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            Gdiplus::RectF rc((Gdiplus::REAL)tl, 4.0f, (Gdiplus::REAL)(trr - tl), 18.0f);
            gfx.DrawString(title.c_str(), -1, &font, rc, &sf, &tbr);
        }
        for (int k = 0; k < g.noteIconN; ++k)
            NoteDrawIcon(gfx, g.noteIconKind[k], g.noteIconRc[k].left, g.noteIconRc[k].top, g.noteHot == k, g.noteDown == k);
        if (g.noteBorder == 4 || g.noteBorder == 5) {
            gfx.TranslateTransform((Gdiplus::REAL)pl, (Gdiplus::REAL)pt);
            if (g.noteBorder == 4) NoteDrawTape(gfx, g, W, g.opacity);
            else NoteDrawPin(gfx, g, W, g.opacity);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    // 6. 更新分層視窗
    POINT sp = ImgScreenPos(i);
    POINT pos;
    pos.x = sp.x - pl;
    pos.y = sp.y - pt;
    SIZE size;
    size.cx = ww;
    size.cy = wh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(g.hwnd, sdc, &pos, &size, g.dc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    if (g.noteEdit) NoteEditReposition(i);
    NoteHookUpdate();
}

// 繪製：以 GDI+ 畫到 32bpp 預乘 Alpha 的 DIB，再用 UpdateLayeredWindow 更新視窗。
// fast = true (拖曳縮放中) 使用較快的內插方式。
static void ImgRender(int i, bool fast) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd) return;
    if (g.source == 4) {
        NoteRender(i);
        return;
    }
    int dw, dh;
    ImgDispSize(i, &dw, &dh);
    bool unlocked = !ImgIsLocked(i);
    int pad = unlocked ? kImgPad : 0;
    int ww = dw + 2 * pad, wh = dh + 2 * pad;
    if (!g.dc) {
        HDC sdc = GetDC(NULL);
        g.dc = CreateCompatibleDC(sdc);
        ReleaseDC(NULL, sdc);
        if (!g.dc) return;
    }
    if (!g.dib || g.dibW != ww || g.dibH != wh) {
        if (g.dib) {
            SelectObject(g.dc, g.oldBmp);
            DeleteObject(g.dib);
            g.dib = NULL;
            g.bits = NULL;
        }
        void* bits = NULL;
        g.dib = CreateDib32(g.dc, ww, wh, &bits);
        if (!g.dib || !bits) {
            if (g.dib) DeleteObject(g.dib);
            g.dib = NULL;
            g.bits = NULL;
            g.dibW = g.dibH = 0;
            return;
        }
        g.bits = bits;
        g.oldBmp = SelectObject(g.dc, g.dib);
        g.dibW = ww;
        g.dibH = wh;
    }
    {
        Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)g.bits);
        Gdiplus::Graphics gfx(&target);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        if (unlocked) {   // 半透明深色背景
            Gdiplus::SolidBrush bgb(Gdiplus::Color(150, 20, 20, 20));
            gfx.FillRectangle(&bgb, 0, 0, ww, wh);
        }
        if (ImgIsPlaceholder(g)) {   // 圖片遺失 / 尚未選擇：占位框 + 提示文字
            Gdiplus::SolidBrush pb(Gdiplus::Color(215, 110, 25, 25));
            gfx.FillRectangle(&pb, pad, pad, dw, dh);
            Gdiplus::Pen pp(Gdiplus::Color(255, 255, 200, 0), 1.0f);
            gfx.DrawRectangle(&pp, pad, pad, dw - 1, dh - 1);
            std::wstring l1;
            if (g.source == 3 && !g.path.empty()) {
                std::wstring fn = ImgFileName(g.path);
                if (fn.size() > 100) fn.resize(100);
                wchar_t tb[300];
                wsprintfW(tb, T(S_IMG_MISSING), fn.c_str());
                l1 = tb;
            } else {
                l1 = T(S_IMG_NOTSET);
            }
            std::wstring text = l1 + L"\n" + T(S_IMG_MISSING2);
            Gdiplus::Font font(L"Segoe UI", 12.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::StringFormat sf;
            sf.SetAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            Gdiplus::SolidBrush tbr(Gdiplus::Color(255, 255, 255, 255));
            gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            Gdiplus::RectF rc((Gdiplus::REAL)(pad + 4), (Gdiplus::REAL)(pad + 2), (Gdiplus::REAL)(dw - 8), (Gdiplus::REAL)(dh - 4));
            gfx.DrawString(text.c_str(), -1, &font, rc, &sf, &tbr);
        } else {
            if (g.frames > 1) {
                GUID tm = Gdiplus::FrameDimensionTime;
                g.bmp->SelectActiveFrame(&tm, (UINT)g.frame);
            }
            Gdiplus::InterpolationMode im = Gdiplus::InterpolationModeHighQualityBicubic;
            int sv = ImgScaleV(g);
            if ((g.scale == 100 && sv == 100) || (g.source != 3 && g.scale % 100 == 0 && sv % 100 == 0)) im = Gdiplus::InterpolationModeNearestNeighbor;   // 整數倍：維持像素的銳利
            else if (fast) im = Gdiplus::InterpolationModeBilinear;
            gfx.SetInterpolationMode(im);
            gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            Gdiplus::ImageAttributes ia;
            ia.SetWrapMode(Gdiplus::WrapModeTileFlipXY);   // 縮放時避免邊緣出現半透明的框
            if (g.opacity < 100) {   // 不透明度：與圖片本身的 Alpha 相乘
                Gdiplus::ColorMatrix cm;
                ZeroMemory(&cm, sizeof(cm));
                for (int k = 0; k < 5; ++k) cm.m[k][k] = 1.0f;
                cm.m[3][3] = (Gdiplus::REAL)g.opacity / 100.0f;
                ia.SetColorMatrix(&cm, Gdiplus::ColorMatrixFlagsDefault, Gdiplus::ColorAdjustTypeBitmap);
            }
            // 以平行四邊形的三個頂點 (來源的左上 / 右上 / 左下) 表示旋轉與翻轉
            int xl = pad, yt = pad, xr = pad + dw, yb = pad + dh;
            Gdiplus::Point ul, ur, ll;
            switch (g.rot) {
            case 90:  ul = Gdiplus::Point(xr, yt); ur = Gdiplus::Point(xr, yb); ll = Gdiplus::Point(xl, yt); break;
            case 180: ul = Gdiplus::Point(xr, yb); ur = Gdiplus::Point(xl, yb); ll = Gdiplus::Point(xr, yt); break;
            case 270: ul = Gdiplus::Point(xl, yb); ur = Gdiplus::Point(xl, yt); ll = Gdiplus::Point(xr, yb); break;
            default:  ul = Gdiplus::Point(xl, yt); ur = Gdiplus::Point(xr, yt); ll = Gdiplus::Point(xl, yb); break;
            }
            if (g.flipH) {
                ul.X = xl + xr - ul.X;
                ur.X = xl + xr - ur.X;
                ll.X = xl + xr - ll.X;
            }
            Gdiplus::Point pts[3] = { ul, ur, ll };
            gfx.DrawImage(g.bmp, pts, 3, 0, 0, g.srcW, g.srcH, Gdiplus::UnitPixel, &ia);
        }
        if (unlocked) {   // 圖片外框 (縮放：滑鼠移到邊緣拖曳)
            Gdiplus::Pen op(Gdiplus::Color(220, 255, 255, 255), 1.0f);
            gfx.DrawRectangle(&op, pad - 1, pad - 1, dw + 1, dh + 1);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT sp = ImgScreenPos(i);
    POINT pos;
    pos.x = sp.x - pad;
    pos.y = sp.y - pad;
    SIZE size;
    size.cx = ww;
    size.cy = wh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(g.hwnd, sdc, &pos, &size, g.dc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
}

static void ImgPlaceWindow(int i) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd) return;
    int pl, pt, pr, pb;
    ImgPads(i, &pl, &pt, &pr, &pb);
    POINT p = ImgScreenPos(i);
    SetWindowPos(g.hwnd, NULL, p.x - pl, p.y - pt, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (g.source == 4 && g.noteEdit) NoteEditReposition(i);
}

// GIF：依影格的顯示時間與播放速度排下一次更新 (每次 WM_TIMER 後重新排)。隱藏 / 暫停 / 靜態圖片不使用計時器
static void ImgSchedule(int i) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd) return;
    KillTimer(g.hwnd, 1);
    if (g.source == 4) {   // 文字便利貼：每 2 秒檢查一次文字檔有沒有被改過
        if (g.shown && !g.notePath.empty()) SetTimer(g.hwnd, 1, 2000, NULL);
        return;
    }
    if (g.frames > 1 && !g.delays.empty() && g.bmp && !g.missing && !g.gifPaused && g.shown) {
        int d = g.delays[(size_t)g.frame % g.delays.size()];
        int ms = std::max(20, (int)((long long)d * 100 / std::max(10, g.gifSpeed)));
        SetTimer(g.hwnd, 1, (UINT)ms, NULL);
    }
}

static bool ImgCovered(HWND me) {
    RECT mr;
    if (!me || !GetWindowRect(me, &mr)) return false;
    DWORD gp = g_gamePid;
    int guard = 0;
    for (HWND w = GetWindow(me, GW_HWNDPREV); w && guard < 300; w = GetWindow(w, GW_HWNDPREV), ++guard) {
        if (!IsWindowVisible(w)) continue;
        RECT r, inter;
        if (!GetWindowRect(w, &r) || !IntersectRect(&inter, &mr, &r)) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (IsTaskbarClass(w) || (gp && pid == gp)) return true;
    }
    return false;
}

// 依層級由低到高重新置頂 (最後一個在最上面)
static void ImgRaiseAll() {
    int order[kImgGroups];
    ImgZOrder(order);
    for (int k = 0; k < g_imgCount; ++k) {
        ImgGroup& g = g_img[order[k]];
        if (g.hwnd && g.shown) {
            SetWindowPos(g.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            if (g.source == 4 && g.noteEdit) SetWindowPos(g.noteEdit, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   // 編輯中的輸入視窗要留在便利貼上面
        }
    }
}

// 有圖片顯示時，每 100 毫秒檢查一次有沒有被工作列 / 遊戲視窗蓋住，被蓋住才重新置頂；沒有圖片顯示就不需要計時器
static void ImgCoverTimer() {
    bool any = false;
    for (int i = 0; i < g_imgCount; ++i) {
        if (g_img[i].hwnd && g_img[i].shown) any = true;
    }
    if (!g_hWnd) return;
    if (any) SetTimer(g_hWnd, 9, 100, NULL);
    else KillTimer(g_hWnd, 9);
}

static void ImgCheckCovered() {
    for (int i = 0; i < g_imgCount; ++i) {
        if (g_img[i].hwnd && g_img[i].shown && ImgCovered(g_img[i].hwnd)) {
            ImgRaiseAll();
            return;
        }
    }
}

// 鎖定：整個視窗滑鼠穿透且不會被啟動 (不搶遊戲的焦點)；未鎖定：可以點選 / 拖曳，點選後可用方向鍵微調
static void ImgApplyStyle(int i) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(g.hwnd, GWL_EXSTYLE);
    LONG_PTR want = ex;
    bool locked = ImgIsLocked(i);
    if (!locked) g.notePass = true;
    if (locked) want |= WS_EX_NOACTIVATE;
    else want &= ~(LONG_PTR)WS_EX_NOACTIVATE;
    bool trans = locked && g.notePass;   // 鎖定時，按住 Ctrl 且滑鼠在視窗上時暫時不穿透 (右鍵選單 / 便利貼捲動)
    if (trans) want |= WS_EX_TRANSPARENT;
    else want &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (want != ex) SetWindowLongPtrW(g.hwnd, GWL_EXSTYLE, want);
}

static void ImgSetShown(int i, bool show) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd) return;
    if (show && !g.shown) {
        ImgRender(i, false);
        ShowWindow(g.hwnd, SW_SHOWNA);
        g.shown = true;
        ImgRaiseAll();
        ImgSchedule(i);
    } else if (!show && g.shown) {
        KillTimer(g.hwnd, 1);
        ShowWindow(g.hwnd, SW_HIDE);
        g.shown = false;
        NoteTipHide();
    }
    ImgCoverTimer();
    NoteHookUpdate();
}

// 這一組現在是否該顯示：總開關 + 啟用；「僅在遊戲視窗為前景時顯示」時，前景是本工具 (選單 / 設定視窗 / 圖片本身) 或工作列則維持目前狀態
static bool ImgWantShow(int i) {
    const ImgGroup& g = g_img[i];
    if (!g_imgMaster || !g.enabled) return false;
    if (!g.fgOnly) return true;
    DWORD gp = g_gamePid;
    if (!gp) return false;
    HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);
    if (fg && (fgPid == GetCurrentProcessId() || IsTaskbarClass(fg))) return g.shown;
    return fgPid == gp;
}

static void ImgUpdateVisibility() {
    for (int i = 0; i < g_imgCount; ++i) {
        ImgGroup& g = g_img[i];
        if (!g.hwnd) continue;
        bool want = ImgWantShow(i);
        if (want != g.shown) ImgSetShown(i, want);
    }
}

static void ImgDestroy(int i) {
    ImgGroup& g = g_img[i];
    NoteEditForceEnd(i);   // 便利貼編輯中：先儲存 / 詢問，再關閉視窗
    if (g.hwnd) {
        KillTimer(g.hwnd, 1);
        if (GetCapture() == g.hwnd) ReleaseCapture();
        HWND h = g.hwnd;
        g.hwnd = NULL;
        DestroyWindow(h);
    }
    g.shown = false;
    g.sbDrag = 0;
    g.notePass = true;
    g.noteHover = false;
    NoteTipHide();
    ImgFreeImage(i);
    ImgFreeDib(i);
    ImgCoverTimer();
    NoteHookUpdate();
}

struct ImgDragState {
    int idx, mode;   // mode：0 = 沒有拖曳，1 = 移動，2 = 縮放
    POINT cur0, abs0, anchor;
    int sx, sy;
    std::wstring mon;
    RECT monRc;
};
static ImgDragState g_imgDrag;

// 視窗內的位置落在哪個邊緣區域 (位元旗標)：1 = 左，2 = 右，4 = 上，8 = 下 (同時有兩個 = 四角)，0 = 在圖片上
static int ImgEdgeZone(int px, int py, int w, int h) {
    int m = 0;
    if (px < kImgPad) m |= 1;
    if (px >= w - kImgPad) m |= 2;
    if (py < kImgPad) m |= 4;
    if (py >= h - kImgPad) m |= 8;
    return m;
}

// ===========================================================================
//  文字便利貼：提示框、捲動、鎖定時的滑鼠處理、文字檔對話框、編輯用的輸入視窗
// ===========================================================================
static HWND g_noteTip = NULL;
static bool g_noteTipShown = false;
static std::wstring g_noteTipText;

static void NoteTipHide() {
    if (!g_noteTip || !g_noteTipShown) return;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 2;
    SendMessageW(g_noteTip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
    g_noteTipShown = false;
}

// 在圖示 (螢幕座標) 的下方顯示提示
static void NoteTipShow(const RECT& iconScreen, const wchar_t* text) {
    if (!g_noteTip) {
        g_noteTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                    CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, g_hWnd, NULL, g_hInst, NULL);
        if (!g_noteTip) return;
        TTTOOLINFOW ti0;
        ZeroMemory(&ti0, sizeof(ti0));
        ti0.cbSize = TTTOOLINFOW_V1_SIZE;
        ti0.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        ti0.hwnd = g_hWnd;
        ti0.uId = 2;
        ti0.lpszText = (LPWSTR)L"";
        SendMessageW(g_noteTip, TTM_ADDTOOLW, 0, (LPARAM)&ti0);
        SendMessageW(g_noteTip, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, OverlayDpi(), 96));
    }
    g_noteTipText = text;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 2;
    ti.lpszText = (LPWSTR)g_noteTipText.c_str();
    SendMessageW(g_noteTip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    HFONT f = (HFONT)SendMessageW(g_noteTip, WM_GETFONT, 0, 0);
    HDC dc = GetDC(NULL);
    HGDIOBJ oldf = f ? SelectObject(dc, f) : NULL;
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, g_noteTipText.c_str(), (int)g_noteTipText.size(), &sz);
    if (oldf) SelectObject(dc, oldf);
    ReleaseDC(NULL, dc);
    int tw = sz.cx + MulDiv(16, OverlayDpi(), 96);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT rc = iconScreen;
    GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
    int x = rc.left, y = rc.bottom + MulDiv(6, OverlayDpi(), 96);
    if (x + tw > mi.rcWork.right) x = mi.rcWork.right - tw;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    SendMessageW(g_noteTip, TTM_TRACKPOSITION, 0, MAKELPARAM(x, y));
    SendMessageW(g_noteTip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    SetWindowPos(g_noteTip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   // 編輯用的輸入視窗是後建立的最上層視窗，提示框要再抬到它上面
    g_noteTipShown = true;
}

// 文字檔對話框：開啟既有檔案 (設定頁的瀏覽)
static bool NoteBrowse(HWND owner, std::wstring& path) {
    wchar_t file[MAX_PATH * 2];
    file[0] = 0;
    if (!path.empty()) lstrcpynW(file, path.c_str(), MAX_PATH * 2);
    std::wstring filter = T(S_NOTE_FILTER);
    filter.push_back(L'\0');
    filter += L"*.txt";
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

// 文字檔對話框：儲存 (尚未選擇路徑時，按儲存圖示會跳出)
static bool NoteSaveDialog(HWND owner, std::wstring& path) {
    wchar_t file[MAX_PATH * 2];
    file[0] = 0;
    std::wstring def = std::wstring(T(S_NOTE_TITLE)) + L".txt";
    lstrcpynW(file, def.c_str(), MAX_PATH * 2);
    std::wstring filter = T(S_NOTE_FILTER);
    filter.push_back(L'\0');
    filter += L"*.txt";
    filter.push_back(L'\0');
    filter.push_back(L'\0');
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.lpstrDefExt = L"txt";
    ofn.lpstrTitle = T(S_NOTE_SAVE_TITLE);
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return false;
    path = file;
    return true;
}

// 顯示中的便利貼：文字檔被外部修改 / 刪除 / 重建時重新讀取 (編輯中不重新讀取)
static void NoteCheckFile(int i) {
    ImgGroup& g = g_img[i];
    if (g.noteEdit || g.notePath.empty() || !g.shown) return;
    FILETIME ft;
    ZeroMemory(&ft, sizeof(ft));
    ULONGLONG sz = 0;
    bool ex = NoteStatFile(g.notePath, &ft, &sz);
    bool changed;
    if (!ex) changed = (g.noteState != 2);
    else changed = (g.noteState != 0) || CompareFileTime(&ft, &g.noteMtime) != 0 || sz != g.noteSize;
    if (!changed) return;
    NoteLoadFile(i);
    NoteRender(i);
}

// ---- 捲動 ----
static void NoteScrollTo(int i, int x, int y) {
    ImgGroup& g = g_img[i];
    int maxY = NoteMaxScrollY(g.noteTotH, g.noteViewH, g.noteLineH), maxX = std::max(0, g.noteTotW - g.noteViewW);
    x = g.noteWrap ? 0 : std::max(0, std::min(maxX, x));
    y = std::max(0, std::min(maxY, y));
    if (x == g.scrollX && y == g.scrollY) return;
    g.scrollX = x;
    g.scrollY = y;
    NoteRender(i);
}

static void NoteWheel(int i, int delta, bool horiz) {
    ImgGroup& g = g_img[i];
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    if (lines == 0 || lines > 20) lines = 3;
    int step = (int)((long long)lines * std::max(1, g.noteLineH) * delta / WHEEL_DELTA);
    if (step == 0) step = delta > 0 ? 1 : -1;
    if (horiz) NoteScrollTo(i, g.scrollX - step, g.scrollY);
    else NoteScrollTo(i, g.scrollX, g.scrollY - step);
}

// 按在捲動條上：開始拖曳 (回傳 true)
static void NoteBarDrag(int i, int mpos);
static bool NoteBarPress(int i, int px, int py) {
    ImgGroup& g = g_img[i];
    POINT pt;
    pt.x = px;
    pt.y = py;
    if (!IsRectEmpty(&g.vTrack) && PtInRect(&g.vTrack, pt)) {
        g.sbOff = PtInRect(&g.vThumb, pt) ? py - g.vThumb.top : (g.vThumb.bottom - g.vThumb.top) / 2;
        g.sbDrag = 1;
        NoteBarDrag(i, py);
        return true;
    }
    if (!IsRectEmpty(&g.hTrack) && PtInRect(&g.hTrack, pt)) {
        g.sbOff = PtInRect(&g.hThumb, pt) ? px - g.hThumb.left : (g.hThumb.right - g.hThumb.left) / 2;
        g.sbDrag = 2;
        NoteBarDrag(i, px);
        return true;
    }
    return false;
}

static void NoteBarDrag(int i, int mpos) {
    ImgGroup& g = g_img[i];
    if (g.sbDrag == 1) {
        int trackH = g.vTrack.bottom - g.vTrack.top, thumbH = g.vThumb.bottom - g.vThumb.top;
        int range = trackH - thumbH, maxY = NoteMaxScrollY(g.noteTotH, g.noteViewH, g.noteLineH);
        int pos = std::max(0, std::min(range, (int)(mpos - g.sbOff - g.vTrack.top)));
        NoteScrollTo(i, g.scrollX, range > 0 ? (int)((long long)pos * maxY / range) : 0);
    } else if (g.sbDrag == 2) {
        int trackW = g.hTrack.right - g.hTrack.left, thumbW = g.hThumb.right - g.hThumb.left;
        int range = trackW - thumbW, maxX = std::max(0, g.noteTotW - g.noteViewW);
        int pos = std::max(0, std::min(range, (int)(mpos - g.sbOff - g.hTrack.left)));
        NoteScrollTo(i, range > 0 ? (int)((long long)pos * maxX / range) : 0, g.scrollY);
    }
}

