// ClientManager 模組：朗讀 (TTS) 的時間參數，依發音人語系帶入單位與口語格式
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// ---------------------------------------------------------------------------
//  * 只用在「朗讀」的文字；畫面上顯示的訊息仍用純數字 (TmrExpandTime)
//  * 中 / 日 / 韓帶單位；英文與其他語系是純數字
//  * 樣板裡參數後面重複寫的單位會併掉 (例如「{h} 點」)
// ---------------------------------------------------------------------------

// lang = 發音人的 LANGID (0 = 查不到)
static std::wstring TtsValue(int key, int secOfDay, int lang) {   // key：0 {H}、1 {h}、2 {M}、3 {S}、4 {AMPM}
    const int hour = secOfDay / 3600 % 24, m = secOfDay / 60 % 60, s = secOfDay % 60;
    const int pri = lang & 0x3FF;
    if (key <= 1) {
        const std::wstring n = std::to_wstring(key == 0 ? hour : ((hour % 12) ? (hour % 12) : 12));
        return n + (pri == LANG_CHINESE ? L"點" : pri == LANG_JAPANESE ? L"時" : pri == LANG_KOREAN ? L"시" : L"");
    }
    if (key == 4) {
        const bool am = hour < 12;
        if (pri == LANG_CHINESE) return am ? L"上午" : L"下午";
        if (pri == LANG_JAPANESE) return am ? L"午前" : L"午後";
        if (pri == LANG_KOREAN) return am ? L"오전" : L"오후";
        return am ? L"AM" : L"PM";
    }
    const int v = key == 2 ? m : s;
    if (key == 3 && !v) return std::wstring();
    if (pri == LANG_CHINESE) {
        static const wchar_t* const cn[10] = { L"零", L"一", L"二", L"三", L"四", L"五", L"六", L"七", L"八", L"九" };
        const wchar_t* unit = key == 2 ? L"分" : L"秒";
        if (!v) return s ? L"零分" : L"整";
        if (v < 10) return std::wstring(L"零") + cn[v] + unit;
        return std::to_wstring(v) + unit;
    }
    if (pri == LANG_JAPANESE) {
        if (key == 2 && !v && !s) return L"ちょうど";
        return std::to_wstring(v) + (key == 2 ? L"分" : L"秒");
    }
    if (pri == LANG_KOREAN) {
        if (key == 2 && !v && !s) return L"정각";
        return std::to_wstring(v) + (key == 2 ? L"분" : L"초");
    }
    return (v < 10 ? L"0" : L"") + std::to_wstring(v);
}

// 樣板只掃一次：帶入的值不會再被當成參數
static void TtsExpand(std::wstring& text, int secOfDay, int lang) {
    static const wchar_t* const keys[5] = { L"{H}", L"{h}", L"{M}", L"{S}", L"{AMPM}" };
    const int pri = lang & 0x3FF;
    auto space = [](wchar_t c) { return c == L' ' || c == L'\t' || c == 0x3000; };
    std::wstring out;
    size_t p = 0;
    while (p < text.size()) {
        int key = -1;
        size_t len = 0;
        for (int k = 0; k < 5 && key < 0; ++k) {
            len = wcslen(keys[k]);
            if (text.compare(p, len, keys[k]) == 0) key = k;
        }
        if (key < 0) {
            out += text[p++];
            continue;
        }
        p += len;
        // 參數後面重複的單位 (中間可以有空白) 一起併掉
        const wchar_t* units = L"";
        if (key < 4) {
            const int u = key < 2 ? 0 : key - 1;   // 0 時、1 分、2 秒
            if (pri == LANG_CHINESE) units = u == 0 ? L"點点" : u == 1 ? L"分" : L"秒";
            else if (pri == LANG_JAPANESE) units = u == 0 ? L"時" : u == 1 ? L"分" : L"秒";
            else if (pri == LANG_KOREAN) units = u == 0 ? L"시" : u == 1 ? L"분" : L"초";
        }
        size_t q = p;
        while (q < text.size() && space(text[q])) ++q;
        if (q < text.size() && wcschr(units, text[q]) && text[q]) p = q + 1;
        const std::wstring val = TtsValue(key, secOfDay, lang);
        if (!val.empty()) {
            out += val;
            continue;
        }
        // 空的參數：前面的空白一起拿掉 (英文連同前面的冒號)
        while (!out.empty() && space(out.back())) out.pop_back();
        if (pri != LANG_CHINESE && pri != LANG_JAPANESE && pri != LANG_KOREAN && !out.empty() && out.back() == L':') {
            out.pop_back();
            while (!out.empty() && space(out.back())) out.pop_back();
        }
        if (out.empty()) {
            while (p < text.size() && space(text[p])) ++p;
        }
    }
    text.swap(out);
}

// Attributes\Language 是十六進位的 LANGID，可能有多個 (例如 "409;9")，取第一個
static int TtsTokenLang(ISpObjectToken* tok) {
    int lang = 0;
    ISpDataKey* key = NULL;
    if (SUCCEEDED(tok->OpenKey(L"Attributes", &key)) && key) {
        LPWSTR v = NULL;
        if (SUCCEEDED(key->GetStringValue(L"Language", &v)) && v) {
            lang = (int)wcstoul(v, NULL, 16);
            CoTaskMemFree(v);
        }
        key->Release();
    }
    return lang;
}

// 發音人的 LANGID。id 空白或這台電腦沒有這個語音 = 實際會用到的系統預設發音人；查不到回傳 0
static int TtsVoiceLang(const std::wstring& id) {
    std::wstring use = id;
    for (int pass = 0; pass < 2; ++pass) {
        if (!use.empty()) {
            int lang = 0;
            ISpObjectToken* tok = NULL;
            if (SUCCEEDED(CoCreateInstance(__uuidof(SpObjectToken), NULL, CLSCTX_ALL, __uuidof(ISpObjectToken), (void**)&tok)) && tok) {
                if (SUCCEEDED(tok->SetId(NULL, use.c_str(), FALSE))) lang = TtsTokenLang(tok);
                tok->Release();
            }
            if (lang) return lang;
        }
        if (pass) break;
        use.clear();
        ISpObjectTokenCategory* cat = NULL;
        if (SUCCEEDED(CoCreateInstance(__uuidof(SpObjectTokenCategory), NULL, CLSCTX_ALL, __uuidof(ISpObjectTokenCategory), (void**)&cat)) && cat) {
            LPWSTR def = NULL;
            if (SUCCEEDED(cat->SetId(SPCAT_VOICES, FALSE)) && SUCCEEDED(cat->GetDefaultTokenId(&def)) && def) {
                use = def;
                CoTaskMemFree(def);
            }
            cat->Release();
        }
    }
    return 0;
}

// 語系預設範本用哪一欄 (kStr 的欄位：繁中、簡中、英、日、韓)
static int TtsLangColumn(int lang) {
    const int pri = lang & 0x3FF;
    if (pri == LANG_CHINESE) return (lang == 0x0804 || lang == 0x1004) ? 1 : 0;
    return pri == LANG_JAPANESE ? 3 : pri == LANG_KOREAN ? 4 : 2;
}
