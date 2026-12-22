// ClientManager 模組：設定視窗的「暫存 / 套用 / 取消」(圖片置頂、計時工具、畫面鏡像共用)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
// 設定視窗開啟期間：畫面即時預覽，按「套用 / 確定」才寫入 ini，按「取消」回到基準值。
// C = 一組的設定 (要有只存在記憶體的 uid)，N = 最多幾組
static int g_cfgUid = 0;   // 組別識別碼的流水號

template <class C, int N>
struct CfgStage {
    bool on;          // 暫存中
    bool master;      // 基準值的總開關
    int count;        // 基準值的組數
    C base[N];        // 基準值：開啟設定視窗或上次套用時的內容 (和 ini 一致)

    // 依識別碼找基準值裡的編號；暫存期間才新增的組別回傳 -1
    int Find(int uid) const {
        for (int k = 0; k < count; ++k) {
            if (base[k].uid == uid) return k;
        }
        return -1;
    }
    // 目前第 i 組的開關要寫到 ini 的第幾組 (-1 = 還沒套用的新組別，跟著「套用」一起儲存)
    int SaveIndex(int i, int uid) const { return on ? Find(uid) : i; }

    template <class T> void Begin(const T* items, int n, bool m) {
        for (int i = 0; i < N; ++i) base[i] = items[i];
        count = n;
        master = m;
        on = true;
    }
    // 取消時：第 i 組是否需要還原
    template <class T> bool Changed(const T* items, int n, int i, bool (*same)(const C&, const C&)) const {
        bool was = i < count, is = i < n;
        return was != is || (was && (items[i].uid != base[i].uid || !same(items[i], base[i])));
    }
    // 只寫入有變更的組別，之後以目前內容作為新的基準值
    template <class T> void Commit(const T* items, int n, bool m, bool (*same)(const C&, const C&), void (*save)(int),
                                   std::wstring (*sec)(int), const wchar_t* countKey, const wchar_t* masterKey) {
        if (!on) return;
        on = false;   // 讓 save() 可以寫入
        if (m != master) SaveInt(masterKey, m ? 1 : 0);
        for (int i = 0; i < n; ++i) {
            if (i >= count || !same(items[i], base[i])) save(i);
        }
        for (int i = n; i < count; ++i) WritePrivateProfileStringW(sec(i).c_str(), NULL, NULL, g_iniPath.c_str());
        if (n != count) SaveInt(countKey, n);
        Begin(items, n, m);
    }
};
