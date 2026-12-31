// 純函式與暫存 / 套用 / 取消邏輯的自動化測試。執行 tests\test.bat 編譯並執行。
// 做法：直接 #include 整個程式 (單一編譯單元)，把原本的進入點改名，再用自己的 main 呼叫要測的函式。
// 不會建立任何視窗，只會在暫存資料夾寫一個測試用的 ini。
#define WinMain ClientManager_WinMain
#include "../src/ClientManager.cpp"
#undef WinMain
#include <cstdio>

static int g_fail = 0, g_total = 0;
#define CHECK(x) do { ++g_total; if (!(x)) { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static int IniInt(const wchar_t* sec, const wchar_t* key) { return (int)GetPrivateProfileIntW(sec, key, -999, g_iniPath.c_str()); }

static void TestText() {
    CHECK(TmrParseDur(L"90") == 90);
    CHECK(TmrParseDur(L"1:30") == 90);
    CHECK(TmrParseDur(L"1:00:05") == 3605);
    CHECK(TmrParseDur(L"0") == -1);
    CHECK(TmrParseDur(L"1:") == -1);
    CHECK(TmrParseDur(L"abc") == -1);
    CHECK(TmrFmtPreset(90) == L"1:30");
    CHECK(TmrFmtPreset(3605) == L"1:00:05");
    CHECK(TmrFmtCs(366125) == L"01:01:01.25");
    CHECK(TmrFmtCs(-5) == L"00:00:00.00");
    bool ok = false;
    CHECK(ParseHexColor(L" #FF8000 ", 0, &ok) == 0xFF8000 && ok);
    CHECK(ParseHexColor(L"12345", 7, &ok) == 7 && !ok);
    CHECK(Hex6(0x00A2E8) == L"00A2E8");
    CHECK(IniSec(L"Timer", 0) == L"Timer1");
    std::vector<int> o = ParseOvOrder(L"fps, cpu");
    CHECK(o.size() == OVI_COUNT && o[0] == OVI_FPS && o[1] == OVI_CPU && o[2] == OVI_RAM);
}

static void TestColor() {
    DyeLab x = { 50.0, 2.6772, -79.7751 }, y = { 50.0, 0.0, -82.7485 };   // CIEDE2000 公開測試資料第 1 組
    CHECK(fabs(DyeDeltaE2000(x, y) - 2.0425) < 0.0001);
    CHECK(DyeColorDist(0, 0x000000, 0x030400, DyeToLab(0x030400)) == 5.0);
    CHECK(DyeColorDist(1, 0x123456, 0x123456, DyeToLab(0x123456)) == 0.0);
    CHECK(DyeColorDist(2, 0x123456, 0x123456, DyeToLab(0x123456)) < 1e-9);
}

static void TestAlarm() {
    SYSTEMTIME st = {};
    st.wYear = 2026; st.wMonth = 12; st.wDay = 22; st.wHour = 10;   // 星期二 10:00
    LONGLONG now = TmrFt(st);
    TmrSetDefaults(0);
    TmrCfg c = g_tmr[0];
    c.alarmH = 11; c.alarmM = 0; c.alarmS = 0; c.alarmRepeat = 0;
    CHECK(TmrFtToStr(TmrAlarmNext(c, now)) == L"2026-12-22 11:00:00");
    c.alarmH = 9;
    CHECK(TmrFtToStr(TmrAlarmNext(c, now)) == L"2026-12-23 09:00:00");
    c.alarmRepeat = 1; c.alarmDays = 1 << 1;   // 只有星期一
    CHECK(TmrFtToStr(TmrAlarmNext(c, now)) == L"2026-12-28 09:00:00");
    c.alarmDays = 0;
    CHECK(TmrAlarmNext(c, now) == 0);
}

static void TimerThree() {
    g_tmrMaster = true;
    g_tmrCount = 3;
    for (int i = 0; i < kTmrCount; ++i) { TmrSetDefaults(i); g_tmrRun[i] = TmrRun(); }
    for (int i = 0; i < 3; ++i) { g_tmr[i].durSec = 10 * (i + 1); g_tmrRun[i].accum = i + 7; TmrSaveAll(i); }
    SaveInt(L"TimerCount", 3);
    TmrStageBegin();
}

static void TestTimerStage() {
    TimerThree();
    TmrDeleteGroup(0);
    CHECK(g_tmrCount == 2 && IniInt(L"Timer1", L"Duration") == 10);   // 預覽中不寫入
    TmrStageCancel();
    CHECK(g_tmrCount == 3 && g_tmr[0].durSec == 10 && g_tmr[2].durSec == 30);
    CHECK(g_tmrRun[1].accum == 8 && g_tmrRun[2].accum == 9);          // 沒受影響的組別照常計時

    TimerThree();
    TmrDeleteGroup(1);
    TmrStageCommit();
    CHECK(IniInt(L"Settings", L"TimerCount") == 2 && IniInt(L"Timer2", L"Duration") == 30 && IniInt(L"Timer3", L"Duration") == -999);
    g_tmrStage.on = false;

    TimerThree();
    TmrDeleteGroup(0);
    g_tmr[0].enabled = false;
    TmrPersistEnabled(0);                                             // 選單開關：寫到原本的第 2 組
    CHECK(IniInt(L"Timer2", L"Enabled") == 0 && IniInt(L"Timer1", L"Enabled") == 1);
    TmrStageCancel();
    CHECK(!g_tmr[1].enabled && g_tmr[0].enabled);
}

static void TestImageStage() {
    g_imgCount = 2;
    for (int i = 0; i < kImgGroups; ++i) ImgSetDefaults(i);
    for (int i = 0; i < 2; ++i) { g_img[i].x = 100 + i; ImgSaveAll(i); }
    ImgStageBegin();
    g_img[1].x = 500;
    ImgSaveGeom(1);
    CHECK(IniInt(L"Image2", L"X") == 101);
    ImgStageCancel();
    CHECK(g_img[1].x == 101 && !g_imgStage.on);
    ImgStageBegin();
    g_img[1].x = 500;
    ImgStageCommit();
    CHECK(IniInt(L"Image2", L"X") == 500);
    g_imgStage.on = false;
}

static void TestMirrorStage() {
    g_mirCount = 3;
    for (int i = 0; i < kMirGroups; ++i) MirSetDefaults(g_mir[i]);
    for (int i = 0; i < 3; ++i) { g_mir[i].enabled = true; MirSaveGroup(i); }
    MirStageBegin();
    for (int i = 0; i < 2; ++i) g_mir[i] = g_mir[i + 1];              // 刪除第 1 組
    g_mirCount = 2;
    g_mir[0].enabled = false;
    MirPersistEnabled(0);
    CHECK(IniInt(L"Mirror2", L"Enabled") == 0 && IniInt(L"Mirror1", L"Enabled") == 1);
    MirStageCancel();
    CHECK(g_mirCount == 3 && g_mir[0].enabled && !g_mir[1].enabled);
}

static void TestAutoStart() {
    std::wstring x = AutoStartXml(L"C:\\A&B\\ClientManager.exe", L"C:\\A&B", L"PC\\user");
    CHECK(x.find(L"<Command>C:\\A&amp;B\\ClientManager.exe</Command>") != std::wstring::npos);
    CHECK(x.find(L"<RunLevel>HighestAvailable</RunLevel>") != std::wstring::npos);
    CHECK(x.find(L"<UserId>PC\\user</UserId>") != std::wstring::npos);
}

static void TestGuard() {
    DWORD pid = 0;
    unsigned seq = 0;
    CHECK(GuardParseArgs(L"\"C:\\x\\ClientManager.exe\" /guard 1234 2", &pid, &seq) && pid == 1234 && seq == 2);
    CHECK(!GuardParseArgs(L"\"C:\\x\\ClientManager.exe\" /resume", &pid, &seq));
    CHECK(!GuardParseArgs(L"ClientManager.exe /guard abc", &pid, &seq));
    CHECK(GuardEventName(1234, 2) == L"Local\\MabinogiClientManager_Guard_1234_2");
}

static const char* const kTestPub = "755e655be2e3816b48649e9b853f48a0966df79cf224d19d2ace7a7172c9eaa60c653927d5cca56d1e2f62665037003208f46988217698f9f3cef973dd56c815";
static const char* const kTestManifest =
    "ClientManager-Update 2\n"
    "version=9.8.7\n"
    "zip=ClientManager_v9.8.7.zip|3|ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"
    "sig=56eba6018ce38a160057e67af82ab9fd9f2a1b3ed9ac87b6bd7bee84190d7256f878b664a0dc1a5b793904ca1d90b495cd8d42986d8cfd2d6226d452b83073ed\n"
;
static const char* const kTestManifestName =   // zip 檔名和版本不符
    "ClientManager-Update 2\n"
    "version=9.8.7\n"
    "zip=Other.zip|3|ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"
    "sig=2d22175d27bfed961f1dccb467c73172318d6947fd6a06e2adce92c76f6f0299d6012418538ff57db858c7c3cf17d5f292ace9d03c798a42374b81149bdfe758\n"
;
// 測試用 zip：README.txt (deflate 動態表)、default ini (deflate 固定表)、exe (不壓縮)
static const unsigned char kTestZip[] = {
    0x50,0x4b,0x03,0x04,0x14,0x00,0x00,0x00,0x08,0x00,0x6a,0x62,0x9c,0x5d,0x31,0x54,0x9c,0xc1,0xfc,0x00,
    0x00,0x00,0x6c,0x07,0x00,0x00,0x0a,0x00,0x00,0x00,0x52,0x45,0x41,0x44,0x4d,0x45,0x2e,0x74,0x78,0x74,
    0x95,0x54,0xd1,0x0a,0xc3,0x20,0x0c,0xfc,0x15,0x7f,0xcd,0x6d,0x32,0x0a,0x5a,0xc6,0x70,0xff,0x5f,0x10,
    0xc5,0x24,0x77,0xd1,0xee,0xa5,0x6e,0x6d,0xbc,0x5c,0xee,0x92,0x94,0x78,0xc6,0x77,0xfa,0x86,0x47,0xca,
    0x39,0x3c,0xf3,0x91,0xce,0x1a,0x7e,0x9f,0x57,0xac,0x69,0xfc,0xab,0x47,0x49,0xf6,0x51,0xfa,0x2d,0x19,
    0x02,0xe1,0x12,0xb2,0xbd,0xe8,0xb8,0x65,0x9b,0x52,0x1f,0x80,0x33,0x00,0x64,0xda,0x16,0xa4,0x3e,0x4c,
    0x0e,0xe3,0xb5,0xc9,0xaf,0xa2,0x49,0xcd,0x32,0xaf,0x81,0xd0,0xac,0x5b,0xa0,0x9b,0x8e,0x07,0x71,0x85,
    0xb0,0x00,0x03,0xd6,0x6e,0xdc,0xe4,0x3a,0xf3,0xf4,0x0b,0x60,0x13,0x29,0x63,0x3e,0x54,0x7a,0x85,0x69,
    0xdc,0x57,0xdf,0xd0,0x07,0x49,0x59,0xfe,0x96,0xcc,0xe6,0x55,0x28,0x6a,0x83,0x4e,0xfa,0x0b,0x23,0x67,
    0x3d,0x20,0x87,0xd6,0xd2,0x48,0x00,0x74,0x99,0xcc,0x3e,0x41,0x09,0xba,0x6a,0x70,0xdf,0x12,0xde,0x76,
    0x8b,0x2e,0x73,0xb8,0x49,0x65,0xf8,0x45,0x10,0x46,0xb2,0xd1,0xa4,0x20,0x74,0x3f,0x1c,0x68,0x84,0x21,
    0xca,0x86,0xc0,0x84,0xb0,0xd9,0x41,0x5c,0xb6,0x5c,0xa0,0x0d,0x17,0x4a,0x9b,0xe4,0xd4,0x36,0xad,0x9c,
    0xdb,0xec,0xac,0x0d,0x98,0x83,0x0e,0x79,0x77,0x39,0x70,0xab,0x1d,0x65,0x96,0x43,0xe2,0x2d,0x01,0x32,
    0x19,0x7f,0x74,0xd4,0x82,0x2c,0x5f,0x08,0xc8,0x9a,0xce,0x87,0xa5,0x40,0x77,0x12,0x59,0xba,0x32,0x1f,
    0x3d,0x78,0x27,0xdc,0xb0,0x85,0x14,0xc7,0x0c,0x1b,0xe7,0x05,0x50,0x4b,0x03,0x04,0x14,0x00,0x00,0x00,
    0x08,0x00,0x6a,0x62,0x9c,0x5d,0x18,0x48,0x2d,0x46,0x07,0x00,0x00,0x00,0x09,0x00,0x00,0x00,0x19,0x00,
    0x00,0x00,0x43,0x6c,0x69,0x65,0x6e,0x74,0x4d,0x61,0x6e,0x61,0x67,0x65,0x72,0x2e,0x64,0x65,0x66,0x61,
    0x75,0x6c,0x74,0x2e,0x69,0x6e,0x69,0x4b,0x4c,0x4a,0x4e,0x04,0x23,0x00,0x50,0x4b,0x03,0x04,0x14,0x00,
    0x00,0x00,0x00,0x00,0x6a,0x62,0x9c,0x5d,0x04,0xe6,0x9e,0xb7,0x08,0x00,0x00,0x00,0x08,0x00,0x00,0x00,
    0x11,0x00,0x00,0x00,0x43,0x6c,0x69,0x65,0x6e,0x74,0x4d,0x61,0x6e,0x61,0x67,0x65,0x72,0x2e,0x65,0x78,
    0x65,0x4d,0x5a,0x73,0x74,0x6f,0x72,0x65,0x64,0x50,0x4b,0x01,0x02,0x14,0x03,0x14,0x00,0x00,0x00,0x08,
    0x00,0x6a,0x62,0x9c,0x5d,0x31,0x54,0x9c,0xc1,0xfc,0x00,0x00,0x00,0x6c,0x07,0x00,0x00,0x0a,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x01,0x00,0x00,0x00,0x00,0x52,0x45,0x41,0x44,0x4d,
    0x45,0x2e,0x74,0x78,0x74,0x50,0x4b,0x01,0x02,0x14,0x03,0x14,0x00,0x00,0x00,0x08,0x00,0x6a,0x62,0x9c,
    0x5d,0x18,0x48,0x2d,0x46,0x07,0x00,0x00,0x00,0x09,0x00,0x00,0x00,0x19,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x80,0x01,0x24,0x01,0x00,0x00,0x43,0x6c,0x69,0x65,0x6e,0x74,0x4d,0x61,0x6e,
    0x61,0x67,0x65,0x72,0x2e,0x64,0x65,0x66,0x61,0x75,0x6c,0x74,0x2e,0x69,0x6e,0x69,0x50,0x4b,0x01,0x02,
    0x14,0x03,0x14,0x00,0x00,0x00,0x00,0x00,0x6a,0x62,0x9c,0x5d,0x04,0xe6,0x9e,0xb7,0x08,0x00,0x00,0x00,
    0x08,0x00,0x00,0x00,0x11,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x01,0x62,0x01,
    0x00,0x00,0x43,0x6c,0x69,0x65,0x6e,0x74,0x4d,0x61,0x6e,0x61,0x67,0x65,0x72,0x2e,0x65,0x78,0x65,0x50,
    0x4b,0x05,0x06,0x00,0x00,0x00,0x00,0x03,0x00,0x03,0x00,0xbe,0x00,0x00,0x00,0x99,0x01,0x00,0x00,0x00,
    0x00
};
static const unsigned kTestZipDynLen = 1900;
static const char* const kTestZipDynHead = "manager bell client update client time t";

// 測試用金鑰簽的清單 (和發布腳本相同的格式)
static void TestUpdate() {
    int a[3], b[3];
    CHECK(UpdParseVersion("1.3.0", a) && a[0] == 1 && a[1] == 3 && a[2] == 0);
    CHECK(!UpdParseVersion("1.3", a) && !UpdParseVersion("1.3.0x", a) && !UpdParseVersion("", a));
    CHECK(UpdParseVersion("1.3.0", a) && UpdParseVersion("1.10.0", b) && UpdCmpVersion(a, b) < 0 && UpdCmpVersion(b, a) > 0 && UpdCmpVersion(a, a) == 0);
    unsigned char pub[64], h[32], want[32];
    CHECK(UpdSha256("abc", 3, h) && UpdHexDecode("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", want, 32) && memcmp(h, want, 32) == 0);
    CHECK(UpdHexDecode(kTestPub, pub, 64));
    std::string m = kTestManifest;
    UpdManifest u;
    CHECK(UpdParseManifest(m, pub, u));
    CHECK(u.ver[0] == 9 && u.ver[1] == 8 && u.ver[2] == 7 && u.zipSize == 3 && memcmp(u.zipSha, want, 32) == 0);
    CHECK(!UpdParseManifest(kTestManifestName, pub, u));
    std::string bad = m;
    bad[bad.find("version=9") + 8] = '8';   // 內容被改
    CHECK(!UpdParseManifest(bad, pub, u));
    bad = m;
    bad[bad.size() - 2] = bad[bad.size() - 2] == '0' ? '1' : '0';   // 簽章被改
    CHECK(!UpdParseManifest(bad, pub, u));
    pub[0] ^= 1;   // 不是這把公鑰
    CHECK(!UpdParseManifest(m, pub, u));

    const std::string zip((const char*)kTestZip, sizeof(kTestZip));
    std::string out;
    CHECK(UpdZipExtract(zip, "README.txt", out) && out.size() == kTestZipDynLen && out.compare(0, 40, kTestZipDynHead) == 0);
    CHECK(UpdZipExtract(zip, "ClientManager.default.ini", out) && out == "abcabcabc");
    CHECK(UpdZipExtract(zip, "ClientManager.exe", out) && out == "MZstored");
    CHECK(!UpdZipExtract(zip, "missing.txt", out) && out.empty());
    CHECK(!UpdZipExtract(zip.substr(0, zip.size() - 30), "README.txt", out));   // 不完整
    std::string broken = zip;
    broken[60] ^= 0x55;   // 第一個檔案的壓縮資料被改
    CHECK(!UpdZipExtract(broken, "README.txt", out));
}

static void TestClockText() {
    std::wstring s = L"{H}|{h}|{M}|{S}";
    TmrExpandTime(s, 21 * 3600 + 5 * 60 + 8);
    CHECK(s == L"21|9|05|08");
    SYSTEMTIME st = {};
    st.wYear = 2026; st.wMonth = 1; st.wDay = 5; st.wDayOfWeek = 1; st.wHour = 9; st.wMinute = 5; st.wSecond = 8;
    std::wstring pre, core, suf;
    ClkTimeParts(4, st, pre, core, suf);
    CHECK(pre.empty() && core == L"9:05:08" && suf.empty());
    ClkTimeParts(8, st, pre, core, suf);
    CHECK(core == L"09:05:08" && suf == L"AM");
    CHECK(ClkTimeNoSec(2) == 1 && ClkTimeNoSec(4) == 3 && ClkTimeNoSec(6) == 5 && ClkTimeNoSec(8) == 7 && ClkTimeNoSec(0) == 0);
    CHECK(ClkDateText(9, st) == L"Jan 5, 2026" && ClkDateText(6, st) == L"2026年1月5日" && ClkDateText(0, st).empty());
    CHECK(ClkWeekText(3, st) == L"(週一)" && ClkWeekText(5, st) == L"(Mon)");
    TmrCfg c = g_tmr[0];
    for (int k = 0; k < kClkPresetCount; ++k) {   // 套用預設造型後，辨識回同一個造型
        ClkApplyPreset(c, k);
        CHECK(ClkPresetOf(c) == k && ClkMatchesPalette(c, c.clkColors));
    }
    CHECK(ClkFrameMaxW(200) == 20 && ClkFrameMaxW(509) == 50 && ClkFrameMaxW(9) == 1);
    CHECK(ClkFrameDefW(0) == 3 && ClkFrameDefW(1) == 8 && ClkFrameDefW(2) == 4 && ClkFrameDefW(3) == 0);
    c.clkFrame = 0;
    c.clkSize = 70;
    c.clkFrameW = 15;
    ClkClampFrame(c);
    CHECK(c.clkFrameW == 7);
    c.clkFrame = 3;
    ClkClampFrame(c);
    CHECK(c.clkFrameW == 0);
    ClkApplyColors(c, 1);
    CHECK(c.clkColors == 1 && c.clkBgC == 0x1E1E1Eu);
    c.clkTickC = 0x00FF00u;
    ClkApplyColors(c, 4);   // 自訂：保留目前的顏色
    CHECK(c.clkColors == 4 && c.clkTickC == 0x00FF00u && ClkPresetOf(c) == -1);
}

static std::wstring TtsOf(const wchar_t* tpl, int h, int m, int s, int lang) {
    std::wstring t = tpl;
    TtsExpand(t, h * 3600 + m * 60 + s, lang);
    return t;
}

static void TestTtsText() {
    CHECK(TtsOf(L"現在時間{AMPM}{h}{M}{S}", 9, 0, 0, 0x404) == L"現在時間上午9點整");
    CHECK(TtsOf(L"{H} 點 {M} 分 {S} 秒", 0, 8, 5, 0x404) == L"0點 零八分 零五秒");
    CHECK(TtsOf(L"{h}{M}{S}", 0, 0, 30, 0x804) == L"12點零分30秒");
    CHECK(TtsOf(L"It is {h}:{M}:{S} {AMPM}", 21, 5, 0, 0x409) == L"It is 9:05 PM");
    CHECK(TtsOf(L"{H}:{M}:{S}", 0, 0, 5, 0) == L"0:00:05");
    CHECK(TtsOf(L"{h} 時{M} 分{S}秒", 13, 5, 0, 0x411) == L"1時5分");
    CHECK(TtsOf(L"{AMPM}{h}{M}", 13, 0, 0, 0x411) == L"午後1時ちょうど");
    CHECK(TtsOf(L"{AMPM} {h} 시 {M} {S}입니다", 9, 0, 0, 0x412) == L"오전 9시 정각입니다");
    CHECK(TtsOf(L"{S} {M}", 9, 5, 0, 0x412) == L"5분");
}

static void TestDefaultText() {
    const int old = g_lang;
    g_lang = UL_EN;
    std::wstring v = kStr[S_TMR_DEFAULT_MSG][0];
    CHECK(DefaultRefresh(v, S_TMR_DEFAULT_MSG, NULL, true) && v == kStr[S_TMR_DEFAULT_MSG][2]);
    v.clear();
    CHECK(!DefaultRefresh(v, S_TMR_DEFAULT_MSG, NULL, true) && v.empty());
    CHECK(DefaultRefresh(v, S_TMR_DEFAULT_MSG, NULL, false) && v == kStr[S_TMR_DEFAULT_MSG][2]);
    v = L"my text";
    CHECK(!DefaultRefresh(v, S_TMR_DEFAULT_MSG, NULL, false) && v == L"my text");
    v = kStr[S_TMR_PRE_DEFAULT_MSG][0];   // 別的欄位的預設 = 自訂內容
    CHECK(!DefaultRefresh(v, S_TMR_DEFAULT_MSG, NULL, false));
    g_lang = old;
    v = kStr[S_CHM_DEF_TEXT][0];   // 中文 → 英文發音人
    CHECK(VoiceLangRefresh(v, S_CHM_DEF_TEXT, 0x404, 0x409) && v == kStr[S_CHM_DEF_TEXT][2]);
    CHECK(!VoiceLangRefresh(v, S_CHM_DEF_TEXT, 0x409, 0x809));   // 同語系
    CHECK(!VoiceLangRefresh(v, S_CHM_DEF_TEXT, 0x409, 0));       // 查不到
    v = L"my text";
    CHECK(!VoiceLangRefresh(v, S_CHM_DEF_TEXT, 0x409, 0x411) && v == L"my text");
}

int main() {
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"cmt", 0, path);
    g_iniPath = path;
    TestText();
    TestColor();
    TestAlarm();
    TestTimerStage();
    TestImageStage();
    TestMirrorStage();
    TestAutoStart();
    TestGuard();
    TestUpdate();
    TestClockText();
    TestTtsText();
    TestDefaultText();
    DeleteFileW(path);
    printf("%d checks, %d failed\n", g_total, g_fail);
    return g_fail ? 1 : 0;
}
