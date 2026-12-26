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

static const char* const kTestPub = "7353c4adebf3c000a80c1604c2cdf6c0d1072cd18adccfb4043e35c81bb121a9eb25c5ffaab22f8f49df4ca94a9b27dd1241650fc0416aa0e9473d549aa0ffde";
static const char* const kTestManifest =
    "ClientManager-Update 1\n"
    "version=9.8.7\n"
    "file=ClientManager.exe|3|ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"
    "file=README.txt|3|ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\n"
    "sig=1975393078f72e14ea951d914ee1c6e7602af3e6dea32bc1f1f2c3180352e0c282a3970427e6a9d64f6c132a0dffca89af801c0b3189c987be875b3b78b625cc\n";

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
    CHECK(u.ver[0] == 9 && u.ver[1] == 8 && u.ver[2] == 7 && u.has[0] && u.has[1] && !u.has[2] && u.size[0] == 3 && u.size[1] == 3);
    std::string bad = m;
    bad[bad.find("version=9") + 8] = '8';   // 內容被改
    CHECK(!UpdParseManifest(bad, pub, u));
    bad = m;
    bad[bad.size() - 2] = bad[bad.size() - 2] == '0' ? '1' : '0';   // 簽章被改
    CHECK(!UpdParseManifest(bad, pub, u));
    pub[0] ^= 1;   // 不是這把公鑰
    CHECK(!UpdParseManifest(m, pub, u));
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
    DeleteFileW(path);
    printf("%d checks, %d failed\n", g_total, g_fail);
    return g_fail ? 1 : 0;
}
