// ClientManager 模組：自動更新的版本比較、清單解析與簽章驗證 (不碰網路與介面，可單獨測試)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  更新清單 update.txt (ASCII，由 tools\make_release.ps1 產生)：
//      ClientManager-Update 2
//      version=1.3.1
//      zip=ClientManager_v1.3.1.zip|大小|SHA-256
//      sig=ECDSA P-256 簽章 (涵蓋 sig= 之前的所有位元組)
//  Release 只需要上傳這個 zip 和 update.txt；zip 通過大小與雜湊比對後，在記憶體裡解出要更新的檔案。
//  公鑰編在程式裡 (update_key.h)，私鑰只在發布者的電腦上。
// ---------------------------------------------------------------------------
static void UpdCheckNow(bool manual);   // 實作在 update.inl
static void UpdShowDialog();
static void UpdOnMainTimer(UINT_PTR id);
static void UpdSwapAndRestart();
static void UpdCleanupStart(const wchar_t* cmdline);

enum { UD_LINE = 100, UD_NOTE, UD_WARN, UD_NOW, UD_NOTES, UD_SKIP };   // 更新確認視窗的控制項
static const int kUpdFiles = 3;
static const char* const kUpdNames[kUpdFiles] = { "ClientManager.exe", "README.txt", "ClientManager.default.ini" };
static const size_t kUpdMaxFile = 32 * 1024 * 1024;   // zip 裡單一檔案
static const size_t kUpdMaxZip = 64 * 1024 * 1024;

struct UpdManifest {
    int ver[3];
    size_t zipSize;
    unsigned char zipSha[32];
    bool has[kUpdFiles];                  // 以下兩項在解開 zip 之後填入
    unsigned char sha[kUpdFiles][32];
};

// zip 的檔名由版本決定
static std::string UpdZipName(const int v[3]) {
    char b[64];
    wsprintfA(b, "ClientManager_v%d.%d.%d.zip", v[0], v[1], v[2]);
    return b;
}

// "a.b.c"：三段、每段 1 ~ 5 位數字
static bool UpdParseVersion(const std::string& s, int v[3]) {
    size_t p = 0;
    for (int k = 0; k < 3; ++k) {
        size_t n = 0;
        int x = 0;
        while (p < s.size() && s[p] >= '0' && s[p] <= '9' && n < 5) {
            x = x * 10 + (s[p] - '0');
            ++p;
            ++n;
        }
        if (!n) return false;
        v[k] = x;
        if (k < 2) {
            if (p >= s.size() || s[p] != '.') return false;
            ++p;
        }
    }
    return p == s.size();
}

static int UpdCmpVersion(const int a[3], const int b[3]) {
    for (int k = 0; k < 3; ++k)
        if (a[k] != b[k]) return a[k] < b[k] ? -1 : 1;
    return 0;
}

static std::wstring UpdVersionText(const int v[3]) {
    wchar_t b[64];
    wsprintfW(b, L"%d.%d.%d", v[0], v[1], v[2]);
    return b;
}

static bool UpdHexDecode(const std::string& s, unsigned char* out, size_t n) {
    if (s.size() != n * 2) return false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        int d = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        if (i & 1) out[i / 2] = (unsigned char)(out[i / 2] | d);
        else out[i / 2] = (unsigned char)(d << 4);
    }
    return true;
}

static bool UpdSha256(const void* data, size_t n, unsigned char out[32]) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
              BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) >= 0 &&
              BCryptHashData(h, (PUCHAR)data, (ULONG)n, 0) >= 0 &&
              BCryptFinishHash(h, out, 32, 0) >= 0;
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

// pub = X||Y (64 位元組)，sig = r||s (64 位元組)
static bool UpdVerifySig(const unsigned char pub[64], const std::string& data, const unsigned char sig[64]) {
    unsigned char hash[32];
    if (!UpdSha256(data.data(), data.size(), hash)) return false;
    unsigned char blob[sizeof(BCRYPT_ECCKEY_BLOB) + 64];
    BCRYPT_ECCKEY_BLOB hd;
    hd.dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    hd.cbKey = 32;
    memcpy(blob, &hd, sizeof(hd));
    memcpy(blob + sizeof(hd), pub, 64);
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_KEY_HANDLE key = NULL;
    bool ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0) >= 0 &&
              BCryptImportKeyPair(alg, NULL, BCRYPT_ECCPUBLIC_BLOB, &key, blob, (ULONG)sizeof(blob), 0) >= 0 &&
              BCryptVerifySignature(key, NULL, hash, 32, (PUCHAR)sig, 64, 0) >= 0;
    if (key) BCryptDestroyKey(key);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

// 先驗簽章，通過才解析內容
static bool UpdParseManifest(const std::string& text, const unsigned char pub[64], UpdManifest& m) {
    size_t sp = text.rfind("\nsig=");
    if (sp == std::string::npos) return false;
    std::string body = text.substr(0, sp + 1), sigHex = text.substr(sp + 5);
    while (!sigHex.empty() && (sigHex.back() == '\n' || sigHex.back() == '\r')) sigHex.pop_back();
    unsigned char sig[64];
    if (!UpdHexDecode(sigHex, sig, 64) || !UpdVerifySig(pub, body, sig)) return false;

    m = UpdManifest();
    bool hasVer = false;
    std::string zipLine;
    int line = 0;
    for (size_t p = 0; p < body.size(); ++line) {
        size_t e = body.find('\n', p);
        if (e == std::string::npos) e = body.size();
        std::string l = body.substr(p, e - p);
        p = e + 1;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (line == 0) {
            if (l != "ClientManager-Update 2") return false;
        } else if (l.compare(0, 8, "version=") == 0) {
            if (hasVer || !UpdParseVersion(l.substr(8), m.ver)) return false;
            hasVer = true;
        } else if (l.compare(0, 4, "zip=") == 0) {
            if (!zipLine.empty()) return false;
            zipLine = l.substr(4);
        }
    }
    if (!hasVer) return false;
    size_t a = zipLine.find('|'), b = (a == std::string::npos) ? a : zipLine.find('|', a + 1);
    if (b == std::string::npos || zipLine.substr(0, a) != UpdZipName(m.ver)) return false;
    const std::string sz = zipLine.substr(a + 1, b - a - 1);
    if (sz.empty() || sz.size() > 9 || sz.find_first_not_of("0123456789") != std::string::npos) return false;
    m.zipSize = (size_t)atol(sz.c_str());
    return m.zipSize && m.zipSize <= kUpdMaxZip && UpdHexDecode(zipLine.substr(b + 1), m.zipSha, 32);
}

// ---- zip 解壓縮 (只支援「不壓縮」與 deflate；內容已先通過簽章清單的雜湊比對) ----
struct UpdBits {
    const unsigned char* in;
    size_t n, pos;
    unsigned buf;
    int cnt;
    bool bad;
    unsigned get(int need) {   // need <= 16
        while (cnt < need) {
            if (pos >= n) {
                bad = true;
                return 0;
            }
            buf |= (unsigned)in[pos++] << cnt;
            cnt += 8;
        }
        const unsigned v = buf & ((1u << need) - 1u);
        buf >>= need;
        cnt -= need;
        return v;
    }
};

// 霍夫曼表 (canonical code)：count[長度] = 個數，symbol = 依代碼順序排列的符號
struct UpdHuff {
    unsigned short count[16], symbol[288];
};

static bool UpdHuffBuild(UpdHuff& h, const unsigned char* len, int n) {
    for (int i = 0; i < 16; ++i) h.count[i] = 0;
    for (int i = 0; i < n; ++i) h.count[len[i]]++;
    int left = 1;
    for (int i = 1; i < 16; ++i) {
        left = left * 2 - h.count[i];
        if (left < 0) return false;   // 代碼超出範圍
    }
    unsigned short offs[16];
    offs[1] = 0;
    for (int i = 1; i < 15; ++i) offs[i + 1] = (unsigned short)(offs[i] + h.count[i]);
    for (int i = 0; i < n; ++i)
        if (len[i]) h.symbol[offs[len[i]]++] = (unsigned short)i;
    return true;
}

static int UpdHuffGet(UpdBits& b, const UpdHuff& h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; ++l) {
        code |= (int)b.get(1);
        if (b.bad) return -1;
        const int cnt = h.count[l];
        if (code - first < cnt) return h.symbol[index + (code - first)];
        index += cnt;
        first = (first + cnt) << 1;
        code <<= 1;
    }
    return -1;
}

// deflate (RFC 1951)；out 的長度必須剛好等於 expect 才算成功
static bool UpdInflate(const unsigned char* in, size_t n, std::string& out, size_t expect) {
    static const unsigned short lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const unsigned char lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const unsigned short dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    static const unsigned char dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    static const unsigned char order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    UpdBits b = { in, n, 0, 0, 0, false };
    out.clear();
    out.reserve(expect);
    for (;;) {
        const unsigned last = b.get(1), type = b.get(2);
        if (b.bad || type == 3) return false;
        if (type == 0) {   // 不壓縮的區塊
            b.buf = 0;
            b.cnt = 0;
            if (b.n - b.pos < 4) return false;
            const size_t len = (size_t)b.in[b.pos] | ((size_t)b.in[b.pos + 1] << 8), inv = (size_t)b.in[b.pos + 2] | ((size_t)b.in[b.pos + 3] << 8);
            b.pos += 4;
            if (len != (inv ^ 0xFFFF) || b.n - b.pos < len || expect - out.size() < len) return false;
            out.append((const char*)b.in + b.pos, len);
            b.pos += len;
        } else {
            UpdHuff lit, dist;
            unsigned char len[320];
            if (type == 1) {   // 固定的霍夫曼表
                int i = 0;
                while (i < 144) len[i++] = 8;
                while (i < 256) len[i++] = 9;
                while (i < 280) len[i++] = 7;
                while (i < 288) len[i++] = 8;
                if (!UpdHuffBuild(lit, len, 288)) return false;
                for (i = 0; i < 30; ++i) len[i] = 5;
                if (!UpdHuffBuild(dist, len, 30)) return false;
            } else {           // 區塊自帶的表
                const int nlit = (int)b.get(5) + 257, ndist = (int)b.get(5) + 1, ncode = (int)b.get(4) + 4;
                if (b.bad || nlit > 286 || ndist > 30) return false;
                unsigned char cl[19] = { 0 };
                for (int i = 0; i < ncode; ++i) cl[order[i]] = (unsigned char)b.get(3);
                UpdHuff code;
                if (b.bad || !UpdHuffBuild(code, cl, 19)) return false;
                int i = 0;
                while (i < nlit + ndist) {
                    const int sym = UpdHuffGet(b, code);
                    if (sym < 0) return false;
                    if (sym < 16) {
                        len[i++] = (unsigned char)sym;
                        continue;
                    }
                    unsigned char v = 0;
                    int rep = 0;
                    if (sym == 16) {
                        if (!i) return false;
                        v = len[i - 1];
                        rep = 3 + (int)b.get(2);
                    } else if (sym == 17) {
                        rep = 3 + (int)b.get(3);
                    } else {
                        rep = 11 + (int)b.get(7);
                    }
                    if (b.bad || i + rep > nlit + ndist) return false;
                    while (rep--) len[i++] = v;
                }
                if (!len[256] || !UpdHuffBuild(lit, len, nlit) || !UpdHuffBuild(dist, len + nlit, ndist)) return false;
            }
            for (;;) {
                int sym = UpdHuffGet(b, lit);
                if (sym < 0) return false;
                if (sym < 256) {
                    if (out.size() >= expect) return false;
                    out.push_back((char)sym);
                    continue;
                }
                if (sym == 256) break;
                sym -= 257;
                if (sym >= 29) return false;
                const size_t length = lbase[sym] + b.get(lext[sym]);
                const int d = UpdHuffGet(b, dist);
                if (d < 0 || d >= 30) return false;
                const size_t back = dbase[d] + b.get(dext[d]);
                if (b.bad || back > out.size() || expect - out.size() < length) return false;
                for (size_t k = 0; k < length; ++k) out.push_back(out[out.size() - back]);
            }
        }
        if (last) break;
    }
    return out.size() == expect;
}

static unsigned UpdCrc32(const std::string& d) {
    unsigned table[256];
    for (unsigned i = 0; i < 256; ++i) {
        unsigned c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        table[i] = c;
    }
    unsigned c = 0xFFFFFFFFu;
    for (size_t i = 0; i < d.size(); ++i) c = table[(c ^ (unsigned char)d[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static unsigned UpdLe16(const std::string& s, size_t p) { return (unsigned char)s[p] | ((unsigned)(unsigned char)s[p + 1] << 8); }
static unsigned UpdLe32(const std::string& s, size_t p) { return UpdLe16(s, p) | (UpdLe16(s, p + 2) << 16); }

// 取出 zip 最上層、名稱完全相符的檔案 (其他項目一律忽略，不依 zip 裡的路徑寫檔)；並比對 CRC-32
static bool UpdZipExtract(const std::string& zip, const char* name, std::string& out) {
    out.clear();
    if (zip.size() < 22) return false;
    size_t end = zip.size() - 22;
    while (UpdLe32(zip, end) != 0x06054b50u) {   // 由後往前找結尾記錄 (後面可能有註解)
        if (!end || zip.size() - end >= 22 + 65535) return false;
        --end;
    }
    const unsigned count = UpdLe16(zip, end + 10);
    size_t p = UpdLe32(zip, end + 16);
    const size_t nameLen = strlen(name);
    for (unsigned i = 0; i < count; ++i) {
        if (p > zip.size() || zip.size() - p < 46 || UpdLe32(zip, p) != 0x02014b50u) return false;
        const unsigned flags = UpdLe16(zip, p + 8), method = UpdLe16(zip, p + 10), crc = UpdLe32(zip, p + 16);
        const size_t csize = UpdLe32(zip, p + 20), usize = UpdLe32(zip, p + 24);
        const size_t fn = UpdLe16(zip, p + 28), ex = UpdLe16(zip, p + 30), cm = UpdLe16(zip, p + 32), local = UpdLe32(zip, p + 42);
        if (zip.size() - p - 46 < fn) return false;
        if (fn == nameLen && zip.compare(p + 46, fn, name) == 0) {
            if ((flags & 1) || (method != 0 && method != 8) || !usize || usize > kUpdMaxFile) return false;   // 加密或不支援的壓縮方式
            if (local > zip.size() || zip.size() - local < 30 || UpdLe32(zip, local) != 0x04034b50u) return false;
            const size_t data = local + 30 + UpdLe16(zip, local + 26) + UpdLe16(zip, local + 28);
            if (data > zip.size() || zip.size() - data < csize) return false;
            if (method == 0) {
                if (csize != usize) return false;
                out.assign(zip, data, usize);
            } else if (!UpdInflate((const unsigned char*)zip.data() + data, csize, out, usize)) {
                out.clear();
                return false;
            }
            if (UpdCrc32(out) != crc) {
                out.clear();
                return false;
            }
            return true;
        }
        p += 46 + fn + ex + cm;
    }
    return false;
}
