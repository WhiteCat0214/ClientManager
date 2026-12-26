// ClientManager 模組：自動更新的版本比較、清單解析與簽章驗證 (不碰網路與介面，可單獨測試)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  更新清單 update.txt (ASCII，由 tools\make_release.ps1 產生)：
//      ClientManager-Update 1
//      version=1.3.1
//      file=檔名|大小|SHA-256
//      sig=ECDSA P-256 簽章 (涵蓋 sig= 之前的所有位元組)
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
static const size_t kUpdMaxFile = 32 * 1024 * 1024;

struct UpdManifest {
    int ver[3];
    bool has[kUpdFiles];
    size_t size[kUpdFiles];
    unsigned char sha[kUpdFiles][32];
};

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

// 先驗簽章，通過才解析內容。檔名只接受 kUpdNames 裡的三個，一定要有 ClientManager.exe
static bool UpdParseManifest(const std::string& text, const unsigned char pub[64], UpdManifest& m) {
    size_t sp = text.rfind("\nsig=");
    if (sp == std::string::npos) return false;
    std::string body = text.substr(0, sp + 1), sigHex = text.substr(sp + 5);
    while (!sigHex.empty() && (sigHex.back() == '\n' || sigHex.back() == '\r')) sigHex.pop_back();
    unsigned char sig[64];
    if (!UpdHexDecode(sigHex, sig, 64) || !UpdVerifySig(pub, body, sig)) return false;

    m = UpdManifest();
    bool hasVer = false;
    int line = 0;
    for (size_t p = 0; p < body.size(); ++line) {
        size_t e = body.find('\n', p);
        if (e == std::string::npos) e = body.size();
        std::string l = body.substr(p, e - p);
        p = e + 1;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (line == 0) {
            if (l != "ClientManager-Update 1") return false;
        } else if (l.compare(0, 8, "version=") == 0) {
            if (!UpdParseVersion(l.substr(8), m.ver)) return false;
            hasVer = true;
        } else if (l.compare(0, 5, "file=") == 0) {
            size_t a = l.find('|', 5), b = (a == std::string::npos) ? a : l.find('|', a + 1);
            if (b == std::string::npos) return false;
            std::string name = l.substr(5, a - 5), sz = l.substr(a + 1, b - a - 1);
            int k = 0;
            while (k < kUpdFiles && name != kUpdNames[k]) ++k;
            if (k == kUpdFiles || m.has[k] || sz.empty() || sz.size() > 9 || sz.find_first_not_of("0123456789") != std::string::npos) return false;
            m.size[k] = (size_t)atol(sz.c_str());
            if (!m.size[k] || m.size[k] > kUpdMaxFile || !UpdHexDecode(l.substr(b + 1), m.sha[k], 32)) return false;
            m.has[k] = true;
        }
    }
    return hasVer && m.has[0];
}
