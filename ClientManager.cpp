// ============================================================================
//  Mabinogi Client Manager  (ClientManager.exe)
//  瑪奇 Client.exe 的通知區域管理工具：無邊框 / 鎖定視窗、CPU 限制 (BES 風格)、優先權 / 親和性。
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <timeapi.h>
#include <string>
#include <vector>
#include <map>
#include <thread>
#include <atomic>
#include <set>
#include <mutex>
#include <algorithm>
#include <cstring>
#include <intrin.h>
#include <cstdlib>
#include <cstdio>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <evntrace.h>
#include <evntcons.h>
#include <dxgi.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <tcpestats.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <objidl.h>
#include <commdlg.h>
#include <cmath>
#include <algorithm>
using std::min;   // gdiplus.h 內部使用不含 std:: 的 min / max (這裡定義了 NOMINMAX)
using std::max;
#include <gdiplus.h>
#include <mmsystem.h>   // MCI (mp3 / wav 播放)
#include <sapi.h>        // SAPI 語音朗讀 (只用 COM 介面，不需要額外的 lib)
#include <mmdeviceapi.h>   // 聲音除錯 (SoundDebug)：用 WASAPI 偵測有沒有聲音播出
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <cstdarg>
#include "version.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "pdh.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "ws2_32.lib")

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

#define WM_TRAYICON    (WM_APP + 1)
#define WM_UI_THROTTLE (WM_APP + 2)
#define WM_UI_OVERLAY  (WM_APP + 4)   // 取樣執行緒通知 UI 重繪監控視窗
#define WM_UI_REAPPLY  (WM_APP + 3)   // 限制解除後，請 UI 執行緒再套用一次優先權 / 親和性設定

enum {
    ID_TOGGLE = 1001, ID_RESET, ID_LOCK,
    ID_CPU_ENABLE, ID_CPU_ALW, ID_CPU_MIN, ID_CPU_BG,
    ID_ECO,
    ID_RESTART_CLIENT, ID_RESTART_LAUNCHER, ID_TERM, ID_EXIT, ID_SETTINGS, ID_HIDE_TASKBAR, ID_MOUSE_CLIP,
    ID_RATIO_BASE = 1100,
    ID_PRIO_CPU_BASE = 1200,   // + 等級 1..6
    ID_GPU_BASE = 1240,        // + 等級 1..6
    ID_IO_BASE = 1260,         // + 等級 1..4
    ID_SHOWTIP = 1270,
    ID_AFF_ALL = 1290, ID_AFF_P, ID_AFF_PNOHT, ID_AFF_E,
    ID_AFFCORE_BASE = 1300,    // + 邏輯核心編號 0..63
    ID_DBL_BASE = 1450,        // + 連點兩下圖示的動作 0..9
    ID_LANG_BASE = 1400,       // + 語言 0..5 (自動 / 繁中 / 簡中 / 英文 / 日文 / 韓文)
    ID_OV_ENABLE = 1500,       // 效能監控：啟用 / 鎖定位置
    ID_OV_LOCK,
    ID_OV_SETTINGS,
    ID_OV_LAST = 1599,
    ID_IMG_MASTER = 1600,      // 圖片置頂：總開關 / 設定 / 各組啟用
    ID_IMG_SETTINGS,
    ID_IMG_GROUP_BASE = 1610,  // + 組別 0..9
    ID_IMG_LAST = 1699,
    ID_TMR_MASTER = 1700,      // 倒數/計時器：總開關 / 設定 / 恢復互動
    ID_TMR_SETTINGS,
    ID_TMR_RESTORE,
    ID_TMR_GROUP_BASE = 1710,  // + 組別 0..9：啟用 / 關閉該組
    ID_TMR_LAST = 1799,
    ID_MAG_MASTER = 1800,      // 放大鏡：總開關 / 設定
    ID_MAG_SETTINGS,
    ID_MAG_LAST = 1899,
    ID_MK_MASTER = 1900,       // 滑鼠鍵：總開關 / 設定
    ID_MK_SETTINGS,
    ID_MK_LAST = 1999,
    ID_MIR_MASTER = 2000,      // 畫面鏡像：總開關 / 設定
    ID_MIR_SETTINGS,
    ID_MIR_GROUP_BASE = 2010,  // + 組別 0..9：啟用 / 關閉該組
    ID_MIR_LAST = 2099,
    ID_DYE_TOGGLE = 2100       // 染色小幫手：開啟 / 關閉視窗
};

static const int kRatios[] = { 30, 50, 70, 80, 90, 95, 98 };
static const int kRatioCount = (int)(sizeof(kRatios) / sizeof(kRatios[0]));

// ---------------------------------------------------------------------------
//  Native 函式指標
// ---------------------------------------------------------------------------
typedef LONG NtStatus;
typedef NtStatus (NTAPI* pfnNtProc)(HANDLE);
typedef NtStatus (NTAPI* pfnNtQueryInformationProcess)(HANDLE, ULONG, PVOID, ULONG, PULONG);
typedef BOOL (WINAPI* pfnSetProcessInformation)(HANDLE, int, LPVOID, DWORD);
typedef NtStatus (NTAPI* pfnNtSetInformationProcess)(HANDLE, ULONG, PVOID, ULONG);
typedef LONG (WINAPI* pfnD3dkmtSetPriority)(HANDLE, int);
typedef LONG (WINAPI* pfnD3dkmtGetPriority)(HANDLE, int*);
typedef BOOL (WINAPI* pfnSetProcessDpiAwarenessContext)(HANDLE);

struct UnicodeStr { USHORT Length; USHORT MaximumLength; PWSTR Buffer; };
struct PowerThrottleState { ULONG Version; ULONG ControlMask; ULONG StateMask; };

static pfnNtProc g_NtSuspend = NULL;
static pfnNtProc g_NtResume = NULL;
static pfnNtQueryInformationProcess g_NtQuery = NULL;
static pfnSetProcessInformation g_SetProcInfo = NULL;
static pfnNtSetInformationProcess g_NtSetInfo = NULL;
static pfnD3dkmtSetPriority g_D3dkmtSetPrio = NULL;
static pfnD3dkmtGetPriority g_D3dkmtGetPrio = NULL;

// ---------------------------------------------------------------------------
//  全域狀態
// ---------------------------------------------------------------------------
static HINSTANCE g_hInst = NULL;
static HWND g_hWnd = NULL;
static NOTIFYICONDATAW g_nid;
static HICON g_iconNormal = NULL;
static HICON g_iconBlue = NULL;
static bool g_iconNormalOwned = false;
static UINT g_wmTaskbarCreated = 0;
static HANDLE g_mutex = NULL;
static HWINEVENTHOOK g_hook1 = NULL;
static HWINEVENTHOOK g_hook2 = NULL;
static HWINEVENTHOOK g_hook3 = NULL;
static HWINEVENTHOOK g_hook4 = NULL;

static std::atomic<bool> g_cpuEnabled(false);  // CPU 限制總開關
static std::atomic<int>  g_mode(2);     // 生效條件: 1=永遠 2=最小化 (預設) 3=最小化或背景
// 以下四項「0」代表尚未設定：第一次偵測到遊戲執行時會讀取遊戲目前的值並存進設定檔，之後以設定檔的值為準
static std::atomic<int>  g_cfgCpuPrio(0);   // 1..6 = 低(Idle)/低於標準/標準/高於標準/高/即時
static std::atomic<unsigned long long> g_cfgAffMask(0);   // CPU 親和性遮罩 (bit N = 邏輯核心 N)
static std::atomic<int>  g_cfgGpuPrio(0);   // 1..6，同 CPU 優先權等級
static std::atomic<int>  g_cfgIoPrio(0);    // 1=極低 2=低 3=正常 4=高
static DWORD_PTR g_maskAll = 0, g_maskP = 0, g_maskPnoHT = 0, g_maskE = 0;   // 系統核心遮罩 / 大核 / 大核不含超執行緒 / 小核
static bool g_hybrid = false;           // 是否為大小核混合架構
static bool g_isIntel = true;           // CPU 廠牌是否為 Intel (決定顯示 Hyper-Threading 還是 SMT)
static int g_coreCount = 0;             // 邏輯核心數 (編號 0 .. N-1)
static int g_coreType[64];              // 每個邏輯核心的類型：0=未知 1=大核 2=大核超執行緒 3=小核 4=小核超執行緒 5=實體核心 6=超執行緒
static std::wstring g_topoSig;          // 目前電腦的 CPU 核心配置簽章 (設定檔換到不同 CPU 時用來判斷)
static bool g_affReset = false;         // 啟動時發現核心配置與設定檔不同，已重設親和性
static std::mutex g_loweredMtx;
static std::set<DWORD> g_lowered;       // 目前因「限制時降低優先權」而被降到低優先權的 Client 行程
struct BaseTrack { ULONGLONG since; ULONGLONG next; };
static std::map<DWORD, BaseTrack> g_base;        // 已偵測到的 Client 行程 -> 偵測時間 / 下次確認優先權與親和性的時間 (只在 UI 執行緒使用)
static std::map<HWND, POINT> g_lockPos;          // 鎖定位置時，各遊戲視窗被鎖定的左上角座標 (只在 UI 執行緒使用)
static std::atomic<DWORD> g_prioErr(0);          // 最近一次設定 CPU 優先權失敗的錯誤碼 (0 = 成功)
static bool g_throttleOn = false;                // 通知區域提示用：CPU 限制目前是否作動
static bool g_showTip = true;                    // 是否在工具提示顯示遊戲目前的優先權 / 親和性
static std::atomic<int> g_langSetting(0);        // 語言設定 (UL_*，0 = 自動)
static std::atomic<int> g_lang(1);               // 實際使用的語言 (1..5)

// ---- 效能監控 (疊加視窗) 設定與共用狀態 ----
static std::atomic<bool> g_ovEnabled(false);
static std::atomic<bool> g_ovCpu(true), g_ovCpuPct(true), g_ovCpuGhz(false);
static std::atomic<bool> g_ovRam(true), g_ovRamPct(true), g_ovRamMb(false);
static std::atomic<bool> g_ovGpu(true);
static std::atomic<bool> g_ovVram(true), g_ovVramPct(true), g_ovVramMb(false);
static std::atomic<bool> g_ovFps(true);
static std::atomic<int> g_ovLayout(0);              // 0 = 直列 (每行一項)，1 = 橫列
static std::atomic<int> g_ovLimitStyle(0);          // CPU 限制中的標示：0 = 以文字顯示 (限制中)，1 = 實心圖示，2 = 空心圖示
static std::atomic<bool> g_ovFgOnly(false);         // 只在遊戲前景時顯示 (開啟監控設定視窗期間不受影響)
static std::atomic<bool> g_ovLocked(false);         // 鎖定位置 (滑鼠穿透)
static std::atomic<bool> g_ovLockNoBg(true);        // 鎖定時無背景
static std::atomic<int> g_ovIntervalMs(1000);
static std::atomic<int> g_ovFontSize(14);           // pt
static std::atomic<int> g_ovOpacity(100);           // 整體不透明度 (%)
static std::atomic<unsigned> g_ovTextColor(0xFFFFFF);
static std::atomic<unsigned> g_ovOutlineColor(0x000000);
static std::atomic<unsigned> g_ovBgColor(0x1E1E1E);
static int g_ovX = 20, g_ovY = 20;                  // 相對所在螢幕左上角的偏移 (像素)
static std::wstring g_ovMonitor;                    // 所在螢幕的裝置名稱 (空白 = 主螢幕)
static bool g_ovDebug = false;
static std::atomic<DWORD> g_gamePid(0);             // 目前偵測到的 (第一個) Client.exe
static std::atomic<DWORD> g_fpsPid(0);
static HWND g_gameHwnd = NULL;
static HWND g_ovHwnd = NULL;
static HANDLE g_monWake = NULL;
static bool g_monDlgOpen = false;                   // 設定視窗是否開啟中 (開啟期間，監控的位置與選項要等按下「確定」才寫入 ini)
static bool g_monPreview = false;                   // 設定視窗正顯示「效能監控」頁 (固定顯示監控畫面做預覽)
static HWND g_monDlgHwnd = NULL;
static HWND g_setDlg = NULL;   // 設定視窗
static void UpdateOverlayVisibility();
static void ImgUpdateVisibility();
static void ImgLoadSettings();
static void ImgSaveMissing();
static bool g_imgMaster = false;       // 圖片置頂總開關 (不改變各組的啟用設定)
static void TmrSaveMissing();
static void MagSaveMissing();
static void MkSaveMissing();
static void MirSaveMissing();
static void MirUpdateVisibility();
static bool g_tmrMaster = false;       // 倒數/計時器總開關 (不改變各組的啟用設定)
static std::wstring g_tmrPresets = L"1:00,5:00,10:00,30:00,1:00:00";   // 預設時間按鈕 (逗號分隔，最多 5 個)
static std::atomic<bool> g_ovLatency(true);         // 顯示網路延遲
static std::atomic<int> g_ovCpuMethod(0);           // CPU 使用率算法：0 = PDH 效能計數器 (預設)，1 = CPU 週期數，2 = 行程 CPU 時間
static std::atomic<int> g_ovLatMethod(0);           // Latency 取樣方式：0 = 最近一次樣本值 (預設)，1 = 平滑往返時間
static std::atomic<int> g_dblAction(0);             // 連點兩下圖示的動作：0 = 開啟設定頁面 (預設)，1 = 切換無邊框 / 還原，2 = 啟用 / 關閉 CPU 限制，3 = 啟用 / 關閉監控，4 = 隱藏 / 顯示遊戲工作列
static int g_regrayLeft = 0;                        // 「移動」變灰的連續補強次數
static bool g_noGameDlgOpen = false;
static std::wstring g_ovSeparator;                  // 橫式的分隔文字 (空白 = 只用一個空格分隔)
static std::vector<int> g_ovOrder = { 0, 1, 2, 3, 4, 5 };   // 顯示項目的順序 (OvItem：CPU / RAM / GPU / VRAM / FPS / Latency)
static void UpdateGameHook();
static void ShowNoGameDialog();
static std::atomic<ULONGLONG> g_fastUntil(0);    // 在此時間 (GetTickCount64) 之前使用密集偵測 (重啟遊戲後)
static std::atomic<bool> g_forceRefresh(false);  // 要求 CPU 限制引擎立刻重新掃描 Client 行程
static std::atomic<int> g_limitPause(0);         // >0 時暫停 CPU 限制 (調整視窗期間)
static std::atomic<bool> g_limitActive(false);   // CPU 限制目前是否正在作動
static std::atomic<int>  g_ratio(95);   // 暫停比例 (%)
static std::atomic<bool> g_eco(true);   // 限制時同時降低優先權 + EcoQoS (預設啟用)
static std::atomic<bool> g_run(true);
static std::atomic<bool> g_restarting(false);
static bool g_borderless = false;       // 只在 UI 執行緒讀寫
static bool g_hideTaskbar = false;      // 隱藏遊戲在工作列上的按鈕 (只在 UI 執行緒讀寫)
static int g_lockStyle = 0;             // ini 的 LockStyle：0 = 鎖定時不改視窗樣式 (預設)，1 = 移除縮放邊框與最大化按鈕 (舊做法)
static ITaskbarList* g_taskbarList = NULL;
static ITaskbarList3* g_tbl3 = NULL;   // 設定視窗的工作列按鈕：右下角疊上齒輪圖示用
static HICON g_gearIcon = NULL;
static UINT g_msgTaskbarBtn = 0;       // "TaskbarButtonCreated"：工作列按鈕建立後才能設定疊加圖示
static ULONGLONG g_tbLastApply = 0;     // 上次套用的時間 (設成 0 = 下一次偵測時立刻重新套用)
static size_t g_tbSig = 0;              // 上次套用時的遊戲視窗組合
static bool g_mouseClip = false;        // 限制滑鼠移動範圍 (只在 UI 執行緒讀寫)
static bool g_mouseClipBorderless = false;   // ini 的 MouseClipBorderless：連「無邊框全視窗模式」也限制 (預設只限制全螢幕模式)
static int g_mouseClipMargin = 15;      // ini 的 MouseClipMargin：限制範圍距離遊戲畫面四邊的像素數 (沒有設定介面，直接改 ini)
static bool g_clipActive = false;       // 目前是否由本工具限制著滑鼠
static RECT g_clipRect = { 0, 0, 0, 0 };   // 本工具設定的限制範圍
static bool g_clipTimerOn = false;
static std::string g_clipDbg;           // 診斷：遊戲最後一次為前景時的判斷細節 (只在 UI 執行緒讀寫，顯示於「關於」)
static ULONGLONG g_clipDbgTick = 0;
static bool g_locked = false;

static HANDLE g_wake = NULL;            // 喚醒引擎 (前景改變、設定改變、結束)
static HANDLE g_pauseAck = NULL;        // 引擎確認已解除暫停 (手動重設事件)
static HANDLE g_timer = NULL;           // 高解析度計時器
static bool g_hiRes = false;            // 是否取得高解析度計時器 (有的話就不需要 timeBeginPeriod)
static bool g_periodOn = false;         // 引擎執行緒專用：目前是否已提高系統計時器精度
static UINT g_syncInterval = 250;       // 視窗偵測計時器間隔：忙碌時 250ms、閒置時 1000ms
static const UINT kFastMs = 250;
static const UINT kIdleMs = 1000;
static double g_qpcFreq = 1.0;
static std::thread g_engine;

static std::wstring g_iniPath;
static std::wstring g_cachedClientPath;   // 最後一次偵測到的 Client.exe 路徑 (同步存入 ClientManager.ini)
static std::wstring g_cachedArgs;         // 最後一次偵測到的啟動參數 (同步存入 ClientManager.ini)
static DWORD g_cachedPid = 0;
static std::mutex g_pathMtx;

static std::wstring GetCachedPath() {
    std::lock_guard<std::mutex> lk(g_pathMtx);
    return g_cachedClientPath;
}

static void SetCachedPath(const std::wstring& p) {
    std::lock_guard<std::mutex> lk(g_pathMtx);
    g_cachedClientPath = p;
}

static std::wstring GetCachedArgs() {
    std::lock_guard<std::mutex> lk(g_pathMtx);
    return g_cachedArgs;
}

// ---------------------------------------------------------------------------
//  小工具
// ---------------------------------------------------------------------------
static std::wstring ExeDir() {
    wchar_t p[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, p, MAX_PATH);
    std::wstring s(p, n);
    size_t k = s.find_last_of(L"\\/");
    return (k == std::wstring::npos) ? L"" : s.substr(0, k);
}

static std::wstring DirOf(const std::wstring& path) {
    size_t k = path.find_last_of(L"\\/");
    return (k == std::wstring::npos) ? L"" : path.substr(0, k);
}

static bool FileExists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// ---------------------------------------------------------------------------
//  多語系：繁體中文 / 簡體中文 / 英文 / 日文 / 韓文
// ---------------------------------------------------------------------------
enum UiLang { UL_AUTO = 0, UL_ZHTW = 1, UL_ZHCN = 2, UL_EN = 3, UL_JA = 4, UL_KO = 5 };
static const int kLangCount = 5;   // 可選的語言數 (不含自動)

enum StrId {
    S_NO_GAME,
    S_NO_GAME_PATH,
    S_NO_LAUNCHER,
    S_RESTART_FAIL,
    S_NEED_ONE_CORE,
    S_ALREADY_RUNNING,
    S_AFF_RESET,
    S_TIP_LIMITING,
    S_TIP_NOGAME,
    S_TIP_HEADER,
    S_TIP_CPU,
    S_TIP_GPU,
    S_TIP_IO,
    S_TIP_CORES,
    S_PRIO_1,
    S_PRIO_2,
    S_PRIO_3,
    S_PRIO_4,
    S_PRIO_5,
    S_PRIO_6,
    S_IO_1,
    S_IO_2,
    S_IO_3,
    S_IO_4,
    S_M_TOGGLE,
    S_M_LOCK,
    S_M_RESET,
    S_M_GAMEPRIO,
    S_M_CPUPRIO,
    S_M_CPUAFF,
    S_M_GPUPRIO,
    S_M_TIPSHOW,
    S_M_IOPRIO,
    S_AFF_ALL,
    S_AFF_P,
    S_AFF_PNOHT,
    S_AFF_NOHT,
    S_AFF_E,
    S_CORE_ITEM,
    S_CORE_P,
    S_CORE_P_HT,
    S_CORE_E,
    S_CORE_E_HT,
    S_CORE_PHYS,
    S_CORE_HT,
    S_SMT_INTEL,
    S_SMT_OTHER,
    S_M_LIMIT,
    S_M_ENABLE,
    S_M_ECO,
    S_M_COND,
    S_C_ALWAYS,
    S_C_MIN,
    S_C_BG,
    S_M_RATIO,
    S_M_RESTARTMENU,
    S_M_RESTART_CLIENT,
    S_M_RESTART_LAUNCHER,
    S_M_TERM,
    S_M_LANG,
    S_L_AUTO,
    S_OV_LIMITING,
    S_M_MON,
    S_MON_ENABLE,
    S_MON_ITEMS,
    S_MON_PCT,
    S_MON_ACTUAL_GHZ,
    S_MON_ACTUAL_MB,
    S_MON_LAYOUT,
    S_MON_VERT,
    S_MON_HORZ,
    S_MON_LOCK,
    S_MON_INTERVAL,
    S_MON_LIMITSTYLE,
    S_MON_LS_TEXT,
    S_MON_LS_SOLID,
    S_MON_LS_HOLLOW,
    S_MON_STYLE,
    S_MON_FONTSIZE,
    S_MON_OPACITY,
    S_MON_LOCKNOBG,
    S_MON_RESETPOS,
    S_DLG_COLOR_BAD,
    S_DLG_OK,
    S_DLG_CANCEL,
    S_SET_TITLE,
    S_DLG_APPLY,
    S_LBL_TEXTCOLOR,
    S_LBL_OUTLINECOLOR,
    S_LBL_BGCOLOR,
    S_MON_FGONLY_DLG,
    S_MON_EVERY_05,
    S_MON_EVERY_1,
    S_MON_EVERY_2,
    S_M_DBLCLICK,
    S_DBL_CPU,
    S_DBL_MON,
    S_DLG_RESTART_CLIENT,
    S_DLG_RESTART_LAUNCHER,
    S_DLG_CLOSE,
    S_MON_DISPLAY,
    S_MON_SEPARATOR,
    S_MON_ORDER,
    S_MON_METHOD,
    S_METHOD_CYC,
    S_METHOD_TIME,
    S_MON_DEBUG,
    S_DLG_COPY,
    S_MON_LATMETHOD,
    S_LAT_SAMPLE,
    S_LAT_SMOOTH,
    S_METHOD_EST,
    S_M_SETTINGS,
    S_ABOUT_TITLE,
    S_ABOUT_GROUP,
    S_ABOUT_TEXT,
    S_DLG_STOP_UPDATE,
    S_DLG_AUTO_UPDATE,
    S_M_HIDE_TASKBAR,
    S_M_MOUSE_CLIP,
    S_TIP_WINDOWED,
    S_TIP_FULLSCREEN,
    S_CAT_WINDOW,
    S_CAT_PRIO,
    S_CAT_CPU,
    S_CAT_OTHER,
    S_BORDERLESS,
    S_TOAST_ON,
    S_TOAST_OFF,
    S_DBL_SETTINGS,
    S_DBL_TASKBAR,
    S_G_WINDOW,
    S_G_MOUSE,
    S_G_PRIO,
    S_LOCKSTYLE,
    S_LOCKSTYLE_0,
    S_LOCKSTYLE_1,
    S_NOTE_WINDOWED,
    S_CLIP_MARGIN,
    S_CLIP_RANGE,
    S_CLIP_BL,
    S_PRIO_UNSET,
    S_M_EXIT,
    S_M_IMG,
    S_IMG_MASTER,
    S_IMG_GROUP,
    S_IMG_SETTINGS,
    S_IMG_GROUPBOX,
    S_IMG_SEL,
    S_IMG_GROUPN,
    S_IMG_ENABLE,
    S_IMG_LOCK,
    S_IMG_NAME,
    S_IMG_SRC,
    S_IMG_SRC_W,
    S_IMG_SRC_B,
    S_IMG_SRC_C,
    S_IMG_SRC_F,
    S_IMG_PATH,
    S_IMG_BROWSE,
    S_IMG_OPACITY,
    S_IMG_SCALE,
    S_IMG_W,
    S_IMG_H,
    S_IMG_FLIP,
    S_IMG_ROT,
    S_IMG_Z,
    S_IMG_FGONLY,
    S_IMG_GIFPAUSE,
    S_IMG_GIFSPEED,
    S_IMG_RESETSIZE,
    S_IMG_NOTE,
    S_IMG_MISSING,
    S_IMG_MISSING2,
    S_IMG_NOTSET,
    S_IMG_LOADFAIL,
    S_IMG_FILTER,
    S_IMG_SRC_N,
    S_NOTE_TITLE,
    S_NOTE_TIP_EDIT,
    S_NOTE_TIP_SAVE,
    S_NOTE_TIP_CANCEL,
    S_NOTE_EMPTY,
    S_NOTE_MISSING,
    S_NOTE_TOOBIG,
    S_NOTE_FILTER,
    S_NOTE_SAVE_TITLE,
    S_NOTE_SAVEFAIL,
    S_NOTE_ENCCHG,
    S_NOTE_ASK_SAVE,
    S_NOTE_ASK_DISCARD,
    S_NOTE_PATH,
    S_NOTE_BG,
    S_NOTE_FG,
    S_NOTE_FONT,
    S_NOTE_FSIZE,
    S_NOTE_WRAP,
    S_NOTE_BORDER,
    S_NOTE_BWIDTH,
    S_NOTE_BCOLOR,
    S_NOTE_BAUTO,
    S_NOTE_BS0,
    S_NOTE_BS1,
    S_NOTE_BS2,
    S_NOTE_BS3,
    S_NOTE_BS4,
    S_NOTE_BS5,
    S_NOTE_BS6,
    S_NOTE_BS7,
    S_NOTE_RESETSIZE,
    S_NOTE_RANDOM,
    S_IMG_KEEPRATIO,
    S_IMG_CTX_DISABLE,
    S_IMG_CTX_LOCK,
    S_IMG_CTX_RESET,
    S_IMG_CTX_SETTINGS,
    S_IMG_LARGE_MSG,
    S_IMG_CTX_UNLOCK,
    S_IMG_ZHINT,
    S_NOTE_TIP_OPEN,
    S_NOTE_EXTCHG,
    S_MON_SETTINGS,
    S_M_TMR,
    S_TMR_MASTER,
    S_TMR_SETTINGS,
    S_TMR_RESTORE,
    S_TMR_SEL,
    S_TMR_GROUPN,
    S_TMR_ENABLE,
    S_TMR_LOCK,
    S_TMR_NAME,
    S_TMR_MODE,
    S_TMR_MODE_CD,
    S_TMR_MODE_SW,
    S_TMR_TAG_CD,
    S_TMR_TAG_SW,
    S_TMR_DUR,
    S_TMR_H,
    S_TMR_MIN,
    S_TMR_SEC,
    S_TMR_PRESET,
    S_TMR_RUNMODE,
    S_TMR_RUN_ONCE,
    S_TMR_RUN_LOOP,
    S_TMR_REPEAT,
    S_TMR_NOTIFYEACH,
    S_TMR_PRESEC,
    S_TMR_FONT,
    S_TMR_MINI,
    S_TMR_MININOTE,
    S_TMR_TAB_BASIC,
    S_TMR_TAB_MSG,
    S_TMR_TAB_SND,
    S_TMR_MSG_TEXT,
    S_TMR_MSG_POS,
    S_TMR_POS_FOLLOW,
    S_TMR_POS_CUSTOM,
    S_TMR_POS_RESET,
    S_TMR_M_FACE,
    S_TMR_M_SIZE,
    S_TMR_M_TEXTC,
    S_TMR_M_OUTLINE,
    S_TMR_OL_NONE,
    S_TMR_OL_THIN,
    S_TMR_OL_THICK,
    S_TMR_M_BG,
    S_TMR_M_OPACITY,
    S_TMR_M_DUR,
    S_TMR_M_TEST,
    S_TMR_M_NOTE,
    S_TMR_SND_FILE,
    S_TMR_SND_FILTER,
    S_TMR_SND_TTS,
    S_TMR_VOICE,
    S_TMR_VOICE_DEF,
    S_TMR_RATE,
    S_TMR_VOL,
    S_TMR_LOOP,
    S_TMR_SND_TEST,
    S_TMR_SND_STOP,
    S_TMR_SND_NOTE,
    S_TMR_SND_FALLBACK,
    S_TMR_DEFAULT_MSG,
    S_TMR_LAP,
    S_TMR_TAB_PRE,
    S_TMR_PRE_MSG,
    S_TMR_PRE_NOTE,
    S_TMR_PRE_DEFAULT_MSG,
    S_TMR_TTS_TEXT,
    S_TMR_TEST_MSG,
    S_TMR_LAP_FINAL,
    S_TMR_LAP_COPIED,
    S_TMR_LAP_COPY,
    S_TMR_RATE_N2,
    S_TMR_RATE_N1,
    S_TMR_RATE_0,
    S_TMR_RATE_1,
    S_TMR_RATE_2,
    S_TMR_RATE_3,
    S_TMR_RATE_4,
    S_TMR_RATE_5,
    S_TMR_LAP_SHORT,
    S_TMR_LAP_LONG,
    S_TMR_PREFLASH,
    S_GRP_ADD,
    S_GRP_DEL,
    S_GRP_DEL_CONFIRM,
    S_TMR_MODE_AL,
    S_TMR_TAG_AL,
    S_TMR_ALARM_LEFT,
    S_TMR_ALARM_TIME,
    S_TMR_ALARM_REP,
    S_TMR_ALARM_ONCE,
    S_TMR_ALARM_WEEK,
    S_TMR_DAY0,
    S_TMR_DAY1,
    S_TMR_DAY2,
    S_TMR_DAY3,
    S_TMR_DAY4,
    S_TMR_DAY5,
    S_TMR_DAY6,
    S_TMR_PREMIN,
    S_TMR_ALARM_24H,
    S_TMR_BGOP,
    S_TMR_POS_RIGHT,
    S_M_MAG,
    S_MAG_MASTER,
    S_MAG_SETTINGS,
    S_MAG_G_MAIN,
    S_MAG_RANGE,
    S_MAG_ZOOM,
    S_MAG_SIZE_FMT,
    S_MAG_ALGO,
    S_MAG_ALGO_NN,
    S_MAG_ALGO_SMOOTH,
    S_MAG_GAP,
    S_MAG_FPS,
    S_MAG_G_AID,
    S_MAG_CROSS,
    S_MAG_CROSS_COLOR,
    S_MAG_CROSS_WIDTH,
    S_MAG_INFO,
    S_MAG_NOTE,
    S_MAG_AVOID,
    S_MAG_GAP_ACTUAL,
    S_MAG_RANGE_ACTUAL,
    S_MAG_G_RESULT,
    S_M_MK,
    S_MK_MASTER,
    S_MK_SETTINGS,
    S_MK_G_MAIN,
    S_MK_KEYSET,
    S_MK_SET_ARROWS,
    S_MK_SET_WASD,
    S_MK_SET_NUMPAD,
    S_MK_GAMEONLY,
    S_MK_G_HOLD,
    S_MK_HOLD_MS,
    S_MK_START,
    S_MK_ACCEL,
    S_MK_MAX,
    S_MK_CURVE,
    S_MK_CURVE_LIN,
    S_MK_CURVE_EXP,
    S_MK_G_MOD,
    S_MK_MOD_ENABLE,
    S_MK_SLOW,
    S_MK_FAST,
    S_MK_NOTE,
    S_M_MIR,
    S_MIR_MASTER,
    S_MIR_SETTINGS,
    S_MIR_G_GROUP,
    S_MIR_G_SRC,
    S_MIR_G_DST,
    S_MIR_G_UPD,
    S_MIR_W,
    S_MIR_H,
    S_MIR_SCALE_MODE,
    S_MIR_SM_FIXED,
    S_MIR_SM_PROP,
    S_MIR_EDIT,
    S_MIR_TOPMOST,
    S_MIR_THROUGH,
    S_MIR_BORDER,
    S_MIR_ONLYCHG,
    S_MIR_INFO_FMT,
    S_MIR_REF_FMT,
    S_MIR_REF_NONE,
    S_MIR_EXCL_STATUS,
    S_MIR_EXCL_TOAST,
    S_MIR_NOTE,
    S_MIR_EDIT_TITLE,
    S_MIR_EDIT_HINT,
    S_MIR_EDIT_SAVE,
    S_MIR_FRAME_SRC,
    S_MIR_FRAME_DST,
    S_MIR_EDIT_PREVIEW,
    S_M_MKX,
    S_MKX_G_INPUT,
    S_MKX_INTERCEPT,
    S_MKX_SIM,
    S_MKX_LOOSE,
    S_MKX_MOVE,
    S_MKX_MOVE_0,
    S_MKX_MOVE_1,
    S_MKX_G_DIAG,
    S_MKX_DEBUG,
    S_MKX_NOTE,
    S_DBL_IMG,
    S_DBL_TMR,
    S_DBL_MAG,
    S_DBL_MK,
    S_DBL_MIR,
    S_MK_ADV,
    S_MKX_BACK,
    S_MAG_PICK,
    S_MAG_PICK_TITLE,
    S_M_DYE,
    S_DBL_DYE,
    S_DYE_TITLE,
    S_DYE_TARGET,
    S_DYE_TYPELBL,
    S_DYE_COLORCODE,
    S_DYE_PICK,
    S_DYE_TYPE5,
    S_DYE_TYPE1,
    S_DYE_MODE0,
    S_DYE_MODE1,
    S_DYE_MODE2,
    S_DYE_SELMODE,
    S_DYE_FAVTITLE,
    S_DYE_HISTTITLE,
    S_DYE_NONE,
    S_DYE_TRASHTIP,
    S_DYE_TIP_SWATCH,
    S_DYE_TIP_MODE0,
    S_DYE_TIP_MODE1,
    S_DYE_TIP_MODE2,
    S_DYE_TIP_ALGO0,
    S_DYE_TIP_ALGO1,
    S_DYE_TIP_ALGO2,
    S_DYE_TIP_NEAR0,
    S_DYE_TIP_NEAR1,
    S_DYE_TIP_NEAR2,
    S_DYE_CURTITLE,
    S_DYE_STATUSBOX,
    S_DYE_NEARSET,
    S_DYE_NORMALSET,
    S_DYE_NEAR0,
    S_DYE_NEAR1,
    S_DYE_NEAR2,
    S_DYE_ALGO0,
    S_DYE_ALGO1,
    S_DYE_ALGO2,
    S_DYE_NEARDIST,
    S_DYE_AUTOSET,
    S_DYE_AUTOCLICK,
    S_DYE_PARTSEL,
    S_DYE_NEED,
    S_DYE_NEEDFMT,
    S_DYE_TRYSEL,
    S_DYE_UNLIM,
    S_DYE_START,
    S_DYE_PREV,
    S_DYE_NEXT,
    S_DYE_STOP,
    S_DYE_G_KEYS, S_DYE_KEYNOTE, S_DYE_KEYRESET, S_DYE_KEYDUP, S_DYE_SETTIP, S_DYE_HIDDEN, S_DYE_HIDDENTIP,
    S_DYE_GEORESET, S_DYE_G_BTNS, S_DYEED_TITLE, S_DYEED_HINT, S_DYEED_FIND, S_DYEED_LBLPAL, S_DYEED_LBLPART, S_DYEED_LBLSEL, S_DYEED_CONFIRM,
    S_DYE_BLOCK, S_DYE_G_MOVE, S_DYE_MOVE, S_DYE_G_PART, S_DYE_G_SEL, S_DYE_PX0, S_DYE_PX1, S_DYE_PY0, S_DYE_PDY,
    S_DYE_READY,
    S_DYE_BUSY,
    S_DYE_E_NOGAME,
    S_DYE_E_MIN,
    S_DYE_E_EXCL,
    S_DYE_E_CAP,
    S_DYE_E_NOWHEEL,
    S_DYE_E_COVER,
    S_DYE_E_NOMARK,
    S_DYE_E_EXPIRED,
    S_DYE_E_FEWMARK,
    S_DYE_E_NOHIT,
    S_DYE_E_NOSTATE,
    S_DYE_E_PART,
    S_DYE_E_TRY,
    S_DYE_FOUND,
    S_DYE_FOUND_DIST,
    S_DYE_VERIFY_OK,
    S_DYE_VERIFY_BAD,
    S_DYE_VERIFY_NA,
    S_DYE_CLICKED,
    S_DYE_AUTO_TRY,
    S_DYE_AUTO_DONE,
    S_DYE_AUTO_FOUND,
    S_DYE_STOPPED,
    S_DYE_STOPPED_N,
    S_NOTE_GROUP,
    S_NOTE_IMMEDIATE,
    S__COUNT
};

static const wchar_t* const kStr[S__COUNT][5] = {
    { L"找不到執行中的遊戲 (Client.exe)！\n需先手動執行一次遊戲，才能使用此功能。", L"找不到正在运行的游戏 (Client.exe)！\n需要先手动运行一次游戏，才能使用此功能。", L"No running game (Client.exe) found!\nStart the game manually at least once before using this feature.", L"実行中のゲーム (Client.exe) が見つかりません。\nこの機能を使うには、先に一度ゲームを手動で起動してください。", L"실행 중인 게임 (Client.exe)을 찾을 수 없습니다!\n이 기능을 사용하려면 먼저 게임을 한 번 직접 실행해 주세요." },   // NO_GAME
    { L"找不到執行中的遊戲 (Client.exe)！\n需先手動執行一次遊戲，工具才能記住遊戲路徑。", L"找不到正在运行的游戏 (Client.exe)！\n需要先手动运行一次游戏，工具才能记住游戏路径。", L"No running game (Client.exe) found!\nStart the game manually once so the tool can remember its path.", L"実行中のゲーム (Client.exe) が見つかりません。\n一度ゲームを手動で起動して、パスを記憶させてください。", L"실행 중인 게임 (Client.exe)을 찾을 수 없습니다!\n도구가 게임 경로를 기억할 수 있도록 게임을 한 번 직접 실행해 주세요." },   // NO_GAME_PATH
    { L"找不到同目錄下的遊戲啟動器 (Mabinogi.exe)！\n需先手動執行遊戲一次，或確認遊戲資料夾是否完整。", L"找不到同目录下的游戏启动器 (Mabinogi.exe)！\n需要先手动运行一次游戏，或确认游戏文件夹是否完整。", L"Game launcher (Mabinogi.exe) not found in the same folder!\nStart the game manually once, or check that the game folder is intact.", L"同じフォルダーにゲームランチャー (Mabinogi.exe) が見つかりません。\n一度ゲームを手動で起動するか、ゲームフォルダーを確認してください。", L"같은 폴더에서 게임 런처 (Mabinogi.exe)를 찾을 수 없습니다!\n게임을 한 번 직접 실행하거나 게임 폴더가 온전한지 확인해 주세요." },   // NO_LAUNCHER
    { L"重啟遊戲失敗 (錯誤碼 %lu)", L"重启游戏失败 (错误码 %lu)", L"Failed to restart the game (error code %lu)", L"ゲームの再起動に失敗しました (エラーコード %lu)", L"게임 재시작에 실패했습니다 (오류 코드 %lu)" },   // RESTART_FAIL
    { L"至少需要選擇一個核心！", L"至少需要选择一个核心！", L"At least one core must be selected!", L"少なくとも 1 つのコアを選択してください。", L"코어를 하나 이상 선택해야 합니다!" },   // NEED_ONE_CORE
    { L"Mabinogi Client Manager 已經在背景執行中！", L"Mabinogi Client Manager 已经在后台运行！", L"Mabinogi Client Manager is already running in the background!", L"Mabinogi Client Manager は既にバックグラウンドで実行中です。", L"Mabinogi Client Manager가 이미 백그라운드에서 실행 중입니다!" },   // ALREADY_RUNNING
    { L"偵測到 CPU 核心配置與設定檔記錄的不同 (可能更換了電腦或 CPU)，\n已重設 CPU 親和性，將在遊戲啟動時重新讀取遊戲目前的設定。", L"检测到 CPU 核心配置与配置文件记录的不同 (可能更换了电脑或 CPU)，\n已重置 CPU 亲和性，将在游戏启动时重新读取游戏当前的设置。", L"The CPU core layout differs from the one saved in the settings file (the PC or CPU may have changed).\nCPU affinity has been reset and will be re-read from the game the next time it starts.", L"CPU のコア構成が設定ファイルの記録と異なります (PC または CPU が変更された可能性があります)。\nCPU アフィニティをリセットしました。次回ゲーム起動時に現在の設定を読み込みます。", L"CPU 코어 구성이 설정 파일에 기록된 것과 다릅니다 (PC 또는 CPU가 바뀌었을 수 있습니다).\nCPU 선호도(Affinity)를 초기화했으며, 다음에 게임이 시작될 때 게임의 현재 설정을 다시 읽어 옵니다." },   // AFF_RESET
    { L" (限制中)", L" (限制中)", L" (Limiting)", L" (制限中)", L" (제한 중)" },   // TIP_LIMITING
    { L"遊戲未執行", L"游戏未运行", L"Game not running", L"ゲーム未実行", L"게임 실행 안 됨" },   // TIP_NOGAME
    { L"目前的遊戲優先權 / 親和性", L"当前的游戏优先级 / 亲和性", L"Current game priority / affinity", L"現在のゲームの優先度 / アフィニティ", L"현재 게임 우선순위 / 선호도" },   // TIP_HEADER
    { L"CPU: %s", L"CPU: %s", L"CPU: %s", L"CPU: %s", L"CPU: %s" },   // TIP_CPU
    { L"GPU: %s", L"GPU: %s", L"GPU: %s", L"GPU: %s", L"GPU: %s" },   // TIP_GPU
    { L"I/O: %s", L"I/O: %s", L"I/O: %s", L"I/O: %s", L"I/O: %s" },   // TIP_IO
    { L"核心: %s", L"核心: %s", L"Cores: %s", L"コア: %s", L"코어: %s" },   // TIP_CORES
    { L"低 (Idle)", L"低 (Idle)", L"Idle", L"低 (Idle)", L"낮음 (Idle)" },   // PRIO_1
    { L"低於標準", L"低于标准", L"Below normal", L"通常以下", L"보통 이하" },   // PRIO_2
    { L"標準", L"标准", L"Normal", L"通常", L"보통" },   // PRIO_3
    { L"高於標準", L"高于标准", L"Above normal", L"通常以上", L"보통 이상" },   // PRIO_4
    { L"高", L"高", L"High", L"高", L"높음" },   // PRIO_5
    { L"即時 (Realtime)", L"实时 (Realtime)", L"Realtime", L"リアルタイム (Realtime)", L"실시간 (Realtime)" },   // PRIO_6
    { L"極低", L"极低", L"Very low", L"非常に低い", L"매우 낮음" },   // IO_1
    { L"低", L"低", L"Low", L"低", L"낮음" },   // IO_2
    { L"正常", L"正常", L"Normal", L"通常", L"보통" },   // IO_3
    { L"高", L"高", L"High", L"高", L"높음" },   // IO_4
    { L"切換無邊框 / 還原", L"切换无边框 / 还原", L"Toggle borderless / restore", L"ボーダーレス切替 / 元に戻す", L"테두리 없음 전환 / 복원" },   // M_TOGGLE
    { L"鎖定視窗大小及位置", L"锁定窗口大小及位置", L"Lock window size and position", L"ウィンドウのサイズと位置を固定", L"창 크기 및 위치 고정" },   // M_LOCK
    { L"重置視窗大小和位置", L"重置窗口大小和位置", L"Reset window size and position", L"ウィンドウのサイズと位置をリセット", L"창 크기 및 위치 초기화" },   // M_RESET
    { L"遊戲優先權 / 親和性", L"游戏优先级 / 亲和性", L"Game priority / affinity", L"ゲームの優先度 / アフィニティ", L"게임 우선순위 / 선호도" },   // M_GAMEPRIO
    { L"CPU優先權", L"CPU优先级", L"CPU priority", L"CPU 優先度", L"CPU 우선순위" },   // M_CPUPRIO
    { L"CPU親和性", L"CPU亲和性", L"CPU affinity", L"CPU アフィニティ", L"CPU 선호도" },   // M_CPUAFF
    { L"GPU優先權", L"GPU优先级", L"GPU priority", L"GPU 優先度", L"GPU 우선순위" },   // M_GPUPRIO
    { L"於工具提示顯示目前狀態", L"在工具提示中显示当前状态", L"Show current status in tooltip", L"ツールチップに現在の状態を表示", L"툴팁에 현재 상태 표시" },   // M_TIPSHOW
    { L"I/O優先權", L"I/O优先级", L"I/O priority", L"I/O 優先度", L"I/O 우선순위" },   // M_IOPRIO
    { L"全選", L"全选", L"Select all", L"すべて選択", L"모두 선택" },   // AFF_ALL
    { L"僅大核 (P-core)", L"仅大核 (P-core)", L"P-cores only", L"P コアのみ", L"P 코어만" },   // AFF_P
    { L"僅大核 (P-core) 不含%s", L"仅大核 (P-core) 不含%s", L"P-cores only (no %s)", L"P コアのみ (%s なし)", L"P 코어만 (%s 제외)" },   // AFF_PNOHT
    { L"僅實體核心 (不含%s)", L"仅物理核心 (不含%s)", L"Physical cores only (no %s)", L"物理コアのみ (%s なし)", L"물리 코어만 (%s 제외)" },   // AFF_NOHT
    { L"僅小核 (E-core)", L"仅小核 (E-core)", L"E-cores only", L"E コアのみ", L"E 코어만" },   // AFF_E
    { L"核心 %d %s", L"核心 %d %s", L"Core %d %s", L"コア %d %s", L"코어 %d %s" },   // CORE_ITEM
    { L"(大核 P-core)", L"(大核 P-core)", L"(P-core)", L"(P コア)", L"(P 코어)" },   // CORE_P
    { L"(大核 P-core) %s", L"(大核 P-core) %s", L"(P-core) %s", L"(P コア) %s", L"(P 코어) %s" },   // CORE_P_HT
    { L"(小核 E-core)", L"(小核 E-core)", L"(E-core)", L"(E コア)", L"(E 코어)" },   // CORE_E
    { L"(小核 E-core) %s", L"(小核 E-core) %s", L"(E-core) %s", L"(E コア) %s", L"(E 코어) %s" },   // CORE_E_HT
    { L"(實體核心)", L"(物理核心)", L"(Physical core)", L"(物理コア)", L"(물리 코어)" },   // CORE_PHYS
    { L"(%s)", L"(%s)", L"(%s)", L"(%s)", L"(%s)" },   // CORE_HT
    { L"超執行緒", L"超线程", L"Hyper-Threading", L"ハイパースレッディング", L"하이퍼스레딩" },   // SMT_INTEL
    { L"超執行緒", L"超线程", L"SMT", L"SMT", L"SMT" },   // SMT_OTHER
    { L"限制CPU使用率", L"限制CPU使用率", L"Limit CPU usage", L"CPU 使用率を制限", L"CPU 사용률 제한" },   // M_LIMIT
    { L"啟用CPU限制", L"启用CPU限制", L"Enable CPU limit", L"CPU 制限を有効にする", L"CPU 제한 사용" },   // M_ENABLE
    { L"限制時同時降低優先權 / 節能模式", L"限制时同时降低优先级 / 节能模式", L"Lower priority / efficiency mode while limiting", L"制限中は優先度を下げる / 省電力モード", L"제한 중 우선순위 낮춤 / 효율 모드" },   // M_ECO
    { L"生效條件", L"生效条件", L"When to apply", L"適用条件", L"적용 조건" },   // M_COND
    { L"永遠限制 CPU 使用率", L"始终限制 CPU 使用率", L"Always limit CPU usage", L"常に CPU 使用率を制限", L"항상 CPU 사용률 제한" },   // C_ALWAYS
    { L"僅在視窗最小化時生效", L"仅在窗口最小化时生效", L"Only when the window is minimized", L"ウィンドウ最小化時のみ", L"창이 최소화되었을 때만" },   // C_MIN
    { L"僅在視窗最小化或於背景執行時生效", L"仅在窗口最小化或在后台运行时生效", L"Only when minimized or in the background", L"最小化またはバックグラウンド時のみ", L"최소화되었거나 백그라운드일 때만" },   // C_BG
    { L"限制比例", L"限制比例", L"Limit ratio", L"制限割合", L"제한 비율" },   // M_RATIO
    { L"強制重啟 / 結束遊戲", L"强制重启 / 结束游戏", L"Force restart / quit game", L"ゲームの強制再起動 / 終了", L"게임 강제 재시작 / 종료" },   // M_RESTARTMENU
    { L"重啟遊戲 (Client.exe)", L"重启游戏 (Client.exe)", L"Restart game (Client.exe)", L"ゲームを再起動 (Client.exe)", L"게임 재시작 (Client.exe)" },   // M_RESTART_CLIENT
    { L"重啟遊戲 (Mabinogi.exe)", L"重启游戏 (Mabinogi.exe)", L"Restart game (Mabinogi.exe)", L"ゲームを再起動 (Mabinogi.exe)", L"게임 재시작 (Mabinogi.exe)" },   // M_RESTART_LAUNCHER
    { L"強制結束遊戲", L"强制结束游戏", L"Force quit game", L"ゲームを強制終了", L"게임 강제 종료" },   // M_TERM
    { L"語言", L"语言", L"Language", L"言語", L"언어" },   // M_LANG
    { L"自動選擇", L"自动选择", L"Auto", L"自動選択", L"자동 선택" },   // L_AUTO
    { L"(限制中)", L"(限制中)", L"(Limited)", L"(制限中)", L"(제한됨)" },   // OV_LIMITING
    { L"效能監控", L"性能监控", L"Performance monitor", L"パフォーマンスモニター", L"성능 모니터" },   // M_MON
    { L"啟用監控", L"启用监控", L"Enable monitor", L"モニターを有効にする", L"모니터 사용" },   // MON_ENABLE
    { L"顯示項目", L"显示项目", L"Items", L"表示項目", L"표시 항목" },   // MON_ITEMS
    { L"比例", L"比例", L"Percentage", L"割合", L"비율" },   // MON_PCT
    { L"實際值 (GHz)", L"实际值 (GHz)", L"Actual value (GHz)", L"実測値 (GHz)", L"실제 값 (GHz)" },   // MON_ACTUAL_GHZ
    { L"實際值 (MB)", L"实际值 (MB)", L"Actual value (MB)", L"実測値 (MB)", L"실제 값 (MB)" },   // MON_ACTUAL_MB
    { L"排列方式", L"排列方式", L"Layout", L"レイアウト", L"배치 방식" },   // MON_LAYOUT
    { L"直式 (每行一項)", L"竖式 (每行一项)", L"Vertical (one item per line)", L"縦 (1 行に 1 項目)", L"세로 (한 줄에 한 항목)" },   // MON_VERT
    { L"橫式 (以文字分隔)", L"横式 (以文字分隔)", L"Horizontal (separated by text)", L"横 (文字で区切る)", L"가로 (문자로 구분)" },   // MON_HORZ
    { L"鎖定位置 (滑鼠穿透)", L"锁定位置 (鼠标穿透)", L"Lock position (click-through)", L"位置を固定 (クリックを透過)", L"위치 고정 (클릭 통과)" },   // MON_LOCK
    { L"更新頻率", L"更新频率", L"Update interval", L"更新間隔", L"갱신 주기" },   // MON_INTERVAL
    { L"CPU 限制樣式", L"CPU 限制样式", L"CPU limit style", L"CPU 制限の表示", L"CPU 제한 표시" },   // MON_LIMITSTYLE
    { L"以文字顯示", L"以文字显示", L"Text", L"文字で表示", L"텍스트로 표시" },   // MON_LS_TEXT
    { L"實心圖示", L"实心图标", L"Solid icon", L"塗りつぶしアイコン", L"채운 아이콘" },   // MON_LS_SOLID
    { L"空心圖示", L"空心图标", L"Outline icon", L"輪郭アイコン", L"윤곽 아이콘" },   // MON_LS_HOLLOW
    { L"外觀", L"外观", L"Appearance", L"外観", L"모양" },   // MON_STYLE
    { L"字體大小", L"字体大小", L"Font size", L"フォントサイズ", L"글꼴 크기" },   // MON_FONTSIZE
    { L"不透明度", L"不透明度", L"Opacity", L"不透明度", L"불투명도" },   // MON_OPACITY
    { L"鎖定時無背景", L"锁定时无背景", L"No background when locked", L"固定時は背景なし", L"고정 시 배경 없음" },   // MON_LOCKNOBG
    { L"重置位置", L"重置位置", L"Reset position", L"位置をリセット", L"위치 초기화" },   // MON_RESETPOS
    { L"色碼格式不正確，請輸入 6 位數的 HEX (0-9、A-F)。", L"色码格式不正确，请输入 6 位 HEX (0-9、A-F)。", L"Invalid color code. Enter 6 hex digits (0-9, A-F).", L"カラーコードの形式が正しくありません。16 進数 6 桁 (0-9, A-F) で入力してください。", L"색상 코드 형식이 올바르지 않습니다. 6자리 HEX (0-9, A-F)를 입력해 주세요." },   // DLG_COLOR_BAD
    { L"確定", L"确定", L"OK", L"OK", L"확인" },   // DLG_OK
    { L"取消", L"取消", L"Cancel", L"キャンセル", L"취소" },   // DLG_CANCEL
    { L"設定", L"设置", L"Settings", L"設定", L"설정" },   // SET_TITLE
    { L"套用", L"应用", L"Apply", L"適用", L"적용" },   // DLG_APPLY
    { L"字體顏色", L"字体颜色", L"Text color", L"文字の色", L"글꼴 색" },   // LBL_TEXTCOLOR
    { L"文字外框顏色", L"文字外框颜色", L"Text outline color", L"文字の縁取りの色", L"글자 외곽선 색" },   // LBL_OUTLINECOLOR
    { L"背景顏色", L"背景颜色", L"Background color", L"背景色", L"배경색" },   // LBL_BGCOLOR
    { L"只在遊戲前景時顯示 (僅在設定視窗關閉後生效)", L"仅在游戏前台时显示 (仅在设置窗口关闭后生效)", L"Show only when the game is in the foreground (takes effect after this window is closed)", L"ゲームが前面のときのみ表示 (この画面を閉じた後に有効)", L"게임이 전면일 때만 표시 (이 창을 닫은 후 적용)" },   // MON_FGONLY_DLG
    { L"每 0.5 秒", L"每 0.5 秒", L"Every 0.5 s", L"0.5 秒ごと", L"0.5초마다" },   // MON_EVERY_05
    { L"每 1 秒", L"每 1 秒", L"Every 1 s", L"1 秒ごと", L"1초마다" },   // MON_EVERY_1
    { L"每 2 秒", L"每 2 秒", L"Every 2 s", L"2 秒ごと", L"2초마다" },   // MON_EVERY_2
    { L"連點兩下圖示的動作", L"双击图标的动作", L"Double-click action", L"ダブルクリックの動作", L"아이콘 두 번 클릭 동작" },   // M_DBLCLICK
    { L"啟用 / 關閉CPU限制", L"启用 / 关闭CPU限制", L"Enable / disable CPU limit", L"CPU 制限の有効 / 無効を切り替え", L"CPU 제한 켜기 / 끄기" },   // DBL_CPU
    { L"啟用 / 關閉效能監控", L"启用 / 关闭性能监控", L"Enable / disable performance monitor", L"パフォーマンスモニターの有効 / 無効を切り替え", L"성능 모니터 켜기 / 끄기" },   // DBL_MON
    { L"重啟 Client.exe", L"重启 Client.exe", L"Restart Client.exe", L"Client.exe を再起動", L"Client.exe 재시작" },   // DLG_RESTART_CLIENT
    { L"重啟 Mabinogi.exe", L"重启 Mabinogi.exe", L"Restart Mabinogi.exe", L"Mabinogi.exe を再起動", L"Mabinogi.exe 재시작" },   // DLG_RESTART_LAUNCHER
    { L"關閉", L"关闭", L"Close", L"閉じる", L"닫기" },   // DLG_CLOSE
    { L"顯示設定", L"显示设置", L"Display settings", L"表示設定", L"표시 설정" },   // MON_DISPLAY
    { L"分隔文字", L"分隔文字", L"Separator", L"区切り文字", L"구분 문자" },   // MON_SEPARATOR
    { L"顯示順序 (拖曳排序)", L"显示顺序 (拖动排序)", L"Order (drag to sort)", L"表示順序 (ドラッグ)", L"표시 순서 (끌어서 정렬)" },   // MON_ORDER
    { L"CPU 使用率算法", L"CPU 使用率算法", L"CPU usage method", L"CPU 使用率の算出方法", L"CPU 사용률 계산 방식" },   // MON_METHOD
    { L"週期法 (CPU 週期數)", L"周期法 (CPU 周期数)", L"Cycle count", L"サイクル数", L"주기 방식 (CPU 사이클 수)" },   // METHOD_CYC
    { L"時間法 (行程 CPU 時間)", L"时间法 (进程 CPU 时间)", L"Process CPU time", L"プロセス CPU 時間", L"시간 방식 (프로세스 CPU 시간)" },   // METHOD_TIME
    { L"診斷記錄", L"诊断记录", L"Diagnostic log", L"診断ログ", L"진단 기록" },   // MON_DEBUG
    { L"複製", L"复制", L"Copy", L"コピー", L"복사" },   // DLG_COPY
    { L"Latency 取樣方式", L"Latency 取样方式", L"Latency sampling", L"Latency の取得方法", L"Latency 샘플링 방식" },   // MON_LATMETHOD
    { L"最近一次樣本值 (預設)", L"最近一次样本值 (默认)", L"Latest sample (default)", L"最新のサンプル値 (既定)", L"최근 샘플 값 (기본값)" },   // LAT_SAMPLE
    { L"平滑往返時間", L"平滑往返时间", L"Smoothed round-trip time", L"平滑化した往復時間", L"평활화된 왕복 시간" },   // LAT_SMOOTH
    { L"估算 (行程時間 × 系統 Utility/Time)", L"估算 (进程时间 × 系统 Utility/Time)", L"Estimate (process time x system utility/time)", L"推定 (プロセス時間 × システム Utility/Time)", L"추정 (프로세스 시간 × 시스템 Utility/Time)" },   // METHOD_EST
    { L"設定...", L"设置...", L"Settings...", L"設定...", L"설정..." },   // M_SETTINGS
    { L"關於", L"关于", L"About", L"バージョン情報", L"정보" },   // ABOUT_TITLE
    { L"程式說明", L"程序说明", L"Description", L"プログラムの説明", L"프로그램 설명" },   // ABOUT_GROUP
    { L"瑪奇 (Mabinogi) Client.exe 的常駐管理工具 (顯示於通知區域)\n\n【主要功能說明】\n  ．視窗無邊框 / 鎖定大小位置 / 還原 (類似 Kisara 的偽全屏)\n  ．限制CPU使用率 (類似 BES, Battle Encoder Shirase 的CPU限制軟體)\n  ．優先權與親和性設定 (類似 Process Lasso 的程式優先權及CPU親和性的調整)\n  ．效能監控 (類似 XBOX Gamebar 的效能監控，另外加上資源監視器的網路TCP連線延遲資訊)\n  ．圖片置頂 (類似 gifcot 的圖片置頂，把圖片固定顯示在畫面最上層，常用來當料理尺)\n  ．計時工具 (倒計時 / 正計時 / 鬧鐘，快結束與結束時以文字 / 聲音 / 語音提醒)\n  ．放大鏡 (即時放大滑鼠指標附近的畫面，可顯示十字準線與座標 / 色碼)\n  ．滑鼠鍵 (用鍵盤的方向鍵 / WASD / 數字鍵控制滑鼠移動，長按時依時間加速)\n  ．畫面鏡像 (擷取遊戲畫面的指定區塊，即時鏡像顯示到螢幕上的另一個位置)",
      L"玛奇 (Mabinogi) Client.exe 的常驻管理工具 (显示于通知区域)\n\n【主要功能说明】\n  ．窗口无边框 / 锁定大小位置 / 还原 (类似 Kisara 的伪全屏)\n  ．限制CPU使用率 (类似 BES, Battle Encoder Shirase 的CPU限制软件)\n  ．优先级与亲和性设置 (类似 Process Lasso 的程序优先级及CPU亲和性的调整)\n  ．性能监控 (类似 XBOX Game Bar 的性能监控，另外加上资源监视器的网络TCP连接延迟信息)\n  ．图片置顶 (类似 gifcot 的图片置顶，把图片固定显示在画面最上层，常用来当料理尺)\n  ．计时工具 (倒计时 / 正计时 / 闹钟，快结束与结束时以文字 / 声音 / 语音提醒)\n  ．放大镜 (实时放大鼠标指针附近的画面，可显示十字准线与坐标 / 色码)\n  ．鼠标键 (用键盘的方向键 / WASD / 数字键控制鼠标移动，长按时按时间加速)\n  ．画面镜像 (截取游戏画面的指定区块，实时镜像显示到屏幕上的另一个位置)",
      L"A resident manager for Mabinogi's Client.exe (shown in the notification area)\n\n[Main features]\n  - Borderless window / lock size and position / restore (like Kisara's pseudo fullscreen)\n  - CPU usage limiting (like BES, Battle Encoder Shirase)\n  - Priority and affinity settings (like Process Lasso)\n  - Performance monitor (like the Xbox Game Bar, plus the TCP connection latency from Resource Monitor)\n  - Always-on-top images (like gifcot; pins an image above all windows, often used as a cooking ruler)\n  - Timer tools (countdown / stopwatch / alarm clock, with text / sound / voice reminders near the end and at the end)\n  - Magnifier (live zoom around the mouse pointer, with optional crosshair and coordinates / color code)\n  - Mouse keys (move the pointer with the keyboard: arrow keys / WASD / numpad, accelerating while held)\n  - Screen mirror (captures a chosen area of the game screen and mirrors it live to another position on the screen)",
      L"マビノギ (Mabinogi) Client.exe の常駐管理ツール (通知領域に表示)\n\n【主な機能】\n  ・ウィンドウのボーダーレス化 / サイズと位置のロック / 元に戻す (Kisara の疑似フルスクリーンに類似)\n  ・CPU 使用率の制限 (BES, Battle Encoder Shirase に類似)\n  ・優先度とアフィニティの設定 (Process Lasso に類似)\n  ・パフォーマンス モニター (Xbox Game Bar に類似、リソース モニターの TCP 接続遅延情報も追加)\n  ・画像の最前面表示 (gifcot に類似、画像を常に最前面に固定表示。料理ゲージとしてよく使用)\n  ・タイマー ツール (カウントダウン / ストップウォッチ / アラーム、終了間際と終了時に文字 / 音声 / 読み上げで通知)\n  ・拡大鏡 (マウスポインター付近をリアルタイムで拡大、十字線と座標 / 色コードの表示も可能)\n  ・マウスキー (矢印キー / WASD / テンキーでポインターを移動、長押しで加速)\n  ・画面ミラー (ゲーム画面の指定した領域を取得し、画面上の別の位置にリアルタイムでミラー表示)", L"마비노기 (Mabinogi) Client.exe 상주 관리 도구 (알림 영역에 표시)\n\n[주요 기능]\n  - 창 테두리 없애기 / 크기·위치 고정 / 복원 (Kisara의 의사 전체 화면과 유사)\n  - CPU 사용률 제한 (BES, Battle Encoder Shirase와 유사)\n  - 우선순위 및 선호도 설정 (Process Lasso와 유사)\n  - 성능 모니터 (Xbox Game Bar와 유사하며, 리소스 모니터의 TCP 연결 지연 정보를 추가)\n  - 이미지 항상 위에 표시 (gifcot과 유사, 이미지를 화면 최상단에 고정 표시하며 요리 자로 자주 사용)\n  - 타이머 도구 (카운트다운 / 스톱워치 / 알람, 종료 직전과 종료 시 텍스트 / 소리 / 음성으로 알림)\n  - 돋보기 (마우스 포인터 주변을 실시간으로 확대, 십자선과 좌표 / 색상 코드 표시 가능)\n  - 마우스 키 (방향키 / WASD / 숫자 키패드로 포인터 이동, 길게 누르면 가속)\n  - 화면 미러 (게임 화면의 지정한 영역을 캡처해 화면의 다른 위치에 실시간으로 미러 표시)" },   // ABOUT_TEXT
    { L"停止更新", L"停止更新", L"Stop updating", L"更新を停止", L"갱신 중지" },   // DLG_STOP_UPDATE
    { L"自動更新", L"自动更新", L"Auto update", L"自動更新", L"자동 갱신" },   // DLG_AUTO_UPDATE
    { L"隱藏遊戲工作列", L"隐藏游戏任务栏", L"Hide game taskbar button", L"ゲームのタスクバー ボタンを隠す", L"게임 작업 표시줄 버튼 숨기기" },   // M_HIDE_TASKBAR
    { L"限制滑鼠移動範圍", L"限制鼠标移动范围", L"Restrict mouse movement area", L"マウスの移動範囲を制限", L"마우스 이동 범위 제한" },   // M_MOUSE_CLIP
    { L"這項功能僅在視窗模式下生效", L"该功能仅在窗口模式下生效", L"This feature only works in windowed mode", L"この機能はウィンドウモードでのみ有効です", L"이 기능은 창 모드에서만 작동합니다" },   // TIP_WINDOWED
    { L"這項功能僅在全螢幕模式下生效", L"该功能仅在全屏模式下生效", L"This feature only works in fullscreen mode", L"この機能はフルスクリーンモードでのみ有効です", L"이 기능은 전체 화면 모드에서만 작동합니다" },   // TIP_FULLSCREEN
    { L"遊戲視窗", L"游戏窗口", L"Game window", L"ゲームウィンドウ", L"게임 창" },   // CAT_WINDOW
    { L"優先權 / 親和性", L"优先级 / 亲和性", L"Priority / affinity", L"優先度 / アフィニティ", L"우선순위 / 선호도" },   // CAT_PRIO
    { L"CPU限制", L"CPU限制", L"CPU limit", L"CPU 制限", L"CPU 제한" },   // CAT_CPU
    { L"其他", L"其他", L"Other", L"その他", L"기타" },   // CAT_OTHER
    { L"無邊框", L"无边框", L"Borderless", L"ボーダーレス", L"테두리 없음" },   // BORDERLESS
    { L"%s：已啟用", L"%s：已启用", L"%s: Enabled", L"%s：有効", L"%s: 켜짐" },   // TOAST_ON
    { L"%s：已關閉", L"%s：已关闭", L"%s: Disabled", L"%s：無効", L"%s: 꺼짐" },   // TOAST_OFF
    { L"開啟設定頁面", L"打开设置页面", L"Open settings", L"設定を開く", L"설정 열기" },   // DBL_SETTINGS
    { L"隱藏 / 顯示遊戲工作列", L"隐藏 / 显示游戏任务栏", L"Hide / show game taskbar button", L"ゲームのタスクバー ボタンの非表示 / 表示", L"게임 작업 표시줄 버튼 숨기기 / 표시" },   // DBL_TASKBAR
    { L"視窗", L"窗口", L"Window", L"ウィンドウ", L"창" },   // G_WINDOW
    { L"滑鼠", L"鼠标", L"Mouse", L"マウス", L"마우스" },   // G_MOUSE
    { L"優先權", L"优先级", L"Priority", L"優先度", L"우선순위" },   // G_PRIO
    { L"鎖定方式", L"锁定方式", L"Lock method", L"固定方法", L"잠금 방식" },   // LOCKSTYLE
    { L"不改變視窗樣式 (預設)", L"不改变窗口样式 (默认)", L"Keep the window style (default)", L"ウィンドウのスタイルを変更しない (既定)", L"창 스타일 유지 (기본값)" },   // LOCKSTYLE_0
    { L"移除縮放邊框與最大化按鈕", L"移除缩放边框与最大化按钮", L"Remove the sizing border and maximize button", L"サイズ変更枠と最大化ボタンを削除", L"크기 조절 테두리와 최대화 버튼 제거" },   // LOCKSTYLE_1
    { L"「無邊框」「鎖定」「重置」只在遊戲顯示器模式為「視窗模式」時生效。", L"「无边框」「锁定」「重置」仅在游戏显示器模式为「窗口模式」时生效。", L"Borderless, lock and reset only work while the game's display mode is windowed mode.", L"「ボーダーレス」「固定」「リセット」は、ゲームの表示モードが「ウィンドウモード」のときのみ有効です。", L"'테두리 없음', '잠금', '초기화'는 게임의 디스플레이 모드가 '창 모드'일 때만 작동합니다." },   // NOTE_WINDOWED
    { L"邊界寬度 (像素)", L"边界宽度 (像素)", L"Margin width (pixels)", L"余白の幅 (ピクセル)", L"경계 너비 (픽셀)" },   // CLIP_MARGIN
    { L"(0 ~ 200)", L"(0 ~ 200)", L"(0 ~ 200)", L"(0 ~ 200)", L"(0 ~ 200)" },   // CLIP_RANGE
    { L"也套用於「無邊框全視窗模式」", L"也应用于「无边框全窗口模式」", L"Also apply in borderless full-window mode", L"「ボーダーレス全画面ウィンドウモード」にも適用", L"'테두리 없는 전체 창 모드'에도 적용" },   // CLIP_BL
    { L"(尚未設定)", L"(尚未设置)", L"(not set)", L"(未設定)", L"(설정 안 됨)" },   // PRIO_UNSET
    { L"結束程式", L"退出程序", L"Exit", L"終了", L"종료" },   // M_EXIT
    { L"圖片置頂", L"图片置顶", L"Pinned images", L"画像の最前面表示", L"이미지 항상 위에" },   // M_IMG
    { L"啟用圖片置頂", L"启用图片置顶", L"Enable pinned images", L"画像の最前面表示を有効にする", L"이미지 항상 위에 사용" },   // IMG_MASTER
    { L"啟用第%d組", L"启用第%d组", L"Enable group %d", L"グループ %d を有効にする", L"그룹 %d 사용" },   // IMG_GROUP
    { L"圖片置頂設定...", L"图片置顶设置...", L"Pinned image settings...", L"画像の最前面表示の設定...", L"이미지 항상 위에 설정..." },   // IMG_SETTINGS
    { L"圖片組設定", L"图片组设置", L"Image group settings", L"画像グループの設定", L"이미지 그룹 설정" },   // IMG_GROUPBOX
    { L"選擇組別", L"选择组别", L"Group", L"グループ選択", L"그룹 선택" },   // IMG_SEL
    { L"第 %d 組", L"第 %d 组", L"Group %d", L"グループ %d", L"그룹 %d" },   // IMG_GROUPN
    { L"啟用此組", L"启用此组", L"Enable", L"有効", L"사용" },   // IMG_ENABLE
    { L"鎖定位置 (滑鼠穿透)", L"锁定位置 (鼠标穿透)", L"Lock position (click-through)", L"位置を固定 (クリック透過)", L"위치 고정 (클릭 통과)" },   // IMG_LOCK
    { L"名稱", L"名称", L"Name", L"名前", L"이름" },   // IMG_NAME
    { L"圖片來源", L"图片来源", L"Source", L"画像の種類", L"이미지 소스" },   // IMG_SRC
    { L"內建料理尺 (白色)", L"内置料理尺 (白色)", L"Built-in cooking ruler (white)", L"内蔵の料理定規 (白)", L"내장 요리 자 (흰색)" },   // IMG_SRC_W
    { L"內建料理尺 (黑色)", L"内置料理尺 (黑色)", L"Built-in cooking ruler (black)", L"内蔵の料理定規 (黒)", L"내장 요리 자 (검정)" },   // IMG_SRC_B
    { L"內建料理尺 (自訂顏色)", L"内置料理尺 (自定义颜色)", L"Built-in cooking ruler (custom color)", L"内蔵の料理定規 (カスタム色)", L"내장 요리 자 (사용자 색상)" },   // IMG_SRC_C
    { L"自選圖片 (jpg / png / gif)", L"自选图片 (jpg / png / gif)", L"Custom image (jpg / png / gif)", L"画像ファイル (jpg / png / gif)", L"사용자 이미지 (jpg / png / gif)" },   // IMG_SRC_F
    { L"圖片路徑", L"图片路径", L"Image path", L"画像のパス", L"이미지 경로" },   // IMG_PATH
    { L"瀏覽...", L"浏览...", L"Browse...", L"参照...", L"찾아보기..." },   // IMG_BROWSE
    { L"不透明度 (%)", L"不透明度 (%)", L"Opacity (%)", L"不透明度 (%)", L"불투명도 (%)" },   // IMG_OPACITY
    { L"縮放比例 (%)", L"缩放比例 (%)", L"Scale (%)", L"拡大率 (%)", L"배율 (%)" },   // IMG_SCALE
    { L"寬", L"宽", L"W", L"幅", L"너비" },   // IMG_W
    { L"高", L"高", L"H", L"高さ", L"높이" },   // IMG_H
    { L"水平翻轉", L"水平翻转", L"Flip horizontally", L"左右反転", L"좌우 반전" },   // IMG_FLIP
    { L"旋轉", L"旋转", L"Rotate", L"回転", L"회전" },   // IMG_ROT
    { L"層級", L"层级", L"Layer", L"重なり順", L"레이어" },   // IMG_Z
    { L"僅在遊戲視窗為前景時顯示", L"仅在游戏窗口为前台时显示", L"Show only when the game window is in the foreground", L"ゲームウィンドウが前面のときのみ表示", L"게임 창이 전면일 때만 표시" },   // IMG_FGONLY
    { L"暫停 GIF 動畫", L"暂停 GIF 动画", L"Pause GIF animation", L"GIF アニメを一時停止", L"GIF 애니메이션 일시 정지" },   // IMG_GIFPAUSE
    { L"GIF 播放速度", L"GIF 播放速度", L"GIF speed", L"GIF の再生速度", L"GIF 재생 속도" },   // IMG_GIFSPEED
    { L"重置為原始大小", L"重置为原始大小", L"Reset to original size", L"元のサイズに戻す", L"원래 크기로 초기화" },   // IMG_RESETSIZE
    { L"未鎖定時：拖曳可移動，拖曳邊緣可縮放，點一下後可用方向鍵微調 1 像素 (按住 Shift 為 10 像素)。位置以所在螢幕的左上角起算。\n在圖片 / 便利貼上按右鍵可停用此組、鎖定 / 解除鎖定、重設大小或開啟設定；已鎖定時，按住 Ctrl 再按右鍵。\n此頁的變更會立即生效並儲存，不需按「確定」。", L"未锁定时：拖动可移动，拖动边缘可缩放，点一下后可用方向键微调 1 像素 (按住 Shift 为 10 像素)。位置以所在屏幕的左上角起算。\n在图片 / 便利贴上按右键可停用此组、锁定 / 解除锁定、重置大小或打开设置；已锁定时，按住 Ctrl 再按右键。\n此页的更改会立即生效并保存，无需点击「确定」。", L"While unlocked: drag to move, drag an edge to resize, and click then use the arrow keys to nudge 1 px (Shift = 10 px). Positions are measured from the top-left of the screen it is on.\nRight-click an image or note to disable the group, lock / unlock it, reset its size or open the settings; while it is locked, hold Ctrl and right-click.\nChanges on this page apply and are saved immediately; OK is not needed.", L"固定していないとき：ドラッグで移動、縁をドラッグでサイズ変更、クリックしてから矢印キーで 1 ピクセル単位で微調整できます (Shift で 10 ピクセル)。位置は表示先モニターの左上が基準です。\n画像 / 付箋を右クリックすると、このグループの無効化、固定 / 固定解除、サイズのリセット、設定を開くことができます。固定中は Ctrl を押しながら右クリックしてください。\nこのページの変更は即時に反映・保存され、「OK」は不要です。", L"고정하지 않았을 때: 끌어서 이동하고, 가장자리를 끌어 크기를 조절하며, 클릭한 뒤 방향키로 1픽셀씩 미세 조정할 수 있습니다 (Shift = 10픽셀). 위치는 해당 모니터의 왼쪽 위 기준입니다.\n이미지/메모지를 마우스 오른쪽 버튼으로 클릭하면 이 그룹 사용 안 함, 고정/고정 해제, 크기 초기화, 설정 열기를 할 수 있습니다. 고정 중에는 Ctrl을 누른 채 오른쪽 버튼을 클릭하세요.\n이 페이지의 변경 사항은 즉시 적용·저장되며 '확인'이 필요 없습니다." },   // IMG_NOTE
    { L"圖片遺失：%s", L"图片丢失：%s", L"Image missing: %s", L"画像が見つかりません：%s", L"이미지를 찾을 수 없음: %s" },   // IMG_MISSING
    { L"請在設定中重新指定圖片", L"请在设置中重新指定图片", L"Please choose the image again in Settings", L"設定で画像を指定し直してください", L"설정에서 이미지를 다시 지정하세요" },   // IMG_MISSING2
    { L"尚未選擇圖片", L"尚未选择图片", L"No image selected", L"画像が未選択です", L"이미지가 선택되지 않음" },   // IMG_NOTSET
    { L"第 %d 組的圖片無法載入：\n%s\n請到「設定」的「圖片置頂」頁重新指定圖片。", L"第 %d 组的图片无法加载：\n%s\n请到「设置」的「图片置顶」页重新指定图片。", L"The image of group %d could not be loaded:\n%s\nPlease choose it again on the Pinned images page in Settings.", L"グループ %d の画像を読み込めませんでした：\n%s\n「設定」の「画像の最前面表示」ページで指定し直してください。", L"그룹 %d의 이미지를 불러올 수 없습니다:\n%s\n'설정'의 '이미지 항상 위에' 페이지에서 다시 지정하세요." },   // IMG_LOADFAIL
    { L"圖片檔 (jpg / png / gif)", L"图片文件 (jpg / png / gif)", L"Image files (jpg / png / gif)", L"画像ファイル (jpg / png / gif)", L"이미지 파일 (jpg / png / gif)" },   // IMG_FILTER
    { L"文字便利貼 (txt)", L"文字便利贴 (txt)", L"Text sticky note (txt)", L"テキスト付箋 (txt)", L"텍스트 메모지 (txt)" },   // IMG_SRC_N
    { L"便利貼", L"便利贴", L"Note", L"付箋", L"메모지" },   // NOTE_TITLE
    { L"編輯文字", L"编辑文字", L"Edit text", L"テキストを編集", L"텍스트 편집" },   // NOTE_TIP_EDIT
    { L"儲存並完成 (Ctrl+S)", L"保存并完成 (Ctrl+S)", L"Save and finish (Ctrl+S)", L"保存して完了 (Ctrl+S)", L"저장하고 완료 (Ctrl+S)" },   // NOTE_TIP_SAVE
    { L"取消編輯 (Esc)", L"取消编辑 (Esc)", L"Cancel editing (Esc)", L"編集をキャンセル (Esc)", L"편집 취소 (Esc)" },   // NOTE_TIP_CANCEL
    { L"(尚未選擇文字檔)\n解除鎖定後按編輯圖示即可輸入文字", L"(尚未选择文本文件)\n解除锁定后点击编辑图标即可输入文字", L"(No text file selected)\nUnlock the note and click the edit icon to type", L"(テキストファイル未選択)\n固定を解除して編集アイコンを押すと入力できます", L"(텍스트 파일이 선택되지 않음)\n고정을 해제하고 편집 아이콘을 누르면 입력할 수 있습니다" },   // NOTE_EMPTY
    { L"找不到文字檔：%s", L"找不到文本文件：%s", L"Text file not found: %s", L"テキストファイルが見つかりません：%s", L"텍스트 파일을 찾을 수 없음: %s" },   // NOTE_MISSING
    { L"檔案過大，只顯示前 %d 字 (無法編輯)", L"文件过大，只显示前 %d 字 (无法编辑)", L"File too large: showing only the first %d characters (read-only)", L"ファイルが大きすぎます：先頭の %d 文字のみ表示 (編集不可)", L"파일이 너무 큼: 처음 %d자만 표시 (편집 불가)" },   // NOTE_TOOBIG
    { L"文字檔 (*.txt)", L"文本文件 (*.txt)", L"Text files (*.txt)", L"テキストファイル (*.txt)", L"텍스트 파일 (*.txt)" },   // NOTE_FILTER
    { L"儲存便利貼文字", L"保存便利贴文字", L"Save note text", L"付箋のテキストを保存", L"메모지 텍스트 저장" },   // NOTE_SAVE_TITLE
    { L"無法儲存文字檔：\n%s", L"无法保存文本文件：\n%s", L"Could not save the text file:\n%s", L"テキストファイルを保存できません：\n%s", L"텍스트 파일을 저장할 수 없습니다:\n%s" },   // NOTE_SAVEFAIL
    { L"原檔案的編碼無法表示全部文字，已改存為 UTF-8。", L"原文件的编码无法表示全部文字，已改存为 UTF-8。", L"The file's original encoding cannot represent all of the text, so it was saved as UTF-8.", L"元のエンコードでは一部の文字を表せないため、UTF-8 で保存しました。", L"원래 파일의 인코딩으로 모든 글자를 표현할 수 없어 UTF-8로 저장했습니다." },   // NOTE_ENCCHG
    { L"便利貼「%s」的內容尚未儲存，要儲存嗎？", L"便利贴「%s」的内容尚未保存，要保存吗？", L"The note \"%s\" has unsaved changes. Save them?", L"付箋「%s」の内容が保存されていません。保存しますか？", L"메모지 '%s'의 내용이 저장되지 않았습니다. 저장하시겠습니까?" },   // NOTE_ASK_SAVE
    { L"放棄目前的修改？", L"放弃当前的修改？", L"Discard your changes?", L"変更を破棄しますか？", L"변경 사항을 취소하시겠습니까?" },   // NOTE_ASK_DISCARD
    { L"文字檔路徑", L"文本文件路径", L"Text file", L"テキストファイル", L"텍스트 파일" },   // NOTE_PATH
    { L"背景顏色", L"背景颜色", L"Background", L"背景色", L"배경색" },   // NOTE_BG
    { L"文字顏色", L"文字颜色", L"Text color", L"文字色", L"글자색" },   // NOTE_FG
    { L"字型", L"字体", L"Font", L"フォント", L"글꼴" },   // NOTE_FONT
    { L"大小", L"大小", L"Size", L"サイズ", L"크기" },   // NOTE_FSIZE
    { L"自動換行", L"自动换行", L"Wrap text", L"折り返し", L"자동 줄바꿈" },   // NOTE_WRAP
    { L"邊框", L"边框", L"Border", L"枠", L"테두리" },   // NOTE_BORDER
    { L"粗細", L"粗细", L"Width", L"太さ", L"두께" },   // NOTE_BWIDTH
    { L"邊框顏色", L"边框颜色", L"Border color", L"枠の色", L"테두리색" },   // NOTE_BCOLOR
    { L"(空白 = 自動)", L"(留空 = 自动)", L"(blank = auto)", L"(空白 = 自動)", L"(비워 두면 자동)" },   // NOTE_BAUTO
    { L"無", L"无", L"None", L"なし", L"없음" },   // NOTE_BS0
    { L"細線框", L"细线框", L"Thin line", L"細線", L"가는 선" },   // NOTE_BS1
    { L"圓角卡片", L"圆角卡片", L"Rounded card", L"角丸カード", L"둥근 카드" },   // NOTE_BS2
    { L"便利貼紙", L"便利贴纸", L"Sticky paper", L"付箋紙", L"메모지" },   // NOTE_BS3
    { L"膠帶", L"胶带", L"Tape", L"テープ", L"테이프" },   // NOTE_BS4
    { L"圖釘", L"图钉", L"Pushpin", L"画鋲", L"압정" },   // NOTE_BS5
    { L"縫線", L"缝线", L"Stitched", L"ステッチ", L"스티치" },   // NOTE_BS6
    { L"雙線", L"双线", L"Double line", L"二重線", L"이중선" },   // NOTE_BS7
    { L"重設為預設樣式", L"重置为默认样式", L"Reset to default style", L"既定のスタイルに戻す", L"기본 스타일로 초기화" },   // NOTE_RESETSIZE
    { L"隨機顏色", L"随机颜色", L"Random color", L"ランダムな色", L"무작위 색" },   // NOTE_RANDOM
    { L"等比例", L"等比例", L"Keep ratio", L"縦横比を維持", L"비율 유지" },   // IMG_KEEPRATIO
    { L"停用此組", L"停用此组", L"Disable this group", L"このグループを無効にする", L"이 그룹 사용 안 함" },   // IMG_CTX_DISABLE
    { L"鎖定位置 (滑鼠穿透)", L"锁定位置 (鼠标穿透)", L"Lock position (click-through)", L"位置を固定 (クリック透過)", L"위치 고정 (마우스 통과)" },   // IMG_CTX_LOCK
    { L"重設大小", L"重置大小", L"Reset size", L"サイズをリセット", L"크기 초기화" },   // IMG_CTX_RESET
    { L"開啟設定...", L"打开设置...", L"Open settings...", L"設定を開く...", L"설정 열기..." },   // IMG_CTX_SETTINGS
    { L"所選圖片的大小 (%d × %d) 超過所在螢幕畫面的 1/4。\n\n是：先縮小後套用 (縮小為 %d%%，約佔畫面的 1/4)\n否：以原始大小套用\n取消：不更換圖片", L"所选图片的大小 (%d × %d) 超过所在屏幕画面的 1/4。\n\n是：先缩小后应用 (缩小为 %d%%，约占画面的 1/4)\n否：以原始大小应用\n取消：不更换图片", L"The selected image (%d x %d) is larger than 1/4 of the screen it is on.\n\nYes: shrink it first and apply it (to %d%%, about 1/4 of the screen)\nNo: apply it at its original size\nCancel: keep the current image", L"選択した画像 (%d × %d) が、表示先の画面の 1/4 より大きくなっています。\n\nはい：縮小して適用 (%d%%、画面の約 1/4)\nいいえ：元のサイズで適用\nキャンセル：画像を変更しない", L"선택한 이미지(%d × %d)가 해당 화면의 1/4보다 큽니다.\n\n예: 축소해서 적용 (%d%%, 화면의 약 1/4)\n아니요: 원래 크기로 적용\n취소: 이미지를 변경하지 않음" },   // IMG_LARGE_MSG
    { L"解除鎖定", L"解除锁定", L"Unlock position", L"位置の固定を解除", L"위치 고정 해제" },   // IMG_CTX_UNLOCK
    { L"(數字越大越上層)", L"(数字越大越靠上)", L"(higher = on top)", L"(大きいほど上)", L"(클수록 위)" },   // IMG_ZHINT
    { L"以預設程式開啟文字檔", L"用默认程序打开文本文件", L"Open the text file with the default program", L"既定のプログラムでテキストファイルを開く", L"기본 프로그램으로 텍스트 파일 열기" },   // NOTE_TIP_OPEN
    { L"文字檔在編輯期間已被其他程式修改過。\n\n是：以目前編輯的內容覆寫\n否：先不要儲存，繼續編輯", L"文本文件在编辑期间已被其他程序修改过。\n\n是：以当前编辑的内容覆盖\n否：先不要保存，继续编辑", L"The text file was modified by another program while you were editing.\n\nYes: overwrite it with what you are editing\nNo: do not save yet and keep editing", L"編集中に、テキストファイルが他のプログラムで変更されました。\n\nはい：編集中の内容で上書き\nいいえ：まだ保存せず編集を続ける", L"편집하는 동안 다른 프로그램이 텍스트 파일을 수정했습니다.\n\n예: 편집 중인 내용으로 덮어쓰기\n아니요: 아직 저장하지 않고 계속 편집" },   // NOTE_EXTCHG
    { L"效能監控設定...", L"效能监控设置...", L"Performance monitor settings...", L"パフォーマンスモニターの設定...", L"성능 모니터 설정..." },   // MON_SETTINGS
    { L"計時工具", L"计时工具", L"Timer tools", L"タイマーツール", L"타이머 도구" },   // M_TMR
    { L"啟用計時工具", L"启用计时工具", L"Enable timer tools", L"タイマーツールを有効にする", L"타이머 도구 사용" },   // TMR_MASTER
    { L"計時工具設定...", L"计时工具设置...", L"Timer tools settings...", L"タイマーツールの設定...", L"타이머 도구 설정..." },   // TMR_SETTINGS
    { L"恢復計時器互動 (結束微型化)", L"恢复计时器交互 (结束微型化)", L"Restore timer interaction (leave mini mode)", L"タイマーの操作を戻す (ミニ表示を解除)", L"타이머 조작 복원 (미니 모드 해제)" },   // TMR_RESTORE
    { L"選擇組別", L"选择组别", L"Group", L"グループ選択", L"그룹 선택" },   // TMR_SEL
    { L"第 %d 組", L"第 %d 组", L"Group %d", L"グループ %d", L"그룹 %d" },   // TMR_GROUPN
    { L"啟用此組", L"启用此组", L"Enable", L"有効", L"사용" },   // TMR_ENABLE
    { L"鎖定位置 (點擊穿透)", L"锁定位置 (点击穿透)", L"Lock position (click-through)", L"位置を固定 (クリック透過)", L"위치 고정 (클릭 통과)" },   // TMR_LOCK
    { L"名稱", L"名称", L"Name", L"名前", L"이름" },   // TMR_NAME
    { L"模式", L"模式", L"Mode", L"モード", L"모드" },   // TMR_MODE
    { L"倒計時 (計時器)", L"倒计时 (计时器)", L"Countdown (timer)", L"カウントダウン (タイマー)", L"카운트다운 (타이머)" },   // TMR_MODE_CD
    { L"正計時 (碼錶)", L"正计时 (秒表)", L"Count up (stopwatch)", L"カウントアップ (ストップウォッチ)", L"카운트업 (스톱워치)" },   // TMR_MODE_SW
    { L"[-]", L"[-]", L"[-]", L"[-]", L"[-]" },   // TMR_TAG_CD
    { L"[+]", L"[+]", L"[+]", L"[+]", L"[+]" },   // TMR_TAG_SW
    { L"倒數時間", L"倒数时间", L"Duration", L"時間", L"시간" },   // TMR_DUR
    { L"時", L"时", L"h", L"時間", L"시간" },   // TMR_H
    { L"分", L"分", L"m", L"分", L"분" },   // TMR_MIN
    { L"秒", L"秒", L"s", L"秒", L"초" },   // TMR_SEC
    { L"預設時間", L"预设时间", L"Presets", L"プリセット", L"프리셋" },   // TMR_PRESET
    { L"執行方式", L"运行方式", L"Run mode", L"実行方法", L"실행 방식" },   // TMR_RUNMODE
    { L"一次性", L"一次性", L"Once", L"1 回のみ", L"한 번만" },   // TMR_RUN_ONCE
    { L"週期性 (自動重複)", L"周期性 (自动重复)", L"Periodic (repeat automatically)", L"周期 (自動で繰り返し)", L"주기 (자동 반복)" },   // TMR_RUN_LOOP
    { L"重複次數 (0 = 無限)", L"重复次数 (0 = 无限)", L"Repeat count (0 = infinite)", L"繰り返し回数 (0 = 無制限)", L"반복 횟수 (0 = 무한)" },   // TMR_REPEAT
    { L"每次結束都通知", L"每次结束都通知", L"Notify at the end of every cycle", L"毎回の終了時に通知", L"매 주기 종료 시 알림" },   // TMR_NOTIFYEACH
    { L"預先提醒：剩餘幾秒時提示 (0 = 關閉)", L"预先提醒：剩余几秒时提示 (0 = 关闭)", L"Pre-alert: when this many seconds are left (0 = off)", L"事前通知：残り何秒で通知 (0 = オフ)", L"사전 알림: 남은 초 (0 = 끔)" },   // TMR_PRESEC
    { L"字體大小", L"字体大小", L"Font size", L"文字サイズ", L"글꼴 크기" },   // TMR_FONT
    { L"計時開始後微型化 (只顯示時間) 並滑鼠穿透", L"开始计时后微型化 (只显示时间) 并鼠标穿透", L"Shrink to time only and click-through while running", L"計測開始後は時間のみ表示し、マウスを透過", L"시작 후 시간만 표시하고 마우스 통과" },   // TMR_MINI
    { L"微型化期間，可從選單「恢復計時器互動」，或按住 Ctrl 暫時恢復操作。", L"微型化期间，可从菜单「恢复计时器交互」，或按住 Ctrl 暂时恢复操作。", L"While in mini mode, use the menu item \"Restore timer interaction\", or hold Ctrl to interact temporarily.", L"ミニ表示中は、メニューの「タイマーの操作を戻す」を使うか、Ctrl キーを押している間だけ操作できます。", L"미니 모드 중에는 메뉴의 '타이머 조작 복원'을 사용하거나 Ctrl 키를 누르는 동안 조작할 수 있습니다." },   // TMR_MININOTE
    { L"基本", L"基本", L"Basic", L"基本", L"기본" },   // TMR_TAB_BASIC
    { L"結束通知", L"结束通知", L"Message", L"終了通知", L"종료 알림" },   // TMR_TAB_MSG
    { L"結束音效", L"结束音效", L"End sound", L"終了サウンド", L"종료 소리" },   // TMR_TAB_SND
    { L"提示訊息", L"提示消息", L"Message", L"メッセージ", L"메시지" },   // TMR_MSG_TEXT
    { L"顯示位置", L"显示位置", L"Position", L"表示位置", L"표시 위치" },   // TMR_MSG_POS
    { L"跟隨計時器視窗下方", L"跟随计时器窗口下方", L"Below the timer window", L"タイマーの下に表示", L"타이머 창 아래" },   // TMR_POS_FOLLOW
    { L"自訂螢幕位置", L"自定义屏幕位置", L"Custom screen position", L"画面上の任意の位置", L"화면의 지정 위치" },   // TMR_POS_CUSTOM
    { L"重置位置", L"重置位置", L"Reset position", L"位置をリセット", L"위치 초기화" },   // TMR_POS_RESET
    { L"字型", L"字体", L"Font", L"フォント", L"글꼴" },   // TMR_M_FACE
    { L"字體大小", L"字体大小", L"Font size", L"文字サイズ", L"글꼴 크기" },   // TMR_M_SIZE
    { L"文字顏色", L"文字颜色", L"Text color", L"文字色", L"글자 색" },   // TMR_M_TEXTC
    { L"文字外框", L"文字外框", L"Outline", L"縁取り", L"글자 테두리" },   // TMR_M_OUTLINE
    { L"無", L"无", L"None", L"なし", L"없음" },   // TMR_OL_NONE
    { L"細", L"细", L"Thin", L"細", L"얇게" },   // TMR_OL_THIN
    { L"粗", L"粗", L"Thick", L"太", L"굵게" },   // TMR_OL_THICK
    { L"背景底色", L"背景底色", L"Background", L"背景色", L"배경색" },   // TMR_M_BG
    { L"不透明度", L"不透明度", L"Opacity", L"不透明度", L"불투명도" },   // TMR_M_OPACITY
    { L"顯示時間 (秒，0 = 手動關閉)", L"显示时间 (秒，0 = 手动关闭)", L"Display time (seconds, 0 = until dismissed)", L"表示時間 (秒、0 = 手動で閉じる)", L"표시 시간 (초, 0 = 수동으로 닫기)" },   // TMR_M_DUR
    { L"測試", L"测试", L"Test", L"テスト", L"테스트" },   // TMR_M_TEST
    { L"自訂位置：按「測試」顯示訊息後，直接拖曳訊息視窗即可調整位置。在訊息上按滑鼠右鍵可立即關閉。", L"自定义位置：点「测试」显示消息后，直接拖动消息窗口即可调整位置。在消息上单击鼠标右键可立即关闭。", L"Custom position: click Test, then drag the message window to move it. Right-click the message to dismiss it.", L"任意の位置：「テスト」でメッセージを表示し、ウィンドウをドラッグして移動します。右クリックで閉じます。", L"지정 위치: '테스트'로 메시지를 표시한 뒤 창을 끌어 옮깁니다. 메시지를 오른쪽 클릭하면 닫힙니다." },   // TMR_M_NOTE
    { L"播放音效檔 (路徑留空 = 系統提示音)", L"播放音效文件 (路径留空 = 系统提示音)", L"Play a sound file (empty path = system beep)", L"サウンドファイルを再生 (空欄 = システム音)", L"소리 파일 재생 (비우면 시스템 알림음)" },   // TMR_SND_FILE
    { L"音訊檔 (mp3 / wav / ogg / flac)", L"音频文件 (mp3 / wav / ogg / flac)", L"Audio files (mp3 / wav / ogg / flac)", L"音声ファイル (mp3 / wav / ogg / flac)", L"오디오 파일 (mp3 / wav / ogg / flac)" },   // TMR_SND_FILTER
    { L"朗讀 (SAPI 語音)", L"朗读 (SAPI 语音)", L"Read aloud (SAPI voice)", L"読み上げ (SAPI 音声)", L"읽어 주기 (SAPI 음성)" },   // TMR_SND_TTS
    { L"發音人", L"发音人", L"Voice", L"音声", L"음성" },   // TMR_VOICE
    { L"(系統預設)", L"(系统默认)", L"(system default)", L"(システム既定)", L"(시스템 기본값)" },   // TMR_VOICE_DEF
    { L"語速", L"语速", L"Speed", L"速度", L"속도" },   // TMR_RATE
    { L"音量", L"音量", L"Volume", L"音量", L"음량" },   // TMR_VOL
    { L"循環播放 (直到訊息消失或被關閉)", L"循环播放 (直到消息消失或被关闭)", L"Loop (until the message disappears or is dismissed)", L"繰り返し再生 (メッセージが消えるまで)", L"반복 재생 (메시지가 사라질 때까지)" },   // TMR_LOOP
    { L"測試播放", L"测试播放", L"Test sound", L"テスト再生", L"재생 테스트" },   // TMR_SND_TEST
    { L"停止", L"停止", L"Stop", L"停止", L"정지" },   // TMR_SND_STOP
    { L"音效檔遺失或無法讀取時，會改用系統提示音。ogg / flac 需要系統有對應的解碼器，不一定能播放。", L"音效文件丢失或无法读取时，会改用系统提示音。ogg / flac 需要系统有对应的解码器，不一定能播放。", L"If the sound file is missing or unreadable, the system beep is used instead. ogg / flac need a matching decoder on the system and may not play.", L"ファイルが見つからない・読み込めない場合はシステム音を使用します。ogg / flac はデコーダーが必要で、再生できないことがあります。", L"파일이 없거나 읽을 수 없으면 시스템 알림음을 사용합니다. ogg / flac은 디코더가 필요하여 재생되지 않을 수 있습니다." },   // TMR_SND_NOTE
    { L"音效檔遺失或無法讀取，已改用系統提示音。", L"音效文件丢失或无法读取，已改用系统提示音。", L"The sound file is missing or unreadable; the system beep was used instead.", L"サウンドファイルが見つからない、または読み込めないため、システム音を使用しました。", L"소리 파일이 없거나 읽을 수 없어 시스템 알림음을 사용했습니다." },   // TMR_SND_FALLBACK
    { L"時間到！", L"时间到！", L"Time's up!", L"時間です！", L"시간이 되었습니다!" },   // TMR_DEFAULT_MSG
    { L"分段", L"分段", L"Lap", L"ラップ", L"랩" },   // TMR_LAP
    { L"預先提醒", L"预先提醒", L"Pre-alert", L"事前通知", L"사전 알림" },   // TMR_TAB_PRE
    { L"提醒訊息", L"提醒消息", L"Message", L"メッセージ", L"메시지" },   // TMR_PRE_MSG
    { L"預先提醒的訊息，使用「結束通知」頁設定的字型、顏色、位置與顯示時間。時間文字會變成橘色，並在最後幾秒閃爍。只適用於倒數與鬧鐘模式。", L"预先提醒的消息，使用「结束通知」页设置的字体、颜色、位置与显示时间。时间文字会变成橙色，并在最后几秒闪烁。只适用于倒数与闹钟模式。", L"The pre-alert message uses the font, colors, position and display time set on the Message tab. The time text turns orange and blinks during the last seconds. Countdown and alarm modes only.", L"事前通知のメッセージは「終了通知」タブのフォント・色・位置・表示時間を使います。時間の文字はオレンジになり、最後の数秒は点滅します。カウントダウンとアラームのモード専用です。", L"사전 알림 메시지는 '종료 알림' 탭의 글꼴, 색, 위치, 표시 시간을 사용합니다. 시간 글자는 주황색이 되고 마지막 몇 초 동안 깜박입니다. 카운트다운과 알람 모드 전용입니다." },   // TMR_PRE_NOTE
    { L"即將結束！", L"即将结束！", L"Almost done!", L"まもなく終了です！", L"곧 끝납니다!" },   // TMR_PRE_DEFAULT_MSG
    { L"朗讀內容", L"朗读内容", L"Text to read", L"読み上げる内容", L"읽을 내용" },   // TMR_TTS_TEXT
    { L"測試訊息", L"测试消息", L"Test message", L"メッセージをテスト", L"메시지 테스트" },   // TMR_TEST_MSG
    { L"最終", L"最终", L"Final", L"最終", L"최종" },   // TMR_LAP_FINAL
    { L"已複製", L"已复制", L"Copied", L"コピーしました", L"복사됨" },   // TMR_LAP_COPIED
    { L"複製全部分段記錄", L"复制全部分段记录", L"Copy all laps", L"すべてのラップをコピー", L"모든 랩 복사" },   // TMR_LAP_COPY
    { L"緩慢 (-2)", L"缓慢 (-2)", L"Slow (-2)", L"遅い (-2)", L"느림 (-2)" },   // TMR_RATE_N2
    { L"稍慢 (-1)", L"稍慢 (-1)", L"Slightly slow (-1)", L"やや遅い (-1)", L"약간 느림 (-1)" },   // TMR_RATE_N1
    { L"正常 (0)", L"正常 (0)", L"Normal (0)", L"標準 (0)", L"보통 (0)" },   // TMR_RATE_0
    { L"稍快 (1)", L"稍快 (1)", L"Slightly fast (1)", L"やや速い (1)", L"약간 빠름 (1)" },   // TMR_RATE_1
    { L"流利 (2)", L"流利 (2)", L"Fast (2)", L"速い (2)", L"빠름 (2)" },   // TMR_RATE_2
    { L"急促 (3)", L"急促 (3)", L"Very fast (3)", L"かなり速い (3)", L"매우 빠름 (3)" },   // TMR_RATE_3
    { L"極快 (4)", L"极快 (4)", L"Extremely fast (4)", L"非常に速い (4)", L"아주 빠름 (4)" },   // TMR_RATE_4
    { L"飛快 (5)", L"飞快 (5)", L"Fastest (5)", L"最速 (5)", L"최고 빠름 (5)" },   // TMR_RATE_5
    { L"最短", L"最短", L"Shortest", L"最短", L"최단" },   // TMR_LAP_SHORT
    { L"最長", L"最长", L"Longest", L"最長", L"최장" },   // TMR_LAP_LONG
    { L"最後幾秒閃爍 (0 = 不閃爍)", L"最后几秒闪烁 (0 = 不闪烁)", L"Blink during the last seconds (0 = no blinking)", L"最後の何秒間点滅 (0 = 点滅しない)", L"마지막 몇 초 동안 깜박임 (0 = 안 함)" },   // TMR_PREFLASH
    { L"新增", L"新增", L"Add", L"追加", L"추가" },   // GRP_ADD
    { L"刪除", L"删除", L"Delete", L"削除", L"삭제" },   // GRP_DEL
    { L"確定要刪除「%s」嗎？\n這一組的設定會被移除，後面的組別會往前遞補。", L"确定要删除「%s」吗？\n这一组的设置会被移除，后面的组别会往前递补。", L"Delete \"%s\"?\nThe settings of this group are removed and the groups after it move up.", L"「%s」を削除しますか？\nこのグループの設定は削除され、後ろのグループが繰り上がります。", L"\"%s\"을(를) 삭제할까요?\n이 그룹의 설정이 제거되고 뒤의 그룹이 앞으로 당겨집니다." },   // GRP_DEL_CONFIRM
    { L"鬧鐘", L"闹钟", L"Alarm", L"アラーム", L"알람" },   // TMR_MODE_AL
    { L"[=]", L"[=]", L"[=]", L"[=]", L"[=]" },   // TMR_TAG_AL
    { L"剩", L"剩", L"in", L"あと", L"남음" },   // TMR_ALARM_LEFT
    { L"鬧鐘時間", L"闹钟时间", L"Alarm time", L"アラーム時刻", L"알람 시간" },   // TMR_ALARM_TIME
    { L"重複", L"重复", L"Repeat", L"繰り返し", L"반복" },   // TMR_ALARM_REP
    { L"一次性 (下一次到達的時間)", L"一次性 (下一次到达的时间)", L"Once (next time it is reached)", L"1 回のみ (次にその時刻になったとき)", L"한 번만 (다음에 그 시각이 될 때)" },   // TMR_ALARM_ONCE
    { L"指定星期 (全選代表每天)", L"指定星期 (全选代表每天)", L"Selected days (all = every day)", L"曜日を指定 (すべて選択 = 毎日)", L"요일 지정 (모두 선택 = 매일)" },   // TMR_ALARM_WEEK
    { L"日", L"日", L"Sun", L"日", L"일" },   // TMR_DAY0
    { L"一", L"一", L"Mon", L"月", L"월" },   // TMR_DAY1
    { L"二", L"二", L"Tue", L"火", L"화" },   // TMR_DAY2
    { L"三", L"三", L"Wed", L"水", L"수" },   // TMR_DAY3
    { L"四", L"四", L"Thu", L"木", L"목" },   // TMR_DAY4
    { L"五", L"五", L"Fri", L"金", L"금" },   // TMR_DAY5
    { L"六", L"六", L"Sat", L"土", L"토" },   // TMR_DAY6
    { L"預先提醒：提前幾分鐘 (0 = 關閉)", L"预先提醒：提前几分钟 (0 = 关闭)", L"Pre-alert: minutes before (0 = off)", L"事前通知：何分前 (0 = オフ)", L"사전 알림: 몇 분 전 (0 = 끔)" },   // TMR_PREMIN
    { L"(24小時制)", L"(24小时制)", L"(24-hour clock)", L"(24時間制)", L"(24시간제)" },   // TMR_ALARM_24H
    { L"背景透明度", L"背景透明度", L"Background transparency", L"背景の透明度", L"배경 투명도" },   // TMR_BGOP
    { L"跟隨計時器視窗右方", L"跟随计时器窗口右方", L"Right of the timer window", L"タイマーの右に表示", L"타이머 창 오른쪽" },   // TMR_POS_RIGHT
    { L"放大鏡", L"放大镜", L"Magnifier", L"拡大鏡", L"돋보기" },   // M_MAG
    { L"啟用放大鏡", L"启用放大镜", L"Enable magnifier", L"拡大鏡を有効にする", L"돋보기 사용" },   // MAG_MASTER
    { L"放大鏡設定...", L"放大镜设置...", L"Magnifier settings...", L"拡大鏡の設定...", L"돋보기 설정..." },   // MAG_SETTINGS
    { L"擷取與顯示", L"捕获与显示", L"Capture and display", L"キャプチャと表示", L"캡처 및 표시" },   // MAG_G_MAIN
    { L"擷取範圍 (像素)", L"捕获范围 (像素)", L"Capture area (px)", L"キャプチャ範囲 (ピクセル)", L"캡처 범위 (픽셀)" },   // MAG_RANGE
    { L"放大倍率", L"放大倍率", L"Magnification", L"拡大倍率", L"확대 배율" },   // MAG_ZOOM
    { L"視窗大小 (擷取範圍 × 倍率)：%d × %d 像素 (上限 %d)", L"窗口大小 (捕获范围 × 倍率)：%d × %d 像素 (上限 %d)", L"Window size (area × zoom): %d × %d px (max %d)", L"ウィンドウサイズ (範囲 × 倍率)：%d × %d ピクセル (上限 %d)", L"창 크기 (범위 × 배율): %d × %d 픽셀 (상한 %d)" },   // MAG_SIZE_FMT
    { L"縮放演算法", L"缩放算法", L"Scaling", L"拡大アルゴリズム", L"확대 알고리즘" },   // MAG_ALGO
    { L"最近鄰 (無模糊)", L"最近邻 (无模糊)", L"Nearest neighbor (sharp)", L"最近傍 (ぼかしなし)", L"최근접 이웃 (선명)" },   // MAG_ALGO_NN
    { L"平滑", L"平滑", L"Smooth", L"スムーズ", L"부드럽게" },   // MAG_ALGO_SMOOTH
    { L"與滑鼠的距離 (像素)", L"与鼠标的距离 (像素)", L"Distance from pointer (px)", L"ポインターからの距離 (ピクセル)", L"포인터와의 거리 (픽셀)" },   // MAG_GAP
    { L"更新頻率", L"刷新频率", L"Update rate", L"更新頻度", L"업데이트 빈도" },   // MAG_FPS
    { L"輔助顯示", L"辅助显示", L"Overlays", L"補助表示", L"보조 표시" },   // MAG_G_AID
    { L"顯示中心十字準線", L"显示中心十字准线", L"Show center crosshair", L"中心の十字線を表示", L"중앙 십자선 표시" },   // MAG_CROSS
    { L"顏色 (RRGGBB)", L"颜色 (RRGGBB)", L"Color (RRGGBB)", L"色 (RRGGBB)", L"색상 (RRGGBB)" },   // MAG_CROSS_COLOR
    { L"粗細", L"粗细", L"Thickness", L"太さ", L"두께" },   // MAG_CROSS_WIDTH
    { L"顯示指標座標與色碼 (RGB / HEX)", L"显示指针坐标与色码 (RGB / HEX)", L"Show pointer coordinates and color (RGB / HEX)", L"ポインターの座標と色コード (RGB / HEX) を表示", L"포인터 좌표와 색상 코드 (RGB / HEX) 표시" },   // MAG_INFO
    { L"放大鏡出現在滑鼠朝向螢幕中心的那一側，碰到螢幕邊界時自動翻到另一側；多螢幕時以滑鼠所在螢幕的中心為準。與滑鼠的距離小於擷取範圍的一半時，會自動拉開，避免擷取到放大鏡自己。放大鏡不會擋住點擊。座標與色碼顯示在放大鏡視窗外側 (朝向螢幕中心的上方或下方)，寬度自動調整。需要 Windows 10 2004 以上；遊戲使用全螢幕 (獨佔) 模式時，可能擷取不到畫面。", L"放大镜出现在鼠标朝向屏幕中心的那一侧，碰到屏幕边界时自动翻到另一侧；多显示器时以鼠标所在屏幕的中心为准。与鼠标的距离小于捕获范围的一半时，会自动拉开，避免捕获到放大镜自己。放大镜不会挡住点击。坐标与色码显示在放大镜窗口外侧 (朝向屏幕中心的上方或下方)，宽度自动调整。需要 Windows 10 2004 以上；游戏使用全屏 (独占) 模式时，可能捕获不到画面。", L"The magnifier appears on the side of the pointer that faces the screen center and flips to the other side at screen edges; with multiple monitors, the center of the monitor under the pointer is used. If the distance is less than half the capture area, it is increased automatically so the magnifier never captures itself. It never blocks clicks. Coordinates and color are shown outside the magnifier, above or below it on the side facing the screen center, and the box widens to fit the text. Requires Windows 10 2004 or later; the screen may not be capturable while the game runs in exclusive fullscreen mode.", L"拡大鏡は、ポインターから見て画面の中心に向かう側に表示され、画面の端では反対側に切り替わります。複数のモニターでは、ポインターがあるモニターの中心を基準にします。距離がキャプチャ範囲の半分より小さい場合は、拡大鏡自身をキャプチャしないよう自動的に離します。クリックを妨げません。座標と色コードは拡大鏡の外側 (画面の中心に向かう上側または下側) に表示され、幅は文字に合わせて自動調整されます。Windows 10 2004 以降が必要です。ゲームが排他フルスクリーンの場合、画面をキャプチャできないことがあります。", L"돋보기는 포인터에서 화면 중앙을 향하는 쪽에 나타나며, 화면 가장자리에서는 반대쪽으로 바뀝니다. 다중 모니터에서는 포인터가 있는 모니터의 중앙을 기준으로 합니다. 거리가 캡처 범위의 절반보다 작으면 돋보기가 자기 자신을 캡처하지 않도록 자동으로 늘립니다. 클릭을 가리지 않습니다. 좌표와 색상 코드는 돋보기 바깥 (화면 중앙을 향하는 위쪽 또는 아래쪽)에 표시되며 너비는 글자에 맞게 자동 조절됩니다. Windows 10 2004 이상이 필요하며, 게임이 독점 전체 화면일 때는 화면을 캡처하지 못할 수 있습니다." },   // MAG_NOTE
    { L"避免擷取到放大鏡視窗 (距離不足時自動拉開)", L"避免捕获到放大镜窗口 (距离不足时自动拉开)", L"Avoid capturing the magnifier (widen the distance if needed)", L"拡大鏡自身をキャプチャしない (距離が足りない場合は自動で離す)", L"돋보기 자체를 캡처하지 않음 (거리가 부족하면 자동으로 늘림)" },   // MAG_AVOID
    { L"實際與滑鼠距離：%d 像素", L"实际与鼠标距离：%d 像素", L"Actual distance from pointer: %d px", L"実際のポインターとの距離：%d ピクセル", L"실제 포인터와의 거리: %d 픽셀" },   // MAG_GAP_ACTUAL
    { L"擷取範圍：%d × %d 像素", L"捕获范围：%d × %d 像素", L"Capture area: %d × %d px", L"キャプチャ範囲：%d × %d ピクセル", L"캡처 범위: %d × %d 픽셀" },   // MAG_RANGE_ACTUAL
    { L"實際數值", L"实际数值", L"Resulting values", L"実際の値", L"실제 값" },   // MAG_G_RESULT
    { L"滑鼠鍵", L"鼠标键", L"Mouse keys", L"マウスキー", L"마우스 키" },   // M_MK
    { L"啟用滑鼠鍵", L"启用鼠标键", L"Enable mouse keys", L"マウスキーを有効にする", L"마우스 키 사용" },   // MK_MASTER
    { L"滑鼠鍵設定...", L"鼠标键设置...", L"Mouse keys settings...", L"マウスキーの設定...", L"마우스 키 설정..." },   // MK_SETTINGS
    { L"基本", L"基本", L"Basic", L"基本", L"기본" },   // MK_G_MAIN
    { L"控制按鍵", L"控制按键", L"Control keys", L"操作キー", L"조작 키" },   // MK_KEYSET
    { L"上下左右方向鍵", L"上下左右方向键", L"Arrow keys", L"矢印キー", L"방향키" },   // MK_SET_ARROWS
    { L"W A S D", L"W A S D", L"W A S D", L"W A S D", L"W A S D" },   // MK_SET_WASD
    { L"右方數字鍵 8 2 4 6", L"右侧数字键 8 2 4 6", L"Numpad 8 2 4 6", L"テンキー 8 2 4 6", L"숫자 키패드 8 2 4 6" },   // MK_SET_NUMPAD
    { L"只在遊戲視窗為前景時啟用", L"只在游戏窗口为前台时启用", L"Only when the game window is in the foreground", L"ゲームウィンドウが最前面のときだけ有効", L"게임 창이 전면일 때만 사용" },   // MK_GAMEONLY
    { L"長按加速", L"长按加速", L"Hold to accelerate", L"長押し加速", L"길게 눌러 가속" },   // MK_G_HOLD
    { L"長按判定門檻 (毫秒)", L"长按判定门槛 (毫秒)", L"Hold threshold (ms)", L"長押し判定のしきい値 (ミリ秒)", L"길게 누름 판정 시간 (ms)" },   // MK_HOLD_MS
    { L"起始速度 (像素 / 秒)", L"起始速度 (像素 / 秒)", L"Start speed (px/s)", L"開始速度 (ピクセル/秒)", L"시작 속도 (픽셀/초)" },   // MK_START
    { L"加速度 (像素 / 秒²)", L"加速度 (像素 / 秒²)", L"Acceleration (px/s²)", L"加速度 (ピクセル/秒²)", L"가속도 (픽셀/초²)" },   // MK_ACCEL
    { L"最大速度 (像素 / 秒)", L"最大速度 (像素 / 秒)", L"Max speed (px/s)", L"最大速度 (ピクセル/秒)", L"최대 속도 (픽셀/초)" },   // MK_MAX
    { L"加速曲線", L"加速曲线", L"Acceleration curve", L"加速カーブ", L"가속 곡선" },   // MK_CURVE
    { L"線性", L"线性", L"Linear", L"線形", L"선형" },   // MK_CURVE_LIN
    { L"指數", L"指数", L"Exponential", L"指数", L"지수" },   // MK_CURVE_EXP
    { L"修飾鍵", L"修饰键", L"Modifier keys", L"修飾キー", L"보조 키" },   // MK_G_MOD
    { L"啟用修飾鍵 (Shift = 慢速精準移動，Ctrl = 快速移動)", L"启用修饰键 (Shift = 慢速精准移动，Ctrl = 快速移动)", L"Enable modifier keys (Shift = slow, precise; Ctrl = fast)", L"修飾キーを有効にする (Shift = 低速で精密、Ctrl = 高速)", L"보조 키 사용 (Shift = 느리고 정밀, Ctrl = 빠름)" },   // MK_MOD_ENABLE
    { L"慢速倍率 (%，Shift)", L"慢速倍率 (%，Shift)", L"Slow (%, Shift)", L"低速の倍率 (%、Shift)", L"느린 배율 (%, Shift)" },   // MK_SLOW
    { L"快速倍率 (%，Ctrl)", L"快速倍率 (%，Ctrl)", L"Fast (%, Ctrl)", L"高速の倍率 (%、Ctrl)", L"빠른 배율 (%, Ctrl)" },   // MK_FAST
    { L"單擊方向鍵：滑鼠移動 1 像素，用於精準對齊。\n長按方向鍵超過「長按判定門檻」後開始加速：速度從「起始速度」開始，隨按住的時間依「加速度」增加，最高到「最大速度」(線性：每秒增加固定的速度；指數：越按越快)。\n同時按下兩個方向鍵為斜向移動 (斜向速度與單向相同)。修飾鍵的倍率套用在最後的速度上 (Ctrl 不受最大速度限制)。\n啟用後會接管所選的 4 個按鍵 (遊戲與其他程式都收不到)；按住 Alt 或 Windows 鍵時，以及本工具的視窗在前景時，不會接管。",
      L"单击方向键：鼠标移动 1 像素，用于精准对齐。\n长按方向键超过「长按判定门槛」后开始加速：速度从「起始速度」开始，随按住的时间按「加速度」增加，最高到「最大速度」(线性：每秒增加固定的速度；指数：越按越快)。\n同时按下两个方向键为斜向移动 (斜向速度与单向相同)。修饰键的倍率应用在最后的速度上 (Ctrl 不受最大速度限制)。\n启用后会接管所选的 4 个按键 (游戏与其他程序都收不到)；按住 Alt 或 Windows 键时，以及本工具的窗口在前台时，不会接管。",
      L"Tap a direction key to move the pointer 1 px, for precise alignment.\nHold it past the hold threshold to start accelerating: the speed begins at the start speed and grows with the time held according to the acceleration, up to the max speed (linear: a fixed amount per second; exponential: faster and faster).\nPressing two direction keys moves diagonally (at the same speed as a single key). The modifier multipliers are applied to the final speed (Ctrl is not limited by the max speed).\nWhile enabled, the four selected keys are taken over (the game and other programs no longer receive them); they are not taken over while Alt or the Windows key is held, or while this tool's own window is in the foreground.",
      L"方向キーを 1 回押すと、ポインターが 1 ピクセル移動します (正確な位置合わせ用)。\n「長押し判定のしきい値」を超えて押し続けると加速を始めます。速度は「開始速度」から始まり、押している時間に応じて「加速度」で増え、「最大速度」で止まります (線形：毎秒一定量ずつ増加、指数：どんどん速くなる)。\n方向キーを 2 つ同時に押すと斜めに移動します (斜めの速度は 1 方向と同じ)。修飾キーの倍率は最終的な速度に適用されます (Ctrl は最大速度の制限を受けません)。\n有効にすると選択した 4 つのキーを占有します (ゲームや他のプログラムには届きません)。Alt キーまたは Windows キーを押している間と、このツールのウィンドウが最前面にあるときは占有しません。",
      L"방향 키를 한 번 누르면 포인터가 1픽셀 이동합니다 (정밀한 위치 맞춤용).\n'길게 누름 판정 시간'을 넘겨 계속 누르면 가속이 시작됩니다. 속도는 '시작 속도'에서 출발해 누른 시간에 따라 '가속도'만큼 늘어나며 '최대 속도'에서 멈춥니다 (선형: 초당 일정량 증가, 지수: 점점 더 빨라짐).\n방향 키 두 개를 동시에 누르면 대각선으로 이동합니다 (대각선 속도는 한 방향일 때와 같음). 보조 키 배율은 최종 속도에 적용됩니다 (Ctrl은 최대 속도 제한을 받지 않음).\n사용 중에는 선택한 4개 키를 가로챕니다 (게임과 다른 프로그램은 받지 못함). Alt 키나 Windows 키를 누르고 있을 때와 이 도구의 창이 전면에 있을 때는 가로채지 않습니다." },   // MK_NOTE
    { L"畫面鏡像", L"画面镜像", L"Screen mirror", L"画面ミラー", L"화면 미러" },   // M_MIR
    { L"啟用畫面鏡像", L"启用画面镜像", L"Enable screen mirror", L"画面ミラーを有効にする", L"화면 미러 사용" },   // MIR_MASTER
    { L"畫面鏡像設定...", L"画面镜像设置...", L"Screen mirror settings...", L"画面ミラーの設定...", L"화면 미러 설정..." },   // MIR_SETTINGS
    { L"鏡像組別", L"镜像组别", L"Mirror groups", L"ミラーグループ", L"미러 그룹" },   // MIR_G_GROUP
    { L"鏡像來源 (遊戲視窗客戶區，不含標題列與邊框；左上角為原點)", L"镜像来源 (游戏窗口客户区，不含标题栏和边框；左上角为原点)", L"Mirror source (game window client area, without title bar and border; origin = top-left)", L"ミラー取得元 (ゲームウィンドウのクライアント領域。タイトルバーと枠を除く。左上が原点)", L"미러 원본 (게임 창 클라이언트 영역, 제목 표시줄과 테두리 제외. 왼쪽 위가 원점)" },   // MIR_G_SRC
    { L"鏡像目標", L"镜像目标", L"Mirror destination", L"ミラー表示先", L"미러 표시 위치" },   // MIR_G_DST
    { L"更新", L"刷新", L"Update", L"更新", L"업데이트" },   // MIR_G_UPD
    { L"寬", L"宽", L"W", L"幅", L"너비" },   // MIR_W
    { L"高", L"高", L"H", L"高さ", L"높이" },   // MIR_H
    { L"視窗縮放時", L"窗口缩放时", L"When resized", L"サイズ変更時", L"창 크기 변경 시" },   // MIR_SCALE_MODE
    { L"固定像素", L"固定像素", L"Fixed pixels", L"固定ピクセル", L"고정 픽셀" },   // MIR_SM_FIXED
    { L"依比例", L"按比例", L"Proportional", L"比率に合わせる", L"비율에 맞춤" },   // MIR_SM_PROP
    { L"在畫面上編輯...", L"在画面上编辑...", L"Edit on screen...", L"画面上で編集...", L"화면에서 편집..." },   // MIR_EDIT
    { L"置頂", L"置顶", L"Always on top", L"最前面", L"항상 위" },   // MIR_TOPMOST
    { L"滑鼠穿透", L"鼠标穿透", L"Click-through", L"クリック透過", L"클릭 통과" },   // MIR_THROUGH
    { L"深色邊框", L"深色边框", L"Dark border", L"濃い枠線", L"어두운 테두리" },   // MIR_BORDER
    { L"僅畫面有變化時才更新 (省資源)", L"仅画面有变化时才刷新 (省资源)", L"Update only when the picture changes (saves resources)", L"画面が変化したときのみ更新 (省リソース)", L"화면이 바뀔 때만 업데이트 (리소스 절약)" },   // MIR_ONLYCHG
    { L"目標實際大小：%d x %d 像素", L"目标实际大小：%d x %d 像素", L"Actual destination size: %d x %d px", L"表示先の実際のサイズ: %d x %d ピクセル", L"실제 표시 크기: %d x %d 픽셀" },   // MIR_INFO_FMT
    { L"比例基準 (編輯時的遊戲客戶區大小)：%d x %d", L"比例基准 (编辑时的游戏客户区大小)：%d x %d", L"Proportional baseline (game client size when edited): %d x %d", L"比率の基準 (編集時のゲームのクライアント領域): %d x %d", L"비율 기준 (편집 시 게임 클라이언트 크기): %d x %d" },   // MIR_REF_FMT
    { L"比例基準尚未記錄：請在遊戲執行時用「在畫面上編輯」儲存一次座標。", L"比例基准尚未记录：请在游戏运行时用“在画面上编辑”保存一次坐标。", L"No proportional baseline yet: run the game and save the coordinates once with \"Edit on screen\".", L"比率の基準が未記録です。ゲーム実行中に「画面上で編集」で座標を一度保存してください。", L"비율 기준이 아직 없습니다. 게임 실행 중에 '화면에서 편집'으로 좌표를 한 번 저장해 주세요." },   // MIR_REF_NONE
    { L"遊戲目前是「全螢幕模式」(獨佔全螢幕)，無法擷取畫面 (會是黑畫面)。請改用「無邊框全視窗模式」或「視窗模式」。", L"游戏当前是“全屏模式”(独占全屏)，无法截取画面 (会是黑屏)。请改用“无边框全窗口模式”或“窗口模式”。", L"The game is in exclusive fullscreen mode, so its picture cannot be captured (black screen). Switch to borderless fullscreen or windowed mode.", L"ゲームは排他的フルスクリーンのため画面を取得できません (黒い画面になります)。ボーダーレス全画面またはウィンドウモードに切り替えてください。", L"게임이 전체 화면(독점) 모드라서 화면을 캡처할 수 없습니다 (검은 화면). 테두리 없는 전체 창 모드 또는 창 모드로 바꿔 주세요." },   // MIR_EXCL_STATUS
    { L"畫面鏡像：遊戲是全螢幕模式，無法擷取", L"画面镜像：游戏是全屏模式，无法截取", L"Screen mirror: the game is in exclusive fullscreen and cannot be captured", L"画面ミラー: ゲームが排他的フルスクリーンのため取得できません", L"화면 미러: 게임이 전체 화면(독점) 모드라 캡처할 수 없습니다" },   // MIR_EXCL_TOAST
    { L"• 所有變更按「套用」或「確定」才會生效並儲存。\n• 只在遊戲視窗為前景時鏡像；遊戲不在前景 (含最小化、關閉) 時暫停並隱藏目標。\n• 目標視窗及本工具的其他疊加視窗不會被擷取 (不會鏡像到自己，錄影軟體也看不到它)。\n• 「在畫面上編輯」：綠框 = 來源、藍框 = 目標位置，拖曳後按「儲存座標」。", L"• 所有更改按“应用”或“确定”后才会生效并保存。\n• 只在游戏窗口为前台时镜像；游戏不在前台 (含最小化、关闭) 时暂停并隐藏目标。\n• 目标窗口及本工具的其他叠加窗口不会被截取 (不会镜像到自己，录屏软件也看不到它)。\n• “在画面上编辑”：绿框 = 来源、蓝框 = 目标位置，拖动后按“保存坐标”。", L"• All changes take effect and are saved only after you click Apply or OK.\n• Mirroring runs only while the game window is in the foreground; otherwise it pauses and the destination is hidden (also when minimized or closed).\n• The destination window and this tool's other overlay windows are not captured (it never mirrors itself, and recorders cannot see it).\n• \"Edit on screen\": green box = source, blue box = destination; drag them, then click \"Save position\".", L"• すべての変更は「適用」または「OK」を押すと有効になり保存されます。\n• ゲームウィンドウが前面のときのみミラーします。前面でない場合 (最小化・終了を含む) は一時停止して表示先を隠します。\n• 表示先ウィンドウと本ツールの他のオーバーレイウィンドウはキャプチャされません (自分自身を映さず、録画ソフトにも映りません)。\n• 「画面上で編集」: 緑枠 = 取得元、青枠 = 表示先。ドラッグして「座標を保存」を押します。", L"• 모든 변경은 '적용' 또는 '확인'을 눌러야 적용되고 저장됩니다.\n• 게임 창이 전면일 때만 미러합니다. 전면이 아니면 (최소화·종료 포함) 일시 정지하고 표시 창을 숨깁니다.\n• 표시 창과 이 도구의 다른 오버레이 창은 캡처되지 않습니다 (자기 자신을 비추지 않고, 녹화 프로그램에도 보이지 않음).\n• '화면에서 편집': 초록 상자 = 원본, 파란 상자 = 표시 위치. 드래그한 뒤 '좌표 저장'을 누르세요." },   // MIR_NOTE
    { L"正在設定：%s", L"正在设置：%s", L"Editing: %s", L"設定中: %s", L"설정 중: %s" },   // MIR_EDIT_TITLE
    { L"綠框：拖曳覆蓋要鏡像的區塊 (拖邊緣可縮放)\n藍框：拖曳到要顯示鏡像的位置 (大小 = 來源 x 放大比例)\n點選框後框會變成黃色，可用方向鍵微調位置 (按住 Shift = 一次 10 像素)\n按 Esc 取消編輯 (可拖曳此橫幅移開)", L"绿框：拖动覆盖要镜像的区块 (拖边缘可缩放)\n蓝框：拖动到要显示镜像的位置 (大小 = 来源 x 放大比例)\n点选框后框会变成黄色，可用方向键微调位置 (按住 Shift = 一次 10 像素)\n按 Esc 取消编辑 (可拖动此横幅移开)", L"Green: drag over the area to mirror (drag the edges to resize)\nBlue: drag to where the mirror should appear (size = source x zoom)\nClick a box to select it (it turns yellow), then nudge it with the arrow keys (hold Shift = 10 px)\nPress Esc to cancel (drag this banner to move it)", L"緑枠: ミラーする領域に重ねる (端をドラッグでサイズ変更)\n青枠: ミラーを表示する位置へドラッグ (大きさ = 取得元 x 倍率)\n枠をクリックすると黄色になり、矢印キーで位置を微調整できます (Shift 押しながら = 10 ピクセル)\nEsc キーで取り消し (このバナーもドラッグで移動できます)", L"초록 상자: 미러할 영역 위로 드래그 (가장자리로 크기 조절)\n파란 상자: 미러를 표시할 위치로 드래그 (크기 = 원본 x 배율)\n상자를 클릭하면 노란색으로 바뀌며, 방향키로 위치를 미세 조정할 수 있습니다 (Shift 누르면 10픽셀)\nEsc 키로 취소 (이 배너도 드래그로 이동 가능)" },   // MIR_EDIT_HINT
    { L"儲存座標", L"保存坐标", L"Save position", L"座標を保存", L"좌표 저장" },   // MIR_EDIT_SAVE
    { L"鏡像來源 (遊戲視窗:", L"镜像来源 (游戏窗口:", L"Source (game window:", L"取得元 (ゲームウィンドウ:", L"원본 (게임 창:" },   // MIR_FRAME_SRC
    { L"鏡像目標 (螢幕座標:", L"镜像目标 (屏幕坐标:", L"Mirror target (screen:", L"ミラー表示先 (画面座標:", L"미러 대상 (화면 좌표:" },   // MIR_FRAME_DST
    { L"預覽", L"预览", L"Preview", L"プレビュー", L"미리보기" },   // MIR_EDIT_PREVIEW
    { L"滑鼠鍵 (輸入方式)", L"鼠标键 (输入方式)", L"Mouse keys (input)", L"マウスキー (入力方式)", L"마우스 키 (입력 방식)" },   // M_MKX
    { L"輸入方式", L"输入方式", L"Input handling", L"入力方式", L"입력 방식" },   // MKX_G_INPUT
    { L"攔截原本的輸入 (取消勾選 = 旁聽模式：用 Raw Input 接收按鍵，按鍵仍會送給遊戲與其他程式)", L"拦截原本的输入 (取消勾选 = 旁听模式：用 Raw Input 接收按键，按键仍会发送给游戏和其他程序)", L"Block the original key input (unchecked = listen-only mode via Raw Input: keys still reach the game and other programs)", L"元のキー入力をブロックする (チェックなし = 傍受モード: Raw Input で受け取り、キーはゲームなどにも届きます)", L"원래 키 입력 차단 (체크 해제 = 청취 모드: Raw Input으로 받으며 키가 게임과 다른 프로그램에도 전달됨)" },   // MKX_INTERCEPT
    { L"接受遠端控制 / 其他程式模擬的按鍵", L"接受远程控制 / 其他程序模拟的按键", L"Accept keys simulated by remote control / other programs", L"リモート操作 / 他のプログラムが送るキーを受け付ける", L"원격 제어 / 다른 프로그램이 보낸 키 허용" },   // MKX_SIM
    { L"模擬的方向鍵不檢查「擴充」旗標 (部分遠端軟體送出的方向鍵沒有這個旗標)", L"模拟的方向键不检查“扩展”标志 (部分远程软件发送的方向键没有这个标志)", L"Do not require the \"extended\" flag for simulated arrow keys (some remote tools send arrow keys without it)", L"シミュレートされた方向キーは「拡張」フラグを確認しない (一部のリモートツールはこのフラグなしで送ります)", L"시뮬레이션된 방향키는 '확장' 플래그를 확인하지 않음 (일부 원격 도구는 이 플래그 없이 보냄)" },   // MKX_LOOSE
    { L"游標移動方式", L"光标移动方式", L"Cursor movement", L"カーソルの移動方法", L"커서 이동 방식" },   // MKX_MOVE
    { L"直接設定游標位置 (預設)", L"直接设置光标位置 (默认)", L"Set cursor position directly (default)", L"カーソル位置を直接設定 (既定)", L"커서 위치 직접 설정 (기본)" },   // MKX_MOVE_0
    { L"模擬滑鼠輸入 (SendInput)", L"模拟鼠标输入 (SendInput)", L"Simulate mouse input (SendInput)", L"マウス入力をシミュレート (SendInput)", L"마우스 입력 시뮬레이션 (SendInput)" },   // MKX_MOVE_1
    { L"診斷", L"诊断", L"Diagnostics", L"診断", L"진단" },   // MKX_G_DIAG
    { L"記錄按鍵事件 (顯示在「關於」頁的記錄，診斷用)", L"记录按键事件 (显示在“关于”页的记录，诊断用)", L"Log key events (shown in the About page log, for diagnosis)", L"キーイベントを記録 (「バージョン情報」ページの記録に表示。診断用)", L"키 이벤트 기록 (정보 페이지의 기록에 표시, 진단용)" },   // MKX_DEBUG
    { L"• 攔截 (預設)：用全域鍵盤勾點接管所選按鍵，遊戲與其他程式收不到這些按鍵。取消勾選則改用旁聽模式：滑鼠鍵照常運作，但按鍵仍會送給遊戲 (例如用 WASD 時角色也會跟著移動)。\n• 用遠端控制 (Parsec、Chrome 遠端桌面、AnyDesk 等) 操作時，按鍵通常是遠端軟體「模擬」的，請勾選「接受遠端控制 / 其他程式模擬的按鍵」。部分軟體送出的方向鍵沒有「擴充」旗標，這時請一併勾選第三項。\n• 遠端時游標沒有移動的話，可以改試「模擬滑鼠輸入 (SendInput)」。\n• 診斷：勾選後操作一次方向鍵 / WASD，再到「關於」頁查看記錄 (按鍵碼、是否為模擬按鍵、是否被處理)，記錄不會寫入檔案。", L"• 拦截 (默认)：用全局键盘钩子接管所选按键，游戏和其他程序收不到这些按键。取消勾选则改用旁听模式：鼠标键照常运作，但按键仍会发送给游戏 (例如用 WASD 时角色也会跟着移动)。\n• 用远程控制 (Parsec、Chrome 远程桌面、AnyDesk 等) 操作时，按键通常是远程软件“模拟”的，请勾选“接受远程控制 / 其他程序模拟的按键”。部分软件发送的方向键没有“扩展”标志，这时请一并勾选第三项。\n• 远程时光标没有移动的话，可以改试“模拟鼠标输入 (SendInput)”。\n• 诊断：勾选后操作一次方向键 / WASD，再到“关于”页查看记录 (按键码、是否为模拟按键、是否被处理)，记录不会写入文件。", L"• Blocking (default): a global keyboard hook takes over the chosen keys, so the game and other programs do not receive them. Unchecked = listen-only mode: mouse keys still work, but the keys also reach the game (for example your character moves too when you use WASD).\n• When controlled remotely (Parsec, Chrome Remote Desktop, AnyDesk, ...), the keys are usually \"simulated\" by the remote software, so check \"Accept keys simulated by remote control / other programs\". Some tools send arrow keys without the \"extended\" flag; in that case also check the third option.\n• If the cursor does not move while remote, try \"Simulate mouse input (SendInput)\".\n• Diagnostics: after checking it, press an arrow key / WASD once and read the log in the About page (key code, whether simulated, whether handled). The log is not written to a file.", L"• ブロック (既定): グローバルキーボードフックで選んだキーを取り込み、ゲームなどには届きません。チェックを外すと傍受モード: マウスキーは動作しますが、キーはゲームにも届きます (例: WASD を使うとキャラクターも動きます)。\n• リモート操作 (Parsec、Chrome リモートデスクトップ、AnyDesk など) では、キーはリモートソフトが「シミュレート」して送ることが多いため、「リモート操作 / 他のプログラムが送るキーを受け付ける」をオンにしてください。一部のソフトは「拡張」フラグなしで方向キーを送るので、その場合は 3 つ目もオンにします。\n• リモート中にカーソルが動かない場合は「マウス入力をシミュレート (SendInput)」を試してください。\n• 診断: オンにして方向キー / WASD を一度押し、「バージョン情報」ページの記録 (キーコード、シミュレートかどうか、処理されたか) を確認します。記録はファイルに保存されません。", L"• 차단 (기본): 전역 키보드 후크로 선택한 키를 가로채므로 게임과 다른 프로그램은 이 키를 받지 못합니다. 체크 해제 = 청취 모드: 마우스 키는 동작하지만 키가 게임에도 전달됩니다 (예: WASD를 쓰면 캐릭터도 함께 움직임).\n• 원격 제어 (Parsec, Chrome 원격 데스크톱, AnyDesk 등)로 조작할 때는 키를 원격 소프트웨어가 '시뮬레이션'해서 보내는 경우가 많으므로 '원격 제어 / 다른 프로그램이 보낸 키 허용'을 체크하세요. 일부 소프트웨어는 '확장' 플래그 없이 방향키를 보내므로 그때는 세 번째 항목도 체크하세요.\n• 원격에서 커서가 움직이지 않으면 '마우스 입력 시뮬레이션 (SendInput)'을 시도해 보세요.\n• 진단: 체크한 뒤 방향키 / WASD를 한 번 누르고 정보 페이지의 기록 (키 코드, 시뮬레이션 여부, 처리 여부)을 확인하세요. 기록은 파일에 저장되지 않습니다." },   // MKX_NOTE
    { L"啟用 / 關閉圖片置頂", L"启用 / 关闭图片置顶", L"Enable / disable pinned images", L"画像の最前面表示の有効 / 無効を切り替え", L"이미지 항상 위에 켜기 / 끄기" },   // DBL_IMG
    { L"啟用 / 關閉計時工具", L"启用 / 关闭计时工具", L"Enable / disable timer tools", L"タイマーツールの有効 / 無効を切り替え", L"타이머 도구 켜기 / 끄기" },   // DBL_TMR
    { L"啟用 / 關閉放大鏡", L"启用 / 关闭放大镜", L"Enable / disable magnifier", L"拡大鏡の有効 / 無効を切り替え", L"돋보기 켜기 / 끄기" },   // DBL_MAG
    { L"啟用 / 關閉滑鼠鍵", L"启用 / 关闭鼠标键", L"Enable / disable mouse keys", L"マウスキーの有効 / 無効を切り替え", L"마우스 키 켜기 / 끄기" },   // DBL_MK
    { L"啟用 / 關閉畫面鏡像", L"启用 / 关闭画面镜像", L"Enable / disable screen mirror", L"画面ミラーの有効 / 無効を切り替え", L"화면 미러 켜기 / 끄기" },   // DBL_MIR
    { L"輸入方式進階設定...", L"输入方式高级设置...", L"Advanced input options...", L"入力方式の詳細設定...", L"입력 방식 고급 설정..." },   // MK_ADV
    { L"« 返回滑鼠鍵", L"« 返回鼠标键", L"« Back to mouse keys", L"« マウスキーに戻る", L"« 마우스 키로 돌아가기" },   // MKX_BACK
    { L"按滑鼠中鍵進入取色模式 (點擊 RGB / HEX 複製)", L"按鼠标中键进入取色模式 (点击 RGB / HEX 复制)", L"Middle click enters color pick mode (click RGB / HEX to copy)", L"マウスの中ボタンでスポイトモードに入る (RGB / HEX をクリックでコピー)", L"마우스 가운데 버튼으로 색상 추출 모드 진입 (RGB / HEX 클릭 시 복사)" },   // MAG_PICK
    { L"取色模式", L"取色模式", L"Color pick mode", L"スポイトモード", L"색상 추출 모드" },   // MAG_PICK_TITLE
    { L"染色小幫手", L"染色小帮手", L"Dye helper", L"染色ヘルパー", L"염색 도우미" },   // M_DYE
    { L"開啟 / 關閉染色小幫手", L"打开 / 关闭染色小帮手", L"Open / close dye helper", L"染色ヘルパーを開く / 閉じる", L"염색 도우미 열기 / 닫기" },   // DBL_DYE
    { L"染色小幫手", L"染色小帮手", L"Dye helper", L"染色ヘルパー", L"염색 도우미" },   // DYE_TITLE
    { L"目標顏色", L"目标颜色", L"Target color", L"目標の色", L"목표 색상" },   // DYE_TARGET
    { L"染劑類型", L"染剂类型", L"Dye type", L"染料タイプ", L"염색 유형" },   // DYE_TYPELBL
    { L"顏色色碼", L"颜色色码", L"Color code", L"カラーコード", L"색상 코드" },   // DYE_COLORCODE
    { L"隨機", L"随机", L"Random", L"ランダム", L"무작위" },   // DYE_PICK
    { L"五色選色", L"五色选色", L"5 colors", L"5色選択", L"5색 선택" },   // DYE_TYPE5
    { L"單一選色", L"单一选色", L"Single", L"単色選択", L"단일 색상" },   // DYE_TYPE1
    { L"一般模式", L"一般模式", L"Normal mode", L"通常モード", L"일반 모드" },   // DYE_MODE0
    { L"近似模式", L"近似模式", L"Similar mode", L"近似モード", L"유사 모드" },   // DYE_MODE1
    { L"自動挑選", L"自动挑选", L"Auto pick", L"自動選択", L"자동 선택" },   // DYE_MODE2
    { L"選擇模式", L"选择模式", L"Select mode", L"モード選択", L"모드 선택" },   // DYE_SELMODE
    { L"常用顏色 (右鍵 = 存入目標顏色)", L"常用颜色 (右键 = 存入目标颜色)", L"Favorite colors (right click = save target)", L"よく使う色 (右クリック = 目標色を保存)", L"즐겨찾는 색 (우클릭 = 목표 색 저장)" },   // DYE_FAVTITLE
    { L"歷史色彩記錄 (右鍵 = 刪除顏色)", L"历史颜色记录 (右键 = 删除颜色)", L"Color history (right click = delete)", L"色の履歴 (右クリック = 削除)", L"색상 기록 (우클릭 = 삭제)" },   // DYE_HISTTITLE
    { L"無", L"无", L"None", L"なし", L"없음" },   // DYE_NONE
    { L"刪除所有歷史記錄", L"删除所有历史记录", L"Delete all history", L"履歴をすべて削除", L"모든 기록 삭제" },   // DYE_TRASHTIP
    { L"左鍵：選擇目標顏色\n右鍵：把目標顏色加入歷史色彩\n輸入框：可輸入自訂色碼\n隨機按鈕：可產生隨機的目標顏色", L"左键：选择目标颜色\n右键：把目标颜色加入历史颜色记录\n输入框：可输入自定义色码\n随机按钮：可产生随机的目标颜色", L"Left click: pick the target color\nRight click: add the target color to the history\nInput box: type a custom color code\nRandom button: generates a random target color", L"左クリック：目標色を選択\n右クリック：目標色を履歴に追加\n入力欄：カラーコードを直接入力できます\nランダムボタン：ランダムな目標色を作ります", L"좌클릭: 목표 색상 선택\n우클릭: 목표 색상을 기록에 추가\n입력란: 색상 코드를 직접 입력할 수 있습니다\n무작위 버튼: 무작위 목표 색상을 만듭니다" },   // DYE_TIP_SWATCH
    { L"一般模式：找出取樣點的顏色和目標顏色「完全相同」的游標位置，符合的取樣點越多越優先。\n適合目標顏色剛好存在於色盤上的情況。", L"一般模式：找出取样点的颜色和目标颜色“完全相同”的光标位置，符合的取样点越多越优先。\n适合目标颜色正好存在于色盘上的情况。", L"Normal mode: finds cursor positions where the sampled colors are exactly the target color; more matching samples come first.\nUse it when the target color exists on the wheel.", L"通常モード：サンプル点の色が目標色と「完全に一致」するカーソル位置を探します。一致するサンプル点が多いほど優先されます。\n目標色がホイール上にある場合に向いています。", L"일반 모드: 샘플링 지점의 색이 목표 색상과 '완전히 같은' 커서 위치를 찾으며, 일치하는 지점이 많을수록 우선합니다.\n목표 색상이 색상 휠에 있을 때 적합합니다." },   // DYE_TIP_MODE0
    { L"近似模式：找出取樣點的顏色「最接近」目標顏色的游標位置，可選擇排序方式與色差公式。\n適合色盤上沒有完全相同的顏色時。", L"近似模式：找出取样点的颜色“最接近”目标颜色的光标位置，可选择排序方式与色差公式。\n适合色盘上没有完全相同的颜色时。", L"Similar mode: finds cursor positions where the sampled colors are closest to the target color. You can choose the sorting method and the color-difference formula.\nUse it when no exact match exists.", L"近似モード：サンプル点の色が目標色に「最も近い」カーソル位置を探します。並べ替え方法と色差の計算式を選べます。\n完全に一致する色がない場合に向いています。", L"유사 모드: 샘플링 지점의 색이 목표 색상과 '가장 가까운' 커서 위치를 찾습니다. 정렬 방식과 색차 공식을 선택할 수 있습니다.\n완전히 같은 색이 없을 때 적합합니다." },   // DYE_TIP_MODE1
    { L"自動挑選：自動重複「換一張新色盤並搜尋」，直到有足夠多的取樣點與目標顏色完全相同 (或按停止)，找到後可自動選取顏色。\n只有五色選色可用。", L"自动挑选：自动重复“换一张新色盘并搜索”，直到有足够多的取样点与目标颜色完全相同 (或按停止)，找到后可自动选取颜色。\n只有五色选色可用。", L"Auto pick: repeatedly gets a new color wheel and searches until enough samples exactly match the target color (or you press Stop), then can click automatically.\nAvailable for 5-color dye only.", L"自動選択：「新しいホイールに切り替えて検索」を、十分な数のサンプル点が目標色と完全に一致するまで (または停止するまで) 自動で繰り返し、見つかったら自動で選択できます。\n5色選択のみ使用できます。", L"자동 선택: '새 색상 휠로 교체 후 검색'을 충분한 수의 샘플링 지점이 목표 색상과 완전히 같아질 때까지 (또는 중지할 때까지) 자동으로 반복하며, 찾으면 자동으로 선택할 수 있습니다.\n5색 선택에서만 사용할 수 있습니다." },   // DYE_TIP_MODE2
    { L"歐式距離：速度最快，但 RGB 三個通道一視同仁，跟人眼感受常有落差，可能距離小卻看起來差很多。", L"欧氏距离：速度最快，但 RGB 三个通道一视同仁，与人眼感受常有落差，可能距离小却看起来差很多。", L"Euclidean: the fastest, but treats R, G and B equally, so it often disagrees with human perception: a small distance can still look very different.", L"ユークリッド距離：最も高速ですが、RGB の3チャンネルを同等に扱うため人間の感覚とずれることが多く、距離が小さくても見た目が大きく違う場合があります。", L"유클리드 거리: 가장 빠르지만 RGB 세 채널을 똑같이 취급해 사람의 눈과 차이가 나는 경우가 많고, 거리가 작아도 많이 달라 보일 수 있습니다." },   // DYE_TIP_ALGO0
    { L"Redmean：速度幾乎和歐式距離一樣，經過加權後較貼近人眼，是速度與準確度的最佳折衷。\n距離值換算：Redmean 門檻 = 接近距離 × √3", L"Redmean：速度几乎和欧氏距离一样，经过加权后更贴近人眼，是速度与准确度的最佳折衷。\n距离值换算：Redmean 门槛 = 接近距离 × √3", L"Redmean: almost as fast as Euclidean, and its weighting is closer to human vision, the best compromise between speed and accuracy.\nDistance conversion: Redmean threshold = Distance x √3", L"Redmean：ユークリッド距離とほぼ同じ速さで、重み付けにより人間の目に近く、速度と精度の最適な折衷案です。\n距離の換算：Redmean のしきい値 = 距離 × √3", L"Redmean: 유클리드 거리와 거의 같은 속도이면서 가중치 덕분에 사람의 눈에 더 가까워 속도와 정확도의 최선의 절충안입니다.\n거리 환산: Redmean 기준값 = 거리 × √3" },   // DYE_TIP_ALGO1
    { L"Lab ΔE (CIEDE2000)：耗時較長，但最貼近人眼感受，準確度最高。\n距離值換算：Lab ΔE 門檻 = 接近距離 ÷ 4.5", L"Lab ΔE (CIEDE2000)：耗时较长，但最贴近人眼感受，准确度最高。\n距离值换算：Lab ΔE 门槛 = 接近距离 ÷ 4.5", L"Lab ΔE (CIEDE2000): slower, but closest to human perception and the most accurate.\nDistance conversion: Lab ΔE threshold = Distance / 4.5", L"Lab ΔE (CIEDE2000)：時間はかかりますが、人間の感覚に最も近く精度が最も高い方式です。\n距離の換算：Lab ΔE のしきい値 = 距離 ÷ 4.5", L"Lab ΔE (CIEDE2000): 시간이 더 걸리지만 사람의 눈에 가장 가깝고 정확도가 가장 높습니다.\n거리 환산: Lab ΔE 기준값 = 거리 ÷ 4.5" },   // DYE_TIP_ALGO2
    { L"最近似結果：不設距離門檻，直接依取樣點與目標顏色的距離由近到遠排序 (每個位置看取樣點中最接近的那一個)。\n「接近距離」與「最少符合」不會用到。", L"最近似结果：不设距离门槛，直接依取样点与目标颜色的距离由近到远排序 (每个位置看取样点中最接近的那一个)。\n“接近距离”与“最少符合”不会用到。", L"Closest result: no distance threshold; positions are sorted by how close their nearest sampling point is to the target color.\nDistance and Min match are not used.", L"最も近い結果：距離のしきい値を使わず、各位置で最も目標色に近いサンプル点の距離が小さい順に並べます。\n「距離」と「最少一致」は使いません。", L"가장 가까운 결과: 거리 기준 없이, 각 위치에서 목표 색상에 가장 가까운 샘플링 지점의 거리가 작은 순으로 정렬합니다.\n'거리'와 '최소 일치'는 사용하지 않습니다." },   // DYE_TIP_NEAR0
    { L"最多接近色：依「距離在固定值 (歐式 20) 以內的取樣點數量」由多到少排序，數量相同再比最接近的距離。\n「接近距離」與「最少符合」不會用到。", L"最多接近色：依“距离在固定值 (欧氏 20) 以内的取样点数量”由多到少排序，数量相同再比最接近的距离。\n“接近距离”与“最少符合”不会用到。", L"Most close colors: sorted by how many sampling points are within a fixed distance (Euclidean 20), then by the nearest distance.\nDistance and Min match are not used.", L"近い色が最多：距離が固定値 (ユークリッド 20) 以内のサンプル点の数が多い順に並べ、同数なら最も近い距離で比べます。\n「距離」と「最少一致」は使いません。", L"가까운 색 최다: 거리가 고정값 (유클리드 20) 이내인 샘플링 지점이 많은 순으로 정렬하고, 같으면 가장 가까운 거리로 비교합니다.\n'거리'와 '최소 일치'는 사용하지 않습니다." },   // DYE_TIP_NEAR1
    { L"自訂接近色：同「最多接近色」，但距離門檻使用你輸入的「接近距離」，而且至少要有「最少符合」指定數量的取樣點在距離內才會列入。", L"自定义接近色：同“最多接近色”，但距离门槛使用你输入的“接近距离”，而且至少要有“最少符合”指定数量的取样点在距离内才会列入。", L"Custom distance: like Most close colors, but uses the Distance you enter, and only positions with at least Min match sampling points within it are listed.", L"カスタム距離：「近い色が最多」と同じですが、入力した「距離」をしきい値にし、「最少一致」で指定した数以上のサンプル点が距離内にある位置だけを表示します。", L"사용자 지정 거리: '가까운 색 최다'와 같지만 입력한 '거리'를 기준으로 하며, '최소 일치'로 지정한 수 이상의 샘플링 지점이 거리 안에 있는 위치만 표시합니다." },   // DYE_TIP_NEAR2
    { L"目前挑選顏色", L"当前挑选颜色", L"Currently picked colors", L"現在選択中の色", L"현재 선택 색상" },   // DYE_CURTITLE
    { L"狀態", L"状态", L"Status", L"状態", L"상태" },   // DYE_STATUSBOX
    { L"近似模式設定", L"近似模式设置", L"Similar mode settings", L"近似モードの設定", L"유사 모드 설정" },   // DYE_NEARSET
    { L"一般模式設定", L"一般模式设置", L"Normal mode settings", L"通常モードの設定", L"일반 모드 설정" },   // DYE_NORMALSET
    { L"最近似結果", L"最近似结果", L"Closest result", L"最も近い結果", L"가장 가까운 결과" },   // DYE_NEAR0
    { L"最多接近色", L"最多接近色", L"Most close colors", L"近い色が最多", L"가까운 색 최다" },   // DYE_NEAR1
    { L"自訂接近色", L"自定义接近色", L"Custom distance", L"カスタム距離", L"사용자 지정 거리" },   // DYE_NEAR2
    { L"歐式距離", L"欧氏距离", L"Euclidean", L"ユークリッド", L"유클리드" },   // DYE_ALGO0
    { L"Redmean", L"Redmean", L"Redmean", L"Redmean", L"Redmean" },   // DYE_ALGO1
    { L"Lab ΔE", L"Lab ΔE", L"Lab ΔE", L"Lab ΔE", L"Lab ΔE" },   // DYE_ALGO2
    { L"接近距離", L"接近距离", L"Distance", L"距離", L"거리" },   // DYE_NEARDIST
    { L"自動挑選設定", L"自动挑选设置", L"Auto pick settings", L"自動選択の設定", L"자동 선택 설정" },   // DYE_AUTOSET
    { L"符合之後選取顏色", L"符合之后选取颜色", L"Click when matched", L"一致したら色を選択", L"일치하면 색상 선택" },   // DYE_AUTOCLICK
    { L"部位選擇", L"部位选择", L"Part", L"部位", L"부위" },   // DYE_PARTSEL
    { L"最少符合", L"最少符合", L"Min match", L"最少一致", L"최소 일치" },   // DYE_NEED
    { L"%d個", L"%d个", L"%d", L"%d個", L"%d개" },   // DYE_NEEDFMT
    { L"重試次數", L"重试次数", L"Retries", L"再試行", L"재시도" },   // DYE_TRYSEL
    { L"∞", L"∞", L"∞", L"∞", L"∞" },   // DYE_UNLIM
    { L"開始", L"开始", L"Start", L"開始", L"시작" },   // DYE_START
    { L"上一個", L"上一个", L"Previous", L"前へ", L"이전" },   // DYE_PREV
    { L"下一個", L"下一个", L"Next", L"次へ", L"다음" },   // DYE_NEXT
    { L"停止", L"停止", L"Stop", L"停止", L"중지" },   // DYE_STOP
    { L"按鍵設定", L"按键设置", L"Hotkeys", L"キー設定", L"단축키" },   // DYE_G_KEYS
    { L"• 按鍵只在遊戲或小幫手視窗位於前景時生效，四個按鍵不可重複。\n• 勾選「攔截快捷鍵」後，這些按鍵不會再傳給遊戲；預設不勾選，遊戲仍會收到按鍵，請避開遊戲中已使用的快捷鍵。\n• 游標移動：遊戲通常需要 SendInput，只有遊戲沒反應時才改用 SetCursorPos。\n• 座標是按鈕中心，相對色盤內部左上角；只有「自動挑選」換色盤時會用到。遊戲改版後按鈕位置有變才需要調整，預設值：-95 / -38 / 140 / 40 與 126 / 478。", L"• 按键只在游戏或小助手窗口位于前台时生效，四个按键不可重复。\n• 勾选“拦截快捷键”后，这些按键不会再传给游戏；默认不勾选，游戏仍会收到按键，请避开游戏中已使用的快捷键。\n• 光标移动：游戏通常需要 SendInput，只有游戏没反应时才改用 SetCursorPos。\n• 坐标是按钮中心，相对色盘内部左上角；只有“自动挑选”换色盘时会用到。游戏改版后按钮位置有变才需要调整，默认值：-95 / -38 / 140 / 40 与 126 / 478。", L"• Hotkeys work only while the game or the helper window is in front. The four keys must be different.\n• With \"Block hotkeys\" checked, these keys are no longer passed to the game. It is off by default: the game still receives the keys, so avoid keys it already uses.\n• Cursor movement: the game usually needs SendInput. Use SetCursorPos only if the game does not react.\n• Coordinates are button centers relative to the top-left of the palette interior. They are only used when \"Auto pick\" changes the palette. Adjust them only if a game update moves the buttons. Defaults: -95 / -38 / 140 / 40 and 126 / 478.", L"• キーはゲームかヘルパーのウィンドウが前面の時だけ有効です。4 つのキーは重複できません。\n• 「ショートカットキーを遮断」を有効にすると、これらのキーはゲームに渡されません。既定はオフで、ゲームにもキーが届くため、ゲームで使用中のキーは避けてください。\n• カーソル移動：ゲームには通常 SendInput が必要です。ゲームが反応しない時だけ SetCursorPos に変えてください。\n• 座標はボタン中心で、パレット内側の左上が基準です。「自動選択」でパレットを換える時だけ使います。ゲームの更新でボタン位置が変わった時だけ調整してください。既定値：-95 / -38 / 140 / 40 と 126 / 478。", L"• 단축키는 게임 또는 도우미 창이 앞에 있을 때만 작동하며, 네 개의 키는 서로 달라야 합니다.\n• \"단축키 차단\"을 켜면 이 키들이 게임에 전달되지 않습니다. 기본값은 꺼짐이며, 게임에도 키가 전달되므로 게임에서 사용 중인 키는 피하세요.\n• 커서 이동: 게임은 보통 SendInput이 필요합니다. 게임이 반응하지 않을 때만 SetCursorPos로 바꾸세요.\n• 좌표는 버튼 중심이며 팔레트 안쪽 왼쪽 위가 기준입니다. \"자동 선택\"으로 팔레트를 바꿀 때만 사용합니다. 게임 업데이트로 버튼 위치가 바뀐 경우에만 조정하세요. 기본값: -95 / -38 / 140 / 40 및 126 / 478." },   // DYE_KEYNOTE
    { L"恢復預設按鍵", L"恢复默认按键", L"Restore default keys", L"既定のキーに戻す", L"기본 키 복원" },   // DYE_KEYRESET
    { L"染色小幫手的按鍵重複了，請讓四個按鍵各不相同。", L"染色小助手的按键重复了，请让四个按键各不相同。", L"The dye helper hotkeys are duplicated. Choose four different keys.", L"染色ヘルパーのキーが重複しています。4 つとも別のキーにしてください。", L"염색 도우미의 단축키가 중복되었습니다. 네 개를 서로 다르게 설정하세요." },   // DYE_KEYDUP
    { L"詳細設定", L"详细设置", L"Settings", L"詳細設定", L"상세 설정" },   // DYE_SETTIP
    { L"* 染色小幫手視窗已暫時隱藏，關閉設定視窗後會自動恢復", L"* 染色小助手窗口已暂时隐藏，关闭设置窗口后会自动恢复", L"* The dye helper is hidden until Settings closes.", L"* 染色ヘルパーは一時的に非表示です。設定を閉じると元に戻ります", L"* 염색 도우미는 임시로 숨겨졌으며 설정 창을 닫으면 다시 표시됩니다" },   // DYE_HIDDEN
    { L"設定視窗開啟中，染色小幫手暫時隱藏", L"设置窗口打开中，染色小助手暂时隐藏", L"Dye helper is hidden while Settings is open", L"設定ウィンドウを開いている間、染色ヘルパーは非表示です", L"설정 창이 열려 있는 동안 염색 도우미는 숨겨집니다" },   // DYE_HIDDENTIP
    { L"恢復預設座標", L"恢复默认坐标", L"Restore default coordinates", L"既定の座標に戻す", L"기본 좌표 복원" },   // DYE_GEORESET
    { L"按鈕座標", L"按钮坐标", L"Button coordinates", L"ボタン座標", L"버튼 좌표" },   // DYE_G_BTNS
    { L"正在設定：染色小幫手", L"正在设置：染色小助手", L"Editing: Dye helper", L"設定中：染色ヘルパー", L"설정 중: 염색 도우미" },   // DYEED_TITLE
    { L"綠框：色盤位置（不儲存，僅作對位用），移動時藍框會跟隨\n藍框：拖曳整框移動；拖曳框內的線只調整該座標\n點選框體或線後會變成黃色，可用方向鍵微調位置（按住 Shift = 一次 10 像素）\n按 Esc 取消編輯（可拖曳此橫幅移動）", L"绿框：色盘位置（不保存，仅作对位用），移动时蓝框会跟随\n蓝框：拖动整框移动；拖动框内的线只调整该坐标\n点选框体或线后会变成黄色，可用方向键微调位置（按住 Shift = 一次 10 像素）\n按 Esc 取消编辑（可拖动此横幅移动）", L"Green box: palette position (not saved, only for alignment). The blue boxes follow it.\nBlue box: drag the box to move it; drag a line inside to change only that coordinate.\nA clicked box or line turns yellow; nudge it with the arrow keys (Shift = 10 pixels at a time).\nPress Esc to cancel (you can drag this banner to move it).", L"緑枠：パレット位置 (保存されません。位置合わせ用)。移動すると青枠も追従します\n青枠：ドラッグで枠ごと移動、枠内の線をドラッグするとその座標だけ変更\n枠や線をクリックすると黄色になり、矢印キーで微調整できます (Shift = 10 ピクセルずつ)\nEsc で編集を取り消します (このバナーはドラッグで移動できます)", L"초록 상자: 팔레트 위치 (저장되지 않음, 위치 맞춤용). 이동하면 파란 상자가 따라갑니다\n파란 상자: 드래그하여 상자째 이동, 상자 안의 선을 드래그하면 해당 좌표만 변경\n상자나 선을 클릭하면 노란색이 되며 방향키로 미세 조정할 수 있습니다 (Shift = 한 번에 10픽셀)\nEsc로 편집을 취소합니다 (이 배너는 드래그로 이동할 수 있습니다)" },   // DYEED_HINT
    { L"尋找色盤", L"查找色盘", L"Find palette", L"パレットを探す", L"팔레트 찾기" },   // DYEED_FIND
    { L"色盤位置 (螢幕位置: %d, %d)", L"色盘位置 (屏幕位置: %d, %d)", L"Palette (screen position: %d, %d)", L"パレット位置 (画面座標: %d, %d)", L"팔레트 위치 (화면 좌표: %d, %d)" },   // DYEED_LBLPAL
    { L"部位按鈕 (相對座標: X0=%d, X1=%d, Y0=%d, DY=%d)", L"部位按钮 (相对坐标: X0=%d, X1=%d, Y0=%d, DY=%d)", L"Part buttons (relative: X0=%d, X1=%d, Y0=%d, DY=%d)", L"パーツボタン (相対座標: X0=%d, X1=%d, Y0=%d, DY=%d)", L"부위 버튼 (상대 좌표: X0=%d, X1=%d, Y0=%d, DY=%d)" },   // DYEED_LBLPART
    { L"選擇顏色按鈕 (相對座標: X=%d, Y=%d)", L"选择颜色按钮 (相对坐标: X=%d, Y=%d)", L"Select color button (relative: X=%d, Y=%d)", L"色を選択ボタン (相対座標: X=%d, Y=%d)", L"색상 선택 버튼 (상대 좌표: X=%d, Y=%d)" },   // DYEED_LBLSEL
    { L"有未儲存的變更，確定放棄？", L"有未保存的更改，确定放弃？", L"You have unsaved changes. Discard them?", L"保存されていない変更があります。破棄しますか？", L"저장하지 않은 변경 사항이 있습니다. 취소하시겠습니까?" },   // DYEED_CONFIRM
    { L"攔截快捷鍵 (不再傳給遊戲)", L"拦截快捷键 (不再传给游戏)", L"Block hotkeys (do not pass them to the game)", L"ショートカットキーを遮断 (ゲームに渡さない)", L"단축키 차단 (게임에 전달하지 않음)" },   // DYE_BLOCK
    { L"游標移動", L"光标移动", L"Cursor movement", L"カーソル移動", L"커서 이동" },   // DYE_G_MOVE
    { L"移動方式", L"移动方式", L"Method", L"移動方式", L"이동 방식" },   // DYE_MOVE
    { L"部位按鈕", L"部位按钮", L"Part buttons", L"パーツボタン", L"부위 버튼" },   // DYE_G_PART
    { L"選擇顏色按鈕", L"选择颜色按钮", L"Select color button", L"色を選択ボタン", L"색상 선택 버튼" },   // DYE_G_SEL
    { L"第一欄 X (A、B、C)", L"第一列 X (A、B、C)", L"Col. 1 X (A, B, C)", L"1 列目 X (A、B、C)", L"첫째 열 X (A, B, C)" },   // DYE_PX0
    { L"第二欄 X (D、E、F)", L"第二列 X (D、E、F)", L"Col. 2 X (D, E, F)", L"2 列目 X (D、E、F)", L"둘째 열 X (D, E, F)" },   // DYE_PX1
    { L"第一列 Y", L"第一行 Y", L"Row 1 Y", L"1 行目 Y", L"첫째 행 Y" },   // DYE_PY0
    { L"列距", L"行距", L"Row spacing", L"行間隔", L"행 간격" },   // DYE_PDY
    { L"請按下遊戲內的「選擇顏色」之後，再按下鍵盤 {start} 鍵開始使用", L"请先点击游戏内的“选择颜色”，再按键盘 {start} 键开始使用", L"Click “Select color” in the game first, then press {start} to start", L"ゲーム内の「色を選ぶ」を押してから、キーボードの {start} キーで開始します", L"게임 내 '색상 선택'을 누른 뒤 키보드 {start} 키로 시작하세요" },   // DYE_READY
    { L"處理中，請稍候... (按 {stop} 可停止)", L"处理中，请稍候... (按 {stop} 可停止)", L"Working... (press {stop} to stop)", L"処理中です... ({stop} キーで停止)", L"처리 중... ({stop} 키로 중지)" },   // DYE_BUSY
    { L"找不到遊戲視窗", L"找不到游戏窗口", L"Game window not found", L"ゲームのウィンドウが見つかりません", L"게임 창을 찾을 수 없습니다" },   // DYE_E_NOGAME
    { L"遊戲視窗已最小化", L"游戏窗口已最小化", L"The game window is minimized", L"ゲームのウィンドウが最小化されています", L"게임 창이 최소화되어 있습니다" },   // DYE_E_MIN
    { L"遊戲是全螢幕模式，無法擷取畫面 (請改用視窗或無邊框全視窗)", L"游戏是全屏模式，无法截取画面 (请改用窗口或无边框全窗口)", L"The game is in exclusive fullscreen and cannot be captured (use windowed or borderless mode)", L"ゲームが排他フルスクリーンのためキャプチャできません (ウィンドウまたはボーダーレスにしてください)", L"게임이 전체 화면 모드라 캡처할 수 없습니다 (창 모드 또는 테두리 없는 전체 창으로 바꾸세요)" },   // DYE_E_EXCL
    { L"擷取遊戲畫面失敗", L"截取游戏画面失败", L"Failed to capture the game screen", L"ゲーム画面のキャプチャに失敗しました", L"게임 화면 캡처에 실패했습니다" },   // DYE_E_CAP
    { L"找不到遊戲的色盤，請確認染色視窗有開啟，並確認色盤沒有被其他視窗擋住", L"找不到游戏的色盘，请确认染色窗口已打开，并确认色盘没有被其他窗口挡住", L"Color wheel not found: make sure the dye window is open and nothing covers the wheel", L"ゲームのカラーホイールが見つかりません。染色画面が開いているか、他のウィンドウで隠れていないか確認してください", L"게임의 색상 휠을 찾을 수 없습니다. 염색 창이 열려 있는지, 다른 창이 색상 휠을 가리지 않는지 확인하세요" },   // DYE_E_NOWHEEL
    { L"小幫手視窗擋住了遊戲的色盤，請把視窗移開", L"小帮手窗口挡住了游戏的色盘，请把窗口移开", L"The helper window covers the color wheel. Move it away", L"ヘルパーのウィンドウがカラーホイールを隠しています。移動してください", L"도우미 창이 색상 휠을 가리고 있습니다. 창을 옮기세요" },   // DYE_E_COVER
    { L"沒有偵測到取樣標記：請先按下遊戲內的「選擇顏色」，並確認色盤沒有被其他視窗擋住", L"没有检测到取样标记：请先点击游戏内的“选择颜色”，并确认色盘没有被其他窗口挡住", L"No sampling markers detected: click “Select color” in the game first and make sure nothing covers the wheel", L"サンプル点が検出されません：先にゲーム内の「色を選ぶ」を押し、ホイールが他のウィンドウで隠れていないか確認してください", L"샘플링 표시를 찾지 못했습니다: 먼저 게임 내 '색상 선택'을 누르고 색상 휠이 가려지지 않았는지 확인하세요" },   // DYE_E_NOMARK
    { L"沒有偵測到取樣標記，可能已超過選擇顏色時間，請重新開始", L"没有检测到取样标记，可能已超过选择颜色时间，请重新开始", L"No sampling markers detected; the color selection time may have expired. Please start again", L"サンプル点が検出されません。色の選択時間を過ぎた可能性があります。最初からやり直してください", L"샘플링 표시를 찾지 못했습니다. 색상 선택 시간이 지났을 수 있습니다. 다시 시작하세요" },   // DYE_E_EXPIRED
    { L"只偵測到 %d / %d 個取樣點：請確認染劑類型 (單一 / 五色) 是否正確", L"只检测到 %d / %d 个取样点：请确认染剂类型 (单一 / 五色) 是否正确", L"Only %d / %d sampling points detected: check the dye type (single / 5 colors)", L"サンプル点が %d / %d 個しか検出されません：染料タイプ (単色 / 5色) を確認してください", L"샘플링 지점이 %d / %d개만 감지되었습니다: 염색 유형 (단일 / 5색)을 확인하세요" },   // DYE_E_FEWMARK
    { L"色盤上找不到符合的位置，可改用近似模式，或按 {start} 重新取得", L"色盘上找不到符合的位置，可改用近似模式，或按 {start} 重新获取", L"No matching position on this wheel. Try similar mode, or press {start} to re-scan", L"このホイールには一致する位置がありません。近似モードを試すか、{start} で再取得してください", L"이 색상 휠에는 일치하는 위치가 없습니다. 유사 모드를 쓰거나 {start} 키로 다시 가져오세요" },   // DYE_E_NOHIT
    { L"尚無搜尋結果，請先按 {start}", L"尚无搜索结果，请先按 {start}", L"No results yet, press {start} first", L"検索結果がありません。先に {start} を押してください", L"검색 결과가 없습니다. 먼저 {start} 키를 누르세요" },   // DYE_E_NOSTATE
    { L"部位 %c 目前不可用", L"部位 %c 当前不可用", L"Part %c is not available", L"部位 %c は現在使用できません", L"부위 %c 은(는) 사용할 수 없습니다" },   // DYE_E_PART
    { L"已達重試上限 (%d 次) 仍未找到，已停止", L"已达重试上限 (%d 次) 仍未找到，已停止", L"Reached the retry limit (%d) without a match, stopped", L"再試行の上限 (%d 回) に達しても見つからず、停止しました", L"재시도 한도(%d회)에 도달했지만 찾지 못해 중지했습니다" },   // DYE_E_TRY
    { L"第 %d / %d 筆：預測符合 %d / %d 個取樣點", L"第 %d / %d 条：预测符合 %d / %d 个取样点", L"Result %d / %d: predicted %d / %d sampling points match", L"%d / %d 件目：予測一致 %d / %d 点", L"%d / %d번째: 예상 일치 %d / %d 지점" },   // DYE_FOUND
    { L"第 %d / %d 筆：最接近的取樣點距離 %d.%02d", L"第 %d / %d 条：最接近的取样点距离 %d.%02d", L"Result %d / %d: nearest sampling point distance %d.%02d", L"%d / %d 件目：最も近いサンプル点の距離 %d.%02d", L"%d / %d번째: 가장 가까운 샘플링 지점 거리 %d.%02d" },   // DYE_FOUND_DIST
    { L"；已驗證 (實際取樣與預測一致)", L"；已验证 (实际取样与预测一致)", L"; verified (actual samples match the prediction)", L"；検証済み (実際のサンプルは予測と一致)", L"; 검증됨 (실제 샘플이 예측과 일치)" },   // DYE_VERIFY_OK
    { L"；驗證失敗：實際取樣與預測不同，請按 {start} 重新取得", L"；验证失败：实际取样与预测不同，请按 {start} 重新获取", L"; verification failed: the actual samples differ from the prediction, press {start} to re-scan", L"；検証失敗：実際のサンプルが予測と異なります。{start} で再取得してください", L"; 검증 실패: 실제 샘플이 예측과 다릅니다. {start} 키로 다시 가져오세요" },   // DYE_VERIFY_BAD
    { L"；無法驗證 (取樣預覽框被遮住或超出畫面)", L"；无法验证 (取样预览框被遮住或超出画面)", L"; cannot verify (the sample preview box is hidden or off-screen)", L"；検証できません (サンプルのプレビューが隠れているか画面外です)", L"; 검증할 수 없음 (샘플 미리보기가 가려졌거나 화면 밖입니다)" },   // DYE_VERIFY_NA
    { L"；已點擊色盤", L"；已点击色盘", L"; wheel clicked", L"；ホイールをクリックしました", L"; 색상 휠을 클릭했습니다" },   // DYE_CLICKED
    { L"已找了 %d 次：最多符合 %d / %d，換一張色盤重試... ({stop} 停止)", L"已找了 %d 次：最多符合 %d / %d，换一张色盘重试... ({stop} 停止)", L"Tried %d times: best match %d / %d, re-rolling the wheel... ({stop} to stop)", L"%d 回試行：最大一致 %d / %d。ホイールを再生成します... ({stop} で停止)", L"%d회 시도: 최대 일치 %d / %d, 색상 휠을 다시 만듭니다... ({stop} 키로 중지)" },   // DYE_AUTO_TRY
    { L"自動挑選完成：共找了 %d 次，已點擊色盤", L"自动挑选完成：共找了 %d 次，已点击色盘", L"Auto pick done after %d tries: the wheel was clicked", L"自動選択完了：%d 回試行し、ホイールをクリックしました", L"자동 선택 완료: %d회 시도 후 색상 휠을 클릭했습니다" },   // DYE_AUTO_DONE
    { L"自動挑選完成：共找了 %d 次，已定位到結果", L"自动挑选完成：共找了 %d 次，已定位到结果", L"Auto pick done after %d tries: moved to the result", L"自動選択完了：%d 回試行し、結果の位置に移動しました", L"자동 선택 완료: %d회 시도 후 결과 위치로 이동했습니다" },   // DYE_AUTO_FOUND
    { L"已停止", L"已停止", L"Stopped", L"停止しました", L"중지됨" },   // DYE_STOPPED
    { L"已停止 (共找了 %d 次)", L"已停止 (共找了 %d 次)", L"Stopped (%d tries)", L"停止しました (%d 回試行)", L"중지됨 (%d회 시도)" },   // DYE_STOPPED_N
    { L"說明", L"说明", L"Notes", L"説明", L"설명" },   // NOTE_GROUP
    { L"本頁的變更會立即生效並儲存，不需按「確定」。", L"本页的更改会立即生效并保存，无需按「确定」。", L"Changes on this page take effect and are saved immediately. There is no need to click OK.", L"このページの変更はすぐに反映・保存されます。「OK」を押す必要はありません。", L"이 페이지의 변경 사항은 즉시 적용되고 저장됩니다. 확인을 누를 필요가 없습니다." },   // NOTE_IMMEDIATE
};

static inline const wchar_t* T(int id) { return kStr[id][g_lang - 1]; }

// Intel 稱 Hyper-Threading，AMD 等其他廠牌稱 SMT
static const wchar_t* SmtName() { return T(g_isIntel ? S_SMT_INTEL : S_SMT_OTHER); }

// 取得含「超執行緒 / Hyper-Threading / SMT」用詞的字串
static std::wstring TS(int id) {
    wchar_t b[256];
    wsprintfW(b, T(id), SmtName());
    return b;
}

static void DetectCpuVendor() {
    int r[4] = { 0, 0, 0, 0 };
    __cpuid(r, 0);
    char v[13];
    memcpy(v, &r[1], 4);
    memcpy(v + 4, &r[3], 4);
    memcpy(v + 8, &r[2], 4);
    v[12] = 0;
    g_isIntel = (strcmp(v, "GenuineIntel") == 0);
}

static int DetectSystemLang() {
    LANGID id = GetUserDefaultUILanguage();
    WORD p = PRIMARYLANGID(id), sub = SUBLANGID(id);
    if (p == LANG_CHINESE) return (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE) ? UL_ZHCN : UL_ZHTW;
    if (p == LANG_JAPANESE) return UL_JA;
    if (p == LANG_KOREAN) return UL_KO;
    return UL_EN;
}

// 優先讀設定檔的語言；設定為「自動」(或沒有設定) 時依系統語系
static void ApplyLanguage() {
    int sel = g_langSetting;
    g_lang = (sel >= UL_ZHTW && sel <= UL_KO) ? sel : DetectSystemLang();
}

static const wchar_t* LangName(int l) {
    switch (l) {
    case UL_ZHTW: return L"zh-TW";
    case UL_ZHCN: return L"zh-CN";
    case UL_EN: return L"en";
    case UL_JA: return L"ja";
    case UL_KO: return L"ko";
    }
    return L"auto";
}

static const wchar_t* LangLabel(int l) {
    switch (l) {
    case UL_ZHTW: return L"繁體中文 Chinese Traditional";
    case UL_ZHCN: return L"简体中文 Chinese Simplified";
    case UL_EN: return L"英文 English";
    case UL_JA: return L"日本語 Japanese";
    case UL_KO: return L"한국어 Korean";
    }
    return L"";
}

static int LangFromName(const wchar_t* n) {
    if (_wcsicmp(n, L"zh-TW") == 0) return UL_ZHTW;
    if (_wcsicmp(n, L"zh-CN") == 0) return UL_ZHCN;
    if (_wcsicmp(n, L"en") == 0) return UL_EN;
    if (_wcsicmp(n, L"ja") == 0) return UL_JA;
    if (_wcsicmp(n, L"ko") == 0) return UL_KO;
    return UL_AUTO;
}

// ---------------------------------------------------------------------------
//  聲音除錯 (只在設定檔 [Settings] 有 SoundDebug=1 時啟用，預設關閉；用來找「沒有在計時卻不定時聽到系統提示音」的來源)
//   1) 把所有可能發出聲音的地方 (MessageBeep、提示對話框、計時器提示、MCI 播放、SAPI 朗讀、背景預熱...) 寫進
//      ClientManager_SoundDebug.log (與 ClientManager.exe 同一個資料夾，每行都有時間)
//   2) 另開一個執行緒，用 Windows 的音訊工作階段 (WASAPI) 監看「誰在發出聲音」：系統提示音會記成 SYSTEM SOUNDS，
//      本程式自己播放的聲音 (MCI / SAPI) 會記成本程式的 pid；記下開始與結束時間。
//      聽到叮一聲時，對照 log 的時間，就能知道是不是本程式造成的，以及當下程式正在做什麼
// ---------------------------------------------------------------------------
static bool g_sndDbg = false;
static HANDLE g_sndDbgFile = INVALID_HANDLE_VALUE;
static HANDLE g_sndDbgThread = NULL;
static volatile LONG g_sndDbgStop = 0;
static CRITICAL_SECTION g_sndDbgCs;

static void SndDbgLog(const wchar_t* fmt, ...) {
    if (!g_sndDbg || g_sndDbgFile == INVALID_HANDLE_VALUE) return;
    wchar_t msg[1000];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, 1000, _TRUNCATE, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[1100];
    _snwprintf_s(line, 1100, _TRUNCATE, L"[%04d-%02d-%02d %02d:%02d:%02d.%03d] [T%lu] %ls\r\n", (int)st.wYear, (int)st.wMonth, (int)st.wDay,
                 (int)st.wHour, (int)st.wMinute, (int)st.wSecond, (int)st.wMilliseconds, (unsigned long)GetCurrentThreadId(), msg);
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, NULL, 0, NULL, NULL);
    if (n <= 1) return;
    std::vector<char> u((size_t)n);
    WideCharToMultiByte(CP_UTF8, 0, line, -1, u.data(), n, NULL, NULL);
    EnterCriticalSection(&g_sndDbgCs);
    DWORD wr = 0;
    WriteFile(g_sndDbgFile, u.data(), (DWORD)(n - 1), &wr, NULL);
    LeaveCriticalSection(&g_sndDbgCs);
}

// 所有 MessageBeep 都經過這裡 (記錄是誰呼叫的)
static void SndBeep(UINT type, const wchar_t* who) {
    SndDbgLog(L"MessageBeep(0x%X) 呼叫者=%ls", (unsigned)type, who);
    MessageBeep(type);
}

static std::wstring SndDbgProcName(DWORD pid) {
    if (pid == 0) return L"(system)";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return L"(?)";
    wchar_t buf[MAX_PATH];
    DWORD len = MAX_PATH;
    std::wstring r = L"(?)";
    if (QueryFullProcessImageNameW(h, 0, buf, &len)) {
        r = buf;
        size_t k = r.find_last_of(L'\\');
        if (k != std::wstring::npos) r = r.substr(k + 1);
    }
    CloseHandle(h);
    return r;
}

struct SndDbgSess {
    bool on;
    DWORD startTick, lastTick;
    float peak;
};

// 監看預設播放裝置上所有音訊工作階段的音量峰值：有聲音 = 峰值大於 0
static DWORD WINAPI SndDbgAudioProc(LPVOID) {
    HRESULT hrInit = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = NULL;
    IMMDevice* dev = NULL;
    IAudioSessionManager2* mgr = NULL;
    std::map<std::wstring, SndDbgSess> state;
    DWORD lastErrLog = 0;
    SndDbgLog(L"[音訊監看] 開始");
    while (!g_sndDbgStop) {
        if (!mgr) {
            HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en);
            if (SUCCEEDED(hr) && en) hr = en->GetDefaultAudioEndpoint(eRender, eMultimedia, &dev);
            if (SUCCEEDED(hr) && dev) hr = dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, NULL, (void**)&mgr);
            if (FAILED(hr) || !mgr) {
                DWORD now = GetTickCount();
                if (now - lastErrLog > 30000) {
                    SndDbgLog(L"[音訊監看] 無法取得播放裝置的音訊工作階段 (hr=0x%08X)，稍後重試", (unsigned)hr);
                    lastErrLog = now;
                }
                if (dev) { dev->Release(); dev = NULL; }
                if (en) { en->Release(); en = NULL; }
                mgr = NULL;
                for (int w = 0; w < 20 && !g_sndDbgStop; ++w) Sleep(100);
                continue;
            }
            SndDbgLog(L"[音訊監看] 已連接預設播放裝置");
        }
        std::set<std::wstring> playingNow;
        IAudioSessionEnumerator* se = NULL;
        int cnt = 0;
        if (SUCCEEDED(mgr->GetSessionEnumerator(&se)) && se) {
            se->GetCount(&cnt);
            for (int i = 0; i < cnt; ++i) {
                IAudioSessionControl* ctl = NULL;
                if (FAILED(se->GetSession(i, &ctl)) || !ctl) continue;
                IAudioSessionControl2* c2 = NULL;
                IAudioMeterInformation* mt = NULL;
                ctl->QueryInterface(__uuidof(IAudioSessionControl2), (void**)&c2);
                ctl->QueryInterface(__uuidof(IAudioMeterInformation), (void**)&mt);
                float pk = 0.0f;
                if (mt) mt->GetPeakValue(&pk);
                DWORD pid = 0;
                bool sys = false;
                if (c2) {
                    c2->GetProcessId(&pid);
                    sys = (c2->IsSystemSoundsSession() == S_OK);
                }
                if (pk > 0.0005f) {
                    wchar_t kb[64];
                    wsprintfW(kb, L"%d|%lu", sys ? 1 : 0, (unsigned long)pid);
                    std::wstring key = kb;
                    playingNow.insert(key);
                    SndDbgSess& ss = state[key];
                    DWORD now = GetTickCount();
                    if (!ss.on) {
                        ss.on = true;
                        ss.startTick = now;
                        ss.peak = pk;
                        SndDbgLog(L"[音訊監看] 有聲音開始：%ls pid=%lu (%ls) 峰值=%.3f%ls", sys ? L"SYSTEM SOUNDS (系統提示音)" : L"一般程式", (unsigned long)pid,
                                  SndDbgProcName(pid).c_str(), pk, pid == GetCurrentProcessId() ? L"  <== 本程式自己" : L"");
                    }
                    if (pk > ss.peak) ss.peak = pk;
                    ss.lastTick = now;
                }
                if (mt) mt->Release();
                if (c2) c2->Release();
                ctl->Release();
            }
            se->Release();
        } else {
            // 取不到 (例如播放裝置變更)：重新連接
            if (mgr) mgr->Release();
            if (dev) dev->Release();
            if (en) en->Release();
            mgr = NULL;
            dev = NULL;
            en = NULL;
            Sleep(500);
            continue;
        }
        DWORD now = GetTickCount();
        for (std::map<std::wstring, SndDbgSess>::iterator it = state.begin(); it != state.end(); ++it) {
            SndDbgSess& ss = it->second;
            if (ss.on && playingNow.find(it->first) == playingNow.end() && now - ss.lastTick > 600) {
                ss.on = false;
                SndDbgLog(L"[音訊監看] 聲音結束：%ls 持續約 %lu 毫秒 (最大峰值 %.3f)", it->first.c_str(), (unsigned long)(ss.lastTick - ss.startTick), ss.peak);
            }
        }
        Sleep(40);
    }
    if (mgr) mgr->Release();
    if (dev) dev->Release();
    if (en) en->Release();
    if (SUCCEEDED(hrInit)) CoUninitialize();
    return 0;
}

static void SndDbgStart() {
    if (!g_sndDbg) return;
    std::wstring path = g_iniPath;
    size_t k = path.find_last_of(L'\\');
    path = (k == std::wstring::npos ? std::wstring() : path.substr(0, k + 1)) + L"ClientManager_SoundDebug.log";
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) && (fa.nFileSizeHigh != 0 || fa.nFileSizeLow > 4u * 1024u * 1024u)) DeleteFileW(path.c_str());   // 太大就重新開始
    InitializeCriticalSection(&g_sndDbgCs);
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        g_sndDbg = false;
        return;
    }
    if (GetFileSize(h, NULL) == 0) {
        static const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
        DWORD wr = 0;
        WriteFile(h, bom, 3, &wr, NULL);
    }
    g_sndDbgFile = h;
    SndDbgLog(L"==== ClientManager v%ls 啟動 (SoundDebug=1) pid=%lu ====", APP_VERSION_WSTR, (unsigned long)GetCurrentProcessId());
    g_sndDbgThread = CreateThread(NULL, 0, SndDbgAudioProc, NULL, 0, NULL);
}

static void SndDbgStop() {
    if (!g_sndDbg) return;
    SndDbgLog(L"==== 結束 ====");
    InterlockedExchange(&g_sndDbgStop, 1);
    if (g_sndDbgThread) {
        WaitForSingleObject(g_sndDbgThread, 2000);
        CloseHandle(g_sndDbgThread);
        g_sndDbgThread = NULL;
    }
    g_sndDbg = false;
    if (g_sndDbgFile != INVALID_HANDLE_VALUE) {
        CloseHandle(g_sndDbgFile);
        g_sndDbgFile = INVALID_HANDLE_VALUE;
    }
}

static std::atomic<bool> g_msgOpen(false);

// 以獨立執行緒顯示提示對話框：不會卡住通知區域選單，也不會被系統的「通知」設定擋掉
static void Notify(const std::wstring& text, UINT icon = MB_ICONWARNING) {
    SndDbgLog(L"Notify() 彈出提示對話框 (對話框的圖示會讓系統播放提示音)：%ls", text.c_str());
    if (g_msgOpen.exchange(true)) return;   // 已有提示視窗開著就不重複彈出
    std::wstring* s = new std::wstring(text);
    std::thread([s, icon]() {
        MessageBoxW(NULL, s->c_str(), L"Mabinogi Client Manager", MB_OK | icon | MB_TOPMOST | MB_SETFOREGROUND);
        delete s;
        g_msgOpen = false;
    }).detach();
}

static void WakeEngine() {
    if (g_wake) SetEvent(g_wake);
}

// 調整視窗大小期間先短暫解除 CPU 限制 (遊戲被暫停時，視窗訊息會被延遲)，完成後自動恢復
static void PauseLimit() {
    if (g_pauseAck) ResetEvent(g_pauseAck);
    g_limitPause++;
    if (g_limitActive) {
        WakeEngine();
        if (g_pauseAck) WaitForSingleObject(g_pauseAck, 400);   // 等引擎確認已解除暫停
    }
}

static void ResumeLimit() {
    g_limitPause--;
    WakeEngine();
}

struct LimitPause {
    LimitPause() { PauseLimit(); }
    ~LimitPause() { ResumeLimit(); }
};

// ---------------------------------------------------------------------------
//  設定檔 (ClientManager.ini，UTF-16)
// ---------------------------------------------------------------------------
static void EnsureUnicodeIni() {
    if (g_iniPath.empty() || FileExists(g_iniPath)) return;
    HANDLE h = CreateFileW(g_iniPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    const unsigned char bom[2] = { 0xFF, 0xFE };
    DWORD w = 0;
    WriteFile(h, bom, 2, &w, NULL);
    CloseHandle(h);
}

static void SaveString(const wchar_t* key, const std::wstring& v) {
    EnsureUnicodeIni();
    WritePrivateProfileStringW(L"Settings", key, v.c_str(), g_iniPath.c_str());
}

static void SaveInt(const wchar_t* key, int v) {
    wchar_t b[16];
    wsprintfW(b, L"%d", v);
    SaveString(key, b);
}

// 官方網頁登入器啟動遊戲時帶入的參數：/N:、/V: 是臨時的登入帳號密碼，/T: 是橘子的標誌 (通常是 /T:gamania)。
// 這三種參數 (連同值) 都不儲存到設定檔，重啟遊戲時也不帶入；其他參數維持原樣
static std::wstring StripLoginArgs(const std::wstring& args) {
    std::wstring out;
    size_t i = 0, n = args.size();
    while (i < n) {
        while (i < n && (args[i] == L' ' || args[i] == L'\t')) ++i;
        if (i >= n) break;
        size_t start = i;
        bool inQuote = false;
        while (i < n && (inQuote || (args[i] != L' ' && args[i] != L'\t'))) {
            if (args[i] == L'"') inQuote = !inQuote;
            ++i;
        }
        std::wstring tok = args.substr(start, i - start);
        size_t b = (!tok.empty() && tok[0] == L'"') ? 1 : 0;   // 整個參數被引號包起來的情況
        bool drop = tok.size() >= b + 3 && tok[b] == L'/' && tok[b + 2] == L':' &&
                    (tok[b + 1] == L'N' || tok[b + 1] == L'n' || tok[b + 1] == L'V' || tok[b + 1] == L'v' || tok[b + 1] == L'T' || tok[b + 1] == L't');
        if (drop) continue;
        if (!out.empty()) out += L' ';
        out += tok;
    }
    return out;
}

// 更新「最後一次的路徑與參數」；有變動才寫入設定檔
static void UpdateClientCache(const std::wstring& path, const std::wstring& argsIn) {
    const std::wstring args = StripLoginArgs(argsIn);
    bool pathChanged = false;
    bool argsChanged = false;
    {
        std::lock_guard<std::mutex> lk(g_pathMtx);
        pathChanged = (g_cachedClientPath != path);
        argsChanged = (g_cachedArgs != args);
        g_cachedClientPath = path;
        g_cachedArgs = args;
    }
    if (pathChanged) SaveString(L"ClientPath", path);
    if (argsChanged) SaveString(L"ClientArgs", args);
}

static std::wstring U64ToStr(unsigned long long v) {
    if (v == 0) return L"0";
    std::wstring r;
    while (v) {
        r.insert(r.begin(), (wchar_t)(L'0' + (int)(v % 10)));
        v /= 10;
    }
    return r;
}

static unsigned long long StrToU64(const wchar_t* p) {
    unsigned long long v = 0;
    while (*p >= L'0' && *p <= L'9') {
        v = v * 10 + (unsigned long long)(*p - L'0');
        ++p;
    }
    return v;
}

// ---------------------------------------------------------------------------
//  效能監控設定 (ClientManager.ini)
// ---------------------------------------------------------------------------
static bool ParseHex6(const wchar_t* s, unsigned* out) {
    if (*s == L'#') ++s;
    unsigned v = 0;
    int n = 0;
    for (; *s; ++s, ++n) {
        wchar_t c = *s;
        unsigned d;
        if (c >= L'0' && c <= L'9') d = (unsigned)(c - L'0');
        else if (c >= L'a' && c <= L'f') d = (unsigned)(c - L'a' + 10);
        else if (c >= L'A' && c <= L'F') d = (unsigned)(c - L'A' + 10);
        else return false;
        v = v * 16 + d;
    }
    if (n != 6) return false;
    *out = v;
    return true;
}

static std::wstring Hex6(unsigned v) {
    wchar_t b[16];
    wsprintfW(b, L"%06X", v & 0xFFFFFF);
    return b;
}

// 顯示項目 (順序可調整)：0 = CPU、1 = RAM、2 = GPU、3 = VRAM、4 = FPS、5 = Latency
enum OvItem { OVI_CPU, OVI_RAM, OVI_GPU, OVI_VRAM, OVI_FPS, OVI_LAT, OVI_COUNT };
static const wchar_t* const kOvItemNames[OVI_COUNT] = { L"CPU", L"RAM", L"GPU", L"VRAM", L"FPS", L"Latency" };

static std::vector<int> ParseOvOrder(const std::wstring& s) {
    std::vector<int> out;
    bool used[OVI_COUNT] = { false, false, false, false, false, false };
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t e = s.find(L',', pos);
        if (e == std::wstring::npos) e = s.size();
        std::wstring tok = s.substr(pos, e - pos);
        while (!tok.empty() && tok[0] == L' ') tok.erase(0, 1);
        while (!tok.empty() && tok[tok.size() - 1] == L' ') tok.erase(tok.size() - 1, 1);
        for (int i = 0; i < OVI_COUNT; ++i) {
            if (!used[i] && _wcsicmp(tok.c_str(), kOvItemNames[i]) == 0) {
                used[i] = true;
                out.push_back(i);
                break;
            }
        }
        pos = e + 1;
    }
    for (int i = 0; i < OVI_COUNT; ++i) if (!used[i]) out.push_back(i);   // 缺少的項目依預設順序補在後面
    return out;
}

static std::wstring JoinOvOrder(const std::vector<int>& v) {
    std::wstring s;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] < 0 || v[i] >= OVI_COUNT) continue;
        if (!s.empty()) s += L",";
        s += kOvItemNames[v[i]];
    }
    return s;
}

static bool IniBool(const wchar_t* key, int def) {
    return GetPrivateProfileIntW(L"Settings", key, def, g_iniPath.c_str()) != 0;
}

static int IniInt(const wchar_t* key, int def, int lo, int hi) {
    int v = (int)GetPrivateProfileIntW(L"Settings", key, def, g_iniPath.c_str());
    return std::max(lo, std::min(hi, v));
}

static unsigned IniColor(const wchar_t* key, unsigned def) {
    wchar_t b[32];
    b[0] = 0;
    GetPrivateProfileStringW(L"Settings", key, L"", b, 32, g_iniPath.c_str());
    unsigned v;
    return ParseHex6(b, &v) ? v : def;
}

static void LoadOverlaySettings() {
    g_ovEnabled = IniBool(L"OvEnabled", 0);
    g_ovCpu = IniBool(L"OvCpu", 1);
    g_ovCpuPct = IniBool(L"OvCpuPct", 1);
    g_ovCpuGhz = IniBool(L"OvCpuGhz", 0);
    g_ovRam = IniBool(L"OvRam", 1);
    g_ovRamPct = IniBool(L"OvRamPct", 1);
    g_ovRamMb = IniBool(L"OvRamMb", 0);
    g_ovGpu = IniBool(L"OvGpu", 1);
    g_ovVram = IniBool(L"OvVram", 1);
    g_ovVramPct = IniBool(L"OvVramPct", 1);
    g_ovVramMb = IniBool(L"OvVramMb", 0);
    g_ovFps = IniBool(L"OvFps", 1);
    g_ovLatency = IniBool(L"OvLatency", 1);
    g_ovCpuMethod = IniInt(L"OvCpuMethod", 0, 0, 2);
    g_ovLatMethod = IniInt(L"OvLatencyMethod", 0, 0, 1);
    {
        wchar_t sb[64], ob[128];
        sb[0] = 0;
        ob[0] = 0;
        GetPrivateProfileStringW(L"Settings", L"OvSeparator", L"", sb, 64, g_iniPath.c_str());
        GetPrivateProfileStringW(L"Settings", L"OvOrder", L"", ob, 128, g_iniPath.c_str());
        g_ovSeparator = sb;
        g_ovOrder = ParseOvOrder(ob);
    }
    g_dblAction = IniInt(L"DoubleClick", 0, 0, 10);
    g_ovLayout = IniInt(L"OvLayout", 0, 0, 1);
    g_ovLimitStyle = IniInt(L"OvLimitStyle", 0, 0, 2);
    g_sndDbg = IniBool(L"SoundDebug", 0);   // 除錯用：記錄聲音相關事件 (見 SndDbgStart)
    g_ovFgOnly = IniBool(L"OvFgOnly", 0);
    g_ovLocked = IniBool(L"OvLocked", 0);
    g_ovLockNoBg = IniBool(L"OvLockNoBg", 1);
    g_ovIntervalMs = IniInt(L"OvInterval", 1000, 250, 5000);
    g_ovFontSize = IniInt(L"OvFontSize", 14, 8, 48);
    g_ovOpacity = IniInt(L"OvOpacity", 100, 20, 100);
    g_ovTextColor = IniColor(L"OvTextColor", 0xFFFFFF);
    g_ovOutlineColor = IniColor(L"OvOutlineColor", 0x000000);
    g_ovBgColor = IniColor(L"OvBgColor", 0x1E1E1E);
    g_ovX = IniInt(L"OvX", 20, 0, 20000);
    g_ovY = IniInt(L"OvY", 20, 0, 20000);
    wchar_t b[64];
    b[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"OvMonitor", L"", b, 64, g_iniPath.c_str());
    g_ovMonitor = b;
}

static void SaveOverlaySettings() {
    SaveInt(L"OvEnabled", g_ovEnabled ? 1 : 0);
    SaveInt(L"OvCpu", g_ovCpu ? 1 : 0);
    SaveInt(L"OvCpuPct", g_ovCpuPct ? 1 : 0);
    SaveInt(L"OvCpuGhz", g_ovCpuGhz ? 1 : 0);
    SaveInt(L"OvRam", g_ovRam ? 1 : 0);
    SaveInt(L"OvRamPct", g_ovRamPct ? 1 : 0);
    SaveInt(L"OvRamMb", g_ovRamMb ? 1 : 0);
    SaveInt(L"OvGpu", g_ovGpu ? 1 : 0);
    SaveInt(L"OvVram", g_ovVram ? 1 : 0);
    SaveInt(L"OvVramPct", g_ovVramPct ? 1 : 0);
    SaveInt(L"OvVramMb", g_ovVramMb ? 1 : 0);
    SaveInt(L"OvFps", g_ovFps ? 1 : 0);
    SaveInt(L"OvLatency", g_ovLatency ? 1 : 0);
    SaveInt(L"OvCpuMethod", g_ovCpuMethod);
    SaveInt(L"OvLatencyMethod", g_ovLatMethod);
    SaveString(L"OvSeparator", g_ovSeparator);
    SaveString(L"OvOrder", JoinOvOrder(g_ovOrder));
    SaveInt(L"DoubleClick", g_dblAction);
    SaveInt(L"OvLayout", g_ovLayout);
    SaveInt(L"OvLimitStyle", g_ovLimitStyle);
    SaveInt(L"OvFgOnly", g_ovFgOnly ? 1 : 0);
    SaveInt(L"OvLocked", g_ovLocked ? 1 : 0);
    SaveInt(L"OvLockNoBg", g_ovLockNoBg ? 1 : 0);
    SaveInt(L"OvInterval", g_ovIntervalMs);
    SaveInt(L"OvFontSize", g_ovFontSize);
    SaveInt(L"OvOpacity", g_ovOpacity);
    SaveString(L"OvTextColor", Hex6(g_ovTextColor));
    SaveString(L"OvOutlineColor", Hex6(g_ovOutlineColor));
    SaveString(L"OvBgColor", Hex6(g_ovBgColor));
    SaveInt(L"OvX", g_ovX);
    SaveInt(L"OvY", g_ovY);
    SaveString(L"OvMonitor", g_ovMonitor);
}

static void SaveWindowState() {
    SaveInt(L"Borderless", g_borderless ? 1 : 0);
    SaveInt(L"Locked", g_locked ? 1 : 0);
    SaveInt(L"HideTaskbar", g_hideTaskbar ? 1 : 0);
    SaveInt(L"MouseClip", g_mouseClip ? 1 : 0);
}

// 啟動時把所有設定 (含預設值) 都寫進設定檔，讓檔案一開始就是完整的
static void SaveAllSettings() {
    SaveInt(L"CpuEnabled", g_cpuEnabled ? 1 : 0);
    SaveInt(L"CpuMode", g_mode);
    SaveInt(L"Ratio", g_ratio);
    SaveInt(L"Eco", g_eco ? 1 : 0);
    SaveInt(L"ShowTip", g_showTip ? 1 : 0);
    SaveInt(L"CpuPriority", g_cfgCpuPrio);
    SaveString(L"CpuAffinityMask", U64ToStr(g_cfgAffMask));
    SaveString(L"CpuTopology", g_topoSig);
    SaveString(L"Language", LangName(g_langSetting));
    SaveInt(L"GpuPriority", g_cfgGpuPrio);
    SaveInt(L"IoPriority", g_cfgIoPrio);
    SaveWindowState();
    SaveInt(L"MouseClipMargin", g_mouseClipMargin);
    SaveInt(L"MouseClipBorderless", g_mouseClipBorderless ? 1 : 0);
    SaveInt(L"LockStyle", g_lockStyle);
    SaveString(L"ClientPath", GetCachedPath());
    SaveString(L"ClientArgs", GetCachedArgs());
    SaveOverlaySettings();
    SaveInt(L"ImageMaster", g_imgMaster ? 1 : 0);
    ImgSaveMissing();
    TmrSaveMissing();
    MagSaveMissing();
    MkSaveMissing();
    MirSaveMissing();
}

// ini 的 MouseClipMargin：預設 15，範圍 0 ~ 200。每次啟動與每次從選單開啟「限制滑鼠移動範圍」時重新讀取
static void LoadMouseClipMargin() {
    int v = (int)GetPrivateProfileIntW(L"Settings", L"MouseClipMargin", 15, g_iniPath.c_str());
    g_mouseClipMargin = std::max(0, std::min(200, v));
    g_mouseClipBorderless = (GetPrivateProfileIntW(L"Settings", L"MouseClipBorderless", 0, g_iniPath.c_str()) != 0);
}

static void LoadSettings() {
    g_iniPath = ExeDir() + L"\\ClientManager.ini";
    int rawMode = (int)GetPrivateProfileIntW(L"Settings", L"CpuMode", 2, g_iniPath.c_str());
    int enabled = (int)GetPrivateProfileIntW(L"Settings", L"CpuEnabled", 0, g_iniPath.c_str());
    int ratio = (int)GetPrivateProfileIntW(L"Settings", L"Ratio", 95, g_iniPath.c_str());
    int eco = (int)GetPrivateProfileIntW(L"Settings", L"Eco", 1, g_iniPath.c_str());
    if (rawMode < 1 || rawMode > 3) rawMode = 2;
    if (ratio < 1 || ratio > 99) ratio = 95;
    g_cpuEnabled = (enabled != 0);
    g_mode = rawMode;
    g_ratio = ratio;
    g_eco = (eco != 0);
    g_showTip = (GetPrivateProfileIntW(L"Settings", L"ShowTip", 1, g_iniPath.c_str()) != 0);
    g_cfgCpuPrio = std::max(0, std::min(6, (int)GetPrivateProfileIntW(L"Settings", L"CpuPriority", 0, g_iniPath.c_str())));
    g_cfgGpuPrio = std::max(0, std::min(6, (int)GetPrivateProfileIntW(L"Settings", L"GpuPriority", 0, g_iniPath.c_str())));
    g_cfgIoPrio = std::max(0, std::min(4, (int)GetPrivateProfileIntW(L"Settings", L"IoPriority", 0, g_iniPath.c_str())));
    g_borderless = (GetPrivateProfileIntW(L"Settings", L"Borderless", 0, g_iniPath.c_str()) != 0);
    g_locked = (GetPrivateProfileIntW(L"Settings", L"Locked", 0, g_iniPath.c_str()) != 0);
    g_hideTaskbar = (GetPrivateProfileIntW(L"Settings", L"HideTaskbar", 0, g_iniPath.c_str()) != 0);
    g_mouseClip = (GetPrivateProfileIntW(L"Settings", L"MouseClip", 0, g_iniPath.c_str()) != 0);
    g_lockStyle = (GetPrivateProfileIntW(L"Settings", L"LockStyle", 0, g_iniPath.c_str()) != 0) ? 1 : 0;
    LoadMouseClipMargin();
    std::vector<wchar_t> buf(32768);
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"ClientPath", L"", buf.data(), (DWORD)buf.size(), g_iniPath.c_str());
    SetCachedPath(buf.data());
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"CpuAffinityMask", L"0", buf.data(), 64, g_iniPath.c_str());
    g_cfgAffMask = StrToU64(buf.data());
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"CpuTopology", L"", buf.data(), 512, g_iniPath.c_str());
    if (g_cfgAffMask != 0 && g_topoSig != buf.data()) {   // 設定檔是在不同的 CPU / 核心配置下存的：親和性不能直接沿用
        g_cfgAffMask = 0;
        g_affReset = true;
    }
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"Language", L"auto", buf.data(), 32, g_iniPath.c_str());
    g_langSetting = LangFromName(buf.data());
    LoadOverlaySettings();
    ImgLoadSettings();
    buf[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"ClientArgs", L"", buf.data(), (DWORD)buf.size(), g_iniPath.c_str());
    {
        std::wstring raw = buf.data();
        std::wstring clean = StripLoginArgs(raw);
        {
            std::lock_guard<std::mutex> lk(g_pathMtx);
            g_cachedArgs = clean;
        }
        if (clean != raw) SaveString(L"ClientArgs", clean);   // 設定檔裡若已有登入參數，立刻清除
    }
}

static void SetCfg(std::atomic<int>& v, const wchar_t* key, int val) {
    v = val;
    SaveInt(key, val);
}

static void SetMode(int m) {
    g_mode = m;
    SaveInt(L"CpuMode", m);
    WakeEngine();
}

// ---------------------------------------------------------------------------
//  行程 / 視窗查詢
// ---------------------------------------------------------------------------
static std::vector<DWORD> GetClientPids() {
    std::vector<DWORD> pids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return pids;
    PROCESSENTRY32W e;
    e.dwSize = sizeof(e);
    if (Process32FirstW(snap, &e)) {
        do {
            if (_wcsicmp(e.szExeFile, L"client.exe") == 0) pids.push_back(e.th32ProcessID);
        } while (Process32NextW(snap, &e));
    }
    CloseHandle(snap);
    return pids;
}

struct EnumCtx { DWORD pid; HWND best; long long bestArea; bool bestIsMabi; };

static BOOL CALLBACK EnumProc(HWND h, LPARAM lp) {
    EnumCtx* c = (EnumCtx*)lp;
    DWORD p = 0;
    GetWindowThreadProcessId(h, &p);
    if (p != c->pid) return TRUE;
    if (!IsWindowVisible(h)) return TRUE;
    if (GetWindow(h, GW_OWNER) != NULL) return TRUE;
    wchar_t cls[64];
    cls[0] = 0;
    GetClassNameW(h, cls, 64);
    RECT r;
    GetWindowRect(h, &r);
    long long area = (long long)(r.right - r.left) * (long long)(r.bottom - r.top);
    bool mabi = (_wcsicmp(cls, L"Mabinogi") == 0);
    if (c->best == NULL || (mabi && !c->bestIsMabi) || (mabi == c->bestIsMabi && area > c->bestArea)) {
        c->best = h;
        c->bestArea = area;
        c->bestIsMabi = mabi;
    }
    return TRUE;
}

// 取得某個 Client.exe 的主視窗 (優先 class "Mabinogi"，否則取面積最大的頂層可見視窗)
static HWND FindMainWindow(DWORD pid) {
    EnumCtx c;
    c.pid = pid;
    c.best = NULL;
    c.bestArea = -1;
    c.bestIsMabi = false;
    EnumWindows(EnumProc, (LPARAM)&c);
    return c.best;
}

static std::vector<HWND> GetGameWindows() {
    std::vector<HWND> v;
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < pids.size(); ++i) {
        HWND h = FindMainWindow(pids[i]);
        if (h) v.push_back(h);
    }
    return v;
}

// ---------------------------------------------------------------------------
//  權限 / 啟動遊戲
// ---------------------------------------------------------------------------
static bool IsTokenElevated(HANDLE tok) {
    TOKEN_ELEVATION te;
    DWORD ret = 0;
    if (GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &ret)) return te.TokenIsElevated != 0;
    return false;
}

static bool IsSelfElevated() {
    HANDLE t = NULL;
    bool r = false;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
        r = IsTokenElevated(t);
        CloseHandle(t);
    }
    return r;
}

static bool IsProcessElevated(HANDLE hProc) {
    HANDLE t = NULL;
    bool r = false;
    if (OpenProcessToken(hProc, TOKEN_QUERY, &t)) {
        r = IsTokenElevated(t);
        CloseHandle(t);
    }
    return r;
}

static bool EnablePrivilege(const wchar_t* name) {
    HANDLE tok = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) return false;
    TOKEN_PRIVILEGES tp;
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    bool ok = false;
    if (LookupPrivilegeValueW(NULL, name, &tp.Privileges[0].Luid)) {
        AdjustTokenPrivileges(tok, FALSE, &tp, sizeof(tp), NULL, NULL);
        ok = (GetLastError() == ERROR_SUCCESS);
    }
    CloseHandle(tok);
    return ok;
}

// 以桌面 shell (explorer) 的一般權限啟動，避免遊戲被迫繼承本工具的管理員權限
static bool LaunchDeElevated(const std::wstring& path, const std::wstring& cmd, const std::wstring& dir) {
    HWND shell = GetShellWindow();
    if (!shell) return false;
    DWORD spid = 0;
    GetWindowThreadProcessId(shell, &spid);
    if (!spid) return false;
    EnablePrivilege(L"SeImpersonatePrivilege");
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, spid);
    if (!hp) return false;
    HANDLE ht = NULL;
    HANDLE hprim = NULL;
    bool ok = false;
    if (OpenProcessToken(hp, TOKEN_DUPLICATE, &ht)) {
        if (DuplicateTokenEx(ht, TOKEN_ASSIGN_PRIMARY | TOKEN_DUPLICATE | TOKEN_QUERY | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID,
                             NULL, SecurityImpersonation, TokenPrimary, &hprim)) {
            STARTUPINFOW si;
            ZeroMemory(&si, sizeof(si));
            si.cb = sizeof(si);
            PROCESS_INFORMATION pi;
            ZeroMemory(&pi, sizeof(pi));
            std::vector<wchar_t> buf(cmd.begin(), cmd.end());
            buf.push_back(0);
            if (CreateProcessWithTokenW(hprim, 0, path.c_str(), buf.data(), 0, NULL, dir.c_str(), &si, &pi)) {
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                ok = true;
            }
            CloseHandle(hprim);
        }
        CloseHandle(ht);
    }
    CloseHandle(hp);
    return ok;
}

static bool LaunchProcess(const std::wstring& path, const std::wstring& args, const std::wstring& dir, bool deElevate, DWORD* err) {
    std::wstring cmd = L"\"" + path + L"\"";
    if (!args.empty()) cmd += L" " + args;
    if (deElevate && IsSelfElevated()) {
        if (LaunchDeElevated(path, cmd, dir)) return true;   // 失敗 (例如啟動器需要管理員) 則退回一般啟動
    }
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (CreateProcessW(path.c_str(), buf.data(), NULL, NULL, FALSE, 0, NULL, dir.empty() ? NULL : dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return true;
    }
    if (err) *err = GetLastError();
    return false;
}

// 開啟網址：本工具是管理員權限，直接開瀏覽器會讓瀏覽器也以管理員身分執行，
// 所以優先以一般權限由 explorer 開啟 (交給使用者的預設瀏覽器)，失敗時才退回一般的 ShellExecute
static void OpenUrl(const wchar_t* url) {
    wchar_t win[MAX_PATH];
    UINT n = GetWindowsDirectoryW(win, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        std::wstring dir = win;
        DWORD err = 0;
        if (LaunchProcess(dir + L"\\explorer.exe", L"\"" + std::wstring(url) + L"\"", dir, true, &err)) return;
    }
    ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
//  Client.exe 資訊 (路徑 / 原始參數 / 是否管理員)
// ---------------------------------------------------------------------------
struct ClientInfo { std::wstring path; std::wstring args; bool elevated; bool found; };

static std::wstring ArgsFromCmdline(const std::wstring& cmd) {
    size_t i = 0;
    while (i < cmd.size() && cmd[i] == L' ') ++i;
    if (i >= cmd.size()) return L"";
    if (cmd[i] == L'"') {
        size_t j = cmd.find(L'"', i + 1);
        if (j == std::wstring::npos) return L"";
        i = j + 1;
    } else {
        size_t j = cmd.find(L' ', i);
        if (j == std::wstring::npos) return L"";
        i = j;
    }
    while (i < cmd.size() && cmd[i] == L' ') ++i;
    return cmd.substr(i);
}

static ClientInfo QueryClientInfo() {
    ClientInfo ci;
    ci.elevated = false;
    ci.found = false;
    std::vector<DWORD> pids = GetClientPids();
    if (pids.empty()) return ci;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[0]);
    if (!h) return ci;
    wchar_t buf[1024];
    DWORD len = 1024;
    if (QueryFullProcessImageNameW(h, 0, buf, &len)) {
        ci.path.assign(buf, len);
        ci.found = true;
    }
    ci.elevated = IsProcessElevated(h);
    if (g_NtQuery) {
        std::vector<BYTE> mem(2048);
        for (int i = 0; i < 3; ++i) {
            ULONG ret = 0;
            NtStatus st = g_NtQuery(h, 60 /* ProcessCommandLineInformation */, mem.data(), (ULONG)mem.size(), &ret);
            if (st >= 0) {
                UnicodeStr* us = (UnicodeStr*)mem.data();
                if (us->Buffer && us->Length) {
                    std::wstring cmd(us->Buffer, us->Length / sizeof(wchar_t));
                    ci.args = StripLoginArgs(ArgsFromCmdline(cmd));
                }
                break;
            }
            if (ret > mem.size()) mem.resize(ret);
            else mem.resize(mem.size() * 2);
        }
    }
    CloseHandle(h);
    return ci;
}

// 遊戲沒在執行時使用的路徑：最後一次記住的路徑 → C:\Nexon\Mabinogi\Client.exe
static std::wstring GetValidGamePath() {
    std::wstring cached = GetCachedPath();
    if (!cached.empty() && FileExists(cached)) return cached;
    const std::wstring fallback = L"C:\\Nexon\\Mabinogi\\Client.exe";
    if (FileExists(fallback)) return fallback;
    return L"";
}

// 偵測到新的 Client.exe 行程就記住它的路徑與啟動參數 (行程換了才重新查詢)
static void RememberClientInfo(const std::vector<DWORD>& pids) {
    if (pids.empty()) return;
    if (pids[0] == g_cachedPid) return;
    ClientInfo ci = QueryClientInfo();
    if (ci.found) {
        g_cachedPid = pids[0];
        UpdateClientCache(ci.path, ci.args);
    }
}

static void TerminateAllClients(DWORD waitMs) {
    std::vector<DWORD> pids = GetClientPids();
    std::vector<HANDLE> hs;
    for (size_t i = 0; i < pids.size(); ++i) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pids[i]);
        if (h) {
            TerminateProcess(h, 0);
            hs.push_back(h);
        }
    }
    if (waitMs && !hs.empty()) {
        DWORD n = (DWORD)std::min<size_t>(hs.size(), (size_t)MAXIMUM_WAIT_OBJECTS);
        WaitForMultipleObjects(n, hs.data(), TRUE, waitMs);
    }
    for (size_t i = 0; i < hs.size(); ++i) CloseHandle(hs[i]);
}

static void RestartWorker(bool viaLauncher) {
    ClientInfo ci = QueryClientInfo();
    std::wstring clientPath;
    std::wstring args;
    if (ci.found && FileExists(ci.path)) {
        clientPath = ci.path;
        args = ci.args;
        UpdateClientCache(clientPath, args);
    } else {
        clientPath = GetValidGamePath();   // 最後一次記住的路徑 → C:\Nexon\Mabinogi\Client.exe
        args = GetCachedArgs();            // 最後一次記住的啟動參數
    }
    if (clientPath.empty() || !FileExists(clientPath)) {
        Notify(T(S_NO_GAME_PATH));
        return;
    }
    std::wstring dir = DirOf(clientPath);
    std::wstring target = clientPath;
    if (viaLauncher) {
        target = dir + L"\\Mabinogi.exe";
        if (!FileExists(target)) target = dir + L"\\mabinogi.exe";
        if (!FileExists(target)) {
            Notify(T(S_NO_LAUNCHER));
            return;
        }
        args.clear();
    }
    bool deElevate = ci.found ? !ci.elevated : false;   // 遊戲執行中時維持原本的權限等級
    g_fastUntil = GetTickCount64() + 30000;   // 重啟後 30 秒內密集偵測，新視窗一出現就立刻套用設定
    TerminateAllClients(5000);
    Sleep(300);
    DWORD err = 0;
    if (!LaunchProcess(target, args, dir, deElevate, &err)) {
        wchar_t b[96];
        wsprintfW(b, T(S_RESTART_FAIL), (unsigned long)err);
        Notify(b);
    }
}

static void StartRestart(bool viaLauncher) {
    if (g_restarting.exchange(true)) return;
    std::thread([viaLauncher]() {
        RestartWorker(viaLauncher);
        g_restarting = false;
    }).detach();
}

// ---------------------------------------------------------------------------
//  視窗管理 (無邊框 / 鎖定 / 重置)
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
//  程序優先權 / 親和性 (類似 Process Lasso)：偵測到 Client.exe 啟動後自動套用
// ---------------------------------------------------------------------------
static DWORD PrioClassFromLevel(int lv) {
    switch (lv) {
    case 1: return IDLE_PRIORITY_CLASS;
    case 2: return BELOW_NORMAL_PRIORITY_CLASS;
    case 3: return NORMAL_PRIORITY_CLASS;
    case 4: return ABOVE_NORMAL_PRIORITY_CLASS;
    case 5: return HIGH_PRIORITY_CLASS;
    case 6: return REALTIME_PRIORITY_CLASS;
    }
    return 0;
}

// 偵測核心類型 (大核 / 小核 / 超執行緒)：效率等級最高的是大核 (P-core)；非混合架構時全部視為大核
static void InitCpuTopologyImpl() {
    DWORD_PTR procMask = 0, sysMask = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &procMask, &sysMask);
    g_maskAll = sysMask;
    g_maskP = g_maskPnoHT = g_maskE = sysMask;
    g_coreCount = 0;
    for (int i = 0; i < 64; ++i) {
        if ((sysMask >> i) & 1) g_coreCount = i + 1;
        g_coreType[i] = 0;
    }
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, NULL, &len);
    if (!len) return;
    std::vector<BYTE> buf(len);
    if (!GetLogicalProcessorInformationEx(RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)buf.data(), &len)) return;
    struct CoreInfo { BYTE eff; DWORD_PTR mask; };
    std::vector<CoreInfo> cores;
    BYTE maxEff = 0, minEff = 255;
    for (DWORD off = 0; off < len;) {
        PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX p = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(buf.data() + off);
        if (p->Size == 0) break;
        if (p->Relationship == RelationProcessorCore && p->Processor.GroupCount >= 1 && p->Processor.GroupMask[0].Group == 0) {
            CoreInfo c;
            c.eff = p->Processor.EfficiencyClass;
            c.mask = p->Processor.GroupMask[0].Mask;
            cores.push_back(c);
            if (c.eff > maxEff) maxEff = c.eff;
            if (c.eff < minEff) minEff = c.eff;
        }
        off += p->Size;
    }
    if (cores.empty()) return;
    g_hybrid = (maxEff != minEff);
    DWORD_PTR mp = 0, mpn = 0, me = 0;
    for (size_t i = 0; i < cores.size(); ++i) {
        bool isP = !g_hybrid || cores[i].eff == maxEff;
        bool first = true;
        for (int b = 0; b < 64; ++b) {
            if (!((cores[i].mask >> b) & 1)) continue;
            int type;
            if (g_hybrid) type = isP ? (first ? 1 : 2) : (first ? 3 : 4);
            else type = first ? 5 : 6;
            g_coreType[b] = type;
            if (isP && first) mpn |= ((DWORD_PTR)1 << b);
            first = false;
        }
        if (isP) mp |= cores[i].mask;
        else me |= cores[i].mask;
    }
    if (mpn) g_maskPnoHT = mpn & sysMask;   // 大小核與一般 CPU 都需要：每顆 (大核) 實體核心的第一個執行緒
    if (g_hybrid) {
        if (mp) g_maskP = mp & sysMask;
        if (me) g_maskE = me & sysMask;
    }
}

static void InitCpuTopology() {
    DetectCpuVendor();
    InitCpuTopologyImpl();
    // 核心配置簽章：換到不同 CPU (或在 BIOS 改了核心 / 超執行緒設定) 時會不同
    g_topoSig = L"all=" + U64ToStr((unsigned long long)g_maskAll) + L";p=" + U64ToStr((unsigned long long)g_maskP) +
                L";e=" + U64ToStr((unsigned long long)g_maskE) + L";h=" + std::wstring(g_hybrid ? L"1" : L"0");
}

static int LevelFromPrioClass(DWORD c) {
    switch (c) {
    case IDLE_PRIORITY_CLASS: return 1;
    case BELOW_NORMAL_PRIORITY_CLASS: return 2;
    case NORMAL_PRIORITY_CLASS: return 3;
    case ABOVE_NORMAL_PRIORITY_CLASS: return 4;
    case HIGH_PRIORITY_CLASS: return 5;
    case REALTIME_PRIORITY_CLASS: return 6;
    }
    return 0;
}

// GPU 優先權：依序嘗試不同的存取權限 (部分系統需要較高權限才能讀寫)
static int ReadGpuClassPid(DWORD pid, LONG* status) {
    if (!g_D3dkmtGetPrio) {
        if (status) *status = (LONG)0xC0000002;   // STATUS_NOT_IMPLEMENTED：此系統沒有提供讀取介面
        return -1;
    }
    const DWORD masks[3] = { PROCESS_QUERY_INFORMATION, PROCESS_QUERY_INFORMATION | PROCESS_SET_INFORMATION, PROCESS_ALL_ACCESS };
    LONG last = (LONG)0xC0000022;   // STATUS_ACCESS_DENIED
    for (int i = 0; i < 3; ++i) {
        HANDLE h = OpenProcess(masks[i], FALSE, pid);
        if (!h) continue;
        int c = -1;
        LONG st = g_D3dkmtGetPrio(h, &c);
        CloseHandle(h);
        last = st;
        if (st >= 0 && c >= 0 && c <= 5) {
            if (status) *status = 0;
            return c;
        }
    }
    if (status) *status = last;
    return -1;
}

static void WriteGpuClassPid(DWORD pid, int cls) {
    if (!g_D3dkmtSetPrio || cls < 0) return;
    const DWORD masks[2] = { PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, PROCESS_ALL_ACCESS };
    for (int i = 0; i < 2; ++i) {
        HANDLE h = OpenProcess(masks[i], FALSE, pid);
        if (!h) continue;
        LONG st = g_D3dkmtSetPrio(h, cls);
        CloseHandle(h);
        if (st >= 0) return;
    }
}

static bool IsLowered(DWORD pid) {
    std::lock_guard<std::mutex> lk(g_loweredMtx);
    return g_lowered.count(pid) != 0;
}

static void MarkLowered(DWORD pid, bool on) {
    std::lock_guard<std::mutex> lk(g_loweredMtx);
    if (on) g_lowered.insert(pid);
    else g_lowered.erase(pid);
}

static void SetAffMask(unsigned long long m);

// 第一次偵測到遊戲時，把「尚未設定」的項目從執行中的遊戲讀出來並存進設定檔
static void InitBaseFromClient(DWORD pid) {
    bool needCp = (g_cfgCpuPrio == 0), needAff = (g_cfgAffMask == 0), needGpu = (g_cfgGpuPrio == 0), needIo = (g_cfgIoPrio == 0);
    if (!needCp && !needAff && !needGpu && !needIo) return;
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return;
    if (needCp) {
        DWORD c = GetPriorityClass(h);
        bool ambiguous = (c == IDLE_PRIORITY_CLASS && g_cpuEnabled && g_eco);   // 可能是本工具剛降下去的，無法判斷
        int lv = LevelFromPrioClass(c);
        if (lv && !ambiguous) SetCfg(g_cfgCpuPrio, L"CpuPriority", lv);
    }
    if (needAff) {
        DWORD_PTR pm = 0, sm = 0;
        if (GetProcessAffinityMask(h, &pm, &sm) && pm) SetAffMask((unsigned long long)pm);
    }
    if (needGpu) {
        int c = ReadGpuClassPid(pid, NULL);
        if (c >= 0) SetCfg(g_cfgGpuPrio, L"GpuPriority", c + 1);
    }
    if (needIo && g_NtQuery) {
        ULONG v = 0, ret = 0;
        if (g_NtQuery(h, 33 /* ProcessIoPriority */, &v, sizeof(v), &ret) >= 0) SetCfg(g_cfgIoPrio, L"IoPriority", (v >= 3) ? 4 : (int)v + 1);
    }
    CloseHandle(h);
}

static void ApplyBaseSettings(DWORD pid) {
    int cp = g_cfgCpuPrio, gp = g_cfgGpuPrio, io = g_cfgIoPrio;
    unsigned long long am = g_cfgAffMask;
    if (!cp && !gp && !io && !am) return;
    HANDLE h = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return;
    // 限制中 (已降低優先權) 時不套用 CPU / GPU / I/O 優先權，解除限制時會還原成設定值
    bool low = IsLowered(pid);
    if (cp && !low) {
        DWORD cls = PrioClassFromLevel(cp);
        if (SetPriorityClass(h, cls)) {
            g_prioErr = 0;
        } else {
            DWORD e = GetLastError();
            if (cls == REALTIME_PRIORITY_CLASS) SetPriorityClass(h, HIGH_PRIORITY_CLASS);   // 無法設為即時時，至少設為「高」，避免停在低優先權
            g_prioErr = e;
        }
    }
    if (am) {
        DWORD_PTR m = (DWORD_PTR)(am & (unsigned long long)g_maskAll);
        if (m) SetProcessAffinityMask(h, m);
    }
    if (gp && !low) WriteGpuClassPid(pid, gp - 1);   // 0=Idle ... 5=Realtime
    if (io && !low && g_NtSetInfo) {
        ULONG v = (ULONG)(io - 1);                            // 0=極低 1=低 2=正常 3=高
        g_NtSetInfo(h, 33 /* ProcessIoPriority */, &v, sizeof(v));
    }
    CloseHandle(h);
}

static void ApplyBaseToAll() {
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < pids.size(); ++i) ApplyBaseSettings(pids[i]);
}

static void SetAffMask(unsigned long long m) {
    g_cfgAffMask = m;
    SaveString(L"CpuAffinityMask", U64ToStr(m));
    SaveString(L"CpuTopology", g_topoSig);
    ApplyBaseToAll();
}

struct WinState { RECT client; bool hasClient; bool managed; int stable; RECT last; bool lockDone; ULONGLONG enforceUntil; bool ours; };   // ours：目前的無邊框是本工具套用的
static std::map<HWND, WinState> g_wins;   // 只在 UI 執行緒使用

static WinState& GetState(HWND h) {
    std::map<HWND, WinState>::iterator it = g_wins.find(h);
    if (it == g_wins.end()) {
        WinState ws;
        ZeroMemory(&ws, sizeof(ws));
        GetWindowRect(h, &ws.last);
        it = g_wins.insert(std::make_pair(h, ws)).first;
    }
    return it->second;
}

static bool HasCaption(HWND h) {
    LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE);
    return (s & WS_CAPTION) == WS_CAPTION;
}

static void SaveClient(HWND h, WinState& ws) {
    // 只記錄視窗模式 (有標題列) 的大小與位置：全螢幕或無邊框狀態的大小不能當成「原本的視窗大小」
    if (IsIconic(h) || IsZoomed(h) || !HasCaption(h)) return;
    RECT c;
    POINT p;
    p.x = 0;
    p.y = 0;
    GetClientRect(h, &c);
    ClientToScreen(h, &p);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) &&
        c.right >= mi.rcMonitor.right - mi.rcMonitor.left && c.bottom >= mi.rcMonitor.bottom - mi.rcMonitor.top) return;   // 客戶區涵蓋整個螢幕 (全螢幕切換中的過渡大小)
    if (c.right > 100 && c.bottom > 100) {
        ws.client.left = p.x;
        ws.client.top = p.y;
        ws.client.right = p.x + c.right;
        ws.client.bottom = p.y + c.bottom;
        ws.hasClient = true;
    }
}

static RECT DefaultClientRect(HWND h) {
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    HMONITOR m = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(m, &mi);
    const int w = 1280, hh = 720;
    RECT r;
    r.left = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    r.top = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - hh) / 2;
    r.right = r.left + w;
    r.bottom = r.top + hh;
    return r;
}

// 把「客戶區」放到指定的螢幕座標：先用 AdjustWindowRectEx 估算，再讀回實際客戶區做校正
static void PlaceClient(HWND h, const RECT& want, LONG_PTR style, LONG_PTR ex) {
    RECT o = want;
    AdjustWindowRectEx(&o, (DWORD)style, FALSE, (DWORD)ex);
    SetWindowPos(h, NULL, o.left, o.top, o.right - o.left, o.bottom - o.top,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    for (int i = 0; i < 3; ++i) {
        RECT c;
        POINT p;
        p.x = 0;
        p.y = 0;
        GetClientRect(h, &c);
        ClientToScreen(h, &p);
        RECT a;
        a.left = p.x;
        a.top = p.y;
        a.right = p.x + c.right;
        a.bottom = p.y + c.bottom;
        if (a.left == want.left && a.top == want.top && a.right == want.right && a.bottom == want.bottom) break;
        RECT w;
        GetWindowRect(h, &w);
        SetWindowPos(h, NULL,
                     w.left + (want.left - a.left),
                     w.top + (want.top - a.top),
                     (w.right - w.left) + ((want.right - want.left) - (a.right - a.left)),
                     (w.bottom - w.top) + ((want.bottom - want.top) - (a.bottom - a.top)),
                     SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

// 改變樣式但保持「客戶區」大小與位置不變 (反覆鎖定 / 解鎖不會越變越小)
static void SetStyleKeepClient(HWND h, LONG_PTR newStyle) {
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    bool normal = !IsIconic(h) && !IsZoomed(h);
    RECT want;
    want.left = want.top = want.right = want.bottom = 0;
    if (normal) {
        RECT cr;
        POINT tl;
        tl.x = 0;
        tl.y = 0;
        GetClientRect(h, &cr);
        ClientToScreen(h, &tl);
        want.left = tl.x;
        want.top = tl.y;
        want.right = tl.x + cr.right;
        want.bottom = tl.y + cr.bottom;
    }
    SetWindowLongPtrW(h, GWL_STYLE, newStyle);
    if (normal && want.right > want.left && want.bottom > want.top) {
        PlaceClient(h, want, newStyle, ex);
    } else {
        SetWindowPos(h, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

// 鎖定位置：記錄鎖定時的視窗左上角、「移動」系統選單灰階；使用者拖曳時取消並回到原位
static void UpdateLockPos(HWND h) {
    RECT r;
    GetWindowRect(h, &r);
    POINT p;
    p.x = r.left;
    p.y = r.top;
    g_lockPos[h] = p;
}

static void SetMoveMenu(HWND h, bool enabled) {
    HMENU sm = GetSystemMenu(h, FALSE);
    if (!sm) return;
    UINT f = MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(sm, SC_MOVE, f);
    if (g_lockStyle == 0) {   // 不改視窗樣式的鎖定：「大小」「最大化」也一起變灰
        EnableMenuItem(sm, SC_SIZE, f);
        EnableMenuItem(sm, SC_MAXIMIZE, f);
    }
}

static void EnsureLockState(HWND h) {
    if (g_lockPos.find(h) == g_lockPos.end()) UpdateLockPos(h);
    SetMoveMenu(h, false);
}

// 系統每次開啟標題列選單都會重設「移動」的狀態：偵測到選單開啟就立刻變灰，
// 並在接下來約 0.25 秒內每 30 毫秒再補一次 (遊戲自己處理選單時可能晚一步重設)
static void RegrayAllLocked() {
    if (!g_locked) return;
    for (std::map<HWND, POINT>::iterator it = g_lockPos.begin(); it != g_lockPos.end(); ++it) SetMoveMenu(it->first, false);
    if (g_gameHwnd && g_lockPos.find(g_gameHwnd) == g_lockPos.end()) SetMoveMenu(g_gameHwnd, false);
}

static void StartRegrayBurst() {
    g_regrayLeft = 8;
    if (g_hWnd) SetTimer(g_hWnd, 4, 30, NULL);
}

static void ApplyLock(HWND h, bool lock) {
    if (!HasCaption(h)) return;   // 無邊框狀態下沒有邊框可鎖，還原時才會套用
    if (g_lockStyle == 1) {       // 舊做法：移除縮放邊框與最大化按鈕 (部分情況下遊戲自己切換顯示器模式會沒有反應)
        LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE);
        if (lock) s &= ~(LONG_PTR)(WS_THICKFRAME | WS_MAXIMIZEBOX);
        else s |= (LONG_PTR)(WS_THICKFRAME | WS_MAXIMIZEBOX);
        SetStyleKeepClient(h, s);
    }
    if (lock) {
        UpdateLockPos(h);
        SetMoveMenu(h, false);
    } else {
        g_lockPos.erase(h);
        SetMoveMenu(h, true);
    }
}

// ---------------------------------------------------------------------------
//  遊戲的三種顯示器模式：視窗模式 / 全螢幕模式 / 無邊框全視窗模式
//  本工具的無邊框 / 鎖定 / 重置只在「視窗模式」(有標題列) 運作，以及「本工具自己套用的無邊框」(可以還原回視窗模式)；
//  遊戲自己的全螢幕模式與無邊框全視窗模式 (沒有標題列、涵蓋整個螢幕、不是本工具套用的) 一律不去動
// ---------------------------------------------------------------------------
static bool RectCoversMonitor(HWND h) {
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT wr;
    if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) || !GetWindowRect(h, &wr)) return false;
    return wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top && wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
}

static bool RectIsWorkArea(HWND h) {
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT wr;
    if (!GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi) || !GetWindowRect(h, &wr)) return false;
    return EqualRect(&wr, &mi.rcWork) != 0;
}

// 本工具套用的無邊框是否還維持著：回到視窗模式 (有標題列)，或遊戲自己切成全螢幕 / 無邊框全視窗 (涵蓋整個螢幕而且不是工作區大小) 時就放手
static void UpdateOursFlag(HWND h, WinState& ws) {
    if (!ws.ours) return;
    if (HasCaption(h)) {
        ws.ours = false;
        return;
    }
    if (RectCoversMonitor(h) && !RectIsWorkArea(h)) ws.ours = false;
}

// 目前是不是本工具可以控制的狀態：視窗模式，或本工具套用的無邊框
static bool IsControllable(HWND h, WinState& ws) {
    UpdateOursFlag(h, ws);
    return HasCaption(h) || ws.ours;
}

static void ApplyBorderless(HWND h) {
    if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
    LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE);
    s &= ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME);
    SetWindowLongPtrW(h, GWL_STYLE, s);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    HMONITOR m = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(m, &mi);
    SetWindowPos(h, HWND_TOP, mi.rcWork.left, mi.rcWork.top,
                 mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                 SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    GetState(h).ours = true;   // 這個無邊框是本工具套用的
}

static void RestoreWindow(HWND h, WinState& ws) {
    ws.ours = false;
    if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
    LONG_PTR s = GetWindowLongPtrW(h, GWL_STYLE) | (LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX);
    if (g_locked && g_lockStyle == 1) s &= ~(LONG_PTR)(WS_THICKFRAME | WS_MAXIMIZEBOX);
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    SetWindowLongPtrW(h, GWL_STYLE, s);
    RECT c = ws.hasClient ? ws.client : DefaultClientRect(h);
    PlaceClient(h, c, s, ex);
    if (g_locked) {
        UpdateLockPos(h);
        SetMoveMenu(h, false);
    } else {
        g_lockPos.erase(h);
        SetMoveMenu(h, true);
    }
}

static void ToggleBorderless() {
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty()) {
        ShowNoGameDialog();
        return;
    }
    LimitPause lp;
    bool handled = false;
    for (size_t i = 0; i < wins.size(); ++i) {
        HWND h = wins[i];
        WinState& ws = GetState(h);
        UpdateOursFlag(h, ws);
        if (HasCaption(h)) {   // 視窗模式：切換成無邊框
            ws.managed = true;
            if (IsIconic(h) || IsZoomed(h)) ShowWindow(h, SW_RESTORE);
            SaveClient(h, ws);
            ApplyBorderless(h);
            g_borderless = true;
            handled = true;
        } else if (ws.ours) {   // 本工具套用的無邊框：還原回視窗模式
            ws.managed = true;
            RestoreWindow(h, ws);
            g_borderless = false;
            handled = true;
        }
        // 其他：遊戲自己的全螢幕 / 無邊框全視窗模式，不處理
    }
    if (!handled) {
        Notify(T(S_TIP_WINDOWED));
        return;
    }
    SaveWindowState();
}

static void ResetWindow() {
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty()) {
        ShowNoGameDialog();
        return;
    }
    LimitPause lp;
    bool handled = false;
    for (size_t i = 0; i < wins.size(); ++i) {
        WinState& ws = GetState(wins[i]);
        if (!IsControllable(wins[i], ws)) continue;   // 遊戲自己的全螢幕 / 無邊框全視窗模式：不處理
        ws.managed = true;
        RestoreWindow(wins[i], ws);
        handled = true;
    }
    if (!handled) {
        Notify(T(S_TIP_WINDOWED));
        return;
    }
    g_borderless = false;
    SaveWindowState();
}

static void ToggleLock() {
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty() && !g_locked) {
        ShowNoGameDialog();
        return;
    }
    g_locked = !g_locked;
    LimitPause lp;
    for (size_t i = 0; i < wins.size(); ++i) ApplyLock(wins[i], g_locked);
    if (!g_locked) g_lockPos.clear();
    SaveWindowState();
}

// 工具啟動時：同步遊戲現況到選單勾選狀態
static void InitialSync() {
    RememberClientInfo(GetClientPids());
    std::vector<HWND> wins = GetGameWindows();
    if (wins.empty()) return;   // 遊戲沒開：沿用設定檔記錄的無邊框 / 鎖定狀態
    bool sawCaption = false, sawOurs = false;
    for (size_t i = 0; i < wins.size(); ++i) {
        HWND h = wins[i];
        WinState& ws = GetState(h);
        ws.managed = true;
        if (HasCaption(h)) {
            sawCaption = true;
            SaveClient(h, ws);
            if (g_lockStyle == 1) {   // 舊做法的鎖定會移除縮放邊框：依視窗樣式判斷目前是否鎖定
                LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE);
                g_locked = ((st & WS_THICKFRAME) == 0);
            }
            if (g_locked) EnsureLockState(h);
        } else if (RectIsWorkArea(h)) {
            ws.ours = true;   // 鋪滿工作區的無邊框：視為之前由本工具套用的 (本工具重新啟動)
            sawOurs = true;
        }
        // 其他：遊戲自己的全螢幕 / 無邊框全視窗模式，不當作本工具的無邊框
    }
    if (sawOurs) g_borderless = true;
    else if (sawCaption) g_borderless = false;   // 只有遊戲自己的全螢幕時，沿用設定檔記錄的狀態
}

// 每 500ms：偵測「新出現的遊戲視窗」(重啟遊戲後)，穩定後自動套用目前的無邊框/鎖定狀態
// ---------------------------------------------------------------------------
//  隱藏遊戲在工作列上的按鈕 (ITaskbarList::DeleteTab / AddTab)
//  只影響工作列按鈕，不改變視窗本身
// ---------------------------------------------------------------------------
static bool EnsureTaskbarList() {
    if (g_taskbarList) return true;
    ITaskbarList* tl = NULL;
    if (FAILED(CoCreateInstance(__uuidof(TaskbarList), NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl))) || !tl) return false;
    if (FAILED(tl->HrInit())) {
        tl->Release();
        return false;
    }
    g_taskbarList = tl;
    return true;
}

static void ReleaseTaskbarList() {
    if (g_tbl3) {
        g_tbl3->Release();
        g_tbl3 = NULL;
    }
    if (g_gearIcon) {
        DestroyIcon(g_gearIcon);
        g_gearIcon = NULL;
    }
    if (g_taskbarList) {
        g_taskbarList->Release();
        g_taskbarList = NULL;
    }
}

// 對所有遊戲視窗套用 (hide = true：隱藏工作列按鈕；false：顯示)
static void ApplyTaskbarButtons(bool hide) {
    if (!EnsureTaskbarList()) return;
    for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end(); ++it) {
        if (!IsWindow(it->first)) continue;
        if (hide) g_taskbarList->DeleteTab(it->first);
        else g_taskbarList->AddTab(it->first);
    }
    g_tbLastApply = GetTickCount64();
}

// ---------------------------------------------------------------------------
//  限制滑鼠移動範圍 (ClipCursor)
//  避免遊戲在全螢幕模式下，滑鼠移到畫面邊緣時觸發視角變化：
//  只有在「選單已啟用、遊戲為前景視窗、而且處於全螢幕模式」時，才把滑鼠限制在遊戲畫面內縮 g_mouseClipMargin 像素的範圍內；
//  其餘情況 (切到別的視窗、最小化、離開全螢幕、關閉功能、結束本工具) 一律立刻放掉
// ---------------------------------------------------------------------------
// 全螢幕模式：視窗沒有標題列，而且完全涵蓋所在的整個螢幕
static bool IsFullscreenWindow(HWND h) {
    return !HasCaption(h) && RectCoversMonitor(h);
}

// 系統目前是否有 Direct3D 獨佔全螢幕的程式在執行 (遊戲的「全螢幕模式」；「無邊框全視窗模式」不算)。
// 回傳 SHQueryUserNotificationState 的狀態值，查詢失敗時回傳 -1
static int QueryD3DFullscreenState() {
    QUERY_USER_NOTIFICATION_STATE st;
    if (FAILED(SHQueryUserNotificationState(&st))) return -1;
    return (int)st;
}

// 前景視窗是不是遊戲的視窗：已追蹤的遊戲主視窗，或和遊戲同一個行程的其他視窗
// (從 Alt+Tab 回到遊戲時，前景視窗不一定剛好是已追蹤的主視窗)
static bool IsGameForeground(HWND fg) {
    if (!fg) return false;
    if (g_wins.find(fg) != g_wins.end()) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid != 0 && pid == g_gamePid;
}

// 放掉本工具設定的滑鼠限制 (不處理計時器)
static void ReleaseClipOnly() {
    if (!g_clipActive) return;
    RECT cur;
    if (GetClipCursor(&cur) && EqualRect(&cur, &g_clipRect)) ClipCursor(NULL);   // 只放掉自己設定的，不動遊戲等其他程式設定的
    g_clipActive = false;
}

// 完全停止 (結束本工具時)
static void ReleaseMouseClip() {
    ReleaseClipOnly();
    if (g_clipTimerOn) {
        KillTimer(g_hWnd, 7);
        g_clipTimerOn = false;
    }
}

static void UpdateMouseClip() {
    if (!g_mouseClip && !g_clipActive) return;
    HWND fg = GetForegroundWindow();
    bool gameFg = g_mouseClip && IsGameForeground(fg);
    bool want = false;
    RECT r = { 0, 0, 0, 0 }, wr = { 0, 0, 0, 0 }, mr = { 0, 0, 0, 0 };
    bool iconic = false, caption = false, full = false, exclusive = false, topmost = false;
    unsigned long wstyle = 0, wexstyle = 0;
    int quns = -1;
    if (gameFg) {
        iconic = IsIconic(fg) != 0;
        caption = HasCaption(fg);
        full = IsFullscreenWindow(fg);
        wstyle = (unsigned long)GetWindowLongPtrW(fg, GWL_STYLE);
        wexstyle = (unsigned long)GetWindowLongPtrW(fg, GWL_EXSTYLE);
        topmost = (wexstyle & WS_EX_TOPMOST) != 0;
        if (full) {
            quns = QueryD3DFullscreenState();
            exclusive = (quns == QUNS_RUNNING_D3D_FULL_SCREEN);
        }
        GetWindowRect(fg, &wr);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcMonitor;
        if (!iconic && full && (exclusive || g_mouseClipBorderless)) {   // 只在全螢幕模式 (獨佔全螢幕) 限制；ini 的 MouseClipBorderless=1 時無邊框全視窗模式也限制
            RECT cr;
            if (GetClientRect(fg, &cr)) {
                POINT tl = { cr.left, cr.top }, br = { cr.right, cr.bottom };
                ClientToScreen(fg, &tl);
                ClientToScreen(fg, &br);
                int w = br.x - tl.x, h = br.y - tl.y;
                int m = std::min(g_mouseClipMargin, std::max(0, (std::min(w, h) - 2) / 2));   // 避免範圍縮到沒有大小
                r.left = tl.x + m;
                r.top = tl.y + m;
                r.right = br.x - m;
                r.bottom = br.y - m;
                want = (r.right - r.left > 0 && r.bottom - r.top > 0);
            }
        }
    }
    if (gameFg) {   // 診斷：只記錄遊戲為前景時的狀態，內容有變化才更新
        RECT sys = { 0, 0, 0, 0 };
        GetClipCursor(&sys);
        char b[480];
        snprintf(b, sizeof(b), "mouseclip: game foreground, iconic=%d caption=%d fullscreen=%d d3dState=%d exclusive=%d topmost=%d style=0x%08lX exStyle=0x%08lX locked=%d lockStyle=%d window=[%ld,%ld,%ld,%ld] monitor=[%ld,%ld,%ld,%ld] want=%d active=%d target=[%ld,%ld,%ld,%ld] systemClip=[%ld,%ld,%ld,%ld]",
                 iconic ? 1 : 0, caption ? 1 : 0, full ? 1 : 0, quns, exclusive ? 1 : 0, topmost ? 1 : 0, wstyle, wexstyle, g_locked ? 1 : 0, g_lockStyle,
                 (long)wr.left, (long)wr.top, (long)wr.right, (long)wr.bottom, (long)mr.left, (long)mr.top, (long)mr.right, (long)mr.bottom,
                 want ? 1 : 0, g_clipActive ? 1 : 0, (long)r.left, (long)r.top, (long)r.right, (long)r.bottom,
                 (long)sys.left, (long)sys.top, (long)sys.right, (long)sys.bottom);
        std::string cur = b;
        if (cur != g_clipDbg) {
            g_clipDbg = cur;
            g_clipDbgTick = GetTickCount64();
        }
    }
    // 計時器：只有「功能啟用而且遊戲是前景」時才每 0.2 秒確認一次，
    // 所以全螢幕切換、從 Alt+Tab 回來這類過渡狀態都會在 0.2 秒內補上；不在遊戲裡時沒有計時器
    if (gameFg && !g_clipTimerOn) {
        SetTimer(g_hWnd, 7, 200, NULL);
        g_clipTimerOn = true;
    } else if (!gameFg && g_clipTimerOn) {
        KillTimer(g_hWnd, 7);
        g_clipTimerOn = false;
    }
    if (!want) {
        ReleaseClipOnly();
        return;
    }
    RECT cur;
    if (!g_clipActive || !GetClipCursor(&cur) || !EqualRect(&cur, &r)) {   // 遊戲自己改了限制範圍時再設定回來
        ClipCursor(&r);
        g_clipRect = r;
        g_clipActive = true;
    }
}

static void SyncWindows() {
    ULONGLONG now = GetTickCount64();
    std::vector<DWORD> pids = GetClientPids();
    RememberClientInfo(pids);
    DWORD newGamePid = pids.empty() ? 0 : pids[0];
    if (g_gamePid != newGamePid) {
        g_gamePid = newGamePid;
        if (g_monWake) SetEvent(g_monWake);   // 取樣執行緒依新的遊戲行程重新開始
    }
    g_fpsPid = newGamePid;
    UpdateGameHook();
    g_gameHwnd = NULL;
    bool busy = (now < g_fastUntil);   // 重啟遊戲後的一段時間內使用密集偵測

    // 優先權 / 親和性 / GPU / I/O：新偵測到的 Client 立即套用；偵測後 15 秒內每個週期確認一次，
    // 之後每 2 秒確認一次 (被遊戲或啟動器改回去時會再套用；限制中已降低優先權的行程不會被覆蓋)
    for (size_t i = 0; i < pids.size(); ++i) {
        std::map<DWORD, BaseTrack>::iterator it = g_base.find(pids[i]);
        if (it == g_base.end()) {
            BaseTrack bt;
            bt.since = now;
            bt.next = now + 2000;
            g_base[pids[i]] = bt;
            InitBaseFromClient(pids[i]);    // 尚未設定的項目：讀取目前值並存檔
            ApplyBaseSettings(pids[i]);     // 其餘：套用設定檔的值
            g_forceRefresh = true;          // 讓 CPU 限制引擎也立刻接手這個新行程
            WakeEngine();
            busy = true;
        } else {
            bool early = (now - it->second.since) < 15000;
            if (early) busy = true;
            if (early || now >= it->second.next) {
                ApplyBaseSettings(pids[i]);
                it->second.next = now + 2000;
            }
        }
    }
    for (std::map<DWORD, BaseTrack>::iterator it = g_base.begin(); it != g_base.end();) {
        if (std::find(pids.begin(), pids.end(), it->first) == pids.end()) it = g_base.erase(it);
        else ++it;
    }

    // 視窗：鎖定大小 / 無邊框
    std::vector<HWND> alive;
    for (size_t i = 0; i < pids.size(); ++i) {
        HWND h = FindMainWindow(pids[i]);
        if (!h) continue;
        alive.push_back(h);
        if (alive.size() == 1) g_gameHwnd = h;
        WinState& ws = GetState(h);
        RECT r;
        GetWindowRect(h, &r);
        bool big = (r.right - r.left) > 100 && (r.bottom - r.top) > 100 && !IsIconic(h);
        bool cap = HasCaption(h);
        if (!ws.managed) {
            busy = true;
            // 鎖定視窗大小：視窗一出現就立即套用 (保持客戶區不變，不需等視窗穩定)
            if (big && cap && g_locked && !g_borderless && !ws.lockDone) {
                LimitPause lp;
                ApplyLock(h, true);
                ws.lockDone = true;
                GetWindowRect(h, &r);
            }
            if (big && EqualRect(&r, &ws.last)) ws.stable++;
            else ws.stable = 0;
            ws.last = r;
            if (ws.stable >= 3) {   // 視窗大小穩定後 (約 0.75 秒) 才記錄原始大小並套用無邊框
                ws.managed = true;
                ws.enforceUntil = now + 20000;
                if (cap) {
                    LimitPause lp;
                    SaveClient(h, ws);
                    if (g_borderless) ApplyBorderless(h);
                    else if (g_locked) ApplyLock(h, true);
                }
            }
        }
        if (g_locked && cap) {
            EnsureLockState(h);   // 持續維持「移動」灰階與鎖定位置記錄
            // 遊戲自己把縮放邊框加回來時，只把樣式改回去 (保持目前的客戶區大小與位置，不會重設視窗大小)
            if (g_lockStyle == 1 && !g_borderless && !IsIconic(h) && (GetWindowLongPtrW(h, GWL_STYLE) & WS_THICKFRAME)) {
                LimitPause lp;
                ApplyLock(h, true);
            }
        }
    }
    for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end();) {
        if (std::find(alive.begin(), alive.end(), it->first) == alive.end()) {
            g_lockPos.erase(it->first);
            it = g_wins.erase(it);
        } else {
            ++it;
        }
    }
    // 隱藏遊戲工作列按鈕：遊戲視窗改變 (例如遊戲重啟) 時立刻套用，之後每 5 秒再確認一次
    // (視窗最小化 / 還原、explorer 重啟等情況下，按鈕可能被系統重新加回來)
    if (g_hideTaskbar && !g_wins.empty()) {
        size_t sig = 1;
        for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end(); ++it) sig = sig * 31 + (size_t)it->first;
        if (sig != g_tbSig || GetTickCount64() - g_tbLastApply >= 5000) {
            g_tbSig = sig;
            ApplyTaskbarButtons(true);
        }
    }
    UpdateMouseClip();   // 限制滑鼠移動範圍 (依目前的前景視窗確認)
    // 忙碌時 250ms 密集偵測，其餘時間每 1 秒檢查一次，降低閒置 CPU 使用
    UpdateOverlayVisibility();
    UINT want = busy ? kFastMs : kIdleMs;
    if (want != g_syncInterval) {
        g_syncInterval = want;
        SetTimer(g_hWnd, 1, want, NULL);
    }
}

// ---------------------------------------------------------------------------
//  CPU 限制引擎 (BES 風格)
//    * 每個週期內：暫停 N% 時間、執行其餘時間；週期隨比例自動調整 (執行片段至少約 4ms)
//    * 持久化 handle，不在迴圈內反覆 OpenProcess / 建立 Process 物件
//    * 前景判斷以「行程」為單位 (遊戲對話框也算前景)，且用事件即時喚醒
//    * 高解析度計時器 + QPC 補償，避免 Sleep() 的 15.6ms 粒度造成比例不準
//    * 限制期間可選擇同時降為 IDLE 優先權 + EcoQoS (Win11 會移到 E-core)
// ---------------------------------------------------------------------------
struct Target {
    DWORD pid;
    HANDLE h;
    HWND wnd;
    bool suspended;
    bool lowered;
    DWORD oldPrio;
    HWND iconWnd;       // 目前圖示狀態所屬的視窗
    bool iconBlue;      // 遊戲視窗圖示目前是否為藍色版
    HICON origBig, origSmall, blueBig, blueSmall;
    HICON restBig, restSmall;   // 還原時使用的圖示 (原本沒有自己的圖示時，改用視窗類別的圖示)
    int oldGpu, oldIo;          // 限制前的 GPU 優先權 (0..5) / I/O 優先權 (0..3)，-1 = 未知
    bool blueBigOwned, blueSmallOwned;
};

static void WaitMs(double ms) {
    if (ms < 0.2) return;
    if (g_timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(ms * 10000.0);
        if (SetWaitableTimer(g_timer, &due, 0, NULL, NULL, FALSE)) {
            HANDLE hs[2] = { g_timer, g_wake };
            WaitForMultipleObjects(2, hs, FALSE, INFINITE);
            return;
        }
    }
    WaitForSingleObject(g_wake, (DWORD)(ms + 0.5));
}

static void CalcSlices(int ratioPct, double* suspendMs, double* cycleMs) {
    double r = (double)std::max(1, std::min(99, ratioPct)) / 100.0;
    const double runMin = 4.0;
    double cycle = runMin / (1.0 - r);
    if (cycle < 25.0) cycle = 25.0;
    if (cycle > 120.0) cycle = 120.0;
    double run = cycle * (1.0 - r);
    if (run < 2.0) run = 2.0;
    *cycleMs = cycle;
    *suspendMs = cycle - run;
}

static void SuspendT(Target& t) {
    if (!t.suspended && g_NtSuspend && g_NtSuspend(t.h) >= 0) t.suspended = true;
}

static void ResumeT(Target& t) {
    if (t.suspended) {
        if (g_NtResume) g_NtResume(t.h);
        t.suspended = false;
    }
}

static void SetEco(HANDLE h, bool on) {
    if (!g_SetProcInfo) return;
    PowerThrottleState s;
    s.Version = 1;
    s.ControlMask = on ? 1 : 0;
    s.StateMask = on ? 1 : 0;
    g_SetProcInfo(h, 4 /* ProcessPowerThrottling */, &s, sizeof(s));
}

static int ReadGpuClass(HANDLE h) {
    int c = -1;
    if (g_D3dkmtGetPrio && g_D3dkmtGetPrio(h, &c) >= 0 && c >= 0 && c <= 5) return c;
    return -1;
}

static int ReadIoHint(HANDLE h) {
    ULONG v = 0, ret = 0;
    if (g_NtQuery && g_NtQuery(h, 33 /* ProcessIoPriority */, &v, sizeof(v), &ret) >= 0) return (v >= 3) ? 3 : (int)v;
    return -1;
}

static void WriteGpuClass(HANDLE h, int c) {
    if (c >= 0 && g_D3dkmtSetPrio) g_D3dkmtSetPrio(h, c);
}

static void WriteIoHint(HANDLE h, int v) {
    if (v >= 0 && g_NtSetInfo) {
        ULONG x = (ULONG)v;
        g_NtSetInfo(h, 33 /* ProcessIoPriority */, &x, sizeof(x));
    }
}

// 限制生效時：CPU 優先權降為 Idle、GPU 優先權降為 Idle、I/O 優先權降為極低，並啟用節能模式
static void LowerT(Target& t) {
    DWORD p = GetPriorityClass(t.h);
    if (p && p != IDLE_PRIORITY_CLASS) t.oldPrio = p;
    t.oldGpu = ReadGpuClass(t.h);
    t.oldIo = ReadIoHint(t.h);
    SetPriorityClass(t.h, IDLE_PRIORITY_CLASS);
    WriteGpuClass(t.h, 0);
    WriteIoHint(t.h, 0);
    SetEco(t.h, true);
    t.lowered = true;
    MarkLowered(t.pid, true);
}

// 解除限制：有設定值就還原成設定值，否則還原成限制前的值
static void RestoreT(Target& t) {
    DWORD cfg = PrioClassFromLevel(g_cfgCpuPrio);
    DWORD back = cfg ? cfg : t.oldPrio;
    if (back) SetPriorityClass(t.h, back);
    int gp = g_cfgGpuPrio;
    WriteGpuClass(t.h, gp ? gp - 1 : t.oldGpu);
    int io = g_cfgIoPrio;
    WriteIoHint(t.h, io ? io - 1 : t.oldIo);
    SetEco(t.h, false);
    t.lowered = false;
    t.oldPrio = 0;
    t.oldGpu = -1;
    t.oldIo = -1;
    MarkLowered(t.pid, false);
}

// 限制中若優先權被其他工具 (例如 Process Lasso) 改回去，再降低一次
static void EnforceLow(Target& t) {
    if (GetPriorityClass(t.h) != IDLE_PRIORITY_CLASS) SetPriorityClass(t.h, IDLE_PRIORITY_CLASS);
}

static HICON CreateBlueIcon(HICON src);

struct StaleIconCtx { std::vector<DWORD> pids; };

static BOOL CALLBACK RecoverIconEnum(HWND w, LPARAM lp);

static HICON QueryWndIcon(HWND w, WPARAM type) {
    DWORD_PTR res = 0;
    if (!SendMessageTimeoutW(w, WM_GETICON, type, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 300, &res)) return NULL;
    return (HICON)res;
}

// 本工具被強制結束時 (例如 build.bat 重新建置)，記憶體裡的原本圖示會遺失，遊戲視窗會一直留著藍色圖示。
// 所以換成藍色圖示之前，先把「原本的圖示」記在遊戲視窗的視窗屬性上；本工具下次啟動時 (RecoverStaleIcons) 用它換回去
static const wchar_t* const kPropIconBlue = L"ClientManager.IconBlue";
static const wchar_t* const kPropIconBig = L"ClientManager.OrigBig";
static const wchar_t* const kPropIconSmall = L"ClientManager.OrigSmall";

static void ClearIconProps(HWND w) {
    RemovePropW(w, kPropIconBlue);
    RemovePropW(w, kPropIconBig);
    RemovePropW(w, kPropIconSmall);
}

static bool SetWndIcon(HWND w, WPARAM type, HICON ic) {
    DWORD_PTR res = 0;
    return SendMessageTimeoutW(w, WM_SETICON, type, (LPARAM)ic, SMTO_ABORTIFHUNG | SMTO_BLOCK, 300, &res) != 0;
}

static BOOL CALLBACK RecoverIconEnum(HWND w, LPARAM lp) {
    StaleIconCtx* c = (StaleIconCtx*)lp;
    if (!GetPropW(w, kPropIconBlue)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (std::find(c->pids.begin(), c->pids.end(), pid) == c->pids.end()) return TRUE;
    SetWndIcon(w, ICON_BIG, (HICON)GetPropW(w, kPropIconBig));
    SetWndIcon(w, ICON_SMALL, (HICON)GetPropW(w, kPropIconSmall));
    ClearIconProps(w);
    return TRUE;
}

// 上次若被強制結束，遊戲視窗可能還留著藍色圖示：用視窗屬性裡記錄的原本圖示換回去
static void RecoverStaleIcons() {
    StaleIconCtx c;
    c.pids = GetClientPids();
    if (c.pids.empty()) return;
    EnumWindows(RecoverIconEnum, (LPARAM)&c);
}

static void FreeIcons(Target& t) {
    if (t.blueBig && t.blueBigOwned) DestroyIcon(t.blueBig);
    if (t.blueSmall && t.blueSmallOwned) DestroyIcon(t.blueSmall);
    t.blueBig = t.blueSmall = NULL;
    t.blueBigOwned = t.blueSmallOwned = false;
    t.origBig = t.origSmall = NULL;
    t.restBig = t.restSmall = NULL;
    t.iconBlue = false;
    t.iconWnd = NULL;
}

// 用「當初換成藍色的那個視窗」把圖示換回去 (遊戲主視窗的判斷可能隨最小化等狀態改變，所以不能用 t.wnd)
static bool RestoreClientIcon(Target& t) {
    if (!t.iconBlue) return true;
    HWND w = t.iconWnd;
    if (!w || !IsWindow(w)) {
        t.iconBlue = false;
        return true;
    }
    bool ok1 = SetWndIcon(w, ICON_BIG, t.restBig);
    bool ok2 = SetWndIcon(w, ICON_SMALL, t.restSmall);
    if (ok1 && ok2) ClearIconProps(w);
    if (ok1 && ok2) t.iconBlue = false;
    return ok1 && ok2;   // 失敗時保持藍色狀態，下個週期重試
}

// 限制生效時，把遊戲視窗 (工作列 / 標題列) 的圖示換成自己圖示的藍色版；結束後換回原本的圖示
static void SetClientIconBlue(Target& t, bool blue) {
    if (!blue) {
        RestoreClientIcon(t);
        return;
    }
    if (!t.wnd || !IsWindow(t.wnd)) return;
    if (t.iconWnd != t.wnd) {
        RestoreClientIcon(t);   // 主視窗換了：先把舊視窗換回去
        FreeIcons(t);
        t.iconWnd = t.wnd;
    }
    if (t.iconBlue) return;
    if (!t.blueBig) {
        t.origBig = QueryWndIcon(t.wnd, ICON_BIG);
        t.origSmall = QueryWndIcon(t.wnd, ICON_SMALL);
        HICON baseBig = t.origBig ? t.origBig : (HICON)GetClassLongPtrW(t.wnd, GCLP_HICON);
        HICON baseSmall = t.origSmall ? t.origSmall : (HICON)GetClassLongPtrW(t.wnd, GCLP_HICONSM);
        if (!baseBig) baseBig = baseSmall;
        if (!baseSmall) baseSmall = baseBig;
        t.restBig = baseBig;
        t.restSmall = baseSmall;
        HICON bb = baseBig ? CreateBlueIcon(baseBig) : NULL;
        if (bb && bb != baseBig) {
            t.blueBig = bb;
            t.blueBigOwned = true;
        } else {
            t.blueBig = g_iconBlue;   // 無法調色時改用本工具的藍色圖示
            t.blueBigOwned = false;
        }
        HICON bs = baseSmall ? CreateBlueIcon(baseSmall) : NULL;
        if (bs && bs != baseSmall) {
            t.blueSmall = bs;
            t.blueSmallOwned = true;
        } else {
            t.blueSmall = g_iconBlue;
            t.blueSmallOwned = false;
        }
    }
    if (!t.blueBig) return;
    SetPropW(t.wnd, kPropIconBig, (HANDLE)t.restBig);       // 先記下原本的圖示，再換成藍色
    SetPropW(t.wnd, kPropIconSmall, (HANDLE)t.restSmall);
    SetPropW(t.wnd, kPropIconBlue, (HANDLE)1);
    SetWndIcon(t.wnd, ICON_BIG, t.blueBig);
    SetWndIcon(t.wnd, ICON_SMALL, t.blueSmall ? t.blueSmall : t.blueBig);
    t.iconBlue = true;
}

static void RefreshTargets(std::vector<Target>& ts) {
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < ts.size();) {
        if (std::find(pids.begin(), pids.end(), ts[i].pid) == pids.end()) {
            FreeIcons(ts[i]);
            MarkLowered(ts[i].pid, false);
            CloseHandle(ts[i].h);
            ts.erase(ts.begin() + i);
        } else {
            ++i;
        }
    }
    for (size_t k = 0; k < pids.size(); ++k) {
        DWORD pid = pids[k];
        bool have = false;
        for (size_t i = 0; i < ts.size(); ++i) {
            if (ts[i].pid == pid) {
                ts[i].wnd = FindMainWindow(pid);
                have = true;
                break;
            }
        }
        if (have) continue;
        HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME | PROCESS_SET_INFORMATION | PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) h = OpenProcess(PROCESS_SUSPEND_RESUME | PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) h = OpenProcess(PROCESS_SUSPEND_RESUME | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) continue;
        Target t;
        ZeroMemory(&t, sizeof(t));
        t.oldGpu = -1;
        t.oldIo = -1;
        t.pid = pid;
        t.h = h;
        t.wnd = FindMainWindow(pid);
        ts.push_back(t);
    }
}

static void BeginPeriod() {
    if (!g_hiRes && !g_periodOn) {
        timeBeginPeriod(1);
        g_periodOn = true;
    }
}

static void EndPeriod() {
    if (g_periodOn) {
        timeEndPeriod(1);
        g_periodOn = false;
    }
}

static void ReleaseTargets(std::vector<Target>& ts) {
    for (size_t i = 0; i < ts.size(); ++i) {
        ResumeT(ts[i]);
        RestoreClientIcon(ts[i]);
        FreeIcons(ts[i]);
        if (ts[i].lowered) {
            RestoreT(ts[i]);
            if (g_hWnd) PostMessageW(g_hWnd, WM_UI_REAPPLY, (WPARAM)ts[i].pid, 0);
        }
        CloseHandle(ts[i].h);
    }
    ts.clear();
}

static void EngineThread() {
    std::vector<Target> ts;
    ULONGLONG lastRefresh = 0;
    int lastUi = -1;
    while (g_run) {
        if (g_limitPause > 0) {
            // 調整視窗期間：先解除所有暫停，等調整完成後再恢復限制
            for (size_t i = 0; i < ts.size(); ++i) ResumeT(ts[i]);
            if (g_pauseAck) SetEvent(g_pauseAck);
            WaitForSingleObject(g_wake, 50);
            continue;
        }
        int mode = g_cpuEnabled ? (int)g_mode : 0;   // 總開關關閉時視同停用
        if (mode == 0) {
            // 停用：釋放所有行程狀態後完全休眠 (不輪詢、不佔 CPU)，直到設定改變或結束時被喚醒
            ReleaseTargets(ts);
            lastRefresh = 0;
            g_limitActive = false;
            EndPeriod();
            if (lastUi != 0) {
                lastUi = 0;
                if (g_hWnd) PostMessageW(g_hWnd, WM_UI_THROTTLE, 0, 0);
            }
            WaitForSingleObject(g_wake, INFINITE);
            continue;
        }
        ULONGLONG now = GetTickCount64();
        bool force = g_forceRefresh.exchange(false);   // 偵測到新的 Client 行程時立刻重新掃描
        if (force || lastRefresh == 0 || now - lastRefresh >= 3000) {
            RefreshTargets(ts);
            lastRefresh = now;
        }
        for (size_t i = 0; i < ts.size(); ++i) {
            if (!ts[i].wnd || !IsWindow(ts[i].wnd)) ts[i].wnd = FindMainWindow(ts[i].pid);   // 視窗晚一點才出現也能立刻接手
        }
        bool eco = g_eco;
        DWORD fgPid = 0;
        HWND fg = GetForegroundWindow();
        if (fg) GetWindowThreadProcessId(fg, &fgPid);

        std::vector<size_t> act;
        for (size_t i = 0; i < ts.size(); ++i) {
            Target& t = ts[i];
            bool want = false;
            // 還沒有視窗 (啟動/更新中) 的行程一律不限制，避免卡住啟動流程
            if (t.wnd && IsWindow(t.wnd)) {
                bool mini = IsIconic(t.wnd) != 0;
                if (mode == 1) want = true;
                else if (mode == 2) want = mini;
                else if (mode == 3) want = mini || (fgPid != t.pid);
            }
            if (!want) ResumeT(t);
            if (want != t.iconBlue) SetClientIconBlue(t, want);   // 此時行程未被暫停，可安全送出視窗訊息
            bool wantLow = want && eco;
            if (wantLow != t.lowered) {
                if (wantLow) {
                    LowerT(t);
                } else {
                    RestoreT(t);
                    if (g_hWnd) PostMessageW(g_hWnd, WM_UI_REAPPLY, (WPARAM)t.pid, 0);   // 解除限制後再套用一次設定值
                }
            } else if (wantLow) {
                EnforceLow(t);
            }
            if (want) act.push_back(i);
        }

        int ui = act.empty() ? 0 : 1;
        if (ui != lastUi) {
            lastUi = ui;
            if (g_hWnd) PostMessageW(g_hWnd, WM_UI_THROTTLE, (WPARAM)ui, 0);
        }
        if (act.empty()) {
            // 沒有需要限制的行程：前景 / 最小化變化由 WinEvent 即時喚醒，這裡只需低頻檢查新行程
            g_limitActive = false;
            EndPeriod();
            WaitForSingleObject(g_wake, 1000);
            continue;
        }

        g_limitActive = true;
        BeginPeriod();
        double suspendMs = 0, cycleMs = 0;
        CalcSlices(g_ratio, &suspendMs, &cycleMs);
        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        for (size_t i = 0; i < act.size(); ++i) SuspendT(ts[act[i]]);
        WaitMs(suspendMs);
        for (size_t i = 0; i < act.size(); ++i) ResumeT(ts[act[i]]);
        QueryPerformanceCounter(&t1);
        double elapsed = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / g_qpcFreq;
        double rest = cycleMs - elapsed;
        if (rest < 1.0) rest = 1.0;
        WaitMs(rest);
    }
    EndPeriod();
    ReleaseTargets(ts);
}

// 保險：解除所有 Client.exe 的暫停 (多呼叫幾次以清掉殘留的暫停計數)
static void ResumeAllClients() {
    if (!g_NtResume) return;
    std::vector<DWORD> pids = GetClientPids();
    for (size_t i = 0; i < pids.size(); ++i) {
        HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pids[i]);
        if (h) {
            for (int k = 0; k < 3; ++k) g_NtResume(h);
            CloseHandle(h);
        }
    }
}

static void ShutdownEngine() {
    if (g_run.exchange(false)) {
        WakeEngine();
        if (g_engine.joinable()) g_engine.join();
    }
    ResumeAllClients();
}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS*) {
    ResumeAllClients();
    return EXCEPTION_CONTINUE_SEARCH;
}

// 鎖定位置：使用者開始拖曳 / 移動被鎖定的視窗時，立刻取消移動；結束後若位置有變就移回原位
static void OnMoveSize(bool start, HWND h) {
    if (!g_locked) return;
    std::map<HWND, POINT>::iterator it = g_lockPos.find(h);
    if (it == g_lockPos.end()) return;
    if (start) {
        // 只在使用者按著滑鼠左鍵拖曳時才取消 (遊戲自己改視窗時不去送按鍵給遊戲)；
        // 先把目前位置當成鎖定位置，這樣遊戲自己移動過視窗之後，取消拖曳時不會被拉回舊位置
        if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) {
            UpdateLockPos(h);
            PostMessageW(h, WM_KEYDOWN, VK_ESCAPE, 0x00010001);   // 等同在移動 / 縮放中按 Esc：取消
        }
    } else {
        RECT r;
        GetWindowRect(h, &r);
        if (HasCaption(h) && (r.left != it->second.x || r.top != it->second.y))
            SetWindowPos(h, NULL, it->second.x, it->second.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

// ---------------------------------------------------------------------------
//  模式還原 (事件驅動，不是輪詢)
//  遊戲自己改了視窗大小 / 位置 / 樣式之後 (例如遊戲裡「環境設定」按取消時，會把視窗還原成它記得的大小)，
//  依目前的模式還原，不會一直重設視窗：
//    * 無邊框模式：重新鋪滿所在螢幕的工作區
//    * 鎖定視窗大小 (一般視窗)：只把縮放邊框 / 最大化按鈕的樣式改回去，不動視窗的大小與位置
//  只在遊戲行程發出「視窗位置 / 大小改變」事件後才檢查 (等 0.25 秒沒有新變化才處理)；
//  遊戲反覆改回去時 5 秒內最多處理 6 次，避免和遊戲互相拉扯。
// ---------------------------------------------------------------------------
static HWINEVENTHOOK g_hookGame = NULL;
static DWORD g_hookGamePid = 0;
static ULONGLONG g_fixWindowStart = 0;
static int g_fixCount = 0;

static void ScheduleModeCheck() {
    if (g_hWnd && (g_borderless || g_locked)) SetTimer(g_hWnd, 5, 250, NULL);   // 重複設定 = 重新計時
}

static void ModeCheck() {
    if (!g_borderless && !g_locked) return;
    ULONGLONG now = GetTickCount64();
    if (now - g_fixWindowStart > 5000) {
        g_fixWindowStart = now;
        g_fixCount = 0;
    }
    if (g_fixCount >= 6) return;
    for (std::map<HWND, WinState>::iterator it = g_wins.begin(); it != g_wins.end(); ++it) {
        HWND h = it->first;
        WinState& ws = it->second;
        if (!ws.managed || !IsWindow(h) || IsIconic(h)) continue;
        if (!HasCaption(h)) {
            // 沒有標題列：只處理「本工具套用的無邊框」；遊戲自己的全螢幕 / 無邊框全視窗模式不去干涉
            UpdateOursFlag(h, ws);
            if (g_borderless && ws.ours && !RectIsWorkArea(h)) {   // 遊戲改了我們的無邊框視窗的大小 (例如環境設定按取消)：重新鋪滿
                LimitPause lp;
                ApplyBorderless(h);
                ++g_fixCount;
            }
            continue;
        }
        if (g_borderless) {   // 遊戲回到視窗模式：先記下視窗模式的大小與位置，再依目前的無邊框模式套用
            LimitPause lp;
            SaveClient(h, ws);
            ApplyBorderless(h);
            ++g_fixCount;
        } else if (g_locked && g_lockStyle == 1 && (GetWindowLongPtrW(h, GWL_STYLE) & WS_THICKFRAME)) {
            LimitPause lp;
            ApplyLock(h, true);
            ++g_fixCount;
        }
    }
}


static void CALLBACK WinEventProc(HWINEVENTHOOK, DWORD ev, HWND hwnd, LONG idObject, LONG, DWORD, DWORD) {
    if (ev == EVENT_SYSTEM_FOREGROUND || ev == EVENT_SYSTEM_MINIMIZESTART || ev == EVENT_SYSTEM_MINIMIZEEND) {
        g_tbLastApply = 0;   // 下一次偵測時重新隱藏工作列按鈕
        UpdateMouseClip();   // 前景改變時立刻套用 / 放掉滑鼠範圍限制
    }
    if (ev == EVENT_OBJECT_LOCATIONCHANGE) {   // 只會收到遊戲行程的事件 (UpdateGameHook 以遊戲 PID 篩選)
        if (idObject == OBJID_WINDOW && hwnd && (hwnd == g_gameHwnd || g_wins.find(hwnd) != g_wins.end())) {
            UpdateMouseClip();   // 遊戲切換全螢幕 / 視窗模式或解析度時重新判斷
            ScheduleModeCheck();
        }
        return;
    }
    if (ev == EVENT_SYSTEM_MOVESIZESTART || ev == EVENT_SYSTEM_MOVESIZEEND) {
        if (idObject == OBJID_WINDOW && hwnd) OnMoveSize(ev == EVENT_SYSTEM_MOVESIZESTART, hwnd);
        return;
    }
    if (ev == EVENT_SYSTEM_MENUSTART || ev == EVENT_SYSTEM_MENUPOPUPSTART || ev == EVENT_SYSTEM_MENUEND) {
        // 系統每次開啟標題列選單時都會重設「移動」的狀態，所以一偵測到選單開啟就立刻再把它變灰
        if (ev != EVENT_SYSTEM_MENUEND && g_locked) {
            RegrayAllLocked();
            StartRegrayBurst();
        }
        return;
    }
    WakeEngine();
    UpdateOverlayVisibility();   // 前景 / 最小化改變：依「只在遊戲前景時顯示」更新疊加視窗
}

// 遊戲行程改變時，重新掛上「只監聽遊戲行程」的視窗位置 / 大小事件
static void UpdateGameHook() {
    DWORD pid = g_gamePid;
    if (pid == g_hookGamePid) return;
    if (g_hookGame) {
        UnhookWinEvent(g_hookGame);
        g_hookGame = NULL;
    }
    g_hookGamePid = pid;
    if (pid) g_hookGame = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, NULL, WinEventProc, pid, 0, WINEVENT_OUTOFCONTEXT);
}

// ---------------------------------------------------------------------------
//  通知區域圖示
// ---------------------------------------------------------------------------
static HICON CreateBlueIcon(HICON src) {
    ICONINFO ii;
    if (!src || !GetIconInfo(src, &ii)) return src;
    BITMAP bm;
    ZeroMemory(&bm, sizeof(bm));
    if (!ii.hbmColor || !GetObjectW(ii.hbmColor, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) {
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        return src;
    }
    int w = bm.bmWidth, h = bm.bmHeight;
    std::vector<DWORD> px((size_t)w * (size_t)h);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(NULL);
    int got = GetDIBits(dc, ii.hbmColor, 0, (UINT)h, px.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(NULL, dc);
    HICON result = src;
    if (got) {
        bool hasAlpha = false;
        for (size_t i = 0; i < px.size(); ++i) {
            if ((px[i] >> 24) != 0) {
                hasAlpha = true;
                break;
            }
        }
        for (size_t i = 0; i < px.size(); ++i) {
            DWORD v = px[i];
            int a = (int)((v >> 24) & 0xFF), r = (int)((v >> 16) & 0xFF), g = (int)((v >> 8) & 0xFF), b = (int)(v & 0xFF);
            if (hasAlpha && a < 10) continue;
            if (r > 200 && g > 200 && b > 200) continue;
            if (r > b + 20) {
                int in = (r + g + b) / 3;
                int nr = std::min(255, in / 2 + 20);
                int ng = std::min(255, in + 40);
                px[i] = ((DWORD)a << 24) | ((DWORD)nr << 16) | ((DWORD)ng << 8) | 255u;
            }
        }
        HBITMAP nb = CreateBitmap(w, h, 1, 32, px.data());
        if (nb) {
            ICONINFO out = ii;
            out.hbmColor = nb;
            HICON ni = CreateIconIndirect(&out);
            if (ni) result = ni;
            DeleteObject(nb);
        }
    }
    DeleteObject(ii.hbmColor);
    DeleteObject(ii.hbmMask);
    return result;
}

// ===========================================================================
//  效能監控 (疊加視窗)：取樣執行緒 / FPS (ETW) / 繪製 / 選單
// ===========================================================================
struct OvSample {
    bool game;
    bool cpuOk, ghzOk, ramOk, gpuOk, vramOk, vramMbOk, fpsOk, latOk;
    double cpu, ghz, ramPct, ramMb, gpu, vramPct, vramMb, fps, lat;
};

// 等同 PROCESS_MEMORY_COUNTERS_EX2：PrivateWorkingSetSize 就是工作管理員「記憶體」欄位的「私有工作集」
struct PmcEx2 {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
    SIZE_T PrivateUsage;
    SIZE_T PrivateWorkingSetSize;
    ULONG64 SharedCommitUsage;
};

static std::mutex g_ovMtx;
static OvSample g_ovSample;
static std::thread g_monThread;
static std::atomic<bool> g_monRun(true);
static std::map<unsigned long long, unsigned long long> g_adapterVram;   // 顯示卡 LUID -> 專用顯示記憶體 (bytes)
static std::wstring g_ovLastSig;
static bool g_ovPosDirty = true;

static ULONGLONG FtToU64(const FILETIME& f) {
    return ((ULONGLONG)f.dwHighDateTime << 32) | (ULONGLONG)f.dwLowDateTime;
}

// ---------------------------------------------------------------------------
//  顯示卡專用顯示記憶體總量 (DXGI)
// ---------------------------------------------------------------------------
static void InitAdapterVram() {
    IDXGIFactory1* f = NULL;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&f)) || !f) return;
    for (UINT i = 0;; ++i) {
        IDXGIAdapter1* a = NULL;
        if (f->EnumAdapters1(i, &a) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_ADAPTER_DESC1 d;
        if (SUCCEEDED(a->GetDesc1(&d))) {
            unsigned long long key = ((unsigned long long)(unsigned int)d.AdapterLuid.HighPart << 32) | (unsigned long long)d.AdapterLuid.LowPart;
            g_adapterVram[key] = (unsigned long long)d.DedicatedVideoMemory;
        }
        a->Release();
    }
    f->Release();
}

// ---------------------------------------------------------------------------
//  效能計數器 (PDH)：CPU 時脈 / GPU 使用率 / 專用顯示記憶體
// ---------------------------------------------------------------------------
struct PdhResult {
    bool sysOk;
    double sysUtil, sysTime;   // 診斷用：整體 CPU 的 % Processor Utility / % Processor Time
    bool ghzOk;
    double ghz;
    bool gpuOk;
    double gpu;
    bool vramOk;
    double vramBytes;
    bool luidOk;
    unsigned long long luid;
};

typedef std::vector<std::pair<std::wstring, double> > CounterArray;

static bool ReadCounterArray(PDH_HCOUNTER h, CounterArray& out) {
    DWORD size = 0, count = 0;
    PDH_STATUS st = PdhGetFormattedCounterArrayW(h, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, NULL);
    if (st == PDH_CSTATUS_NO_INSTANCE || st == PDH_NO_DATA) return true;   // 沒有任何符合的實例
    if (st != PDH_MORE_DATA) return false;
    std::vector<BYTE> buf(size);
    PDH_FMT_COUNTERVALUE_ITEM_W* items = (PDH_FMT_COUNTERVALUE_ITEM_W*)buf.data();
    st = PdhGetFormattedCounterArrayW(h, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items);
    if (st != ERROR_SUCCESS) return false;
    for (DWORD i = 0; i < count; ++i) {
        DWORD cs = items[i].FmtValue.CStatus;
        if (cs == PDH_CSTATUS_VALID_DATA || cs == PDH_CSTATUS_NEW_DATA)
            out.push_back(std::make_pair(std::wstring(items[i].szName), items[i].FmtValue.doubleValue));
    }
    return true;
}

static bool ParseLuid(const std::wstring& name, unsigned long long* key) {
    size_t p = name.find(L"luid_0x");
    if (p == std::wstring::npos) return false;
    wchar_t* end = NULL;
    unsigned long hi = wcstoul(name.c_str() + p + 7, &end, 16);
    if (!end || wcsncmp(end, L"_0x", 3) != 0) return false;
    unsigned long lo = wcstoul(end + 3, NULL, 16);
    *key = ((unsigned long long)hi << 32) | (unsigned long long)lo;
    return true;
}

// 每次取樣建立一個新的查詢 (GPU 的計數器實例會隨行程變動)，連續收集兩次才能算出速率
static void PdhSampleAll(DWORD pid, unsigned long long aff, bool wantGhz, bool wantGpu, bool wantVram, bool wantSys, PdhResult& r) {
    ZeroMemory(&r, sizeof(r));
    PDH_HQUERY q = NULL;
    if (PdhOpenQueryW(NULL, 0, &q) != ERROR_SUCCESS) return;
    PDH_HCOUNTER hPerf = NULL, hFreq = NULL, hGpu = NULL, hMem = NULL, hSysU = NULL, hSysT = NULL;
    wchar_t path[256];
    if (wantSys) {   // 整體 CPU 的 Utility / Time (「估算」算法與診斷用)
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Utility", 0, &hSysU) != ERROR_SUCCESS) hSysU = NULL;
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(_Total)\\% Processor Time", 0, &hSysT) != ERROR_SUCCESS) hSysT = NULL;
    }
    if (wantGhz) {
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(*)\\% Processor Performance", 0, &hPerf) != ERROR_SUCCESS) hPerf = NULL;
        if (PdhAddEnglishCounterW(q, L"\\Processor Information(*)\\Processor Frequency", 0, &hFreq) != ERROR_SUCCESS) hFreq = NULL;
    }
    if (wantGpu) {
        wsprintfW(path, L"\\GPU Engine(pid_%lu_*)\\Utilization Percentage", (unsigned long)pid);
        if (PdhAddEnglishCounterW(q, path, 0, &hGpu) != ERROR_SUCCESS) hGpu = NULL;
    }
    if (wantVram) {
        wsprintfW(path, L"\\GPU Process Memory(pid_%lu_*)\\Dedicated Usage", (unsigned long)pid);
        if (PdhAddEnglishCounterW(q, path, 0, &hMem) != ERROR_SUCCESS) hMem = NULL;
    }
    PdhCollectQueryData(q);
    if (hPerf || hGpu || hSysU) {
        Sleep(200);
        PdhCollectQueryData(q);
    }
    if (hSysU || hSysT) {
        PDH_FMT_COUNTERVALUE fv2;
        DWORD ty2 = 0;
        bool suOk = false, stOk = false;
        if (hSysU && PdhGetFormattedCounterValue(hSysU, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &ty2, &fv2) == ERROR_SUCCESS) {
            r.sysUtil = fv2.doubleValue;
            suOk = true;
        }
        if (hSysT && PdhGetFormattedCounterValue(hSysT, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &ty2, &fv2) == ERROR_SUCCESS) {
            r.sysTime = fv2.doubleValue;
            stOk = true;
        }
        r.sysOk = suOk && stOk;
    }
    if (hPerf && hFreq) {
        CounterArray perf, freq;
        if (ReadCounterArray(hPerf, perf) && ReadCounterArray(hFreq, freq)) {
            std::map<std::wstring, double> fm(freq.begin(), freq.end());
            double sum = 0;
            int n = 0;
            for (size_t i = 0; i < perf.size(); ++i) {
                const std::wstring& nm = perf[i].first;
                size_t comma = nm.find(L',');
                if (comma == std::wstring::npos || nm.find(L'_') != std::wstring::npos) continue;   // 略過 _Total
                int idx = _wtoi(nm.c_str() + comma + 1);
                if (idx < 0 || idx >= 64 || !((aff >> idx) & 1)) continue;   // 只算遊戲可使用的核心
                std::map<std::wstring, double>::iterator it = fm.find(nm);
                if (it == fm.end()) continue;
                sum += it->second * perf[i].second / 100.0;   // 額定頻率 (MHz) x 效能百分比
                ++n;
            }
            if (n) {
                r.ghz = sum / n / 1000.0;
                r.ghzOk = true;
            }
        }
    }
    if (hGpu) {
        CounterArray a;
        if (ReadCounterArray(hGpu, a)) {
            double mx = 0;   // 同工作管理員：取各引擎中最高的
            for (size_t i = 0; i < a.size(); ++i) mx = std::max(mx, a[i].second);
            r.gpu = mx;
            r.gpuOk = true;
        }
    }
    if (hMem) {
        CounterArray a;
        if (ReadCounterArray(hMem, a)) {
            double best = 0;
            for (size_t i = 0; i < a.size(); ++i) {
                if (a[i].second >= best) {
                    best = a[i].second;
                    r.luidOk = ParseLuid(a[i].first, &r.luid);
                }
            }
            r.vramBytes = best;
            r.vramOk = true;
        }
    }
    PdhCloseQuery(q);
}

// ---------------------------------------------------------------------------
//  FPS：ETW (事件追蹤) 監聽 Present 事件，與 PresentMon 相同的來源
//  目前支援：Direct3D 9 (Microsoft-Windows-D3D9) 與 DXGI (Direct3D 10 / 11 / 12)
//  預留：DXVK (Vulkan) 需要再加入 DxgKrnl 的呈現事件，等實際換成 DXVK 時在你的機器上驗證後補上
// ---------------------------------------------------------------------------
static const GUID kGuidD3D9 = { 0x783ACA0A, 0x790E, 0x4D7F, { 0x84, 0x51, 0xAA, 0x85, 0x05, 0x11, 0xC6, 0xB9 } };
static const GUID kGuidDXGI = { 0xCA11C036, 0x0102, 0x4A2D, { 0xA6, 0xAD, 0xF0, 0x3C, 0xFE, 0xD5, 0xD3, 0xC9 } };
static const wchar_t kEtwName[] = L"ClientManagerFpsSession";
static TRACEHANDLE g_etwSession = 0;
static std::thread g_etwThread;
static std::atomic<unsigned long long> g_fpsD3d9(0);
static std::atomic<unsigned long long> g_fpsDxgi(0);
static std::mutex g_etwDbgMtx;
static std::map<unsigned long long, unsigned long long> g_etwSeen;   // 診斷用：(提供者 << 32 | 事件編號) -> 次數

static void WINAPI EtwCallback(PEVENT_RECORD r) {
    if (r->EventHeader.ProcessId != g_fpsPid) return;
    USHORT id = r->EventHeader.EventDescriptor.Id;
    int prov = 0;
    if (IsEqualGUID(r->EventHeader.ProviderId, kGuidD3D9)) {
        prov = 1;
        if (id == 1) g_fpsD3d9++;    // D3D9 Present 開始
    } else if (IsEqualGUID(r->EventHeader.ProviderId, kGuidDXGI)) {
        prov = 2;
        if (id == 42) g_fpsDxgi++;   // DXGI Present 開始
    }
    if (g_ovDebug && prov) {
        std::lock_guard<std::mutex> lk(g_etwDbgMtx);
        g_etwSeen[((unsigned long long)prov << 32) | (unsigned long long)id]++;
    }
}

static void FillTraceProps(std::vector<BYTE>& buf) {
    ZeroMemory(buf.data(), buf.size());
    EVENT_TRACE_PROPERTIES* p = (EVENT_TRACE_PROPERTIES*)buf.data();
    p->Wnode.BufferSize = (ULONG)buf.size();
    p->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    p->Wnode.ClientContext = 1;   // 使用 QPC 時間戳
    p->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    p->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
}

static bool StartFps() {
    if (g_etwThread.joinable()) return true;
    std::vector<BYTE> buf(sizeof(EVENT_TRACE_PROPERTIES) + sizeof(kEtwName));
    FillTraceProps(buf);
    ULONG st = StartTraceW(&g_etwSession, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data());
    if (st == ERROR_ALREADY_EXISTS) {   // 上次異常結束留下的 session：先停掉再重建
        FillTraceProps(buf);
        ControlTraceW(0, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data(), EVENT_TRACE_CONTROL_STOP);
        FillTraceProps(buf);
        st = StartTraceW(&g_etwSession, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data());
    }
    if (st != ERROR_SUCCESS) {
        g_etwSession = 0;
        return false;
    }
    EnableTraceEx2(g_etwSession, &kGuidD3D9, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, 0xFFFFFFFFFFFFFFFFULL, 0, 0, NULL);
    EnableTraceEx2(g_etwSession, &kGuidDXGI, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, 0xFFFFFFFFFFFFFFFFULL, 0, 0, NULL);
    g_etwThread = std::thread([]() {
        EVENT_TRACE_LOGFILEW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.LoggerName = (LPWSTR)kEtwName;
        lf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD | PROCESS_TRACE_MODE_RAW_TIMESTAMP;
        lf.EventRecordCallback = EtwCallback;
        TRACEHANDLE h = OpenTraceW(&lf);
        if (h == INVALID_PROCESSTRACE_HANDLE) return;
        ProcessTrace(&h, 1, NULL, NULL);
        CloseTrace(h);
    });
    return true;
}

static void StopFps() {
    if (g_etwSession) {
        std::vector<BYTE> buf(sizeof(EVENT_TRACE_PROPERTIES) + sizeof(kEtwName));
        FillTraceProps(buf);
        ControlTraceW(g_etwSession, kEtwName, (EVENT_TRACE_PROPERTIES*)buf.data(), EVENT_TRACE_CONTROL_STOP);
        g_etwSession = 0;
    }
    if (g_etwThread.joinable()) g_etwThread.join();
}

static void UpdateFpsSession() {
    if (g_ovEnabled && g_ovFps) StartFps();
    else StopFps();
}

// 診斷：在監控設定視窗勾選「診斷記錄」時統計收到的事件，顯示在視窗的記錄區塊 (不寫入檔案)，用來確認 FPS 的事件編號
static std::mutex g_dbgMtx;
static std::string g_cpuDbg;   // CPU / PDH 診斷 (監控執行緒寫入，設定視窗讀取)
static std::string g_latDbg;   // 網路延遲診斷
static std::vector<std::string> g_mkDbgLines;   // 滑鼠鍵診斷：最近的按鍵事件 (只在 UI 執行緒讀寫，最多 60 行，不寫入檔案)

// 目前的診斷記錄 (不寫入檔案，只顯示在監控設定視窗，可按「複製」)
static std::wstring BuildDebugText() {
    std::string out;
    {
        std::lock_guard<std::mutex> lk(g_dbgMtx);
        out += g_cpuDbg;
        out += g_latDbg;
    }
    if (!g_mkDbgLines.empty()) {   // 滑鼠鍵診斷 (設定：滑鼠鍵 (輸入方式) > 記錄按鍵事件)
        out += "mouse keys: recent key events\r\n";
        for (size_t i = 0; i < g_mkDbgLines.size(); ++i) out += "  " + g_mkDbgLines[i] + "\r\n";
    }
    if (!g_clipDbg.empty()) {   // 滑鼠範圍限制：遊戲最後一次為前景時的判斷細節 (這個函式只在 UI 執行緒呼叫)
        char b[96];
        snprintf(b, sizeof(b), "  (state when the game was last in the foreground, %llu s ago)\r\n", (unsigned long long)((GetTickCount64() - g_clipDbgTick) / 1000));
        out += g_clipDbg + b;
    }
    {
        std::lock_guard<std::mutex> lk(g_etwDbgMtx);
        if (!g_etwSeen.empty()) out += "fps: ETW events seen\r\n";
        for (std::map<unsigned long long, unsigned long long>::iterator it = g_etwSeen.begin(); it != g_etwSeen.end(); ++it) {
            char b[128];
            snprintf(b, sizeof(b), "  provider=%s eventId=%u count=%llu\r\n", (it->first >> 32) == 1 ? "D3D9" : "DXGI",
                     (unsigned)(it->first & 0xFFFFFFFF), it->second);
            out += b;
        }
    }
    if (out.empty()) return L"(no data yet - enable the monitor and run the game)\r\n";
    std::wstring w;
    for (size_t i = 0; i < out.size(); ++i) w += (wchar_t)(unsigned char)out[i];
    return w;
}

// ---------------------------------------------------------------------------
//  取樣執行緒：只取樣「有勾選」的項目；沒有啟用監控或遊戲沒開時完全休眠
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
//  CPU 週期數 (週期法)：使用率 = 行程的 CPU 週期增量 / (經過時間 x 邏輯核心數 x CPU 額定頻率)
// ---------------------------------------------------------------------------
typedef BOOL (WINAPI* pfnQueryProcessCycleTime)(HANDLE, PULONG64);

static DWORD ReadNominalMhz() {
    DWORD v = 0, sz = sizeof(v);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, NULL, &v, &sz) == ERROR_SUCCESS) return v;
    return 0;
}

// ---------------------------------------------------------------------------
//  網路延遲：同資源監視器「TCP 連線」的延遲 (TCP 延伸統計的平滑往返時間)
//  只看遊戲行程的連線，排除連接埠 80 / 443 與聊天伺服器 (chatip / chatport)；
//  已登入分流後取連接埠 >= 11000 的連線，登入畫面 (尚未分流) 則使用啟動參數的 logip / logport
// ---------------------------------------------------------------------------
static std::set<unsigned long long> g_estatsOn;   // 監控執行緒專用：已開啟延伸統計的連線

static std::wstring ArgValue(const std::wstring& args, const std::wstring& key) {
    size_t pos = 0;
    while ((pos = args.find(key, pos)) != std::wstring::npos) {
        if (pos == 0 || args[pos - 1] == L' ') {
            size_t b = pos + key.size();
            size_t e = args.find(L' ', b);
            return args.substr(b, e == std::wstring::npos ? std::wstring::npos : e - b);
        }
        pos += key.size();
    }
    return L"";
}

static DWORD ParseIpv4(const std::wstring& s) {
    unsigned part[4] = { 0, 0, 0, 0 };
    int idx = 0;
    bool any = false;
    for (size_t i = 0; i < s.size(); ++i) {
        wchar_t c = s[i];
        if (c >= L'0' && c <= L'9') {
            part[idx] = part[idx] * 10 + (unsigned)(c - L'0');
            any = true;
            if (part[idx] > 255) return 0;
        } else if (c == L'.' && any && idx < 3) {
            ++idx;
            any = false;
        } else {
            return 0;
        }
    }
    if (idx != 3 || !any) return 0;
    return part[0] | (part[1] << 8) | (part[2] << 16) | (part[3] << 24);   // 與 TCP 表一致 (網路位元組順序)
}

struct TcpCand {
    MIB_TCPROW row;
    int rport;
    int tag;   // 0 = 其他、1 = 網頁 (80 / 443)、2 = 聊天、3 = 登入、4 = 遊戲 (連接埠 >= 11000)
};

static bool ReadTcpRtt(MIB_TCPROW row, TCP_ESTATS_PATH_ROD_v0* rod) {
    unsigned long long key = ((unsigned long long)row.dwRemoteAddr << 32) | ((unsigned long long)(row.dwRemotePort & 0xFFFF) << 16) | (unsigned long long)(row.dwLocalPort & 0xFFFF);
    if (g_estatsOn.find(key) == g_estatsOn.end()) {
        TCP_ESTATS_PATH_RW_v0 rw;
        rw.EnableCollection = TRUE;
        if (SetPerTcpConnectionEStats(&row, TcpConnectionEstatsPath, (PUCHAR)&rw, 0, sizeof(rw), 0) != NO_ERROR) return false;
        g_estatsOn.insert(key);
    }
    ZeroMemory(rod, sizeof(*rod));
    return GetPerTcpConnectionEStats(&row, TcpConnectionEstatsPath, NULL, 0, 0, NULL, 0, 0, (PUCHAR)rod, 0, sizeof(*rod)) == NO_ERROR;
}

static bool SampleLatency(DWORD pid, const std::wstring& args, DWORD* outMs, std::string* dbg) {
    ULONG size = 0;
    GetExtendedTcpTable(NULL, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0);
    if (size == 0) return false;
    std::vector<BYTE> buf(size + 1024);
    ULONG sz2 = (ULONG)buf.size();
    PMIB_TCPTABLE_OWNER_PID tbl = (PMIB_TCPTABLE_OWNER_PID)buf.data();
    if (GetExtendedTcpTable(tbl, &sz2, FALSE, AF_INET, TCP_TABLE_OWNER_PID_ALL, 0) != NO_ERROR) return false;
    DWORD chatIp = ParseIpv4(ArgValue(args, L"chatip:"));
    int chatPort = _wtoi(ArgValue(args, L"chatport:").c_str());
    DWORD logIp = ParseIpv4(ArgValue(args, L"logip:"));
    int logPort = _wtoi(ArgValue(args, L"logport:").c_str());
    std::vector<TcpCand> cands;
    for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
        const MIB_TCPROW_OWNER_PID& r = tbl->table[i];
        if (r.dwOwningPid != pid || r.dwState != MIB_TCP_STATE_ESTAB) continue;
        TcpCand c;
        ZeroMemory(&c, sizeof(c));
        c.row.dwState = r.dwState;
        c.row.dwLocalAddr = r.dwLocalAddr;
        c.row.dwLocalPort = r.dwLocalPort;
        c.row.dwRemoteAddr = r.dwRemoteAddr;
        c.row.dwRemotePort = r.dwRemotePort;
        c.rport = (int)(((r.dwRemotePort & 0xFF) << 8) | ((r.dwRemotePort >> 8) & 0xFF));
        if (c.rport == 80 || c.rport == 443) c.tag = 1;
        else if (chatPort && c.rport == chatPort && r.dwRemoteAddr == chatIp) c.tag = 2;
        else if (logPort && c.rport == logPort && r.dwRemoteAddr == logIp) c.tag = 3;
        else if (c.rport >= 11000) c.tag = 4;
        else c.tag = 0;
        cands.push_back(c);
    }
    int pick = -1;   // 已分流：第一條連接埠 >= 11000 的連線；登入畫面：登入伺服器的連線
    for (size_t i = 0; i < cands.size() && pick < 0; ++i) if (cands[i].tag == 4) pick = (int)i;
    for (size_t i = 0; i < cands.size() && pick < 0; ++i) if (cands[i].tag == 3) pick = (int)i;
    bool ok = false;
    if (pick >= 0) {
        TCP_ESTATS_PATH_ROD_v0 rod;
        if (ReadTcpRtt(cands[pick].row, &rod) && rod.CountRtt != 0) {   // CountRtt = 0：還沒有量到往返時間
            // 取樣方式 (OvLatencyMethod)：0 = 最近一次樣本值 (預設)，1 = 平滑往返時間；另一個值為 0 時互相替代
            DWORD v = (g_ovLatMethod == 1) ? rod.SmoothedRtt : rod.SampleRtt;
            if (v == 0) v = (g_ovLatMethod == 1) ? rod.SampleRtt : rod.SmoothedRtt;
            *outMs = v;
            ok = true;
        }
    }
    if (dbg) {   // 診斷：列出遊戲行程的所有連線與各自的往返時間
        static const char* const kTag[5] = { "other", "web", "chat", "login", "game" };
        std::string out = std::string("latency: ESTABLISHED connections of the game process (shown value of the picked one = ") +
                          (g_ovLatMethod == 1 ? "smoothed RTT" : "latest sample") + ")\r\n";
        char b[256];
        snprintf(b, sizeof(b), "  args: chat=%lu.%lu.%lu.%lu:%d login=%lu.%lu.%lu.%lu:%d\r\n",
                 (unsigned long)(chatIp & 255), (unsigned long)((chatIp >> 8) & 255), (unsigned long)((chatIp >> 16) & 255), (unsigned long)((chatIp >> 24) & 255), chatPort,
                 (unsigned long)(logIp & 255), (unsigned long)((logIp >> 8) & 255), (unsigned long)((logIp >> 16) & 255), (unsigned long)((logIp >> 24) & 255), logPort);
        out += b;
        for (size_t i = 0; i < cands.size(); ++i) {
            const TcpCand& c = cands[i];
            DWORD a = c.row.dwRemoteAddr;
            TCP_ESTATS_PATH_ROD_v0 rod;
            bool have = ReadTcpRtt(c.row, &rod);
            if (have) {
                snprintf(b, sizeof(b), "  %s%lu.%lu.%lu.%lu:%d [%s] smoothed=%lu sample=%lu min=%lu max=%lu count=%lu\r\n", (int)i == pick ? "-> " : "   ",
                         (unsigned long)(a & 255), (unsigned long)((a >> 8) & 255), (unsigned long)((a >> 16) & 255), (unsigned long)((a >> 24) & 255),
                         c.rport, kTag[c.tag], (unsigned long)rod.SmoothedRtt, (unsigned long)rod.SampleRtt, (unsigned long)rod.MinRtt, (unsigned long)rod.MaxRtt, (unsigned long)rod.CountRtt);
            } else {
                snprintf(b, sizeof(b), "  %s%lu.%lu.%lu.%lu:%d [%s] (no RTT statistics)\r\n", (int)i == pick ? "-> " : "   ",
                         (unsigned long)(a & 255), (unsigned long)((a >> 8) & 255), (unsigned long)((a >> 16) & 255), (unsigned long)((a >> 24) & 255), c.rport, kTag[c.tag]);
            }
            out += b;
        }
        if (cands.empty()) out += "  (no connections)\r\n";
        *dbg = out;
    }
    return ok;
}

static void PostOverlaySample(const OvSample& s) {
    {
        std::lock_guard<std::mutex> lk(g_ovMtx);
        g_ovSample = s;
    }
    if (g_hWnd) PostMessageW(g_hWnd, WM_UI_OVERLAY, 0, 0);
}

static void MonitorThread() {
    DWORD curPid = 0;
    HANDLE hProc = NULL;
    ULONGLONG lastProc = 0, lastWall = 0;
    bool cpuPrimed = false;
    ULONG64 lastCyc = 0;
    ULONGLONG lastWallC = 0;
    bool cycPrimed = false;
    pfnQueryProcessCycleTime fnCycle = (pfnQueryProcessCycleTime)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "QueryProcessCycleTime");
    DWORD nominalMhz = ReadNominalMhz();
    unsigned long long lastD3d9 = 0, lastDxgi = 0;
    ULONGLONG lastFpsTick = 0;
    bool fpsSeen = false;
    bool lastFpsOk = false;
    double lastFps = 0;
    bool adaptersInit = false;
    bool lastWasNone = false;
    OvSample none;
    ZeroMemory(&none, sizeof(none));
    while (g_monRun) {
        DWORD pid = g_gamePid;
        if ((!g_ovEnabled && !g_ovDebug) || pid == 0) {
            if (hProc) {
                CloseHandle(hProc);
                hProc = NULL;
            }
            curPid = 0;
            if (!lastWasNone) {
                PostOverlaySample(none);
                lastWasNone = true;
            }
            WaitForSingleObject(g_monWake, INFINITE);
            continue;
        }
        lastWasNone = false;
        if (pid != curPid) {
            if (hProc) CloseHandle(hProc);
            hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
            if (!hProc) hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            curPid = pid;
            cpuPrimed = false;
            cycPrimed = false;
            g_estatsOn.clear();
            lastD3d9 = lastDxgi = 0;
            g_fpsD3d9 = 0;
            g_fpsDxgi = 0;
            fpsSeen = false;
            lastFpsOk = false;
            lastFpsTick = GetTickCount64();
        }
        ULONGLONG t0 = GetTickCount64();
        OvSample s;
        ZeroMemory(&s, sizeof(s));
        s.game = true;

        // CPU 使用率 (以全部邏輯核心為 100%)。算法 (ini 的 OvCpuMethod)：
        //   0 = 週期法 (預設)：行程 CPU 週期數增量 / (經過時間 x 邏輯核心數 x CPU 額定頻率)
        //   1 = 時間法：行程 CPU 時間增量 / (經過時間 x 邏輯核心數)
        //   2 = 估算：時間法 x (整體 % Processor Utility / 整體 % Processor Time)
        // 每種算法都量測，某種算法取不到資料時才有資料可以退回
        DWORD ncpuAll = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        if (ncpuAll == 0) ncpuAll = 1;
        bool cycOk = false, timeOk = false, pdhSysOk = false;
        double cycPct = 0, timePct = 0, pdhSysU = 0, pdhSysT = 0;
        if (hProc && (g_ovCpu || g_ovDebug)) {
            FILETIME nowFt;
            GetSystemTimeAsFileTime(&nowFt);
            ULONGLONG wall = FtToU64(nowFt);
            ULONG64 cyc = 0;
            if (fnCycle && nominalMhz > 0 && fnCycle(hProc, &cyc)) {
                if (cycPrimed && wall > lastWallC) {
                    double dt = (double)(wall - lastWallC) / 1.0e7;
                    double capacity = dt * (double)ncpuAll * (double)nominalMhz * 1.0e6;
                    cycPct = (double)(cyc - lastCyc) * 100.0 / capacity;
                    cycOk = true;
                }
                lastCyc = cyc;
                lastWallC = wall;
                cycPrimed = true;
            }
            FILETIME c, e, k, u;
            if (GetProcessTimes(hProc, &c, &e, &k, &u)) {
                ULONGLONG proc = FtToU64(k) + FtToU64(u);
                if (cpuPrimed && wall > lastWall) {
                    timePct = (double)(proc - lastProc) * 100.0 / ((double)(wall - lastWall) * (double)ncpuAll);
                    timeOk = true;
                }
                lastProc = proc;
                lastWall = wall;
                cpuPrimed = true;
            }
        }

        // RAM：私有工作集，與工作管理員相同；比例以全部實體記憶體為基準
        if (hProc && g_ovRam) {
            PmcEx2 pm;
            ZeroMemory(&pm, sizeof(pm));
            pm.cb = sizeof(pm);
            MEMORYSTATUSEX ms;
            ZeroMemory(&ms, sizeof(ms));
            ms.dwLength = sizeof(ms);
            if (GetProcessMemoryInfo(hProc, (PROCESS_MEMORY_COUNTERS*)&pm, sizeof(pm)) && pm.PrivateWorkingSetSize > 0 &&
                GlobalMemoryStatusEx(&ms) && ms.ullTotalPhys > 0) {
                s.ramMb = (double)pm.PrivateWorkingSetSize / 1048576.0;
                s.ramPct = (double)pm.PrivateWorkingSetSize * 100.0 / (double)ms.ullTotalPhys;
                s.ramOk = true;
            }
        }

        // CPU 時脈 / GPU 使用率 / 專用顯示記憶體：效能計數器
        bool wantGhz = g_ovCpu && g_ovCpuGhz;
        bool wantGpu = g_ovGpu;
        bool wantVram = g_ovVram;
        bool wantSysPdh = (g_ovCpu && g_ovCpuMethod == 2) || g_ovDebug;   // 估算算法與診斷用
        if (wantGhz || wantGpu || wantVram || wantSysPdh) {
            if (wantVram && !adaptersInit) {
                InitAdapterVram();
                adaptersInit = true;
            }
            unsigned long long aff = (unsigned long long)g_maskAll;
            DWORD_PTR pm = 0, sm = 0;
            if (hProc && GetProcessAffinityMask(hProc, &pm, &sm) && pm) aff = (unsigned long long)pm;
            PdhResult r;
            PdhSampleAll(pid, aff, wantGhz, wantGpu, wantVram, wantSysPdh, r);
            pdhSysOk = r.sysOk;
            pdhSysU = r.sysUtil;
            pdhSysT = r.sysTime;
            s.ghzOk = r.ghzOk;
            s.ghz = r.ghz;
            s.gpuOk = r.gpuOk;
            s.gpu = r.gpu;
            if (r.vramOk) {
                s.vramMb = r.vramBytes / 1048576.0;
                s.vramMbOk = true;
                if (r.luidOk) {
                    std::map<unsigned long long, unsigned long long>::iterator it = g_adapterVram.find(r.luid);
                    if (it != g_adapterVram.end() && it->second >= (256ULL << 20)) {   // 內顯沒有專用顯示記憶體：比例顯示 --
                        s.vramPct = r.vramBytes * 100.0 / (double)it->second;
                        s.vramOk = true;
                    }
                }
            }
        }

        if (g_ovDebug) {
            char b[512];
            snprintf(b, sizeof(b), "cpu: method=%d  cycles=%s %.2f%%  time=%s %.2f%%  nominalMHz=%lu logicalCPUs=%lu\r\n",
                     (int)g_ovCpuMethod, cycOk ? "ok" : "n/a", cycPct, timeOk ? "ok" : "n/a", timePct,
                     (unsigned long)nominalMhz, (unsigned long)ncpuAll);
            std::string line = b;
            snprintf(b, sizeof(b), "cpu: system(_Total) utility=%s%.2f%% time=%s%.2f%%\r\n", pdhSysOk ? "" : "n/a ", pdhSysU, pdhSysOk ? "" : "n/a ", pdhSysT);
            line += b;
            if (pdhSysOk && pdhSysT > 0.0 && timeOk) {
                snprintf(b, sizeof(b), "cpu: estimate = process time%% x system utility / system time = %.2f%%\r\n", timePct * pdhSysU / pdhSysT);
                line += b;
            }
            std::lock_guard<std::mutex> lk(g_dbgMtx);
            g_cpuDbg = line;
        }

        // 依選定的算法採用 CPU 使用率 (取不到時依序退回：週期法 -> 時間法)
        if (g_ovCpu) {
            int method = g_ovCpuMethod;
            bool done = false;
            double v = 0;
            if (method == 2 && pdhSysOk && timeOk) {   // 估算：行程時間 x (系統 Utility / 系統 Time)
                double ratio = (pdhSysT > 0.5) ? pdhSysU / pdhSysT : 1.0;
                v = timePct * std::max(0.2, std::min(5.0, ratio));
                done = true;
            }
            if (!done && method != 1 && cycOk) { v = cycPct; done = true; }
            if (!done && timeOk) { v = timePct; done = true; }
            if (done) {
                s.cpu = std::max(0.0, std::min(100.0, v));
                s.cpuOk = true;
            }
        }

        // FPS：兩次取樣之間收到的 Present 事件數 / 經過時間
        if (g_ovFps) {
            ULONGLONG now = GetTickCount64();
            unsigned long long d9 = g_fpsD3d9, dx = g_fpsDxgi;
            double dt = (double)(now - lastFpsTick) / 1000.0;
            if (dt >= 0.2) {
                unsigned long long n9 = d9 - lastD3d9, nx = dx - lastDxgi;
                unsigned long long n = n9 ? n9 : nx;
                if (n) fpsSeen = true;
                if (fpsSeen) {
                    lastFps = (double)n / dt;
                    lastFpsOk = true;
                }
                lastD3d9 = d9;
                lastDxgi = dx;
                lastFpsTick = now;
            }
            s.fps = lastFps;
            s.fpsOk = lastFpsOk;
        }

        // 網路延遲：只在顯示該項目時才查詢連線表
        if (g_ovLatency || g_ovDebug) {
            DWORD ms = 0;
            std::string latDbg;
            if (SampleLatency(pid, GetCachedArgs(), &ms, g_ovDebug ? &latDbg : NULL)) {
                s.lat = (double)ms;
                s.latOk = true;
            }
            if (g_ovDebug) {
                std::lock_guard<std::mutex> lk(g_dbgMtx);
                g_latDbg = latDbg.empty() ? std::string("latency: (no data)\r\n") : latDbg;
            }
        }

        PostOverlaySample(s);

        ULONGLONG el = GetTickCount64() - t0;
        ULONGLONG iv = (ULONGLONG)(int)g_ovIntervalMs;
        DWORD wait = (el >= iv) ? 50 : (DWORD)(iv - el);
        WaitForSingleObject(g_monWake, wait);
    }
    if (hProc) CloseHandle(hProc);
}

// ---------------------------------------------------------------------------
//  顯示文字
// ---------------------------------------------------------------------------
static std::wstring Thousands(unsigned long v) {
    wchar_t b[32];
    wsprintfW(b, L"%lu", v);
    std::wstring s = b, r;
    int n = (int)s.size();
    for (int i = 0; i < n; ++i) {
        r += s[i];
        int rem = n - 1 - i;
        if (rem > 0 && rem % 3 == 0) r += L',';
    }
    return r;
}

static std::wstring FmtPct(double v) {
    int tenths = (int)(v * 10.0 + 0.5);   // 以 0.1% 為單位四捨五入
    wchar_t b[32];
    if (tenths % 10 == 0) wsprintfW(b, L"%d%%", tenths / 10);              // 整數：不顯示小數
    else wsprintfW(b, L"%d.%d%%", tenths / 10, tenths % 10);               // 非整數：顯示到小數第一位
    return b;
}

static std::wstring FmtGhz(double g) {
    int h = (int)(g * 100.0 + 0.5);
    wchar_t b[32];
    wsprintfW(b, L"%d.%02d GHz", h / 100, h % 100);
    return b;
}

static std::wstring FmtMb(double mb) {
    return Thousands((unsigned long)(mb + 0.5)) + L" MB";
}

// 「限制中」的標示：文字裡放這個佔位字元，RenderOverlay 會在這個位置畫出 ⚠ 符號 (大小與文字相同，與文字上下對齊)
static const wchar_t kOvWarnMark = (wchar_t)0xE000;
static bool ImgEnsureGdip();

// 在文字遮罩 (白字黑底) 上畫出 ⚠：圓角三角形 + 挖空的驚嘆號，用 GDI+ 抗鋸齒
static void DrawWarnMask(HDC dc, int x, int y, int w, int h, int type) {
	  if (type == 0) { // 實心樣式
        if (!ImgEnsureGdip()) return;
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float pw = std::max(1.2f, h * 0.12f);   // 加粗的線寬，讓三角形的角變圓
        Gdiplus::PointF tri[3] = { Gdiplus::PointF(x + w * 0.5f, y + pw * 0.5f), Gdiplus::PointF(x + w - pw * 0.5f, y + h - pw * 0.5f), Gdiplus::PointF(x + pw * 0.5f, y + h - pw * 0.5f) };
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), pw);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        g.FillPolygon(&white, tri, 3);
        g.DrawPolygon(&pen, tri, 3);
        Gdiplus::SolidBrush black(Gdiplus::Color(255, 0, 0, 0));
        float cx = x + w * 0.5f;
        g.FillRectangle(&black, cx - h * 0.065f, y + h * 0.38f, h * 0.13f, h * 0.28f);
        g.FillEllipse(&black, cx - h * 0.075f, y + h * 0.72f, h * 0.15f, h * 0.15f);
        g.Flush(Gdiplus::FlushIntentionSync);
    } else { // 空心樣式
        if (!ImgEnsureGdip()) return;
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float pw = std::max(1.2f, h * 0.12f);   // 外框線寬 (原本 0.12，空心後稍微細一點比較清爽)
        Gdiplus::PointF tri[3] = { Gdiplus::PointF(x + w * 0.5f, y + pw * 0.5f), Gdiplus::PointF(x + w - pw * 0.5f, y + h - pw * 0.5f), Gdiplus::PointF(x + pw * 0.5f, y + h - pw * 0.5f) };
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), pw);
        pen.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&pen, tri, 3);   // 只畫外框，不再 FillPolygon
        float cx = x + w * 0.5f;
        g.FillRectangle(&white, cx - h * 0.055f, y + h * 0.40f, h * 0.11f, h * 0.24f);   // 驚嘆號的桿 (白色)
        g.FillEllipse(&white, cx - h * 0.065f, y + h * 0.69f, h * 0.13f, h * 0.13f);     // 驚嘆號的點 (白色)
        g.Flush(Gdiplus::FlushIntentionSync);
    }
}

static bool HasAnyOverlayItem() {
    return (g_ovCpu && (g_ovCpuPct || g_ovCpuGhz)) || (g_ovRam && (g_ovRamPct || g_ovRamMb)) || g_ovGpu ||
           (g_ovVram && (g_ovVramPct || g_ovVramMb)) || g_ovFps || g_ovLatency;
}

// 順序：CPU (限制中時在後面加註)、RAM、GPU、VRAM、FPS；標籤固定為英文
static void BuildOverlayLines(const OvSample& s, std::vector<std::wstring>& lines) {
    const std::wstring none = L"--";
    std::wstring txt[OVI_COUNT];
    if (g_ovCpu && (g_ovCpuPct || g_ovCpuGhz)) {
        std::wstring v;
        if (g_ovCpuPct) v += s.cpuOk ? FmtPct(s.cpu) : none;
        if (g_ovCpuPct && g_ovCpuGhz) v += L" / ";
        if (g_ovCpuGhz) v += s.ghzOk ? FmtGhz(s.ghz) : none;
        std::wstring it = L"CPU: " + v;
        if (g_throttleOn || g_monPreview) {   // 限制中 (設定視窗預覽時一律顯示，方便挑選樣式)
            if (g_ovLimitStyle == 0) it += L" " + std::wstring(T(S_OV_LIMITING));   // 以文字顯示：(限制中)
            else it += L" " + std::wstring(1, kOvWarnMark);                         // 以繪製的 ⚠ 符號顯示 (實心 / 空心)
        }
        txt[OVI_CPU] = it;
    }
    if (g_ovRam && (g_ovRamPct || g_ovRamMb)) {
        std::wstring v;
        if (g_ovRamPct) v += s.ramOk ? FmtPct(s.ramPct) : none;
        if (g_ovRamPct && g_ovRamMb) v += L" / ";
        if (g_ovRamMb) v += s.ramOk ? FmtMb(s.ramMb) : none;
        txt[OVI_RAM] = L"RAM: " + v;
    }
    if (g_ovGpu) txt[OVI_GPU] = L"GPU: " + (s.gpuOk ? FmtPct(s.gpu) : none);
    if (g_ovVram && (g_ovVramPct || g_ovVramMb)) {
        std::wstring v;
        if (g_ovVramPct) v += s.vramOk ? FmtPct(s.vramPct) : none;
        if (g_ovVramPct && g_ovVramMb) v += L" / ";
        if (g_ovVramMb) v += s.vramMbOk ? FmtMb(s.vramMb) : none;
        txt[OVI_VRAM] = L"VRAM: " + v;
    }
    if (g_ovFps) {
        wchar_t b[32];
        wsprintfW(b, L"%d", (int)(s.fps + 0.5));
        txt[OVI_FPS] = L"FPS: " + (s.fpsOk ? std::wstring(b) : none);
    }
    if (g_ovLatency) {
        wchar_t b[32];
        wsprintfW(b, L"%lu ms", (unsigned long)(s.lat + 0.5));
        txt[OVI_LAT] = L"Latency: " + (s.latOk ? std::wstring(b) : none);
    }
    std::vector<std::wstring> items;
    for (size_t k = 0; k < g_ovOrder.size(); ++k) {   // 依設定的順序排列
        int id = g_ovOrder[k];
        if (id >= 0 && id < OVI_COUNT && !txt[id].empty()) items.push_back(txt[id]);
    }
    if (items.empty()) return;
    if (g_ovLayout == 1) {
        // 分隔文字為空：只用一個空格分隔 (A B)；有文字時前後各一個空格 (A | B)
        std::wstring sep = g_ovSeparator.empty() ? std::wstring(L" ") : (L" " + g_ovSeparator + L" ");
        std::wstring all;
        for (size_t i = 0; i < items.size(); ++i) {
            if (i) all += sep;
            all += items[i];
        }
        lines.push_back(all);
    } else {
        lines = items;
    }
}

// ---------------------------------------------------------------------------
//  疊加視窗：置頂、不搶焦點、逐像素透明；未鎖定時可拖曳，鎖定時滑鼠穿透
// ---------------------------------------------------------------------------
typedef UINT (WINAPI* pfnGetDpiForWindow)(HWND);

static int OverlayDpi() {
    static pfnGetDpiForWindow fn = (pfnGetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && g_ovHwnd) {
        UINT d = fn(g_ovHwnd);
        if (d) return (int)d;
    }
    return 96;
}

struct MonEnum { std::wstring name; RECT rc; bool found; };

static BOOL CALLBACK MonEnumProc(HMONITOR hm, HDC, LPRECT, LPARAM lp) {
    MonEnum* e = (MonEnum*)lp;
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hm, (MONITORINFO*)&mi) && e->name == mi.szDevice) {
        e->rc = mi.rcMonitor;
        e->found = true;
        return FALSE;
    }
    return TRUE;
}

static RECT MonitorRectByName(const std::wstring& name) {
    MonEnum e;
    e.name = name;
    e.found = false;
    ZeroMemory(&e.rc, sizeof(e.rc));
    if (!name.empty()) EnumDisplayMonitors(NULL, NULL, MonEnumProc, (LPARAM)&e);
    if (e.found) return e.rc;
    POINT pt;
    pt.x = 0;
    pt.y = 0;
    HMONITOR hm = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(hm, &mi);
    return mi.rcMonitor;
}

// 螢幕不見 (拔掉) 時退回主螢幕，並確保視窗左上角在螢幕內
static POINT OverlayPos() {
    RECT rc = MonitorRectByName(g_ovMonitor);
    POINT p;
    LONG x = std::min<LONG>(rc.left + g_ovX, rc.right - 60);
    LONG y = std::min<LONG>(rc.top + g_ovY, rc.bottom - 30);
    p.x = std::max<LONG>(x, rc.left);
    p.y = std::max<LONG>(y, rc.top);
    return p;
}

static void SaveOverlayPos() {
    RECT wr;
    if (!g_ovHwnd || !GetWindowRect(g_ovHwnd, &wr)) return;
    HMONITOR hm = MonitorFromWindow(g_ovHwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hm, (MONITORINFO*)&mi)) return;
    g_ovMonitor = mi.szDevice;
    g_ovX = std::max(0, (int)(wr.left - mi.rcMonitor.left));
    g_ovY = std::max(0, (int)(wr.top - mi.rcMonitor.top));
    if (!g_monDlgOpen) SaveOverlaySettings();   // 設定視窗開啟期間，到按下「確定」才寫入 ini
}

static bool InsideRounded(int x, int y, int w, int h, int r) {
    if (r <= 0) return true;
    int cx = (x < r) ? r : (x >= w - r ? w - r - 1 : x);
    int cy = (y < r) ? r : (y >= h - r ? h - r - 1 : y);
    int dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

static HBITMAP CreateDib32(HDC dc, int w, int h, void** bits) {
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;   // 由上而下
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(dc, &bi, DIB_RGB_COLORS, bits, NULL, 0);
}

// 設定視窗開啟時，如果沒有遊戲或沒有啟用監控，用示範數值預覽外觀
static OvSample DemoSample() {
    OvSample s;
    ZeroMemory(&s, sizeof(s));
    s.game = true;
    s.cpuOk = s.ghzOk = s.ramOk = s.gpuOk = s.vramOk = s.vramMbOk = s.fpsOk = s.latOk = true;
    s.cpu = 12.3;
    s.ghz = 5.31;
    s.ramPct = 8.1;
    s.ramMb = 5312;
    s.gpu = 38;
    s.vramPct = 26.8;
    s.vramMb = 3296;
    s.fps = 144;
    s.lat = 52;
    return s;
}

// 繪製流程：以 GDI 把白色文字畫到灰階遮罩 -> 膨脹出外框遮罩 -> 依文字色 / 外框色 / 背景合成預乘 Alpha 的 ARGB
static void RenderOverlay(bool force) {
    if (!g_ovHwnd) return;
    OvSample s;
    {
        std::lock_guard<std::mutex> lk(g_ovMtx);
        s = g_ovSample;
    }
    if (g_monPreview && (!g_ovEnabled || !s.game)) s = DemoSample();
    std::vector<std::wstring> lines;
    BuildOverlayLines(s, lines);
    if (lines.empty()) return;

    int dpi = OverlayDpi();
    bool locked = g_ovLocked;
    // 背景：「鎖定時無背景」開啟時，鎖定 = 無背景、未鎖定 = 淺黑色半透明 (方便拖曳)；關閉時一律使用自訂背景色
    int bgMode = g_ovLockNoBg ? (locked ? 0 : 1) : 2;
    unsigned textC = g_ovTextColor, outC = g_ovOutlineColor, bgC = g_ovBgColor;
    int opacity = g_ovOpacity, fontPt = g_ovFontSize;

    std::wstring sig;
    for (size_t i = 0; i < lines.size(); ++i) {
        sig += lines[i];
        sig += L"\n";
    }
    wchar_t pb[200];
    wsprintfW(pb, L"|%d|%d|%d|%d|%u|%u|%u|%d|%d|%d", dpi, fontPt, bgMode, (int)g_ovLayout, textC, outC, bgC, opacity, locked ? 1 : 0, (int)g_ovLimitStyle);
    sig += pb;
    if (!force && !g_ovPosDirty && sig == g_ovLastSig) return;
    g_ovLastSig = sig;

    int fontPx = std::max(8, MulDiv(fontPt, dpi, 72));
    int orad = std::max(1, std::min(3, fontPx / 12));   // 外框粗細 (像素)
    int pad = orad + 6;

    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    HFONT font = CreateFontW(-fontPx, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(mem, font);
    TEXTMETRICW tm;
    ZeroMemory(&tm, sizeof(tm));
    GetTextMetricsW(mem, &tm);
    int lineH = (int)tm.tmHeight + 2;
    // ⚠ 符號：上下對齊一般文字 (數字 0 的上緣到基線)，不是對齊 y 之類的下伸部
    int capUp = (int)(fontPx * 0.7f), capH = (int)(fontPx * 0.7f);
    {
        GLYPHMETRICS gm;
        ZeroMemory(&gm, sizeof(gm));
        MAT2 mat;
        ZeroMemory(&mat, sizeof(mat));
        mat.eM11.value = 1;
        mat.eM22.value = 1;
        if (GetGlyphOutlineW(mem, L'0', GGO_METRICS, &gm, 0, NULL, &mat) != GDI_ERROR && gm.gmBlackBoxY > 0) {
            capUp = (int)gm.gmptGlyphOrigin.y;   // 基線到上緣的距離
            capH = (int)gm.gmBlackBoxY;           // 上緣到下緣的高度
        }
    }
    int symH = std::max(8, capH), symW = (int)(symH * 1.12f);
    auto lineW = [&](const std::wstring& ln) -> int {   // 一行的寬度：文字 + 每個 ⚠ 符號
        int wsum = 0;
        size_t pos = 0;
        for (;;) {
            size_t k = ln.find(kOvWarnMark, pos);
            std::wstring seg = ln.substr(pos, k == std::wstring::npos ? std::wstring::npos : k - pos);
            SIZE sz;
            sz.cx = 0;
            sz.cy = 0;
            if (!seg.empty()) GetTextExtentPoint32W(mem, seg.c_str(), (int)seg.size(), &sz);
            wsum += (int)sz.cx;
            if (k == std::wstring::npos) break;
            wsum += symW;
            pos = k + 1;
        }
        return wsum;
    };
    int maxW = 0;
    for (size_t i = 0; i < lines.size(); ++i) maxW = std::max(maxW, lineW(lines[i]));
    int w = maxW + pad * 2;
    int h = lineH * (int)lines.size() + pad * 2;

    // 1) 文字遮罩 (白字畫在黑底上，灰階抗鋸齒；以綠色通道當覆蓋率)
    void* maskBits = NULL;
    HBITMAP hMask = CreateDib32(mem, w, h, &maskBits);
    HGDIOBJ oldBmp = SelectObject(mem, hMask);
    ZeroMemory(maskBits, (size_t)w * (size_t)h * 4);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(255, 255, 255));
    for (size_t i = 0; i < lines.size(); ++i) {
        int lx = pad, ly = pad + (int)i * lineH;
        size_t pos = 0;
        for (;;) {
            size_t k = lines[i].find(kOvWarnMark, pos);
            std::wstring seg = lines[i].substr(pos, k == std::wstring::npos ? std::wstring::npos : k - pos);
            if (!seg.empty()) {
                TextOutW(mem, lx, ly, seg.c_str(), (int)seg.size());
                SIZE sz;
                sz.cx = 0;
                sz.cy = 0;
                GetTextExtentPoint32W(mem, seg.c_str(), (int)seg.size(), &sz);
                lx += (int)sz.cx;
            }
            if (k == std::wstring::npos) break;
            // ⚠：上緣對齊數字的上緣、下緣對齊基線
            int baseline = ly + (int)tm.tmAscent;
            int symTop = baseline - capUp - std::max(1, symH / 10);   // 往上移約 10% 的符號高度，至少 1px
            GdiFlush();
            DrawWarnMask(mem, lx, symTop, symW, symH, g_ovLimitStyle == 2 ? 1 : 0);   // 0 = 實心，1 = 空心
            lx += symW;
            pos = k + 1;
        }
    }
    GdiFlush();

    size_t npx = (size_t)w * (size_t)h;
    std::vector<unsigned char> m(npx), o(npx);
    const unsigned* src = (const unsigned*)maskBits;
    for (size_t i = 0; i < npx; ++i) m[i] = (unsigned char)((src[i] >> 8) & 0xFF);

    // 2) 外框遮罩：把文字遮罩向外膨脹 orad 像素 (圓形範圍)
    std::vector<std::pair<int, int> > kernel;
    for (int dy = -orad; dy <= orad; ++dy)
        for (int dx = -orad; dx <= orad; ++dx)
            if (dx * dx + dy * dy <= orad * orad + 1) kernel.push_back(std::make_pair(dx, dy));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            unsigned char mx = 0;
            for (size_t k = 0; k < kernel.size(); ++k) {
                int nx = x + kernel[k].first, ny = y + kernel[k].second;
                if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                unsigned char v = m[(size_t)ny * (size_t)w + (size_t)nx];
                if (v > mx) mx = v;
            }
            o[(size_t)y * (size_t)w + (size_t)x] = mx;
        }
    }

    // 3) 合成 (預乘 Alpha)：背景 <- 外框 <- 文字
    void* finalBits = NULL;
    HBITMAP hFinal = CreateDib32(mem, w, h, &finalBits);
    unsigned tr = (textC >> 16) & 0xFF, tg = (textC >> 8) & 0xFF, tb = textC & 0xFF;
    unsigned orr = (outC >> 16) & 0xFF, og = (outC >> 8) & 0xFF, ob = outC & 0xFF;
    unsigned bgA = 0, bgR = 0, bgG = 0, bgB = 0;
    if (bgMode == 1) {
        bgA = 90;   // 淺黑色半透明
    } else if (bgMode == 2) {
        bgA = 190;
        bgR = (bgC >> 16) & 0xFF;
        bgG = (bgC >> 8) & 0xFF;
        bgB = bgC & 0xFF;
    }
    unsigned pbR = bgR * bgA / 255, pbG = bgG * bgA / 255, pbB = bgB * bgA / 255;
    int corner = bgA ? std::min(fontPx / 2, 10) : 0;   // 背景圓角
    unsigned* dst = (unsigned*)finalBits;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t i = (size_t)y * (size_t)w + (size_t)x;
            unsigned at = m[i], ao = o[i];
            unsigned aoUnder = ao * (255 - at) / 255;
            unsigned Al = at + aoUnder;
            unsigned Pr = (tr * at + orr * aoUnder) / 255;
            unsigned Pg = (tg * at + og * aoUnder) / 255;
            unsigned Pb = (tb * at + ob * aoUnder) / 255;
            unsigned ba = 0, qr = 0, qg = 0, qb = 0;
            if (bgA && InsideRounded(x, y, w, h, corner)) {
                ba = bgA;
                qr = pbR;
                qg = pbG;
                qb = pbB;
            }
            unsigned outA = Al + ba * (255 - Al) / 255;
            unsigned outR = Pr + qr * (255 - Al) / 255;
            unsigned outG = Pg + qg * (255 - Al) / 255;
            unsigned outB = Pb + qb * (255 - Al) / 255;
            if (outA > 255) outA = 255;
            outR = std::min(outR, outA);
            outG = std::min(outG, outA);
            outB = std::min(outB, outA);
            dst[i] = (outA << 24) | (outR << 16) | (outG << 8) | outB;
        }
    }

    // 4) 更新逐像素透明視窗
    HDC memF = CreateCompatibleDC(screen);
    HGDIOBJ oldF = SelectObject(memF, hFinal);
    POINT ptSrc;
    ptSrc.x = 0;
    ptSrc.y = 0;
    SIZE size;
    size.cx = w;
    size.cy = h;
    POINT ptDst;
    POINT* pDst = NULL;
    if (g_ovPosDirty) {
        ptDst = OverlayPos();
        pDst = &ptDst;
        g_ovPosDirty = false;
    }
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)(255 * opacity / 100);
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(g_ovHwnd, screen, pDst, &size, memF, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(memF, oldF);
    DeleteDC(memF);
    SelectObject(mem, oldBmp);
    SelectObject(mem, oldFont);
    DeleteObject(hMask);
    DeleteObject(hFinal);
    DeleteObject(font);
    DeleteDC(mem);
    ReleaseDC(NULL, screen);
}

static bool IsTaskbarClass(HWND w) {
    wchar_t cls[64];
    cls[0] = 0;
    GetClassNameW(w, cls, 64);
    return _wcsicmp(cls, L"Shell_TrayWnd") == 0 || _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
           _wcsicmp(cls, L"TaskListThumbnailWnd") == 0 || _wcsicmp(cls, L"TaskListOverlayWnd") == 0 ||
           _wcsicmp(cls, L"XamlExplorerHostIslandWindow") == 0;
}

static void RaiseOverlay() {
    if (g_ovHwnd) SetWindowPos(g_ovHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// 是否有「工作列 / 縮圖預覽 / 遊戲視窗」蓋在監控視窗上面 (Z 順序比我們高，而且和我們有重疊)
static bool OverlayCovered() {
    RECT me;
    if (!g_ovHwnd || !GetWindowRect(g_ovHwnd, &me)) return false;
    DWORD gp = g_gamePid;
    int guard = 0;
    for (HWND w = GetWindow(g_ovHwnd, GW_HWNDPREV); w && guard < 300; w = GetWindow(w, GW_HWNDPREV), ++guard) {
        if (!IsWindowVisible(w)) continue;
        RECT r, inter;
        if (!GetWindowRect(w, &r) || !IntersectRect(&inter, &me, &r)) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (IsTaskbarClass(w) || (gp && pid == gp)) return true;
    }
    return false;
}

// 顯示規則：
//   * 設定視窗顯示「效能監控」頁期間固定顯示 (預覽)，不受「只在遊戲前景時顯示」影響
//   * 平常：啟用監控且遊戲執行中才顯示；遊戲最小化時隱藏
//   * 「只在遊戲前景時顯示」：前景不是遊戲就隱藏；但前景是本工具 (選單) 或工作列 / 縮圖預覽時維持原狀，避免閃爍
//   * 顯示期間每 40 毫秒檢查一次有沒有被工作列等視窗蓋住，被蓋住才立刻重新置頂
static void UpdateOverlayVisibility() {
    ImgUpdateVisibility();   // 圖片置頂也依前景視窗 / 遊戲狀態更新 (同樣的時機)
    MirUpdateVisibility();   // 畫面鏡像：遊戲在前景時才鏡像
    if (!g_ovHwnd) return;
    bool want = false;
    DWORD gp = g_gamePid;
    if (g_monPreview) {
        want = HasAnyOverlayItem();
    } else if (g_ovEnabled && gp && HasAnyOverlayItem()) {
        want = true;
        if (g_gameHwnd && IsIconic(g_gameHwnd)) want = false;
        if (want && g_ovFgOnly) {
            HWND fg = GetForegroundWindow();
            DWORD fgPid = 0;
            if (fg) GetWindowThreadProcessId(fg, &fgPid);
            if (fg && (fgPid == GetCurrentProcessId() || IsTaskbarClass(fg))) return;   // 維持目前狀態
            want = (fgPid == gp);
        }
    }
    bool vis = IsWindowVisible(g_ovHwnd) != 0;
    if (want && !vis) {
        RenderOverlay(true);
        ShowWindow(g_ovHwnd, SW_SHOWNA);
        RaiseOverlay();
        SetTimer(g_ovHwnd, 3, 40, NULL);
    } else if (!want && vis) {
        KillTimer(g_ovHwnd, 3);
        ShowWindow(g_ovHwnd, SW_HIDE);
    } else if (want && vis) {
        if (OverlayCovered()) RaiseOverlay();
    }
}

static void ApplyOverlayLockStyle() {
    if (!g_ovHwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(g_ovHwnd, GWL_EXSTYLE);
    if (g_ovLocked) ex |= WS_EX_TRANSPARENT;   // 鎖定：滑鼠穿透
    else ex &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    SetWindowLongPtrW(g_ovHwnd, GWL_EXSTYLE, ex);
}

static LRESULT CALLBACK OverlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST:
        return g_ovLocked ? HTCLIENT : HTCAPTION;   // 未鎖定：整個視窗都可拖曳
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        if (!g_ovLocked) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32646)));   // IDC_SIZEALL
            return TRUE;
        }
        break;
    case WM_EXITSIZEMOVE:
        SaveOverlayPos();
        g_ovLastSig.clear();
        RenderOverlay(true);   // 移到不同縮放的螢幕時，依新的 DPI 重繪
        return 0;
    case WM_DPICHANGED:
        g_ovLastSig.clear();
        RenderOverlay(true);
        return 0;
    case WM_TIMER:
        if (wp == 3 && IsWindowVisible(hwnd) && OverlayCovered()) RaiseOverlay();   // 被工作列等視窗蓋住時立刻奪回置頂
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 工作列縮圖預覽 (Aero Peek) 會把其他視窗暫時隱藏；排除之後監控視窗不會跟著消失
static void ExcludeFromPeek(HWND h) {
    typedef HRESULT (WINAPI* pfnDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE m = LoadLibraryW(L"dwmapi.dll");
    if (!m) return;
    pfnDwmSetWindowAttribute fn = (pfnDwmSetWindowAttribute)GetProcAddress(m, "DwmSetWindowAttribute");
    if (fn) {
        BOOL v = TRUE;
        fn(h, 12 /* DWMWA_EXCLUDED_FROM_PEEK */, &v, sizeof(v));
    }
}

static void CreateOverlayWindow() {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OverlayProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"MabinogiClientManagerOverlay";
    RegisterClassExW(&wc);
    POINT p = OverlayPos();
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (g_ovLocked) ex |= WS_EX_TRANSPARENT;
    g_ovHwnd = CreateWindowExW(ex, L"MabinogiClientManagerOverlay", L"ClientManagerOverlay", WS_POPUP, p.x, p.y, 10, 10, NULL, NULL, g_hInst, NULL);
    if (g_ovHwnd) ExcludeFromPeek(g_ovHwnd);
}

static void StartMonitor() {
    g_monRun = true;
    g_monThread = std::thread(MonitorThread);
}

static void StopMonitor() {
    g_monRun = false;
    if (g_monWake) SetEvent(g_monWake);
    if (g_monThread.joinable()) g_monThread.join();
}

// ===========================================================================
//  圖片置頂 (料理尺)：最多 10 組，每組一個獨立的分層視窗 (WS_EX_LAYERED，每個像素獨立 Alpha)
//  * 圖片以 GDI+ 解碼：靜態圖片轉成 32bpp 預乘 Alpha 位圖後就釋放檔案串流；GIF 保留串流，每個影格播放時才解碼
//  * 選擇檔案後不複製，只記錄原始路徑；檔案遺失時顯示占位框
//  * 未鎖定：半透明深色背景，可拖曳 / 邊緣縮放 / 方向鍵微調；鎖定：沒有背景，整個視窗滑鼠穿透
//  * 只有「啟用 + 總開關開啟」的組別才會建立視窗並載入圖片；其餘不佔用記憶體與 CPU
//  * 只在 UI 執行緒使用
// ===========================================================================
static const int kImgGroups = 10;
static const int kImgPad = 10;                         // 未鎖定時，圖片四周留給邊緣縮放的邊 (像素)
static const int kImgMinShort = 4;                     // 縮放後短邊的最小像素數
static const int kImgMinLong = 24;                     // 縮放後長邊的最小像素數
static const int kImgMaxSide = 7680;                   // 縮放後單邊的最大像素數
static const long long kImgMaxPixels = 16LL * 1024 * 1024;   // 縮放後的最大像素數 (限制記憶體用量)
static const int kImgPlaceholderW = 260, kImgPlaceholderH = 44;   // 圖片遺失 / 未選擇時的占位框大小
static const int kRulerW = 300, kRulerH = 9;           // 內建料理尺：目前遊戲版本的實際像素大小
static const char* const kRulerHex[9] = {
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "8000000200000008000000200000008000000200000008000000200000008000000200000010",
    "80010012000400E8001003A00040028001003A000400E8001003A000400E8001003A000404F0",
    "8001003200040028001000A00040068001002200040088001002A000400A8001002A00040CB0",
    "80010012000400E8001003A000400A8001003A000400E8001000A000400E8001003A000404B0",
    "8001001200040088001000A000400E8001000A000400A8001000A000400A8001000A000404B0",
    "8001003A000400E8001003A00040028001003A000400E8001000A000400E8001003A00040EF0"
};

struct ImgGroup {
    // ---- 設定 (存入 ClientManager.ini 的 [ImageN]) ----
    bool enabled, locked, fgOnly, flipH, gifPaused;
    int source;        // 0 = 內建料理尺 (白)，1 = 內建料理尺 (黑)，2 = 內建料理尺 (自訂顏色)，3 = 自選圖片，4 = 文字便利貼
    unsigned int rulerColor;   // source = 2 時的顏色 (0xRRGGBB)
    int opacity;       // 5 ~ 100 (%)
    int scale;         // 縮放比例 (%)，相對於旋轉後的原始大小；長寬不等比例時只代表寬
    bool keepRatio;    // 長寬等比例 (取消後寬 / 高可各自調整)
    int scaleH;        // 長寬不等比例時，高的縮放比例 (%)；等比例時與 scale 相同
    int rot;           // 0 / 90 / 180 / 270 (順時針)
    int gifSpeed;      // GIF 播放速度 (%)
    int z;             // 層級：0 = 最底層 ... 9 = 最上層 (10 組各佔一個，不重複)
    int x, y;          // 圖片左上角，相對於所在螢幕左上角 (像素)
    std::wstring name, path, monitor;
    // ---- 文字便利貼 (source = 4) 的設定 ----
    int noteW, noteH;               // 便利貼本體大小 (不含未鎖定時的外圈與標題列)
    unsigned int noteBg, noteFg;    // 背景色 / 文字色 (0xRRGGBB)
    std::wstring noteFont, notePath;   // 字型名稱 / 文字檔路徑
    int noteFontPt;                 // 字體大小 (pt)
    bool noteWrap;                  // 自動換行
    int noteBorder;                 // 邊框樣式 0 ~ 7
    bool noteBorderAuto;            // 邊框顏色：自動 (由背景色推算)
    unsigned int noteBorderC;       // 自訂的邊框顏色
    int noteBorderW;                // 邊框粗細 1 ~ 6
    // ---- 執行階段 ----
    HWND hwnd;
    Gdiplus::Bitmap* bmp;
    IStream* stream;
    int srcW, srcH, frames, frame;
    std::vector<int> delays;   // 每個影格的顯示時間 (毫秒)
    bool missing, loaded, shown;
    std::wstring loadedSig;
    HDC dc;
    HBITMAP dib;
    HGDIOBJ oldBmp;
    void* bits;
    int dibW, dibH;
    // 文字便利貼的執行階段狀態
    std::wstring noteText;          // 從文字檔讀入的內容 (換行一律 \r\n)
    int noteState;                  // 0 = 已讀取，1 = 尚未選擇文字檔，2 = 找不到檔案
    int noteEnc;                    // 檔案編碼：0 = UTF-8，1 = UTF-8 (BOM)，2 = UTF-16 LE，3 = UTF-16 BE，4 = ANSI
    bool noteEolLF, noteTooBig;     // 原檔的換行是 LF / 檔案過大只顯示前段
    FILETIME noteMtime;
    ULONGLONG noteSize;
    int scrollX, scrollY;           // 捲動位置 (像素)，不存檔
    int noteTotW, noteTotH, noteViewW, noteViewH, noteLineH;   // 上次繪製時的文字總大小 / 可視大小 / 行高
    bool notePass;                  // 鎖定時是否讓滑鼠穿透 (滑鼠在捲動條上或按住 Ctrl 時暫時不穿透)
    HWND noteEdit, noteEditCtl;     // 編輯中的輸入視窗 / 裡面的輸入框
    bool noteEditWrap;              // 輸入框建立時的自動換行設定 (編輯中改變設定時，要重建輸入框)
    unsigned int noteEditBg, noteEditFg;   // 編輯中使用的顏色 / 字型 (設定改變時要同步更新輸入視窗)
    std::wstring noteEditFont;
    int noteEditPt;
    int noteEditRgnKey;             // 編輯視窗目前套用的外形 (便利貼紙：挖掉折角方塊) 的識別值，0 = 沒有
    bool noteHover;                 // 滑鼠在便利貼上 (鎖定時：按住 Ctrl 且滑鼠在便利貼上)：才顯示細捲動條
    bool noteVOn, noteHOn;          // 文字超出 (需要垂直 / 水平捲動條)
    int probeW, probeH, probeFrames;   // 設定頁用：群組沒有載入時探測到的圖片大小 / 影格數
    std::wstring probeSig;
    HBRUSH noteBrush;
    HFONT noteHFont;
    int noteEditTotW;               // 編輯中：最寬一行的寬度 (不換行時的水平捲動條用)
    bool noteEditDirty;
    RECT vTrack, vThumb, hTrack, hThumb;   // 細捲動條的位置 (視窗座標，空矩形 = 沒有)
    int sbDrag, sbOff;              // 正在拖曳的捲動條：0 = 無，1 = 垂直，2 = 水平；抓住滑塊的位置
    RECT noteIconRc[3];
    int noteIconKind[3];            // 0 = 編輯，1 = 儲存，2 = 取消
    int noteIconN, noteHot, noteDown;
    ImgGroup() : enabled(false), locked(false), fgOnly(false), flipH(false), gifPaused(false),
                 source(0), rulerColor(0xFFFFFFu), opacity(100), scale(100), keepRatio(true), scaleH(100), rot(0), gifSpeed(100), z(0), x(100), y(100),
                 noteW(240), noteH(160), noteBg(0xFFF2A8u), noteFg(0u), noteFontPt(14), noteWrap(true), noteBorder(3),
                 noteBorderAuto(true), noteBorderC(0u), noteBorderW(1),
                 hwnd(NULL), bmp(NULL), stream(NULL), srcW(0), srcH(0), frames(1), frame(0),
                 missing(false), loaded(false), shown(false), dc(NULL), dib(NULL), oldBmp(NULL), bits(NULL), dibW(0), dibH(0),
                 noteState(1), noteEnc(0), noteEolLF(false), noteTooBig(false), noteSize(0), scrollX(0), scrollY(0),
                 noteTotW(0), noteTotH(0), noteViewW(0), noteViewH(0), noteLineH(16), notePass(true),
                 noteEdit(NULL), noteEditCtl(NULL), noteEditWrap(true), noteEditBg(0), noteEditFg(0), noteEditPt(0), noteEditRgnKey(0), noteHover(false), noteVOn(false), noteHOn(false), probeW(0), probeH(0), probeFrames(1), noteBrush(NULL), noteHFont(NULL), noteEditTotW(0), noteEditDirty(false),
                 sbDrag(0), sbOff(0), noteIconN(0), noteHot(-1), noteDown(-1) {
        ZeroMemory(&noteMtime, sizeof(noteMtime));
        ZeroMemory(&vTrack, sizeof(vTrack));
        ZeroMemory(&vThumb, sizeof(vThumb));
        ZeroMemory(&hTrack, sizeof(hTrack));
        ZeroMemory(&hThumb, sizeof(hThumb));
        ZeroMemory(noteIconRc, sizeof(noteIconRc));
        noteIconKind[0] = noteIconKind[1] = noteIconKind[2] = 0;
    }
};

static ImgGroup g_img[kImgGroups];
static int g_imgCount = 1;   // 實際有幾組 (1 ~ kImgGroups)，只處理前 g_imgCount 組
static ULONG_PTR g_gdipToken = 0;
static bool g_gdipOn = false;
static bool g_imgClassReg = false;

static void ImgNotifyDlg(int idx);   // 通知設定視窗：圖片被拖曳 / 縮放 / 微調後更新欄位 (idx = -1 代表全部重新載入)

static std::wstring ImgSec(int i) {
    wchar_t b[16];
    wsprintfW(b, L"Image%d", i + 1);
    return b;
}

static void SaveStringS(const std::wstring& sec, const wchar_t* key, const std::wstring& v) {
    EnsureUnicodeIni();
    WritePrivateProfileStringW(sec.c_str(), key, v.c_str(), g_iniPath.c_str());
}

static void SaveIntS(const std::wstring& sec, const wchar_t* key, int v) {
    wchar_t b[16];
    wsprintfW(b, L"%d", v);
    SaveStringS(sec, key, b);
}

static bool IniHasS(const std::wstring& sec, const wchar_t* key) {
    wchar_t b[8];
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"", b, 8, g_iniPath.c_str());
    return b[0] != 0;
}

static int IniIntS(const std::wstring& sec, const wchar_t* key, int def, int lo, int hi) {
    wchar_t b[32];
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"", b, 32, g_iniPath.c_str());
    if (!b[0]) return def;
    int v = _wtoi(b);
    return std::max(lo, std::min(hi, v));
}

static std::wstring IniStrS(const std::wstring& sec, const wchar_t* key, DWORD maxLen) {
    std::vector<wchar_t> b(maxLen + 1);
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"", b.data(), maxLen, g_iniPath.c_str());
    return b.data();
}

// 層級由低到高的組別編號
static void ImgZOrder(int* order) {
    for (int k = 0; k < g_imgCount; ++k) order[k] = k;
    std::sort(order, order + g_imgCount, [](int a, int b) {
        if (g_img[a].z != g_img[b].z) return g_img[a].z < g_img[b].z;
        return a < b;
    });
}

// 6 位數 16 進位顏色 (RRGGBB，可以有前面的 #)；格式不對時回傳 def
static unsigned int ParseHexColor(const std::wstring& in, unsigned int def, bool* ok = NULL) {
    std::wstring t = in;
    while (!t.empty() && (t.front() == L' ' || t.front() == L'#')) t.erase(t.begin());
    while (!t.empty() && t.back() == L' ') t.pop_back();
    bool good = (t.size() == 6);
    unsigned int v = 0;
    for (size_t k = 0; good && k < 6; ++k) {
        wchar_t ch = t[k];
        int d = (ch >= L'0' && ch <= L'9') ? ch - L'0' : (ch >= L'A' && ch <= L'F') ? ch - L'A' + 10 : (ch >= L'a' && ch <= L'f') ? ch - L'a' + 10 : -1;
        if (d < 0) good = false;
        else v = v * 16 + (unsigned int)d;
    }
    if (ok) *ok = good;
    return good ? v : def;
}

static std::wstring HexColorText(unsigned int rgb) {
    wchar_t b[16];
    wsprintfW(b, L"%06X", rgb & 0xFFFFFFu);
    return b;
}

static void ImgSetDefaults(int i) {
    ImgGroup& g = g_img[i];
    g.enabled = true;
    g.locked = false;
    g.fgOnly = false;
    g.flipH = false;
    g.gifPaused = false;
    g.source = 0;
    g.rulerColor = 0xFFFFFFu;
    g.opacity = 100;
    g.scale = 100;
    g.keepRatio = true;
    g.scaleH = 100;
    g.rot = 0;
    g.gifSpeed = 100;
    g.z = i;
    g.x = 100;
    g.y = 100 + i * 30;
    g.name.clear();
    g.path.clear();
    g.monitor.clear();
    g.noteW = 240;
    g.noteH = 160;
    g.noteBg = 0xFFF2A8u;
    g.noteFg = 0u;
    g.noteFont = L"Microsoft JhengHei";
    g.noteFontPt = 14;
    g.noteWrap = true;
    g.noteBorder = 3;
    g.noteBorderAuto = true;
    g.noteBorderC = 0u;
    g.noteBorderW = 1;
    g.notePath.clear();
}

static void ImgLoadSettings() {
    g_imgMaster = IniBool(L"ImageMaster", 0);
    g_imgCount = std::max(1, std::min(kImgGroups, (int)GetPrivateProfileIntW(L"Settings", L"ImageCount", 1, g_iniPath.c_str())));
    for (int i = g_imgCount; i < kImgGroups; ++i) ImgSetDefaults(i);   // 沒有用到的組別
    for (int i = 0; i < g_imgCount; ++i) {
        ImgSetDefaults(i);
        ImgGroup& g = g_img[i];
        std::wstring s = ImgSec(i);
        g.enabled = IniIntS(s, L"Enabled", 1, 0, 1) != 0;
        g.locked = IniIntS(s, L"Locked", 0, 0, 1) != 0;
        g.fgOnly = IniIntS(s, L"FgOnly", 0, 0, 1) != 0;
        g.name = IniStrS(s, L"Name", 40);
        g.source = IniIntS(s, L"Source", g.source, 0, 4);
        g.rulerColor = ParseHexColor(IniStrS(s, L"RulerColor", 16), 0xFFFFFFu);
        g.path = IniStrS(s, L"Path", 1000);
        g.opacity = IniIntS(s, L"Opacity", 100, 5, 100);
        g.scale = IniIntS(s, L"Scale", 100, 1, 10000);   // 實際的範圍在載入圖片後，依圖片大小修正
        g.keepRatio = IniIntS(s, L"KeepRatio", 1, 0, 1) != 0;
        g.scaleH = g.keepRatio ? g.scale : IniIntS(s, L"ScaleH", g.scale, 1, 10000);
        g.monitor = IniStrS(s, L"Monitor", 60);
        g.x = IniIntS(s, L"X", g.x, -100000, 100000);
        g.y = IniIntS(s, L"Y", g.y, -100000, 100000);
        g.flipH = IniIntS(s, L"FlipH", 0, 0, 1) != 0;
        g.rot = ((IniIntS(s, L"Rotate", 0, 0, 359) + 45) / 90 % 4) * 90;
        g.gifPaused = IniIntS(s, L"GifPaused", 0, 0, 1) != 0;
        g.gifSpeed = IniIntS(s, L"GifSpeed", 100, 10, 1000);
        g.z = IniIntS(s, L"Z", i, 0, g_imgCount - 1);
        g.notePath = IniStrS(s, L"NotePath", 1000);
        g.noteW = IniIntS(s, L"NoteW", 240, 20, 20000);
        g.noteH = IniIntS(s, L"NoteH", 160, 20, 20000);
        g.noteBg = ParseHexColor(IniStrS(s, L"NoteBg", 16), 0xFFF2A8u);
        g.noteFg = ParseHexColor(IniStrS(s, L"NoteFg", 16), 0u);
        g.noteFont = IniStrS(s, L"NoteFont", 64);
        if (g.noteFont.empty()) g.noteFont = L"Microsoft JhengHei";
        g.noteFontPt = IniIntS(s, L"NoteFontSize", 14, 6, 200);
        g.noteWrap = IniIntS(s, L"NoteWrap", 1, 0, 1) != 0;
        g.noteBorder = IniIntS(s, L"NoteBorder", 3, 0, 7);
        {
            std::wstring bc = IniStrS(s, L"NoteBorderColor", 16);
            bool okc = false;
            unsigned int v = ParseHexColor(bc, 0u, &okc);
            g.noteBorderAuto = !okc;
            g.noteBorderC = okc ? v : 0u;
        }
        g.noteBorderW = IniIntS(s, L"NoteBorderWidth", 1, 0, 6);
    }
    int order[kImgGroups];   // 層級必須是 0 ~ (組數 - 1) 的排列：重複或缺少時依目前順序重新編號
    ImgZOrder(order);
    for (int k = 0; k < g_imgCount; ++k) g_img[order[k]].z = k;
}

static void ImgSaveAll(int i) {
    const ImgGroup& g = g_img[i];
    std::wstring s = ImgSec(i);
    SaveIntS(s, L"Enabled", g.enabled ? 1 : 0);
    SaveIntS(s, L"Locked", g.locked ? 1 : 0);
    SaveIntS(s, L"FgOnly", g.fgOnly ? 1 : 0);
    SaveStringS(s, L"Name", g.name);
    SaveIntS(s, L"Source", g.source);
    SaveStringS(s, L"RulerColor", HexColorText(g.rulerColor));
    SaveStringS(s, L"Path", g.path);
    SaveIntS(s, L"Opacity", g.opacity);
    SaveIntS(s, L"Scale", g.scale);
    SaveIntS(s, L"KeepRatio", g.keepRatio ? 1 : 0);
    SaveIntS(s, L"ScaleH", g.keepRatio ? g.scale : g.scaleH);
    SaveStringS(s, L"Monitor", g.monitor);
    SaveIntS(s, L"X", g.x);
    SaveIntS(s, L"Y", g.y);
    SaveIntS(s, L"FlipH", g.flipH ? 1 : 0);
    SaveIntS(s, L"Rotate", g.rot);
    SaveIntS(s, L"GifPaused", g.gifPaused ? 1 : 0);
    SaveIntS(s, L"GifSpeed", g.gifSpeed);
    SaveIntS(s, L"Z", g.z);
    SaveStringS(s, L"NotePath", g.notePath);
    SaveIntS(s, L"NoteW", g.noteW);
    SaveIntS(s, L"NoteH", g.noteH);
    SaveStringS(s, L"NoteBg", HexColorText(g.noteBg));
    SaveStringS(s, L"NoteFg", HexColorText(g.noteFg));
    SaveStringS(s, L"NoteFont", g.noteFont);
    SaveIntS(s, L"NoteFontSize", g.noteFontPt);
    SaveIntS(s, L"NoteWrap", g.noteWrap ? 1 : 0);
    SaveIntS(s, L"NoteBorder", g.noteBorder);
    SaveStringS(s, L"NoteBorderColor", g.noteBorderAuto ? std::wstring() : HexColorText(g.noteBorderC));
    SaveIntS(s, L"NoteBorderWidth", g.noteBorderW);
}

// 拖曳 / 縮放 / 方向鍵後只更新位置與大小
static void ImgSaveGeom(int i) {
    const ImgGroup& g = g_img[i];
    std::wstring s = ImgSec(i);
    SaveStringS(s, L"Monitor", g.monitor);
    SaveIntS(s, L"X", g.x);
    SaveIntS(s, L"Y", g.y);
    SaveIntS(s, L"Scale", g.scale);
    SaveIntS(s, L"ScaleH", g.keepRatio ? g.scale : g.scaleH);
    if (g.source == 4) {
        SaveIntS(s, L"NoteW", g.noteW);
        SaveIntS(s, L"NoteH", g.noteH);
    }
}

// 設定檔裡還沒有的組別，補上完整的預設值 (已經有的不動，保留使用者加的註解)
static void ImgSaveMissing() {
    if (!IniHasS(L"Settings", L"ImageCount")) SaveInt(L"ImageCount", g_imgCount);
    for (int i = 0; i < g_imgCount; ++i) {
        if (!IniHasS(ImgSec(i), L"Enabled")) ImgSaveAll(i);
    }
}

static bool ImgIsLocked(int i) { return g_img[i].locked; }

static bool ImgEnsureGdip() {
    if (g_gdipOn) return true;
    Gdiplus::GdiplusStartupInput in;
    if (Gdiplus::GdiplusStartup(&g_gdipToken, &in, NULL) != Gdiplus::Ok) return false;
    g_gdipOn = true;
    return true;
}

// 內建料理尺：從遊戲截圖取出的刻度 (300 x 9 像素)，白色 / 黑色 / 自訂顏色，背景透明
static Gdiplus::Bitmap* ImgMakeRuler(unsigned int rgb) {
    Gdiplus::Bitmap* b = new Gdiplus::Bitmap(kRulerW, kRulerH, PixelFormat32bppPARGB);
    if (b->GetLastStatus() != Gdiplus::Ok) {
        delete b;
        return NULL;
    }
    Gdiplus::BitmapData bd;
    Gdiplus::Rect r(0, 0, kRulerW, kRulerH);
    if (b->LockBits(&r, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bd) != Gdiplus::Ok) {
        delete b;
        return NULL;
    }
    const unsigned int col = 0xFF000000u | (rgb & 0xFFFFFFu);   // 不透明，預乘 Alpha 後的顏色不變
    for (int y = 0; y < kRulerH; ++y) {
        unsigned int* row = (unsigned int*)((BYTE*)bd.Scan0 + (ptrdiff_t)y * bd.Stride);
        const char* hex = kRulerHex[y];
        for (int x = 0; x < kRulerW; ++x) {
            int bi = x >> 3;
            int hi = hex[bi * 2], lo = hex[bi * 2 + 1];
            int v = (hi <= '9' ? hi - '0' : hi - 'A' + 10) * 16 + (lo <= '9' ? lo - '0' : lo - 'A' + 10);
            row[x] = ((v >> (7 - (x & 7))) & 1) ? col : 0u;
        }
    }
    b->UnlockBits(&bd);
    return b;
}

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

// ---- 鎖定時的滑鼠處理 ----
// 按住 Ctrl 且滑鼠在圖片 / 便利貼上時，視窗暫時不穿透：便利貼可用滾輪 / 捲動條捲動，圖片與便利貼都可以按右鍵叫出選單；
// 其餘情況讓點擊與滾輪穿透給遊戲。不使用滑鼠勾點：只在有「鎖定且顯示中」的視窗時，以 50 ms 的計時器檢查滑鼠位置與 Ctrl 鍵。
static bool g_noteHoverOn = false;

static void NoteHoverAt(POINT pt, bool ctrl) {
    for (int i = 0; i < g_imgCount; ++i) {
        ImgGroup& g = g_img[i];
        if (!g.hwnd || !g.shown || !ImgIsLocked(i)) continue;
        RECT wr;
        bool inside = GetWindowRect(g.hwnd, &wr) && PtInRect(&wr, pt);
        bool pass = !(g.sbDrag || (ctrl && inside));
        if (pass != g.notePass) {
            g.notePass = pass;
            ImgApplyStyle(i);
        }
        if (g.source == 4) {   // 便利貼：按住 Ctrl 且滑鼠在上面時才顯示捲動條
            bool hv = g.sbDrag != 0 || (ctrl && inside);
            if (hv != g.noteHover) {
                g.noteHover = hv;
                if (g.noteVOn || g.noteHOn) NoteRender(i);
            }
        }
    }
}

static void NoteHoverPoll() {
    POINT pt;
    GetCursorPos(&pt);
    NoteHoverAt(pt, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
}

// 有「鎖定且顯示中」的圖片 / 便利貼才需要定時檢查；沒有就停止，並恢復穿透
static void NoteHookUpdate() {
    bool any = false;
    for (int i = 0; i < g_imgCount; ++i) {
        const ImgGroup& g = g_img[i];
        if (g.hwnd && g.shown && ImgIsLocked(i)) any = true;
    }
    if (any) {
        if (!g_noteHoverOn && g_hWnd) {
            SetTimer(g_hWnd, 23, 50, NULL);
            g_noteHoverOn = true;
        }
        return;
    }
    if (g_noteHoverOn) {
        KillTimer(g_hWnd, 23);
        g_noteHoverOn = false;
    }
    for (int i = 0; i < g_imgCount; ++i) {
        ImgGroup& g = g_img[i];
        if (g.hwnd && !g.notePass) {
            g.notePass = true;
            ImgApplyStyle(i);
        }
        g.noteHover = false;
    }
}

// ---- 編輯用的輸入視窗：蓋在文字區上，裡面是原生多行輸入框 + 我們自己畫的細捲動條 ----
static bool g_noteClassReg = false;
static WNDPROC g_noteEditOld = NULL;
static const wchar_t* const kNoteEditClass = L"MabinogiClientManagerNoteEdit";
static const UINT WM_NOTE_EDITCMD = WM_APP + 41;   // wp = 1 儲存並完成，2 取消

static void NoteEditRect(int i, RECT* sr, int* viewW, int* viewH) {
    const ImgGroup& g = g_img[i];
    int il, it, ir, ib;
    NoteInsets(g, &il, &it, &ir, &ib);
    int tw = std::max(1, g.noteW - il - ir), th = std::max(1, g.noteH - it - ib);
    POINT p = ImgScreenPos(i);
    sr->left = p.x + il;
    sr->top = p.y + it;
    sr->right = sr->left + tw;
    sr->bottom = sr->top + th;
    *viewW = std::max(1, tw - kNoteGut);
    *viewH = std::max(1, th - kNoteGut);
}

static HWND NoteEditMakeCtl(int i);

// 便利貼紙：編輯視窗蓋住的範圍會碰到右下角的折角方塊，用視窗外形把折角方塊挖掉，讓底下的便利貼露出來
static void NoteEditApplyRegion(int i, int w, int h) {
    ImgGroup& g = g_img[i];
    int key = 0, fold = 0, il = 0, it = 0, ir = 0, ib = 0;
    if (g.noteBorder == 3) {
        fold = std::min(18, std::min(g.noteW, g.noteH) / 3);
        NoteInsets(g, &il, &it, &ir, &ib);
        key = ((g.noteW & 0x7FF) << 18) | ((g.noteH & 0x7FF) << 5) | 1;
    }
    if (key == g.noteEditRgnKey) return;
    g.noteEditRgnKey = key;
    if (!key) {
        SetWindowRgn(g.noteEdit, NULL, TRUE);
        return;
    }
    HRGN all = CreateRectRgn(0, 0, w, h);
    HRGN cut = CreateRectRgn(g.noteW - fold - il, g.noteH - fold - it, w + fold, h + fold);
    CombineRgn(all, all, cut, RGN_DIFF);
    DeleteObject(cut);
    SetWindowRgn(g.noteEdit, all, TRUE);   // 區域由系統接管，不用自己刪除
}
static std::wstring NoteEditGetText(const ImgGroup& g);
static int NoteEditMeasureW(const ImgGroup& g);

static void NoteEditReposition(int i) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return;
    if (g.noteEditBg != g.noteBg) {   // 編輯中改了背景色 (例如按「隨機」)：輸入視窗的底色也要換
        HBRUSH nb = CreateSolidBrush(NoteRef(g.noteBg));
        HBRUSH ob = g.noteBrush;
        g.noteBrush = nb;
        g.noteEditBg = g.noteBg;
        if (ob) DeleteObject(ob);
        if (g.noteEditCtl) InvalidateRect(g.noteEditCtl, NULL, TRUE);
    }
    if (g.noteEditFg != g.noteFg) {
        g.noteEditFg = g.noteFg;
        if (g.noteEditCtl) InvalidateRect(g.noteEditCtl, NULL, TRUE);
    }
    if (g.noteEditFont != g.noteFont || g.noteEditPt != g.noteFontPt) {   // 編輯中改了字型 / 字體大小
        HFONT nf = NoteMakeFont(g);
        HFONT of = g.noteHFont;
        g.noteHFont = nf;
        g.noteEditFont = g.noteFont;
        g.noteEditPt = g.noteFontPt;
        if (g.noteEditCtl) SendMessageW(g.noteEditCtl, WM_SETFONT, (WPARAM)nf, TRUE);
        if (of) DeleteObject(of);
        g.noteEditDirty = true;
    }
    if (g.noteEditCtl && g.noteEditWrap != g.noteWrap) {   // 編輯中切換了自動換行：用新的樣式重建輸入框 (保留文字、選取範圍與捲動位置)
        std::wstring t = NoteEditGetText(g);
        DWORD sa = 0, sb = 0;
        SendMessageW(g.noteEditCtl, EM_GETSEL, (WPARAM)&sa, (LPARAM)&sb);
        int first = (int)SendMessageW(g.noteEditCtl, EM_GETFIRSTVISIBLELINE, 0, 0);
        HWND old = g.noteEditCtl;
        g.noteEditCtl = NULL;
        DestroyWindow(old);
        HWND ctl = NoteEditMakeCtl(i);
        if (ctl) {
            SetWindowTextW(ctl, t.c_str());
            SendMessageW(ctl, EM_SETSEL, (WPARAM)sa, (LPARAM)sb);
            SendMessageW(ctl, EM_LINESCROLL, 0, (LPARAM)first);
            g.noteEditTotW = g.noteWrap ? 0 : NoteEditMeasureW(g);
            g.noteEditDirty = false;
        }
    }
    RECT sr;
    int vw, vh;
    NoteEditRect(i, &sr, &vw, &vh);
    int nw = sr.right - sr.left, nh = sr.bottom - sr.top;
    RECT cur;
    GetWindowRect(g.noteEdit, &cur);
    bool same = cur.left == sr.left && cur.top == sr.top && (cur.right - cur.left) == nw && (cur.bottom - cur.top) == nh;
    if (!same) {   // 位置 / 大小沒變 (例如滑鼠只是在標題列圖示之間移動) 就不重畫，避免捲動條閃爍
        SetWindowPos(g.noteEdit, NULL, sr.left, sr.top, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE);
        if (g.noteEditCtl) SetWindowPos(g.noteEditCtl, NULL, 0, 0, vw, vh, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(g.noteEdit, NULL, FALSE);
    }
    NoteEditApplyRegion(i, nw, nh);
}

static std::wstring NoteEditGetText(const ImgGroup& g) {
    if (!g.noteEditCtl) return std::wstring();
    int n = GetWindowTextLengthW(g.noteEditCtl);
    std::wstring t((size_t)n + 1, L'\0');
    n = GetWindowTextW(g.noteEditCtl, &t[0], n + 1);
    t.resize((size_t)std::max(0, n));
    return t;
}

static int NoteEditAveW(const ImgGroup& g) {
    HDC dc = GetDC(g.noteEditCtl);
    HGDIOBJ of = SelectObject(dc, g.noteHFont);
    TEXTMETRICW tm;
    ZeroMemory(&tm, sizeof(tm));
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, of);
    ReleaseDC(g.noteEditCtl, dc);
    return std::max(1, (int)tm.tmAveCharWidth);
}

// 不換行時：最寬一行的寬度 (水平捲動條用)
static int NoteEditMeasureW(const ImgGroup& g) {
    std::wstring t = NoteEditGetText(g);
    HDC dc = GetDC(g.noteEditCtl);
    HGDIOBJ of = SelectObject(dc, g.noteHFont);
    RECT rc;
    rc.left = rc.top = 0;
    rc.right = 1;
    rc.bottom = 0;
    if (!t.empty()) DrawTextW(dc, t.c_str(), (int)t.size(), &rc, DT_CALCRECT | DT_NOPREFIX | DT_EXPANDTABS | DT_EDITCONTROL | DT_LEFT | DT_TOP);
    SelectObject(dc, of);
    ReleaseDC(g.noteEditCtl, dc);
    return (int)(rc.right - rc.left);
}

struct NoteEditSb {
    int first, total, visible, hx, htot;
    RECT vTrack, vThumb, hTrack, hThumb;   // 輸入視窗的座標
    bool vOn, hOn;
};

static void NoteEditSbInfo(const ImgGroup& g, int vw, int vh, NoteEditSb* s) {
    ZeroMemory(s, sizeof(*s));
    if (!g.noteEditCtl) return;
    s->first = (int)SendMessageW(g.noteEditCtl, EM_GETFIRSTVISIBLELINE, 0, 0);
    s->total = std::max(1, (int)SendMessageW(g.noteEditCtl, EM_GETLINECOUNT, 0, 0));
    s->visible = std::max(1, vh / std::max(1, g.noteLineH));
    LRESULT idx = SendMessageW(g.noteEditCtl, EM_LINEINDEX, (WPARAM)s->first, 0);
    LRESULT pos = SendMessageW(g.noteEditCtl, EM_POSFROMCHAR, (WPARAM)std::max<LRESULT>(0, idx), 0);
    s->hx = std::max(0, -(int)(short)LOWORD(pos));
    s->htot = g.noteEditTotW;
    s->vOn = s->total > s->visible;
    s->hOn = !g.noteWrap && s->htot > vw;
    if (s->vOn) {
        int vlen = NoteBarCap(g, true, vh);
        int thumbH = std::min(vlen, std::max(16, (int)((long long)vlen * s->visible / s->total)));
        int range = s->total - s->visible;
        int ty = (int)((long long)(vlen - thumbH) * std::min(s->first, range) / std::max(1, range));
        SetRect(&s->vTrack, vw, 0, vw + kNoteGut, vlen);
        SetRect(&s->vThumb, vw, ty, vw + kNoteGut, ty + thumbH);
    }
    if (s->hOn) {
        int hlen = NoteBarCap(g, false, vw);
        int thumbW = std::min(hlen, std::max(16, (int)((long long)hlen * vw / s->htot)));
        int range = s->htot - vw;
        int tx = (int)((long long)(hlen - thumbW) * std::min(s->hx, range) / std::max(1, range));
        SetRect(&s->hTrack, 0, vh, hlen, vh + kNoteGut);
        SetRect(&s->hThumb, tx, vh, tx + thumbW, vh + kNoteGut);
    }
}

static void NoteEditEnd(int i) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return;
    if (g.noteEditCtl) {   // 記住捲動位置，結束後文字區停在同一個位置
        RECT sr;
        int vw, vh;
        NoteEditRect(i, &sr, &vw, &vh);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        g.scrollY = si.first * std::max(1, g.noteLineH);
        g.scrollX = g.noteWrap ? 0 : si.hx;
    }
    HWND ov = g.noteEdit;
    g.noteEdit = NULL;
    g.noteEditCtl = NULL;
    g.sbDrag = 0;
    g.noteHover = false;   // 結束編輯：捲動條先隱藏，滑鼠再移動時才顯示
    KillTimer(ov, 1);
    DestroyWindow(ov);
    if (g.noteBrush) {
        DeleteObject(g.noteBrush);
        g.noteBrush = NULL;
    }
    if (g.noteHFont) {
        DeleteObject(g.noteHFont);
        g.noteHFont = NULL;
    }
    NoteTipHide();
    NoteRender(i);
}

// 把輸入框的內容寫入文字檔；沒有路徑時先跳出儲存位置視窗。成功回傳 true
static bool NoteEditCommit(int i) {
    ImgGroup& g = g_img[i];
    std::wstring t = NoteEditGetText(g);
    std::wstring path = g.notePath;
    HWND owner = g.noteEdit ? g.noteEdit : g.hwnd;
    if (path.empty() && !NoteSaveDialog(owner, path)) return false;
    if (g.noteState == 0 && path == g.notePath) {   // 儲存前先檢查檔案有沒有被其他程式修改過 (修改時間或大小不同)
        FILETIME cft;
        ULONGLONG csz = 0;
        if (NoteStatFile(path, &cft, &csz) && (CompareFileTime(&cft, &g.noteMtime) != 0 || csz != g.noteSize)) {
            if (MessageBoxW(owner, T(S_NOTE_EXTCHG), L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) != IDYES) return false;
        }
    }
    int enc = g.noteEnc;
    bool lf = g.noteEolLF;
    if (g.noteState != 0 || path != g.notePath) {   // 新檔案：UTF-8、CRLF
        enc = 0;
        lf = false;
    }
    int used = enc;
    if (!NoteWriteFile(path, t, enc, lf, &used)) {
        std::wstring p = path;
        if (p.size() > 600) p.resize(600);
        wchar_t b[900];
        wsprintfW(b, T(S_NOTE_SAVEFAIL), p.c_str());
        Notify(b);
        return false;
    }
    if (used != enc) Notify(T(S_NOTE_ENCCHG), MB_ICONINFORMATION);
    g.noteText = t;
    g.noteEnc = used;
    g.noteEolLF = lf;
    g.noteState = 0;
    FILETIME ft;
    ULONGLONG sz = 0;
    if (NoteStatFile(path, &ft, &sz)) {
        g.noteMtime = ft;
        g.noteSize = sz;
    }
    if (path != g.notePath) {
        g.notePath = path;
        g.loadedSig = ImgSigOf(g);
        ImgSaveAll(i);
        ImgNotifyDlg(-1);   // 設定頁的路徑欄也要更新
    }
    return true;
}

// 使用者按下「儲存並完成」(save = true) 或「取消」(save = false)；回傳 false = 仍留在編輯中
static bool NoteEditFinish(int i, bool save) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return true;
    if (save) {
        if (!NoteEditCommit(i)) return false;
        NoteEditEnd(i);
        return true;
    }
    std::wstring cur = NoteEditGetText(g);
    std::wstring orig = (g.noteState == 0) ? g.noteText : std::wstring();
    if (cur != orig) {
        if (MessageBoxW(g.noteEdit, T(S_NOTE_ASK_DISCARD), L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) != IDYES) return false;
    }
    NoteEditEnd(i);
    return true;
}

// 鎖定 / 停用 / 切換來源 / 結束程式時還在編輯中：有路徑就自動儲存，沒有路徑且有內容就詢問
static bool NoteEditForceEnd(int i) {
    ImgGroup& g = g_img[i];
    if (!g.noteEdit) return true;
    std::wstring cur = NoteEditGetText(g);
    std::wstring orig = (g.noteState == 0) ? g.noteText : std::wstring();
    if (cur != orig) {
        if (!g.notePath.empty()) {
            NoteEditCommit(i);
        } else if (!cur.empty()) {
            std::wstring nm = g.name.empty() ? std::wstring(T(S_NOTE_TITLE)) : g.name;
            if (nm.size() > 60) nm.resize(60);
            wchar_t b[300];
            wsprintfW(b, T(S_NOTE_ASK_SAVE), nm.c_str());
            if (MessageBoxW(g.noteEdit, b, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) == IDYES) NoteEditCommit(i);
        }
    }
    NoteEditEnd(i);
    return true;
}

static LRESULT CALLBACK NoteEditCtlProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i >= 0 && i < kImgGroups && g_img[i].noteEditCtl == hwnd) {
        ImgGroup& g = g_img[i];
        switch (msg) {
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                PostMessageW(g.noteEdit, WM_NOTE_EDITCMD, 2, 0);
                return 0;
            }
            if ((wp == 'S' || wp == 's') && (GetKeyState(VK_CONTROL) & 0x8000)) {
                PostMessageW(g.noteEdit, WM_NOTE_EDITCMD, 1, 0);
                return 0;
            }
            if ((wp == 'A' || wp == 'a') && (GetKeyState(VK_CONTROL) & 0x8000)) {   // 多行輸入框本身不支援 Ctrl+A
                SendMessageW(hwnd, EM_SETSEL, 0, (LPARAM)-1);
                return 0;
            }
            break;
        case WM_CHAR:
            if (wp == 0x13 || wp == 0x1B || wp == 0x01) return 0;   // Ctrl+S / Esc / Ctrl+A 不要變成輸入的字元
            break;
        case WM_LBUTTONDOWN:
            ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成這一組
            break;
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            UINT lines = 3;
            SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
            if (lines == 0 || lines > 20) lines = 3;
            int n = (int)((long long)delta * (int)lines / WHEEL_DELTA);
            if (n == 0) n = delta > 0 ? 1 : -1;
            if (!g.noteWrap && (LOWORD(wp) & MK_SHIFT)) SendMessageW(hwnd, EM_LINESCROLL, (WPARAM)(-n), 0);
            else SendMessageW(hwnd, EM_LINESCROLL, 0, (LPARAM)(-n));
            return 0;
        }
        }
    }
    return CallWindowProcW(g_noteEditOld, hwnd, msg, wp, lp);
}

static LRESULT CALLBACK NoteEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kImgGroups || g_img[i].noteEdit != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    ImgGroup& g = g_img[i];
    RECT cr;
    GetClientRect(hwnd, &cr);
    int vw = std::max(1, (int)cr.right - kNoteGut), vh = std::max(1, (int)cr.bottom - kNoteGut);
    switch (msg) {
    case WM_ERASEBKGND:
        if (g.noteBrush) FillRect((HDC)wp, &cr, g.noteBrush);
        return 1;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, NoteRef(g.noteFg));
        SetBkColor(dc, NoteRef(g.noteBg));
        return (LRESULT)g.noteBrush;
    }
    case WM_SETFOCUS:
        if (g.noteEditCtl) SetFocus(g.noteEditCtl);
        return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE) g.noteEditDirty = true;
        return 0;
    case WM_NOTE_EDITCMD:
        NoteEditFinish(i, wp == 1);
        return 0;
    case WM_TIMER: {
        if (wp != 1) break;
        static int s_sig[5] = { -1, -1, -1, -1, -1 };
        if (g.noteEditDirty && !g.noteWrap) {
            g.noteEditTotW = NoteEditMeasureW(g);
            g.noteEditDirty = false;
        }
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        int sig[5] = { si.first, si.total, si.hx, si.htot, i };
        bool diff = false;
        for (int k = 0; k < 5; ++k) {
            if (sig[k] != s_sig[k]) diff = true;
            s_sig[k] = sig[k];
        }
        {   // 隱藏式捲動條：滑鼠在便利貼上 (或正在拖曳) 才顯示
            RECT wr;
            POINT cp;
            GetCursorPos(&cp);
            bool inside = g.hwnd && GetWindowRect(g.hwnd, &wr) && PtInRect(&wr, cp);
            if (!g.sbDrag && inside != g.noteHover) {
                g.noteHover = inside;
                diff = true;
            }
        }
        if (diff) InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        // 雙緩衝：先畫在記憶體位圖上再一次貼回，捲動時才不會閃爍
        HDC mdc = CreateCompatibleDC(dc);
        HBITMAP mbmp = CreateCompatibleBitmap(dc, std::max(1, (int)cr.right), std::max(1, (int)cr.bottom));
        HGDIOBJ mold = SelectObject(mdc, mbmp);
        if (g.noteBrush) FillRect(mdc, &cr, g.noteBrush);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        if ((si.vOn || si.hOn) && (g.noteHover || g.sbDrag)) {
            Gdiplus::Graphics gfx(mdc);
            gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::SolidBrush trackB(NoteCol(g.noteFg, 40)), thumbB(NoteCol(g.noteFg, 150));
            if (si.vOn) {
                Gdiplus::GraphicsPath tp, hp;
                TmrRoundRect(tp, (float)(si.vTrack.left + 2), (float)si.vTrack.top, 4.0f, (float)(si.vTrack.bottom - si.vTrack.top), 2.0f);
                TmrRoundRect(hp, (float)(si.vThumb.left + 2), (float)si.vThumb.top, 4.0f, (float)(si.vThumb.bottom - si.vThumb.top), 2.0f);
                gfx.FillPath(&trackB, &tp);
                gfx.FillPath(&thumbB, &hp);
            }
            if (si.hOn) {
                Gdiplus::GraphicsPath tp, hp;
                TmrRoundRect(tp, (float)si.hTrack.left, (float)(si.hTrack.top + 2), (float)(si.hTrack.right - si.hTrack.left), 4.0f, 2.0f);
                TmrRoundRect(hp, (float)si.hThumb.left, (float)(si.hThumb.top + 2), (float)(si.hThumb.right - si.hThumb.left), 4.0f, 2.0f);
                gfx.FillPath(&trackB, &tp);
                gfx.FillPath(&thumbB, &hp);
            }
        }
        BitBlt(dc, 0, 0, cr.right, cr.bottom, mdc, 0, 0, SRCCOPY);   // 輸入框是子視窗，會被排除在繪製範圍之外
        SelectObject(mdc, mold);
        DeleteObject(mbmp);
        DeleteDC(mdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成這一組
        POINT pt;
        pt.x = (short)LOWORD(lp);
        pt.y = (short)HIWORD(lp);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        bool shown = g.noteHover;   // 捲動條隱藏時不能操作
        if (shown && si.vOn && PtInRect(&si.vTrack, pt)) {
            g.sbDrag = 1;
            g.sbOff = PtInRect(&si.vThumb, pt) ? pt.y - si.vThumb.top : (si.vThumb.bottom - si.vThumb.top) / 2;
        } else if (shown && si.hOn && PtInRect(&si.hTrack, pt)) {
            g.sbDrag = 2;
            g.sbOff = PtInRect(&si.hThumb, pt) ? pt.x - si.hThumb.left : (si.hThumb.right - si.hThumb.left) / 2;
        } else {
            return 0;
        }
        SetCapture(hwnd);
        SendMessageW(hwnd, WM_MOUSEMOVE, 0, lp);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g.sbDrag || GetCapture() != hwnd) break;
        int mx = (short)LOWORD(lp), my = (short)HIWORD(lp);
        NoteEditSb si;
        NoteEditSbInfo(g, vw, vh, &si);
        if (g.sbDrag == 1 && si.vOn) {
            int range = (si.vTrack.bottom - si.vTrack.top) - (si.vThumb.bottom - si.vThumb.top), maxFirst = si.total - si.visible;
            int pos = std::max(0, std::min(range, my - g.sbOff));
            int target = range > 0 ? (int)((long long)pos * maxFirst / range) : 0;
            if (target != si.first) SendMessageW(g.noteEditCtl, EM_LINESCROLL, 0, (LPARAM)(target - si.first));
        } else if (g.sbDrag == 2 && si.hOn) {
            int range = (si.hTrack.right - si.hTrack.left) - (si.hThumb.right - si.hThumb.left), maxX = si.htot - vw;
            int pos = std::max(0, std::min(range, mx - g.sbOff));
            int target = range > 0 ? (int)((long long)pos * maxX / range) : 0;
            int chars = (target - si.hx) / NoteEditAveW(g);
            if (chars != 0) SendMessageW(g.noteEditCtl, EM_LINESCROLL, (WPARAM)chars, 0);
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (g.sbDrag) {
            g.sbDrag = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
        }
        return 0;
    case WM_MOUSEWHEEL:
        if (g.noteEditCtl) return SendMessageW(g.noteEditCtl, msg, wp, lp);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void NoteEnsureClass() {
    if (g_noteClassReg) return;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = NoteEditProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = kNoteEditClass;
    RegisterClassExW(&wc);
    g_noteClassReg = true;
}

// 建立輸入框 (依目前的自動換行設定)：字型、字數上限、邊界、攔截 Ctrl+S / Esc / 滾輪的子類別化
static HWND NoteEditMakeCtl(int i) {
    ImgGroup& g = g_img[i];
    RECT sr;
    int vw, vh;
    NoteEditRect(i, &sr, &vw, &vh);
    DWORD st = WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | (g.noteWrap ? 0 : ES_AUTOHSCROLL);
    HWND ctl = CreateWindowExW(0, L"EDIT", L"", st, 0, 0, vw, vh, g.noteEdit, (HMENU)(INT_PTR)1, g_hInst, NULL);
    if (!ctl) return NULL;
    SendMessageW(ctl, WM_SETFONT, (WPARAM)g.noteHFont, FALSE);
    SendMessageW(ctl, EM_SETLIMITTEXT, (WPARAM)kNoteMaxChars, 0);
    SendMessageW(ctl, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    SetWindowLongPtrW(ctl, GWLP_USERDATA, (LONG_PTR)(i + 1));
    g_noteEditOld = (WNDPROC)SetWindowLongPtrW(ctl, GWLP_WNDPROC, (LONG_PTR)NoteEditCtlProc);
    g.noteEditCtl = ctl;
    g.noteEditWrap = g.noteWrap;
    g.noteEditBg = g.noteBg;
    g.noteEditFg = g.noteFg;
    g.noteEditFont = g.noteFont;
    g.noteEditPt = g.noteFontPt;
    return ctl;
}

static void NoteBeginEdit(int i) {
    ImgGroup& g = g_img[i];
    if (!g.hwnd || g.noteEdit || ImgIsLocked(i) || g.noteTooBig) return;
    NoteEnsureClass();
    NoteLay L;
    NoteGetLayout(i, &L);
    g.noteLineH = L.lineH;
    RECT sr;
    int vw, vh;
    NoteEditRect(i, &sr, &vw, &vh);
    g.noteBrush = CreateSolidBrush(NoteRef(g.noteBg));
    g.noteHFont = NoteMakeFont(g);
    g.noteEditRgnKey = 0;
    g.noteEdit = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kNoteEditClass, L"", WS_POPUP | WS_CLIPCHILDREN,
                                 sr.left, sr.top, sr.right - sr.left, sr.bottom - sr.top, g.hwnd, NULL, g_hInst, (LPVOID)(LONG_PTR)(i + 1));
    if (!g.noteEdit) {
        DeleteObject(g.noteBrush);
        DeleteObject(g.noteHFont);
        g.noteBrush = NULL;
        g.noteHFont = NULL;
        return;
    }
    g.noteEditCtl = NoteEditMakeCtl(i);
    if (!g.noteEditCtl) {
        HWND ov = g.noteEdit;
        g.noteEdit = NULL;
        DestroyWindow(ov);
        DeleteObject(g.noteBrush);
        DeleteObject(g.noteHFont);
        g.noteBrush = NULL;
        g.noteHFont = NULL;
        return;
    }
    std::wstring init = (g.noteState == 0) ? g.noteText : std::wstring();
    SetWindowTextW(g.noteEditCtl, init.c_str());
    SendMessageW(g.noteEditCtl, EM_LINESCROLL, (WPARAM)(g.noteWrap ? 0 : g.scrollX / NoteEditAveW(g)), (LPARAM)(g.scrollY / std::max(1, g.noteLineH)));
    SendMessageW(g.noteEditCtl, EM_SETSEL, 0, 0);
    g.noteEditTotW = g.noteWrap ? 0 : NoteEditMeasureW(g);
    g.noteEditDirty = false;
    g.sbDrag = 0;
    NoteTipHide();
    ShowWindow(g.noteEdit, SW_SHOW);
    SetForegroundWindow(g.noteEdit);
    SetFocus(g.noteEditCtl);
    SetTimer(g.noteEdit, 1, 50, NULL);
    NoteRender(i);   // 標題列圖示換成「儲存 / 取消」
}

// ---- 便利貼視窗的訊息處理 ----
static int NoteZone(const ImgGroup& g, int px, int py, int w, int h, int* icon) {
    *icon = -1;
    int m = 0;
    if (px < kNoteM) m |= 1;
    if (px >= w - kNoteM) m |= 2;
    if (py < kNoteEdge) m |= 4;
    if (py >= h - kNoteM) m |= 8;
    if (m) return m;   // 邊緣 / 四角：1 左、2 右、4 上、8 下
    if (py < kNoteTop) {
        POINT pt;
        pt.x = px;
        pt.y = py;
        for (int k = 0; k < g.noteIconN; ++k) {
            if (PtInRect(&g.noteIconRc[k], pt)) {
                *icon = k;
                return 32;   // 圖示
            }
        }
        return 16;   // 標題列 (拖曳移動)
    }
    return 64;   // 本體
}

static int ZoneCursorId(int m) {
    if (m == 1 || m == 2) return 32644;    // IDC_SIZEWE
    if (m == 4 || m == 8) return 32645;    // IDC_SIZENS
    if (m == 5 || m == 10) return 32642;   // IDC_SIZENWSE (左上 / 右下)
    if (m == 6 || m == 9) return 32643;    // IDC_SIZENESW (右上 / 左下)
    return 32646;                          // IDC_SIZEALL
}

static void NoteIconAction(int i, int kind) {
    if (kind == 3) {   // 以系統預設的程式開啟文字檔
        if (!g_img[i].notePath.empty()) ShellExecuteW(NULL, L"open", g_img[i].notePath.c_str(), NULL, NULL, SW_SHOWNORMAL);
        return;
    }
    if (kind == 0) NoteBeginEdit(i);
    else if (kind == 1) NoteEditFinish(i, true);
    else if (kind == 2) NoteEditFinish(i, false);
}

static LRESULT NoteProc(int i, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
static void ImgSync(int i, bool notify);


// 圖片 / 便利貼按右鍵 (鎖定時要按住 Ctrl)：停用此組、鎖定 / 解除鎖定、重設大小、開啟設定 (誤選了擋住畫面的圖片時，可以直接停用)
static void ImgContextMenu(int i, HWND hwnd) {
    ImgGroup& g = g_img[i];
    ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成這一組
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, 1, T(S_IMG_CTX_DISABLE));
    AppendMenuW(m, MF_STRING, 2, g.locked ? T(S_IMG_CTX_UNLOCK) : T(S_IMG_CTX_LOCK));
    AppendMenuW(m, MF_STRING, 3, T(S_IMG_CTX_RESET));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 4, T(S_IMG_CTX_SETTINGS));
    POINT pt;
    GetCursorPos(&pt);
    HWND owner = g_hWnd;   // 鎖定的視窗不能取得焦點，選單的擁有者改用主視窗 (與托盤選單相同)
    SetForegroundWindow(owner);
    int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, owner, NULL);
    PostMessageW(owner, WM_NULL, 0, 0);
    DestroyMenu(m);
    if (cmd == 1) {
        PostMessageW(g_hWnd, WM_COMMAND, (WPARAM)(ID_IMG_GROUP_BASE + i), 0);   // 與托盤選單的「啟用第 N 組」相同，會切換啟用狀態
    } else if (cmd == 2) {
        g.locked = !g.locked;
        ImgSaveAll(i);
        ImgSync(i, false);
        ImgNotifyDlg(-1);
    } else if (cmd == 3) {
        if (g.source == 4) {
            g.noteW = kNoteDefW;
            g.noteH = kNoteDefH;
        } else {
            g.scale = 100;
            g.scaleH = 100;
        }
        ImgSaveAll(i);
        ImgSync(i, false);
        ImgNotifyDlg(-1);
    } else if (cmd == 4) {
        PostMessageW(g_hWnd, WM_COMMAND, (WPARAM)ID_IMG_SETTINGS, 0);
    }
}

static LRESULT NoteProc(int i, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ImgGroup& g = g_img[i];
    bool locked = ImgIsLocked(i);
    switch (msg) {
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return (locked || g.noteEdit) ? MA_NOACTIVATE : MA_ACTIVATE;   // 編輯中：點標題列 / 邊緣不搶走輸入框的焦點
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR: {
        if (locked) break;
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(hwnd, &p);
        RECT cr;
        GetClientRect(hwnd, &cr);
        int icon;
        int z = NoteZone(g, p.x, p.y, cr.right, cr.bottom, &icon);
        int cur = 32512;   // IDC_ARROW
        if (z < 16) cur = ZoneCursorId(z);
        else if (z == 32) cur = 32649;   // IDC_HAND
        else if (z == 16) cur = 32646;   // IDC_SIZEALL
        SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(cur)));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        int px = (short)LOWORD(lp), py = (short)HIWORD(lp);
        if (locked) {   // 鎖定：只有捲動條會收到滑鼠
            if (NoteBarPress(i, px, py)) SetCapture(hwnd);
            return 0;
        }
        ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成被點的這一組
        RECT cr;
        GetClientRect(hwnd, &cr);
        int icon;
        int z = NoteZone(g, px, py, cr.right, cr.bottom, &icon);
        if (!g.noteEdit) {
            SetForegroundWindow(hwnd);   // 取得鍵盤焦點 (方向鍵微調)
            SetFocus(hwnd);
        }
        if (z == 32) {
            g.noteDown = icon;
            SetCapture(hwnd);
            NoteRender(i);
            return 0;
        }
        if (z == 64) {
            if (NoteBarPress(i, px, py)) SetCapture(hwnd);
            return 0;
        }
        POINT c;
        GetCursorPos(&c);
        POINT p = ImgScreenPos(i);
        g_imgDrag.idx = i;
        g_imgDrag.cur0 = c;
        g_imgDrag.abs0 = p;
        if (z < 16) {   // 邊緣縮放：記下起始的位置與大小
            g_imgDrag.mode = 3;
            g_imgDrag.sx = (z & 2) ? 1 : ((z & 1) ? -1 : 0);
            g_imgDrag.sy = (z & 8) ? 1 : ((z & 4) ? -1 : 0);
            g_imgDrag.anchor.x = g.noteW;
            g_imgDrag.anchor.y = g.noteH;
            g_imgDrag.mon = g.monitor;
            g_imgDrag.monRc = MonitorRectByName(g.monitor);
        } else {
            g_imgDrag.mode = 1;
        }
        SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int px = (short)LOWORD(lp), py = (short)HIWORD(lp);
        if (g.sbDrag) {
            NoteBarDrag(i, g.sbDrag == 1 ? py : px);
            return 0;
        }
        if (g_imgDrag.mode && g_imgDrag.idx == i) {
            POINT c;
            GetCursorPos(&c);
            if (g_imgDrag.mode == 1) {
                LONG ax = g_imgDrag.abs0.x + (c.x - g_imgDrag.cur0.x);
                LONG ay = g_imgDrag.abs0.y + (c.y - g_imgDrag.cur0.y);
                POINT ctr;
                ctr.x = ax + g.noteW / 2;
                ctr.y = ay + g.noteH / 2;
                HMONITOR hm = MonitorFromPoint(ctr, MONITOR_DEFAULTTONEAREST);   // 以便利貼中心所在的螢幕為準
                MONITORINFOEXW mi;
                ZeroMemory(&mi, sizeof(mi));
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(hm, (MONITORINFO*)&mi)) {
                    g.monitor = mi.szDevice;
                    g.x = (int)(ax - mi.rcMonitor.left);
                    g.y = (int)(ay - mi.rcMonitor.top);
                }
                ImgClamp(i);
                ImgPlaceWindow(i);
            } else if (g_imgDrag.mode == 3) {
                // 縮放只改寬高 (文字大小不變)：對側的邊固定不動，大小不超出螢幕
                int dx = c.x - g_imgDrag.cur0.x, dy = c.y - g_imgDrag.cur0.y;
                int w0 = g_imgDrag.anchor.x, h0 = g_imgDrag.anchor.y;
                int left0 = g_imgDrag.abs0.x, top0 = g_imgDrag.abs0.y;
                int nw = w0, nh = h0;
                if (g_imgDrag.sx > 0) nw += dx;
                else if (g_imgDrag.sx < 0) nw -= dx;
                if (g_imgDrag.sy > 0) nh += dy;
                else if (g_imgDrag.sy < 0) nh -= dy;
                int minW, minH;
                NoteMinSize(g, &minW, &minH);
                const RECT& mr = g_imgDrag.monRc;
                int maxW = (g_imgDrag.sx > 0) ? (mr.right - left0) : (g_imgDrag.sx < 0 ? (left0 + w0 - mr.left) : w0);
                int maxH = (g_imgDrag.sy > 0) ? (mr.bottom - top0) : (g_imgDrag.sy < 0 ? (top0 + h0 - mr.top) : h0);
                nw = std::max(minW, std::min(std::max(minW, maxW), nw));
                nh = std::max(minH, std::min(std::max(minH, maxH), nh));
                g.noteW = nw;
                g.noteH = nh;
                g.monitor = g_imgDrag.mon;
                g.x = ((g_imgDrag.sx < 0) ? left0 + w0 - nw : left0) - mr.left;
                g.y = ((g_imgDrag.sy < 0) ? top0 + h0 - nh : top0) - mr.top;
                NoteClamp(i);
                NoteRender(i);
            }
            return 0;
        }
        if (!locked) {   // 滑鼠移到圖示上：反白 + 提示
            RECT cr;
            GetClientRect(hwnd, &cr);
            int icon;
            int z = NoteZone(g, px, py, cr.right, cr.bottom, &icon);
            int hot = (z == 32) ? icon : -1;
            bool enter = !g.noteHover && !g.noteEdit;   // 滑鼠進入便利貼：顯示捲動條 (編輯中由輸入視窗的計時器判斷)
            if (enter) {
                g.noteHover = true;
                SetTimer(hwnd, 2, 50, NULL);   // 滑鼠離開後隱藏捲動條 (見 WM_TIMER)
            }
            if (hot != g.noteHot || enter) {
                bool hotChanged = (hot != g.noteHot);
                g.noteHot = hot;
                NoteRender(i);
                if (!hotChanged) {
                } else if (hot >= 0) {
                    RECT r = g.noteIconRc[hot];
                    POINT tl;
                    tl.x = r.left;
                    tl.y = r.top;
                    ClientToScreen(hwnd, &tl);
                    RECT sr;
                    sr.left = tl.x;
                    sr.top = tl.y;
                    sr.right = tl.x + (r.right - r.left);
                    sr.bottom = tl.y + (r.bottom - r.top);
                    int kind = g.noteIconKind[hot];
                    NoteTipShow(sr, kind == 0 ? T(S_NOTE_TIP_EDIT) : (kind == 1 ? T(S_NOTE_TIP_SAVE) : (kind == 2 ? T(S_NOTE_TIP_CANCEL) : T(S_NOTE_TIP_OPEN))));
                } else {
                    NoteTipHide();
                }
            }
            TRACKMOUSEEVENT tme;
            ZeroMemory(&tme, sizeof(tme));
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
        }
        return 0;
    }
    case WM_RBUTTONUP:
        if (!locked || (GetKeyState(VK_CONTROL) & 0x8000)) {
            ImgContextMenu(i, hwnd);
            return 0;
        }
        break;
    case WM_MOUSELEAVE:   // 只處理圖示的反白與提示；捲動條的隱藏由計時器判斷
        if (g.noteHot >= 0) {
            g.noteHot = -1;
            NoteTipHide();
            NoteRender(i);
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED: {
        int down = g.noteDown;
        g.noteDown = -1;
        if (g.sbDrag) {
            g.sbDrag = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (locked) NoteHoverPoll();   // 放開後依滑鼠位置決定要不要恢復穿透
            return 0;
        }
        if (g_imgDrag.mode && g_imgDrag.idx == i) {
            g_imgDrag.mode = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            ImgSaveGeom(i);
            ImgNotifyDlg(i);
            return 0;
        }
        if (down >= 0) {
            if (GetCapture() == hwnd) ReleaseCapture();
            int kind = -1;
            if (msg == WM_LBUTTONUP && down < g.noteIconN) {
                POINT p;
                p.x = (short)LOWORD(lp);
                p.y = (short)HIWORD(lp);
                if (PtInRect(&g.noteIconRc[down], p)) kind = g.noteIconKind[down];
            }
            NoteRender(i);
            if (kind >= 0) NoteIconAction(i, kind);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (g.noteEdit) break;
        if (!locked && !g.noteHover) {   // 用滾輪捲動時，滑鼠一定在便利貼上：維持顯示捲動條
            g.noteHover = true;
            SetTimer(hwnd, 2, 50, NULL);
        }
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        POINT p;
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &p);
        bool horiz = (LOWORD(wp) & MK_SHIFT) != 0 || (!IsRectEmpty(&g.hTrack) && PtInRect(&g.hTrack, p));
        if (g.noteWrap) horiz = false;
        NoteWheel(i, delta, horiz);
        return 0;
    }
    case WM_KEYDOWN: {   // 未鎖定、焦點在外框時：方向鍵以 1 像素微調位置 (按住 Shift 為 10 像素)
        if (locked || g.noteEdit) break;
        int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
        int dx = 0, dy = 0;
        if (wp == VK_LEFT) dx = -step;
        else if (wp == VK_RIGHT) dx = step;
        else if (wp == VK_UP) dy = -step;
        else if (wp == VK_DOWN) dy = step;
        else break;
        g.x += dx;
        g.y += dy;
        ImgClamp(i);
        ImgPlaceWindow(i);
        ImgSaveGeom(i);
        ImgNotifyDlg(i);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) {
            NoteCheckFile(i);
            return 0;
        }
        if (wp == 2) {   // 未鎖定、未編輯時：滑鼠離開便利貼後隱藏捲動條
            RECT wr;
            POINT cp;
            GetCursorPos(&cp);
            if (g.sbDrag && !g.noteEdit && !locked) return 0;
            if (g.noteEdit || locked || !(GetWindowRect(hwnd, &wr) && PtInRect(&wr, cp))) {
                KillTimer(hwnd, 2);
                if (!g.noteEdit && !locked) {
                    g.noteHover = false;
                    g.noteHot = -1;
                    NoteTipHide();
                    NoteRender(i);
                }
            }
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK ImgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kImgGroups || g_img[i].hwnd != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    ImgGroup& g = g_img[i];
    if (g.source == 4) return NoteProc(i, hwnd, msg, wp, lp);   // 文字便利貼
    switch (msg) {
    case WM_NCHITTEST:
        return HTCLIENT;
    case WM_MOUSEACTIVATE:
        return ImgIsLocked(i) ? MA_NOACTIVATE : MA_ACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (!ImgIsLocked(i)) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            RECT cr;
            GetClientRect(hwnd, &cr);
            int zone = ImgIsPlaceholder(g) ? 0 : ImgEdgeZone(p.x, p.y, cr.right, cr.bottom);
            int cur = zone ? ZoneCursorId(zone) : 32646;   // 邊緣：縮放用的游標；圖片上：IDC_SIZEALL
            SetCursor(LoadCursor(NULL, MAKEINTRESOURCE(cur)));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN: {
        if (ImgIsLocked(i)) return 0;
        ImgNotifyDlg(-100 - i);   // 設定視窗開啟時，選擇組別切換成被點的這一組
        POINT c;
        GetCursorPos(&c);
        RECT cr;
        GetClientRect(hwnd, &cr);
        int zone = ImgIsPlaceholder(g) ? 0 : ImgEdgeZone((short)LOWORD(lp), (short)HIWORD(lp), cr.right, cr.bottom);
        SetForegroundWindow(hwnd);   // 取得鍵盤焦點 (方向鍵微調)
        SetFocus(hwnd);
        POINT p = ImgScreenPos(i);
        int dw, dh;
        ImgDispSize(i, &dw, &dh);
        g_imgDrag.idx = i;
        g_imgDrag.cur0 = c;
        if (zone) {
            g_imgDrag.mode = 2;
            g_imgDrag.sx = (zone & 2) ? 1 : ((zone & 1) ? -1 : 0);   // 0 = 這個方向不動 (拖曳上下 / 左右邊緣)
            g_imgDrag.sy = (zone & 8) ? 1 : ((zone & 4) ? -1 : 0);
            g_imgDrag.anchor.x = (g_imgDrag.sx > 0) ? p.x : (g_imgDrag.sx < 0 ? p.x + dw : p.x + dw / 2);   // 對側的邊 / 角固定不動 (沒有動的方向以中心為準)
            g_imgDrag.anchor.y = (g_imgDrag.sy > 0) ? p.y : (g_imgDrag.sy < 0 ? p.y + dh : p.y + dh / 2);
            g_imgDrag.abs0 = p;
            g_imgDrag.mon = g.monitor;
            g_imgDrag.monRc = MonitorRectByName(g.monitor);
        } else {
            g_imgDrag.mode = 1;
            g_imgDrag.abs0 = p;
        }
        SetCapture(hwnd);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!g_imgDrag.mode || g_imgDrag.idx != i) break;
        POINT c;
        GetCursorPos(&c);
        if (g_imgDrag.mode == 1) {
            LONG ax = g_imgDrag.abs0.x + (c.x - g_imgDrag.cur0.x);
            LONG ay = g_imgDrag.abs0.y + (c.y - g_imgDrag.cur0.y);
            int dw, dh;
            ImgDispSize(i, &dw, &dh);
            POINT ctr;
            ctr.x = ax + dw / 2;
            ctr.y = ay + dh / 2;
            HMONITOR hm = MonitorFromPoint(ctr, MONITOR_DEFAULTTONEAREST);   // 以圖片中心所在的螢幕為準
            MONITORINFOEXW mi;
            ZeroMemory(&mi, sizeof(mi));
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(hm, (MONITORINFO*)&mi)) {
                g.monitor = mi.szDevice;
                g.x = (int)(ax - mi.rcMonitor.left);
                g.y = (int)(ay - mi.rcMonitor.top);
            }
            ImgClamp(i);
            ImgPlaceWindow(i);
        } else if (!g.keepRatio) {
            // 長寬不等比例：寬 / 高各自依游標到對側邊的距離決定，沒有拖曳的方向維持原樣
            int bw, bh;
            ImgBaseSize(i, &bw, &bh);
            const RECT& mr = g_imgDrag.monRc;
            int mw = mr.right - mr.left, mh = mr.bottom - mr.top;
            int nsx = g.scale, nsy = g.scaleH;
            if (g_imgDrag.sx != 0) {
                long long wpx = (long long)(c.x - g_imgDrag.anchor.x) * g_imgDrag.sx;
                if (bw <= mw) wpx = std::min<long long>(wpx, g_imgDrag.sx > 0 ? mr.right - g_imgDrag.anchor.x : g_imgDrag.anchor.x - mr.left);
                nsx = (int)std::floor((double)wpx * 100.0 / bw + 0.5);
                nsx = std::max(ImgAxisMin(bw), std::min(ImgAxisMax(bw), nsx));
            }
            if (g_imgDrag.sy != 0) {
                long long hpx = (long long)(c.y - g_imgDrag.anchor.y) * g_imgDrag.sy;
                if (bh <= mh) hpx = std::min<long long>(hpx, g_imgDrag.sy > 0 ? mr.bottom - g_imgDrag.anchor.y : g_imgDrag.anchor.y - mr.top);
                nsy = (int)std::floor((double)hpx * 100.0 / bh + 0.5);
                nsy = std::max(ImgAxisMin(bh), std::min(ImgAxisMax(bh), nsy));
            }
            g.scale = nsx;
            g.scaleH = nsy;
            int dw, dh;
            ImgDispSize(i, &dw, &dh);
            int nx = (g_imgDrag.sx > 0) ? g_imgDrag.anchor.x : (g_imgDrag.sx < 0 ? g_imgDrag.anchor.x - dw : g_imgDrag.abs0.x);
            int ny = (g_imgDrag.sy > 0) ? g_imgDrag.anchor.y : (g_imgDrag.sy < 0 ? g_imgDrag.anchor.y - dh : g_imgDrag.abs0.y);
            g.monitor = g_imgDrag.mon;
            g.x = nx - mr.left;
            g.y = ny - mr.top;
            ImgClamp(i);
            ImgRender(i, true);
        } else {
            // 等比例縮放：四角 = 把游標相對於對角的位移投影到圖片的對角線方向；邊緣 = 只看垂直於該邊的距離
            int bw, bh;
            ImgBaseSize(i, &bw, &bh);
            double vx = (double)(c.x - g_imgDrag.anchor.x) * g_imgDrag.sx;
            double vy = (double)(c.y - g_imgDrag.anchor.y) * g_imgDrag.sy;
            double s;
            if (g_imgDrag.sx != 0 && g_imgDrag.sy != 0) s = (vx * bw + vy * bh) / ((double)bw * bw + (double)bh * bh);
            else if (g_imgDrag.sx != 0) s = vx / bw;
            else s = vy / bh;
            int ns = (int)std::floor(s * 100.0 + 0.5);
            ns = std::max(ImgMinScale(i), std::min(ImgMaxScale(i), ns));
            const RECT& mr = g_imgDrag.monRc;
            int mw = mr.right - mr.left, mh = mr.bottom - mr.top;
            if (bw <= mw && bh <= mh) {   // 受限制時，縮放不得超出螢幕範圍
                long long roomW, roomH;
                if (g_imgDrag.sx > 0) roomW = mr.right - g_imgDrag.anchor.x;
                else if (g_imgDrag.sx < 0) roomW = g_imgDrag.anchor.x - mr.left;
                else roomW = 2LL * std::min<long long>(g_imgDrag.anchor.x - mr.left, mr.right - g_imgDrag.anchor.x);
                if (g_imgDrag.sy > 0) roomH = mr.bottom - g_imgDrag.anchor.y;
                else if (g_imgDrag.sy < 0) roomH = g_imgDrag.anchor.y - mr.top;
                else roomH = 2LL * std::min<long long>(g_imgDrag.anchor.y - mr.top, mr.bottom - g_imgDrag.anchor.y);
                long long fit = std::min(roomW * 100 / bw, roomH * 100 / bh);
                if (ns > fit) ns = (int)std::max<long long>(ImgMinScale(i), fit);
            }
            g.scale = ns;
            int dw, dh;
            ImgDispSize(i, &dw, &dh);
            int nx = (g_imgDrag.sx > 0) ? g_imgDrag.anchor.x : (g_imgDrag.sx < 0 ? g_imgDrag.anchor.x - dw : g_imgDrag.anchor.x - dw / 2);
            int ny = (g_imgDrag.sy > 0) ? g_imgDrag.anchor.y : (g_imgDrag.sy < 0 ? g_imgDrag.anchor.y - dh : g_imgDrag.anchor.y - dh / 2);
            g.monitor = g_imgDrag.mon;
            g.x = nx - mr.left;
            g.y = ny - mr.top;
            ImgClamp(i);
            ImgRender(i, true);
        }
        return 0;
    }
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (g_imgDrag.mode && g_imgDrag.idx == i) {
            int mode = g_imgDrag.mode;
            g_imgDrag.mode = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            if (mode == 2) ImgRender(i, false);   // 縮放結束：以正常品質重繪
            ImgSaveGeom(i);
            ImgNotifyDlg(i);
        }
        return 0;
    case WM_RBUTTONUP:   // 右鍵選單 (停用此組 / 鎖定 / 重設大小 / 開啟設定)；鎖定時要按住 Ctrl
        if (!ImgIsLocked(i) || (GetKeyState(VK_CONTROL) & 0x8000)) {
            ImgContextMenu(i, hwnd);
            return 0;
        }
        break;
    case WM_KEYDOWN: {   // 未鎖定時：方向鍵以 1 像素微調位置 (按住 Shift 為 10 像素)
        if (ImgIsLocked(i)) break;
        int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
        int dx = 0, dy = 0;
        if (wp == VK_LEFT) dx = -step;
        else if (wp == VK_RIGHT) dx = step;
        else if (wp == VK_UP) dy = -step;
        else if (wp == VK_DOWN) dy = step;
        else break;
        g.x += dx;
        g.y += dy;
        ImgClamp(i);
        ImgPlaceWindow(i);
        ImgSaveGeom(i);
        ImgNotifyDlg(i);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) {
            KillTimer(hwnd, 1);
            if (g.frames > 1 && g.shown) {
                g.frame = (g.frame + 1) % g.frames;
                ImgRender(i, false);
                ImgSchedule(i);
            }
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool ImgEnsureWindow(int i) {
    ImgGroup& g = g_img[i];
    if (g.hwnd) return true;
    if (!g_imgClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ImgProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerImage";
        RegisterClassExW(&wc);
        g_imgClassReg = true;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
    if (ImgIsLocked(i)) ex |= WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerImage", L"ClientManagerImage", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, (LPVOID)(INT_PTR)(i + 1));
    if (!h) return false;
    g.hwnd = h;
    g.shown = false;
    ExcludeFromPeek(h);
    return true;
}

// 把這一組的狀態 (啟用 / 顯示 / 鎖定 / 圖片 / 位置大小...) 套用到視窗。notify = true (使用者操作) 時，圖片載入失敗會提示
static void ImgSync(int i, bool notify) {
    ImgGroup& g = g_img[i];
    if (!(g.enabled && g_imgMaster)) {   // 不需要顯示的組別不保留視窗與圖片 (省記憶體)
        ImgDestroy(i);
        return;
    }
    if (g.source != 4 || ImgIsLocked(i)) NoteEditForceEnd(i);   // 便利貼：鎖定 / 切換來源時結束編輯
    if (!ImgEnsureGdip() || !ImgEnsureWindow(i)) return;
    if (!g.loaded || g.loadedSig != ImgSigOf(g)) {
        bool ok = ImgLoad(i);
        if (!ok && notify && !(g.source == 3 && g.path.empty())) {
            std::wstring p = g.path;
            if (p.size() > 600) p.resize(600);
            wchar_t b[1100];
            wsprintfW(b, T(S_IMG_LOADFAIL), i + 1, p.c_str());
            Notify(b);
        }
    }
    ImgClamp(i);
    ImgApplyStyle(i);
    if (g.shown) ImgRender(i, false);
    ImgSetShown(i, ImgWantShow(i));
    ImgSchedule(i);
}

static void ImgSyncAll() {
    for (int i = 0; i < g_imgCount; ++i) ImgSync(i, false);
    ImgUpdateVisibility();
    ImgRaiseAll();
}

static void ImgShutdown() {
    for (int i = 0; i < kImgGroups; ++i) ImgDestroy(i);
    if (g_hWnd) KillTimer(g_hWnd, 9);
    if (g_gdipOn) {
        Gdiplus::GdiplusShutdown(g_gdipToken);
        g_gdipOn = false;
    }
}

// 層級：把這一組移到指定的層級，原本在那個層級的組別換到這一組原本的層級
static void ImgSetZ(int i, int newZ) {
    if (newZ < 0 || newZ >= g_imgCount || g_img[i].z == newZ) return;
    int old = g_img[i].z;
    for (int j = 0; j < g_imgCount; ++j) {
        if (j != i && g_img[j].z == newZ) {
            g_img[j].z = old;
            SaveIntS(ImgSec(j), L"Z", old);
        }
    }
    g_img[i].z = newZ;
    SaveIntS(ImgSec(i), L"Z", newZ);
    ImgRaiseAll();
}

// 新增一組 (放在最後、最上層)；回傳新組別的編號，已經達到上限時回傳 -1
static int ImgAddGroup() {
    if (g_imgCount >= kImgGroups) return -1;
    int i = g_imgCount;
    ImgSetDefaults(i);
    g_img[i].enabled = true;
    g_img[i].z = g_imgCount;
    ++g_imgCount;
    SaveInt(L"ImageCount", g_imgCount);
    ImgSaveAll(i);
    ImgSync(i, true);
    ImgRaiseAll();
    return i;
}

// 刪除第 k 組：後面的組別往前遞補，層級也跟著補齊；至少保留 1 組。
// 這一組與後面的組別先釋放視窗與圖片 (位移後重新建立)，設定則整組搬移
static void ImgDeleteGroup(int k) {
    if (g_imgCount <= 1 || k < 0 || k >= g_imgCount) return;
    int zk = g_img[k].z;
    g_imgDrag.mode = 0;
    for (int j = k; j < g_imgCount; ++j) ImgDestroy(j);
    for (int j = k; j < g_imgCount - 1; ++j) g_img[j] = g_img[j + 1];
    int last = g_imgCount - 1;
    ImgSetDefaults(last);
    --g_imgCount;
    for (int j = 0; j < g_imgCount; ++j) {
        if (g_img[j].z > zk) g_img[j].z--;
    }
    WritePrivateProfileStringW(ImgSec(last).c_str(), NULL, NULL, g_iniPath.c_str());   // 刪掉最後一個 [ImageN] 區段
    for (int j = 0; j < g_imgCount; ++j) ImgSaveAll(j);   // 編號與層級都可能變了
    SaveInt(L"ImageCount", g_imgCount);
    ImgSyncAll();
}

static bool ImgBrowse(HWND owner, std::wstring& path) {
    wchar_t file[MAX_PATH * 2];
    file[0] = 0;
    if (!path.empty()) lstrcpynW(file, path.c_str(), MAX_PATH * 2);
    std::wstring filter = T(S_IMG_FILTER);
    filter.push_back(L'\0');
    filter += L"*.jpg;*.jpeg;*.png;*.gif";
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

// ===========================================================================
//  倒數 / 計時器：最多 5 組，每組一個獨立的分層視窗 (WS_EX_LAYERED，每個像素獨立 Alpha) 加上一個結束通知訊息視窗
//  * 計時使用 QueryPerformanceCounter (單調時鐘)，記錄「開始時間」與「累積時間」，不累加 Timer 間隔，長時間也不會漂移
//  * 只有在計時中才會有 33 毫秒的更新計時器；停止 / 暫停時完全沒有計時器，不佔 CPU
//  * 設定會儲存；執行狀態不保留 (重新開啟程式後一律是停止狀態)
//  * 音效：mp3 / wav (以及選用的 ogg / flac) 用 MCI 播放；朗讀用 SAPI (ISpVoice)
// ===========================================================================
static const int kTmrCount = 10;
static const int kTmrMaxSec = 3599999;   // 999:59:59
#define WM_TMR_OPENSET (WM_APP + 12)      // 計時器視窗的設定按鈕：開啟設定視窗的倒數/計時器頁 (wp = 計時器編號)

struct TmrSnd {      // 一組音效設定：snd[0] = 結束音效、snd[1] = 預先提醒音效 (兩組各自獨立設定)
    bool file, tts, loop;
    std::wstring path, ttsText, voice;
    int rate, volume;
};

struct TmrLap {
    int no;                   // 第幾筆
    LONGLONG total, delta;    // 到這一筆時的總時間 / 與上一筆的差 (QPC 計數)
    bool isFinal;             // 正計時停止時列入的「最終」(再按開始繼續時移除)
};

struct TmrCfg {
    bool enabled, locked, mini, notifyEach;
    int mode;          // 0 = 倒數、1 = 正計時 (碼錶)
    int durSec;        // 倒數總秒數 (1 ~ 3599999)
    int runMode;       // 0 = 一次性、1 = 週期性 (自動重複)
    int repeatMax;     // 週期性的重複次數上限，0 = 無限
    int preSec;        // 預先提醒：剩餘幾秒時提示，0 = 關閉
    int preFlash;      // 預先提醒期間，最後幾秒閃爍，0 = 不閃爍
    int fontPt;        // 計時器視窗的字體大小
    int bgTransp;      // 計時器視窗背景的透明度 (%)，0 = 不透明，100 = 全透明
    int x, y;          // 視窗位置：相對於所在螢幕左上角
    std::wstring name, monitor;
    std::wstring preMsg;   // 預先提醒的訊息 (文字格式與位置沿用結束通知的設定)
    // 結束通知 (訊息)
    std::wstring msg, msgFont, msgMonitor;
    int msgPos;        // 0 = 跟隨計時器視窗下方、1 = 跟隨計時器視窗右方、2 = 自訂螢幕位置
    int msgX, msgY;
    int msgSize;       // pt
    int msgOutline;    // 0 = 無、1 = 細、2 = 粗
    int msgOpacity;    // %
    int msgDurSec;     // 0 = 手動關閉
    unsigned msgText, msgOutlineC, msgBg;
    TmrSnd snd[2];
    // 鬧鐘模式 (mode = 2)
    int alarmH, alarmM, alarmS;   // 響鈴時間 (24 小時制)
    int alarmRepeat;              // 0 = 一次性、1 = 指定星期
    int alarmDays;                // 指定星期：bit 0 = 星期日 ... bit 6 = 星期六
    bool alarmOn;                 // 鬧鐘開關 (會儲存)
    LONGLONG alarmAt;             // 一次性鬧鐘的響鈴時刻 (本地時間的 FILETIME 數值)，會儲存；0 = 沒有
    int alarmPreMin;              // 預先提醒：提前幾分鐘，0 = 關閉
};

struct TmrRun {
    HWND hwnd, msgHwnd;
    int state;                 // 0 = 停止、1 = 計時中、2 = 暫停
    bool done;                 // 倒數結束 (顯示 0，等待重新開始)
    bool miniSuspended;        // 從選單恢復互動 (到下次開始為止不再微型化)
    LONGLONG accum, start;     // 累積時間 / 最近一次開始的時間 (QPC 計數)
    int cycles;                // 週期性：已完成的週期數
    bool preFired;
    std::vector<TmrLap> laps;
    int lapSeq;                // 分段的流水號
    int lapScroll;             // 分段區第一個顯示的是第幾筆 (滑鼠滾輪捲動)
    bool lapHover;             // 滑鼠在分段區上 (顯示捲軸)
    RECT lapRect;              // 分段區的範圍 (視窗座標)，沒有分段時是空的
    DWORD copiedUntil;         // 顯示「已複製」提示到這個時間 (GetTickCount)，0 = 不顯示
    bool sbDrag;               // 正在用滑鼠拖曳分段捲軸
    int sbDragOff;             // 拖曳時，滑鼠位置與捲軸滑塊頂端的距離
    RECT sbTrack, sbThumb;     // 分段捲軸的軌道 / 滑塊 (視窗座標)，沒有顯示捲軸時是空的
    int alarmKind;             // 提示中：0 = 無、1 = 預先提醒、2 = 結束
    int msgKind;               // 訊息視窗顯示的是哪一種 (1 = 預先提醒、2 = 結束)
    int playSet;               // 播放中的音效組別 (0 = 結束、1 = 預先提醒)
    bool alarm, msgTest, sndTest, loopNow, msgDrag, posDirty;
    DWORD alarmEnd;            // 提示結束的時間 (GetTickCount)，0 = 手動關閉
    int hot, down;             // 滑鼠移到 / 按下的按鈕 (0 = 無，1 = 開始暫停，2 = 停止，3 = Lap，4 = 設定，5 = 複製分段)
    int nbtn;
    int btnId[5];
    RECT btn[5];
    std::wstring lastSig;
    bool mciOpenSet[2];        // 音效檔 (結束 / 預先提醒) 是否已經開啟：預先開啟，播放時只要 play，不會卡
    UINT mciIdSet[2];
    std::wstring mciPathSet[2];
    ISpVoice* voice[2];        // 兩組音效各自的語音物件，預先建立
    std::wstring voiceId[2];   // 目前套用在 voice 物件上的發音人代碼 (空白 = 系統預設)
    bool ringing;              // 鬧鐘響了 (到使用者按停止為止，時間文字維持紅色)
    LONGLONG nextFire;         // 鬧鐘下一次響鈴的時刻 (本地時間的 FILETIME 數值)，0 = 尚未計算
    bool passThrough;          // 鎖定位置時，滑鼠在視窗上但不在圖示 / 分段區上：點擊穿透到下面的視窗
    TmrRun() : hwnd(NULL), msgHwnd(NULL), state(0), done(false), miniSuspended(false), accum(0), start(0), cycles(0), preFired(false), lapSeq(0), lapScroll(0), lapHover(false), copiedUntil(0), sbDrag(false), sbDragOff(0), ringing(false), nextFire(0), passThrough(false),
               alarmKind(0), msgKind(2), playSet(0), alarm(false), msgTest(false), sndTest(false), loopNow(false), msgDrag(false), posDirty(true), alarmEnd(0),
               hot(0), down(0), nbtn(0) {
        mciOpenSet[0] = mciOpenSet[1] = false;
        mciIdSet[0] = mciIdSet[1] = 0;
        voice[0] = voice[1] = NULL;
        ZeroMemory(btn, sizeof(btn));
        ZeroMemory(btnId, sizeof(btnId));
        ZeroMemory(&lapRect, sizeof(lapRect));
        ZeroMemory(&sbTrack, sizeof(sbTrack));
        ZeroMemory(&sbThumb, sizeof(sbThumb));
    }
};

static TmrCfg g_tmr[kTmrCount];
static TmrRun g_tmrRun[kTmrCount];
static int g_tmrCount = 1;   // 實際有幾組 (1 ~ kTmrCount)，只處理前 g_tmrCount 組
static HHOOK g_tmrHook = NULL;   // 鎖定位置時的全域滑鼠勾點 (見 TmrMouseHook)
static LRESULT CALLBACK TmrMouseHook(int code, WPARAM wp, LPARAM lp);
static std::vector<int> g_tmrPresetSec;
static bool g_tmrClassReg = false;
static bool g_tmrCtrl = false;     // 目前是否按住 Ctrl (微型化時暫時恢復互動)
static int g_tmrSelReq = -1;       // 從計時器視窗的設定按鈕開啟設定視窗時，要選取的計時器

static void ShowToast(const std::wstring& text);
static void TmrNotifyDlg();   // 通知設定視窗重新載入 (定義在設定視窗的程式裡)

static std::wstring TmrSec(int i) {
    wchar_t b[16];
    wsprintfW(b, L"Timer%d", i + 1);
    return b;
}

static LONGLONG TmrNow() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return q.QuadPart;
}

static LONGLONG TmrTotal(int i) { return (LONGLONG)((double)g_tmr[i].durSec * g_qpcFreq); }

static LONGLONG TmrElapsed(int i) {
    const TmrRun& r = g_tmrRun[i];
    LONGLONG e = r.accum;
    if (r.state == 1) e += TmrNow() - r.start;
    return e;
}

static std::wstring TmrFmtCs(long long cs) {
    if (cs < 0) cs = 0;
    int h = (int)(cs / 360000);
    int m = (int)(cs / 6000 % 60), s = (int)(cs / 100 % 60), c2 = (int)(cs % 100);
    wchar_t b[48];
    wsprintfW(b, L"%02d:%02d:%02d.%02d", h, m, s, c2);   // 小時超過 99 時自動變成三位數以上
    return b;
}

static long long TmrQpcToCs(LONGLONG q) { return (long long)((double)q * 100.0 / g_qpcFreq); }

// 目前要顯示的時間 (百分之一秒)：倒數 = 剩餘時間 (無條件進位，開始時顯示完整的設定時間)，正計時 = 已經過的時間
static long long TmrCs(int i) {
    const TmrCfg& c = g_tmr[i];
    const TmrRun& r = g_tmrRun[i];
    LONGLONG el = TmrElapsed(i);
    if (c.mode == 1) return TmrQpcToCs(el);
    if (r.done) return 0;
    if (r.state == 0) return (long long)c.durSec * 100;
    LONGLONG rem = TmrTotal(i) - el;
    if (rem < 0) rem = 0;
    return (long long)ceil((double)rem * 100.0 / g_qpcFreq);
}

// "m:ss" / "h:mm:ss" / "ss" -> 秒；格式不對回傳 -1
static int TmrParseDur(const std::wstring& s) {
    long long parts[3] = { 0, 0, 0 };
    int n = 0;
    long long cur = 0;
    bool have = false;
    for (size_t k = 0; k < s.size(); ++k) {
        wchar_t ch = s[k];
        if (ch == L' ') continue;
        if (ch >= L'0' && ch <= L'9') {
            cur = cur * 10 + (ch - L'0');
            have = true;
            if (cur > 100000000LL) return -1;
        } else if (ch == L':') {
            if (!have || n >= 2) return -1;
            parts[n++] = cur;
            cur = 0;
            have = false;
        } else {
            return -1;
        }
    }
    if (!have) return -1;
    parts[n++] = cur;
    long long total = 0;
    for (int k = 0; k < n; ++k) total = total * 60 + parts[k];
    if (total < 1 || total > kTmrMaxSec) return -1;
    return (int)total;
}

static std::wstring TmrFmtPreset(int sec) {
    wchar_t b[32];
    if (sec >= 3600) wsprintfW(b, L"%d:%02d:%02d", sec / 3600, sec / 60 % 60, sec % 60);
    else wsprintfW(b, L"%d:%02d", sec / 60, sec % 60);
    return b;
}

static void TmrLoadPresets() {
    g_tmrPresetSec.clear();
    std::wstring s = g_tmrPresets;
    size_t pos = 0;
    while (pos <= s.size() && g_tmrPresetSec.size() < 5) {
        size_t e = s.find(L',', pos);
        if (e == std::wstring::npos) e = s.size();
        int v = TmrParseDur(s.substr(pos, e - pos));
        if (v > 0) g_tmrPresetSec.push_back(v);
        pos = e + 1;
    }
    if (g_tmrPresetSec.empty()) {
        g_tmrPresetSec.push_back(60);
        g_tmrPresetSec.push_back(300);
        g_tmrPresetSec.push_back(600);
        g_tmrPresetSec.push_back(1800);
        g_tmrPresetSec.push_back(3600);
    }
}

// ---------------------------------------------------------------------------
//  鬧鐘用的時間：本地時間 (GetLocalTime) 轉成 FILETIME 數值 (100 奈秒) 來做加減，不受時區的影響
// ---------------------------------------------------------------------------
static LONGLONG TmrFt(const SYSTEMTIME& st) {
    FILETIME ft;
    if (!SystemTimeToFileTime(&st, &ft)) return 0;
    return ((LONGLONG)ft.dwHighDateTime << 32) | (LONGLONG)ft.dwLowDateTime;
}

static void TmrFtSt(LONGLONG v, SYSTEMTIME& st) {
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)(v & 0xFFFFFFFFLL);
    ft.dwHighDateTime = (DWORD)(v >> 32);
    ZeroMemory(&st, sizeof(st));
    FileTimeToSystemTime(&ft, &st);
}

static LONGLONG TmrLocalNow() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return TmrFt(st);
}

static std::wstring TmrFtToStr(LONGLONG v) {
    if (v <= 0) return L"";
    SYSTEMTIME st;
    TmrFtSt(v, st);
    wchar_t b[40];
    wsprintfW(b, L"%04d-%02d-%02d %02d:%02d:%02d", (int)st.wYear, (int)st.wMonth, (int)st.wDay, (int)st.wHour, (int)st.wMinute, (int)st.wSecond);
    return b;
}

// 依序取出字串裡的整數 (以非數字字元分隔)，最多 n 個；回傳取到幾個
static int TmrParseInts(const std::wstring& s, int* out, int n) {
    int got = 0;
    long cur = 0;
    bool have = false;
    for (size_t k = 0; k <= s.size() && got < n; ++k) {
        wchar_t ch = (k < s.size()) ? s[k] : L' ';
        if (ch >= L'0' && ch <= L'9') {
            cur = cur * 10 + (ch - L'0');
            have = true;
            if (cur > 100000) cur = 100000;
        } else if (have) {
            out[got++] = (int)cur;
            cur = 0;
            have = false;
        }
    }
    return got;
}

static LONGLONG TmrStrToFt(const std::wstring& s) {
    int v[6] = { 0, 0, 0, 0, 0, 0 };
    if (TmrParseInts(s, v, 6) < 6) return 0;
    SYSTEMTIME st;
    ZeroMemory(&st, sizeof(st));
    st.wYear = (WORD)v[0];
    st.wMonth = (WORD)v[1];
    st.wDay = (WORD)v[2];
    st.wHour = (WORD)v[3];
    st.wMinute = (WORD)v[4];
    st.wSecond = (WORD)v[5];
    return TmrFt(st);
}

// 下一個響鈴時刻 (晚於 now 的第一個符合的時間)；一次性 = 今天或明天，指定星期 = 往後 8 天內符合星期的那天。沒有符合的 (沒勾任何星期) 回傳 0
static LONGLONG TmrAlarmNext(const TmrCfg& c, LONGLONG now) {
    SYSTEMTIME st;
    TmrFtSt(now, st);
    st.wHour = 0;
    st.wMinute = 0;
    st.wSecond = 0;
    st.wMilliseconds = 0;
    LONGLONG day0 = TmrFt(st);
    LONGLONG tod = ((LONGLONG)c.alarmH * 3600 + (LONGLONG)c.alarmM * 60 + (LONGLONG)c.alarmS) * 10000000LL;
    for (int d = 0; d < 8; ++d) {
        LONGLONG cand = day0 + (LONGLONG)d * 864000000000LL + tod;
        if (cand <= now) continue;
        if (c.alarmRepeat == 1) {
            SYSTEMTIME cs;
            TmrFtSt(cand, cs);
            if (!((c.alarmDays >> cs.wDayOfWeek) & 1)) continue;
        }
        return cand;
    }
    return 0;
}

// ---------------------------------------------------------------------------
//  設定 (ClientManager.ini 的 [Timer1] ~ [TimerN])
// ---------------------------------------------------------------------------
static void TmrSetDefaults(int i) {
    TmrCfg& c = g_tmr[i];
    c.enabled = true;
    c.locked = false;
    c.mini = false;
    c.notifyEach = true;
    c.mode = 0;
    c.durSec = 300;
    c.runMode = 0;
    c.repeatMax = 0;
    c.preSec = 0;
    c.preFlash = 3;
    c.fontPt = 14;
    c.bgTransp = 20;
    c.x = 20;
    c.y = 120 + i * 56;
    c.name.clear();
    c.monitor.clear();
    c.preMsg.clear();
    c.msg = T(S_TMR_DEFAULT_MSG);
    c.msgFont = L"Segoe UI";
    c.msgMonitor.clear();
    c.msgPos = 0;
    c.msgX = 400;
    c.msgY = 200;
    c.msgSize = 14;
    c.msgOutline = 1;
    c.msgOpacity = 100;
    c.msgDurSec = 5;
    c.msgText = 0xFFFFFFu;
    c.msgOutlineC = 0x000000u;
    c.msgBg = 0x1E1E1Eu;
    c.alarmH = 8;
    c.alarmM = 0;
    c.alarmS = 0;
    c.alarmRepeat = 0;
    c.alarmDays = 0x7F;
    c.alarmOn = false;
    c.alarmAt = 0;
    c.alarmPreMin = 0;
    for (int k = 0; k < 2; ++k) {
        TmrSnd& s = c.snd[k];
        s.file = true;     // 路徑留空 = 系統提示音
        s.tts = false;
        s.loop = false;
        s.path.clear();
        s.voice.clear();
        s.rate = 0;
        s.volume = 100;
        s.ttsText = T(k == 0 ? S_TMR_DEFAULT_MSG : S_TMR_PRE_DEFAULT_MSG);
    }
}

// 即使值是空白也算「有設定」(訊息文字可以刻意留空)
static bool TmrIniHasRaw(const std::wstring& sec, const wchar_t* key) {
    wchar_t b[4];
    b[0] = 0;
    GetPrivateProfileStringW(sec.c_str(), key, L"\x01", b, 4, g_iniPath.c_str());
    return !(b[0] == 1 && b[1] == 0);
}

static void TmrLoadSettings() {
    g_tmrMaster = IniBool(L"TimerMaster", 0);
    {
        wchar_t pb[200];
        pb[0] = 0;
        GetPrivateProfileStringW(L"Settings", L"TimerPresets", L"1:00,5:00,10:00,30:00,1:00:00", pb, 200, g_iniPath.c_str());
        g_tmrPresets = pb;
        TmrLoadPresets();
    }
    g_tmrCount = std::max(1, std::min(kTmrCount, (int)GetPrivateProfileIntW(L"Settings", L"TimerCount", 1, g_iniPath.c_str())));
    for (int i = g_tmrCount; i < kTmrCount; ++i) TmrSetDefaults(i);   // 沒有用到的組別
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrSetDefaults(i);
        TmrCfg& c = g_tmr[i];
        std::wstring s = TmrSec(i);
        c.enabled = IniIntS(s, L"Enabled", c.enabled ? 1 : 0, 0, 1) != 0;
        c.locked = IniIntS(s, L"Locked", 0, 0, 1) != 0;
        c.name = IniStrS(s, L"Name", 40);
        c.mode = IniIntS(s, L"Mode", 0, 0, 2);
        c.durSec = IniIntS(s, L"Duration", 300, 1, kTmrMaxSec);
        c.runMode = IniIntS(s, L"RunMode", 0, 0, 1);
        c.repeatMax = IniIntS(s, L"RepeatMax", 0, 0, 9999);
        c.notifyEach = IniIntS(s, L"NotifyEach", 1, 0, 1) != 0;
        c.preSec = IniIntS(s, L"PreAlert", 0, 0, 3600);
        c.preFlash = IniIntS(s, L"PreFlash", 3, 0, 3600);
        c.preMsg = IniStrS(s, L"PreMessage", 200);
        c.fontPt = IniIntS(s, L"FontSize", 14, 8, 48);
        c.bgTransp = IniIntS(s, L"BgTransparency", 20, 0, 100);
        c.mini = IniIntS(s, L"Mini", 0, 0, 1) != 0;
        c.monitor = IniStrS(s, L"Monitor", 60);
        c.x = IniIntS(s, L"X", c.x, -100000, 100000);
        c.y = IniIntS(s, L"Y", c.y, -100000, 100000);
        if (TmrIniHasRaw(s, L"Message")) c.msg = IniStrS(s, L"Message", 200);
        c.msgPos = IniIntS(s, L"MsgPos", 0, 0, 2);
        c.msgMonitor = IniStrS(s, L"MsgMonitor", 60);
        c.msgX = IniIntS(s, L"MsgX", c.msgX, -100000, 100000);
        c.msgY = IniIntS(s, L"MsgY", c.msgY, -100000, 100000);
        std::wstring face = IniStrS(s, L"MsgFont", 60);
        if (!face.empty()) c.msgFont = face;
        c.msgSize = IniIntS(s, L"MsgSize", 14, 8, 200);
        c.msgText = ParseHexColor(IniStrS(s, L"MsgTextColor", 16), c.msgText);
        c.msgOutline = IniIntS(s, L"MsgOutline", 1, 0, 2);
        c.msgOutlineC = ParseHexColor(IniStrS(s, L"MsgOutlineColor", 16), c.msgOutlineC);
        c.msgBg = ParseHexColor(IniStrS(s, L"MsgBgColor", 16), c.msgBg);
        c.msgOpacity = IniIntS(s, L"MsgOpacity", 100, 20, 100);
        c.msgDurSec = IniIntS(s, L"MsgDuration", 5, 0, 3600);
        {   // 鬧鐘：時間 (HH:MM:SS)、重複、星期 (7 個 0/1，依序是日 一 二 三 四 五 六)、開關、一次性鬧鐘的響鈴時刻
            int hms[3] = { c.alarmH, c.alarmM, c.alarmS };
            TmrParseInts(IniStrS(s, L"AlarmTime", 16), hms, 3);
            c.alarmH = std::max(0, std::min(23, hms[0]));
            c.alarmM = std::max(0, std::min(59, hms[1]));
            c.alarmS = std::max(0, std::min(59, hms[2]));
            c.alarmRepeat = IniIntS(s, L"AlarmRepeat", 0, 0, 1);
            std::wstring dy = IniStrS(s, L"AlarmDays", 16);
            if (dy.size() >= 7) {
                c.alarmDays = 0;
                for (int k = 0; k < 7; ++k) {
                    if (dy[(size_t)k] == L'1') c.alarmDays |= (1 << k);
                }
            }
            c.alarmOn = IniIntS(s, L"AlarmOn", 0, 0, 1) != 0;
            c.alarmAt = TmrStrToFt(IniStrS(s, L"AlarmAt", 32));
                c.alarmPreMin = IniIntS(s, L"AlarmPreMin", 0, 0, 1440);
        }
        for (int k = 0; k < 2; ++k) {   // 結束音效 (SoundFile ...) 與預先提醒音效 (PreSoundFile ...)
            TmrSnd& sn = c.snd[k];
            std::wstring p = (k == 0) ? L"" : L"Pre";
            sn.file = IniIntS(s, (p + L"SoundFile").c_str(), 1, 0, 1) != 0;
            sn.path = IniStrS(s, (p + L"SoundPath").c_str(), 1000);
            sn.tts = IniIntS(s, (p + L"Tts").c_str(), 0, 0, 1) != 0;
            if (TmrIniHasRaw(s, (p + L"TtsText").c_str())) sn.ttsText = IniStrS(s, (p + L"TtsText").c_str(), 200);
            sn.voice = IniStrS(s, (p + L"Voice").c_str(), 260);
            sn.rate = IniIntS(s, (p + L"Rate").c_str(), 0, -2, 5);
            sn.volume = IniIntS(s, (p + L"Volume").c_str(), 100, 0, 100);
            if (k == 0) sn.loop = IniIntS(s, L"Loop", 0, 0, 1) != 0;
        }
    }
}

static void TmrSaveAll(int i) {
    const TmrCfg& c = g_tmr[i];
    std::wstring s = TmrSec(i);
    SaveIntS(s, L"Enabled", c.enabled ? 1 : 0);
    SaveIntS(s, L"Locked", c.locked ? 1 : 0);
    SaveStringS(s, L"Name", c.name);
    SaveIntS(s, L"Mode", c.mode);
    SaveIntS(s, L"Duration", c.durSec);
    SaveIntS(s, L"RunMode", c.runMode);
    SaveIntS(s, L"RepeatMax", c.repeatMax);
    SaveIntS(s, L"NotifyEach", c.notifyEach ? 1 : 0);
    SaveIntS(s, L"PreAlert", c.preSec);
    SaveIntS(s, L"PreFlash", c.preFlash);
    SaveStringS(s, L"PreMessage", c.preMsg);
    SaveIntS(s, L"FontSize", c.fontPt);
    SaveIntS(s, L"BgTransparency", c.bgTransp);
    SaveIntS(s, L"Mini", c.mini ? 1 : 0);
    SaveStringS(s, L"Monitor", c.monitor);
    SaveIntS(s, L"X", c.x);
    SaveIntS(s, L"Y", c.y);
    SaveStringS(s, L"Message", c.msg);
    SaveIntS(s, L"MsgPos", c.msgPos);
    SaveStringS(s, L"MsgMonitor", c.msgMonitor);
    SaveIntS(s, L"MsgX", c.msgX);
    SaveIntS(s, L"MsgY", c.msgY);
    SaveStringS(s, L"MsgFont", c.msgFont);
    SaveIntS(s, L"MsgSize", c.msgSize);
    SaveStringS(s, L"MsgTextColor", HexColorText(c.msgText));
    SaveIntS(s, L"MsgOutline", c.msgOutline);
    SaveStringS(s, L"MsgOutlineColor", HexColorText(c.msgOutlineC));
    SaveStringS(s, L"MsgBgColor", HexColorText(c.msgBg));
    SaveIntS(s, L"MsgOpacity", c.msgOpacity);
    SaveIntS(s, L"MsgDuration", c.msgDurSec);
    {
        wchar_t tb[24], db[8];
        wsprintfW(tb, L"%02d:%02d:%02d", c.alarmH, c.alarmM, c.alarmS);
        for (int k = 0; k < 7; ++k) db[k] = (c.alarmDays & (1 << k)) ? L'1' : L'0';
        db[7] = 0;
        SaveStringS(s, L"AlarmTime", tb);
        SaveIntS(s, L"AlarmRepeat", c.alarmRepeat);
        SaveStringS(s, L"AlarmDays", db);
        SaveIntS(s, L"AlarmOn", c.alarmOn ? 1 : 0);
        SaveStringS(s, L"AlarmAt", TmrFtToStr(c.alarmAt));
        SaveIntS(s, L"AlarmPreMin", c.alarmPreMin);
    }
    for (int k = 0; k < 2; ++k) {
        const TmrSnd& sn = c.snd[k];
        std::wstring p = (k == 0) ? L"" : L"Pre";
        SaveIntS(s, (p + L"SoundFile").c_str(), sn.file ? 1 : 0);
        SaveStringS(s, (p + L"SoundPath").c_str(), sn.path);
        SaveIntS(s, (p + L"Tts").c_str(), sn.tts ? 1 : 0);
        SaveStringS(s, (p + L"TtsText").c_str(), sn.ttsText);
        SaveStringS(s, (p + L"Voice").c_str(), sn.voice);
        SaveIntS(s, (p + L"Rate").c_str(), sn.rate);
        SaveIntS(s, (p + L"Volume").c_str(), sn.volume);
        if (k == 0) SaveIntS(s, L"Loop", sn.loop ? 1 : 0);
    }
}

static void TmrSaveGeom(int i) {
    const TmrCfg& c = g_tmr[i];
    std::wstring s = TmrSec(i);
    SaveStringS(s, L"Monitor", c.monitor);
    SaveIntS(s, L"X", c.x);
    SaveIntS(s, L"Y", c.y);
    SaveStringS(s, L"MsgMonitor", c.msgMonitor);
    SaveIntS(s, L"MsgX", c.msgX);
    SaveIntS(s, L"MsgY", c.msgY);
}

// 設定檔裡還沒有的項目補上完整的預設值 (已經有的不動，保留使用者加的註解)
static void TmrSaveMissing() {
    if (!IniHasS(L"Settings", L"TimerMaster")) SaveInt(L"TimerMaster", g_tmrMaster ? 1 : 0);
    if (!IniHasS(L"Settings", L"TimerPresets")) SaveString(L"TimerPresets", g_tmrPresets);
    if (!IniHasS(L"Settings", L"TimerCount")) SaveInt(L"TimerCount", g_tmrCount);
    for (int i = 0; i < g_tmrCount; ++i) {
        if (!IniHasS(TmrSec(i), L"Enabled")) TmrSaveAll(i);
    }
}

// ---------------------------------------------------------------------------
//  位置 / DPI
// ---------------------------------------------------------------------------
static POINT TmrAbsPos(const std::wstring& mon, int x, int y) {
    RECT rc = MonitorRectByName(mon);   // 螢幕不見 (拔掉) 時退回主螢幕
    POINT p;
    p.x = std::max<LONG>(rc.left, std::min<LONG>(rc.left + x, rc.right - 60));
    p.y = std::max<LONG>(rc.top, std::min<LONG>(rc.top + y, rc.bottom - 30));
    return p;
}

static void TmrSavePosOf(HWND h, std::wstring& mon, int& x, int& y) {
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return;
    HMONITOR hm = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hm, (MONITORINFO*)&mi)) return;
    mon = mi.szDevice;
    x = (int)std::max<LONG>(0, wr.left - mi.rcMonitor.left);
    y = (int)std::max<LONG>(0, wr.top - mi.rcMonitor.top);
}

static int TmrDpi(HWND h) {
    static pfnGetDpiForWindow fn = (pfnGetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && h) {
        UINT d = fn(h);
        if (d) return (int)d;
    }
    return 96;
}

static void TmrRoundRect(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
    float d = r * 2.0f;
    if (d > w) d = w;
    if (d > h) d = h;
    if (d <= 0.5f) {
        p.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    p.AddArc(x, y, d, d, 180.0f, 90.0f);
    p.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    p.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    p.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    p.CloseFigure();
}

// ---------------------------------------------------------------------------
//  狀態判斷
// ---------------------------------------------------------------------------
// 微型化：設定開啟、計時中、沒有從選單恢復、沒有按住 Ctrl
// 計時中 (倒數 / 碼錶) 或鬧鐘開啟中
static bool TmrActive(int i) {
    return g_tmrRun[i].state == 1 || (g_tmr[i].mode == 2 && g_tmr[i].alarmOn && g_tmrRun[i].hwnd);
}

static bool TmrEffMini(int i) {
    const TmrCfg& c = g_tmr[i];
    const TmrRun& r = g_tmrRun[i];
    return c.mini && TmrActive(i) && !r.miniSuspended && !g_tmrCtrl && !r.ringing;   // 鬧鐘響了要能按停止，所以不微型化
}

static bool TmrAnyMini() {
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if (r.hwnd && g_tmr[i].mini && TmrActive(i) && !r.miniSuspended && !r.ringing) return true;
    }
    return false;
}

static void TmrApplyStyle(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!r.hwnd) return;
    LONG_PTR ex = GetWindowLongPtrW(r.hwnd, GWL_EXSTYLE);
    LONG_PTR want = ex;
    if (TmrEffMini(i) || r.passThrough) want |= WS_EX_TRANSPARENT;   // 微型化：整個視窗滑鼠穿透；鎖定位置：非圖示的地方穿透
    else want &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (want != ex) SetWindowLongPtrW(r.hwnd, GWL_EXSTYLE, want);
}

// ---------------------------------------------------------------------------
//  計時器視窗的繪製
// ---------------------------------------------------------------------------
static void CopyTextToClipboard(HWND owner, const std::wstring& text);

static std::wstring TmrLapLine(const std::wstring& label, LONGLONG total, LONGLONG delta) {
    return label + L"  " + TmrFmtCs(TmrQpcToCs(total)) + L"  (+" + TmrFmtCs(TmrQpcToCs(delta)) + L")";
}

static std::wstring TmrLapLabel(int no) {
    wchar_t nb[16];
    wsprintfW(nb, L" %d", no);
    return std::wstring(T(S_TMR_LAP)) + nb;
}

// 複製用的全部分段文字；暫停時最後再加上「最終」的時間，計時中不包含
// 最短 / 最長的分段 (「最終」也一起比較；至少 2 筆且長度不同才有)
static bool TmrLapExtremes(const TmrRun& r, size_t& mn, size_t& mx) {
    size_t cnt = 0;
    mn = mx = 0;
    for (size_t k = 0; k < r.laps.size(); ++k) {
        if (cnt == 0) {
            mn = mx = k;
        } else {
            if (r.laps[k].delta < r.laps[mn].delta) mn = k;
            if (r.laps[k].delta > r.laps[mx].delta) mx = k;
        }
        ++cnt;
    }
    return cnt >= 2 && r.laps[mn].delta != r.laps[mx].delta;
}

static std::wstring TmrLapEntryLabel(const TmrLap& l) {
    return l.isFinal ? std::wstring(T(S_TMR_LAP_FINAL)) : TmrLapLabel(l.no);
}

// 複製用的全部分段文字：最短 / 最長的分段後面加上文字；正計時停止時最後一筆是「最終」
static std::wstring TmrLapsText(int i) {
    const TmrRun& r = g_tmrRun[i];
    size_t mn = 0, mx = 0;
    bool mark = TmrLapExtremes(r, mn, mx);
    std::wstring s;
    for (size_t k = 0; k < r.laps.size(); ++k) {
        std::wstring line = TmrLapLine(TmrLapEntryLabel(r.laps[k]), r.laps[k].total, r.laps[k].delta);
        if (mark && k == mn) line += std::wstring(L"  ") + T(S_TMR_LAP_SHORT);
        else if (mark && k == mx) line += std::wstring(L"  ") + T(S_TMR_LAP_LONG);
        s += line + L"\r\n";
    }
    return s;
}

static void TmrRender(int i, bool force) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (!r.hwnd || !ImgEnsureGdip()) return;
    const bool cd = (c.mode == 0);
    const bool sw = (c.mode == 1);   // 正計時 (碼錶)
    const bool al = (c.mode == 2);   // 鬧鐘
    const bool mini = TmrEffMini(i);
    int dpi = TmrDpi(r.hwnd);

    std::wstring timeStr, leftStr;
    double alRemSec = -1.0;   // 鬧鐘：距離下一次響鈴的秒數 (OFF 時為 -1)
    if (al) {
        LONGLONG nowL = TmrLocalNow();
        LONGLONG tgt = c.alarmOn ? r.nextFire : 0;
        if (tgt <= 0) tgt = TmrAlarmNext(c, nowL);   // OFF 時：依設定算出「如果開啟，下一次會在多久後響」
        if (tgt > 0) alRemSec = (double)(tgt - nowL) / 10000000.0;
        long long remInt = (alRemSec >= 0.0) ? (long long)ceil(alRemSec) : -1;
        wchar_t hb[32];
        if (mini && remInt >= 0) {   // 微型化：只顯示剩餘時間
            wsprintfW(hb, L"%02d:%02d:%02d", (int)(remInt / 3600), (int)(remInt / 60 % 60), (int)(remInt % 60));
            timeStr = hb;
        } else {                     // 平常：顯示響鈴時間，後面是「剩 hh:mm:ss」(OFF 時不顯示)
            wsprintfW(hb, L"%02d:%02d:%02d", c.alarmH, c.alarmM, c.alarmS);
            timeStr = hb;
            if (remInt >= 0) {
                wsprintfW(hb, L"%02d:%02d:%02d", (int)(remInt / 3600), (int)(remInt / 60 % 60), (int)(remInt % 60));
                leftStr = std::wstring(T(S_TMR_ALARM_LEFT)) + L" " + hb;
            }
        }
    } else {
        timeStr = TmrFmtCs(TmrCs(i));
    }
    // [名稱][-] 或 [+]；倒數有重複次數上限時，後面再加上 [N]：未開始 = 重複次數，開始後 = 還剩幾輪 (不含目前這一輪)，最後一輪 = 0
    std::wstring nameStr, cntStr;   // [名稱] 與 [N]；中間是用繪製的模式圖示 (沙漏 = 倒計時、碼錶 = 正計時、鬧鐘)
    if (!mini) {
        if (!c.name.empty()) nameStr = L"[" + c.name + L"]";
        if (cd && c.runMode == 1 && c.repeatMax > 0) {
            int n = r.done ? 0 : (r.state == 0 ? c.repeatMax : std::max(0, c.repeatMax - r.cycles - 1));
            wchar_t nb[16];
            wsprintfW(nb, L"[%d]", n);
            cntStr = nb;
        }
    }
    // 時間文字的顏色：全部結束後提示中 = 紅、預先提醒範圍內 = 橘 (最後 3 秒紅白閃爍)、暫停 = 灰。
    // 週期性的每一個週期都套用同樣的規則
    unsigned argb = 0xFFFFFFFFu;
    if (r.done || r.ringing) {   // 倒數全部結束 / 鬧鐘響了：維持紅色，直到按開始 / 停止
        argb = 0xFFFF5050u;
    } else if (al) {
        if (!c.alarmOn) {
            argb = 0xFF909090u;   // OFF：灰色
        } else if (c.alarmPreMin > 0 && alRemSec >= 0.0 && alRemSec <= (double)c.alarmPreMin * 60.0) {
            argb = 0xFFFFA500u;
            if (c.preFlash > 0 && alRemSec <= (double)c.preFlash && (((int)(alRemSec * 4.0)) % 2) == 0) argb = 0xFFFF4040u;
        }
    } else if (cd && r.state == 1 && c.preSec > 0) {
        double remSec = (double)(TmrTotal(i) - TmrElapsed(i)) / g_qpcFreq;
        if (remSec <= (double)c.preSec) {
            argb = 0xFFFFA500u;
            if (c.preFlash > 0 && remSec <= (double)c.preFlash && remSec >= 0.0 && (((int)(remSec * 4.0)) % 2) == 0) argb = 0xFFFF4040u;
        }
    } else if (r.state == 2) {
        argb = 0xFFBBBBBBu;
    }
    // 碼錶的分段：一次顯示 10 筆，超過時滑鼠移到分段上會出現捲軸，用滑鼠滾輪上下捲動；右下角的複製按鈕複製全部分段
    std::vector<std::wstring> lapLines;
    std::vector<int> lapKind;   // 0 = 一般、1 = 最短 (綠色)、2 = 最長 (紅色)
    size_t lapTotal = r.laps.size();
    int lapFirst = 0;
    size_t minIdx = 0, maxIdx = 0;
    bool lapColor = false;
    if (!mini && sw) lapColor = TmrLapExtremes(r, minIdx, maxIdx);
    if (!mini && sw && lapTotal > 0) {
        int maxS = lapTotal > 10 ? (int)lapTotal - 10 : 0;
        r.lapScroll = std::max(0, std::min(maxS, r.lapScroll));
        lapFirst = r.lapScroll;
        size_t to = std::min(lapTotal, (size_t)lapFirst + 10);
        for (size_t k = (size_t)lapFirst; k < to; ++k) {
            lapLines.push_back(TmrLapLine(TmrLapEntryLabel(r.laps[k]), r.laps[k].total, r.laps[k].delta));
            lapKind.push_back(!lapColor ? 0 : (k == minIdx ? 1 : (k == maxIdx ? 2 : 0)));
        }
    }
    const bool hasCopy = !lapLines.empty();
    const bool showBar = hasCopy && lapTotal > 10 && r.lapHover;
    // 按鈕：開始 / 暫停、停止、(碼錶) Lap、設定
    int ids[4];
    int rowBtn = 0;
    if (!mini) {
        if (al) {                         // 鬧鐘：開關 (鈴鐺)、停止、設定
            ids[rowBtn++] = 8;
            ids[rowBtn++] = 2;
            ids[rowBtn++] = 4;
        } else {                          // 倒數：開始 / 暫停、停止；正計時：開始 / 停止、分段 / 重置
            ids[rowBtn++] = 1;
            ids[rowBtn++] = cd ? 2 : 3;
            ids[rowBtn++] = 4;
        }
    }
    std::wstring sig = nameStr + L"|" + cntStr + L"|" + timeStr + L"|" + leftStr + L"|";
    for (size_t k = 0; k < lapLines.size(); ++k) sig += lapLines[k] + (lapKind[k] == 1 ? L"\x01\n" : (lapKind[k] == 2 ? L"\x02\n" : L"\n"));
    wchar_t pb[160];
    wsprintfW(pb, L"|%d|%d|%d|%d|%d|%d|%u|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d", dpi, c.fontPt, mini ? 1 : 0, r.state, r.hot, r.down, argb, r.alarm ? 1 : 0, rowBtn, hasCopy ? 1 : 0, lapFirst, showBar ? 1 : 0, r.copiedUntil ? 1 : 0, (c.alarmOn && al) ? 1 : 0, r.ringing ? 1 : 0, c.mode, c.bgTransp);
    sig += pb;
    if (!force && !r.posDirty && sig == r.lastSig) return;
    r.lastSig = sig;

    float s = (float)dpi / 96.0f;
    int fontPx = std::max(9, MulDiv(c.fontPt, dpi, 72));
    Gdiplus::FontFamily ffUser(c.msgFont.c_str());   // 「字型」設定：套用到整個計時器視窗的文字 (找不到時用 Segoe UI)
    Gdiplus::FontFamily ffDef(L"Segoe UI");
    const Gdiplus::FontFamily* ffp = (ffUser.GetLastStatus() == Gdiplus::Ok) ? &ffUser : &ffDef;
    const int boldStyle = ffp->IsStyleAvailable(Gdiplus::FontStyleBold) ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
    Gdiplus::Font font(ffp, (Gdiplus::REAL)fontPx, boldStyle, Gdiplus::UnitPixel);
    Gdiplus::Font lapFont(ffp, (Gdiplus::REAL)std::max(8, fontPx * 3 / 4), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
    fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces | Gdiplus::StringFormatFlagsNoWrap);

    Gdiplus::Bitmap mb(1, 1, PixelFormat32bppARGB);
    Gdiplus::Graphics mg(&mb);
    mg.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    auto measure = [&](const std::wstring& t, const Gdiplus::Font& f) -> float {
        if (t.empty()) return 0.0f;
        Gdiplus::RectF rc;
        mg.MeasureString(t.c_str(), (INT)t.size(), &f, Gdiplus::PointF(0.0f, 0.0f), &fmt, &rc);
        return rc.Width;
    };
    float lineH = font.GetHeight(&mg);
    float smallH = lapFont.GetHeight(&mg);
    // 數字沒有下伸部，字型的行高上方留白比下方多：用實際字形的上下邊界，讓文字在視窗中上下置中
    float inkShift = 0.0f;
    {
        Gdiplus::GraphicsPath ip;
        ip.AddString(L"0", 1, ffp, boldStyle, (Gdiplus::REAL)fontPx, Gdiplus::PointF(0.0f, 0.0f), &fmt);
        Gdiplus::RectF ib;
        ip.GetBounds(&ib);
        if (ib.Height > 1.0f) inkShift = (ib.Y - (lineH - (ib.Y + ib.Height))) / 2.0f;
    }
    // 數字用固定寬度的欄位：時間變動時版面不會左右晃動
    float cellW = 0.0f;
    for (wchar_t d = L'0'; d <= L'9'; ++d) cellW = std::max(cellW, measure(std::wstring(1, d), font));
    float colonW = measure(L":", font), dotW = measure(L".", font);
    float timeW = 0.0f;
    for (size_t k = 0; k < timeStr.size(); ++k) {
        wchar_t ch = timeStr[k];
        timeW += (ch >= L'0' && ch <= L'9') ? cellW : (ch == L':' ? colonW : dotW);
    }

    float pad = (mini ? 4.0f : 6.0f) * s, gap = 8.0f * s, bgap = 4.0f * s;
    float btn = (float)fontPx * 1.15f;
    float cb = smallH;   // 複製按鈕的大小
    float icS = (float)fontPx * 1.0f;   // 模式圖示的大小 (圖案放在這個方框的 6% ~ 94% 之內，上下置中，和文字、數字對齊)
    float nameW = measure(nameStr, font), cntW = measure(cntStr, font);
    float tagW = 0.0f;
    if (!mini) tagW = (nameW > 0.0f ? nameW + 3.0f * s : 0.0f) + icS + (cntW > 0.0f ? 3.0f * s + cntW : 0.0f);
    float xTime = pad + (tagW > 0.0f ? tagW + gap * 0.6f : 0.0f);
    float leftW = measure(leftStr, lapFont);   // 鬧鐘：時間後面的「剩 hh:mm:ss」
    float afterW = leftW > 0.0f ? gap * 0.6f + leftW : 0.0f;
    float width = xTime + timeW + afterW + pad;
    float btnX0 = xTime + timeW + afterW + gap;
    if (rowBtn > 0) width = btnX0 + rowBtn * btn + (rowBtn - 1) * bgap + pad;
    float lapW = 0.0f;
    for (size_t k = 0; k < lapLines.size(); ++k) lapW = std::max(lapW, measure(lapLines[k], lapFont) + pad * 2.0f);
    if (hasCopy) {   // 寬度也考慮最新一筆 (編號最大、最長)，捲動時視窗寬度不會跳動
        lapW = std::max(lapW, measure(TmrLapLine(TmrLapEntryLabel(r.laps.back()), r.laps.back().total, r.laps.back().delta), lapFont) + pad * 2.0f);
        lapW += cb + pad;   // 右下角留出複製按鈕 (與捲軸) 的位置
    }
    width = std::max(width, lapW);
    float rowH = std::max(lineH, rowBtn > 0 ? btn : 0.0f);
    float height = pad + rowH + pad;
    if (!lapLines.empty()) height += smallH * (float)lapLines.size() + pad * 0.5f;
    int W = (int)ceilf(width), H = (int)ceilf(height);
    if (hasCopy) {
        r.lapRect.left = 0;
        r.lapRect.top = (LONG)floorf(pad + rowH + pad * 0.5f);
        r.lapRect.right = W;
        r.lapRect.bottom = H;
    } else {
        ZeroMemory(&r.lapRect, sizeof(r.lapRect));
    }

    HDC screen = GetDC(NULL);
    void* bits = NULL;
    HBITMAP dib = CreateDib32(screen, W, H, &bits);
    if (!dib) {
        ReleaseDC(NULL, screen);
        return;
    }
    ZeroMemory(bits, (size_t)W * (size_t)H * 4);
    r.nbtn = rowBtn + (hasCopy ? 1 : 0);
    ZeroMemory(&r.sbTrack, sizeof(r.sbTrack));
    ZeroMemory(&r.sbThumb, sizeof(r.sbThumb));
    {
        Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        // 半透明深色背景
        {
            Gdiplus::GraphicsPath bgp;
            TmrRoundRect(bgp, 0.0f, 0.0f, (float)W, (float)H, 8.0f * s);
            int bgA = 255 * (100 - std::max(0, std::min(100, c.bgTransp))) / 100;   // 背景透明度
            if (mini) bgA = bgA * 2 / 3;
            Gdiplus::SolidBrush bg(Gdiplus::Color((BYTE)bgA, 30, 30, 30));
            g.FillPath(&bg, &bgp);
        }
        float ty = pad + (rowH - lineH) / 2.0f - inkShift;
        if (!mini) {   // [名稱]、模式圖示、[N]
            Gdiplus::Color gray(255, 190, 190, 190);
            Gdiplus::SolidBrush tb(gray);
            float x = pad;
            if (nameW > 0.0f) {
                g.DrawString(nameStr.c_str(), (INT)nameStr.size(), &font, Gdiplus::PointF(x, ty), &fmt, &tb);
                x += nameW + 3.0f * s;
            }
            float iy0 = pad + (rowH - icS) / 2.0f - icS * 0.06f;
            Gdiplus::Pen ip(gray, std::max(1.2f, icS * 0.075f));
            if (cd) {          // 沙漏：上下橫桿 + 圓弧形的玻璃，上半部的沙多、下半部只有一小堆
                float Lb = x + icS * 0.14f, Rb = x + icS * 0.86f, Lg = x + icS * 0.24f, Rg = x + icS * 0.76f, M0 = x + icS * 0.5f;
                float yT = iy0 + icS * 0.06f, yB = iy0 + icS * 0.94f, barH = icS * 0.03f, mid = iy0 + icS * 0.5f, wv = icS * 0.045f;
                g.FillRectangle(&tb, Lb, yT, Rb - Lb, barH);
                g.FillRectangle(&tb, Lb, yB - barH, Rb - Lb, barH);
                float gt = yT + barH, gb = yB - barH;
                Gdiplus::GraphicsPath topP, botP;
                topP.AddBezier(Lg, gt, Lg, mid - icS * 0.16f, M0 - wv, mid - icS * 0.12f, M0 - wv, mid);
                topP.AddLine(M0 - wv, mid, M0 + wv, mid);
                topP.AddBezier(M0 + wv, mid, M0 + wv, mid - icS * 0.12f, Rg, mid - icS * 0.16f, Rg, gt);
                topP.CloseFigure();
                botP.AddBezier(M0 - wv, mid, M0 - wv, mid + icS * 0.12f, Lg, mid + icS * 0.16f, Lg, gb);
                botP.AddLine(Lg, gb, Rg, gb);
                botP.AddBezier(Rg, gb, Rg, mid + icS * 0.16f, M0 + wv, mid + icS * 0.12f, M0 + wv, mid);
                botP.CloseFigure();
                g.SetClip(Gdiplus::RectF(x, iy0 + icS * 0.26f, icS, icS * 0.24f), Gdiplus::CombineModeReplace);   // 上半部：下面一大段是沙
                g.FillPath(&tb, &topP);
                g.ResetClip();
                const float pileH = icS * 0.12f, pileW = icS * 0.14f;   // 沙堆高度 / 半寬 (原本 0.17 / 0.2)
								Gdiplus::PointF pile[3] = { Gdiplus::PointF(M0, gb - pileH), Gdiplus::PointF(M0 + pileW, gb), Gdiplus::PointF(M0 - pileW, gb) };
                g.FillPolygon(&tb, pile, 3);   // 下半部：底部一小堆沙 (小三角形)
                g.DrawPath(&ip, &topP);
                g.DrawPath(&ip, &botP);
                Gdiplus::Pen sp(gray, std::max(1.0f, icS * 0.04f));
                g.DrawLine(&sp, M0, mid, M0, gb - pileH);   // 往下流的細沙
            } else if (sw) {   // 碼錶 (圈的大小與鬧鐘相同)
                float cx = x + icS * 0.5f, cy = iy0 + icS * 0.6f, rr = icS * 0.34f;
                g.DrawEllipse(&ip, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
                g.FillRectangle(&tb, cx - icS * 0.08f, iy0 + icS * 0.06f, icS * 0.16f, icS * 0.11f);
                g.DrawLine(&ip, cx, cy, cx + rr * 0.6f, cy - rr * 0.6f);
            } else {           // 鬧鐘：圈 + 兩個鈴 + 兩隻腳 (參考鬧鐘 emoji)
                float cx = x + icS * 0.5f, cy = iy0 + icS * 0.56f, rr = icS * 0.34f;
                g.DrawEllipse(&ip, cx - rr, cy - rr, rr * 2.0f, rr * 2.0f);
                g.DrawLine(&ip, cx, cy, cx, cy - rr * 0.65f);
                g.DrawLine(&ip, cx, cy, cx + rr * 0.45f, cy);
                g.FillEllipse(&tb, x + icS * 0.04f, iy0 + icS * 0.06f, icS * 0.27f, icS * 0.22f);    // 左鈴
                g.FillEllipse(&tb, x + icS * 0.69f, iy0 + icS * 0.06f, icS * 0.27f, icS * 0.22f);    // 右鈴
                g.DrawLine(&ip, cx - rr * 0.62f, cy + rr * 0.8f, cx - rr * 0.9f, cy + rr * 1.14f);   // 左腳
                g.DrawLine(&ip, cx + rr * 0.62f, cy + rr * 0.8f, cx + rr * 0.9f, cy + rr * 1.14f);   // 右腳
            }
            x += icS;
            if (cntW > 0.0f) g.DrawString(cntStr.c_str(), (INT)cntStr.size(), &font, Gdiplus::PointF(x + 3.0f * s, ty), &fmt, &tb);
        }
        {
            Gdiplus::SolidBrush tb((Gdiplus::ARGB)argb);
            float x = xTime;
            for (size_t k = 0; k < timeStr.size(); ++k) {
                wchar_t ch = timeStr[k];
                bool dig = (ch >= L'0' && ch <= L'9');
                float adv = dig ? cellW : (ch == L':' ? colonW : dotW);
                float gw = dig ? measure(std::wstring(1, ch), font) : adv;
                g.DrawString(&ch, 1, &font, Gdiplus::PointF(x + (adv - gw) / 2.0f, ty), &fmt, &tb);
                x += adv;
            }
        }
        if (!leftStr.empty()) {
            Gdiplus::SolidBrush lsb(Gdiplus::Color(255, 175, 175, 175));
            g.DrawString(leftStr.c_str(), (INT)leftStr.size(), &lapFont, Gdiplus::PointF(xTime + timeW + gap * 0.6f, ty + (lineH - smallH) / 2.0f), &fmt, &lsb);
        }
        // 向量繪製的圖示按鈕 (不使用 emoji / 字型符號，不同系統字型下外觀一致)
        for (int k = 0; k < r.nbtn; ++k) {
            bool isCopy = (k >= rowBtn);
            int id = isCopy ? 5 : ids[k];
            float a = isCopy ? cb : btn;
            float bx = isCopy ? (width - pad - cb) : (btnX0 + (float)k * (btn + bgap));
            float by = isCopy ? (height - pad - cb) : (pad + (rowH - btn) / 2.0f);
            r.btnId[k] = id;
            r.btn[k].left = (LONG)floorf(bx);
            r.btn[k].top = (LONG)floorf(by);
            r.btn[k].right = (LONG)ceilf(bx + a);
            r.btn[k].bottom = (LONG)ceilf(by + a);
            const bool inactive = (id == 3 && r.state == 0) || (id == 2 && al && !r.ringing);   // 正計時尚未開始：分段不作用；鬧鐘沒有響：停止不作用 (變淡)
            if (r.hot == id && !inactive) {
                Gdiplus::GraphicsPath hp;
                TmrRoundRect(hp, bx, by, a, a, 4.0f * s);
                Gdiplus::SolidBrush hb(Gdiplus::Color(r.down == id ? 110 : 55, 255, 255, 255));
                g.FillPath(&hb, &hp);
            }
            Gdiplus::SolidBrush ib(Gdiplus::Color(inactive ? 90 : (r.hot == id ? 255 : 225), 255, 255, 255));
            float ix = bx, iy = by;
            if (id == 1) {
                if (r.state == 1) {          // 倒計時 / 正計時、計時中：顯示「暫停」圖示
                    g.FillRectangle(&ib, ix + a * 0.27f, iy + a * 0.2f, a * 0.17f, a * 0.6f);
                    g.FillRectangle(&ib, ix + a * 0.56f, iy + a * 0.2f, a * 0.17f, a * 0.6f);
                } else {              // 停止 / 暫停中：顯示「開始」圖示
                    Gdiplus::PointF pts[3] = { Gdiplus::PointF(ix + a * 0.32f, iy + a * 0.18f), Gdiplus::PointF(ix + a * 0.32f, iy + a * 0.82f), Gdiplus::PointF(ix + a * 0.8f, iy + a * 0.5f) };
                    g.FillPolygon(&ib, pts, 3);
                }
            } else if (id == 2 && al) {   // 鬧鐘的停止：方塊
                g.FillRectangle(&ib, ix + a * 0.27f, iy + a * 0.27f, a * 0.46f, a * 0.46f);
            } else if ((id == 3 && r.state == 2) || (id == 2 && cd)) {   // 重置 (圓形箭頭)：倒計時永遠是重置；正計時停止後
                float rcx = ix + a * 0.5f, rcy = iy + a * 0.52f, rr = a * 0.26f;
                Gdiplus::Pen rp(Gdiplus::Color(r.hot == id ? 255 : 225, 255, 255, 255), std::max(1.5f, a * 0.1f));
                g.DrawArc(&rp, rcx - rr, rcy - rr, rr * 2.0f, rr * 2.0f, -45.0f, 270.0f);
                const float k707 = 0.70710678f;   // 弧線終點 (225 度) 的位置與往前的方向
                float ex = rcx - k707 * rr, ey = rcy - k707 * rr;
                float tx = k707, ty = -k707, nx = k707, ny = k707, hl = a * 0.22f, hw = a * 0.15f;
                Gdiplus::PointF pts[3] = { Gdiplus::PointF(ex + tx * hl, ey + ty * hl), Gdiplus::PointF(ex + nx * hw, ey + ny * hw), Gdiplus::PointF(ex - nx * hw, ey - ny * hw) };
                g.FillPolygon(&ib, pts, 3);
            } else if (id == 3) {     // 正計時、未開始 / 計時中：分段 (旗子)
                g.FillRectangle(&ib, ix + a * 0.28f, iy + a * 0.16f, a * 0.08f, a * 0.68f);
                Gdiplus::PointF pts[3] = { Gdiplus::PointF(ix + a * 0.36f, iy + a * 0.18f), Gdiplus::PointF(ix + a * 0.78f, iy + a * 0.34f), Gdiplus::PointF(ix + a * 0.36f, iy + a * 0.5f) };
                g.FillPolygon(&ib, pts, 3);
            } else if (id == 5) {     // 複製：兩張重疊的紙
                Gdiplus::Pen pen(Gdiplus::Color(r.hot == id ? 255 : 225, 255, 255, 255), std::max(1.0f, a * 0.09f));
                g.DrawRectangle(&pen, ix + a * 0.18f, iy + a * 0.12f, a * 0.42f, a * 0.52f);
                g.FillRectangle(&ib, ix + a * 0.38f, iy + a * 0.34f, a * 0.44f, a * 0.54f);
            } else if (id == 8) {     // 鬧鐘開關：鈴鐺，綠色 = ON、紅色 = OFF
                Gdiplus::SolidBrush& bb = ib;   // 白色鈴鐺；OFF 時加上一條從右上到左下的斜線
                Gdiplus::GraphicsPath bp;
                bp.AddArc(ix + a * 0.26f, iy + a * 0.14f, a * 0.48f, a * 0.5f, 180.0f, 180.0f);
                bp.AddLine(ix + a * 0.74f, iy + a * 0.39f, ix + a * 0.84f, iy + a * 0.72f);
                bp.AddLine(ix + a * 0.84f, iy + a * 0.72f, ix + a * 0.16f, iy + a * 0.72f);
                bp.CloseFigure();
                g.FillPath(&bb, &bp);
                g.FillEllipse(&bb, ix + a * 0.42f, iy + a * 0.75f, a * 0.16f, a * 0.14f);   // 鈴舌
                g.FillEllipse(&bb, ix + a * 0.45f, iy + a * 0.06f, a * 0.1f, a * 0.1f);      // 頂端的圓點
                if (!c.alarmOn) {   // 先畫一條較粗的深色線，斜線才不會和鈴鐺糊在一起
                    Gdiplus::Pen sp1(Gdiplus::Color(255, 30, 30, 30), std::max(3.0f, a * 0.2f));
                    Gdiplus::Pen sp2(Gdiplus::Color(255, 255, 255, 255), std::max(1.5f, a * 0.09f));
                    g.DrawLine(&sp1, ix + a * 0.88f, iy + a * 0.1f, ix + a * 0.12f, iy + a * 0.9f);
                    g.DrawLine(&sp2, ix + a * 0.88f, iy + a * 0.1f, ix + a * 0.12f, iy + a * 0.9f);
                }
            } else {                  // 設定：齒輪
                const int N = 32;
                Gdiplus::PointF gp[N];
                float cx = ix + a * 0.5f, cy = iy + a * 0.5f, ro = a * 0.36f, ri = a * 0.26f;
                for (int q = 0; q < N; ++q) {
                    float ang = (float)q * 6.2831853f / (float)N;
                    float rad = (((q / 2) % 2) == 0) ? ro : ri;
                    gp[q] = Gdiplus::PointF(cx + rad * cosf(ang), cy + rad * sinf(ang));
                }
                Gdiplus::GraphicsPath path;
                path.AddPolygon(gp, N);
                path.AddEllipse(cx - a * 0.11f, cy - a * 0.11f, a * 0.22f, a * 0.22f);   // 中間的孔 (預設的填滿模式會挖空)
                g.FillPath(&ib, &path);
            }
        }
        if (!lapLines.empty()) {
            Gdiplus::SolidBrush lb(Gdiplus::Color(255, 205, 205, 205));
            Gdiplus::SolidBrush lbGreen(Gdiplus::Color(255, 110, 230, 110));   // 最短的分段
            Gdiplus::SolidBrush lbRed(Gdiplus::Color(255, 255, 90, 90));       // 最長的分段
            float ly = pad + rowH + pad * 0.5f;
            for (size_t k = 0; k < lapLines.size(); ++k) {
                const Gdiplus::Brush* br = (lapKind[k] == 1) ? (const Gdiplus::Brush*)&lbGreen : (lapKind[k] == 2 ? (const Gdiplus::Brush*)&lbRed : (const Gdiplus::Brush*)&lb);
                g.DrawString(lapLines[k].c_str(), (INT)lapLines[k].size(), &lapFont, Gdiplus::PointF(pad, ly), &fmt, br);
                ly += smallH;
            }
        }
        if (showBar) {   // 捲軸 (在複製按鈕上方)
            float sbw = std::max(5.0f, 6.0f * s);
            float sx = width - pad - cb / 2.0f - sbw / 2.0f;
            float ty0 = pad + rowH + pad * 0.5f, ty1 = height - pad - cb - 3.0f * s;
            float th = ty1 - ty0;
            if (th > 12.0f) {
                Gdiplus::GraphicsPath tp;
                TmrRoundRect(tp, sx, ty0, sbw, th, sbw / 2.0f);
                Gdiplus::SolidBrush trb(Gdiplus::Color(70, 255, 255, 255));
                g.FillPath(&trb, &tp);
                float thumbH = std::max(8.0f * s, th * 10.0f / (float)lapTotal);
                float maxS = (float)(lapTotal - 10);
                float thumbY = ty0 + (th - thumbH) * (float)lapFirst / maxS;
                Gdiplus::GraphicsPath thp;
                TmrRoundRect(thp, sx, thumbY, sbw, thumbH, sbw / 2.0f);
                Gdiplus::SolidBrush thb(Gdiplus::Color(200, 255, 255, 255));
                g.FillPath(&thb, &thp);
                r.sbTrack.left = (LONG)floorf(sx);
                r.sbTrack.top = (LONG)floorf(ty0);
                r.sbTrack.right = (LONG)ceilf(sx + sbw);
                r.sbTrack.bottom = (LONG)ceilf(ty0 + th);
                r.sbThumb.left = r.sbTrack.left;
                r.sbThumb.top = (LONG)floorf(thumbY);
                r.sbThumb.right = r.sbTrack.right;
                r.sbThumb.bottom = (LONG)ceilf(thumbY + thumbH);
            }
        }
        if (hasCopy && r.copiedUntil) {   // 按下複製後，在複製按鈕旁短暫顯示「已複製」
            std::wstring ct = T(S_TMR_LAP_COPIED);
            float cw = measure(ct, lapFont);
            float pw = cw + 8.0f * s;
            float px = width - pad - cb - 4.0f * s - pw;
            float py = height - pad - cb;
            Gdiplus::GraphicsPath pp;
            TmrRoundRect(pp, px, py, pw, cb, 4.0f * s);
            Gdiplus::SolidBrush pbg(Gdiplus::Color(240, 35, 85, 50));
            g.FillPath(&pbg, &pp);
            Gdiplus::SolidBrush ptx(Gdiplus::Color(255, 170, 255, 170));
            g.DrawString(ct.c_str(), (INT)ct.size(), &lapFont, Gdiplus::PointF(px + 4.0f * s, py), &fmt, &ptx);
        }
        g.Flush(Gdiplus::FlushIntentionSync);
    }
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, dib);
    POINT ptSrc;
    ptSrc.x = 0;
    ptSrc.y = 0;
    SIZE size;
    size.cx = W;
    size.cy = H;
    POINT ptDst;
    POINT* pDst = NULL;
    if (r.posDirty) {
        ptDst = TmrAbsPos(c.monitor, c.x, c.y);
        pDst = &ptDst;
        r.posDirty = false;
    }
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(r.hwnd, screen, pDst, &size, mem, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(dib);
    ReleaseDC(NULL, screen);
}

static int TmrHit(int i, int px, int py) {
    const TmrRun& r = g_tmrRun[i];
    POINT p;
    p.x = px;
    p.y = py;
    for (int k = 0; k < r.nbtn; ++k) {
        if (PtInRect(&r.btn[k], p)) return r.btnId[k];
    }
    return 0;
}

// ---------------------------------------------------------------------------
//  結束通知 (訊息)：獨立的置頂視窗，預設跟隨計時器視窗下方，也可以放在自訂的螢幕位置
// ---------------------------------------------------------------------------
static void TmrStopAlarm(int i);

static std::wstring TmrMsgText(int i) {
    std::wstring t = (g_tmrRun[i].msgKind == 1) ? g_tmr[i].preMsg : g_tmr[i].msg;   // 預先提醒 / 結束通知各自的訊息
    while (!t.empty() && (t.back() == L' ' || t.back() == L'\r' || t.back() == L'\n')) t.pop_back();
    size_t k = 0;
    while (k < t.size() && t[k] == L' ') ++k;
    return t.substr(k);
}

static void TmrPlaceMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (!r.msgHwnd) return;
    RECT mr;
    if (!GetWindowRect(r.msgHwnd, &mr)) return;
    int w = mr.right - mr.left, h = mr.bottom - mr.top;
    POINT p;
    if (c.msgPos == 2) {
        p = TmrAbsPos(c.msgMonitor, c.msgX, c.msgY);
    } else {   // 跟隨計時器視窗：0 = 下方、1 = 右方
        bool right = (c.msgPos == 1);
        int dpi = TmrDpi(r.msgHwnd);
        int gapPx = MulDiv(2, dpi, 96);
        RECT tr;
        bool haveT = (r.hwnd != NULL) && GetWindowRect(r.hwnd, &tr);
        if (haveT) {
            p.x = right ? tr.right + gapPx : tr.left;
            p.y = right ? tr.top : tr.bottom + gapPx;
        } else {   // 計時器視窗不存在 (例如只是測試)：放在預設位置的旁邊
            POINT b = TmrAbsPos(c.monitor, c.x, c.y);
            p.x = b.x + (right ? MulDiv(160, dpi, 96) : 0);
            p.y = b.y + (right ? 0 : MulDiv(40, dpi, 96));
        }
        POINT q = p;
        HMONITOR hm = MonitorFromPoint(q, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(hm, &mi)) {
            if (right && haveT && p.x + w > mi.rcMonitor.right) p.x = tr.left - w - gapPx;   // 右方放不下：改放在計時器視窗左方
            if (p.x + w > mi.rcMonitor.right) p.x = mi.rcMonitor.right - w;
            if (p.x < mi.rcMonitor.left) p.x = mi.rcMonitor.left;
            if (!right && haveT && p.y + h > mi.rcMonitor.bottom) p.y = tr.top - h - gapPx;   // 下方放不下：改放在計時器視窗上方
            if (p.y + h > mi.rcMonitor.bottom) p.y = mi.rcMonitor.bottom - h;
            if (p.y < mi.rcMonitor.top) p.y = mi.rcMonitor.top;
        }
    }
    SetWindowPos(r.msgHwnd, HWND_TOPMOST, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

static void TmrRenderMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (!r.msgHwnd || !ImgEnsureGdip()) return;
    std::wstring text = TmrMsgText(i);
    if (text.empty()) return;
    int dpi = TmrDpi(r.msgHwnd);
    int fontPx = std::max(10, MulDiv(c.msgSize, dpi, 72));
    Gdiplus::FontFamily* ff = new Gdiplus::FontFamily(c.msgFont.c_str());
    if (ff->GetLastStatus() != Gdiplus::Ok) {
        delete ff;
        ff = new Gdiplus::FontFamily(L"Segoe UI");
    }
    int style = ff->IsStyleAvailable(Gdiplus::FontStyleBold) ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
    Gdiplus::StringFormat fmt(Gdiplus::StringFormat::GenericTypographic());
    fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces | Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::GraphicsPath path;
    path.AddString(text.c_str(), (INT)text.size(), ff, style, (Gdiplus::REAL)fontPx, Gdiplus::PointF(0.0f, 0.0f), &fmt);
    delete ff;
    Gdiplus::RectF tb;
    path.GetBounds(&tb);
    float ol = (c.msgOutline == 0) ? 0.0f : (c.msgOutline == 1 ? std::max(1.0f, fontPx / 16.0f) : std::max(2.0f, fontPx / 8.0f));
    float pad = fontPx * 0.45f + ol;
    int W = (int)ceilf(tb.Width + pad * 2.0f), H = (int)ceilf(tb.Height + pad * 2.0f);
    if (W < 8) W = 8;
    if (H < 8) H = 8;
    Gdiplus::Matrix mx;
    mx.Translate(pad - tb.X, pad - tb.Y);
    path.Transform(&mx);

    HDC screen = GetDC(NULL);
    void* bits = NULL;
    HBITMAP dib = CreateDib32(screen, W, H, &bits);
    if (!dib) {
        ReleaseDC(NULL, screen);
        return;
    }
    ZeroMemory(bits, (size_t)W * (size_t)H * 4);
    {
        Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics g(&bmp);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        Gdiplus::GraphicsPath bgp;
        TmrRoundRect(bgp, 0.0f, 0.0f, (float)W, (float)H, fontPx * 0.35f);
        Gdiplus::SolidBrush bg(Gdiplus::Color(225, (BYTE)((c.msgBg >> 16) & 0xFF), (BYTE)((c.msgBg >> 8) & 0xFF), (BYTE)(c.msgBg & 0xFF)));
        g.FillPath(&bg, &bgp);
        if (ol > 0.0f) {
            Gdiplus::Pen pen(Gdiplus::Color(255, (BYTE)((c.msgOutlineC >> 16) & 0xFF), (BYTE)((c.msgOutlineC >> 8) & 0xFF), (BYTE)(c.msgOutlineC & 0xFF)), ol * 2.0f);
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawPath(&pen, &path);
        }
        Gdiplus::SolidBrush fb(Gdiplus::Color(255, (BYTE)((c.msgText >> 16) & 0xFF), (BYTE)((c.msgText >> 8) & 0xFF), (BYTE)(c.msgText & 0xFF)));
        g.FillPath(&fb, &path);
        g.Flush(Gdiplus::FlushIntentionSync);
    }
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, dib);
    POINT ptSrc;
    ptSrc.x = 0;
    ptSrc.y = 0;
    SIZE size;
    size.cx = W;
    size.cy = H;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)(255 * c.msgOpacity / 100);
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(r.msgHwnd, screen, NULL, &size, mem, &ptSrc, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(dib);
    ReleaseDC(NULL, screen);
}

static LRESULT CALLBACK TmrMsgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kTmrCount || g_tmrRun[i].msgHwnd != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    switch (msg) {
    case WM_NCHITTEST:
        return c.msgPos == 2 ? HTCAPTION : HTCLIENT;   // 自訂位置：可以拖曳
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (c.msgPos == 2) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32646)));   // IDC_SIZEALL
            return TRUE;
        }
        break;
    case WM_ENTERSIZEMOVE:
        r.msgDrag = true;   // 拖曳期間不會自動消失
        return 0;
    case WM_EXITSIZEMOVE:
        r.msgDrag = false;
        if (c.msgPos == 2) {
            TmrSavePosOf(hwnd, c.msgMonitor, c.msgX, c.msgY);
            TmrSaveGeom(i);
        }
        if (r.alarmEnd && c.msgDurSec > 0) r.alarmEnd = GetTickCount() + (DWORD)c.msgDurSec * 1000;
        return 0;
    case WM_RBUTTONUP:
    case WM_NCRBUTTONUP:
        TmrStopAlarm(i);   // 按滑鼠右鍵關閉訊息 (同時停止音效)
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void TmrShowMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    if (TmrMsgText(i).empty() || !ImgEnsureGdip()) return;
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = TmrMsgProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerTimerMsg";
        RegisterClassExW(&wc);
        reg = true;
    }
    if (!r.msgHwnd) {
        DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        HWND h = CreateWindowExW(ex, L"MabinogiClientManagerTimerMsg", L"ClientManagerTimerMsg", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, (LPVOID)(INT_PTR)(i + 1));
        if (!h) return;
        r.msgHwnd = h;
        ExcludeFromPeek(h);
    }
    TmrRenderMsg(i);
    TmrPlaceMsg(i);
    ShowWindow(r.msgHwnd, SW_SHOWNA);
    SetWindowPos(r.msgHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void TmrHideMsg(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.msgHwnd) {
        DestroyWindow(r.msgHwnd);
        r.msgHwnd = NULL;
        r.msgDrag = false;
    }
}

// ---------------------------------------------------------------------------
//  結束通知 (音效)：檔案用 MCI 播放 (mp3 / wav，選用 ogg / flac)，朗讀用 SAPI
// ---------------------------------------------------------------------------
static std::wstring TmrAlias(int i, int set) {
    wchar_t b[24];
    wsprintfW(b, L"cmtmr%d_%d", i, set);
    return b;
}

// 停止播放，但保持開啟 (下次播放不用重新開啟檔案)
static void TmrMciStop(int i) {
    TmrRun& r = g_tmrRun[i];
    for (int s = 0; s < 2; ++s) {
        if (!r.mciOpenSet[s]) continue;
        wchar_t cmd[64];
        wsprintfW(cmd, L"stop %s", TmrAlias(i, s).c_str());
        mciSendStringW(cmd, NULL, 0, NULL);
    }
}

static void TmrMciCloseSet(int i, int s) {
    TmrRun& r = g_tmrRun[i];
    if (!r.mciOpenSet[s]) return;
    std::wstring a = TmrAlias(i, s);
    wchar_t cmd[64];
    wsprintfW(cmd, L"stop %s", a.c_str());
    mciSendStringW(cmd, NULL, 0, NULL);
    wsprintfW(cmd, L"close %s", a.c_str());
    mciSendStringW(cmd, NULL, 0, NULL);
    r.mciOpenSet[s] = false;
    r.mciPathSet[s].clear();
}

// 關閉所有音效檔 (釋放檔案)：視窗關閉、刪除組別、結束程式時
static void TmrMciClose(int i) {
    TmrMciCloseSet(i, 0);
    TmrMciCloseSet(i, 1);
}

// 確保這一組音效的檔案已經開啟 (換了檔案才重新開啟)；回傳 false = 沒有檔案 / 無法讀取
static bool TmrMciEnsure(int i, int set) {
    TmrRun& r = g_tmrRun[i];
    const TmrSnd& sn = g_tmr[i].snd[set];
    if (!sn.file || sn.path.empty()) {
        TmrMciCloseSet(i, set);
        return false;
    }
    if (r.mciOpenSet[set] && r.mciPathSet[set] == sn.path) return true;
    TmrMciCloseSet(i, set);
    std::wstring a = TmrAlias(i, set);
    std::wstring cmd = L"open \"" + sn.path + L"\" type mpegvideo alias " + a;
    MCIERROR er = mciSendStringW(cmd.c_str(), NULL, 0, NULL);
    if (er != 0) {
        SndDbgLog(L"MCI open (mpegvideo) 失敗 error=%lu path=[%ls]，改用副檔名決定裝置", (unsigned long)er, sn.path.c_str());
        cmd = L"open \"" + sn.path + L"\" alias " + a;   // 讓系統依副檔名決定裝置 (wav 等)
        er = mciSendStringW(cmd.c_str(), NULL, 0, NULL);
        if (er != 0) {
            SndDbgLog(L"MCI open 失敗 error=%lu path=[%ls]", (unsigned long)er, sn.path.c_str());
            return false;
        }
    }
    SndDbgLog(L"MCI open 成功 alias=%ls path=[%ls]", a.c_str(), sn.path.c_str());
    r.mciOpenSet[set] = true;
    r.mciPathSet[set] = sn.path;
    r.mciIdSet[set] = (UINT)mciGetDeviceIDW(a.c_str());
    return true;
}

static bool TmrMciPlay(int i, int set) {
    const TmrSnd& sn = g_tmr[i].snd[set];
    if (!TmrMciEnsure(i, set)) return false;
    std::wstring a = TmrAlias(i, set);
    wchar_t b[128];
    wsprintfW(b, L"setaudio %s volume to %d", a.c_str(), sn.volume * 10);   // 0 ~ 1000
    mciSendStringW(b, NULL, 0, NULL);
    wsprintfW(b, L"play %s from 0 notify", a.c_str());
    MCIERROR er = mciSendStringW(b, NULL, 0, g_hWnd);
    if (er != 0) {
        SndDbgLog(L"MCI play 失敗 error=%lu alias=%ls", (unsigned long)er, a.c_str());
        TmrMciCloseSet(i, set);
        return false;
    }
    SndDbgLog(L"MCI play 開始 alias=%ls (volume=%d)", a.c_str(), sn.volume);
    return true;
}

// 播放結束 (MM_MCINOTIFY)：循環播放時重新播放，否則關閉裝置
static void TmrOnMci(WPARAM wp, LPARAM lp) {
    SndDbgLog(L"MM_MCINOTIFY flag=%lu deviceId=%lu", (unsigned long)wp, (unsigned long)lp);
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        for (int s = 0; s < 2; ++s) {
            if (!r.mciOpenSet[s] || (LPARAM)r.mciIdSet[s] != lp) continue;
            if (wp != MCI_NOTIFY_SUCCESSFUL) return;   // 被我們自己停止 / 取代
            if (r.loopNow && r.playSet == s && (r.alarm || r.sndTest)) {
                wchar_t b[96];
                wsprintfW(b, L"play %s from 0 notify", TmrAlias(i, s).c_str());
                if (mciSendStringW(b, NULL, 0, g_hWnd) != 0) TmrMciCloseSet(i, s);
            } else {
                r.sndTest = false;   // 播放完畢：保持開啟，下次不用重新開啟
            }
            return;
        }
    }
}

// 讓 voice 物件使用指定的發音人。空白 = 系統預設：重新建立物件 (新物件一定是系統預設的發音人，
// 否則 ISpVoice 會一直保留上一次設定的發音人，「預設」就會跟著之前的選擇變化)
static bool TmrEnsureVoice(TmrRun& r, int set, const std::wstring& id) {
    if (r.voice[set] && id == r.voiceId[set]) return true;
    if (r.voice[set] && id.empty()) {
        r.voice[set]->Release();
        r.voice[set] = NULL;
    }
    if (!r.voice[set]) {
        if (FAILED(CoCreateInstance(__uuidof(SpVoice), NULL, CLSCTX_ALL, __uuidof(ISpVoice), (void**)&r.voice[set]))) {
            r.voice[set] = NULL;
            return false;
        }
        r.voiceId[set].clear();
    }
    if (!id.empty() && id != r.voiceId[set]) {
        ISpObjectToken* tok = NULL;
        if (SUCCEEDED(CoCreateInstance(__uuidof(SpObjectToken), NULL, CLSCTX_ALL, __uuidof(ISpObjectToken), (void**)&tok)) && tok) {
            if (SUCCEEDED(tok->SetId(NULL, id.c_str(), FALSE))) r.voice[set]->SetVoice(tok);
            tok->Release();
        }
    }
    r.voiceId[set] = id;
    return true;
}

static bool TmrSpeak(int i, int set) {
    TmrRun& r = g_tmrRun[i];
    const TmrSnd& sn = g_tmr[i].snd[set];
    std::wstring text = sn.ttsText;   // 朗讀的內容獨立設定，不和訊息共用
    while (!text.empty() && (text.back() == L' ' || text.back() == L'\r' || text.back() == L'\n')) text.pop_back();
    if (text.empty()) text = T(set == 0 ? S_TMR_DEFAULT_MSG : S_TMR_PRE_DEFAULT_MSG);
    if (!TmrEnsureVoice(r, set, sn.voice)) {
        SndDbgLog(L"SAPI 無法建立語音物件 (計時器%d 音效組=%d)", i + 1, set);
        return false;
    }
    r.voice[set]->SetRate((long)sn.rate);
    r.voice[set]->SetVolume((USHORT)sn.volume);
    HRESULT hrSp = r.voice[set]->Speak(text.c_str(), SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML, NULL);
    SndDbgLog(L"SAPI Speak hr=0x%08X (計時器%d 音效組=%d)：%ls", (unsigned)hrSp, i + 1, set, text.c_str());
    return SUCCEEDED(hrSp);
}

// 朗讀循環：上一次念完了就再念一次
// 朗讀循環：上一次念完了就再念一次
static void TmrTtsLoop(int i) {
    TmrRun& r = g_tmrRun[i];
    ISpVoice* v = r.voice[r.playSet];
    if (!v || !r.loopNow || !g_tmr[i].snd[r.playSet].tts || !(r.alarm || r.sndTest)) return;
    SPVOICESTATUS st;
    ZeroMemory(&st, sizeof(st));
    if (SUCCEEDED(v->GetStatus(&st, NULL)) && (st.dwRunningState & SPRS_DONE)) TmrSpeak(i, r.playSet);
}

static void TmrSoundStop(int i) {
    TmrRun& r = g_tmrRun[i];
    SndDbgLog(L"TmrSoundStop 計時器%d", i + 1);
    r.sndTest = false;
    r.loopNow = false;
    TmrMciStop(i);
    for (int s = 0; s < 2; ++s) {
        if (r.voice[s]) r.voice[s]->Speak(NULL, SPF_PURGEBEFORESPEAK, NULL);
    }
}

// 預先準備：建立語音物件、開啟音效檔，真正要提醒時就不會因為這些而卡住 (已經準備好的不會重做)
static void TmrWarm(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (!r.hwnd || c.mode == 1) return;   // 正計時 (碼錶) 沒有提醒
    for (int s = 0; s < 2; ++s) {
        const TmrSnd& sn = c.snd[s];
        if (sn.tts) TmrEnsureVoice(r, s, sn.voice);
        if (sn.file && !sn.path.empty()) TmrMciEnsure(i, s);
    }
}

// 除錯：把目前的計時工具設定寫進 log (啟動時)
static void SndDbgDumpTimers() {
    if (!g_sndDbg) return;
    SndDbgLog(L"計時工具：總開關=%d 組數=%d", g_tmrMaster ? 1 : 0, g_tmrCount);
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrCfg& c = g_tmr[i];
        SndDbgLog(L"  計時器%d [%ls] enabled=%d mode=%d(0=倒數 1=正計時 2=鬧鐘) runMode=%d alarmOn=%d alarmTime=%02d:%02d:%02d preSec=%d alarmPreMin=%d",
                  i + 1, c.name.c_str(), c.enabled ? 1 : 0, c.mode, c.runMode, c.alarmOn ? 1 : 0, c.alarmH, c.alarmM, c.alarmS, c.preSec, c.alarmPreMin);
        for (int k = 0; k < 2; ++k) {
            const TmrSnd& sn = c.snd[k];
            SndDbgLog(L"    %ls: file=%d path=[%ls] tts=%d loop=%d volume=%d", k == 0 ? L"結束音效" : L"預先提醒音效", sn.file ? 1 : 0, sn.path.c_str(), sn.tts ? 1 : 0,
                      sn.loop ? 1 : 0, sn.volume);
        }
    }
}

static void TmrSoundPlay(int i, int set, bool loop) {
    TmrRun& r = g_tmrRun[i];
    const TmrSnd& sn = g_tmr[i].snd[set];
    TmrMciStop(i);
    r.loopNow = loop;
    r.playSet = set;
    bool fallback = false;
    SndDbgLog(L"TmrSoundPlay 計時器%d 音效組=%d(%ls) loop=%d file=%d path=[%ls] tts=%d", i + 1, set, set == 0 ? L"結束" : L"預先提醒", loop ? 1 : 0,
              sn.file ? 1 : 0, sn.path.c_str(), sn.tts ? 1 : 0);
    if (sn.file) {
        if (sn.path.empty()) {
            SndBeep(set == 0 ? MB_ICONEXCLAMATION : MB_ICONASTERISK, L"TmrSoundPlay (路徑留空)");   // 沒有指定檔案：系統預設提示音
        } else if (!TmrMciPlay(i, set)) {
            fallback = true;                   // 檔案遺失或無法讀取：改用系統提示音並提示
        }
    }
    if (sn.tts) TmrSpeak(i, set);
    if (fallback) {
        SndBeep(set == 0 ? MB_ICONEXCLAMATION : MB_ICONASTERISK, L"TmrSoundPlay (檔案無法播放的備援)");
        ShowToast(T(S_TMR_SND_FALLBACK));
    }
}


// ---------------------------------------------------------------------------
//  預熱：第一次播放音效檔 (MCI / DirectShow) 與 SAPI 朗讀時，系統要載入一堆元件，會讓主執行緒卡住一下 (計時器的數字會停頓)。
//  程式啟動、開始計時、改音效設定時，在背景執行緒先把這些元件載入記憶體，真正要播放時就不會卡了。
// ---------------------------------------------------------------------------
struct TmrPrimeData {
    std::vector<std::wstring> files, voices;
};

static volatile LONG g_tmrPrimeBusy = 0;

static DWORD WINAPI TmrPrimeProc(LPVOID param) {
    TmrPrimeData* d = (TmrPrimeData*)param;
    SndDbgLog(L"TmrPrime 背景預熱開始 (語音 %d 個、音效檔 %d 個)", (int)d->voices.size(), (int)d->files.size());
    HRESULT hrInit = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    for (size_t k = 0; k < d->voices.size(); ++k) {
        ISpVoice* v = NULL;
        if (SUCCEEDED(CoCreateInstance(__uuidof(SpVoice), NULL, CLSCTX_ALL, __uuidof(ISpVoice), (void**)&v)) && v) {
            if (!d->voices[k].empty()) {
                ISpObjectToken* tok = NULL;
                if (SUCCEEDED(CoCreateInstance(__uuidof(SpObjectToken), NULL, CLSCTX_ALL, __uuidof(ISpObjectToken), (void**)&tok)) && tok) {
                    if (SUCCEEDED(tok->SetId(NULL, d->voices[k].c_str(), FALSE))) v->SetVoice(tok);
                    tok->Release();
                }
            }
            v->Release();
        }
    }
    for (size_t k = 0; k < d->files.size(); ++k) {
        std::wstring cmd = L"open \"" + d->files[k] + L"\" type mpegvideo alias cmprime";
        if (mciSendStringW(cmd.c_str(), NULL, 0, NULL) == 0) mciSendStringW(L"close cmprime", NULL, 0, NULL);
    }
    if (SUCCEEDED(hrInit)) CoUninitialize();
    delete d;
    InterlockedExchange(&g_tmrPrimeBusy, 0);
    SndDbgLog(L"TmrPrime 背景預熱結束");
    return 0;
}

static void TmrPrime() {
    TmrPrimeData* d = new TmrPrimeData();
    for (int i = 0; i < g_tmrCount; ++i) {
        for (int k = 0; k < 2; ++k) {
            const TmrSnd& s = g_tmr[i].snd[k];
            if (s.tts && std::find(d->voices.begin(), d->voices.end(), s.voice) == d->voices.end()) d->voices.push_back(s.voice);
            if (s.file && !s.path.empty() && std::find(d->files.begin(), d->files.end(), s.path) == d->files.end()) d->files.push_back(s.path);
        }
    }
    if ((d->voices.empty() && d->files.empty()) || InterlockedCompareExchange(&g_tmrPrimeBusy, 1, 0) != 0) {
        delete d;
        return;
    }
    HANDLE h = CreateThread(NULL, 0, TmrPrimeProc, d, 0, NULL);
    if (h) {
        CloseHandle(h);
    } else {
        delete d;
        InterlockedExchange(&g_tmrPrimeBusy, 0);
    }
}

// 音效 / 朗讀列舉：回傳 (語音代碼, 顯示名稱)
static void TmrEnumVoices(std::vector<std::pair<std::wstring, std::wstring> >& out) {
    ISpObjectTokenCategory* cat = NULL;
    if (FAILED(CoCreateInstance(__uuidof(SpObjectTokenCategory), NULL, CLSCTX_ALL, __uuidof(ISpObjectTokenCategory), (void**)&cat)) || !cat) return;
    if (SUCCEEDED(cat->SetId(SPCAT_VOICES, FALSE))) {
        IEnumSpObjectTokens* en = NULL;
        if (SUCCEEDED(cat->EnumTokens(NULL, NULL, &en)) && en) {
            ULONG n = 0;
            en->GetCount(&n);
            for (ULONG k = 0; k < n; ++k) {
                ISpObjectToken* tok = NULL;
                if (FAILED(en->Item(k, &tok)) || !tok) continue;
                LPWSTR id = NULL;
                LPWSTR name = NULL;
                tok->GetId(&id);
                tok->GetStringValue(NULL, &name);
                if (id) out.push_back(std::make_pair(std::wstring(id), std::wstring(name ? name : id)));
                if (id) CoTaskMemFree(id);
                if (name) CoTaskMemFree(name);
                tok->Release();
            }
            en->Release();
        }
    }
    cat->Release();
}

// ---------------------------------------------------------------------------
//  計時器的執行邏輯
// ---------------------------------------------------------------------------
// 更新用的計時器：計時中 33 毫秒 (顯示百分之一秒)；只有提示中 (訊息 / 音效) 時 200 毫秒；其餘情況不需要計時器
static void TmrRescheduleTick() {
    if (!g_hWnd) return;
    bool running = false, slow = false;
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if (r.hwnd && r.state == 1) running = true;
        if (r.alarm || r.msgTest || r.sndTest || r.copiedUntil) slow = true;
        if (r.hwnd && g_tmr[i].mode == 2) slow = true;   // 鬧鐘：不管開或關，每 0.2 秒檢查 / 更新一次 (OFF 時也要更新「剩 hh:mm:ss」)
    }
    {
        static int lastTickState = -1;
        int ts = running ? 2 : (slow ? 1 : 0);
        if (ts != lastTickState) {
            lastTickState = ts;
            SndDbgLog(L"計時器更新頻率改變：%ls", ts == 2 ? L"計時中 (33 ms)" : (ts == 1 ? L"提示中 / 鬧鐘待命 (200 ms)" : L"停止 (沒有計時器在更新)"));
        }
    }
    if (running) SetTimer(g_hWnd, 20, 33, NULL);
    else if (slow) SetTimer(g_hWnd, 20, 200, NULL);
    else KillTimer(g_hWnd, 20);
    bool lockedAny = false;
    for (int i = 0; i < g_tmrCount; ++i) {
        if (g_tmrRun[i].hwnd && g_tmr[i].locked) lockedAny = true;
    }
    if (lockedAny) {
        SetTimer(g_hWnd, 22, 100, NULL);   // 鎖定位置的視窗：備援的定時檢查 (平常靠滑鼠勾點即時處理)
        if (!g_tmrHook) g_tmrHook = SetWindowsHookExW(WH_MOUSE_LL, TmrMouseHook, g_hInst, 0);
    } else {
        KillTimer(g_hWnd, 22);
        if (g_tmrHook) {
            UnhookWindowsHookEx(g_tmrHook);
            g_tmrHook = NULL;
        }
        for (int i = 0; i < kTmrCount; ++i) {
            if (g_tmrRun[i].passThrough) {
                g_tmrRun[i].passThrough = false;
                TmrApplyStyle(i);
            }
        }
    }
}

static void TmrRaiseAll() {
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if (r.hwnd) SetWindowPos(r.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (r.msgHwnd) SetWindowPos(r.msgHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

// 有視窗顯示時，每 100 毫秒檢查一次有沒有被工作列 / 遊戲視窗蓋住，被蓋住才重新置頂
static void TmrCoverTimer() {
    if (!g_hWnd) return;
    bool any = false;
    for (int i = 0; i < g_tmrCount; ++i) {
        if (g_tmrRun[i].hwnd || g_tmrRun[i].msgHwnd) any = true;
    }
    if (any) SetTimer(g_hWnd, 21, 100, NULL);
    else KillTimer(g_hWnd, 21);
}

static void TmrCheckCovered() {
    for (int i = 0; i < g_tmrCount; ++i) {
        const TmrRun& r = g_tmrRun[i];
        if ((r.hwnd && ImgCovered(r.hwnd)) || (r.msgHwnd && ImgCovered(r.msgHwnd))) {
            TmrRaiseAll();
            return;
        }
    }
}

static void TmrStopAlarm(int i) {
    TmrRun& r = g_tmrRun[i];
    bool was = r.alarm || r.msgTest || r.sndTest || r.msgHwnd;
    r.alarm = false;
    r.alarmKind = 0;
    r.msgTest = false;
    r.alarmEnd = 0;
    TmrSoundStop(i);
    TmrHideMsg(i);
    if (was) {
        r.lastSig.clear();
        TmrRender(i, true);
    }
    TmrRescheduleTick();
    TmrCoverTimer();
}

// 開始提示：kind 1 = 預先提醒 (訊息與音效用預先提醒的設定)、kind 2 = 結束
static void TmrStartAlarm(int i, int kind) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    SndDbgLog(L"TmrStartAlarm 計時器%d [%ls] mode=%d kind=%d (1=預先提醒 2=結束)", i + 1, c.name.c_str(), c.mode, kind);
    TmrStopAlarm(i);   // 先停掉上一次的提示
    r.alarm = true;
    r.alarmKind = kind;
    r.msgKind = kind;
    r.alarmEnd = c.msgDurSec > 0 ? GetTickCount() + (DWORD)c.msgDurSec * 1000 : 0;
    TmrShowMsg(i);
    int set = (kind == 1) ? 1 : 0;
    TmrSoundPlay(i, set, set == 0 && c.snd[0].loop);
    r.lastSig.clear();
    TmrRender(i, true);
    TmrRescheduleTick();
    TmrCoverTimer();
}

static void TmrMsgTest(int i, int kind) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    TmrStopAlarm(i);
    r.msgTest = true;
    r.msgKind = kind;
    r.alarmEnd = c.msgDurSec > 0 ? GetTickCount() + (DWORD)c.msgDurSec * 1000 : 0;
    TmrShowMsg(i);
    TmrRescheduleTick();
    TmrCoverTimer();
}

static void TmrSoundTest(int i, int set) {
    TmrRun& r = g_tmrRun[i];
    TmrSoundStop(i);
    r.sndTest = true;
    TmrSoundPlay(i, set, set == 0 && g_tmr[i].snd[0].loop);
    TmrRescheduleTick();
}

// 停止：歸零並回到初始設定時間
static void TmrReset(int i) {
    TmrRun& r = g_tmrRun[i];
    r.state = 0;
    r.done = false;
    r.accum = 0;
    r.start = 0;
    r.cycles = 0;
    r.preFired = false;
    r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    r.miniSuspended = false;
    r.ringing = false;
    r.nextFire = 0;
    TmrApplyStyle(i);
    TmrStopAlarm(i);
    TmrRescheduleTick();
    r.lastSig.clear();
    TmrRender(i, true);
}

// 開始：從目前剩餘時間 (或碼錶目前時間) 繼續計時
static void TmrStart(int i) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    if (r.alarm || r.msgTest) TmrStopAlarm(i);
    if (!r.laps.empty() && r.laps.back().isFinal) r.laps.pop_back();   // 繼續計時：移除「最終」
    if (r.done) {
        r.done = false;
        r.accum = 0;
        r.cycles = 0;
        r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    }
    if (r.state == 0) {
        r.accum = 0;
        r.cycles = 0;
        r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    }
    r.preFired = (c.mode == 0 && c.preSec > 0 && (TmrTotal(i) - r.accum) <= (LONGLONG)((double)c.preSec * g_qpcFreq));   // 一開始就在預先提醒範圍內：不重複提示
    r.start = TmrNow();
    r.state = 1;
    r.miniSuspended = false;
    TmrApplyStyle(i);
    TmrPrime();
    TmrWarm(i);
    TmrRescheduleTick();
    TmrCoverTimer();
    r.lastSig.clear();
    TmrRender(i, true);
}

// 暫停：保留目前剩餘時間 / 已計時間
static void TmrPause(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.state != 1) return;
    if (r.alarmKind == 1) TmrStopAlarm(i);   // 預先提醒的訊息 / 音效不需要在暫停後繼續
    r.accum += TmrNow() - r.start;
    r.state = 2;
    if (g_tmr[i].mode == 1) {   // 正計時停止：把「最終」列入分段 (再按開始繼續時會移除)
        TmrLap fin;
        fin.no = 0;
        fin.isFinal = true;
        fin.total = r.accum;
        fin.delta = r.laps.empty() ? r.accum : r.accum - r.laps.back().total;
        if (r.laps.size() >= 999) r.laps.erase(r.laps.begin());
        r.laps.push_back(fin);
        r.lapScroll = r.laps.size() > 10 ? (int)r.laps.size() - 10 : 0;
    }
    TmrApplyStyle(i);
    TmrRescheduleTick();
    r.lastSig.clear();
    TmrRender(i, true);
}

static void TmrFinishCycle(int i, LONGLONG now) {
    TmrRun& r = g_tmrRun[i];
    const TmrCfg& c = g_tmr[i];
    LONGLONG total = TmrTotal(i);
    r.cycles++;
    bool last = (c.runMode == 0) || (c.repeatMax > 0 && r.cycles >= c.repeatMax);
    SndDbgLog(L"TmrFinishCycle 計時器%d [%ls] 第%d輪結束 last=%d", i + 1, c.name.c_str(), r.cycles, last ? 1 : 0);
    if (!last) {   // 週期性：把超過的時間帶到下一個週期，不累積誤差；每個週期的規則都和第一個週期相同
        LONGLONG over = (r.accum + (now - r.start)) - total;
        r.accum = (total > 0 && over > 0) ? over % total : 0;
        r.start = now;
        r.preFired = (c.preSec > 0 && (total - r.accum) <= (LONGLONG)((double)c.preSec * g_qpcFreq));   // 同 TmrStart：一開始就在預先提醒範圍內時不提示
        if (c.notifyEach) TmrStartAlarm(i, 2);
    } else {
        r.state = 0;
        r.done = true;
        r.accum = 0;
        r.miniSuspended = false;
        TmrApplyStyle(i);
        TmrStartAlarm(i, 2);
    }
}

// ---------------------------------------------------------------------------
//  鬧鐘 (mode = 2)：用系統的本地時間判斷，手動調整系統時間也會跟著正確。
//  錯過的鬧鐘不補響 (程式沒開 / 電腦睡眠 / 系統卡住超過 3 秒)；一次性鬧鐘錯過時直接變成 OFF
// ---------------------------------------------------------------------------
// 開機 / 開啟時 (fresh = false)：一次性鬧鐘沿用儲存的響鈴時刻，已經過了就是錯過，直接 OFF。
// 使用者開啟鬧鐘或改了設定時 (fresh = true)：重新計算下一個響鈴時刻
static void TmrAlarmRearm(int i, bool fresh) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    r.preFired = false;
    r.nextFire = 0;
    if (c.mode != 2 || !c.alarmOn) return;
    LONGLONG now = TmrLocalNow();
    if (c.alarmRepeat == 0) {
        if (!fresh && c.alarmAt != 0) {
            if (c.alarmAt > now) {
                r.nextFire = c.alarmAt;
            } else {   // 錯過了：不補響
                c.alarmOn = false;
                c.alarmAt = 0;
                TmrSaveAll(i);
                return;
            }
        } else {
            r.nextFire = TmrAlarmNext(c, now);
            c.alarmAt = r.nextFire;
            TmrSaveAll(i);
        }
    } else {
        r.nextFire = TmrAlarmNext(c, now);
    }
    if (fresh && c.alarmPreMin > 0 && r.nextFire > 0 && (r.nextFire - now) <= (LONGLONG)c.alarmPreMin * 600000000LL) r.preFired = true;   // 一開始就在預先提醒範圍內：不提示
    TmrWarm(i);   // 鬧鐘開啟後，預先準備提醒用的語音與音效檔
}

static void TmrAlarmFire(int i) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    SndDbgLog(L"TmrAlarmFire 計時器%d [%ls] 鬧鐘響了 (nextFire=%ls)", i + 1, c.name.c_str(), TmrFtToStr(r.nextFire).c_str());
    r.ringing = true;
    TmrStartAlarm(i, 2);
    if (c.alarmRepeat == 0) {   // 一次性：響完就 OFF (正在響的提示照常進行，直到按停止)
        c.alarmOn = false;
        c.alarmAt = 0;
        r.nextFire = 0;
        TmrSaveAll(i);
    } else {
        r.preFired = false;
        r.nextFire = TmrAlarmNext(c, TmrLocalNow());
    }
    r.lastSig.clear();
    TmrRender(i, true);
}

// 時間過了超過 3 秒才發現：略過這一次
static void TmrAlarmSkip(int i, LONGLONG now) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    SndDbgLog(L"TmrAlarmSkip 計時器%d [%ls] 錯過鬧鐘 (now=%ls nextFire=%ls)", i + 1, c.name.c_str(), TmrFtToStr(now).c_str(), TmrFtToStr(r.nextFire).c_str());
    r.preFired = false;
    if (c.alarmRepeat == 0) {
        c.alarmOn = false;
        c.alarmAt = 0;
        r.nextFire = 0;
        TmrSaveAll(i);
    } else {
        r.nextFire = TmrAlarmNext(c, now);
    }
    r.lastSig.clear();
    TmrRender(i, true);
}

// 停止按鈕 (只有鬧鐘響了才能按)：停止響鈴與訊息，時間文字的顏色恢復
static void TmrAlarmStop(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!r.ringing) return;
    r.ringing = false;
    TmrStopAlarm(i);
    r.lastSig.clear();
    TmrRender(i, true);
    TmrApplyStyle(i);
    TmrRescheduleTick();
}

// 開關按鈕 (鈴鐺)：綠色 = ON、紅色 = OFF
static void TmrAlarmToggle(int i) {
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    c.alarmOn = !c.alarmOn;
    if (!c.alarmOn) {
        c.alarmAt = 0;
        r.ringing = false;
        TmrStopAlarm(i);
        r.nextFire = 0;
    }
    TmrSaveAll(i);
    if (c.alarmOn) TmrAlarmRearm(i, true);
    r.lastSig.clear();
    TmrApplyStyle(i);
    TmrRender(i, true);
    TmrRescheduleTick();
    TmrNotifyDlg();
}

static void TmrTick() {
    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl != g_tmrCtrl) {   // 按住 Ctrl：微型化的視窗暫時恢復成完整介面並可操作
        g_tmrCtrl = ctrl;
        for (int i = 0; i < g_tmrCount; ++i) {
            if (!g_tmrRun[i].hwnd) continue;
            TmrApplyStyle(i);
            g_tmrRun[i].lastSig.clear();
        }
    }
    DWORD tick = GetTickCount();
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        const TmrCfg& c = g_tmr[i];
        if (r.state == 1 && c.mode == 0) {
            LONGLONG now = TmrNow();
            LONGLONG rem = TmrTotal(i) - (r.accum + (now - r.start));
            if (!r.preFired && c.preSec > 0 && rem <= (LONGLONG)((double)c.preSec * g_qpcFreq) && rem > 0) {
                r.preFired = true;
                TmrStartAlarm(i, 1);   // 預先提醒：訊息與音效 (各自獨立設定)，並且時間文字變色 / 閃爍
            }
            if (rem <= 0) TmrFinishCycle(i, now);
        }
        if (c.mode == 2 && r.hwnd && g_tmr[i].alarmOn) {   // 鬧鐘：到時間就響，錯過 (晚了超過 3 秒) 就略過
            LONGLONG nowL = TmrLocalNow();
            LONGLONG tgt = r.nextFire;
            if (tgt == 0) {
                TmrAlarmRearm(i, false);
                tgt = r.nextFire;
            }
            if (tgt > 0) {
                if (!r.preFired && c.alarmPreMin > 0 && nowL < tgt && (tgt - nowL) <= (LONGLONG)c.alarmPreMin * 600000000LL) {
                    r.preFired = true;
                    TmrStartAlarm(i, 1);   // 預先提醒 (提前幾分鐘)
                }
                if (nowL >= tgt) {
                    if (nowL - tgt <= 30000000LL) TmrAlarmFire(i);
                    else TmrAlarmSkip(i, nowL);
                }
            }
        }
        if ((r.alarm || r.msgTest) && r.alarmEnd && !r.msgDrag && (int)(tick - r.alarmEnd) >= 0) TmrStopAlarm(i);   // 提示時間到
        if (r.copiedUntil && (int)(tick - r.copiedUntil) >= 0) {   // 「已複製」提示時間到
            r.copiedUntil = 0;
            r.lastSig.clear();
            TmrRescheduleTick();
        }
        if (r.loopNow) TmrTtsLoop(i);
        if (r.hwnd) TmrRender(i, false);
    }
}

// 按鈕：1 = 開始 / 暫停、2 = 停止、3 = Lap、4 = 設定
static void TmrButton(int i, int b) {
    TmrRun& r = g_tmrRun[i];
    if (b == 1) {
        if (r.state == 1) TmrPause(i);
        else TmrStart(i);
    } else if (b == 8) {   // 鬧鐘開關
        TmrAlarmToggle(i);
    } else if (b == 2) {
        if (g_tmr[i].mode == 2) TmrAlarmStop(i);   // 鬧鐘：只有響了才作用
        else TmrReset(i);
    } else if (b == 3) {
        if (g_tmr[i].mode == 1 && r.state == 2) {
            TmrReset(i);   // 正計時、已停止：重置 (清除全部時間與分段)
        } else if (g_tmr[i].mode == 1 && r.state == 1) {   // 計時中：建立分段 (未開始時不作用)
            LONGLONG el = TmrElapsed(i);
            TmrLap lap;
            lap.no = ++r.lapSeq;
            lap.total = el;
            lap.isFinal = false;
            lap.delta = r.laps.empty() ? el : el - r.laps.back().total;
            if (r.laps.size() >= 999) r.laps.erase(r.laps.begin());
            r.laps.push_back(lap);
            r.lapScroll = r.laps.size() > 10 ? (int)r.laps.size() - 10 : 0;   // 捲到最新一筆
            r.lastSig.clear();
            TmrRender(i, true);
        }
    } else if (b == 4) {
        PostMessageW(g_hWnd, WM_TMR_OPENSET, (WPARAM)i, 0);
    } else if (b == 5) {   // 複製全部分段 (暫停時包含最後的時間)
        CopyTextToClipboard(r.hwnd, TmrLapsText(i));
        r.copiedUntil = GetTickCount() | 1;
        r.copiedUntil += 1500;   // 在複製按鈕旁顯示「已複製」約 1.5 秒
        if (!r.copiedUntil) r.copiedUntil = 1;
        r.lastSig.clear();
        TmrRender(i, true);
        TmrRescheduleTick();
    }
}

// ---------------------------------------------------------------------------
//  計時器視窗
// ---------------------------------------------------------------------------
static bool TmrInLap(int i, int px, int py) {
    const RECT& lr = g_tmrRun[i].lapRect;
    if (lr.right <= lr.left) return false;
    POINT p;
    p.x = px;
    p.y = py;
    return PtInRect(&lr, p) != 0;
}

// 拖曳分段捲軸：依滑鼠的垂直位置換算成第一個顯示的分段
static void TmrSbDrag(int i, int y) {
    TmrRun& r = g_tmrRun[i];
    int trackH = r.sbTrack.bottom - r.sbTrack.top, thumbH = r.sbThumb.bottom - r.sbThumb.top;
    int range = trackH - thumbH;
    int maxS = r.laps.size() > 10 ? (int)r.laps.size() - 10 : 0;
    if (range <= 0 || maxS <= 0) return;
    int pos = std::max(0, std::min(range, y - r.sbDragOff - (int)r.sbTrack.top));
    int first = (int)((double)pos * (double)maxS / (double)range + 0.5);
    if (first != r.lapScroll) {
        r.lapScroll = first;
        TmrRender(i, true);
    }
}

// 在捲軸上按下滑鼠：按在滑塊上就從目前位置開始拖曳，按在軌道上就把滑塊移到滑鼠的位置再繼續拖曳
static bool TmrSbPress(int i, HWND hwnd, int x, int y) {
    TmrRun& r = g_tmrRun[i];
    if (r.sbTrack.right <= r.sbTrack.left) return false;
    if (x < r.sbTrack.left - 4 || x > r.sbTrack.right + 4 || y < r.sbTrack.top || y > r.sbTrack.bottom) return false;
    if (y >= r.sbThumb.top && y <= r.sbThumb.bottom) {
        r.sbDragOff = y - (int)r.sbThumb.top;
    } else {
        r.sbDragOff = (int)(r.sbThumb.bottom - r.sbThumb.top) / 2;
        r.sbDrag = true;
        TmrSbDrag(i, y);
    }
    r.sbDrag = true;
    SetCapture(hwnd);
    return true;
}

// 鎖定位置的視窗：滑鼠在視窗上、但不在圖示 (按鈕) 或分段區上時，點擊穿透到下面的視窗；在圖示上時恢復一般的點擊。
// 視窗的穿透是整個視窗為單位的 (WS_EX_TRANSPARENT)，所以用定時檢查滑鼠的位置來切換；按住 Ctrl 時一律不穿透
static void TmrHoverAt(POINT p, bool ctrl) {
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        if (!r.hwnd) continue;
        bool want = false;
        RECT wr;
        if (g_tmr[i].locked && !ctrl && IsWindowVisible(r.hwnd) && GetWindowRect(r.hwnd, &wr) && PtInRect(&wr, p)) {
            int cx = p.x - wr.left, cy = p.y - wr.top;
            want = !(TmrHit(i, cx, cy) != 0 || TmrInLap(i, cx, cy));
        }
        if (want != r.passThrough) {
            r.passThrough = want;
            TmrApplyStyle(i);
        }
    }
}

static void TmrHoverPoll() {   // 備援：視窗被移動 / 重繪時，滑鼠沒有動也要更新
    POINT p;
    GetCursorPos(&p);
    TmrHoverAt(p, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
}

// 全域的滑鼠勾點 (只在有鎖定位置的計時器視窗時才安裝)：滑鼠一移進圖示，就在這次滑鼠事件送到視窗之前取消穿透，
// 所以再快的點擊也不會穿過去；滑鼠離開圖示時馬上恢復穿透
static LRESULT CALLBACK TmrMouseHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_MOUSEMOVE || wp == WM_LBUTTONDOWN || wp == WM_LBUTTONUP || wp == WM_MOUSEWHEEL)) {
        const MSLLHOOKSTRUCT* ms = (const MSLLHOOKSTRUCT*)lp;
        TmrHoverAt(ms->pt, (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
    }
    return CallNextHookEx(NULL, code, wp, lp);
}


static LRESULT CALLBACK TmrProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    int i = (int)GetWindowLongPtrW(hwnd, GWLP_USERDATA) - 1;
    if (i < 0 || i >= kTmrCount || g_tmrRun[i].hwnd != hwnd) return DefWindowProcW(hwnd, msg, wp, lp);
    TmrRun& r = g_tmrRun[i];
    TmrCfg& c = g_tmr[i];
    switch (msg) {
    case WM_NCHITTEST: {
        POINT p;
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &p);
        if (TmrHit(i, p.x, p.y) || TmrInLap(i, p.x, p.y)) return HTCLIENT;   // 分段區要能收到滑鼠移動 / 滾輪，所以不拿來拖曳
        return c.locked ? HTCLIENT : HTCAPTION;   // 未鎖定：整個視窗 (按鈕以外) 都可以拖曳
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR: {
        WORD ht = LOWORD(lp);
        if (ht == HTCAPTION) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32646)));   // IDC_SIZEALL
            return TRUE;
        }
        if (ht == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(hwnd, &p);
            if (TmrHit(i, p.x, p.y)) {
                SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32649)));   // IDC_HAND：滑鼠移到按鈕上變成手指
            } else {
                SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32512)));   // IDC_ARROW：分段 / 捲軸 / 鎖定時的時間列是一般的指標
            }
            return TRUE;
        }
        break;
    }
    case WM_MOUSEMOVE: {
        if (r.sbDrag) {   // 拖曳捲軸中
            TmrSbDrag(i, (short)HIWORD(lp));
            return 0;
        }
        int h = TmrHit(i, (short)LOWORD(lp), (short)HIWORD(lp));
        bool lh = TmrInLap(i, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h != r.hot || lh != r.lapHover) {
            r.hot = h;
            r.lapHover = lh;
            TmrRender(i, false);
        }
        TRACKMOUSEEVENT te;
        ZeroMemory(&te, sizeof(te));
        te.cbSize = sizeof(te);
        te.dwFlags = TME_LEAVE;
        te.hwndTrack = hwnd;
        TrackMouseEvent(&te);
        return 0;
    }
    case WM_MOUSELEAVE:
    case WM_NCMOUSEMOVE:
        if ((r.hot && !r.down) || r.lapHover) {
            if (!r.down) r.hot = 0;
            r.lapHover = false;
            TmrRender(i, false);
        }
        break;
    case WM_MOUSEWHEEL: {   // 分段區：滑鼠滾輪上下捲動
        POINT p;
        p.x = (short)LOWORD(lp);
        p.y = (short)HIWORD(lp);
        ScreenToClient(hwnd, &p);
        if (r.laps.size() > 10 && TmrInLap(i, p.x, p.y)) {
            int delta = (short)HIWORD(wp);
            int steps = delta / 120;
            if (steps == 0) steps = delta > 0 ? 1 : -1;
            int maxS = (int)r.laps.size() - 10;
            r.lapScroll = std::max(0, std::min(maxS, r.lapScroll - steps));
            TmrRender(i, true);
            return 0;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        int h = TmrHit(i, (short)LOWORD(lp), (short)HIWORD(lp));
        if (h) {
            r.down = h;
            r.hot = h;
            SetCapture(hwnd);
            TmrRender(i, false);
        } else {
            TmrSbPress(i, hwnd, (short)LOWORD(lp), (short)HIWORD(lp));
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (r.sbDrag) {   // 結束拖曳捲軸
            r.sbDrag = false;
            ReleaseCapture();
            r.lapHover = TmrInLap(i, (short)LOWORD(lp), (short)HIWORD(lp));
            TmrRender(i, true);
            return 0;
        }
        if (r.down) {
            int d = r.down;
            int h = TmrHit(i, (short)LOWORD(lp), (short)HIWORD(lp));
            r.down = 0;
            r.hot = h;
            ReleaseCapture();
            TmrRender(i, false);
            if (h == d) TmrButton(i, d);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        r.sbDrag = false;
        if (r.down) {
            r.down = 0;
            r.hot = 0;
            TmrRender(i, false);
        }
        return 0;
    case WM_MOVE:
        if (r.msgHwnd && c.msgPos != 2) TmrPlaceMsg(i);   // 訊息跟著計時器視窗移動
        break;
    case WM_EXITSIZEMOVE:
        TmrSavePosOf(hwnd, c.monitor, c.x, c.y);
        TmrSaveGeom(i);
        r.lastSig.clear();
        TmrRender(i, true);   // 移到不同縮放的螢幕時，依新的 DPI 重繪
        if (r.msgHwnd) {
            TmrRenderMsg(i);
            TmrPlaceMsg(i);
        }
        return 0;
    case WM_DPICHANGED:
        r.lastSig.clear();
        TmrRender(i, true);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool TmrEnsureWindow(int i) {
    TmrRun& r = g_tmrRun[i];
    if (r.hwnd) return true;
    if (!g_tmrClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = TmrProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerTimer";
        RegisterClassExW(&wc);
        g_tmrClassReg = true;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerTimer", L"ClientManagerTimer", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, (LPVOID)(INT_PTR)(i + 1));
    if (!h) return false;
    r.hwnd = h;
    r.posDirty = true;
    r.lastSig.clear();
    ExcludeFromPeek(h);
    return true;
}

static void TmrDestroy(int i) {
    TmrRun& r = g_tmrRun[i];
    r.state = 0;
    r.done = false;
    r.accum = 0;
    r.cycles = 0;
    r.laps.clear();
    r.lapSeq = 0;
    r.lapScroll = 0;
    r.miniSuspended = false;
    r.ringing = false;
    r.passThrough = false;
    r.nextFire = 0;
    r.hot = r.down = 0;
    TmrStopAlarm(i);
    TmrMciClose(i);
    for (int s = 0; s < 2; ++s) {
        if (r.voice[s]) {
            r.voice[s]->Release();
            r.voice[s] = NULL;
        }
        r.voiceId[s].clear();
    }
    if (r.hwnd) {
        DestroyWindow(r.hwnd);
        r.hwnd = NULL;
    }
    r.nbtn = 0;
    TmrRescheduleTick();
    TmrCoverTimer();
}

// 把這一組的狀態 (啟用 / 全域開關 / 設定) 套用到視窗。不需要顯示的組別不保留視窗 (省記憶體)
static void TmrSync(int i) {
    TmrRun& r = g_tmrRun[i];
    if (!(g_tmrMaster && g_tmr[i].enabled)) {
        TmrDestroy(i);
        return;
    }
    if (!ImgEnsureGdip() || !TmrEnsureWindow(i)) return;
    if (g_tmr[i].mode == 2 && g_tmr[i].alarmOn && g_tmrRun[i].nextFire == 0) TmrAlarmRearm(i, false);   // 鬧鐘開啟中：開始等待下一次響鈴
    TmrApplyStyle(i);
    r.lastSig.clear();
    TmrRender(i, true);
    if (!IsWindowVisible(r.hwnd)) ShowWindow(r.hwnd, SW_SHOWNA);
    SetWindowPos(r.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    TmrRescheduleTick();
    TmrCoverTimer();
    TmrWarm(i);   // 視窗顯示後，預先準備提醒用的語音與音效檔 (放在最後，不影響視窗出現)
}

static void TmrSyncAll() {
    for (int i = 0; i < g_tmrCount; ++i) TmrSync(i);
    TmrPrime();   // 背景預熱音效 / 朗讀元件，避免第一次播放時卡住
}

static void TmrDisplayChange() {   // 螢幕解析度 / 數量改變：重新修正位置
    for (int i = 0; i < g_tmrCount; ++i) {
        if (!g_tmrRun[i].hwnd) continue;
        g_tmrRun[i].posDirty = true;
        TmrRender(i, true);
    }
}

// 選單「恢復計時器互動」：微型化的計時器恢復成完整介面 (到下次開始計時為止)
static void TmrRestoreInteraction() {
    for (int i = 0; i < g_tmrCount; ++i) {
        TmrRun& r = g_tmrRun[i];
        if (!r.hwnd) continue;
        r.miniSuspended = true;
        TmrApplyStyle(i);
        r.lastSig.clear();
        TmrRender(i, true);
    }
}

// 新增一組 (放在最後)；回傳新組別的編號，已經達到上限時回傳 -1
static int TmrAddGroup() {
    if (g_tmrCount >= kTmrCount) return -1;
    int i = g_tmrCount;
    TmrSetDefaults(i);
    g_tmr[i].enabled = true;
    ++g_tmrCount;
    SaveInt(L"TimerCount", g_tmrCount);
    TmrSaveAll(i);
    TmrSync(i);
    return i;
}

// 刪除第 k 組：後面的組別往前遞補 (設定與計時狀態都跟著移動，計時中的組別不會被中斷)；至少保留 1 組
static void TmrDeleteGroup(int k) {
    if (g_tmrCount <= 1 || k < 0 || k >= g_tmrCount) return;
    TmrDestroy(k);   // 停止提示、關閉視窗、釋放語音物件
    for (int j = k; j < g_tmrCount - 1; ++j) {
        TmrStopAlarm(j + 1);   // 要移動的那組先停掉提示 (音效裝置的別名與訊息視窗都是依編號)
        TmrMciClose(j + 1);    // 已開啟的音效檔別名也是依編號，先關掉 (搬移後會再預先開啟)
        g_tmr[j] = g_tmr[j + 1];
        g_tmrRun[j] = g_tmrRun[j + 1];
        if (g_tmrRun[j].hwnd) SetWindowLongPtrW(g_tmrRun[j].hwnd, GWLP_USERDATA, (LONG_PTR)(j + 1));   // 視窗用編號找到自己的狀態
    }
    int last = g_tmrCount - 1;
    g_tmrRun[last] = TmrRun();   // 內容已經移到前一組，這個位置清空
    TmrSetDefaults(last);
    --g_tmrCount;
    WritePrivateProfileStringW(TmrSec(last).c_str(), NULL, NULL, g_iniPath.c_str());   // 刪掉最後一個 [TimerN] 區段
    for (int j = k; j < g_tmrCount; ++j) TmrSaveAll(j);
    SaveInt(L"TimerCount", g_tmrCount);
    for (int j = k; j < g_tmrCount; ++j) TmrWarm(j);   // 搬移過的組別重新預先準備音效檔
    TmrRescheduleTick();
    TmrCoverTimer();
}

static void TmrShutdown() {
    if (g_hWnd) {
        KillTimer(g_hWnd, 20);
        KillTimer(g_hWnd, 21);
        KillTimer(g_hWnd, 22);
    }
    if (g_tmrHook) {
        UnhookWindowsHookEx(g_tmrHook);
        g_tmrHook = NULL;
    }
    for (int i = 0; i < kTmrCount; ++i) TmrDestroy(i);
}

static bool TmrBrowseSound(HWND owner, std::wstring& path) {
    wchar_t file[MAX_PATH * 2];
    file[0] = 0;
    if (!path.empty()) lstrcpynW(file, path.c_str(), MAX_PATH * 2);
    std::wstring filter = T(S_TMR_SND_FILTER);
    filter.push_back(L'\0');
    filter += L"*.mp3;*.wav;*.ogg;*.flac";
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

// ---------------------------------------------------------------------------
//  標籤列 (自己畫的經典樣式)：選中的標籤凸起，與下方的頁面相連 (選中的標籤下方沒有線)，其他標籤下方有線。
//  視窗只涵蓋標籤列與頁面的外框 (用 SetWindowRgn 挖掉中間)，頁面裡的控制項不會被它蓋住或重繪到。
//  訊息：TMT_ADD (lp = 文字)、TMT_SETCOUNT (wp = 要顯示的標籤數，其餘隱藏)、TMT_SETSEL / TMT_GETSEL。
//  使用者按了另一個標籤時，傳 WM_COMMAND (通知碼 TMN_SEL) 給父視窗。
// ---------------------------------------------------------------------------
#define TMT_ADD (WM_USER + 101)
#define TMT_SETCOUNT (WM_USER + 102)
#define TMT_SETSEL (WM_USER + 103)
#define TMT_GETSEL (WM_USER + 104)
#define TMN_SEL 0x7101

struct TmrTabs {
    std::vector<std::wstring> items;
    int shown, sel, tabH;
    HFONT font;
    TmrTabs() : shown(0), sel(0), tabH(24), font(NULL) {}
};

// 計算每個標籤的範圍；同時更新標籤列的高度 (tabH)。未選中的標籤上緣低 2 像素，選中的標籤左右各寬 2 像素並蓋住下方的線
static void TmrTabsLayout(HWND hwnd, TmrTabs* d, std::vector<RECT>& out) {
    HDC dc = GetDC(hwnd);
    HGDIOBJ old = SelectObject(dc, d->font ? (HGDIOBJ)d->font : GetStockObject(DEFAULT_GUI_FONT));
    TEXTMETRICW tm;
    ZeroMemory(&tm, sizeof(tm));
    GetTextMetricsW(dc, &tm);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    if (dpi <= 0) dpi = 96;
    d->tabH = (int)tm.tmHeight + MulDiv(10, dpi, 96);
    int y0 = d->tabH - 1;
    int pad = MulDiv(10, dpi, 96);
    int x = 2;
    out.clear();
    for (int k = 0; k < d->shown && k < (int)d->items.size(); ++k) {
        SIZE sz;
        sz.cx = 0;
        sz.cy = 0;
        GetTextExtentPoint32W(dc, d->items[(size_t)k].c_str(), (int)d->items[(size_t)k].size(), &sz);
        RECT r;
        r.left = x;
        r.right = x + sz.cx + pad * 2;
        if (k == d->sel) {
            r.left -= 2;
            r.right += 2;
            r.top = 0;
            r.bottom = y0 + 1;
        } else {
            r.top = 2;
            r.bottom = y0;
        }
        out.push_back(r);
        x += sz.cx + pad * 2;
    }
    SelectObject(dc, old);
    ReleaseDC(hwnd, dc);
}

static void TmrTabsRegion(HWND hwnd, TmrTabs* d) {
    RECT cr;
    GetClientRect(hwnd, &cr);
    int W = cr.right, H = cr.bottom;
    std::vector<RECT> tabs;
    TmrTabsLayout(hwnd, d, tabs);
    int y0 = d->tabH - 1;
    HRGN rg = CreateRectRgn(0, 0, W, y0 + 2);
    int parts[3][4] = { { 0, y0, 2, H }, { W - 2, y0, W, H }, { 0, H - 2, W, H } };
    for (int k = 0; k < 3; ++k) {
        HRGN p = CreateRectRgn(parts[k][0], parts[k][1], parts[k][2], parts[k][3]);
        CombineRgn(rg, rg, p, RGN_OR);
        DeleteObject(p);
    }
    SetWindowRgn(hwnd, rg, TRUE);   // 區域交給系統管理，不需要自己釋放
}

static void TmrTabsFill(HDC dc, int l, int t, int r, int b, COLORREF col) {
    if (r <= l || b <= t) return;
    RECT rc;
    rc.left = l;
    rc.top = t;
    rc.right = r;
    rc.bottom = b;
    SetDCBrushColor(dc, col);
    FillRect(dc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
}

static LRESULT CALLBACK TmrTabsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    TmrTabs* d = (TmrTabs*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_NCCREATE:
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR) new TmrTabs());
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_NCDESTROY:
        delete d;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    if (!d) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_SETFONT:
        d->font = (HFONT)wp;
        TmrTabsRegion(hwnd, d);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_SIZE:
        TmrTabsRegion(hwnd, d);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case TMT_ADD:
        d->items.push_back((LPCWSTR)lp);
        d->shown = (int)d->items.size();
        TmrTabsRegion(hwnd, d);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case TMT_SETCOUNT:
        d->shown = std::max(0, std::min((int)wp, (int)d->items.size()));
        if (d->sel >= d->shown) d->sel = 0;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case TMT_SETSEL:
        d->sel = std::max(0, std::min((int)wp, std::max(0, d->shown - 1)));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case TMT_GETSEL:
        return d->sel;
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        std::vector<RECT> tabs;
        TmrTabsLayout(hwnd, d, tabs);
        for (size_t k = 0; k < tabs.size(); ++k) {
            POINT p;
            p.x = x;
            p.y = y;
            if (PtInRect(&tabs[k], p) && (int)k != d->sel) {
                d->sel = (int)k;
                InvalidateRect(hwnd, NULL, FALSE);
                HWND parent = GetParent(hwnd);
                if (parent) SendMessageW(parent, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), TMN_SEL), (LPARAM)hwnd);
                break;
            }
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT cr;
        GetClientRect(hwnd, &cr);
        int W = cr.right, H = cr.bottom;
        std::vector<RECT> tabs;
        TmrTabsLayout(hwnd, d, tabs);
        int y0 = d->tabH - 1;
        COLORREF face = GetSysColor(COLOR_BTNFACE), hi = GetSysColor(COLOR_3DHILIGHT), sh = GetSysColor(COLOR_3DSHADOW), dk = GetSysColor(COLOR_3DDKSHADOW);
        TmrTabsFill(dc, 0, 0, W, H, face);
        // 頁面的外框：上緣 (選中的標籤下方除外)、左、右、下
        TmrTabsFill(dc, 0, y0, W, y0 + 1, hi);
        TmrTabsFill(dc, 0, y0, 1, H, hi);
        TmrTabsFill(dc, W - 1, y0, W, H, dk);
        TmrTabsFill(dc, W - 2, y0 + 1, W - 1, H - 1, sh);
        TmrTabsFill(dc, 0, H - 1, W, H, dk);
        TmrTabsFill(dc, 1, H - 2, W - 1, H - 1, sh);
        HGDIOBJ old = SelectObject(dc, d->font ? (HGDIOBJ)d->font : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
        for (int pass = 0; pass < 2; ++pass) {   // 先畫未選中的標籤，最後畫選中的 (蓋在最上面)
            for (size_t k = 0; k < tabs.size(); ++k) {
                bool selected = ((int)k == d->sel);
                if (selected != (pass == 1)) continue;
                const RECT& r = tabs[k];
                TmrTabsFill(dc, r.left, r.top, r.right, r.bottom, face);
                TmrTabsFill(dc, r.left, r.top + 1, r.left + 1, r.bottom, hi);        // 左
                TmrTabsFill(dc, r.left + 1, r.top, r.right - 1, r.top + 1, hi);      // 上
                TmrTabsFill(dc, r.right - 1, r.top + 1, r.right, r.bottom, dk);      // 右 (外)
                TmrTabsFill(dc, r.right - 2, r.top + 1, r.right - 1, r.bottom, sh);  // 右 (內)
                RECT tr = r;
                if (!selected) tr.top += 1;
                DrawTextW(dc, d->items[k].c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }
        SelectObject(dc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void TmrRegisterTabBar() {
    static bool reg = false;
    if (reg) return;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TmrTabsProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));   // IDC_ARROW
    wc.lpszClassName = L"ClientManagerTabBar";
    RegisterClassExW(&wc);
    reg = true;
}
// ---------------------------------------------------------------------------
//  監控設定視窗：套用 (立即變更監控畫面) / 確定 (儲存到 ini) / 取消 (回復到開啟前的狀態)
// ---------------------------------------------------------------------------
struct OvSettings {
    bool cpu, cpuPct, cpuGhz, ram, ramPct, ramMb, gpu, vram, vramPct, vramMb, fps, latency;
    bool enabled, fgOnly, locked, lockNoBg;
    int layout, limitStyle, intervalMs, fontSize, opacity, cpuMethod, latMethod, x, y;
    unsigned textColor, outlineColor, bgColor;
    std::wstring monitor, separator;
    std::vector<int> order;
};

static OvSettings CaptureOv() {
    OvSettings s;
    s.cpu = g_ovCpu;
    s.cpuPct = g_ovCpuPct;
    s.cpuGhz = g_ovCpuGhz;
    s.ram = g_ovRam;
    s.ramPct = g_ovRamPct;
    s.ramMb = g_ovRamMb;
    s.gpu = g_ovGpu;
    s.vram = g_ovVram;
    s.vramPct = g_ovVramPct;
    s.vramMb = g_ovVramMb;
    s.fps = g_ovFps;
    s.latency = g_ovLatency;
    s.enabled = g_ovEnabled;
    s.fgOnly = g_ovFgOnly;
    s.locked = g_ovLocked;
    s.lockNoBg = g_ovLockNoBg;
    s.layout = g_ovLayout;
    s.limitStyle = g_ovLimitStyle;
    s.intervalMs = g_ovIntervalMs;
    s.fontSize = g_ovFontSize;
    s.opacity = g_ovOpacity;
    s.x = g_ovX;
    s.y = g_ovY;
    s.textColor = g_ovTextColor;
    s.outlineColor = g_ovOutlineColor;
    s.bgColor = g_ovBgColor;
    s.monitor = g_ovMonitor;
    s.cpuMethod = g_ovCpuMethod;
    s.latMethod = g_ovLatMethod;
    s.separator = g_ovSeparator;
    s.order = g_ovOrder;
    return s;
}

static void ApplyOvSettings(const OvSettings& s) {
    g_ovCpu = s.cpu;
    g_ovCpuPct = s.cpuPct;
    g_ovCpuGhz = s.cpuGhz;
    g_ovRam = s.ram;
    g_ovRamPct = s.ramPct;
    g_ovRamMb = s.ramMb;
    g_ovGpu = s.gpu;
    g_ovVram = s.vram;
    g_ovVramPct = s.vramPct;
    g_ovVramMb = s.vramMb;
    g_ovFps = s.fps;
    g_ovLatency = s.latency;
    g_ovEnabled = s.enabled;
    g_ovFgOnly = s.fgOnly;
    g_ovLocked = s.locked;
    g_ovLockNoBg = s.lockNoBg;
    g_ovLayout = s.layout;
    g_ovLimitStyle = s.limitStyle;
    g_ovIntervalMs = s.intervalMs;
    g_ovFontSize = s.fontSize;
    g_ovOpacity = s.opacity;
    g_ovTextColor = s.textColor;
    g_ovOutlineColor = s.outlineColor;
    g_ovBgColor = s.bgColor;
    if (g_ovX != s.x || g_ovY != s.y || g_ovMonitor != s.monitor) g_ovPosDirty = true;   // 位置有變 (例如取消時回復)
    g_ovX = s.x;
    g_ovY = s.y;
    g_ovMonitor = s.monitor;
    g_ovCpuMethod = s.cpuMethod;
    g_ovLatMethod = s.latMethod;
    g_ovSeparator = s.separator;
    g_ovOrder = s.order;
}

// 立即反映到監控畫面 (不寫入 ini)
static void OverlayRefresh() {
    if (g_monWake) SetEvent(g_monWake);   // 取樣執行緒依新的項目 / 頻率重新取樣
    UpdateFpsSession();
    ApplyOverlayLockStyle();
    g_ovLastSig.clear();
    UpdateOverlayVisibility();
    if (g_ovHwnd && IsWindowVisible(g_ovHwnd)) RenderOverlay(true);
}

static void OverlayChanged() {
    SaveOverlaySettings();
    OverlayRefresh();
}

// ===========================================================================
//  放大鏡：即時放大滑鼠指標附近的區域
//  * 以 GDI 從螢幕擷取「指標為中心」的 擷取範圍 x 擷取範圍 像素，再用 GDI+ 放大成 視窗大小 = 擷取範圍 x 倍率 的方形視窗
//  * 視窗是逐像素透明的分層視窗，滑鼠穿透、不搶焦點，並用 SetWindowDisplayAffinity 排除在擷取之外 (不會擷取到自己)
//  * 位置：出現在「滑鼠朝向所在螢幕中心」的那一側 (水平 / 垂直各自判斷)，碰到螢幕邊界時翻到另一側
//  * 只有啟用時才有視窗與計時器；畫面沒有變化 (滑鼠沒動、像素沒變) 時不重繪，不佔 CPU
//  * 只在 UI 執行緒使用
// ===========================================================================
static const int kMagMinRange = 10, kMagMaxRange = 200;
static const int kMagMinZoom10 = 15, kMagMaxZoom10 = 160;   // 倍率以 10 倍的整數儲存：1.5x ~ 16x
static const int kMagZoomPresets[] = { 15, 20, 25, 30, 40, 50, 60, 80, 100, 120, 160 };
static const int kMagZoomPresetCount = (int)(sizeof(kMagZoomPresets) / sizeof(kMagZoomPresets[0]));
static const int kMagFpsPresets[] = { 15, 30, 60 };
static const int kMagFpsPresetCount = (int)(sizeof(kMagFpsPresets) / sizeof(kMagFpsPresets[0]));

struct MagCfg {
    bool master;           // 總開關
    int range;             // 擷取範圍 (邊長，像素)
    int zoom10;            // 放大倍率 x 10
    int smooth;            // 0 = 最近鄰 (無模糊)，1 = 平滑
    int gap;               // 與滑鼠的距離 (像素)
    int fps;               // 更新頻率 (每秒幾次)
    bool cross;            // 中心十字準線
    unsigned crossColor;   // 0xRRGGBB
    int crossWidth;        // 十字準線粗細 (像素)
    bool info;             // 顯示指標座標與色碼
    int maxSize;           // 視窗大小上限 (像素，設定檔)
    bool layered;          // 擷取時包含分層視窗 (設定檔)
    bool avoid;            // 距離小於擷取範圍的一半時自動拉開，避免擷取到放大鏡視窗 (設定檔)
    bool pick;             // 顯示座標與色碼時，按滑鼠中鍵進入取色模式
};
static MagCfg g_mag = { false, 50, 40, 0, 24, 15, false, 0xFF0000u, 1, false, 600, false, true, true };

// 視窗大小 = 擷取範圍 x 倍率，不可超過上限：超過時縮小擷取範圍 (倍率不變)
static int MagEffRange() {
    int lim = g_mag.maxSize * 10 / std::max(1, g_mag.zoom10);
    return std::max(5, std::min(g_mag.range, lim));
}

static int MagWinSize() {
    return std::max(8, (MagEffRange() * g_mag.zoom10 + 5) / 10);
}

// 實際與滑鼠的距離：開啟 MagAvoidOverlap 時，距離小於擷取範圍的一半就自動拉開，讓擷取範圍不包含放大鏡視窗
static int MagEffGap() {
    int gap = g_mag.gap;
    if (g_mag.avoid) gap = std::max(gap, MagEffRange() / 2 + 1);
    return gap;
}

static std::wstring MagZoomNum(int z10) {   // 設定檔的格式：4 / 1.5
    wchar_t b[24];
    if (z10 % 10 == 0) wsprintfW(b, L"%d", z10 / 10);
    else wsprintfW(b, L"%d.%d", z10 / 10, z10 % 10);
    return b;
}

static std::wstring MagZoomText(int z10) {   // 顯示用：4x / 1.5x
    return MagZoomNum(z10) + L"x";
}

static int MagParseZoom(const wchar_t* s, int def) {   // 接受 4、1.5、2,5；只取小數第一位
    int ip = 0, frac = 0;
    bool any = false;
    while (*s == L' ') ++s;
    while (*s >= L'0' && *s <= L'9') {
        ip = std::min(1000, ip * 10 + (*s - L'0'));
        any = true;
        ++s;
    }
    if (*s == L'.' || *s == L',') {
        ++s;
        if (*s >= L'0' && *s <= L'9') {
            frac = *s - L'0';
            any = true;
        }
    }
    if (!any) return def;
    return std::max(kMagMinZoom10, std::min(kMagMaxZoom10, ip * 10 + frac));
}

static void MagLoadSettings() {
    g_mag.master = IniBool(L"MagMaster", 0);
    g_mag.range = IniInt(L"MagRange", 50, kMagMinRange, kMagMaxRange);
    wchar_t zb[32];
    zb[0] = 0;
    GetPrivateProfileStringW(L"Settings", L"MagZoom", L"4", zb, 32, g_iniPath.c_str());
    g_mag.zoom10 = MagParseZoom(zb, 40);
    g_mag.smooth = IniInt(L"MagSmooth", 0, 0, 1);
    g_mag.gap = IniInt(L"MagGap", 24, 0, 200);
    g_mag.fps = IniInt(L"MagFps", 15, 5, 60);
    g_mag.cross = IniBool(L"MagCross", 0);
    g_mag.crossColor = IniColor(L"MagCrossColor", 0xFF0000u);
    g_mag.crossWidth = IniInt(L"MagCrossWidth", 1, 1, 5);
    g_mag.info = IniBool(L"MagInfo", 0);
    g_mag.maxSize = IniInt(L"MagMaxSize", 600, 100, 1200);
    g_mag.layered = IniBool(L"MagCaptureLayered", 0);
    g_mag.avoid = IniBool(L"MagAvoidOverlap", 1);
    g_mag.pick = IniBool(L"MagPickMode", 1);
}

static void MagSaveAll() {
    SaveInt(L"MagMaster", g_mag.master ? 1 : 0);
    SaveInt(L"MagRange", g_mag.range);
    SaveString(L"MagZoom", MagZoomNum(g_mag.zoom10));
    SaveInt(L"MagSmooth", g_mag.smooth);
    SaveInt(L"MagGap", g_mag.gap);
    SaveInt(L"MagFps", g_mag.fps);
    SaveInt(L"MagCross", g_mag.cross ? 1 : 0);
    SaveString(L"MagCrossColor", Hex6(g_mag.crossColor));
    SaveInt(L"MagCrossWidth", g_mag.crossWidth);
    SaveInt(L"MagInfo", g_mag.info ? 1 : 0);
    SaveInt(L"MagAvoidOverlap", g_mag.avoid ? 1 : 0);
    SaveInt(L"MagPickMode", g_mag.pick ? 1 : 0);
}

// 設定檔裡還沒有的項目補上完整的預設值 (已經有的不動，保留使用者加的註解)
static void MagSaveMissing() {
    if (!IniHasS(L"Settings", L"MagMaster")) SaveInt(L"MagMaster", g_mag.master ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagRange")) SaveInt(L"MagRange", g_mag.range);
    if (!IniHasS(L"Settings", L"MagZoom")) SaveString(L"MagZoom", MagZoomNum(g_mag.zoom10));
    if (!IniHasS(L"Settings", L"MagSmooth")) SaveInt(L"MagSmooth", g_mag.smooth);
    if (!IniHasS(L"Settings", L"MagGap")) SaveInt(L"MagGap", g_mag.gap);
    if (!IniHasS(L"Settings", L"MagFps")) SaveInt(L"MagFps", g_mag.fps);
    if (!IniHasS(L"Settings", L"MagCross")) SaveInt(L"MagCross", g_mag.cross ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagCrossColor")) SaveString(L"MagCrossColor", Hex6(g_mag.crossColor));
    if (!IniHasS(L"Settings", L"MagCrossWidth")) SaveInt(L"MagCrossWidth", g_mag.crossWidth);
    if (!IniHasS(L"Settings", L"MagInfo")) SaveInt(L"MagInfo", g_mag.info ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagMaxSize")) SaveInt(L"MagMaxSize", g_mag.maxSize);
    if (!IniHasS(L"Settings", L"MagCaptureLayered")) SaveInt(L"MagCaptureLayered", g_mag.layered ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagAvoidOverlap")) SaveInt(L"MagAvoidOverlap", g_mag.avoid ? 1 : 0);
    if (!IniHasS(L"Settings", L"MagPickMode")) SaveInt(L"MagPickMode", g_mag.pick ? 1 : 0);
}

// ---- 執行階段 ----
static HWND g_magHwnd = NULL;
static bool g_magClassReg = false, g_magAffOk = false, g_magDirty = true, g_magHaveLast = false, g_magShown = false;
static HDC g_magDc = NULL;          // 放大鏡視窗的畫面 (32bpp 預乘 Alpha DIB)
static HBITMAP g_magDib = NULL;
static HGDIOBJ g_magOld = NULL;
static void* g_magBits = NULL;
static int g_magDibW = 0;
static HDC g_magCapDc = NULL;       // 螢幕擷取 (範圍 x 範圍)
static HBITMAP g_magCapDib = NULL;
static HGDIOBJ g_magCapOld = NULL;
static void* g_magCapBits = NULL;
static int g_magCapN = 0;
static std::vector<unsigned> g_magPrev;   // 上一次擷取的像素：沒有變化就不重繪
static POINT g_magLast = { 0, 0 };
static unsigned g_magTick = 0;
static HWND g_magInfoHwnd = NULL;   // 座標 / 色碼的小視窗 (放大鏡視窗外側)
static bool g_magInfoShown = false, g_magInfoAffOk = false;
static HDC g_magInfoDc = NULL;
static HBITMAP g_magInfoDib = NULL;
static HGDIOBJ g_magInfoOld = NULL;
static void* g_magInfoBits = NULL;
static int g_magInfoDibW = 0, g_magInfoDibH = 0;
static int g_magInfoFp = 0, g_magInfoW = 0, g_magInfoH = 0;   // 字體大小與能容納所有文字的固定大小

// ---- 取色模式 (按滑鼠中鍵進入)：放大鏡與輔助視窗固定，輔助視窗可點擊 RGB / HEX 複製 ----
#define WM_MAG_PICKTOGGLE (WM_APP + 30)   // 中鍵勾點通知：進入 / 結束取色模式
static std::wstring g_magInfoTitle;                       // 量過寬度的標題文字 (語言改變時重新量)
static bool g_magPick = false;                            // 取色模式中
static int g_magPickHover = 0;                            // 滑鼠所在：0 = 無，1 = RGB，2 = HEX，3 = X 按鈕
static RECT g_magPickRgbRc = { 0, 0, 0, 0 }, g_magPickHexRc = { 0, 0, 0, 0 }, g_magPickCloseRc = { 0, 0, 0, 0 };   // 輔助視窗內的範圍 (視窗座標)
static POINT g_magRenPt = { 0, 0 }, g_magRenSq = { 0, 0 }, g_magInfoPos = { 0, 0 };   // 最後一次繪製的資料 (指標、放大鏡位置、輔助視窗位置)，取色模式用它重繪
static int g_magRenW = 0, g_magRenR = 0, g_magRenG = 0, g_magRenB = 0, g_magInfoCurH = 0;
static HHOOK g_magPickHook = NULL;                        // 偵測滑鼠中鍵的全域滑鼠勾點 (只在需要時安裝)
static bool g_magPickEatUp = false;                       // 進入 / 結束取色模式的那次中鍵按下被吃掉，放開也要吃掉
static HWND g_magTipHwnd = NULL;                          // 「已複製」提示小視窗

// 排除在擷取之外 (Windows 10 2004 以上)；較舊的系統退而求其次，只讓視窗在擷取畫面中變黑
static bool MagSetAffinity(HWND h) {
    typedef BOOL (WINAPI* pfnSetWDA)(HWND, DWORD);
    static pfnSetWDA fn = (pfnSetWDA)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowDisplayAffinity");
    if (!fn) return false;
    if (fn(h, 0x00000011)) return true;   // WDA_EXCLUDEFROMCAPTURE
    return fn(h, 0x00000001) != FALSE;    // WDA_MONITOR
}

static void MagInfoFreeDib() {
    if (g_magInfoDc) {
        if (g_magInfoDib) {
            SelectObject(g_magInfoDc, g_magInfoOld);
            DeleteObject(g_magInfoDib);
        }
        DeleteDC(g_magInfoDc);
    }
    g_magInfoDc = NULL;
    g_magInfoDib = NULL;
    g_magInfoOld = NULL;
    g_magInfoBits = NULL;
    g_magInfoDibW = 0;
    g_magInfoDibH = 0;
}

static void MagFreeDibs() {
    MagInfoFreeDib();
    if (g_magDc) {
        if (g_magDib) {
            SelectObject(g_magDc, g_magOld);
            DeleteObject(g_magDib);
        }
        DeleteDC(g_magDc);
    }
    g_magDc = NULL;
    g_magDib = NULL;
    g_magOld = NULL;
    g_magBits = NULL;
    g_magDibW = 0;
    if (g_magCapDc) {
        if (g_magCapDib) {
            SelectObject(g_magCapDc, g_magCapOld);
            DeleteObject(g_magCapDib);
        }
        DeleteDC(g_magCapDc);
    }
    g_magCapDc = NULL;
    g_magCapDib = NULL;
    g_magCapOld = NULL;
    g_magCapBits = NULL;
    g_magCapN = 0;
    std::vector<unsigned>().swap(g_magPrev);
}

static bool MagEnsureCap(int n) {
    if (g_magCapDib && g_magCapN == n) return true;
    if (!g_magCapDc) {
        HDC s = GetDC(NULL);
        g_magCapDc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!g_magCapDc) return false;
    }
    if (g_magCapDib) {
        SelectObject(g_magCapDc, g_magCapOld);
        DeleteObject(g_magCapDib);
        g_magCapDib = NULL;
        g_magCapBits = NULL;
    }
    void* bits = NULL;
    HBITMAP d = CreateDib32(g_magCapDc, n, n, &bits);
    if (!d || !bits) {
        if (d) DeleteObject(d);
        g_magCapN = 0;
        return false;
    }
    g_magCapDib = d;
    g_magCapBits = bits;
    g_magCapOld = SelectObject(g_magCapDc, d);
    g_magCapN = n;
    g_magPrev.clear();
    return true;
}

static bool MagEnsureWinDib(int w) {
    if (g_magDib && g_magDibW == w) return true;
    if (!g_magDc) {
        HDC s = GetDC(NULL);
        g_magDc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!g_magDc) return false;
    }
    if (g_magDib) {
        SelectObject(g_magDc, g_magOld);
        DeleteObject(g_magDib);
        g_magDib = NULL;
        g_magBits = NULL;
    }
    void* bits = NULL;
    HBITMAP d = CreateDib32(g_magDc, w, w, &bits);
    if (!d || !bits) {
        if (d) DeleteObject(d);
        g_magDibW = 0;
        return false;
    }
    g_magDib = d;
    g_magBits = bits;
    g_magOld = SelectObject(g_magDc, d);
    g_magDibW = w;
    return true;
}

// 滑鼠所在螢幕的範圍
static RECT MagMonRect(POINT pt) {
    HMONITOR hm = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT mr;
    if (GetMonitorInfoW(hm, &mi)) {
        mr = mi.rcMonitor;
    } else {
        mr.left = 0;
        mr.top = 0;
        mr.right = GetSystemMetrics(SM_CXSCREEN);
        mr.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    return mr;
}

// 視窗的左上角：出現在滑鼠朝向所在螢幕中心的那一側 (水平 / 垂直各自判斷)；
// 放不下就翻到另一側，兩側都放不下才夾在螢幕範圍內。
// 距離小於擷取範圍的一半時自動拉開 (MagAvoidOverlap)，這樣擷取範圍不會包含放大鏡視窗
static POINT MagPlace(POINT pt, int w) {
    RECT mr = MagMonRect(pt);
    int gap = MagEffGap();
    auto axis = [&](int p, int lo, int hi) -> int {
        int c = (lo + hi) / 2;
        bool toPos = (p < c);                                // 滑鼠在中心的前 / 上方 -> 放大鏡放在後 / 下方 (朝向中心)
        int a = toPos ? p + gap : p - gap - w;               // 優先的位置
        int b = toPos ? p - gap - w : p + gap;               // 另一側
        if (a >= lo && a + w <= hi) return a;
        if (b >= lo && b + w <= hi) return b;
        int v = a;
        if (v + w > hi) v = hi - w;
        if (v < lo) v = lo;
        return v;
    };
    POINT r;
    r.x = axis(pt.x, mr.left, mr.right);
    r.y = axis(pt.y, mr.top, mr.bottom);
    return r;
}

// 座標 / 色碼視窗的左上角：在放大鏡視窗的外側，和放大鏡的位置規則相同 (朝向螢幕中心的上方或下方)，
// 水平置中對齊放大鏡；放不下就翻到另一側
static POINT MagPlaceInfo(POINT pt, POINT sq, int w, int iw, int ih) {
    RECT mr = MagMonRect(pt);
    const int sp = 4;
    bool below = (pt.y < (mr.top + mr.bottom) / 2);
    int yb = sq.y + w + sp, ya = sq.y - sp - ih;
    int y = below ? yb : ya, y2 = below ? ya : yb;
    if (!(y >= mr.top && y + ih <= mr.bottom)) {
        if (y2 >= mr.top && y2 + ih <= mr.bottom) {
            y = y2;
        } else {
            if (y + ih > mr.bottom) y = mr.bottom - ih;
            if (y < mr.top) y = mr.top;
        }
    }
    int x = sq.x + (w - iw) / 2;
    if (x + iw > mr.right) x = mr.right - iw;
    if (x < mr.left) x = mr.left;
    POINT r;
    r.x = x;
    r.y = y;
    return r;
}

// ---- 座標 / 色碼：放大鏡視窗外側的小視窗 (半透明深色背景，寬度固定為能容納所有文字) ----
static bool MagEnsureInfoWindow() {
    if (g_magInfoHwnd) return true;
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerMagnifier", L"ClientManagerMagnifierInfo", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!h) return false;
    g_magInfoHwnd = h;
    g_magInfoShown = false;
    g_magInfoAffOk = MagSetAffinity(h);
    ExcludeFromPeek(h);
    return true;
}

static void MagInfoHide() {
    if (g_magInfoHwnd && g_magInfoShown) {
        ShowWindow(g_magInfoHwnd, SW_HIDE);
        g_magInfoShown = false;
    }
}

static void MagInfoDestroy() {
    if (g_magInfoHwnd) {
        DestroyWindow(g_magInfoHwnd);
        g_magInfoHwnd = NULL;
    }
    g_magInfoShown = false;
    g_magInfoAffOk = false;
    MagInfoFreeDib();
}

static bool MagEnsureInfoDib(int w, int h) {
    if (g_magInfoDib && g_magInfoDibW == w && g_magInfoDibH == h) return true;
    if (!g_magInfoDc) {
        HDC s = GetDC(NULL);
        g_magInfoDc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!g_magInfoDc) return false;
    }
    if (g_magInfoDib) {
        SelectObject(g_magInfoDc, g_magInfoOld);
        DeleteObject(g_magInfoDib);
        g_magInfoDib = NULL;
        g_magInfoBits = NULL;
    }
    void* bits = NULL;
    HBITMAP d = CreateDib32(g_magInfoDc, w, h, &bits);
    if (!d || !bits) {
        if (d) DeleteObject(d);
        g_magInfoDibW = 0;
        g_magInfoDibH = 0;
        return false;
    }
    g_magInfoDib = d;
    g_magInfoBits = bits;
    g_magInfoOld = SelectObject(g_magInfoDc, d);
    g_magInfoDibW = w;
    g_magInfoDibH = h;
    return true;
}

static const int kMagInfoPadX = 8, kMagInfoPadY = 5;

// 座標 / 色碼用等寬字型，數字補空白對齊，這樣不論數值是 0 或 255，每個字的位置都固定
static const wchar_t* MagInfoFace() {
    static const wchar_t* face = NULL;
    if (!face) {
        Gdiplus::FontFamily ff(L"Consolas");
        face = ff.IsAvailable() ? L"Consolas" : L"Courier New";
    }
    return face;
}

// 以最長的可能文字 (負號、5 位數座標、RGB 255,255,255) 與取色模式的標題量出固定的視窗寬度，座標變化時視窗不會忽大忽小
static void MagInfoMetrics(int fp) {
    std::wstring title = T(S_MAG_PICK_TITLE);
    if (g_magInfoFp == fp && g_magInfoW > 0 && g_magInfoTitle == title) return;
    Gdiplus::Bitmap tmp(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics mg(&tmp);
    Gdiplus::Font font(MagInfoFace(), (Gdiplus::REAL)fp, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::StringFormat* sf = Gdiplus::StringFormat::GenericTypographic();
    Gdiplus::RectF r1, r2, r3;
    mg.MeasureString(L"X: -0000  Y: -0000", -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &r1);
    mg.MeasureString(L"RGB 255,255,255 #FFFFFF", -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &r2);
    mg.MeasureString(title.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &r3);
    float w1 = r1.Width, w2 = (float)(fp - 1 + 4) + r2.Width;
    float w3 = r3.Width + 2.0f * (float)(fp + 10);   // 標題置中，兩側各留一個 X 按鈕的位置
    g_magInfoW = (int)(std::max(w1, std::max(w2, w3)) + 0.999f) + kMagInfoPadX * 2;
    g_magInfoH = (fp + 4) * 2 + kMagInfoPadY * 2;
    g_magInfoFp = fp;
    g_magInfoTitle = title;
}

// 取色模式多一行標題 (第一行)，高度多一行；其餘和一般模式相同
static void MagRenderInfo(POINT pt, POINT sq, int w, int pr, int pg, int pb) {
    int fp = std::max(11, MulDiv(13, OverlayDpi(), 96));
    MagInfoMetrics(fp);
    int lh = fp + 4;
    int iw = g_magInfoW, ih = g_magInfoH + (g_magPick ? lh : 0);
    if (!MagEnsureInfoWindow() || !MagEnsureInfoDib(iw, ih)) return;
    {
        Gdiplus::Bitmap target(iw, ih, iw * 4, PixelFormat32bppPARGB, (BYTE*)g_magInfoBits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::GraphicsPath bg;
        TmrRoundRect(bg, 0.0f, 0.0f, (float)iw, (float)ih, 6.0f);
        Gdiplus::SolidBrush bb(Gdiplus::Color(200, 20, 20, 20));
        gfx.FillPath(&bb, &bg);
        Gdiplus::Font font(MagInfoFace(), (Gdiplus::REAL)fp, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const Gdiplus::StringFormat* sf = Gdiplus::StringFormat::GenericTypographic();
        Gdiplus::SolidBrush tb(Gdiplus::Color(255, 255, 255, 255));
        gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        int ty = kMagInfoPadY;
        if (g_magPick) {   // 取色模式的第一行：標題置中，右上角是結束的 X 按鈕
            std::wstring title = T(S_MAG_PICK_TITLE);
            Gdiplus::RectF mt;
            gfx.MeasureString(title.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &mt);
            Gdiplus::SolidBrush tt(Gdiplus::Color(255, 255, 224, 130));
            gfx.DrawString(title.c_str(), -1, &font, Gdiplus::PointF(((float)iw - mt.Width) / 2.0f, (Gdiplus::REAL)ty), sf, &tt);
            int bs = fp + 2;
            g_magPickCloseRc.left = iw - 4 - bs;
            g_magPickCloseRc.top = 3;
            g_magPickCloseRc.right = g_magPickCloseRc.left + bs;
            g_magPickCloseRc.bottom = g_magPickCloseRc.top + bs;
            if (g_magPickHover == 3) {
                Gdiplus::GraphicsPath xb;
                TmrRoundRect(xb, (float)g_magPickCloseRc.left, (float)g_magPickCloseRc.top, (float)bs, (float)bs, 3.0f);
                Gdiplus::SolidBrush xbr(Gdiplus::Color(230, 190, 60, 60));
                gfx.FillPath(&xbr, &xb);
            }
            Gdiplus::Pen xp(Gdiplus::Color(255, 255, 255, 255), 1.5f);
            float m = (float)bs * 0.3f;
            float xl = (float)g_magPickCloseRc.left + m, xr = (float)g_magPickCloseRc.right - m;
            float xt = (float)g_magPickCloseRc.top + m, xbm = (float)g_magPickCloseRc.bottom - m;
            gfx.DrawLine(&xp, xl, xt, xr, xbm);
            gfx.DrawLine(&xp, xr, xt, xl, xbm);
            ty += lh;
        }
        wchar_t l1[64], l2[64];
        wsprintfW(l1, L"X: %d  Y: %d", (int)pt.x, (int)pt.y);
        wsprintfW(l2, L"RGB %3d,%3d,%3d #%02X%02X%02X", pr, pg, pb, pr, pg, pb);
        Gdiplus::RectF m1, m2;
        gfx.MeasureString(l1, -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &m1);
        gfx.MeasureString(l2, -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &m2);
        int ss = fp - 1;
        float x1 = ((float)iw - m1.Width) / 2.0f;                       // 兩行文字都水平置中
        float x2 = ((float)iw - ((float)(ss + 4) + m2.Width)) / 2.0f;   // 第二行：色塊 + 文字一起置中
        int tx2 = (int)(x2 + 0.5f);
        gfx.DrawString(l1, -1, &font, Gdiplus::PointF((Gdiplus::REAL)x1, (Gdiplus::REAL)ty), sf, &tb);
        int sy = ty + lh;
        Gdiplus::SolidBrush swb(Gdiplus::Color(255, (BYTE)pr, (BYTE)pg, (BYTE)pb));
        gfx.FillRectangle(&swb, tx2, sy + 1, ss, ss);
        Gdiplus::Pen swp(Gdiplus::Color(255, 255, 255, 255), 1.0f);
        gfx.DrawRectangle(&swp, tx2, sy + 1, ss - 1, ss - 1);
        gfx.DrawString(l2, -1, &font, Gdiplus::PointF((Gdiplus::REAL)(tx2 + ss + 4), (Gdiplus::REAL)sy), sf, &tb);
        if (g_magPick) {   // 取色模式：RGB 與 HEX 兩段文字的範圍 (等寬字型，每個字一樣寬)，滑鼠移上去時用方框標注
            float adv = m2.Width / (float)lstrlenW(l2);
            float tx = (float)(tx2 + ss + 4);
            auto tok = [&](int c0, int c1) {
                RECT r;
                r.left = (LONG)(tx + adv * (float)c0) - 3;
                r.right = (LONG)(tx + adv * (float)c1 + 0.999f) + 3;
                r.top = sy - 1;
                r.bottom = sy + fp + 3;
                return r;
            };
            g_magPickRgbRc = tok(0, 15);    // "RGB 255,255,255"
            g_magPickHexRc = tok(16, 23);   // "#FFFFFF"
            const RECT* hv = (g_magPickHover == 1) ? &g_magPickRgbRc : (g_magPickHover == 2) ? &g_magPickHexRc : NULL;
            if (hv) {
                Gdiplus::GraphicsPath hp;
                TmrRoundRect(hp, (float)hv->left, (float)hv->top, (float)(hv->right - hv->left), (float)(hv->bottom - hv->top), 3.0f);
                Gdiplus::SolidBrush hf(Gdiplus::Color(40, 255, 255, 255));
                gfx.FillPath(&hf, &hp);
                Gdiplus::Pen hpn(Gdiplus::Color(255, 255, 214, 90), 1.5f);
                gfx.DrawPath(&hpn, &hp);
            }
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT pos = MagPlaceInfo(pt, sq, w, iw, ih);
    g_magInfoPos = pos;
    g_magInfoCurH = ih;
    SIZE size;
    size.cx = iw;
    size.cy = ih;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(g_magInfoHwnd, sdc, &pos, &size, g_magInfoDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    if (!g_magInfoShown) {
        ShowWindow(g_magInfoHwnd, SW_SHOWNA);
        SetWindowPos(g_magInfoHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        g_magInfoShown = true;
    }
    if (!g_magInfoAffOk) g_magInfoAffOk = MagSetAffinity(g_magInfoHwnd);
}

// ---- 取色模式的輔助函式 ----
static void MagPickRedraw() {   // 用固定的資料重繪輔助視窗 (滑鼠移入 / 移出方框時)
    if (g_magPick) MagRenderInfo(g_magRenPt, g_magRenSq, g_magRenW, g_magRenR, g_magRenG, g_magRenB);
}

static int MagPickHit(int x, int y) {   // 1 = RGB，2 = HEX，3 = X 按鈕
    POINT p;
    p.x = x;
    p.y = y;
    if (PtInRect(&g_magPickCloseRc, p)) return 3;
    if (PtInRect(&g_magPickRgbRc, p)) return 1;
    if (PtInRect(&g_magPickHexRc, p)) return 2;
    return 0;
}

static void MagPickTipHide() {
    if (g_magInfoHwnd) KillTimer(g_magInfoHwnd, 2);
    if (g_magTipHwnd) {
        DestroyWindow(g_magTipHwnd);
        g_magTipHwnd = NULL;
    }
}

// 複製後在被點的方框旁短暫顯示「已複製」(樣式同計時工具分段複製)：放在輔助視窗的外側 (遠離放大鏡的一邊)，
// 水平對齊被複製的那一段；外側放不下就放在輔助視窗的右側 (再放不下放左側)
static void MagPickTipShow(int which) {
    if (!g_magInfoHwnd) return;
    const RECT rc = (which == 1) ? g_magPickRgbRc : g_magPickHexRc;
    int fp = std::max(11, MulDiv(13, OverlayDpi(), 96));
    std::wstring ct = T(S_TMR_LAP_COPIED);
    Gdiplus::Font font(MagInfoFace(), (Gdiplus::REAL)fp, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::StringFormat* sf = Gdiplus::StringFormat::GenericTypographic();
    Gdiplus::RectF mt;
    {
        Gdiplus::Bitmap tmp(1, 1, PixelFormat32bppPARGB);
        Gdiplus::Graphics mg(&tmp);
        mg.MeasureString(ct.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), sf, &mt);
    }
    int pw = (int)(mt.Width + 0.999f) + 12, ph = fp + 8;
    RECT mr = MagMonRect(g_magRenPt);
    int iw = g_magInfoW, ih = g_magInfoCurH;
    bool below = g_magInfoPos.y > g_magRenSq.y;   // 輔助視窗在放大鏡下方：外側就是更下方
    int x = g_magInfoPos.x + (rc.left + rc.right) / 2 - pw / 2;
    int y = below ? g_magInfoPos.y + ih + 4 : g_magInfoPos.y - 4 - ph;
    if (x + pw > mr.right) x = mr.right - pw;
    if (x < mr.left) x = mr.left;
    if (y < mr.top || y + ph > mr.bottom) {
        x = g_magInfoPos.x + iw + 4;
        if (x + pw > mr.right) x = g_magInfoPos.x - 4 - pw;
        y = g_magInfoPos.y + rc.top + ((rc.bottom - rc.top) - ph) / 2;
        if (y < mr.top) y = mr.top;
        if (y + ph > mr.bottom) y = mr.bottom - ph;
    }
    if (!g_magTipHwnd) {
        DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
        g_magTipHwnd = CreateWindowExW(ex, L"MabinogiClientManagerMagnifier", L"ClientManagerMagnifierTip", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
        if (!g_magTipHwnd) return;
        MagSetAffinity(g_magTipHwnd);
        ExcludeFromPeek(g_magTipHwnd);
    }
    HDC sdc = GetDC(NULL);
    HDC mdc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = mdc ? CreateDib32(mdc, pw, ph, &bits) : NULL;
    if (dib && bits) {
        HGDIOBJ old = SelectObject(mdc, dib);
        {
            Gdiplus::Bitmap target(pw, ph, pw * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Gdiplus::Graphics gfx(&target);
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::GraphicsPath pp;
            TmrRoundRect(pp, 0.0f, 0.0f, (float)pw, (float)ph, 4.0f);
            Gdiplus::SolidBrush pbg(Gdiplus::Color(240, 35, 85, 50));
            gfx.FillPath(&pbg, &pp);
            gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            Gdiplus::SolidBrush ptx(Gdiplus::Color(255, 170, 255, 170));
            gfx.DrawString(ct.c_str(), -1, &font, Gdiplus::PointF(6.0f, 4.0f), sf, &ptx);
            gfx.Flush(Gdiplus::FlushIntentionSync);
        }
        POINT pos;
        pos.x = x;
        pos.y = y;
        SIZE size;
        size.cx = pw;
        size.cy = ph;
        POINT src;
        src.x = 0;
        src.y = 0;
        BLENDFUNCTION bf;
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = 255;
        bf.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(g_magTipHwnd, sdc, &pos, &size, mdc, &src, 0, &bf, ULW_ALPHA);
        SelectObject(mdc, old);
    }
    if (dib) DeleteObject(dib);
    if (mdc) DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    ShowWindow(g_magTipHwnd, SW_SHOWNA);
    SetWindowPos(g_magTipHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(g_magInfoHwnd, 2, 1500, NULL);   // 約 1.5 秒後消失；再複製一次會重新計時
}

// 複製：RGB 段複製 rgb(R,G,B) (不含空格)，HEX 段複製 XXXXXX (不含 #)
static void MagPickCopy(int which) {
    wchar_t b[40];
    if (which == 1) wsprintfW(b, L"rgb(%d,%d,%d)", g_magRenR, g_magRenG, g_magRenB);
    else wsprintfW(b, L"%02X%02X%02X", g_magRenR, g_magRenG, g_magRenB);
    CopyTextToClipboard(g_magInfoHwnd, b);
    MagPickTipShow(which);
}

// 繪製：擷取的像素放大 -> 十字準線 -> 座標 / 色碼 -> 深色圓弧外框，再用 UpdateLayeredWindow 更新視窗
static void MagRender(POINT pt, int range, int w) {
    if (!MagEnsureWinDib(w)) return;
    int half = range / 2;
    const unsigned* px = (const unsigned*)g_magCapBits;
    unsigned pv = px[(size_t)half * (size_t)range + (size_t)half];   // 指標所在的像素
    int pr = (int)((pv >> 16) & 0xFF), pg = (int)((pv >> 8) & 0xFF), pb = (int)(pv & 0xFF);
    {
        Gdiplus::Bitmap target(w, w, w * 4, PixelFormat32bppPARGB, (BYTE*)g_magBits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float fw = (float)w;
        float R = std::max(6.0f, std::min(16.0f, fw * 0.1f));       // 外框圓角
        float B = (float)std::max(2, std::min(4, w / 40));           // 外框粗細
        Gdiplus::GraphicsPath outer;
        TmrRoundRect(outer, 0.0f, 0.0f, fw, fw, R);
        gfx.SetClip(&outer);

        {   // 放大的畫面：視窗大小 = 擷取範圍 x 倍率，指標所在的像素位於 (half, half)
            Gdiplus::Bitmap cap(range, range, range * 4, PixelFormat32bppRGB, (BYTE*)g_magCapBits);
            gfx.SetInterpolationMode(g_mag.smooth ? Gdiplus::InterpolationModeHighQualityBicubic : Gdiplus::InterpolationModeNearestNeighbor);
            gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            Gdiplus::ImageAttributes ia;
            ia.SetWrapMode(Gdiplus::WrapModeTileFlipXY);   // 平滑縮放時避免邊緣出現半透明的框
            gfx.DrawImage(&cap, Gdiplus::Rect(0, 0, w, w), 0, 0, range, range, Gdiplus::UnitPixel, &ia);
        }

        if (g_mag.cross) {   // 十字準線：穿過指標所在像素的中心
            int cw = std::max(1, std::min(5, g_mag.crossWidth));
            float cf = ((float)half + 0.5f) * fw / (float)range;
            int c0 = (int)cf - (cw - 1) / 2;
            Gdiplus::SolidBrush cbr(Gdiplus::Color(255, (BYTE)((g_mag.crossColor >> 16) & 0xFF), (BYTE)((g_mag.crossColor >> 8) & 0xFF), (BYTE)(g_mag.crossColor & 0xFF)));
            gfx.FillRectangle(&cbr, c0, 0, cw, w);
            gfx.FillRectangle(&cbr, 0, c0, w, cw);
        }

        {   // 深色圓弧外框
            gfx.ResetClip();
            Gdiplus::GraphicsPath ring;
            TmrRoundRect(ring, B * 0.5f, B * 0.5f, fw - B, fw - B, std::max(1.0f, R - B * 0.5f));
            Gdiplus::Pen pen(Gdiplus::Color(255, 30, 30, 30), B);
            gfx.DrawPath(&pen, &ring);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT pos = MagPlace(pt, w);
    SIZE size;
    size.cx = w;
    size.cy = w;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(g_magHwnd, sdc, &pos, &size, g_magDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    if (!g_magShown) {
        ShowWindow(g_magHwnd, SW_SHOWNA);
        SetWindowPos(g_magHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        g_magShown = true;
    }
    if (!g_magAffOk) g_magAffOk = MagSetAffinity(g_magHwnd);   // 內容更新後再試一次 (建立視窗時可能失敗)
    g_magRenPt = pt;   // 取色模式要用這些資料重繪輔助視窗
    g_magRenSq = pos;
    g_magRenW = w;
    g_magRenR = pr;
    g_magRenG = pg;
    g_magRenB = pb;
    if (g_mag.info) MagRenderInfo(pt, pos, w, pr, pg, pb);
    else MagInfoHide();
}

// 定時更新 (只在啟用時有計時器)：擷取 -> 和上一次比較 -> 有變化才重繪；只有滑鼠移動時只搬移視窗
static void MagTick() {
    if (!g_magHwnd || !g_mag.master) return;
    if (g_magShown && (++g_magTick % 60) == 0) {   // 偶爾重新置頂
        SetWindowPos(g_magHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        if (g_magInfoShown) SetWindowPos(g_magInfoHwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (g_magPick) return;   // 取色模式：畫面固定，不擷取也不重繪
    POINT pt;
    if (!GetCursorPos(&pt)) return;
    int range = MagEffRange(), w = MagWinSize();
    if (!MagEnsureCap(range)) return;
    HDC sdc = GetDC(NULL);
    if (!sdc) return;
    int half = range / 2;
    BitBlt(g_magCapDc, 0, 0, range, range, sdc, pt.x - half, pt.y - half, g_mag.layered ? (SRCCOPY | CAPTUREBLT) : SRCCOPY);
    ReleaseDC(NULL, sdc);
    size_t n = (size_t)range * (size_t)range;
    const unsigned* cur = (const unsigned*)g_magCapBits;
    bool changed = (g_magPrev.size() != n) || memcmp(g_magPrev.data(), cur, n * sizeof(unsigned)) != 0;
    bool moved = !g_magHaveLast || pt.x != g_magLast.x || pt.y != g_magLast.y;
    if (!changed && !moved && !g_magDirty) return;
    if (changed) g_magPrev.assign(cur, cur + n);
    g_magLast = pt;
    g_magHaveLast = true;
    bool full = changed || g_magDirty || (g_mag.info && moved) || !g_magShown;
    g_magDirty = false;
    if (full) {
        MagRender(pt, range, w);
    } else {
        POINT pos = MagPlace(pt, w);
        SetWindowPos(g_magHwnd, NULL, pos.x, pos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

static bool MagPickCanStart() {
    return g_mag.master && g_mag.pick && g_mag.info && g_magHwnd && g_magShown && g_magInfoHwnd && g_magInfoShown;
}

// 結束取色模式：輔助視窗恢復穿透；resume = 恢復即時更新 (輔助視窗回到兩行)
static void MagPickExit(bool resume) {
    if (!g_magPick) return;
    g_magPick = false;
    g_magPickHover = 0;
    MagPickTipHide();
    if (g_magInfoHwnd) {
        LONG_PTR ex = GetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE);
        if (!(ex & WS_EX_TRANSPARENT)) SetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT);
    }
    if (resume && g_magHwnd && g_mag.master) {
        g_magDirty = true;
        MagTick();
    }
}

// 進入取色模式：先用目前的指標位置更新一次，再固定放大鏡與輔助視窗；輔助視窗取消穿透 (仍不搶焦點)，多一行標題與 X 按鈕
static void MagPickEnter() {
    if (g_magPick || !MagPickCanStart()) return;
    g_magDirty = true;
    MagTick();
    if (!MagPickCanStart()) return;
    g_magPick = true;
    g_magPickHover = 0;
    LONG_PTR ex = GetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE);
    if (ex & WS_EX_TRANSPARENT) SetWindowLongPtrW(g_magInfoHwnd, GWL_EXSTYLE, ex & ~(LONG_PTR)WS_EX_TRANSPARENT);
    MagPickRedraw();
}

// 全域滑鼠勾點：只看中鍵。要進入 / 結束取色模式的那次中鍵 (按下與放開) 吃掉，不送給遊戲；其他事件立刻放行。
// 勾點裡只通知視窗，實際的繪製在視窗訊息裡做 (避免勾點逾時)
static LRESULT CALLBACK MagPickMouseHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        if (wp == WM_MBUTTONDOWN) {
            if (g_magPick || MagPickCanStart()) {
                g_magPickEatUp = true;
                if (g_magHwnd) PostMessageW(g_magHwnd, WM_MAG_PICKTOGGLE, 0, 0);
                return 1;
            }
        } else if (wp == WM_MBUTTONUP && g_magPickEatUp) {
            g_magPickEatUp = false;
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

// 只有「放大鏡啟用 + 顯示座標與色碼 + 中鍵取色」時才安裝勾點，其餘時間不佔資源
static void MagPickHookSync() {
    bool want = g_mag.master && g_mag.pick && g_mag.info && g_magHwnd;
    if (want) {
        if (!g_magPickHook) g_magPickHook = SetWindowsHookExW(WH_MOUSE_LL, MagPickMouseHook, g_hInst, 0);
    } else if (g_magPickHook) {
        UnhookWindowsHookEx(g_magPickHook);
        g_magPickHook = NULL;
        g_magPickEatUp = false;
    }
}

static LRESULT CALLBACK MagProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    bool pickWnd = (g_magPick && hwnd == g_magInfoHwnd);   // 取色模式中的輔助視窗要能收到滑鼠
    switch (msg) {
    case WM_TIMER:
        if (wp == 1) MagTick();
        else if (wp == 2) MagPickTipHide();   // 「已複製」提示時間到
        return 0;
    case WM_MAG_PICKTOGGLE:
        if (g_magPick) MagPickExit(true);
        else MagPickEnter();
        return 0;
    case WM_NCHITTEST:
        return pickWnd ? HTCLIENT : HTTRANSPARENT;
    case WM_SETCURSOR:
        if (pickWnd && LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(g_magPickHover ? 32649 : 32512)));   // IDC_HAND / IDC_ARROW
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (pickWnd) {
            TRACKMOUSEEVENT te;
            ZeroMemory(&te, sizeof(te));
            te.cbSize = sizeof(te);
            te.dwFlags = TME_LEAVE;
            te.hwndTrack = hwnd;
            TrackMouseEvent(&te);
            int h = MagPickHit((short)LOWORD(lp), (short)HIWORD(lp));
            if (h != g_magPickHover) {
                g_magPickHover = h;
                MagPickRedraw();
            }
        }
        return 0;
    case WM_MOUSELEAVE:
        if (pickWnd && g_magPickHover) {
            g_magPickHover = 0;
            MagPickRedraw();
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (pickWnd) {
            int h = MagPickHit((short)LOWORD(lp), (short)HIWORD(lp));
            if (h == 3) MagPickExit(true);
            else if (h) MagPickCopy(h);
        }
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool MagEnsureWindow() {
    if (g_magHwnd) return true;
    if (!g_magClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MagProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerMagnifier";
        RegisterClassExW(&wc);
        g_magClassReg = true;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;   // 滑鼠穿透
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerMagnifier", L"ClientManagerMagnifier", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!h) return false;
    g_magHwnd = h;
    g_magShown = false;
    g_magHaveLast = false;
    g_magDirty = true;
    g_magAffOk = MagSetAffinity(h);
    ExcludeFromPeek(h);
    return true;
}

static void MagDestroy() {
    MagPickExit(false);
    if (g_magPickHook) {
        UnhookWindowsHookEx(g_magPickHook);
        g_magPickHook = NULL;
    }
    g_magPickEatUp = false;
    MagInfoDestroy();
    if (g_magHwnd) {
        KillTimer(g_magHwnd, 1);
        DestroyWindow(g_magHwnd);
        g_magHwnd = NULL;
    }
    g_magShown = false;
    g_magHaveLast = false;
    g_magDirty = true;
    g_magAffOk = false;
    MagFreeDibs();
}

// 把目前的設定套用到視窗：沒啟用就釋放視窗與所有暫存 (不佔記憶體與 CPU)
static void MagSync() {
    MagPickExit(false);   // 設定有變動：先結束取色模式
    if (!g_mag.master) {
        MagDestroy();
        return;
    }
    if (!ImgEnsureGdip() || !MagEnsureWindow()) return;
    if (!g_mag.info) MagInfoDestroy();   // 沒有要顯示座標 / 色碼：釋放小視窗
    MagPickHookSync();
    g_magDirty = true;
    SetTimer(g_magHwnd, 1, (UINT)std::max(16, 1000 / std::max(1, g_mag.fps)), NULL);
    MagTick();
}

static void MagShutdown() {
    MagDestroy();
}

// ===========================================================================
//  畫面鏡像：把遊戲視窗客戶區裡的「來源區塊」即時複製到螢幕上的「目的位置」，最多 10 組
//  * 擷取：GDI BitBlt (不含分層視窗：本工具所有疊加視窗都是分層視窗，所以不會被擷取到)；
//    目的視窗另外用 SetWindowDisplayAffinity 排除在擷取之外 (目的視窗落在來源範圍內也不會無限鏡像)
//  * 繪製：GDI+ 縮放到逐像素 Alpha 的分層視窗 (UpdateLayeredWindow)，不透明度用 SourceConstantAlpha
//  * 只有「總開關開啟 + 該組啟用 + 遊戲為前景」時才有計時器、擷取緩衝區與視窗，其餘時間不佔 CPU 與記憶體
//  * 座標：來源以遊戲視窗「客戶區」(不含標題列與邊框) 左上角為原點；目的位置是螢幕絕對座標
//  * 目的視窗只能在「編輯模式」(設定視窗的按鈕) 或輸入座標時移動；編輯模式：綠框 = 來源、藍框 = 目的位置
//  * 獨佔全螢幕 (Direct3D 全螢幕模式) 無法擷取：偵測到就暫停並提示
//  * 只在 UI 執行緒使用
// ===========================================================================
#define WM_SD_MIRCHANGED (WM_APP + 16)   // 畫面鏡像：總開關在視窗外被變更 / 獨佔全螢幕狀態改變，重新載入此頁
#define WM_SD_DYEEDIT (WM_APP + 73)      // 染色小幫手：在畫面上編輯結束 (wp = 1 儲存座標，0 取消)
#define WM_DYEED_END (WM_APP + 74)       // 染色編輯橫幅的按鈕 / Esc：結束編輯 (wp = 1 儲存座標，0 取消)
#define WM_SD_MIREDIT (WM_APP + 17)      // 畫面鏡像：編輯模式結束 (wp = 1 儲存座標，0 取消)
#define WM_MIR_EDITEND (WM_APP + 18)     // 編輯橫幅的按鈕：結束編輯模式 (wp = 1 儲存座標，0 取消)

static const int kMirGroups = 10;
static const int kMirMinZoom100 = 10, kMirMaxZoom100 = 1600;   // 放大比例以 100 倍的整數儲存：0.1x ~ 16x
static const int kMirMaxSide = 8192;                           // 目的端單邊的最大像素數
static const long long kMirMaxPixels = 8LL * 1024 * 1024;      // 目的端的最大像素數 (限制記憶體用量)
static const int kMirZoomPresets[] = { 50, 100, 150, 200, 300, 400, 800 };
static const int kMirZoomPresetCount = (int)(sizeof(kMirZoomPresets) / sizeof(kMirZoomPresets[0]));
static const int kMirFpsPresets[] = { 5, 10, 15, 30, 60 };
static const int kMirFpsPresetCount = (int)(sizeof(kMirFpsPresets) / sizeof(kMirFpsPresets[0]));
static const int kMirOpacityPresets[] = { 100, 90, 80, 70, 60, 50, 40, 30, 20, 10 };
static const int kMirOpacityPresetCount = (int)(sizeof(kMirOpacityPresets) / sizeof(kMirOpacityPresets[0]));

struct MirCfg {
    bool enabled;
    std::wstring name;
    int sx, sy, sw, sh;      // 來源：客戶區座標與大小 (像素)
    int refW, refH;          // 儲存來源當下的遊戲客戶區大小 (依比例模式的基準；0 = 未知，視為固定像素)
    int scaleMode;           // 視窗縮放時：0 = 固定像素，1 = 依比例
    int dx, dy;              // 目的端左上角 (螢幕絕對座標，不含邊框)
    int zoom100;             // 放大比例 x 100
    int smooth;              // 0 = 最近鄰 (無模糊)，1 = 平滑
    bool topmost, through, border, onlyChanged;
    int opacity;             // 5 ~ 100 (%)
    int fps;                 // 1 ~ 60
};

static void MirSetDefaults(MirCfg& g) {
    g.enabled = true;
    g.name.clear();
    g.sx = 0;
    g.sy = 0;
    g.sw = 100;
    g.sh = 100;
    g.refW = 0;
    g.refH = 0;
    g.scaleMode = 0;
    g.dx = 100;
    g.dy = 100;
    g.zoom100 = 100;
    g.smooth = 0;
    g.topmost = true;
    g.through = true;
    g.border = true;
    g.onlyChanged = true;
    g.opacity = 100;
    g.fps = 30;
}

static bool MirCfgEqual(const MirCfg& a, const MirCfg& b) {
    return a.enabled == b.enabled && a.name == b.name && a.sx == b.sx && a.sy == b.sy && a.sw == b.sw && a.sh == b.sh &&
           a.refW == b.refW && a.refH == b.refH && a.scaleMode == b.scaleMode && a.dx == b.dx && a.dy == b.dy &&
           a.zoom100 == b.zoom100 && a.smooth == b.smooth && a.topmost == b.topmost && a.through == b.through &&
           a.border == b.border && a.onlyChanged == b.onlyChanged && a.opacity == b.opacity && a.fps == b.fps;
}

static bool g_mirMaster = false;
static int g_mirCount = 1;               // 實際有幾組 (1 ~ kMirGroups)
static MirCfg g_mir[kMirGroups];
static bool g_mirPendMaster = false;     // 設定視窗的暫存值：按「確定 / 套用」才會寫回 g_mir 並儲存
static int g_mirPendCount = 1;
static MirCfg g_mirPend[kMirGroups];

static std::wstring MirSec(int i) {
    wchar_t b[16];
    wsprintfW(b, L"Mirror%d", i + 1);
    return b;
}

static std::wstring MirZoomText(int z100) {   // 200 -> 2、250 -> 2.5、125 -> 1.25
    wchar_t b[32];
    if (z100 % 100 == 0) wsprintfW(b, L"%d", z100 / 100);
    else if (z100 % 10 == 0) wsprintfW(b, L"%d.%d", z100 / 100, (z100 % 100) / 10);
    else wsprintfW(b, L"%d.%02d", z100 / 100, z100 % 100);
    return b;
}

static int MirParseZoom(const wchar_t* s, int def) {   // 接受 4、1.5、2,25；小數只取兩位
    int ip = 0, frac = 0, fd = 0;
    bool any = false;
    while (*s == L' ') ++s;
    while (*s >= L'0' && *s <= L'9') {
        ip = std::min(1000, ip * 10 + (*s - L'0'));
        any = true;
        ++s;
    }
    if (*s == L'.' || *s == L',') {
        ++s;
        while (*s >= L'0' && *s <= L'9' && fd < 2) {
            frac = frac * 10 + (*s - L'0');
            ++fd;
            any = true;
            ++s;
        }
        if (fd == 1) frac *= 10;
    }
    if (!any) return def;
    return std::max(kMirMinZoom100, std::min(kMirMaxZoom100, ip * 100 + frac));
}

static void MirLoadSettings() {
    g_mirMaster = IniBool(L"MirrorMaster", 0);
    g_mirCount = std::max(1, std::min(kMirGroups, (int)GetPrivateProfileIntW(L"Settings", L"MirrorCount", 1, g_iniPath.c_str())));
    for (int i = 0; i < kMirGroups; ++i) MirSetDefaults(g_mir[i]);
    for (int i = 0; i < g_mirCount; ++i) {
        MirCfg& g = g_mir[i];
        std::wstring s = MirSec(i);
        g.enabled = IniIntS(s, L"Enabled", 1, 0, 1) != 0;
        g.name = IniStrS(s, L"Name", 40);
        g.sx = IniIntS(s, L"SrcX", g.sx, 0, 100000);
        g.sy = IniIntS(s, L"SrcY", g.sy, 0, 100000);
        g.sw = IniIntS(s, L"SrcW", g.sw, 1, 7680);
        g.sh = IniIntS(s, L"SrcH", g.sh, 1, 7680);
        g.refW = IniIntS(s, L"RefW", 0, 0, 100000);
        g.refH = IniIntS(s, L"RefH", 0, 0, 100000);
        g.scaleMode = IniIntS(s, L"ResizeMode", 0, 0, 1);
        g.dx = IniIntS(s, L"DestX", g.dx, -100000, 100000);
        g.dy = IniIntS(s, L"DestY", g.dy, -100000, 100000);
        g.zoom100 = MirParseZoom(IniStrS(s, L"Zoom", 16).c_str(), 100);
        g.smooth = IniIntS(s, L"Smooth", 0, 0, 1);
        g.topmost = IniIntS(s, L"Topmost", 1, 0, 1) != 0;
        g.through = IniIntS(s, L"ClickThrough", 1, 0, 1) != 0;
        g.border = IniIntS(s, L"Border", 1, 0, 1) != 0;
        g.opacity = IniIntS(s, L"Opacity", 100, 5, 100);
        g.fps = IniIntS(s, L"Fps", 30, 1, 60);
        g.onlyChanged = IniIntS(s, L"OnlyChanged", 1, 0, 1) != 0;
    }
}

static void MirSaveGroup(int i) {
    const MirCfg& g = g_mir[i];
    std::wstring s = MirSec(i);
    SaveIntS(s, L"Enabled", g.enabled ? 1 : 0);
    SaveStringS(s, L"Name", g.name);
    SaveIntS(s, L"SrcX", g.sx);
    SaveIntS(s, L"SrcY", g.sy);
    SaveIntS(s, L"SrcW", g.sw);
    SaveIntS(s, L"SrcH", g.sh);
    SaveIntS(s, L"RefW", g.refW);
    SaveIntS(s, L"RefH", g.refH);
    SaveIntS(s, L"ResizeMode", g.scaleMode);
    SaveIntS(s, L"DestX", g.dx);
    SaveIntS(s, L"DestY", g.dy);
    SaveStringS(s, L"Zoom", MirZoomText(g.zoom100));
    SaveIntS(s, L"Smooth", g.smooth);
    SaveIntS(s, L"Topmost", g.topmost ? 1 : 0);
    SaveIntS(s, L"ClickThrough", g.through ? 1 : 0);
    SaveIntS(s, L"Border", g.border ? 1 : 0);
    SaveIntS(s, L"Opacity", g.opacity);
    SaveIntS(s, L"Fps", g.fps);
    SaveIntS(s, L"OnlyChanged", g.onlyChanged ? 1 : 0);
}

static void MirSaveAll() {
    SaveInt(L"MirrorMaster", g_mirMaster ? 1 : 0);
    SaveInt(L"MirrorCount", g_mirCount);
    for (int i = 0; i < g_mirCount; ++i) MirSaveGroup(i);
    for (int i = g_mirCount; i < kMirGroups; ++i) {   // 刪除掉的組別：移除設定檔裡多餘的區段
        if (IniHasS(MirSec(i), L"Enabled")) WritePrivateProfileStringW(MirSec(i).c_str(), NULL, NULL, g_iniPath.c_str());
    }
}

// 設定檔裡還沒有的項目補上完整的預設值 (已經有的不動，保留使用者加的註解)
static void MirSaveMissing() {
    if (!IniHasS(L"Settings", L"MirrorMaster")) SaveInt(L"MirrorMaster", g_mirMaster ? 1 : 0);
    if (!IniHasS(L"Settings", L"MirrorCount")) SaveInt(L"MirrorCount", g_mirCount);
    for (int i = 0; i < g_mirCount; ++i) {
        if (!IniHasS(MirSec(i), L"Enabled")) MirSaveGroup(i);
    }
}

// 目的端實際大小 (不含邊框)：來源大小 x 放大比例；單邊與總像素數有上限，超過時等比例縮小
static void MirDestSize(int sw, int sh, int zoom100, int* w, int* h) {
    double z = (double)zoom100 / 100.0;
    double dw = std::max(1.0, (double)sw * z), dh = std::max(1.0, (double)sh * z);
    double lim = 1.0;
    if (dw > (double)kMirMaxSide) lim = std::min(lim, (double)kMirMaxSide / dw);
    if (dh > (double)kMirMaxSide) lim = std::min(lim, (double)kMirMaxSide / dh);
    if (dw * dh * lim * lim > (double)kMirMaxPixels) lim = std::min(lim, sqrt((double)kMirMaxPixels / (dw * dh)));
    *w = std::max(1, (int)(dw * lim + 0.5));
    *h = std::max(1, (int)(dh * lim + 0.5));
}

// 來源在目前客戶區 (cw x ch) 中的範圍 (客戶區座標，可能超出客戶區)：依比例模式把座標與大小乘上 (目前大小 / 基準大小)
static RECT MirIdealSrc(const MirCfg& g, int cw, int ch) {
    RECT r;
    if (g.scaleMode == 1 && g.refW > 0 && g.refH > 0) {
        r.left = (int)floor((double)g.sx * cw / g.refW + 0.5);
        r.top = (int)floor((double)g.sy * ch / g.refH + 0.5);
        int w = std::max(1, (int)floor((double)g.sw * cw / g.refW + 0.5));
        int h = std::max(1, (int)floor((double)g.sh * ch / g.refH + 0.5));
        r.right = r.left + w;
        r.bottom = r.top + h;
    } else {
        r.left = g.sx;
        r.top = g.sy;
        r.right = g.sx + g.sw;
        r.bottom = g.sy + g.sh;
    }
    return r;
}

// ---- 遊戲視窗 / 客戶區 ----
static HWND MirGameWindow() {
    HWND h = g_gameHwnd;
    if (h && IsWindow(h)) return h;
    DWORD gp = g_gamePid;
    return gp ? FindMainWindow(gp) : NULL;
}

// 客戶區 (不含標題列與邊框) 在螢幕上的左上角與大小
static bool MirClient(HWND h, POINT* org, int* cw, int* ch) {
    RECT cr;
    if (!h || !GetClientRect(h, &cr)) return false;
    POINT tl;
    tl.x = 0;
    tl.y = 0;
    if (!ClientToScreen(h, &tl)) return false;
    *org = tl;
    *cw = (int)(cr.right - cr.left);
    *ch = (int)(cr.bottom - cr.top);
    return *cw > 0 && *ch > 0;
}

// 遊戲是否在 Direct3D 獨佔全螢幕 (無法擷取)；無邊框全視窗模式不算
static bool MirIsExclusive(HWND h) {
    return h && IsFullscreenWindow(h) && QueryD3DFullscreenState() == QUNS_RUNNING_D3D_FULL_SCREEN;
}

// ---- 執行階段 ----
struct MirRun {
    HWND hwnd;
    bool shown, affOk, dirty, havePrev;
    HDC capDc;                 // 螢幕擷取 (來源可見範圍)
    HBITMAP capDib;
    HGDIOBJ capOld;
    void* capBits;
    int capW, capH;
    std::vector<unsigned> prev;   // 上一次擷取的像素：沒有變化就不重繪
    HDC winDc;                 // 目的視窗的畫面 (32bpp 預乘 Alpha DIB)
    HBITMAP winDib;
    HGDIOBJ winOld;
    void* winBits;
    int winW, winH;
    double last;               // 上次更新的時間 (毫秒)
    MirRun() : hwnd(NULL), shown(false), affOk(false), dirty(true), havePrev(false), capDc(NULL), capDib(NULL), capOld(NULL), capBits(NULL),
               capW(0), capH(0), winDc(NULL), winDib(NULL), winOld(NULL), winBits(NULL), winW(0), winH(0), last(0.0) {}
};

static MirRun g_mirRun[kMirGroups];
static HWND g_mirCtl = NULL;       // 只負責計時器的隱藏視窗
static bool g_mirClassReg = false, g_mirActive = false, g_mirPeriod = false;
static bool g_mirEditing = false;  // 編輯模式中 (顯示預覽，並隱藏正在編輯的那一組)
static bool g_mirPreview = false;  // 設定視窗正顯示「畫面鏡像」頁 (遊戲不在前景也顯示，方便預覽)
static int g_mirEditGroup = -1;
static bool g_mirExcl = false, g_mirExclShown = false;   // 遊戲目前是否獨佔全螢幕、是否已提示過
static ULONGLONG g_mirExclCheck = 0;

static void MirNotifyDlg() {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_MIRCHANGED, 0, 0);
}

static double MirNowMs() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / g_qpcFreq;
}

static void MirFreeCap(MirRun& r) {
    if (r.capDc) {
        if (r.capDib) {
            SelectObject(r.capDc, r.capOld);
            DeleteObject(r.capDib);
        }
        DeleteDC(r.capDc);
    }
    r.capDc = NULL;
    r.capDib = NULL;
    r.capOld = NULL;
    r.capBits = NULL;
    r.capW = 0;
    r.capH = 0;
    r.havePrev = false;
    std::vector<unsigned>().swap(r.prev);
}

static void MirFreeWin(MirRun& r) {
    if (r.winDc) {
        if (r.winDib) {
            SelectObject(r.winDc, r.winOld);
            DeleteObject(r.winDib);
        }
        DeleteDC(r.winDc);
    }
    r.winDc = NULL;
    r.winDib = NULL;
    r.winOld = NULL;
    r.winBits = NULL;
    r.winW = 0;
    r.winH = 0;
}

static bool MirEnsureDib(HDC* dc, HBITMAP* dib, HGDIOBJ* old, void** bits, int* curW, int* curH, int w, int h) {
    if (*dib && *curW == w && *curH == h) return true;
    if (!*dc) {
        HDC s = GetDC(NULL);
        *dc = CreateCompatibleDC(s);
        ReleaseDC(NULL, s);
        if (!*dc) return false;
    }
    if (*dib) {
        SelectObject(*dc, *old);
        DeleteObject(*dib);
        *dib = NULL;
        *bits = NULL;
    }
    void* b = NULL;
    HBITMAP d = CreateDib32(*dc, w, h, &b);
    if (!d || !b) {
        if (d) DeleteObject(d);
        *curW = 0;
        *curH = 0;
        return false;
    }
    *dib = d;
    *bits = b;
    *old = SelectObject(*dc, d);
    *curW = w;
    *curH = h;
    return true;
}

static bool MirEnsureCap(MirRun& r, int w, int h) {
    bool had = (r.capDib && r.capW == w && r.capH == h);
    if (!MirEnsureDib(&r.capDc, &r.capDib, &r.capOld, &r.capBits, &r.capW, &r.capH, w, h)) return false;
    if (!had) {
        r.havePrev = false;
        r.prev.clear();
    }
    return true;
}

static bool MirEnsureWin(MirRun& r, int w, int h) {
    return MirEnsureDib(&r.winDc, &r.winDib, &r.winOld, &r.winBits, &r.winW, &r.winH, w, h);
}

static void MirTick();

static LRESULT CALLBACK MirProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER:
        if (wp == 1 && hwnd == g_mirCtl) MirTick();
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool MirRegisterClass() {
    if (g_mirClassReg) return true;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MirProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"MabinogiClientManagerMirror";
    if (!RegisterClassExW(&wc)) return false;
    g_mirClassReg = true;
    return true;
}

static bool MirEnsureCtl() {
    if (g_mirCtl) return true;
    if (!MirRegisterClass()) return false;
    g_mirCtl = CreateWindowExW(0, L"MabinogiClientManagerMirror", L"ClientManagerMirrorTimer", WS_POPUP, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInst, NULL);
    return g_mirCtl != NULL;
}

static bool MirEnsureWindow(int i) {
    MirRun& r = g_mirRun[i];
    if (r.hwnd) return true;
    if (!MirRegisterClass()) return false;
    const MirCfg& g = g_mir[i];
    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (g.topmost) ex |= WS_EX_TOPMOST;
    if (g.through) ex |= WS_EX_TRANSPARENT;   // 滑鼠穿透
    HWND h = CreateWindowExW(ex, L"MabinogiClientManagerMirror", L"ClientManagerMirror", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!h) return false;
    r.hwnd = h;
    r.shown = false;
    r.dirty = true;
    r.havePrev = false;
    r.affOk = MagSetAffinity(h);   // 排除在擷取之外 (不會鏡像到自己)
    ExcludeFromPeek(h);
    return true;
}

static void MirApplyStyle(int i) {
    MirRun& r = g_mirRun[i];
    const MirCfg& g = g_mir[i];
    LONG_PTR ex = GetWindowLongPtrW(r.hwnd, GWL_EXSTYLE);
    LONG_PTR want = ex;
    if (g.through) want |= (LONG_PTR)WS_EX_TRANSPARENT;
    else want &= ~(LONG_PTR)WS_EX_TRANSPARENT;
    if (want != ex) SetWindowLongPtrW(r.hwnd, GWL_EXSTYLE, want);
    bool isTop = (ex & WS_EX_TOPMOST) != 0;
    if (g.topmost != isTop) SetWindowPos(r.hwnd, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void MirHideGroup(int i) {
    MirRun& r = g_mirRun[i];
    if (r.hwnd && r.shown) ShowWindow(r.hwnd, SW_HIDE);
    r.shown = false;
    r.dirty = true;
    r.havePrev = false;
}

static void MirHideAll() {
    for (int i = 0; i < kMirGroups; ++i) MirHideGroup(i);
}

static void MirDestroyGroup(int i) {
    MirRun& r = g_mirRun[i];
    if (r.hwnd) {
        DestroyWindow(r.hwnd);
        r.hwnd = NULL;
    }
    r.shown = false;
    r.affOk = false;
    r.dirty = true;
    MirFreeCap(r);
    MirFreeWin(r);
}

// 繪製：擷取的畫面縮放到目的視窗 (可見部分對應到目的端相同比例的位置) -> 深色細邊框 (畫在外側) -> UpdateLayeredWindow
static void MirRender(int i, const RECT& ideal, const RECT& vis) {
    const MirCfg& g = g_mir[i];
    MirRun& r = g_mirRun[i];
    int dw, dh;
    MirDestSize(g.sw, g.sh, g.zoom100, &dw, &dh);
    int b = g.border ? 1 : 0;
    int ww = dw + 2 * b, wh = dh + 2 * b;
    if (!MirEnsureWin(r, ww, wh)) return;
    int iw = std::max(1, (int)(ideal.right - ideal.left)), ih = std::max(1, (int)(ideal.bottom - ideal.top));
    int vw = (int)(vis.right - vis.left), vh = (int)(vis.bottom - vis.top);
    int rx = (int)floor((double)(vis.left - ideal.left) * dw / iw + 0.5);
    int ry = (int)floor((double)(vis.top - ideal.top) * dh / ih + 0.5);
    int rr = (int)floor((double)(vis.right - ideal.left) * dw / iw + 0.5);
    int rb = (int)floor((double)(vis.bottom - ideal.top) * dh / ih + 0.5);
    {
        Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)r.winBits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        {
            Gdiplus::Bitmap cap(vw, vh, vw * 4, PixelFormat32bppRGB, (BYTE*)r.capBits);
            gfx.SetInterpolationMode(g.smooth ? Gdiplus::InterpolationModeHighQualityBicubic : Gdiplus::InterpolationModeNearestNeighbor);
            gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            Gdiplus::ImageAttributes ia;
            ia.SetWrapMode(Gdiplus::WrapModeTileFlipXY);   // 平滑縮放時避免邊緣出現半透明的框
            gfx.DrawImage(&cap, Gdiplus::Rect(b + rx, b + ry, std::max(1, rr - rx), std::max(1, rb - ry)), 0, 0, vw, vh, Gdiplus::UnitPixel, &ia);
        }
        if (b) {   // 深色細邊框：畫在目的端範圍的外側 (視窗比目的端大 1 像素)
            Gdiplus::SolidBrush br(Gdiplus::Color(255, 30, 30, 30));
            gfx.FillRectangle(&br, 0, 0, ww, 1);
            gfx.FillRectangle(&br, 0, wh - 1, ww, 1);
            gfx.FillRectangle(&br, 0, 0, 1, wh);
            gfx.FillRectangle(&br, ww - 1, 0, 1, wh);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    POINT pos;
    pos.x = g.dx - b;
    pos.y = g.dy - b;
    SIZE size;
    size.cx = ww;
    size.cy = wh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = (BYTE)(std::max(5, std::min(100, g.opacity)) * 255 / 100);
    bf.AlphaFormat = AC_SRC_ALPHA;
    HDC sdc = GetDC(NULL);
    UpdateLayeredWindow(r.hwnd, sdc, &pos, &size, r.winDc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    MirApplyStyle(i);
    if (!r.shown) {
        ShowWindow(r.hwnd, SW_SHOWNA);
        SetWindowPos(r.hwnd, g.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        r.shown = true;
    }
    if (!r.affOk) r.affOk = MagSetAffinity(r.hwnd);   // 建立視窗時可能失敗，之後再試一次
}

static void MirTickGroup(int i, POINT org, int cw, int ch, double now) {
    const MirCfg& g = g_mir[i];
    MirRun& r = g_mirRun[i];
    if (!g.enabled || (g_mirEditing && i == g_mirEditGroup)) {   // 編輯中的那一組由編輯框取代
        MirHideGroup(i);
        return;
    }
    if (!MirEnsureWindow(i)) return;
    double interval = 1000.0 / (double)std::max(1, g.fps);
    if (r.shown && !r.dirty && now - r.last < interval * 0.9) return;
    r.last = now;
    RECT ideal = MirIdealSrc(g, cw, ch);
    RECT cl;
    cl.left = 0;
    cl.top = 0;
    cl.right = cw;
    cl.bottom = ch;
    RECT vis;
    if (!IntersectRect(&vis, &ideal, &cl)) {   // 來源完全在客戶區外
        MirHideGroup(i);
        return;
    }
    int vw = (int)(vis.right - vis.left), vh = (int)(vis.bottom - vis.top);
    if (!MirEnsureCap(r, vw, vh)) return;
    HDC sdc = GetDC(NULL);
    if (!sdc) return;
    BitBlt(r.capDc, 0, 0, vw, vh, sdc, (int)(org.x + vis.left), (int)(org.y + vis.top), SRCCOPY);   // 不含 CAPTUREBLT：分層視窗 (本工具的疊加視窗) 不會被擷取
    ReleaseDC(NULL, sdc);
    bool changed = true;
    if (g.onlyChanged) {   // 省資源模式：畫面沒有變化就不縮放、不重繪
        size_t n = (size_t)vw * (size_t)vh;
        const unsigned* cur = (const unsigned*)r.capBits;
        changed = !r.havePrev || r.prev.size() != n || memcmp(r.prev.data(), cur, n * sizeof(unsigned)) != 0;
        if (changed) r.prev.assign(cur, cur + n);
        r.havePrev = true;
    }
    if (!changed && !r.dirty && r.shown) return;
    r.dirty = false;
    MirRender(i, ideal, vis);
}

// 定時更新 (只在作用中才有計時器)
static void MirTick() {
    if (!g_mirActive) return;
    HWND gh = MirGameWindow();
    POINT org;
    org.x = 0;
    org.y = 0;
    int cw = 0, ch = 0;
    if (!gh || IsIconic(gh) || !MirClient(gh, &org, &cw, &ch)) {   // 遊戲關閉 / 最小化：隱藏目的端
        MirHideAll();
        return;
    }
    ULONGLONG tk = GetTickCount64();
    if (tk - g_mirExclCheck >= 500) {   // 獨佔全螢幕偵測：每 0.5 秒確認一次
        g_mirExclCheck = tk;
        bool ex = MirIsExclusive(gh);
        if (ex != g_mirExcl) {
            g_mirExcl = ex;
            g_mirExclShown = false;
            MirNotifyDlg();
        }
    }
    if (g_mirExcl) {   // 獨佔全螢幕無法擷取 (黑畫面)：暫停並提示一次
        MirHideAll();
        if (!g_mirExclShown) {
            g_mirExclShown = true;
            ShowToast(T(S_MIR_EXCL_TOAST));
        }
        return;
    }
    double now = MirNowMs();
    for (int i = 0; i < g_mirCount; ++i) MirTickGroup(i, org, cw, ch, now);
}

static bool MirAnyEnabled() {
    if (!g_mirMaster) return false;
    for (int i = 0; i < g_mirCount; ++i) {
        if (g_mir[i].enabled) return true;
    }
    return false;
}

// 目前是否該作用：1 = 是，0 = 否，-1 = 維持目前狀態 (前景是本工具自己的視窗 / 選單，或工作列；同圖片置頂的做法)
static int MirWantState() {
    DWORD gp = g_gamePid;
    if (!gp) return 0;
    if (g_mirEditing) return 1;
    HWND fg = GetForegroundWindow();
    if (g_setDlg && fg == g_setDlg) return 0;   // 設定視窗在前景時不鏡像 (目的畫面可能蓋住設定視窗)；切回遊戲 (前景) 就會繼續鏡像
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);
    if (fg && (fgPid == GetCurrentProcessId() || IsTaskbarClass(fg))) return -1;
    return fgPid == gp ? 1 : 0;
}

static void MirDeactivate() {
    if (g_mirCtl) KillTimer(g_mirCtl, 1);
    if (g_mirPeriod) {
        timeEndPeriod(1);
        g_mirPeriod = false;
    }
    for (int i = 0; i < kMirGroups; ++i) {   // 隱藏目的端，並釋放擷取 / 繪製緩衝區
        MirHideGroup(i);
        MirFreeCap(g_mirRun[i]);
        MirFreeWin(g_mirRun[i]);
    }
    g_mirActive = false;
}

static void MirActivate() {
    if (!ImgEnsureGdip() || !MirEnsureCtl()) return;
    int maxFps = 1;
    for (int i = 0; i < g_mirCount; ++i) {
        if (g_mir[i].enabled) maxFps = std::max(maxFps, g_mir[i].fps);
    }
    if (maxFps > 30 && !g_mirPeriod) {   // 高更新率時才提高系統計時器精度 (否則 Windows 的計時器只有約 15 毫秒的解析度)
        timeBeginPeriod(1);
        g_mirPeriod = true;
    } else if (maxFps <= 30 && g_mirPeriod) {
        timeEndPeriod(1);
        g_mirPeriod = false;
    }
    for (int i = 0; i < kMirGroups; ++i) {
        g_mirRun[i].dirty = true;
        g_mirRun[i].havePrev = false;
    }
    g_mirExclCheck = 0;
    g_mirActive = true;
    SetTimer(g_mirCtl, 1, (UINT)std::max(10, 1000 / maxFps), NULL);
    MirTick();
}

// 前景 / 最小化 / 遊戲行程改變時呼叫 (事件觸發，不輪詢)
static void MirUpdateVisibility() {
    if (!MirAnyEnabled()) return;
    int st = MirWantState();
    if (st < 0) return;
    if (st == 1 && !g_mirActive) MirActivate();
    else if (st == 0 && g_mirActive) MirDeactivate();
}

static void MirDestroyAll() {
    MirDeactivate();
    for (int i = 0; i < kMirGroups; ++i) MirDestroyGroup(i);
    if (g_mirCtl) {
        DestroyWindow(g_mirCtl);
        g_mirCtl = NULL;
    }
}

// 設定變更後：沒有用到的組別釋放視窗，並依目前狀態重新判斷
static void MirSync() {
    if (!MirAnyEnabled()) {
        MirDestroyAll();
        return;
    }
    for (int i = 0; i < kMirGroups; ++i) {
        if (i >= g_mirCount || !g_mir[i].enabled) MirDestroyGroup(i);
    }
    bool was = g_mirActive;
    MirDeactivate();
    int st = MirWantState();
    if (st == 1 || (st < 0 && was)) MirActivate();
}

// ---------------------------------------------------------------------------
//  編輯模式：在遊戲畫面上用綠框 (來源，可拖曳 / 縮放) 與藍框 (目的位置，可拖曳) 直接設定；
//  上方的橫幅有「儲存座標」與「取消」。框是分層視窗 (不會被鏡像擷取到)。
// ---------------------------------------------------------------------------
static bool g_mirEdPreview = false;   // 預覽：藍框內即時顯示鏡像內容
static int g_mirEdSel = 1;            // 目前選取的框 (1 = 來源綠框，2 = 目的藍框)：方向鍵微調的對象
static HWND g_mirEdLblSrc = NULL, g_mirEdLblDst = NULL;   // 綠 / 藍框的文字標籤 (獨立的小視窗，貼在框的下方或上方)
static HWND g_mirEdSrc = NULL, g_mirEdDst = NULL, g_mirEdBar = NULL, g_mirEdBack = NULL;   // 來源框、目的框、橫幅、全螢幕的深色半透明背景
// 來源框的視窗比實際的來源範圍大一圈 (kMirEdM 像素)：邊框畫在範圍外側，範圍內部幾乎全透明，預覽 / 鏡像擷取時才不會把框的顏色擷取進去
static const int kMirEdM = 3;
static bool MirEdSrcRegion(RECT* r) {   // 來源框代表的實際來源範圍 (螢幕座標)
    if (!g_mirEdSrc || !GetWindowRect(g_mirEdSrc, r)) return false;
    InflateRect(r, -kMirEdM, -kMirEdM);
    return true;
}
static bool MirEdDstRegion(RECT* r) {   // 目標框代表的實際鏡像範圍 (螢幕座標)：和來源框一樣，視窗比範圍大一圈
    if (!g_mirEdDst || !GetWindowRect(g_mirEdDst, r)) return false;
    InflateRect(r, -kMirEdM, -kMirEdM);
    return true;
}
// 預覽中：背景遮罩在來源範圍挖一個洞 (視窗區域)，預覽擷取到的才不會是被遮罩調暗的畫面；洞上面有綠框 (幾乎全透明但可點選)，點擊仍然不會穿到遊戲
static void MirEdBackHole() {
    if (!g_mirEdBack) return;
    RECT r;
    if (!g_mirEdPreview || !MirEdSrcRegion(&r)) {
        SetWindowRgn(g_mirEdBack, NULL, TRUE);
        return;
    }
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    HRGN full = CreateRectRgn(0, 0, vw, vh);
    HRGN hole = CreateRectRgn((int)r.left - vx, (int)r.top - vy, (int)r.right - vx, (int)r.bottom - vy);
    if (full && hole) CombineRgn(full, full, hole, RGN_DIFF);
    if (hole) DeleteObject(hole);
    if (full) SetWindowRgn(g_mirEdBack, full, TRUE);   // 區域交給系統管理，不用另外釋放
}
static RECT g_mirEdClient = { 0, 0, 0, 0 };   // 開始編輯時，遊戲客戶區在螢幕上的範圍
static RECT g_mirEdInitSrc = { 0, 0, 0, 0 }, g_mirEdInitDst = { 0, 0, 0, 0 };   // 開始編輯時兩個框的範圍 (取消時判斷有沒有變動)
static int g_mirEdZoom100 = 200;
static bool g_mirEdClassReg = false;
static HFONT g_mirEdFont = NULL, g_mirEdFontB = NULL;
static std::wstring g_mirEdTitle;
static MirCfg g_mirEdCfg;        // 編輯開始時的設定
static MirCfg g_mirEdResult;     // 按「儲存座標」後的結果 (只有座標相關欄位有變)
static int g_mirEdResultGroup = -1;

static void MirEdPreviewRender();

static void MirEdPaint(HWND h, bool isSrc) {
    if (!isSrc && g_mirEdPreview) {   // 預覽中：藍框內顯示鏡像內容
        MirEdPreviewRender();
        return;
    }
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return;
    int w = (int)(wr.right - wr.left), hh = (int)(wr.bottom - wr.top);
    if (w < 1 || hh < 1) return;
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = dc ? CreateDib32(dc, w, hh, &bits) : NULL;
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        if (dc) DeleteDC(dc);
        ReleaseDC(NULL, sdc);
        return;
    }
    HGDIOBJ old = SelectObject(dc, dib);
    {
        Gdiplus::Bitmap target(w, hh, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        BYTE cr = isSrc ? 60 : 70, cg = isSrc ? 200 : 130, cb = isSrc ? 90 : 255;   // 綠框 = 來源，藍框 = 目的位置
        bool selected = (g_mirEdSel == (isSrc ? 1 : 2));   // 選取中的框：黃色粗邊框
        if (isSrc) {
            // 來源框：邊框畫在範圍外側的 kMirEdM 像素；平常範圍內填半透明綠色，預覽中幾乎全透明 (Alpha 1，仍可點選拖曳)，才不會把綠色擷取進預覽
            Gdiplus::SolidBrush faint(Gdiplus::Color(g_mirEdPreview ? 1 : 60, cr, cg, cb));
            gfx.FillRectangle(&faint, 0, 0, w, hh);
            Gdiplus::SolidBrush ring(selected ? Gdiplus::Color(255, 255, 230, 90) : Gdiplus::Color(255, cr, cg, cb));
            gfx.FillRectangle(&ring, 0, 0, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, hh - kMirEdM, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, 0, kMirEdM, hh);
            gfx.FillRectangle(&ring, w - kMirEdM, 0, kMirEdM, hh);
        } else {
            // 目標框：邊框同樣畫在範圍外側 (和綠框一致，大小才會相同)，範圍內填半透明藍色
            Gdiplus::SolidBrush fill(Gdiplus::Color(85, cr, cg, cb));
            gfx.FillRectangle(&fill, kMirEdM, kMirEdM, std::max(1, w - 2 * kMirEdM), std::max(1, hh - 2 * kMirEdM));
            Gdiplus::SolidBrush ring(selected ? Gdiplus::Color(255, 255, 230, 90) : Gdiplus::Color(255, cr, cg, cb));
            gfx.FillRectangle(&ring, 0, 0, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, hh - kMirEdM, w, kMirEdM);
            gfx.FillRectangle(&ring, 0, 0, kMirEdM, hh);
            gfx.FillRectangle(&ring, w - kMirEdM, 0, kMirEdM, hh);
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    SIZE size;
    size.cx = w;
    size.cy = hh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(h, sdc, NULL, &size, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 目的框的大小 = 來源框的大小 x 放大比例
static void MirEdSyncDst() {
    if (!g_mirEdSrc || !g_mirEdDst) return;
    RECT s, d;
    MirEdSrcRegion(&s);
    GetWindowRect(g_mirEdDst, &d);
    int dw, dh;
    MirDestSize((int)(s.right - s.left), (int)(s.bottom - s.top), g_mirEdZoom100, &dw, &dh);
    dw += 2 * kMirEdM;   // 目標框的視窗比範圍大一圈
    dh += 2 * kMirEdM;
    if ((d.right - d.left) != dw || (d.bottom - d.top) != dh) SetWindowPos(g_mirEdDst, NULL, 0, 0, dw, dh, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// 綠框與藍框 (視窗範圍) 彼此不可重疊：移動時從 old 往 want 走，碰到另一個框就停在最遠不重疊的位置 (先水平再垂直)。
// 開始編輯時兩框就已經重疊的話不限制 (讓使用者能把它們移開)
static bool MirEdRectHit(const RECT& a, const RECT& b) {
    RECT t;
    return IntersectRect(&t, &a, &b) != 0;
}

static RECT MirEdStopAtOther(const RECT& old, const RECT& want, const RECT& other) {
    if (MirEdRectHit(old, other) || !MirEdRectHit(want, other)) return want;
    const int w = (int)(want.right - want.left), h = (int)(want.bottom - want.top);
    RECT cur = old;
    for (int axis = 0; axis < 2; ++axis) {
        const int from = axis == 0 ? (int)cur.left : (int)cur.top;
        const int target = axis == 0 ? (int)want.left : (int)want.top;
        const int n = target - from;
        if (!n) continue;
        const int sg = n > 0 ? 1 : -1, a = std::abs(n);
        const RECT base = cur;
        auto at = [&](int t) {
            RECT r = base;
            if (axis == 0) { r.left = from + sg * t; r.right = r.left + w; }
            else { r.top = from + sg * t; r.bottom = r.top + h; }
            return r;
        };
        int lo = 0, hi = a;
        if (!MirEdRectHit(at(a), other)) lo = a;
        else {
            hi = a - 1;
            while (lo < hi) {
                int mid = (lo + hi + 1) / 2;
                if (!MirEdRectHit(at(mid), other)) lo = mid;
                else hi = mid - 1;
            }
        }
        cur = at(lo);
    }
    return cur;
}

// 來源框的視窗是 srcWin 時，目的框 (大小 = 來源 x 放大比例，左上角不動) 的視窗範圍
static RECT MirEdDstWinFor(const RECT& srcWin) {
    RECT d;
    GetWindowRect(g_mirEdDst, &d);
    int dw, dh;
    MirDestSize((int)(srcWin.right - srcWin.left) - 2 * kMirEdM, (int)(srcWin.bottom - srcWin.top) - 2 * kMirEdM, g_mirEdZoom100, &dw, &dh);
    d.right = d.left + dw + 2 * kMirEdM;
    d.bottom = d.top + dh + 2 * kMirEdM;
    return d;
}

static void MirEdRaise();
static void MirEdLabelUpdate(bool isSrc);
static void MirEdSelect(int which);
static void MirEdKey(WPARAM wp);

static LRESULT CALLBACK MirEdFrameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    bool isSrc = (hwnd == g_mirEdSrc);
    switch (msg) {
    case WM_NCCALCSIZE:
        return 0;   // 整個視窗都是客戶區 (WS_THICKFRAME 只是讓系統允許拖曳邊緣縮放)
    case WM_NCHITTEST: {
        if (!isSrc) return HTCAPTION;   // 目的框：整個框都可拖曳
        RECT wr;
        GetWindowRect(hwnd, &wr);
        int x = (int)(short)LOWORD(lp), y = (int)(short)HIWORD(lp);
        int e = MulDiv(7, OverlayDpi(), 96);
        bool l = x < wr.left + e, r = x >= wr.right - e, t = y < wr.top + e, b = y >= wr.bottom - e;
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (l) return HTLEFT;
        if (r) return HTRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return HTCAPTION;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCLBUTTONDOWN: {   // 點選框：之後可用方向鍵微調這個框
        MirEdSelect(isSrc ? 1 : 2);
        LRESULT r = DefWindowProcW(hwnd, msg, wp, lp);   // 拖曳 / 縮放的模式迴圈在這裡面 (結束時才會回來)
        if (g_mirEdBack) SetForegroundWindow(g_mirEdBack);   // 把前景與鍵盤焦點交還給背景視窗，方向鍵 / Esc 才收得到
        return r;
    }
    case WM_KEYDOWN:   // 框本身取得焦點時也要能用方向鍵 / Esc
        MirEdKey(wp);
        return 0;
    case WM_SETCURSOR: {   // 滑鼠在框上時顯示移動 / 縮放的指標
        LPCWSTR cur = MAKEINTRESOURCEW(32646);
        if (isSrc) {
            switch (LOWORD(lp)) {
            case HTLEFT:
            case HTRIGHT:
                cur = MAKEINTRESOURCEW(32644);
                break;
            case HTTOP:
            case HTBOTTOM:
                cur = MAKEINTRESOURCEW(32645);
                break;
            case HTTOPLEFT:
            case HTBOTTOMRIGHT:
                cur = MAKEINTRESOURCEW(32642);
                break;
            case HTTOPRIGHT:
            case HTBOTTOMLEFT:
                cur = MAKEINTRESOURCEW(32643);
                break;
            }
        }
        SetCursor(LoadCursorW(NULL, cur));
        return TRUE;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mm = (MINMAXINFO*)lp;
        mm->ptMinTrackSize.x = isSrc ? 8 + 2 * kMirEdM : 8;
        mm->ptMinTrackSize.y = isSrc ? 8 + 2 * kMirEdM : 8;
        return 0;
    }
    case WM_MOVING:
        if (lp) {
            RECT* r = (RECT*)lp;
            if (isSrc) {   // 來源框不能拖出遊戲客戶區
                RECT c = g_mirEdClient;
                InflateRect(&c, kMirEdM, kMirEdM);   // 視窗比範圍大一圈
                int w = (int)(r->right - r->left), h = (int)(r->bottom - r->top);
                if (r->left < c.left) {
                    r->left = c.left;
                    r->right = r->left + w;
                }
                if (r->right > c.right) {
                    r->right = c.right;
                    r->left = r->right - w;
                }
                if (r->top < c.top) {
                    r->top = c.top;
                    r->bottom = r->top + h;
                }
                if (r->bottom > c.bottom) {
                    r->bottom = c.bottom;
                    r->top = r->bottom - h;
                }
            }
            HWND oh = isSrc ? g_mirEdDst : g_mirEdSrc;   // 碰到另一個框就停住
            RECT old, other;
            if (oh && GetWindowRect(hwnd, &old) && GetWindowRect(oh, &other)) *r = MirEdStopAtOther(old, *r, other);
            return TRUE;
        }
        break;
    case WM_SIZING:
        if (isSrc && lp) {
            RECT* r = (RECT*)lp;
            RECT c = g_mirEdClient;
            InflateRect(&c, kMirEdM, kMirEdM);
            const int mn = 8 + 2 * kMirEdM;
            if (r->left < c.left) r->left = c.left;
            if (r->top < c.top) r->top = c.top;
            if (r->right > c.right) r->right = c.right;
            if (r->bottom > c.bottom) r->bottom = c.bottom;
            if (r->right - r->left < mn) {
                if (wp == WMSZ_LEFT || wp == WMSZ_TOPLEFT || wp == WMSZ_BOTTOMLEFT) r->left = r->right - mn;
                else r->right = r->left + mn;
            }
            if (r->bottom - r->top < mn) {
                if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r->top = r->bottom - mn;
                else r->bottom = r->top + mn;
            }
            // 縮放後來源框與 (跟著變大 / 變小的) 目的框不可重疊：碰到就停在最遠不重疊的大小
            RECT old, dnow;
            if (g_mirEdDst && GetWindowRect(hwnd, &old) && GetWindowRect(g_mirEdDst, &dnow) && !MirEdRectHit(old, dnow)) {
                auto bad = [&](const RECT& sr) { return MirEdRectHit(sr, MirEdDstWinFor(sr)); };
                if (bad(*r)) {
                    auto lerp = [&](int t) {
                        RECT q;
                        q.left = old.left + (long)((long long)(r->left - old.left) * t / 32);
                        q.top = old.top + (long)((long long)(r->top - old.top) * t / 32);
                        q.right = old.right + (long)((long long)(r->right - old.right) * t / 32);
                        q.bottom = old.bottom + (long)((long long)(r->bottom - old.bottom) * t / 32);
                        return q;
                    };
                    int lo = 0, hi = 31;
                    while (lo < hi) {
                        int mid = (lo + hi + 1) / 2;
                        if (!bad(lerp(mid))) lo = mid;
                        else hi = mid - 1;
                    }
                    *r = lerp(lo);
                }
            }
            return TRUE;
        }
        break;
    case WM_EXITSIZEMOVE:
        MirEdRaise();   // 拖曳完成後，確保背景仍在最下層、橫幅在最上層
        break;
    case WM_WINDOWPOSCHANGED:
        MirEdPaint(hwnd, isSrc);
        MirEdLabelUpdate(isSrc);
        if (isSrc && g_mirEdPreview) MirEdBackHole();   // 預覽中：背景的洞跟著來源框移動 / 縮放
        if (isSrc) MirEdSyncDst();
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void MirEditFinish(bool save);

// 橫幅與背景也用「逐像素 Alpha 的分層視窗 (UpdateLayeredWindow)」，和綠 / 藍框一樣：
// 遠端桌面等環境不會顯示 SetLayeredWindowAttributes 或一般子控制項的視窗，所以橫幅的文字與按鈕都是自己畫、自己處理點擊
static int g_mirEdBarHot = 0, g_mirEdBarDown = 0;   // 橫幅按鈕狀態：0 = 無，1 = 儲存座標，2 = 取消

static bool MirEdBarBtnRect(HWND h, int idx, RECT* r) {   // 按鈕在橫幅內的位置 (視窗座標)：右側由上而下
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return false;
    int s = OverlayDpi();
    int w = (int)(wr.right - wr.left);
    int bw = MulDiv(96, s, 96), bh = MulDiv(26, s, 96), pad = MulDiv(14, s, 96), top = MulDiv(12, s, 96), gap = MulDiv(8, s, 96);
    r->left = w - pad - bw;
    r->right = r->left + bw;
    r->top = top + (idx - 1) * (bh + gap);
    r->bottom = r->top + (idx == 3 ? MulDiv(20, s, 96) : bh);   // 第 3 項是「預覽」核取方塊
    return true;
}

static int MirEdBarHit(HWND h, int x, int y) {   // 客戶區座標落在哪個按鈕 (0 = 都不是)
    for (int i = 1; i <= 3; ++i) {
        RECT r;
        if (MirEdBarBtnRect(h, i, &r) && x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return 0;
}

static void MirEdBarPaint(HWND h) {
    RECT wr;
    if (!h || !GetWindowRect(h, &wr)) return;
    int w = (int)(wr.right - wr.left), hh = (int)(wr.bottom - wr.top);
    if (w < 1 || hh < 1) return;
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = dc ? CreateDib32(dc, w, hh, &bits) : NULL;
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        if (dc) DeleteDC(dc);
        ReleaseDC(NULL, sdc);
        return;
    }
    HGDIOBJ old = SelectObject(dc, dib);
    {
        Gdiplus::Bitmap target(w, hh, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Gdiplus::Graphics gfx(&target);
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        gfx.Clear(Gdiplus::Color(255, 32, 34, 46));
        gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        Gdiplus::Pen border(Gdiplus::Color(255, 110, 116, 150), 1.0f);
        gfx.DrawRectangle(&border, 0, 0, w - 1, hh - 1);
        int s = OverlayDpi();
        int pad = MulDiv(14, s, 96), btnW = MulDiv(96, s, 96);
        Gdiplus::Font ftitle(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(10, s, 72), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fbody(Gdiplus::FontFamily::GenericSansSerif(), (Gdiplus::REAL)MulDiv(9, s, 72), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::SolidBrush grey(Gdiplus::Color(255, 190, 195, 215));
        float textW = (float)std::max(40, w - btnW - pad * 3);
        {
            Gdiplus::StringFormat sf;
            sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            gfx.DrawString(g_mirEdTitle.c_str(), -1, &ftitle, Gdiplus::RectF((float)pad, (float)MulDiv(10, s, 96), textW, (float)MulDiv(22, s, 96)), &sf, &white);
        }
        {
            Gdiplus::StringFormat sf;
            gfx.DrawString(T(S_MIR_EDIT_HINT), -1, &fbody, Gdiplus::RectF((float)pad, (float)MulDiv(34, s, 96), textW, (float)(hh - MulDiv(40, s, 96))), &sf, &grey);
        }
        for (int i = 1; i <= 2; ++i) {   // 按鈕：一般 / 滑鼠移上 / 按下
            RECT r;
            if (!MirEdBarBtnRect(h, i, &r)) continue;
            bool hot = (g_mirEdBarHot == i), down = (g_mirEdBarDown == i && hot);
            Gdiplus::SolidBrush bb(down ? Gdiplus::Color(255, 55, 58, 80) : hot ? Gdiplus::Color(255, 96, 102, 138) : Gdiplus::Color(255, 70, 74, 96));
            Gdiplus::Pen bp(Gdiplus::Color(255, 140, 146, 176), 1.0f);
            gfx.FillRectangle(&bb, (int)r.left, (int)r.top, (int)(r.right - r.left), (int)(r.bottom - r.top));
            gfx.DrawRectangle(&bp, (int)r.left, (int)r.top, (int)(r.right - r.left) - 1, (int)(r.bottom - r.top) - 1);
            Gdiplus::StringFormat sfc;
            sfc.SetAlignment(Gdiplus::StringAlignmentCenter);
            sfc.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            gfx.DrawString(i == 1 ? T(S_MIR_EDIT_SAVE) : T(S_DLG_CANCEL), -1, &fbody,
                           Gdiplus::RectF((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top)), &sfc, &white);
        }
        {   // 預覽核取方塊
            RECT r;
            if (MirEdBarBtnRect(h, 3, &r)) {
                bool hot = (g_mirEdBarHot == 3);
                int bx = MulDiv(14, s, 96);
                int by = (int)r.top + (int)((r.bottom - r.top) - bx) / 2;
                Gdiplus::SolidBrush cb(Gdiplus::Color(255, 40, 43, 58));
                Gdiplus::Pen cp(hot ? Gdiplus::Color(255, 200, 206, 235) : Gdiplus::Color(255, 140, 146, 176), 1.0f);
                gfx.FillRectangle(&cb, (int)r.left, by, bx, bx);
                gfx.DrawRectangle(&cp, (int)r.left, by, bx - 1, bx - 1);
                if (g_mirEdPreview) {
                    Gdiplus::SolidBrush ck(Gdiplus::Color(255, 110, 200, 255));
                    gfx.FillRectangle(&ck, (int)r.left + 3, by + 3, bx - 6, bx - 6);
                }
                Gdiplus::StringFormat sfl;
                sfl.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                gfx.DrawString(T(S_MIR_EDIT_PREVIEW), -1, &fbody, Gdiplus::RectF((float)(r.left + bx + MulDiv(6, s, 96)), (float)r.top, (float)(r.right - r.left - bx), (float)(r.bottom - r.top)), &sfl, &white);
            }
        }
        gfx.Flush(Gdiplus::FlushIntentionSync);
    }
    SIZE size;
    size.cx = w;
    size.cy = hh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(h, sdc, NULL, &size, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 預覽：擷取綠框範圍的畫面 (分層視窗不會被擷取)，依這一組的縮放演算法繪製到藍框內，維持藍框的邊框
static void MirEdPreviewRender() {
    if (!g_mirEdSrc || !g_mirEdDst) return;
    RECT s, d;
    if (!MirEdSrcRegion(&s) || !MirEdDstRegion(&d)) return;
    int sw = (int)(s.right - s.left), sh = (int)(s.bottom - s.top), dw = (int)(d.right - d.left), dh = (int)(d.bottom - d.top);
    if (sw < 1 || sh < 1 || dw < 1 || dh < 1) return;
    int ww = dw + 2 * kMirEdM, wh = dh + 2 * kMirEdM;   // 視窗 = 鏡像範圍 + 外圈邊框
    HDC sdc = GetDC(NULL);
    HDC cdc = CreateCompatibleDC(sdc);
    HDC ddc = CreateCompatibleDC(sdc);
    void* cbits = NULL;
    void* dbits = NULL;
    HBITMAP cdib = cdc ? CreateDib32(cdc, sw, sh, &cbits) : NULL;
    HBITMAP ddib = ddc ? CreateDib32(ddc, ww, wh, &dbits) : NULL;
    if (cdib && cbits && ddib && dbits) {
        HGDIOBJ co = SelectObject(cdc, cdib);
        HGDIOBJ dold = SelectObject(ddc, ddib);
        BitBlt(cdc, 0, 0, sw, sh, sdc, (int)s.left, (int)s.top, SRCCOPY);
        {
            Gdiplus::Bitmap target(ww, wh, ww * 4, PixelFormat32bppPARGB, (BYTE*)dbits);
            Gdiplus::Graphics gfx(&target);
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            {
                Gdiplus::Bitmap cap(sw, sh, sw * 4, PixelFormat32bppRGB, (BYTE*)cbits);
                gfx.SetInterpolationMode(g_mirEdCfg.smooth ? Gdiplus::InterpolationModeHighQualityBicubic : Gdiplus::InterpolationModeNearestNeighbor);
                gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
                Gdiplus::ImageAttributes ia;
                ia.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
                gfx.DrawImage(&cap, Gdiplus::Rect(kMirEdM, kMirEdM, dw, dh), 0, 0, sw, sh, Gdiplus::UnitPixel, &ia);
            }
            bool selected = (g_mirEdSel == 2);
            Gdiplus::SolidBrush ring(selected ? Gdiplus::Color(255, 255, 230, 90) : Gdiplus::Color(255, 70, 130, 255));
            gfx.FillRectangle(&ring, 0, 0, ww, kMirEdM);
            gfx.FillRectangle(&ring, 0, wh - kMirEdM, ww, kMirEdM);
            gfx.FillRectangle(&ring, 0, 0, kMirEdM, wh);
            gfx.FillRectangle(&ring, ww - kMirEdM, 0, kMirEdM, wh);
            gfx.Flush(Gdiplus::FlushIntentionSync);
        }
        SIZE size;
        size.cx = ww;
        size.cy = wh;
        POINT src;
        src.x = 0;
        src.y = 0;
        BLENDFUNCTION bf;
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = (BYTE)(std::max(5, std::min(100, g_mirEdCfg.opacity)) * 255 / 100);
        bf.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(g_mirEdDst, sdc, NULL, &size, ddc, &src, 0, &bf, ULW_ALPHA);
        SelectObject(cdc, co);
        SelectObject(ddc, dold);
    }
    if (cdib) DeleteObject(cdib);
    if (ddib) DeleteObject(ddib);
    if (cdc) DeleteDC(cdc);
    if (ddc) DeleteDC(ddc);
    ReleaseDC(NULL, sdc);
}

static void MirEdPreviewApply() {   // 預覽開關：開啟時用計時器持續更新藍框內容
    if (!g_mirEdBar) return;
    MirEdBackHole();
    MirEdPaint(g_mirEdSrc, true);   // 預覽中綠框不填滿，沒預覽時填滿
    if (g_mirEdPreview) {
        SetTimer(g_mirEdBar, 1, 33, NULL);
        MirEdPreviewRender();
    } else {
        KillTimer(g_mirEdBar, 1);
        MirEdPaint(g_mirEdDst, false);
    }
    MirEdBarPaint(g_mirEdBar);
}

// 兩個框的位置 / 大小和開始編輯時不同嗎
static bool MirEdChanged() {
    RECT s, d;
    if (!MirEdSrcRegion(&s) || !MirEdDstRegion(&d)) return false;
    return !EqualRect(&s, &g_mirEdInitSrc) || !EqualRect(&d, &g_mirEdInitDst);
}

static LRESULT CALLBACK MirEdBarProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST: {   // 按鈕以外的地方可以拖曳橫幅移開
        RECT wr;
        GetWindowRect(hwnd, &wr);
        int x = (int)(short)LOWORD(lp) - (int)wr.left, y = (int)(short)HIWORD(lp) - (int)wr.top;
        return MirEdBarHit(hwnd, x, y) ? HTCLIENT : HTCAPTION;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_KEYDOWN:
        MirEdKey(wp);
        return 0;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(LOWORD(lp) == HTCLIENT ? 32649 : 32646)));   // 按鈕：手；其他：可拖曳 (移動)
        return TRUE;
    case WM_MOUSEMOVE: {
        int hot = MirEdBarHit(hwnd, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (hot != g_mirEdBarHot) {
            g_mirEdBarHot = hot;
            MirEdBarPaint(hwnd);
        }
        TRACKMOUSEEVENT te;
        ZeroMemory(&te, sizeof(te));
        te.cbSize = sizeof(te);
        te.dwFlags = TME_LEAVE;
        te.hwndTrack = hwnd;
        TrackMouseEvent(&te);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_mirEdBarHot && !g_mirEdBarDown) {
            g_mirEdBarHot = 0;
            MirEdBarPaint(hwnd);
        }
        return 0;
    case WM_LBUTTONDOWN: {
        int b = MirEdBarHit(hwnd, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (b) {
            g_mirEdBarDown = b;
            g_mirEdBarHot = b;
            SetCapture(hwnd);
            MirEdBarPaint(hwnd);
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_mirEdBarDown) {
            int b = g_mirEdBarDown;
            int over = MirEdBarHit(hwnd, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
            g_mirEdBarDown = 0;
            g_mirEdBarHot = over;
            ReleaseCapture();
            MirEdBarPaint(hwnd);
            if (over == b) {
                if (b == 3) {   // 預覽核取方塊
                    g_mirEdPreview = !g_mirEdPreview;
                    MirEdPreviewApply();
                } else {
                    PostMessageW(hwnd, WM_MIR_EDITEND, b == 1 ? 1 : 0, 0);
                }
            }
        }
        return 0;
    case WM_TIMER:
        if (wp == 1 && g_mirEdPreview) MirEdPreviewRender();
        return 0;
    case WM_MIR_EDITEND:
        if (wp == 0 && MirEdChanged()) {   // 取消 / Esc：有變動時先確認是否放棄
            int r = MessageBoxW(hwnd, T(S_DYEED_CONFIRM), g_mirEdTitle.c_str(), MB_YESNO | MB_ICONQUESTION | MB_TOPMOST);
            if (g_mirEdBack) SetForegroundWindow(g_mirEdBack);   // 前景與鍵盤焦點交還給背景視窗
            if (r != IDYES) return 0;
        }
        MirEditFinish(wp != 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// 全螢幕 (含多螢幕) 的淺色半透明背景：蓋住後面的項目，避免編輯時點到
static void MirEdBackPaint() {
    if (!g_mirEdBack) return;
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw < 1 || vh < 1) return;
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    HBITMAP dib = dc ? CreateDib32(dc, vw, vh, &bits) : NULL;
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        if (dc) DeleteDC(dc);
        ReleaseDC(NULL, sdc);
        return;
    }
    HGDIOBJ old = SelectObject(dc, dib);
    const unsigned px = (120u << 24) | (5u << 16) | (7u << 8) | 11u;   // 深色 (10, 14, 24)，Alpha 120 (預乘後的值)
    unsigned* p = (unsigned*)bits;
    std::fill(p, p + (size_t)vw * (size_t)vh, px);
    POINT pos;
    pos.x = vx;
    pos.y = vy;
    SIZE size;
    size.cx = vw;
    size.cy = vh;
    POINT src;
    src.x = 0;
    src.y = 0;
    BLENDFUNCTION bf;
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    UpdateLayeredWindow(g_mirEdBack, sdc, &pos, &size, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 綠 / 藍框的文字標籤：框太小時文字會被截斷、還會擋住要選的區域，所以另用一個小視窗貼在框的下方 (放不下改放上方)，並限制在螢幕內
static void MirEdLabelUpdate(bool isSrc) {
    HWND lbl = isSrc ? g_mirEdLblSrc : g_mirEdLblDst;
    HWND fr = isSrc ? g_mirEdSrc : g_mirEdDst;
    RECT wr;
    if (!lbl || !fr || !GetWindowRect(fr, &wr)) return;
    RECT rg = wr;
    InflateRect(&rg, -kMirEdM, -kMirEdM);   // 兩種框的視窗都比實際範圍大一圈：標籤顯示實際範圍的座標與大小
    int fw = (int)(rg.right - rg.left), fh = (int)(rg.bottom - rg.top);
    std::wstring name = T(isSrc ? S_MIR_FRAME_SRC : S_MIR_FRAME_DST);
    wchar_t num[96];
    // 來源框是遊戲客戶區座標，目標框是螢幕絕對座標
    wsprintfW(num, L"%d, %d)  %d x %d", isSrc ? (int)(rg.left - g_mirEdClient.left) : (int)rg.left, isSrc ? (int)(rg.top - g_mirEdClient.top) : (int)rg.top, fw, fh);
    int s = OverlayDpi();
    HDC sdc = GetDC(NULL);
    HDC dc = CreateCompatibleDC(sdc);
    void* bits = NULL;
    int w = 0, h = 0;
    HBITMAP dib = NULL;
    HGDIOBJ old = NULL;
    {
        // 名稱 (可能是中日韓文字) 與數字分開量測 / 繪製：數字固定用拉丁字型，逗號才會是標準的半型逗號
        Gdiplus::REAL px = (Gdiplus::REAL)MulDiv(12, s, 96);
        Gdiplus::FontFamily latin(L"Segoe UI");
        const Gdiplus::FontFamily* lf = latin.IsAvailable() ? &latin : Gdiplus::FontFamily::GenericSansSerif();
        Gdiplus::Font fname(Gdiplus::FontFamily::GenericSansSerif(), px, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font fnum(lf, px, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        const Gdiplus::StringFormat* tf = Gdiplus::StringFormat::GenericTypographic();
        Gdiplus::RectF b1, b2;
        {
            Gdiplus::Graphics mg(sdc);
            mg.MeasureString(name.c_str(), -1, &fname, Gdiplus::PointF(0.0f, 0.0f), tf, &b1);
            mg.MeasureString(num, -1, &fnum, Gdiplus::PointF(0.0f, 0.0f), tf, &b2);
        }
        int padX = MulDiv(8, s, 96), padY = MulDiv(3, s, 96), gapX = MulDiv(8, s, 96);
        int w1 = (int)ceil(b1.Width), w2 = (int)ceil(b2.Width);
        w = padX * 2 + w1 + gapX + w2;
        h = (int)ceil(std::max(b1.Height, b2.Height)) + padY * 2;
        dib = (dc && w > 0 && h > 0) ? CreateDib32(dc, w, h, &bits) : NULL;
        if (dib && bits) {
            old = SelectObject(dc, dib);
            Gdiplus::Bitmap target(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            Gdiplus::Graphics gfx(&target);
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
            gfx.Clear(Gdiplus::Color(235, 20, 22, 32));
            gfx.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
            gfx.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
            Gdiplus::Pen pen(isSrc ? Gdiplus::Color(255, 60, 200, 90) : Gdiplus::Color(255, 70, 130, 255), 1.0f);
            gfx.DrawRectangle(&pen, 0, 0, w - 1, h - 1);
            Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
            gfx.DrawString(name.c_str(), -1, &fname, Gdiplus::PointF((float)padX, (float)padY), tf, &white);
            gfx.DrawString(num, -1, &fnum, Gdiplus::PointF((float)(padX + w1 + gapX), (float)padY), tf, &white);
            gfx.Flush(Gdiplus::FlushIntentionSync);
        }
    }
    if (dib && bits) {
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        RECT mr;
        if (GetMonitorInfoW(MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcMonitor;
        else mr = g_mirEdClient;
        int gap = MulDiv(2, s, 96);
        POINT pos;
        pos.x = (int)std::max((long)mr.left, std::min((long)wr.left, (long)mr.right - w));   // 水平：靠框的左緣，限制在螢幕內
        pos.y = (int)wr.bottom + gap;                                                         // 垂直：優先放在框下方
        if (pos.y + h > mr.bottom) {
            pos.y = (int)wr.top - h - gap;                                                    // 下方放不下：放在框上方
            if (pos.y < mr.top) pos.y = (int)wr.top + gap;                                    // 上下都放不下 (框佔滿螢幕)：放在框內上緣
        }
        SIZE size;
        size.cx = w;
        size.cy = h;
        POINT src;
        src.x = 0;
        src.y = 0;
        BLENDFUNCTION bf;
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = 255;
        bf.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(lbl, sdc, &pos, &size, dc, &src, 0, &bf, ULW_ALPHA);
    }
    if (old) SelectObject(dc, old);
    if (dib) DeleteObject(dib);
    if (dc) DeleteDC(dc);
    ReleaseDC(NULL, sdc);
}

// 由下而上排列：背景 -> 來源框 -> 目的框 -> 標籤 -> 橫幅 (點擊背景或鏡像視窗顯示時 Z 順序可能被打亂，所以需要重排)
static void MirEdRaise() {
    const UINT zf = SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW;
    HWND z[6] = { g_mirEdBack, g_mirEdSrc, g_mirEdDst, g_mirEdLblSrc, g_mirEdLblDst, g_mirEdBar };
    for (int i = 0; i < 6; ++i) {
        if (z[i]) SetWindowPos(z[i], HWND_TOPMOST, 0, 0, 0, 0, zf);
    }
}

static void MirEdSelect(int which) {
    if (g_mirEdSel == which) return;
    g_mirEdSel = which;
    MirEdPaint(g_mirEdSrc, true);
    MirEdPaint(g_mirEdDst, false);
}

// 方向鍵微調選取的框 (Shift = 10 像素)；來源框限制在遊戲客戶區內
static void MirEdNudge(int dx, int dy) {
    if (g_mirEdSel != 1 && g_mirEdSel != 2) return;   // 沒有選取的框
    HWND h = (g_mirEdSel == 2) ? g_mirEdDst : g_mirEdSrc;
    RECT r;
    if (!h || !GetWindowRect(h, &r)) return;
    int w = (int)(r.right - r.left), hh = (int)(r.bottom - r.top);
    int x = (int)r.left + dx, y = (int)r.top + dy;
    if (h == g_mirEdSrc) {
        RECT c = g_mirEdClient;
        InflateRect(&c, kMirEdM, kMirEdM);
        x = std::max((int)c.left, std::min(x, (int)c.right - w));
        y = std::max((int)c.top, std::min(y, (int)c.bottom - hh));
    }
    HWND oh = (h == g_mirEdSrc) ? g_mirEdDst : g_mirEdSrc;   // 碰到另一個框就停住
    RECT other;
    if (oh && GetWindowRect(oh, &other)) {
        RECT want = { x, y, x + w, y + hh };
        want = MirEdStopAtOther(r, want, other);
        x = (int)want.left;
        y = (int)want.top;
    }
    SetWindowPos(h, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void MirEdKey(WPARAM wp) {
    int step = (GetKeyState(VK_SHIFT) & 0x8000) ? 10 : 1;
    if (wp == VK_ESCAPE && g_mirEdBar) PostMessageW(g_mirEdBar, WM_MIR_EDITEND, 0, 0);
    else if (wp == VK_LEFT) MirEdNudge(-step, 0);
    else if (wp == VK_RIGHT) MirEdNudge(step, 0);
    else if (wp == VK_UP) MirEdNudge(0, -step);
    else if (wp == VK_DOWN) MirEdNudge(0, step);
}

static LRESULT CALLBACK MirEdBackProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ACTIVATE:   // 背景被啟動時 (會成為前景視窗，遊戲就不再是前景，不會收到點擊)，把其他編輯視窗重新排到它上面
        if (LOWORD(wp) != WA_INACTIVE) MirEdRaise();
        return 0;
    case WM_KEYDOWN:   // Esc：取消編輯；方向鍵：微調選取的框
        MirEdKey(wp);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        MirEdSelect(0);   // 沒有點到框 (點到背景的空白處)：取消選取
        MirEdRaise();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void MirEdDestroyWindows() {
    g_mirEdPreview = false;
    HWND a = g_mirEdSrc, b = g_mirEdDst, c = g_mirEdBar, d = g_mirEdBack, e = g_mirEdLblSrc, f = g_mirEdLblDst;
    g_mirEdLblSrc = NULL;
    g_mirEdLblDst = NULL;
    g_mirEdSrc = NULL;
    g_mirEdDst = NULL;
    g_mirEdBar = NULL;
    g_mirEdBack = NULL;
    if (a) DestroyWindow(a);
    if (b) DestroyWindow(b);
    if (c) DestroyWindow(c);
    if (d) DestroyWindow(d);
    if (e) DestroyWindow(e);
    if (f) DestroyWindow(f);
    if (g_mirEdFont) {
        DeleteObject(g_mirEdFont);
        g_mirEdFont = NULL;
    }
    if (g_mirEdFontB) {
        DeleteObject(g_mirEdFontB);
        g_mirEdFontB = NULL;
    }
}

// 開始編輯 (回傳 false = 無法進入，已提示)。cfg = 設定視窗中目前的值，group = 組別編號
static bool MirEditBegin(const MirCfg& cfg, int group) {
    if (g_mirEditing) return false;
    HWND gh = MirGameWindow();
    POINT org;
    org.x = 0;
    org.y = 0;
    int cw = 0, ch = 0;
    if (!gh || IsIconic(gh) || !MirClient(gh, &org, &cw, &ch)) {
        Notify(T(S_NO_GAME));
        return false;
    }
    if (MirIsExclusive(gh)) {
        Notify(T(S_MIR_EXCL_STATUS));
        return false;
    }
    if (!ImgEnsureGdip()) return false;
    if (!g_mirEdClassReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MirEdFrameProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerMirrorFrame";
        RegisterClassExW(&wc);
        wc.lpfnWndProc = MirEdBarProc;
        wc.lpszClassName = L"MabinogiClientManagerMirrorBar";
        wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
        RegisterClassExW(&wc);
        wc.lpfnWndProc = MirEdBackProc;   // 全螢幕背景
        wc.lpszClassName = L"MabinogiClientManagerMirrorBack";
        RegisterClassExW(&wc);
        wc.lpfnWndProc = DefWindowProcW;   // 文字標籤
        wc.lpszClassName = L"MabinogiClientManagerMirrorLabel";
        RegisterClassExW(&wc);
        g_mirEdClassReg = true;
    }
    g_mirEdCfg = cfg;
    g_mirEdZoom100 = cfg.zoom100;
    g_mirEdResultGroup = -1;
    g_mirEdClient.left = org.x;
    g_mirEdClient.top = org.y;
    g_mirEdClient.right = org.x + cw;
    g_mirEdClient.bottom = org.y + ch;
    // 來源框：目前的來源範圍 (依比例模式換算成目前客戶區大小)，超出客戶區的部分裁掉；沒有重疊就放在左上角
    RECT ideal = MirIdealSrc(cfg, cw, ch), cl, vis;
    cl.left = 0;
    cl.top = 0;
    cl.right = cw;
    cl.bottom = ch;
    if (!IntersectRect(&vis, &ideal, &cl)) {
        vis.left = 0;
        vis.top = 0;
        vis.right = std::min(100, cw);
        vis.bottom = std::min(100, ch);
    }
    int sw = std::max(8, (int)(vis.right - vis.left)), sh = std::max(8, (int)(vis.bottom - vis.top));
    int dw, dh;
    MirDestSize(sw, sh, cfg.zoom100, &dw, &dh);
    int dx = cfg.dx, dy = cfg.dy;
    POINT dp;
    dp.x = dx;
    dp.y = dy;
    if (!MonitorFromPoint(dp, MONITOR_DEFAULTTONULL)) {   // 目的位置不在任何螢幕上：放在遊戲畫面的左上角附近
        dx = org.x + 20;
        dy = org.y + 20;
    }
    DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    // 全螢幕 (含多螢幕) 的淺色半透明背景：蓋住後面的項目，避免編輯時點到
    g_mirEdBack = CreateWindowExW(ex & ~(DWORD)WS_EX_NOACTIVATE, L"MabinogiClientManagerMirrorBack", L"", WS_POPUP, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                                  GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN), NULL, NULL, g_hInst, NULL);
    g_mirEdSrc = CreateWindowExW(ex, L"MabinogiClientManagerMirrorFrame", L"", WS_POPUP | WS_THICKFRAME, (int)(org.x + vis.left) - kMirEdM, (int)(org.y + vis.top) - kMirEdM, sw + 2 * kMirEdM, sh + 2 * kMirEdM, NULL, NULL, g_hInst, NULL);
    g_mirEdDst = CreateWindowExW(ex, L"MabinogiClientManagerMirrorFrame", L"", WS_POPUP, dx - kMirEdM, dy - kMirEdM, dw + 2 * kMirEdM, dh + 2 * kMirEdM, NULL, NULL, g_hInst, NULL);
    g_mirEdLblSrc = CreateWindowExW(ex | WS_EX_TRANSPARENT, L"MabinogiClientManagerMirrorLabel", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);   // 滑鼠穿透，不擋操作
    g_mirEdLblDst = CreateWindowExW(ex | WS_EX_TRANSPARENT, L"MabinogiClientManagerMirrorLabel", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, g_hInst, NULL);
    if (!g_mirEdBack || !g_mirEdSrc || !g_mirEdDst || !g_mirEdLblSrc || !g_mirEdLblDst) {
        MirEdDestroyWindows();
        return false;
    }
    MagSetAffinity(g_mirEdBack);
    MagSetAffinity(g_mirEdSrc);
    MagSetAffinity(g_mirEdDst);
    MagSetAffinity(g_mirEdLblSrc);
    MagSetAffinity(g_mirEdLblDst);
    // 橫幅：遊戲所在螢幕的上方中央
    int s = OverlayDpi();
    int bw = MulDiv(680, s, 96), bh = MulDiv(114, s, 96);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    RECT mr;
    if (GetMonitorInfoW(MonitorFromPoint(org, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcWork;
    else mr = g_mirEdClient;
    int bx = mr.left + ((mr.right - mr.left) - bw) / 2, by = mr.top + MulDiv(12, s, 96);
    g_mirEdBar = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"MabinogiClientManagerMirrorBar", L"", WS_POPUP, bx, by, bw, bh, NULL, NULL, g_hInst, NULL);
    if (!g_mirEdBar) {
        MirEdDestroyWindows();
        return false;
    }
    MagSetAffinity(g_mirEdBar);
    g_mirEdBarHot = 0;
    g_mirEdBarDown = 0;
    g_mirEdPreview = false;
    g_mirEdSel = 0;   // 一開始不選取任何框 (綠框維持綠色)；點選框之後才會變黃色並可用方向鍵微調
    std::wstring nm = cfg.name;
    if (nm.empty()) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUPN), group + 1);
        nm = b;
    }
    wchar_t tb[160];
    wsprintfW(tb, T(S_MIR_EDIT_TITLE), nm.c_str());
    g_mirEdTitle = tb;
    g_mirEditing = true;
    g_mirEditGroup = group;
    MirSync();   // 編輯期間：其他組別顯示預覽，這一組由編輯框取代
    MirEdBackPaint();
    MirEdSrcRegion(&g_mirEdInitSrc);
    MirEdDstRegion(&g_mirEdInitDst);
    MirEdPaint(g_mirEdSrc, true);
    MirEdPaint(g_mirEdDst, false);
    MirEdLabelUpdate(true);
    MirEdLabelUpdate(false);
    MirEdBarPaint(g_mirEdBar);
    MirEdRaise();   // 背景 -> 來源框 -> 目的框 -> 橫幅 (鏡像視窗顯示時也會置頂，所以最後才排)
    SetForegroundWindow(g_mirEdBack);   // 背景成為前景視窗：遊戲只有在前景時才處理滑鼠，所以編輯期間點擊不會穿到遊戲
    return true;
}

// 結束編輯 (save = true：記錄座標)，並通知設定視窗
static void MirEditFinish(bool save) {
    if (!g_mirEditing) return;
    bool saved = false;
    if (save && g_mirEdSrc && g_mirEdDst) {
        RECT s, d;
        MirEdSrcRegion(&s);
        MirEdDstRegion(&d);
        int cw = (int)(g_mirEdClient.right - g_mirEdClient.left), ch = (int)(g_mirEdClient.bottom - g_mirEdClient.top);
        int x = std::max(0, std::min(cw - 1, (int)(s.left - g_mirEdClient.left)));
        int y = std::max(0, std::min(ch - 1, (int)(s.top - g_mirEdClient.top)));
        g_mirEdResult = g_mirEdCfg;
        g_mirEdResult.sx = x;
        g_mirEdResult.sy = y;
        g_mirEdResult.sw = std::max(1, std::min((int)(s.right - s.left), cw - x));
        g_mirEdResult.sh = std::max(1, std::min((int)(s.bottom - s.top), ch - y));
        g_mirEdResult.refW = cw;
        g_mirEdResult.refH = ch;
        g_mirEdResult.dx = (int)d.left;
        g_mirEdResult.dy = (int)d.top;
        g_mirEdResultGroup = g_mirEditGroup;
        saved = true;
    }
    MirEdDestroyWindows();
    g_mirEditing = false;
    g_mirEditGroup = -1;
    MirSync();
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_MIREDIT, saved ? 1 : 0, 0);
}

static void MirShutdown() {
    if (g_mirEditing) MirEditFinish(false);
    MirDestroyAll();
}

// ---------------------------------------------------------------------------
//  滑鼠鍵：用鍵盤 (方向鍵 / WASD / 右方數字鍵 8246) 控制滑鼠移動
//  以全域鍵盤勾點 (WH_KEYBOARD_LL) 接管所選的 4 個按鍵：單擊移動 1 像素，長按超過門檻後依時間加速。
//  只有總開關開啟時才安裝勾點；只有按著方向鍵時才有計時器，平常不佔 CPU。
// ---------------------------------------------------------------------------
static const int kMkHoldMin = 50, kMkHoldMax = 2000;
static const int kMkStartMin = 10, kMkStartMax = 3000;
static const int kMkAccelMin = 0, kMkAccelMax = 20000;
static const int kMkMaxMin = 50, kMkMaxMax = 10000;
static const int kMkSlowMin = 5, kMkSlowMax = 100;
static const int kMkFastMin = 100, kMkFastMax = 1000;

struct MkCfg {
    bool master;       // 總開關
    int keySet;        // 0 = 上下左右方向鍵，1 = WASD，2 = 右方數字鍵 8246
    int holdMs;        // 長按判定門檻 (毫秒)
    int startSpeed;    // 起始速度 (像素 / 秒)
    int accel;         // 加速度 (像素 / 秒^2)
    int maxSpeed;      // 最大速度 (像素 / 秒)
    int curve;         // 0 = 線性，1 = 指數
    bool mods;         // 修飾鍵：Shift = 慢速，Ctrl = 快速
    int slowPct;       // Shift 的速度倍率 (%)
    int fastPct;       // Ctrl 的速度倍率 (%)
    bool gameOnly;     // 只在遊戲視窗為前景時接管
    bool intercept;    // 攔截原本的輸入 (低階鍵盤勾點，吃掉按鍵)；關閉 = 用 Raw Input 旁聽，按鍵仍會送給遊戲
    bool acceptSim;    // 接受遠端控制 / 其他程式模擬 (SendInput) 的按鍵
    bool looseExt;     // 模擬的方向鍵不檢查「擴充」旗標 (部分遠端軟體送出的方向鍵沒有這個旗標)
    int moveMode;      // 游標移動方式：0 = SetCursorPos，1 = SendInput (模擬滑鼠輸入)
    bool debug;        // 診斷：把按鍵事件記錄在「關於」頁的記錄 (不寫入檔案)
};
static MkCfg g_mk = { false, 0, 300, 200, 1200, 1500, 0, true, 25, 300, false, true, true, true, 0, false };

// 設定視窗開啟期間，放大鏡 / 滑鼠鍵的變更只即時預覽；「套用」「確定」才寫入 ini，「取消」回復成這份備份
static MagCfg g_magBack;
static MkCfg g_mkBack;

static void MkLoadSettings() {
    g_mk.master = IniBool(L"MouseKeyMaster", 0);
    g_mk.keySet = IniInt(L"MouseKeySet", 0, 0, 2);
    g_mk.holdMs = IniInt(L"MouseKeyHoldMs", 300, kMkHoldMin, kMkHoldMax);
    g_mk.startSpeed = IniInt(L"MouseKeyStartSpeed", 200, kMkStartMin, kMkStartMax);
    g_mk.accel = IniInt(L"MouseKeyAccel", 1200, kMkAccelMin, kMkAccelMax);
    g_mk.maxSpeed = IniInt(L"MouseKeyMaxSpeed", 1500, kMkMaxMin, kMkMaxMax);
    g_mk.curve = IniInt(L"MouseKeyCurve", 0, 0, 1);
    g_mk.mods = IniBool(L"MouseKeyModifiers", 1);
    g_mk.slowPct = IniInt(L"MouseKeySlowPercent", 25, kMkSlowMin, kMkSlowMax);
    g_mk.fastPct = IniInt(L"MouseKeyFastPercent", 300, kMkFastMin, kMkFastMax);
    g_mk.gameOnly = IniBool(L"MouseKeyGameOnly", 0);
    g_mk.intercept = IniBool(L"MouseKeyIntercept", 1);
    g_mk.acceptSim = IniBool(L"MouseKeyAcceptSimulated", 1);
    g_mk.looseExt = IniBool(L"MouseKeyLooseExtended", 1);
    g_mk.moveMode = IniInt(L"MouseKeyMoveMode", 0, 0, 1);
    g_mk.debug = IniBool(L"MouseKeyDebug", 0);
}

static void MkSaveAll() {
    SaveInt(L"MouseKeyMaster", g_mk.master ? 1 : 0);
    SaveInt(L"MouseKeySet", g_mk.keySet);
    SaveInt(L"MouseKeyHoldMs", g_mk.holdMs);
    SaveInt(L"MouseKeyStartSpeed", g_mk.startSpeed);
    SaveInt(L"MouseKeyAccel", g_mk.accel);
    SaveInt(L"MouseKeyMaxSpeed", g_mk.maxSpeed);
    SaveInt(L"MouseKeyCurve", g_mk.curve);
    SaveInt(L"MouseKeyModifiers", g_mk.mods ? 1 : 0);
    SaveInt(L"MouseKeySlowPercent", g_mk.slowPct);
    SaveInt(L"MouseKeyFastPercent", g_mk.fastPct);
    SaveInt(L"MouseKeyGameOnly", g_mk.gameOnly ? 1 : 0);
    SaveInt(L"MouseKeyIntercept", g_mk.intercept ? 1 : 0);
    SaveInt(L"MouseKeyAcceptSimulated", g_mk.acceptSim ? 1 : 0);
    SaveInt(L"MouseKeyLooseExtended", g_mk.looseExt ? 1 : 0);
    SaveInt(L"MouseKeyMoveMode", g_mk.moveMode);
    SaveInt(L"MouseKeyDebug", g_mk.debug ? 1 : 0);
}

static void MkSaveMissing() {
    if (!IniHasS(L"Settings", L"MouseKeyMaster")) SaveInt(L"MouseKeyMaster", g_mk.master ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeySet")) SaveInt(L"MouseKeySet", g_mk.keySet);
    if (!IniHasS(L"Settings", L"MouseKeyHoldMs")) SaveInt(L"MouseKeyHoldMs", g_mk.holdMs);
    if (!IniHasS(L"Settings", L"MouseKeyStartSpeed")) SaveInt(L"MouseKeyStartSpeed", g_mk.startSpeed);
    if (!IniHasS(L"Settings", L"MouseKeyAccel")) SaveInt(L"MouseKeyAccel", g_mk.accel);
    if (!IniHasS(L"Settings", L"MouseKeyMaxSpeed")) SaveInt(L"MouseKeyMaxSpeed", g_mk.maxSpeed);
    if (!IniHasS(L"Settings", L"MouseKeyCurve")) SaveInt(L"MouseKeyCurve", g_mk.curve);
    if (!IniHasS(L"Settings", L"MouseKeyModifiers")) SaveInt(L"MouseKeyModifiers", g_mk.mods ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeySlowPercent")) SaveInt(L"MouseKeySlowPercent", g_mk.slowPct);
    if (!IniHasS(L"Settings", L"MouseKeyFastPercent")) SaveInt(L"MouseKeyFastPercent", g_mk.fastPct);
    if (!IniHasS(L"Settings", L"MouseKeyGameOnly")) SaveInt(L"MouseKeyGameOnly", g_mk.gameOnly ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyIntercept")) SaveInt(L"MouseKeyIntercept", g_mk.intercept ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyAcceptSimulated")) SaveInt(L"MouseKeyAcceptSimulated", g_mk.acceptSim ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyLooseExtended")) SaveInt(L"MouseKeyLooseExtended", g_mk.looseExt ? 1 : 0);
    if (!IniHasS(L"Settings", L"MouseKeyMoveMode")) SaveInt(L"MouseKeyMoveMode", g_mk.moveMode);
    if (!IniHasS(L"Settings", L"MouseKeyDebug")) SaveInt(L"MouseKeyDebug", g_mk.debug ? 1 : 0);
}

static HHOOK g_mkHook = NULL;
static UINT_PTR g_mkTimer = 0;
static bool g_mkDown[4] = { false, false, false, false };   // 目前按住的方向：上、下、左、右
static bool g_mkMoving = false;                             // 已超過長按門檻，正在持續移動
static double g_mkHoldStart = 0, g_mkLast = 0;              // 秒 (QueryPerformanceCounter)
static double g_mkAccX = 0, g_mkAccY = 0;                   // 不足 1 像素的餘數

static double MkNow() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (double)q.QuadPart / g_qpcFreq;
}

static bool MkAnyDown() {
    return g_mkDown[0] || g_mkDown[1] || g_mkDown[2] || g_mkDown[3];
}

static void MkStopTimer() {
    if (g_mkTimer) {
        KillTimer(NULL, g_mkTimer);
        g_mkTimer = 0;
    }
}

static void MkReset() {
    for (int i = 0; i < 4; ++i) g_mkDown[i] = false;
    g_mkMoving = false;
    g_mkAccX = g_mkAccY = 0;
    MkStopTimer();
}

// 這個按鍵是哪個方向 (0 上、1 下、2 左、3 右)；不是所選按鍵組的按鍵回傳 -1
// ext = 「擴充」旗標；injected = 其他程式 / 遠端軟體模擬的按鍵
static int MkDirOf(DWORD vk, bool ext, bool injected) {
    if (g_mk.keySet == 1) {
        if (vk == 'W') return 0;
        if (vk == 'S') return 1;
        if (vk == 'A') return 2;
        if (vk == 'D') return 3;
        return -1;
    }
    if (g_mk.keySet == 2) {
        if (vk == VK_NUMPAD8) return 0;
        if (vk == VK_NUMPAD2) return 1;
        if (vk == VK_NUMPAD4) return 2;
        if (vk == VK_NUMPAD6) return 3;
    }
    // 方向鍵：獨立的方向鍵有「擴充」旗標；NumLock 關閉時，右方數字鍵 8 2 4 6 會變成沒有擴充旗標的方向鍵
    bool extOk = (ext == (g_mk.keySet != 2));
    if (!extOk && injected && g_mk.looseExt && g_mk.keySet != 2) extOk = true;   // 部分遠端軟體送出的方向鍵沒有擴充旗標：模擬的按鍵不檢查
    if (extOk) {
        if (vk == VK_UP) return 0;
        if (vk == VK_DOWN) return 1;
        if (vk == VK_LEFT) return 2;
        if (vk == VK_RIGHT) return 3;
    }
    return -1;
}

// 要讓按鍵照常送給前景視窗的情況：按著 Alt / Windows 鍵 (Alt+方向鍵等系統組合鍵)、本工具自己的視窗在前景 (設定視窗與選單要能用方向鍵操作)、
// 以及設定了「只在遊戲視窗為前景時啟用」但前景不是遊戲
static bool MkShouldPass() {
    if ((GetAsyncKeyState(VK_MENU) & 0x8000) || (GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000)) return true;
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid == GetCurrentProcessId()) return true;
    }
    if (g_mk.gameOnly && !IsGameForeground(fg)) return true;
    return false;
}

// 長按超過門檻後經過 t 秒的速度 (像素 / 秒)。指數曲線的起始加速度與線性相同，之後越來越快
static double MkSpeedAt(double t) {
    double v0 = (double)g_mk.startSpeed, a = (double)g_mk.accel;
    double v = v0 + a * t;
    if (g_mk.curve == 1) v = v0 * std::exp(std::min(50.0, a * t / v0));
    return std::min(v, (double)std::max(g_mk.maxSpeed, g_mk.startSpeed));
}

// 游標移動：0 = SetCursorPos (精準)；1 = SendInput 的絕對座標移動 (會產生真的滑鼠輸入事件，部分遠端軟體 / 遊戲才看得到)
static void MkMoveBy(int dx, int dy) {
    POINT p;
    if (!GetCursorPos(&p)) return;
    int nx = p.x + dx, ny = p.y + dy;
    if (g_mk.moveMode == 1) {
        int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (vw > 0 && vh > 0) {
            nx = std::max(vx, std::min(vx + vw - 1, nx));
            ny = std::max(vy, std::min(vy + vh - 1, ny));
            INPUT in;
            ZeroMemory(&in, sizeof(in));
            in.type = INPUT_MOUSE;
            in.mi.dx = (LONG)(((long long)(nx - vx) * 65536 + vw - 1) / vw);   // 正規化座標 (向上取整才會落在正確的像素)
            in.mi.dy = (LONG)(((long long)(ny - vy) * 65536 + vh - 1) / vh);
            in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            if (SendInput(1, &in, sizeof(INPUT)) == 1) return;
        }
    }
    SetCursorPos(nx, ny);
}

static void MkTap(int d) {
    static const int dxs[4] = { 0, 0, -1, 1 }, dys[4] = { -1, 1, 0, 0 };
    MkMoveBy(dxs[d], dys[d]);
}

static void CALLBACK MkTimerProc(HWND, UINT, UINT_PTR, DWORD) {
    if (!MkAnyDown()) {
        MkStopTimer();
        return;
    }
    HWND fg = GetForegroundWindow();
    if (!fg || (g_mk.gameOnly && !IsGameForeground(fg))) {   // 沒有前景視窗 = 在安全桌面 (UAC / Ctrl+Alt+Del)，收不到放開按鍵的事件，所以直接停止
        MkReset();
        return;
    }
    double now = MkNow();
    double dt = std::min(0.1, now - g_mkLast);
    g_mkLast = now;
    double heldMs = (now - g_mkHoldStart) * 1000.0;
    if (heldMs < (double)g_mk.holdMs) return;   // 還在判定門檻內：只有按下時的 1 像素
    double over = (heldMs - (double)g_mk.holdMs) / 1000.0;
    if (!g_mkMoving) {
        g_mkMoving = true;
        dt = std::min(dt, over);
    }
    int dx = (g_mkDown[3] ? 1 : 0) - (g_mkDown[2] ? 1 : 0);
    int dy = (g_mkDown[1] ? 1 : 0) - (g_mkDown[0] ? 1 : 0);
    if (dx == 0 && dy == 0) return;
    double v = MkSpeedAt(over);
    if (g_mk.mods) {   // 倍率套用在最後的速度上，所以 Ctrl 不受最大速度限制
        if (GetAsyncKeyState(VK_SHIFT) & 0x8000) v *= g_mk.slowPct / 100.0;
        else if (GetAsyncKeyState(VK_CONTROL) & 0x8000) v *= g_mk.fastPct / 100.0;
    }
    double len = std::sqrt((double)(dx * dx + dy * dy));   // 斜向時速度和單向相同
    g_mkAccX += dx / len * v * dt;
    g_mkAccY += dy / len * v * dt;
    int ix = (int)g_mkAccX, iy = (int)g_mkAccY;
    if (ix == 0 && iy == 0) return;
    g_mkAccX -= ix;
    g_mkAccY -= iy;
    MkMoveBy(ix, iy);
}

// 診斷：只記錄可能是滑鼠鍵的按鍵 (方向鍵、WASD、右方數字鍵 8 2 4 6)
static bool MkIsCandidateVk(DWORD vk) {
    return vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D' ||
           vk == VK_NUMPAD8 || vk == VK_NUMPAD2 || vk == VK_NUMPAD4 || vk == VK_NUMPAD6;
}

static void MkDbgLog(const char* src, DWORD vk, DWORD scan, bool ext, bool injected, bool down, const char* result) {
    char b[200];
    snprintf(b, sizeof(b), "t=%llu %s vk=0x%02X scan=0x%02X ext=%d injected=%d %s -> %s", (unsigned long long)(GetTickCount64() % 1000000ULL), src, (unsigned)vk,
             (unsigned)scan, ext ? 1 : 0, injected ? 1 : 0, down ? "down" : "up", result);
    g_mkDbgLines.push_back(b);
    if (g_mkDbgLines.size() > 60) g_mkDbgLines.erase(g_mkDbgLines.begin(), g_mkDbgLines.begin() + (g_mkDbgLines.size() - 60));
}

// 共用的按鍵處理 (低階鍵盤勾點與 Raw Input 都呼叫這裡)。回傳 true = 這個事件屬於滑鼠鍵 (攔截模式下要吃掉)
static bool MkKeyEvent(DWORD vk, DWORD scan, bool ext, bool injected, bool down, const char* src) {
    const char* why = "ignored: not a mouse key (key set / extended flag)";
    bool taken = false, repeat = false;
    int d = -1;
    if (injected && !g_mk.acceptSim) {
        why = "ignored: simulated key (option off)";
    } else {
        d = MkDirOf(vk, ext, injected);
    }
    if (d >= 0) {
        if (down) {
            if (g_mkDown[d]) {   // 按住時系統送出的重複按鍵
                taken = true;
                repeat = true;
                why = "repeat";
            } else if (MkShouldPass()) {
                why = "passed: Alt/Win held, own window in front, or game not in front";
            } else {
                bool first = !MkAnyDown();
                g_mkDown[d] = true;
                if (first) {
                    double now = MkNow();
                    g_mkHoldStart = now;
                    g_mkLast = now;
                    g_mkMoving = false;
                    g_mkAccX = g_mkAccY = 0;
                    if (!g_mkTimer) g_mkTimer = SetTimer(NULL, 0, 8, MkTimerProc);
                }
                if (!g_mkMoving) MkTap(d);   // 單擊：移動 1 像素
                taken = true;
                why = "accepted";
            }
        } else {
            if (g_mkDown[d]) {   // 只處理自己接管的按鍵的放開事件
                g_mkDown[d] = false;
                if (!MkAnyDown()) MkReset();
                taken = true;
                why = "accepted (release)";
            } else {
                why = "release not tracked";
            }
        }
    }
    if (g_mk.debug && !repeat && MkIsCandidateVk(vk)) MkDbgLog(src, vk, scan, ext, injected, down, why);
    return taken;
}

static LRESULT CALLBACK MkKeyboardProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && lp) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        bool down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN), up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
        if (down || up) {
            if (MkKeyEvent(k->vkCode, k->scanCode, (k->flags & LLKHF_EXTENDED) != 0, (k->flags & LLKHF_INJECTED) != 0, down, "hook")) return 1;   // 攔截：吃掉
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

// 旁聽模式 (不攔截)：用 Raw Input 接收鍵盤事件，按鍵仍照常送給遊戲與其他程式。
// 模擬的按鍵 (SendInput / 遠端軟體) 的 hDevice 是 NULL
static HWND g_mkRawWnd = NULL;
static bool g_mkRawClass = false;

static LRESULT CALLBACK MkRawProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INPUT) {
        UINT size = 0;
        if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, NULL, &size, sizeof(RAWINPUTHEADER)) == 0 && size > 0 && size <= 256) {
            alignas(RAWINPUT) BYTE buf[256];
            if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == size) {
                const RAWINPUT* ri = (const RAWINPUT*)buf;
                if (ri->header.dwType == RIM_TYPEKEYBOARD && ri->data.keyboard.VKey != 0xFF) {
                    const RAWKEYBOARD& k = ri->data.keyboard;
                    MkKeyEvent(k.VKey, k.MakeCode, (k.Flags & RI_KEY_E0) != 0, ri->header.hDevice == NULL, (k.Flags & RI_KEY_BREAK) == 0, "raw");
                }
            }
        }
    }
    return DefWindowProcW(h, msg, wp, lp);   // WM_INPUT 必須交給 DefWindowProc 讓系統清理
}

static bool MkRawStart() {
    if (g_mkRawWnd) return true;
    if (!g_mkRawClass) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = MkRawProc;
        wc.hInstance = g_hInst;
        wc.lpszClassName = L"MabinogiClientManagerMouseKeyRaw";
        if (!RegisterClassExW(&wc)) return false;
        g_mkRawClass = true;
    }
    g_mkRawWnd = CreateWindowExW(0, L"MabinogiClientManagerMouseKeyRaw", L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, g_hInst, NULL);   // 不會顯示的視窗，只用來接收 WM_INPUT
    if (!g_mkRawWnd) return false;
    RAWINPUTDEVICE rid;
    rid.usUsagePage = 0x01;   // 一般桌面
    rid.usUsage = 0x06;       // 鍵盤
    rid.dwFlags = RIDEV_INPUTSINK;   // 不在前景也接收
    rid.hwndTarget = g_mkRawWnd;
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        DestroyWindow(g_mkRawWnd);
        g_mkRawWnd = NULL;
        return false;
    }
    return true;
}

static void MkRawStop() {
    if (!g_mkRawWnd) return;
    RAWINPUTDEVICE rid;
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x06;
    rid.dwFlags = RIDEV_REMOVE;
    rid.hwndTarget = NULL;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));
    DestroyWindow(g_mkRawWnd);
    g_mkRawWnd = NULL;
}

// 把目前的設定套用：沒啟用就移除勾點 / Raw Input (不佔 CPU)；攔截模式用低階勾點，旁聽模式用 Raw Input
static void MkSync() {
    MkReset();
    bool wantHook = g_mk.master && g_mk.intercept;
    bool wantRaw = g_mk.master && !g_mk.intercept;
    if (wantHook) {
        if (!g_mkHook) g_mkHook = SetWindowsHookExW(WH_KEYBOARD_LL, MkKeyboardProc, g_hInst, 0);
    } else if (g_mkHook) {
        UnhookWindowsHookEx(g_mkHook);
        g_mkHook = NULL;
    }
    if (wantRaw) MkRawStart();
    else MkRawStop();
}

static void MkShutdown() {
    MkReset();
    if (g_mkHook) {
        UnhookWindowsHookEx(g_mkHook);
        g_mkHook = NULL;
    }
    MkRawStop();
}

// 設定視窗的頁面 (左側選單)
enum SetPage { SP_WINDOW = 0, SP_PRIO, SP_CPU, SP_MON, SP_IMG, SP_TMR, SP_MAG, SP_MK, SP_MIR, SP_DYE, SP_OTHER, SP_ABOUT, SP_MKX, SP_COUNT };   // SP_MKX (滑鼠鍵的輸入方式進階設定) 不在左側分類清單，由滑鼠鍵頁的按鈕進入
static const int kSpNavCount = SP_MKX;   // 左側分類清單的項目數
#define WM_SD_SELPAGE (WM_APP + 10)   // 切換到指定的頁面 (wp = 頁面)
#define WM_SD_MAGCHANGED (WM_APP + 14)   // 放大鏡：總開關在視窗外被變更 (選單)，重新載入此頁
#define WM_SD_MKCHANGED (WM_APP + 15)   // 滑鼠鍵：總開關在視窗外被變更 (選單)，重新載入此頁
#define WM_SD_TMRCHANGED (WM_APP + 13)   // 倒數/計時器：總開關等在視窗外被變更 (選單)，重新載入此頁
#define WM_SD_LANG (WM_APP + 19)   // 介面語言在視窗外被變更 (選單)，以新語言重新建立視窗
#define WM_SD_IMGCHANGED (WM_APP + 11)   // 圖片置頂：圖片被拖曳 / 縮放 / 微調 (wp = 組別，-1 = 全部重新載入)

static const wchar_t* PrioName(int lv);
static const wchar_t* IoName(int lv);
static std::wstring CoreTypeText(int core);
static void HandleCommand(int id);

enum MonDlgIds {
    MD_CPU = 2001, MD_CPU_PCT, MD_CPU_ACT, MD_RAM, MD_RAM_PCT, MD_RAM_ACT, MD_GPU, MD_VRAM, MD_VRAM_PCT, MD_VRAM_ACT, MD_FPS, MD_LAT,
    MD_ENABLE, MD_LAYOUT, MD_SEP, MD_INTERVAL, MD_METHOD, MD_LATMETHOD, MD_ORDER, MD_FONT, MD_TEXTCOLOR, MD_TEXTSWATCH, MD_OUTLINE, MD_OUTSWATCH, MD_OPACITY, MD_BGCOLOR, MD_BGSWATCH,
    MD_LOCKNOBG, MD_FGONLY, MD_LOCK, MD_RESETPOS, MD_APPLY, MD_LIMSTYLE
};

struct MonDlgCtx {
    OvSettings before;   // 開啟視窗時的狀態 (按取消時回復)
    HBRUSH sw[3];        // 三個色塊預覽用的筆刷
    int dragIdx;         // 順序清單拖曳中的項目
    int insertPos;       // 順序清單目前顯示插入線的位置 (-1 = 沒有)
};

static const int kOvIntervals[] = { 500, 1000, 2000 };
static const int kOvIntervalCount = (int)(sizeof(kOvIntervals) / sizeof(kOvIntervals[0]));
static const int kOvFontSizes[] = { 10, 12, 14, 16, 18, 20, 24 };
static const int kOvFontCount = (int)(sizeof(kOvFontSizes) / sizeof(kOvFontSizes[0]));
static const int kOvOpacities[] = { 100, 90, 80, 70, 60, 50, 40 };
static const int kOvOpacityCount = (int)(sizeof(kOvOpacities) / sizeof(kOvOpacities[0]));

static bool DlgChecked(HWND dlg, int id) {
    return SendDlgItemMessageW(dlg, id, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

static void DlgSetChecked(HWND dlg, int id, bool v) {
    CheckDlgButton(dlg, id, v ? BST_CHECKED : BST_UNCHECKED);
}

static void ComboAdd(HWND dlg, int id, const wchar_t* label, int value) {
    LRESULT i = SendDlgItemMessageW(dlg, id, CB_ADDSTRING, 0, (LPARAM)label);
    SendDlgItemMessageW(dlg, id, CB_SETITEMDATA, (WPARAM)i, (LPARAM)value);
}

static int ComboValue(HWND dlg, int id, int def) {
    LRESULT sel = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
    if (sel < 0) return def;
    return (int)SendDlgItemMessageW(dlg, id, CB_GETITEMDATA, (WPARAM)sel, 0);
}

// kind：0 = 字體大小、1 = 不透明度、2 = 更新頻率
static std::wstring ComboLabel(int kind, int v) {
    wchar_t b[48];
    if (kind == 0) {
        wsprintfW(b, L"%d pt", v);
    } else if (kind == 1) {
        wsprintfW(b, L"%d%%", v);
    } else {
        if (v == 500) return T(S_MON_EVERY_05);
        if (v == 1000) return T(S_MON_EVERY_1);
        if (v == 2000) return T(S_MON_EVERY_2);
        wsprintfW(b, L"%d ms", v);
    }
    return b;
}

// 下拉選單列出預設值；目前的值如果不在預設值裡 (例如手動改了 ini)，會多加一個項目保留原值，不會被改掉
static void ComboFill(HWND dlg, int id, const int* vals, int n, int cur, int kind) {
    int sel = -1;
    for (int i = 0; i < n; ++i) {
        ComboAdd(dlg, id, ComboLabel(kind, vals[i]).c_str(), vals[i]);
        if (vals[i] == cur) sel = i;
    }
    if (sel < 0) {
        ComboAdd(dlg, id, ComboLabel(kind, cur).c_str(), cur);
        sel = n;
    }
    SendDlgItemMessageW(dlg, id, CB_SETCURSEL, (WPARAM)sel, 0);
}

static void UpdateSwatch(HWND dlg, MonDlgCtx* c, int idx) {
    static const int editIds[3] = { MD_TEXTCOLOR, MD_OUTLINE, MD_BGCOLOR };
    static const int swIds[3] = { MD_TEXTSWATCH, MD_OUTSWATCH, MD_BGSWATCH };
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, editIds[idx], b, 32);
    unsigned v;
    COLORREF col = ParseHex6(b, &v) ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (c->sw[idx]) DeleteObject(c->sw[idx]);
    c->sw[idx] = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, swIds[idx]), NULL, TRUE);
}

// 讀取視窗上的所有設定；色碼格式不對時提示並回傳 false
static bool ReadMonDlg(HWND dlg, OvSettings& s) {
    s = CaptureOv();   // 位置等不在視窗上的項目沿用目前的值
    s.cpu = DlgChecked(dlg, MD_CPU);
    s.cpuPct = DlgChecked(dlg, MD_CPU_PCT);
    s.cpuGhz = DlgChecked(dlg, MD_CPU_ACT);
    s.ram = DlgChecked(dlg, MD_RAM);
    s.ramPct = DlgChecked(dlg, MD_RAM_PCT);
    s.ramMb = DlgChecked(dlg, MD_RAM_ACT);
    s.gpu = DlgChecked(dlg, MD_GPU);
    s.vram = DlgChecked(dlg, MD_VRAM);
    s.vramPct = DlgChecked(dlg, MD_VRAM_PCT);
    s.vramMb = DlgChecked(dlg, MD_VRAM_ACT);
    s.fps = DlgChecked(dlg, MD_FPS);
    s.latency = DlgChecked(dlg, MD_LAT);
    s.layout = ComboValue(dlg, MD_LAYOUT, s.layout);
    s.limitStyle = ComboValue(dlg, MD_LIMSTYLE, s.limitStyle);
    s.cpuMethod = ComboValue(dlg, MD_METHOD, s.cpuMethod);
    s.latMethod = ComboValue(dlg, MD_LATMETHOD, s.latMethod);
    s.enabled = DlgChecked(dlg, MD_ENABLE);
    {
        wchar_t sb[32];
        sb[0] = 0;
        GetDlgItemTextW(dlg, MD_SEP, sb, 32);
        std::wstring sp = sb;
        while (!sp.empty() && sp[0] == L' ') sp.erase(0, 1);
        while (!sp.empty() && sp[sp.size() - 1] == L' ') sp.erase(sp.size() - 1, 1);
        s.separator = sp;
        s.order.clear();
        int cnt = (int)SendDlgItemMessageW(dlg, MD_ORDER, LB_GETCOUNT, 0, 0);
        for (int i = 0; i < cnt; ++i) s.order.push_back((int)SendDlgItemMessageW(dlg, MD_ORDER, LB_GETITEMDATA, (WPARAM)i, 0));
    }
    s.intervalMs = ComboValue(dlg, MD_INTERVAL, s.intervalMs);
    s.fontSize = ComboValue(dlg, MD_FONT, s.fontSize);
    s.opacity = ComboValue(dlg, MD_OPACITY, s.opacity);
    s.lockNoBg = DlgChecked(dlg, MD_LOCKNOBG);
    s.fgOnly = DlgChecked(dlg, MD_FGONLY);
    s.locked = DlgChecked(dlg, MD_LOCK);
    static const int ids[3] = { MD_TEXTCOLOR, MD_OUTLINE, MD_BGCOLOR };
    unsigned cols[3];
    for (int i = 0; i < 3; ++i) {
        wchar_t b[32];
        b[0] = 0;
        GetDlgItemTextW(dlg, ids[i], b, 32);
        if (!ParseHex6(b, &cols[i])) {
            SendMessageW(dlg, WM_SD_SELPAGE, (WPARAM)SP_MON, 0);   // 色碼在「效能監控」頁：先切換到該頁
            MessageBoxW(dlg, T(S_DLG_COLOR_BAD), L"Mabinogi Client Manager", MB_OK | MB_ICONWARNING);
            SetFocus(GetDlgItem(dlg, ids[i]));
            return false;
        }
    }
    s.textColor = cols[0];
    s.outlineColor = cols[1];
    s.bgColor = cols[2];
    return true;
}

static void ClearDebugText() {
    g_mkDbgLines.clear();
    {
        std::lock_guard<std::mutex> lk(g_dbgMtx);
        g_cpuDbg.clear();
        g_latDbg.clear();
    }
    std::lock_guard<std::mutex> lk(g_etwDbgMtx);
    g_etwSeen.clear();
}

// 在順序清單的第 pos 項之前畫一條插入線 (pos = 項目數 → 最後一項之後；pos < 0 → 清除)
static void ShowInsertLine(HWND lb, MonDlgCtx* c, int pos) {
    if (c->insertPos == pos) return;
    c->insertPos = pos;
    InvalidateRect(lb, NULL, TRUE);
    UpdateWindow(lb);
    int count = (int)SendMessageW(lb, LB_GETCOUNT, 0, 0);
    if (pos < 0 || count <= 0) return;
    RECT ir, cr;
    ZeroMemory(&ir, sizeof(ir));
    int y;
    if (pos >= count) {
        SendMessageW(lb, LB_GETITEMRECT, (WPARAM)(count - 1), (LPARAM)&ir);
        y = ir.bottom;
    } else {
        SendMessageW(lb, LB_GETITEMRECT, (WPARAM)pos, (LPARAM)&ir);
        y = ir.top;
    }
    GetClientRect(lb, &cr);
    if (y < 1) y = 1;
    if (y > cr.bottom - 2) y = cr.bottom - 2;
    HDC dc = GetDC(lb);
    if (dc) {
        HPEN pen = CreatePen(PS_SOLID, 2, GetSysColor(COLOR_HIGHLIGHT));
        HGDIOBJ old = SelectObject(dc, pen);
        MoveToEx(dc, cr.left + 2, y, NULL);
        LineTo(dc, cr.right - 2, y);
        SelectObject(dc, old);
        DeleteObject(pen);
        ReleaseDC(lb, dc);
    }
}

static void CopyTextToClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (h) {
        void* p = GlobalLock(h);
        if (p) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(h);
            if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
        } else {
            GlobalFree(h);
        }
    }
    CloseClipboard();
}

static UINT g_dragListMsg = 0;   // 拖曳清單的通知訊息 (comctl32 的 MakeDragList)

// 把清單中第 from 項移到第 to 項之前 (to = 0..項目數)
static void ListMove(HWND lb, int from, int to) {
    int count = (int)SendMessageW(lb, LB_GETCOUNT, 0, 0);
    if (from < 0 || from >= count || to < 0 || to > count) return;
    if (to == from || to == from + 1) return;
    wchar_t buf[64];
    buf[0] = 0;
    SendMessageW(lb, LB_GETTEXT, (WPARAM)from, (LPARAM)buf);
    LRESULT data = SendMessageW(lb, LB_GETITEMDATA, (WPARAM)from, 0);
    SendMessageW(lb, LB_DELETESTRING, (WPARAM)from, 0);
    int pos = (to > from) ? to - 1 : to;
    LRESULT idx = SendMessageW(lb, LB_INSERTSTRING, (WPARAM)pos, (LPARAM)buf);
    SendMessageW(lb, LB_SETITEMDATA, (WPARAM)idx, (LPARAM)data);
    SendMessageW(lb, LB_SETCURSEL, (WPARAM)idx, 0);
}

static void TmplAlign(std::vector<WORD>& v) {
    if (v.size() & 1) v.push_back(0);
}

static void TmplStr(std::vector<WORD>& v, const wchar_t* s) {
    while (*s) v.push_back((WORD)*s++);
    v.push_back(0);
}

static void TmplItem(std::vector<WORD>& v, DWORD style, short x, short y, short cx, short cy, WORD id, WORD classAtom, const wchar_t* text) {
    TmplAlign(v);
    v.push_back((WORD)(style & 0xFFFF));
    v.push_back((WORD)(style >> 16));
    v.push_back(0);
    v.push_back(0);   // 擴充樣式
    v.push_back((WORD)x);
    v.push_back((WORD)y);
    v.push_back((WORD)cx);
    v.push_back((WORD)cy);
    v.push_back(id);
    v.push_back(0xFFFF);
    v.push_back(classAtom);   // 0x0080 按鈕、0x0081 編輯、0x0082 靜態文字、0x0085 下拉式方塊
    TmplStr(v, text);
    v.push_back(0);   // 沒有建立資料
}

static void TmplItemCls(std::vector<WORD>& v, DWORD style, short x, short y, short cx, short cy, WORD id, const wchar_t* cls, const wchar_t* text) {
    TmplAlign(v);
    v.push_back((WORD)(style & 0xFFFF));
    v.push_back((WORD)(style >> 16));
    v.push_back(0);
    v.push_back(0);   // 擴充樣式
    v.push_back((WORD)x);
    v.push_back((WORD)y);
    v.push_back((WORD)cx);
    v.push_back((WORD)cy);
    v.push_back(id);
    TmplStr(v, cls);    // 以名稱指定控制項類別 (例如 SysListView32)
    TmplStr(v, text);
    v.push_back(0);     // 沒有建立資料
}

// ---------------------------------------------------------------------------
//  設定視窗：左側選單 (sidebar) 依設定種類分類，右側顯示該類別的設定
//  類別：遊戲視窗 / 優先權 / 親和性 / CPU 限制 / 效能監控 / 其他 / 關於
//  按「套用」或「確定」才會變更 (效能監控頁的語意同以前：套用 = 立即變更監控畫面但不寫入 ini，確定 = 寫入 ini，取消 = 回復)
// ---------------------------------------------------------------------------
enum SetDlgIds {
    SD_NAV = 6001,
    SD_W_BORDERLESS, SD_W_LOCK, SD_W_LOCKSTYLE, SD_W_HIDETB, SD_W_RESET, SD_W_CLIP, SD_W_MARGIN, SD_W_CLIPBL,
    SD_P_CPU, SD_P_GPU, SD_P_IO, SD_P_ALL, SD_P_P, SD_P_PNOHT, SD_P_E, SD_P_AFF, SD_P_TIP,
    SD_C_ENABLE, SD_C_ECO, SD_C_COND, SD_C_RATIO,
    SD_O_DBL, SD_O_LANG,
    SD_AUTO_BASE = 6500     // 靜態文字 / 群組框的自動編號
};
enum { AB_LOG = 3001, AB_COPY, AB_PAUSE, AB_LINK };
enum ImgDlgIds {
    SD_I_MASTER = 6100, SD_I_SEL, SD_I_ENABLE, SD_I_LOCK, SD_I_NAME, SD_I_SRC, SD_I_PATH, SD_I_BROWSE,
    SD_I_OPACITY, SD_I_SCALE, SD_I_X, SD_I_Y, SD_I_W, SD_I_H, SD_I_FLIP, SD_I_ROT, SD_I_Z, SD_I_FGONLY, SD_I_GIFPAUSE, SD_I_GIFSPEED, SD_I_COLOR, SD_I_COLORSW, SD_I_RESETSIZE, SD_I_ADD, SD_I_DEL,
    SD_I_NBG, SD_I_NBGSW, SD_I_NFG, SD_I_NFGSW, SD_I_NFONT, SD_I_NSIZE, SD_I_NWRAP, SD_I_NBORDER, SD_I_NBWIDTH, SD_I_NBCOLOR, SD_I_NBCSW,   // 文字便利貼專用的欄位
    SD_I_LSCALE, SD_I_LROT, SD_I_LGIF, SD_I_LNOTE, SD_I_LPATH, SD_I_LHASH,   // 需要依來源隱藏 / 改字的靜態文字
    SD_I_NL1, SD_I_NL2, SD_I_NL3, SD_I_NL4, SD_I_NL5, SD_I_NL6, SD_I_NL7, SD_I_NL8, SD_I_KEEPRATIO, SD_I_NRAND, SD_I_LZ, SD_I_LZH, SD_I_NLAST
};
enum TmrDlgIds {
    SD_T_MASTER = 6200, SD_T_SEL, SD_T_ADD, SD_T_DEL, SD_T_TAB,
    SD_T_ENABLE, SD_T_LOCK, SD_T_NAME, SD_T_MODE, SD_T_H, SD_T_M, SD_T_S,
    SD_T_PRE0, SD_T_PRE1, SD_T_PRE2, SD_T_PRE3, SD_T_PRE4,
    SD_T_RUNMODE, SD_T_REPEAT, SD_T_NOTIFYEACH, SD_T_FONT, SD_T_BGOP, SD_T_MINI,
    SD_T_PRESEC, SD_T_PRELBL, SD_T_PREFLASH, SD_T_PMSG, SD_T_PMTEST,
    SD_T_AH, SD_T_AM, SD_T_AS, SD_T_AREP, SD_T_AD0, SD_T_AD1, SD_T_AD2, SD_T_AD3, SD_T_AD4, SD_T_AD5, SD_T_AD6,
    SD_T_MSG, SD_T_MPOS, SD_T_MRESET, SD_T_MFACE, SD_T_MSIZE,
    SD_T_MTEXT, SD_T_MTEXTSW, SD_T_MOL, SD_T_MOLC, SD_T_MOLSW, SD_T_MBG, SD_T_MBGSW,
    SD_T_MOPA, SD_T_MDUR, SD_T_MTEST,
    SD_T_SND0 = 6260,   // 音效控制項：每一組 16 個編號，結束音效 6260 ~ 6270，預先提醒音效 6276 ~ 6286
    SD_T_LAST = 6291
};
#define TSND(set, idx) (SD_T_SND0 + (set) * 16 + (idx))   // 音效控制項：組別 (0 = 結束音效、1 = 預先提醒音效)、項目 (0 檔案、1 路徑、2 瀏覽、3 朗讀、4 朗讀內容、5 發音人、6 語速、7 音量、8 循環、9 測試、10 停止)

enum MagDlgIds {
    SD_M_MASTER = 6300, SD_M_RANGE, SD_M_ZOOM, SD_M_SIZE, SD_M_ALGO, SD_M_GAP, SD_M_FPS, SD_M_CROSS, SD_M_CROSSCOLOR, SD_M_CROSSSW, SD_M_CROSSW, SD_M_INFO, SD_M_AVOID, SD_M_PICK
};

enum MkDlgIds {
    SD_K_MASTER = 6400, SD_K_SET, SD_K_GAMEONLY, SD_K_HOLD, SD_K_START, SD_K_ACCEL, SD_K_MAX, SD_K_CURVE, SD_K_MODS, SD_K_SLOW, SD_K_FAST, SD_K_ADV
};


enum MirDlgIds {
    SD_R_MASTER = 7000, SD_R_SEL, SD_R_ADD, SD_R_DEL, SD_R_ENABLE, SD_R_NAME, SD_R_SX, SD_R_SY, SD_R_SW, SD_R_SH, SD_R_SCALEMODE, SD_R_EDIT,
    SD_R_DX, SD_R_DY, SD_R_ZOOM, SD_R_ALGO, SD_R_OPACITY, SD_R_TOPMOST, SD_R_THROUGH, SD_R_BORDER, SD_R_FPS, SD_R_ONLYCHG, SD_R_INFO
};

// 染色小幫手的按鍵 (開始 / 上一個 / 下一個 / 停止)
static int g_dyeKey[4] = { VK_HOME, VK_PRIOR, VK_NEXT, VK_END };
static bool g_dyeFromGear = false;   // 設定視窗是從小幫手的齒輪按鈕開啟的
static int g_dyeKeyBlock = 0;   // 1 = 攔截快捷鍵 (不傳給遊戲)
static bool g_dyeKeyEat[256];   // 攔截中的按鍵：放開時也要吃掉
static const int kDyeKeyDef[4] = { VK_HOME, VK_PRIOR, VK_NEXT, VK_END };
static const wchar_t* const kDyeKeyIni[4] = { L"DyeKeyStart", L"DyeKeyPrev", L"DyeKeyNext", L"DyeKeyStop" };

// 按鍵名稱 (下拉選單與狀態訊息共用)
static std::wstring DyeKeyName(int vk) {
    switch (vk) {
    case VK_HOME: return L"Home";
    case VK_END: return L"End";
    case VK_PRIOR: return L"PageUp";
    case VK_NEXT: return L"PageDown";
    case VK_INSERT: return L"Insert";
    case VK_DELETE: return L"Delete";
    case VK_PAUSE: return L"Pause";
    case VK_SCROLL: return L"ScrollLock";
    case VK_OEM_3: return L"` (~)";
    case VK_OEM_MINUS: return L"- (Minus)";
    case VK_OEM_PLUS: return L"= (Equals)";
    case VK_OEM_4: return L"[";
    case VK_OEM_6: return L"]";
    case VK_OEM_5: return L"\\";
    case VK_OEM_1: return L";";
    case VK_OEM_7: return L"'";
    case VK_OEM_COMMA: return L",";
    case VK_OEM_PERIOD: return L".";
    case VK_OEM_2: return L"/";
    case VK_UP: return L"Up";
    case VK_DOWN: return L"Down";
    case VK_LEFT: return L"Left";
    case VK_RIGHT: return L"Right";
    case VK_MULTIPLY: return L"Num *";
    case VK_ADD: return L"Num +";
    case VK_SUBTRACT: return L"Num -";
    case VK_DECIMAL: return L"Num .";
    case VK_DIVIDE: return L"Num /";
    }
    wchar_t b[24];
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { b[0] = (wchar_t)vk; b[1] = 0; }
    else if (vk >= VK_F1 && vk <= VK_F24) wsprintfW(b, L"F%d", vk - VK_F1 + 1);
    else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) wsprintfW(b, L"Num %d", vk - VK_NUMPAD0);
    else wsprintfW(b, L"VK 0x%02X", vk);
    return b;
}
// 座標 (部位 X0 / X1 / Y0 / DY、選擇顏色 X / Y) 的範圍與設定檔名稱
static const int kDyeGeoLo[6] = { -4000, -4000, -4000, 1, -4000, -4000 };
static const int kDyeGeoHi[6] = { 4000, 4000, 4000, 4000, 4000, 4000 };
static const int kDyeGeoDef[6] = { -95, -38, 140, 40, 126, 478 };   // 預設座標
static const wchar_t* const kDyeGeoIni[6] = { L"DyePartX0", L"DyePartX1", L"DyePartY0", L"DyePartDY", L"DyeSelX", L"DyeSelY" };
static void DyeGeoGet(int v[6]);
static bool DyeEditBegin(const int v[6]);   // 在畫面上編輯座標 (回傳 false = 無法進入)
static int g_dyeEdResult[6];                // 按「儲存座標」後的結果 (X0, X1, Y0, DY, SelX, SelY)
static int DyeMoveGet();
static void DyeMoveSet(int v);
static void DyeGeoSet(int i, int val);
static void DyeHiddenNoteRefresh();       // 設定頁開著時更新紅字提示
static const wchar_t* DyeHiddenNote();   // 設定頁最上面的紅字提示 (小幫手被暫時隱藏時)
static void DyeKeysChanged();      // 按鍵變更後更新小幫手的狀態文字
static void DyeHideForSettings();  // 設定視窗開啟期間隱藏小幫手
static void DyeShowAfterSettings();

// 非監控頁的設定值 (視窗上的內容 / 開啟或上次套用時的基準值)
struct SetVals {
    bool borderless, lock, hideTb, clip, clipBl, tip, cpuEnabled, eco;
    int lockStyle, margin, cpuPrio, gpuPrio, ioPrio, mode, ratio, dbl, lang;
    unsigned long long aff;
    int dyeKey[4];
    int dyeBlock, dyeMove, dyeGeo[6];
};

// 染色小幫手頁的控制項
enum { SD_D_KEY0 = 7600, SD_D_KEY1, SD_D_KEY2, SD_D_KEY3, SD_D_RESET, SD_D_BLOCK, SD_D_MOVE, SD_D_GEO0, SD_D_GEO1, SD_D_GEO2, SD_D_GEO3, SD_D_GEO4, SD_D_GEO5, SD_D_HIDENOTE, SD_D_GEORESET, SD_D_GEOEDIT };

struct SetCtx : MonDlgCtx {
    SetVals base;                 // 開啟 / 上次套用時的值：只有和它不同的項目才會被套用，不會蓋掉在視窗外 (選單、連點圖示) 做的變更
    OvSettings monBase;           // 監控頁：開啟 / 上次套用時的值
    int page;
    int imgSel;                   // 圖片置頂頁：目前選擇的組別 (0 ~ 9)
    int mirSel;                   // 畫面鏡像頁：目前選擇的組別 (0 ~ 9)
    HBRUSH imgSw;                 // 圖片置頂頁：自訂顏色的色塊預覽用的筆刷
    HBRUSH noteSw[3];             // 圖片置頂頁 (文字便利貼)：背景色 / 文字色 / 邊框顏色的色塊預覽用的筆刷
    HBRUSH magSw;                 // 放大鏡頁：十字準線顏色的色塊預覽用的筆刷
    int tmrSel, tmrTab;           // 倒數/計時器頁：目前選擇的計時器 (0 ~ 4) 與標籤頁 (0 = 基本，1 = 結束通知，2 = 音效)
    HBRUSH tmSw[3];               // 倒數/計時器頁：訊息的文字 / 外框 / 背景顏色的色塊預覽用的筆刷
    std::vector<std::pair<std::wstring, std::wstring> > voices;   // 系統上的 SAPI 語音 (代碼, 名稱)
    bool reopen;                  // 變更語言後重新建立視窗
    bool hasPos;                  // 重新建立時沿用原本的位置
    POINT pos;
    bool keep;                                   // 這次是重新建立視窗：保留各頁選擇的組別與暫存值
    std::vector<std::wstring> shown;             // 需按「套用」的控制項：載入 / 上次套用時顯示的內容
    std::vector<std::pair<int, std::wstring> > carry;   // 重新建立視窗時要帶過去的未套用內容 (索引, 內容)
    std::vector<std::pair<WORD, int> > pageOf;   // 控制項 -> 所屬頁面 (-1 = 每頁都顯示)
    HFONT font;                   // 診斷記錄用的等寬字型
    HFONT linkFont;               // 連結用的底線字型
    bool paused;
    std::wstring lastLog;
};

// CPU 親和性清單顯示的遮罩：設定檔尚未設定時，顯示遊戲目前的實際值 (遊戲沒有執行時顯示全部核心)
static unsigned long long DialogAffMask() {
    unsigned long long m = g_cfgAffMask;
    if (m == 0) {
        std::vector<DWORD> pids = GetClientPids();
        if (!pids.empty()) {
            HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[0]);
            if (h) {
                DWORD_PTR pm = 0, sm = 0;
                if (GetProcessAffinityMask(h, &pm, &sm)) m = (unsigned long long)pm;
                CloseHandle(h);
            }
        }
    }
    m &= (unsigned long long)g_maskAll;
    if (m == 0) m = (unsigned long long)g_maskAll;
    return m;
}

static SetVals CaptureSetVals() {
    SetVals v;
    v.borderless = g_borderless;
    v.lock = g_locked;
    v.hideTb = g_hideTaskbar;
    v.clip = g_mouseClip;
    v.clipBl = g_mouseClipBorderless;
    v.tip = g_showTip;
    v.cpuEnabled = g_cpuEnabled;
    v.eco = g_eco;
    v.lockStyle = g_lockStyle;
    v.margin = g_mouseClipMargin;
    v.cpuPrio = g_cfgCpuPrio;
    v.gpuPrio = g_cfgGpuPrio;
    v.ioPrio = g_cfgIoPrio;
    v.mode = g_mode;
    v.ratio = g_ratio;
    v.dbl = g_dblAction;
    v.lang = g_langSetting;
    v.aff = DialogAffMask();
    for (int i = 0; i < 4; ++i) v.dyeKey[i] = g_dyeKey[i];
    v.dyeBlock = g_dyeKeyBlock;
    v.dyeMove = DyeMoveGet();
    DyeGeoGet(v.dyeGeo);
    return v;
}

// 選取下拉選單中資料值為 value 的項目；沒有這個值時 (例如 ini 設成選單沒有的值) 多加一個項目保留原值
static void ComboSelectValue(HWND dlg, int id, int value, const std::wstring& labelIfMissing) {
    HWND cb = GetDlgItem(dlg, id);
    int n = (int)SendMessageW(cb, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < n; ++i) {
        if ((int)SendMessageW(cb, CB_GETITEMDATA, (WPARAM)i, 0) == value) {
            SendMessageW(cb, CB_SETCURSEL, (WPARAM)i, 0);
            return;
        }
    }
    ComboAdd(dlg, id, labelIfMissing.c_str(), value);
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)n, 0);
}

static void AffListSet(HWND lv, unsigned long long mask) {
    int n = (int)SendMessageW(lv, LVM_GETITEMCOUNT, 0, 0);
    for (int r = 0; r < n; ++r) {
        LVITEMW it;
        ZeroMemory(&it, sizeof(it));
        it.mask = LVIF_PARAM;
        it.iItem = r;
        if (!SendMessageW(lv, LVM_GETITEMW, 0, (LPARAM)&it)) continue;
        ListView_SetCheckState(lv, r, ((mask >> it.lParam) & 1) ? TRUE : FALSE);
    }
}

static unsigned long long AffListGet(HWND lv) {
    unsigned long long mask = 0;
    int n = (int)SendMessageW(lv, LVM_GETITEMCOUNT, 0, 0);
    for (int r = 0; r < n; ++r) {
        LVITEMW it;
        ZeroMemory(&it, sizeof(it));
        it.mask = LVIF_PARAM;
        it.iItem = r;
        if (!SendMessageW(lv, LVM_GETITEMW, 0, (LPARAM)&it)) continue;
        if (ListView_GetCheckState(lv, r)) mask |= (1ULL << it.lParam);
    }
    return mask;
}

// 把設定值顯示到視窗上
static void LoadSetVals(HWND dlg, const SetVals& v) {
    DlgSetChecked(dlg, SD_W_BORDERLESS, v.borderless);
    DlgSetChecked(dlg, SD_W_LOCK, v.lock);
    DlgSetChecked(dlg, SD_W_HIDETB, v.hideTb);
    DlgSetChecked(dlg, SD_W_CLIP, v.clip);
    DlgSetChecked(dlg, SD_W_CLIPBL, v.clipBl);
    ComboSelectValue(dlg, SD_W_LOCKSTYLE, v.lockStyle, L"?");
    SetDlgItemInt(dlg, SD_W_MARGIN, (UINT)v.margin, FALSE);
    ComboSelectValue(dlg, SD_P_CPU, v.cpuPrio, T(S_PRIO_UNSET));
    ComboSelectValue(dlg, SD_P_GPU, v.gpuPrio, T(S_PRIO_UNSET));
    ComboSelectValue(dlg, SD_P_IO, v.ioPrio, T(S_PRIO_UNSET));
    AffListSet(GetDlgItem(dlg, SD_P_AFF), v.aff);
    DlgSetChecked(dlg, SD_P_TIP, v.tip);
    DlgSetChecked(dlg, SD_C_ENABLE, v.cpuEnabled);
    DlgSetChecked(dlg, SD_C_ECO, v.eco);
    ComboSelectValue(dlg, SD_C_COND, v.mode, L"?");
    ComboSelectValue(dlg, SD_C_RATIO, v.ratio, ComboLabel(1, v.ratio));
    ComboSelectValue(dlg, SD_O_DBL, v.dbl, L"?");
    ComboSelectValue(dlg, SD_O_LANG, v.lang, L"?");
    for (int i = 0; i < 4; ++i) ComboSelectValue(dlg, SD_D_KEY0 + i, v.dyeKey[i], DyeKeyName(v.dyeKey[i]));
    DlgSetChecked(dlg, SD_D_BLOCK, v.dyeBlock != 0);
    ComboSelectValue(dlg, SD_D_MOVE, v.dyeMove, L"?");
    for (int i = 0; i < 6; ++i) SetDlgItemInt(dlg, SD_D_GEO0 + i, (UINT)v.dyeGeo[i], TRUE);
}

// 讀取視窗上的設定值 (讀不到的項目沿用基準值)
static void ReadSetVals(HWND dlg, const SetVals& base, SetVals& w) {
    w = base;
    w.borderless = DlgChecked(dlg, SD_W_BORDERLESS);
    w.lock = DlgChecked(dlg, SD_W_LOCK);
    w.hideTb = DlgChecked(dlg, SD_W_HIDETB);
    w.clip = DlgChecked(dlg, SD_W_CLIP);
    w.clipBl = DlgChecked(dlg, SD_W_CLIPBL);
    w.lockStyle = ComboValue(dlg, SD_W_LOCKSTYLE, base.lockStyle);
    BOOL ok = FALSE;
    UINT m = GetDlgItemInt(dlg, SD_W_MARGIN, &ok, FALSE);
    w.margin = ok ? (int)std::min<UINT>(m, 200) : base.margin;
    w.cpuPrio = ComboValue(dlg, SD_P_CPU, base.cpuPrio);
    w.gpuPrio = ComboValue(dlg, SD_P_GPU, base.gpuPrio);
    w.ioPrio = ComboValue(dlg, SD_P_IO, base.ioPrio);
    w.aff = AffListGet(GetDlgItem(dlg, SD_P_AFF));
    w.tip = DlgChecked(dlg, SD_P_TIP);
    w.cpuEnabled = DlgChecked(dlg, SD_C_ENABLE);
    w.eco = DlgChecked(dlg, SD_C_ECO);
    w.mode = ComboValue(dlg, SD_C_COND, base.mode);
    w.ratio = ComboValue(dlg, SD_C_RATIO, base.ratio);
    w.dbl = ComboValue(dlg, SD_O_DBL, base.dbl);
    w.lang = ComboValue(dlg, SD_O_LANG, base.lang);
    for (int i = 0; i < 4; ++i) w.dyeKey[i] = ComboValue(dlg, SD_D_KEY0 + i, base.dyeKey[i]);
    w.dyeBlock = DlgChecked(dlg, SD_D_BLOCK) ? 1 : 0;
    w.dyeMove = ComboValue(dlg, SD_D_MOVE, base.dyeMove);
    for (int i = 0; i < 6; ++i) {
        BOOL ok = FALSE;
        int g = (int)GetDlgItemInt(dlg, SD_D_GEO0 + i, &ok, TRUE);
        w.dyeGeo[i] = ok ? std::min(std::max(g, kDyeGeoLo[i]), kDyeGeoHi[i]) : base.dyeGeo[i];
    }
}

// 套用非監控頁的設定：只處理和基準值 (b) 不同、而且和目前實際狀態不同的項目，直接沿用選單的處理流程。
// 回傳是否變更了語言。
static bool CommitSetVals(const SetVals& w, const SetVals& b) {
    // --- 遊戲視窗 ---
    if (w.lockStyle != b.lockStyle && w.lockStyle != g_lockStyle) {
        bool redo = g_locked && !GetGameWindows().empty();
        if (redo) HandleCommand(ID_LOCK);   // 先用舊的方式解除鎖定
        g_lockStyle = w.lockStyle;
        SaveInt(L"LockStyle", g_lockStyle);
        if (redo && !g_locked) HandleCommand(ID_LOCK);   // 再用新的方式鎖定
    }
    bool lockChange = (w.lock != b.lock && w.lock != g_locked);
    if (lockChange && !w.lock) HandleCommand(ID_LOCK);
    if (w.borderless != b.borderless && w.borderless != g_borderless) HandleCommand(ID_TOGGLE);
    if (lockChange && w.lock) HandleCommand(ID_LOCK);
    if (w.hideTb != b.hideTb && w.hideTb != g_hideTaskbar) HandleCommand(ID_HIDE_TASKBAR);
    bool clipOpt = false;
    if (w.margin != b.margin && w.margin != g_mouseClipMargin) {
        g_mouseClipMargin = w.margin;
        SaveInt(L"MouseClipMargin", g_mouseClipMargin);
        clipOpt = true;
    }
    if (w.clipBl != b.clipBl && w.clipBl != g_mouseClipBorderless) {
        g_mouseClipBorderless = w.clipBl;
        SaveInt(L"MouseClipBorderless", g_mouseClipBorderless ? 1 : 0);
        clipOpt = true;
    }
    if (w.clip != b.clip && w.clip != g_mouseClip) HandleCommand(ID_MOUSE_CLIP);
    else if (clipOpt && g_mouseClip) UpdateMouseClip();
    // --- 優先權 / 親和性 ---
    if (w.cpuPrio != b.cpuPrio && w.cpuPrio >= 1 && w.cpuPrio <= 6) HandleCommand(ID_PRIO_CPU_BASE + w.cpuPrio);
    if (w.gpuPrio != b.gpuPrio && w.gpuPrio >= 1 && w.gpuPrio <= 6) HandleCommand(ID_GPU_BASE + w.gpuPrio);
    if (w.ioPrio != b.ioPrio && w.ioPrio >= 1 && w.ioPrio <= 4) HandleCommand(ID_IO_BASE + w.ioPrio);
    if (w.aff != b.aff) {
        if (w.aff == 0) Notify(T(S_NEED_ONE_CORE));
        else SetAffMask(w.aff & (unsigned long long)g_maskAll);
    }
    if (w.tip != b.tip && w.tip != g_showTip) HandleCommand(ID_SHOWTIP);
    // --- CPU 限制 ---
    if (w.cpuEnabled != b.cpuEnabled && w.cpuEnabled != g_cpuEnabled) HandleCommand(ID_CPU_ENABLE);
    if (w.eco != b.eco && w.eco != g_eco) HandleCommand(ID_ECO);
    if (w.mode != b.mode && w.mode >= 1 && w.mode <= 3 && w.mode != g_mode) SetMode(w.mode);
    if (w.ratio != b.ratio && w.ratio >= 1 && w.ratio <= 99 && w.ratio != g_ratio) {
        g_ratio = w.ratio;
        SaveInt(L"Ratio", w.ratio);
        WakeEngine();
    }
    // --- 染色小幫手 ---
    bool keyChanged = false;
    for (int i = 0; i < 4; ++i) {
        if (w.dyeKey[i] == b.dyeKey[i] || w.dyeKey[i] == g_dyeKey[i]) continue;
        g_dyeKey[i] = w.dyeKey[i];
        SaveInt(kDyeKeyIni[i], g_dyeKey[i]);
        keyChanged = true;
    }
    if (keyChanged) DyeKeysChanged();
    if (w.dyeBlock != b.dyeBlock && w.dyeBlock != g_dyeKeyBlock) {
        g_dyeKeyBlock = w.dyeBlock;
        SaveInt(L"DyeKeyBlock", g_dyeKeyBlock);
        ZeroMemory(g_dyeKeyEat, sizeof(g_dyeKeyEat));
    }
    if (w.dyeMove != b.dyeMove && w.dyeMove >= 0 && w.dyeMove <= 1 && w.dyeMove != DyeMoveGet()) {
        DyeMoveSet(w.dyeMove);
        SaveInt(L"DyeMoveMode", w.dyeMove);
    }
    for (int i = 0; i < 6; ++i) {
        int cur[6];
        DyeGeoGet(cur);
        if (w.dyeGeo[i] == b.dyeGeo[i] || w.dyeGeo[i] == cur[i]) continue;
        DyeGeoSet(i, w.dyeGeo[i]);
        SaveInt(kDyeGeoIni[i], w.dyeGeo[i]);
    }
    // --- 其他 ---
    if (w.dbl != b.dbl && w.dbl >= 0 && w.dbl <= 10 && w.dbl != g_dblAction) HandleCommand(ID_DBL_BASE + w.dbl);
    bool langChanged = false;
    if (w.lang != b.lang && w.lang >= UL_AUTO && w.lang <= UL_KO && w.lang != g_langSetting) {
        HandleCommand(ID_LANG_BASE + w.lang);
        langChanged = true;
    }
    return langChanged;
}

// 監控設定是否有變 (位置不算：位置由拖曳決定，不在視窗上編輯)
static bool OvEqual(const OvSettings& a, const OvSettings& b) {
    return a.cpu == b.cpu && a.cpuPct == b.cpuPct && a.cpuGhz == b.cpuGhz && a.ram == b.ram && a.ramPct == b.ramPct && a.ramMb == b.ramMb &&
           a.gpu == b.gpu && a.vram == b.vram && a.vramPct == b.vramPct && a.vramMb == b.vramMb && a.fps == b.fps && a.latency == b.latency &&
           a.enabled == b.enabled && a.fgOnly == b.fgOnly && a.locked == b.locked && a.lockNoBg == b.lockNoBg &&
           a.layout == b.layout && a.limitStyle == b.limitStyle && a.intervalMs == b.intervalMs && a.fontSize == b.fontSize && a.opacity == b.opacity &&
           a.cpuMethod == b.cpuMethod && a.latMethod == b.latMethod && a.textColor == b.textColor && a.outlineColor == b.outlineColor &&
           a.bgColor == b.bgColor && a.separator == b.separator && a.order == b.order;
}

// 套用期間暫時停用設定視窗：避免提示視窗 (例如「遊戲未啟動」) 開著時又按到「套用」
struct DlgDisable {
    HWND h;
    explicit DlgDisable(HWND d) : h(d) { EnableWindow(h, FALSE); }
    ~DlgDisable() { EnableWindow(h, TRUE); }
};

// 套用視窗上的所有設定。save = true (按「確定」) 時，監控設定也寫入 ini。
// 回傳 false = 內容有誤 (已提示)，視窗維持開啟。
// ---- 需按「套用」的控制項：比對 / 帶過未套用的內容 (語言除外，以選單選的為準) ----
enum { SK_CHECK, SK_COMBO, SK_TEXT, SK_AFF, SK_ORDER };
struct StagedCtl { int id, kind; };
static const StagedCtl kStaged[] = {
    { SD_W_BORDERLESS, SK_CHECK }, { SD_W_LOCK, SK_CHECK }, { SD_W_LOCKSTYLE, SK_COMBO }, { SD_W_HIDETB, SK_CHECK },
    { SD_W_CLIP, SK_CHECK }, { SD_W_MARGIN, SK_TEXT }, { SD_W_CLIPBL, SK_CHECK },
    { SD_P_CPU, SK_COMBO }, { SD_P_GPU, SK_COMBO }, { SD_P_IO, SK_COMBO }, { SD_P_AFF, SK_AFF }, { SD_P_TIP, SK_CHECK },
    { SD_C_ENABLE, SK_CHECK }, { SD_C_ECO, SK_CHECK }, { SD_C_COND, SK_COMBO }, { SD_C_RATIO, SK_COMBO },
    { SD_O_DBL, SK_COMBO },
    { SD_D_KEY0, SK_COMBO }, { SD_D_KEY1, SK_COMBO }, { SD_D_KEY2, SK_COMBO }, { SD_D_KEY3, SK_COMBO },
    { SD_D_BLOCK, SK_CHECK }, { SD_D_MOVE, SK_COMBO },
    { SD_D_GEO0, SK_TEXT }, { SD_D_GEO1, SK_TEXT }, { SD_D_GEO2, SK_TEXT }, { SD_D_GEO3, SK_TEXT }, { SD_D_GEO4, SK_TEXT }, { SD_D_GEO5, SK_TEXT },
    { MD_ENABLE, SK_CHECK }, { MD_CPU, SK_CHECK }, { MD_CPU_PCT, SK_CHECK }, { MD_CPU_ACT, SK_CHECK },
    { MD_RAM, SK_CHECK }, { MD_RAM_PCT, SK_CHECK }, { MD_RAM_ACT, SK_CHECK }, { MD_GPU, SK_CHECK },
    { MD_VRAM, SK_CHECK }, { MD_VRAM_PCT, SK_CHECK }, { MD_VRAM_ACT, SK_CHECK }, { MD_FPS, SK_CHECK }, { MD_LAT, SK_CHECK },
    { MD_ORDER, SK_ORDER }, { MD_LAYOUT, SK_COMBO }, { MD_SEP, SK_TEXT }, { MD_INTERVAL, SK_COMBO },
    { MD_LIMSTYLE, SK_COMBO }, { MD_METHOD, SK_COMBO }, { MD_LATMETHOD, SK_COMBO }, { MD_FONT, SK_COMBO },
    { MD_TEXTCOLOR, SK_TEXT }, { MD_OUTLINE, SK_TEXT }, { MD_OPACITY, SK_COMBO }, { MD_BGCOLOR, SK_TEXT },
    { MD_LOCKNOBG, SK_CHECK }, { MD_FGONLY, SK_CHECK }, { MD_LOCK, SK_CHECK },
};
static const int kStagedCount = (int)(sizeof(kStaged) / sizeof(kStaged[0]));

static std::wstring StagedGet(HWND dlg, const StagedCtl& s) {
    switch (s.kind) {
    case SK_CHECK: return DlgChecked(dlg, s.id) ? L"1" : L"0";
    case SK_COMBO: return std::to_wstring(ComboValue(dlg, s.id, -1));
    case SK_AFF: return std::to_wstring(AffListGet(GetDlgItem(dlg, s.id)));
    case SK_ORDER: {
        std::wstring r;
        int n = (int)SendDlgItemMessageW(dlg, s.id, LB_GETCOUNT, 0, 0);
        for (int i = 0; i < n; ++i) r += (wchar_t)(L'0' + (int)SendDlgItemMessageW(dlg, s.id, LB_GETITEMDATA, (WPARAM)i, 0));
        return r;
    }
    }
    wchar_t buf[64];
    buf[0] = 0;
    GetDlgItemTextW(dlg, s.id, buf, 64);
    return buf;
}

static void StagedPut(HWND dlg, const StagedCtl& s, const std::wstring& v) {
    switch (s.kind) {
    case SK_CHECK: DlgSetChecked(dlg, s.id, v == L"1"); break;
    case SK_COMBO: {
        int n = _wtoi(v.c_str());
        ComboSelectValue(dlg, s.id, n, s.id == SD_C_RATIO ? ComboLabel(1, n).c_str() : L"?");
        break;
    }
    case SK_AFF: AffListSet(GetDlgItem(dlg, s.id), wcstoull(v.c_str(), NULL, 10)); break;
    case SK_ORDER:
        SendDlgItemMessageW(dlg, s.id, LB_RESETCONTENT, 0, 0);
        for (size_t i = 0; i < v.size(); ++i) {
            int item = v[i] - L'0';
            LRESULT idx = SendDlgItemMessageW(dlg, s.id, LB_ADDSTRING, 0, (LPARAM)kOvItemNames[item]);
            SendDlgItemMessageW(dlg, s.id, LB_SETITEMDATA, (WPARAM)idx, (LPARAM)item);
        }
        break;
    default: SetDlgItemTextW(dlg, s.id, v.c_str()); break;
    }
}

static std::vector<std::wstring> StagedSnapshot(HWND dlg) {
    std::vector<std::wstring> v;
    for (int i = 0; i < kStagedCount; ++i) v.push_back(StagedGet(dlg, kStaged[i]));
    return v;
}

// 視窗載入完成後：記下顯示的內容，再放回重新建立前尚未套用的內容
static void StagedRestore(HWND dlg, SetCtx* c) {
    c->shown = StagedSnapshot(dlg);
    for (size_t i = 0; i < c->carry.size(); ++i) StagedPut(dlg, kStaged[c->carry[i].first], c->carry[i].second);
    c->carry.clear();
    EnableWindow(GetDlgItem(dlg, MD_SEP), ComboValue(dlg, MD_LAYOUT, 0) == 1);
}

static void SelectPage(HWND dlg, SetCtx* c, int page);

static bool CommitSettings(HWND dlg, SetCtx* c, bool* langChanged) {
    *langChanged = false;
    OvSettings ms;
    if (!ReadMonDlg(dlg, ms)) return false;
    SetVals want;
    ReadSetVals(dlg, c->base, want);
    for (int i = 0; i < 4; ++i) {
        for (int j = i + 1; j < 4; ++j) {
            if (want.dyeKey[i] != want.dyeKey[j]) continue;
            SelectPage(dlg, c, SP_DYE);
            MessageBoxW(dlg, T(S_DYE_KEYDUP), T(S_M_DYE), MB_OK | MB_ICONWARNING);
            return false;
        }
    }
    DlgDisable guard(dlg);
    if (!OvEqual(ms, c->monBase)) {
        ApplyOvSettings(ms);
        OverlayRefresh();   // 立即變更監控畫面，尚未寫入 ini
        c->monBase = ms;
    }
    SaveOverlaySettings();
    *langChanged = CommitSetVals(want, c->base);
    c->base = CaptureSetVals();
    LoadSetVals(dlg, c->base);
    c->shown = StagedSnapshot(dlg);
    c->before = CaptureOv();   // 已套用的內容：之後按「取消」回復到這裡
    MagSaveAll();
    MkSaveAll();
    g_magBack = g_mag;
    g_mkBack = g_mk;
    return true;
}

// ---------------------------------------------------------------------------
//  圖片置頂頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)；
//  圖片被拖曳 / 縮放 / 方向鍵微調後，ImgNotifyDlg 會通知這裡更新位置與大小欄位
// ---------------------------------------------------------------------------
// 層級的下拉選單：依目前的組數重建 (1 ~ 組數)
static void ImgPageFillZ(HWND dlg) {
    SendDlgItemMessageW(dlg, SD_I_Z, CB_RESETCONTENT, 0, 0);
    for (int k = 0; k < g_imgCount; ++k) {
        wchar_t b[16];
        wsprintfW(b, L"%d", k + 1);
        ComboAdd(dlg, SD_I_Z, b, k);
    }
}

static void ImgPageFillSel(HWND dlg, SetCtx* c) {
    if (c->imgSel >= g_imgCount) c->imgSel = g_imgCount - 1;
    HWND cb = GetDlgItem(dlg, SD_I_SEL);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    for (int k = 0; k < g_imgCount; ++k) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUPN), k + 1);
        std::wstring s = b;
        if (!g_img[k].name.empty()) {
            s += L" - ";
            s += g_img[k].name;
        }
        ComboAdd(dlg, SD_I_SEL, s.c_str(), k);
    }
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)c->imgSel, 0);
}

// 只在內容不同時才更新欄位，避免打斷使用者正在輸入的欄位
static void ImgSetEditInt(HWND dlg, int id, int v, bool isSigned) {
    BOOL ok = FALSE;
    int cur = (int)GetDlgItemInt(dlg, id, &ok, isSigned ? TRUE : FALSE);
    if (ok && cur == v) return;
    SetDlgItemInt(dlg, id, (UINT)v, isSigned ? TRUE : FALSE);
}

static void ImgSetEditText(HWND dlg, int id, const std::wstring& s) {
    wchar_t b[1100];
    b[0] = 0;
    GetDlgItemTextW(dlg, id, b, 1100);
    if (s == b) return;
    SetDlgItemTextW(dlg, id, s.c_str());
}

static void ImgPageLoadGeom(HWND dlg, SetCtx* c) {
    int i = c->imgSel;
    bool known = ImgProbe(i);   // 沒有載入時 (沒啟用 / 總開關關閉) 也探測圖片大小，縮放與寬 / 高欄位照樣可以設定
    const ImgGroup& g = g_img[i];
    int dw, dh;
    ImgDispSize(i, &dw, &dh);
    ImgSetEditInt(dlg, SD_I_OPACITY, g.opacity, false);
    ImgSetEditInt(dlg, SD_I_SCALE, g.scale, false);
    ImgSetEditInt(dlg, SD_I_X, g.x, true);
    ImgSetEditInt(dlg, SD_I_Y, g.y, true);
    ImgSetEditInt(dlg, SD_I_W, dw, false);
    ImgSetEditInt(dlg, SD_I_H, dh, false);
    EnableWindow(GetDlgItem(dlg, SD_I_SCALE), known && g.keepRatio);   // 不等比例時，改用寬 / 高欄位
    DlgSetChecked(dlg, SD_I_KEEPRATIO, g.keepRatio);
    EnableWindow(GetDlgItem(dlg, SD_I_KEEPRATIO), known);
    EnableWindow(GetDlgItem(dlg, SD_I_W), known);
    EnableWindow(GetDlgItem(dlg, SD_I_H), known);
}

// 自訂顏色的色塊預覽：隨輸入即時更新，格式不對時顯示灰色
static void ImgUpdateSwatch(HWND dlg, SetCtx* c) {
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, SD_I_COLOR, b, 32);
    bool ok = false;
    unsigned int v = ParseHexColor(b, 0, &ok);
    COLORREF col = ok ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (c->imgSw) DeleteObject(c->imgSw);
    c->imgSw = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, SD_I_COLORSW), NULL, TRUE);
}

// 隨機的淡色系顏色 (色相隨機、低飽和、高亮度)，回傳 0xRRGGBB
static unsigned int NoteRandomPastel() {
    static bool seeded = false;
    if (!seeded) {
        srand((unsigned int)GetTickCount() ^ (unsigned int)(UINT_PTR)&seeded);
        seeded = true;
    }
    double h = (double)(rand() % 360), sat = 0.40 + (rand() % 21) / 100.0, lum = 0.82 + (rand() % 9) / 100.0;
    double c = (1.0 - std::fabs(2.0 * lum - 1.0)) * sat;
    double hp = h / 60.0;
    double x = c * (1.0 - std::fabs(std::fmod(hp, 2.0) - 1.0));
    double r1 = 0, g1 = 0, b1 = 0;
    if (hp < 1) { r1 = c; g1 = x; }
    else if (hp < 2) { r1 = x; g1 = c; }
    else if (hp < 3) { g1 = c; b1 = x; }
    else if (hp < 4) { g1 = x; b1 = c; }
    else if (hp < 5) { r1 = x; b1 = c; }
    else { r1 = c; b1 = x; }
    double m = lum - c / 2.0;
    unsigned int r = (unsigned int)std::floor((r1 + m) * 255.0 + 0.5), g = (unsigned int)std::floor((g1 + m) * 255.0 + 0.5), b = (unsigned int)std::floor((b1 + m) * 255.0 + 0.5);
    return (r << 16) | (g << 8) | b;
}

// 文字便利貼的色塊預覽 (背景色 / 文字色 / 邊框顏色)：隨輸入即時更新，格式不對時顯示灰色；邊框顏色空白 = 自動，顯示實際使用的顏色
static void ImgUpdateNoteSwatches(HWND dlg, SetCtx* c) {
    static const int edits[3] = { SD_I_NBG, SD_I_NFG, SD_I_NBCOLOR };
    static const int sws[3] = { SD_I_NBGSW, SD_I_NFGSW, SD_I_NBCSW };
    for (int k = 0; k < 3; ++k) {
        wchar_t b[32];
        b[0] = 0;
        GetDlgItemTextW(dlg, edits[k], b, 32);
        bool ok = false;
        unsigned int v = ParseHexColor(b, 0, &ok);
        COLORREF col = RGB(200, 200, 200);
        if (ok) col = RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
        else if (k == 2 && b[0] == 0) {
            unsigned int a = NoteBorderRgb(g_img[c->imgSel]);
            col = RGB((a >> 16) & 0xFF, (a >> 8) & 0xFF, a & 0xFF);
        }
        if (c->noteSw[k]) DeleteObject(c->noteSw[k]);
        c->noteSw[k] = CreateSolidBrush(col);
        InvalidateRect(GetDlgItem(dlg, sws[k]), NULL, TRUE);
    }
}

// 依目前組別的來源，顯示圖片專用或文字便利貼專用的欄位 (只在圖片置頂頁顯示時處理)
enum { SD_RES_MAG = 7950, SD_RES_MIR = 7951, SD_IMG_GROUP = 7952 };   // 排版時需要找到的群組框
static void NoteFitLayout(HWND dlg);

static void ImgPageApplySource(HWND dlg, SetCtx* c) {
    if (c->page != SP_IMG) return;
    int src = g_img[c->imgSel].source;
    bool note = (src == 4);
    static const int imgOnly[] = { SD_I_SCALE, SD_I_LSCALE, SD_I_KEEPRATIO, SD_I_FLIP, SD_I_ROT, SD_I_LROT, SD_I_GIFPAUSE, SD_I_GIFSPEED, SD_I_LGIF };
    static const int rulerOnly[] = { SD_I_COLOR, SD_I_COLORSW, SD_I_LHASH };   // 顏色只有內建料理尺 (來源 0 ~ 2) 才顯示
    static const int noteOnly[] = { SD_I_NBG, SD_I_NBGSW, SD_I_NFG, SD_I_NFGSW, SD_I_NFONT, SD_I_NSIZE, SD_I_NWRAP, SD_I_NBORDER,
                                    SD_I_NBWIDTH, SD_I_NBCOLOR, SD_I_NBCSW, SD_I_NL1, SD_I_NL2, SD_I_NL3, SD_I_NL4, SD_I_NL5,
                                    SD_I_NL6, SD_I_NL7, SD_I_NL8, SD_I_NRAND };
    for (size_t k = 0; k < sizeof(imgOnly) / sizeof(imgOnly[0]); ++k) {
        HWND h = GetDlgItem(dlg, imgOnly[k]);
        if (h) ShowWindow(h, note ? SW_HIDE : SW_SHOWNA);
    }
    for (size_t k = 0; k < sizeof(rulerOnly) / sizeof(rulerOnly[0]); ++k) {
        HWND h = GetDlgItem(dlg, rulerOnly[k]);
        if (h) ShowWindow(h, (src <= 2) ? SW_SHOWNA : SW_HIDE);
    }
    for (size_t k = 0; k < sizeof(noteOnly) / sizeof(noteOnly[0]); ++k) {
        HWND h = GetDlgItem(dlg, noteOnly[k]);
        if (h) ShowWindow(h, note ? SW_SHOWNA : SW_HIDE);
    }
    SetDlgItemTextW(dlg, SD_I_LPATH, note ? T(S_NOTE_PATH) : T(S_IMG_PATH));
    SetDlgItemTextW(dlg, SD_I_RESETSIZE, note ? T(S_NOTE_RESETSIZE) : T(S_IMG_RESETSIZE));
    // 圖片與便利貼共用的控制項，位置不同 (便利貼多了文字 / 背景 / 邊框，層級與重設往下排)；單位是對話框單位，列的間距 18。
    // x 要加上頁面內容的位移 86 (見建立控制項處的 OX)
    struct Mv { int id, x, w, h, yImg, yNote; };
    static const Mv mv[] = {
        { SD_I_LZ, 16, 52, 12, 34 + 18 * 9, 34 + 18 * 12 },
        { SD_I_Z, 80, 64, 120, 34 + 18 * 9, 34 + 18 * 12 },
        { SD_I_LZH, 150, 160, 12, 34 + 18 * 9, 34 + 18 * 12 },
        { SD_I_FGONLY, 16, 296, 12, 34 + 18 * 10, 34 + 18 * 13 },
        { SD_I_RESETSIZE, 16, 130, 14, 34 + 18 * 11 - 1, 34 + 18 * 14 - 1 },
    };
    bool moved = false;
    for (size_t k = 0; k < sizeof(mv) / sizeof(mv[0]); ++k) {
        HWND h = GetDlgItem(dlg, mv[k].id);
        if (!h) continue;
        int y = (note ? mv[k].yNote : mv[k].yImg) * 94 / 100;   // 與建立控制項時相同的縱向壓縮
        RECT want;
        want.left = mv[k].x + 86;
        want.top = y;
        want.right = want.left + mv[k].w;
        want.bottom = y + mv[k].h;
        MapDialogRect(dlg, &want);
        RECT cur;
        GetWindowRect(h, &cur);
        MapWindowPoints(NULL, dlg, (POINT*)&cur, 2);
        if (cur.left == want.left && cur.top == want.top) continue;
        SetWindowPos(h, NULL, want.left, want.top, want.right - want.left, want.bottom - want.top, SWP_NOZORDER | SWP_NOACTIVATE);
        moved = true;
    }
    // 群組框高度：剛好包住最下面的重設按鈕 (便利貼的欄位較多，框較高)
    HWND grp = GetDlgItem(dlg, SD_IMG_GROUP);
    if (grp) {
        RECT want = { 0, 20 * 94 / 100, 0, (note ? 310 : 255) * 94 / 100 };
        MapDialogRect(dlg, &want);
        RECT cur;
        GetWindowRect(grp, &cur);
        if (cur.bottom - cur.top != want.bottom - want.top) {
            SetWindowPos(grp, NULL, 0, 0, cur.right - cur.left, want.bottom - want.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            moved = true;
        }
    }
    if (moved) RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    NoteFitLayout(dlg);
}

static void ImgPageLoad(HWND dlg, SetCtx* c) {
    EnableWindow(GetDlgItem(dlg, SD_I_ADD), g_imgCount < kImgGroups);   // 新增 / 刪除：有上限、至少保留 1 組
    EnableWindow(GetDlgItem(dlg, SD_I_DEL), g_imgCount > 1);
    int i = c->imgSel;
    const ImgGroup& g = g_img[i];
    DlgSetChecked(dlg, SD_I_MASTER, g_imgMaster);
    ImgPageFillSel(dlg, c);
    DlgSetChecked(dlg, SD_I_ENABLE, g.enabled);
    DlgSetChecked(dlg, SD_I_LOCK, g.locked);
    ImgSetEditText(dlg, SD_I_NAME, g.name);
    ComboSelectValue(dlg, SD_I_SRC, g.source, L"?");
    ImgSetEditText(dlg, SD_I_PATH, g.source == 4 ? g.notePath : g.path);
    DlgSetChecked(dlg, SD_I_NWRAP, g.noteWrap);
    ImgSetEditText(dlg, SD_I_NBG, HexColorText(g.noteBg));
    ImgSetEditText(dlg, SD_I_NFG, HexColorText(g.noteFg));
    ImgSetEditText(dlg, SD_I_NBCOLOR, g.noteBorderAuto ? std::wstring() : HexColorText(g.noteBorderC));
    {
        HWND cb = GetDlgItem(dlg, SD_I_NFONT);
        int idx = (int)SendMessageW(cb, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)g.noteFont.c_str());
        if (idx < 0) idx = (int)SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)g.noteFont.c_str());
        SendMessageW(cb, CB_SETCURSEL, (WPARAM)idx, 0);
    }
    ComboSelectValue(dlg, SD_I_NSIZE, g.noteFontPt, ComboLabel(0, g.noteFontPt));
    ComboSelectValue(dlg, SD_I_NBORDER, g.noteBorder, L"?");
    ComboSelectValue(dlg, SD_I_NBWIDTH, g.noteBorderW, L"?");
    ImgUpdateNoteSwatches(dlg, c);
    DlgSetChecked(dlg, SD_I_FLIP, g.flipH);
    ComboSelectValue(dlg, SD_I_ROT, g.rot, L"?");
    ComboSelectValue(dlg, SD_I_Z, g.z, L"?");
    DlgSetChecked(dlg, SD_I_FGONLY, g.fgOnly);
    DlgSetChecked(dlg, SD_I_GIFPAUSE, g.gifPaused);
    ComboSelectValue(dlg, SD_I_GIFSPEED, g.gifSpeed, ComboLabel(1, g.gifSpeed));
    ImgPageLoadGeom(dlg, c);
    // 白色 / 黑色時顯示實際使用的顏色 (只是顯示，不會寫入 RulerColor)；選回自訂顏色時恢復成使用者設定的值
    ImgSetEditText(dlg, SD_I_COLOR, HexColorText(g.source == 0 ? 0xFFFFFFu : (g.source == 1 ? 0x000000u : g.rulerColor)));
    ImgUpdateSwatch(dlg, c);
    EnableWindow(GetDlgItem(dlg, SD_I_COLOR), g.source == 2);
    bool file = (g.source == 3 || g.source == 4);
    EnableWindow(GetDlgItem(dlg, SD_I_PATH), file);
    EnableWindow(GetDlgItem(dlg, SD_I_BROWSE), file);
    bool anim = (g.frames > 1) || (ImgProbe(c->imgSel) && g.source == 3 && g.probeFrames > 1 && ImgIsPlaceholder(g));   // GIF 設定只有動態圖片才能使用 (沒載入時用探測到的影格數)
    EnableWindow(GetDlgItem(dlg, SD_I_GIFPAUSE), anim);
    EnableWindow(GetDlgItem(dlg, SD_I_GIFSPEED), anim);
    ImgPageApplySource(dlg, c);
}

// 把輸入欄位的內容 (名稱 / 路徑 / 不透明度 / 縮放 / 位置 / 大小) 套用到目前選擇的組別；只處理和目前不同的欄位
static void ImgPageApplyEdits(HWND dlg, SetCtx* c) {
    int i = c->imgSel;
    ImgGroup& g = g_img[i];
    bool changed = false, nameChanged = false, pathChanged = false;
    wchar_t buf[1100];
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_I_NAME, buf, 41);
    if (g.name != buf) {
        g.name = buf;
        nameChanged = changed = true;
    }
    if (g.source == 3 || g.source == 4) {
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_PATH, buf, 1000);
        std::wstring p = buf;
        if (p.size() >= 2 && p.front() == L'"' && p.back() == L'"') p = p.substr(1, p.size() - 2);   // 貼上「複製為路徑」時會帶引號
        std::wstring& dst = (g.source == 4) ? g.notePath : g.path;
        if (p != dst) {
            static bool s_asking = false;   // 跳出詢問視窗時焦點會移動，避免重複觸發
            int sc = 100;
            bool apply = true;
            if (g.source == 3 && !p.empty() && !s_asking) {
                s_asking = true;
                apply = ImgConfirmLarge(dlg, i, p, &sc);
                s_asking = false;
            }
            if (!apply) {
                ImgSetEditText(dlg, SD_I_PATH, dst);   // 取消：還原成原本的路徑
            } else {
                dst = p;
                if (g.source == 3) {   // 換了一張圖片：不要沿用上一張的縮放比例
                    g.scale = sc;
                    g.scaleH = sc;
                }
                pathChanged = changed = true;
            }
        }
    }
    if (g.source == 4) {   // 文字便利貼：背景色 / 文字色 / 邊框顏色 (格式不對時還原；邊框顏色空白 = 自動)
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_NBG, buf, 16);
        bool cok = false;
        unsigned int cv = ParseHexColor(buf, g.noteBg, &cok);
        if (!cok) ImgSetEditText(dlg, SD_I_NBG, HexColorText(g.noteBg));
        else if (cv != g.noteBg) {
            g.noteBg = cv;
            changed = true;
        }
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_NFG, buf, 16);
        cok = false;
        cv = ParseHexColor(buf, g.noteFg, &cok);
        if (!cok) ImgSetEditText(dlg, SD_I_NFG, HexColorText(g.noteFg));
        else if (cv != g.noteFg) {
            g.noteFg = cv;
            changed = true;
        }
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_NBCOLOR, buf, 16);
        if (buf[0] == 0) {
            if (!g.noteBorderAuto) {
                g.noteBorderAuto = true;
                changed = true;
            }
        } else {
            cok = false;
            cv = ParseHexColor(buf, g.noteBorderC, &cok);
            if (!cok) {
                ImgSetEditText(dlg, SD_I_NBCOLOR, g.noteBorderAuto ? std::wstring() : HexColorText(g.noteBorderC));
            } else if (g.noteBorderAuto || cv != g.noteBorderC) {
                g.noteBorderAuto = false;
                g.noteBorderC = cv;
                changed = true;
            }
        }
    }
    if (g.source == 2) {   // 自訂顏色：RRGGBB，格式不對時還原成目前的顏色
        buf[0] = 0;
        GetDlgItemTextW(dlg, SD_I_COLOR, buf, 16);
        bool cok = false;
        unsigned int cv = ParseHexColor(buf, g.rulerColor, &cok);
        if (!cok) {
            ImgSetEditText(dlg, SD_I_COLOR, HexColorText(g.rulerColor));
        } else if (cv != g.rulerColor) {
            g.rulerColor = cv;
            changed = true;
        }
    }
    BOOL ok = FALSE;
    UINT ov = GetDlgItemInt(dlg, SD_I_OPACITY, &ok, FALSE);
    if (ok) {
        int o = (int)std::max<UINT>(5, std::min<UINT>(100, ov));
        if (o != g.opacity) {
            g.opacity = o;
            changed = true;
        }
    }
    if (g.source == 4) {   // 文字便利貼：寬 / 高各自獨立 (文字大小不變)
        UINT w = GetDlgItemInt(dlg, SD_I_W, &ok, FALSE);
        if (ok && (int)w != g.noteW) {
            g.noteW = (int)std::min<UINT>(w, 20000);
            changed = true;
        }
        UINT h = GetDlgItemInt(dlg, SD_I_H, &ok, FALSE);
        if (ok && (int)h != g.noteH) {
            g.noteH = (int)std::min<UINT>(h, 20000);
            changed = true;
        }
    } else if (ImgProbe(i)) {
        int dw, dh, bw, bh;
        ImgDispSize(i, &dw, &dh);
        ImgBaseSize(i, &bw, &bh);
        UINT sc = GetDlgItemInt(dlg, SD_I_SCALE, &ok, FALSE);
        if (g.keepRatio && ok && (int)sc != g.scale) {
            g.scale = (int)std::min<UINT>(sc, 100000);
            changed = true;
        } else {
            UINT w = GetDlgItemInt(dlg, SD_I_W, &ok, FALSE);
            if (ok && (int)w != dw) {
                g.scale = (int)std::min<double>(100000.0, (double)w * 100.0 / bw + 0.5);   // 等比例時寬 / 高會維持圖片的長寬比；否則只改寬
                changed = true;
            } else {
                UINT h = GetDlgItemInt(dlg, SD_I_H, &ok, FALSE);
                if (ok && (int)h != dh) {
                    int hs = (int)std::min<double>(100000.0, (double)h * 100.0 / bh + 0.5);
                    if (g.keepRatio) g.scale = hs;
                    else g.scaleH = hs;   // 長寬不等比例：只改高
                    changed = true;
                }
            }
        }
    }
    int xv = (int)GetDlgItemInt(dlg, SD_I_X, &ok, TRUE);
    if (ok && xv != g.x) {
        g.x = xv;
        changed = true;
    }
    int yv = (int)GetDlgItemInt(dlg, SD_I_Y, &ok, TRUE);
    if (ok && yv != g.y) {
        g.y = yv;
        changed = true;
    }
    if (!changed) return;
    ImgSaveAll(i);
    ImgSync(i, pathChanged);
    if (nameChanged) ImgPageFillSel(dlg, c);
    ImgPageLoad(dlg, c);   // 顯示修正後 (例如超出螢幕範圍) 的實際數值
}

// 處理圖片置頂頁的控制項；回傳 true = 已處理
static bool ImgPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_I_MASTER || id > SD_I_NLAST) return false;
    int i = c->imgSel;
    ImgGroup& g = g_img[i];
    if (id == SD_I_COLOR && code == EN_CHANGE) {
        ImgUpdateSwatch(dlg, c);
        return true;
    }
    if ((id == SD_I_NBG || id == SD_I_NFG || id == SD_I_NBCOLOR) && code == EN_CHANGE) {
        ImgUpdateNoteSwatches(dlg, c);
        return true;
    }
    if (id == SD_I_COLORSW || id == SD_I_NBGSW || id == SD_I_NFGSW || id == SD_I_NBCSW) return true;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_I_MASTER:
        if (click) {
            g_imgMaster = DlgChecked(dlg, id);
            SaveInt(L"ImageMaster", g_imgMaster ? 1 : 0);
            ImgSyncAll();
        }
        break;
    case SD_I_ADD:
        if (click) {
            ImgPageApplyEdits(dlg, c);
            int n = ImgAddGroup();
            if (n >= 0) {
                c->imgSel = n;
                ImgPageFillSel(dlg, c);
                ImgPageFillZ(dlg);
                ImgPageLoad(dlg, c);
            }
        }
        break;
    case SD_I_DEL:
        if (click) {
            wchar_t lb[64];
            wsprintfW(lb, T(S_IMG_GROUPN), i + 1);
            std::wstring label = lb;
            if (!g.name.empty()) label += L" - " + g.name;
            wchar_t mb[512];
            wsprintfW(mb, T(S_GRP_DEL_CONFIRM), label.c_str());
            if (MessageBoxW(dlg, mb, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                ImgDeleteGroup(i);
                c->imgSel = std::min(i, g_imgCount - 1);
                ImgPageFillSel(dlg, c);
                ImgPageFillZ(dlg);
                ImgPageLoad(dlg, c);
            }
        }
        break;
    case SD_I_SEL:
        if (sel) {
            int ns = ComboValue(dlg, id, c->imgSel);   // 先讀取新選的組別 (套用輸入時會重新載入此頁，下拉選單會被重設回舊的選擇)
            ImgPageApplyEdits(dlg, c);   // 再套用上一組還沒套用的輸入
            c->imgSel = std::max(0, std::min(g_imgCount - 1, ns));
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_ENABLE:
        if (click) {
            g.enabled = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, true);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_LOCK:
        if (click) {
            g.locked = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_SRC:
        if (sel) {
            int oldSrc = g.source;
            g.source = ComboValue(dlg, id, g.source);
            if (g.source == 3 && oldSrc != 3) {   // 換成自選圖片：不要沿用內建料理尺等來源的縮放比例；圖片太大時先詢問
                int sc = 100;
                if (!ImgConfirmLarge(dlg, i, g.path, &sc)) {
                    g.source = oldSrc;
                    ImgPageLoad(dlg, c);
                    break;
                }
                g.scale = sc;
                g.scaleH = sc;
            }
            ImgSaveAll(i);
            ImgSync(i, true);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_BROWSE:
        if (click && g.source == 4) {
            std::wstring p = g.notePath;
            if (NoteBrowse(dlg, p)) {
                g.notePath = p;
                ImgSaveAll(i);
                ImgSync(i, true);
                ImgPageLoad(dlg, c);
            }
        } else if (click) {
            std::wstring p = g.path;
            if (ImgBrowse(dlg, p)) {
                int sc = 100;
                bool apply = true;
                if (p != g.path || g.source != 3) {   // 換了一張圖片：不要沿用上一張的縮放比例；太大時先詢問
                    apply = ImgConfirmLarge(dlg, i, p, &sc);
                    if (apply) {
                        g.scale = sc;
                        g.scaleH = sc;
                    }
                }
                if (apply) {
                    g.path = p;
                    g.source = 3;
                    ImgSaveAll(i);
                    ImgSync(i, true);
                    ImgPageLoad(dlg, c);
                }
            }
        }
        break;
    case SD_I_FLIP:
        if (click) {
            g.flipH = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_ROT:
        if (sel) {
            g.rot = ComboValue(dlg, id, g.rot);
            ImgSync(i, false);   // 旋轉 90 / 270 度時寬高互換，位置也會跟著修正
            ImgSaveAll(i);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    case SD_I_Z:
        if (sel) ImgSetZ(i, ComboValue(dlg, id, g.z));
        break;
    case SD_I_FGONLY:
        if (click) {
            g.fgOnly = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_GIFPAUSE:
        if (click) {
            g.gifPaused = DlgChecked(dlg, id);
            ImgSaveAll(i);
            ImgSchedule(i);
        }
        break;
    case SD_I_GIFSPEED:
        if (sel) {
            g.gifSpeed = ComboValue(dlg, id, g.gifSpeed);
            ImgSaveAll(i);
            ImgSchedule(i);
        }
        break;
    case SD_I_KEEPRATIO:
        if (click) {
            g.keepRatio = DlgChecked(dlg, id);
            g.scaleH = g.scale;   // 取消時維持目前的大小；勾選時寬 / 高都以寬為準
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_NRAND:
        if (click) {
            g.noteBg = NoteRandomPastel();
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoad(dlg, c);
        }
        break;
    case SD_I_NWRAP:
        if (click) {
            g.noteWrap = DlgChecked(dlg, id);
            g.scrollX = 0;
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    case SD_I_NFONT:
        if (sel) {
            wchar_t b[128];
            b[0] = 0;
            LRESULT cs = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
            if (cs >= 0) SendDlgItemMessageW(dlg, id, CB_GETLBTEXT, (WPARAM)cs, (LPARAM)b);
            if (b[0]) {
                g.noteFont = b;
                ImgSaveAll(i);
                ImgSync(i, false);
            }
        }
        break;
    case SD_I_NSIZE:
        if (sel) {
            g.noteFontPt = ComboValue(dlg, id, g.noteFontPt);
            ImgSaveAll(i);
            ImgSync(i, false);
        }
        break;
    case SD_I_NBORDER:
    case SD_I_NBWIDTH:
        if (sel) {
            if (id == SD_I_NBORDER) g.noteBorder = ComboValue(dlg, id, g.noteBorder);
            else g.noteBorderW = ComboValue(dlg, id, g.noteBorderW);
            ImgSync(i, false);   // 邊框樣式不同，文字區的內縮與最小大小也不同
            ImgSaveAll(i);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    case SD_I_RESETSIZE:
        if (click && g.source == 4) {
            NoteResetStyle(g);   // 大小與背景色 / 文字色 / 字型 / 邊框等樣式都回到預設
            ImgSaveAll(i);
            ImgSync(i, false);
            ImgPageLoad(dlg, c);
        } else if (click) {
            g.scale = 100;
            g.scaleH = 100;
            ImgSync(i, false);
            ImgSaveAll(i);
            ImgPageLoadGeom(dlg, c);
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) ImgPageApplyEdits(dlg, c);
        break;
    }
    return true;
}

static int CALLBACK NoteFontEnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lp) {
    std::set<std::wstring>* s = (std::set<std::wstring>*)lp;
    if (lf->lfFaceName[0] && lf->lfFaceName[0] != L'@') s->insert(lf->lfFaceName);   // @ 開頭是直排字型
    return 1;
}

static void ImgPageInit(HWND dlg, SetCtx* c) {
    if (!c->keep || c->imgSel >= g_imgCount) c->imgSel = 0;
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_W), 0);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_B), 1);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_C), 2);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_F), 3);
    ComboAdd(dlg, SD_I_SRC, T(S_IMG_SRC_N), 4);
    {   // 文字便利貼：字型 (列出系統上所有的字型，不重複、排序)、字體大小、邊框樣式、邊框粗細
        std::set<std::wstring> faces;
        LOGFONTW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.lfCharSet = DEFAULT_CHARSET;
        HDC fdc = GetDC(NULL);
        EnumFontFamiliesExW(fdc, &lf, NoteFontEnumProc, (LPARAM)&faces, 0);
        ReleaseDC(NULL, fdc);
        for (std::set<std::wstring>::const_iterator it = faces.begin(); it != faces.end(); ++it)
            SendDlgItemMessageW(dlg, SD_I_NFONT, CB_ADDSTRING, 0, (LPARAM)it->c_str());
        static const int sizes[] = { 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 32, 36, 48, 72 };
        for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); ++k) ComboAdd(dlg, SD_I_NSIZE, ComboLabel(0, sizes[k]).c_str(), sizes[k]);
        const StrId bs[8] = { S_NOTE_BS0, S_NOTE_BS1, S_NOTE_BS2, S_NOTE_BS3, S_NOTE_BS4, S_NOTE_BS5, S_NOTE_BS6, S_NOTE_BS7 };
        for (int k = 0; k < 8; ++k) ComboAdd(dlg, SD_I_NBORDER, T(bs[k]), k);
        ComboAdd(dlg, SD_I_NBWIDTH, T(S_NOTE_BS0), 0);   // 0 = 無
        for (int k = 1; k <= 6; ++k) {
            wchar_t b[8];
            wsprintfW(b, L"%d px", k);
            ComboAdd(dlg, SD_I_NBWIDTH, b, k);
        }
    }
    static const int rots[4] = { 0, 90, 180, 270 };
    for (int k = 0; k < 4; ++k) {
        wchar_t b[16];
        wsprintfW(b, L"%d\u00B0", rots[k]);
        ComboAdd(dlg, SD_I_ROT, b, rots[k]);
    }
    ImgPageFillZ(dlg);
    static const int speeds[] = { 25, 50, 75, 100, 150, 200, 300 };
    for (int k = 0; k < (int)(sizeof(speeds) / sizeof(speeds[0])); ++k) ComboAdd(dlg, SD_I_GIFSPEED, ComboLabel(1, speeds[k]).c_str(), speeds[k]);
    SendDlgItemMessageW(dlg, SD_I_COLOR, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NBG, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NFG, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NBCOLOR, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_NAME, EM_LIMITTEXT, 40, 0);
    SendDlgItemMessageW(dlg, SD_I_PATH, EM_LIMITTEXT, 1000, 0);
    SendDlgItemMessageW(dlg, SD_I_OPACITY, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_I_SCALE, EM_LIMITTEXT, 5, 0);
    SendDlgItemMessageW(dlg, SD_I_W, EM_LIMITTEXT, 5, 0);
    SendDlgItemMessageW(dlg, SD_I_H, EM_LIMITTEXT, 5, 0);
    SendDlgItemMessageW(dlg, SD_I_X, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_I_Y, EM_LIMITTEXT, 7, 0);
    ImgPageLoad(dlg, c);
}

// ---------------------------------------------------------------------------
//  放大鏡頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)，做法同圖片置頂頁
//  視窗大小 = 擷取範圍 x 倍率，超過上限時自動縮小擷取範圍
// ---------------------------------------------------------------------------
static void MagNotifyDlg() {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_MAGCHANGED, 0, 0);
}

static std::wstring MagNum(int v) {
    wchar_t b[24];
    wsprintfW(b, L"%d", v);
    return b;
}

static std::wstring MagUnitText(const wchar_t* fmt, int v) {
    wchar_t b[48];
    wsprintfW(b, fmt, v);
    return b;
}

static void MagUpdateSwatch(HWND dlg, SetCtx* c) {
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, SD_M_CROSSCOLOR, b, 32);
    bool ok = false;
    unsigned int v = ParseHexColor(b, 0, &ok);
    COLORREF col = ok ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (c->magSw) DeleteObject(c->magSw);
    c->magSw = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, SD_M_CROSSSW), NULL, TRUE);
}

// ---- 「說明」/「實際數值」框依內容調整高度 ----

struct NoteCtl { HWND h; RECT r; };      // 控制項與它原本的位置 (視窗內座標)
struct NoteFit {
    WORD box, text;                      // 說明框與文字
    int maxBottom;                       // 說明框下緣上限 (對話框單位)
    WORD resBox, resText;                // 上方的「實際數值」框 (0 = 沒有)
    int page;                            // pageOf 的頁碼 (1000 + n = 計時工具第 n 個標籤頁)
    WORD follow;                         // 說明框緊接在這個群組框下方 (0 = 固定位置)
    std::vector<NoteCtl> above;          // 有「實際數值」框的頁面：說明框以外的控制項 (一起重新排列)
    NoteCtl cBox, cText, cResBox, cResText;
};
static std::vector<NoteFit> g_noteFits;
static bool g_noteReady = false;
static SetCtx* g_noteCtx = NULL;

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

static void NoteFitLayout(HWND dlg) {
    if (!g_noteReady) return;
    bool moved = false;
    const int pad = NoteDluY(dlg, 7);   // 框內最後一個元件到下緣 (與上緣到第一個元件視覺上等距)
    const int gap = NoteDluY(dlg, 3);   // 框與框的間距
    for (size_t i = 0; i < g_noteFits.size(); ++i) {
        NoteFit& f = g_noteFits[i];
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
            const int delta = (f.cResText.r.top - f.cResBox.r.top) + tr.bottom + pad - (resBottom - f.cResBox.r.top);

            // 說明框需要的高度
            HDC dc2 = GetDC(f.cText.h);
            HGDIOBJ old2 = SelectObject(dc2, (HGDIOBJ)SendMessageW(f.cText.h, WM_GETFONT, 0, 0));
            TEXTMETRICW tm2;
            GetTextMetricsW(dc2, &tm2);
            SelectObject(dc2, old2);
            ReleaseDC(f.cText.h, dc2);
            ShowScrollBar(f.cText.h, SB_VERT, FALSE);
            const int need = (f.cText.r.top - f.cBox.r.top) + (int)SendMessageW(f.cText.h, EM_GETLINECOUNT, 0, 0) * tm2.tmHeight + 2 + pad;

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
            // 剩餘 (或不足) 的高度平均分配到可調整的列距
            int extra = flexN ? (NoteDluY(dlg, f.maxBottom) - bottom0 - gap - need) / flexN : 0;
            extra = (std::max)(-NoteDluY(dlg, 1), (std::min)(extra, NoteDluY(dlg, 3)));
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
                if (id == f.resBox) nh = (f.cResText.r.top - f.cResBox.r.top) + tr.bottom + pad;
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
                bool isNote = false;
                for (size_t m = 0; m < g_noteFits.size(); ++m)
                    if (id == g_noteFits[m].box || id == g_noteFits[m].text) isNote = true;
                if (isNote) continue;
                NoteCtl n = NoteCtlOf(dlg, id);
                if (n.h && n.r.bottom > bottom) bottom = n.r.bottom;
            }
            if (bottom) {
                NoteCtl frame = NoteCtlOf(dlg, SD_T_TAB);
                const int frameBottom = bottom + NoteDluY(dlg, 6);
                moved |= NotePlace(dlg, frame, frame.r.top, frameBottom - frame.r.top);
                top = frameBottom + pad;
            }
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
        if (scroll) ShowScrollBar(h, SB_VERT, TRUE);
    }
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

static void MagPageLoadSize(HWND dlg) {
    int w = MagWinSize(), r = MagEffRange();
    wchar_t b[256];
    wsprintfW(b, T(S_MAG_RANGE_ACTUAL), r, r);   // 實際的擷取範圍 (超過視窗大小上限時會比設定的小)
    std::wstring s = b;
    wsprintfW(b, T(S_MAG_SIZE_FMT), w, w, g_mag.maxSize);
    s += L"\n";
    s += b;
    wsprintfW(b, T(S_MAG_GAP_ACTUAL), MagEffGap());   // 實際與滑鼠的距離 (可能比設定的距離大)
    s += L"\n";
    s += b;
    SetDlgItemTextW(dlg, SD_M_SIZE, s.c_str());
    NoteFitLayout(dlg);
}

static void MagPageLoad(HWND dlg, SetCtx* c) {
    DlgSetChecked(dlg, SD_M_MASTER, g_mag.master);
    ImgSetEditText(dlg, SD_M_RANGE, MagNum(g_mag.range));
    ComboSelectValue(dlg, SD_M_ZOOM, g_mag.zoom10, MagZoomText(g_mag.zoom10));
    ComboSelectValue(dlg, SD_M_ALGO, g_mag.smooth, L"?");
    ImgSetEditText(dlg, SD_M_GAP, MagNum(g_mag.gap));
    ComboSelectValue(dlg, SD_M_FPS, g_mag.fps, MagUnitText(L"%d fps", g_mag.fps));
    DlgSetChecked(dlg, SD_M_CROSS, g_mag.cross);
    ImgSetEditText(dlg, SD_M_CROSSCOLOR, HexColorText(g_mag.crossColor));
    MagUpdateSwatch(dlg, c);
    ComboSelectValue(dlg, SD_M_CROSSW, g_mag.crossWidth, MagUnitText(L"%d px", g_mag.crossWidth));
    DlgSetChecked(dlg, SD_M_INFO, g_mag.info);
    DlgSetChecked(dlg, SD_M_AVOID, g_mag.avoid);
    DlgSetChecked(dlg, SD_M_PICK, g_mag.pick);
    EnableWindow(GetDlgItem(dlg, SD_M_PICK), g_mag.info);   // 取色模式要有座標與色碼視窗
    EnableWindow(GetDlgItem(dlg, SD_M_CROSSCOLOR), g_mag.cross);
    EnableWindow(GetDlgItem(dlg, SD_M_CROSSW), g_mag.cross);
    MagPageLoadSize(dlg);
}

// 超過視窗大小上限時縮小擷取範圍 (倍率不變)；回傳 true = 有縮小
static bool MagClampRange() {
    int eff = MagEffRange();
    if (g_mag.range <= eff) return false;
    g_mag.range = eff;
    return true;
}

// 輸入欄位 (擷取範圍 / 與滑鼠的距離 / 十字準線顏色) 的內容套用到設定；格式不對的欄位還原成目前的值
static void MagPageApplyEdits(HWND dlg, SetCtx* c) {
    bool changed = false;
    BOOL ok = FALSE;
    UINT rv = GetDlgItemInt(dlg, SD_M_RANGE, &ok, FALSE);
    if (ok) {
        int r = (int)std::max<UINT>((UINT)kMagMinRange, std::min<UINT>((UINT)kMagMaxRange, rv));
        if (r != g_mag.range) {
            g_mag.range = r;
            changed = true;
        }
    }
    UINT gv = GetDlgItemInt(dlg, SD_M_GAP, &ok, FALSE);
    if (ok) {
        int g = (int)std::min<UINT>(200, gv);
        if (g != g_mag.gap) {
            g_mag.gap = g;
            changed = true;
        }
    }
    wchar_t cb[32];
    cb[0] = 0;
    GetDlgItemTextW(dlg, SD_M_CROSSCOLOR, cb, 32);
    bool cok = false;
    unsigned int cv = ParseHexColor(cb, g_mag.crossColor, &cok);
    if (cok && cv != g_mag.crossColor) {
        g_mag.crossColor = cv;
        changed = true;
    }
    if (MagClampRange()) changed = true;
    if (changed) {
        MagSync();
    }
    MagPageLoad(dlg, c);   // 顯示修正後的實際數值
}

static bool MagPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_M_MASTER || id > SD_M_PICK) return false;
    if (id == SD_M_CROSSCOLOR && code == EN_CHANGE) {
        MagUpdateSwatch(dlg, c);
        return true;
    }
    if (id == SD_M_CROSSSW) return true;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_M_MASTER:
        if (click) {
            g_mag.master = DlgChecked(dlg, id);
            MagSync();
        }
        break;
    case SD_M_ZOOM:
        if (sel) {
            g_mag.zoom10 = std::max(kMagMinZoom10, std::min(kMagMaxZoom10, ComboValue(dlg, id, g_mag.zoom10)));
            MagClampRange();
            MagSync();
            MagPageLoad(dlg, c);
        }
        break;
    case SD_M_ALGO:
        if (sel) {
            g_mag.smooth = ComboValue(dlg, id, g_mag.smooth) == 1 ? 1 : 0;
            MagSync();
        }
        break;
    case SD_M_FPS:
        if (sel) {
            g_mag.fps = std::max(5, std::min(60, ComboValue(dlg, id, g_mag.fps)));
            MagSync();
        }
        break;
    case SD_M_CROSS:
        if (click) {
            g_mag.cross = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_M_CROSSCOLOR), g_mag.cross);
            EnableWindow(GetDlgItem(dlg, SD_M_CROSSW), g_mag.cross);
            MagSync();
        }
        break;
    case SD_M_CROSSW:
        if (sel) {
            g_mag.crossWidth = std::max(1, std::min(5, ComboValue(dlg, id, g_mag.crossWidth)));
            MagSync();
        }
        break;
    case SD_M_INFO:
        if (click) {
            g_mag.info = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_M_PICK), g_mag.info);
            MagSync();
        }
        break;
    case SD_M_PICK:
        if (click) {
            g_mag.pick = DlgChecked(dlg, id);
            MagSync();
        }
        break;
    case SD_M_AVOID:
        if (click) {
            g_mag.avoid = DlgChecked(dlg, id);
            MagSync();
            MagPageLoad(dlg, c);   // 更新「實際與滑鼠距離」
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) MagPageApplyEdits(dlg, c);
        break;
    }
    return true;
}

static void MagPageInit(HWND dlg, SetCtx* c) {
    for (int k = 0; k < kMagZoomPresetCount; ++k) ComboAdd(dlg, SD_M_ZOOM, MagZoomText(kMagZoomPresets[k]).c_str(), kMagZoomPresets[k]);
    ComboAdd(dlg, SD_M_ALGO, T(S_MAG_ALGO_NN), 0);
    ComboAdd(dlg, SD_M_ALGO, T(S_MAG_ALGO_SMOOTH), 1);
    for (int k = 0; k < kMagFpsPresetCount; ++k) ComboAdd(dlg, SD_M_FPS, MagUnitText(L"%d fps", kMagFpsPresets[k]).c_str(), kMagFpsPresets[k]);
    for (int k = 1; k <= 5; ++k) ComboAdd(dlg, SD_M_CROSSW, MagUnitText(L"%d px", k).c_str(), k);
    SendDlgItemMessageW(dlg, SD_M_RANGE, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_M_GAP, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_M_CROSSCOLOR, EM_LIMITTEXT, 7, 0);
    MagPageLoad(dlg, c);
}

// ---------------------------------------------------------------------------
//  滑鼠鍵頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)，做法同放大鏡頁
// ---------------------------------------------------------------------------
static void MkNotifyDlg() {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_MKCHANGED, 0, 0);
}

static void MkPageLoad(HWND dlg) {
    DlgSetChecked(dlg, SD_K_MASTER, g_mk.master);
    ComboSelectValue(dlg, SD_K_SET, g_mk.keySet, L"?");
    DlgSetChecked(dlg, SD_K_GAMEONLY, g_mk.gameOnly);
    ImgSetEditText(dlg, SD_K_HOLD, MagNum(g_mk.holdMs));
    ImgSetEditText(dlg, SD_K_START, MagNum(g_mk.startSpeed));
    ImgSetEditText(dlg, SD_K_ACCEL, MagNum(g_mk.accel));
    ImgSetEditText(dlg, SD_K_MAX, MagNum(g_mk.maxSpeed));
    ComboSelectValue(dlg, SD_K_CURVE, g_mk.curve, L"?");
    DlgSetChecked(dlg, SD_K_MODS, g_mk.mods);
    ImgSetEditText(dlg, SD_K_SLOW, MagNum(g_mk.slowPct));
    ImgSetEditText(dlg, SD_K_FAST, MagNum(g_mk.fastPct));
    EnableWindow(GetDlgItem(dlg, SD_K_SLOW), g_mk.mods);
    EnableWindow(GetDlgItem(dlg, SD_K_FAST), g_mk.mods);
}

// 輸入欄位的內容套用到設定 (超出範圍的數值夾到範圍內，格式不對的欄位還原成目前的值)
static void MkPageApplyEdits(HWND dlg) {
    struct Item { int id; int* dst; int lo, hi; };
    Item items[] = {
        { SD_K_HOLD, &g_mk.holdMs, kMkHoldMin, kMkHoldMax },
        { SD_K_START, &g_mk.startSpeed, kMkStartMin, kMkStartMax },
        { SD_K_ACCEL, &g_mk.accel, kMkAccelMin, kMkAccelMax },
        { SD_K_MAX, &g_mk.maxSpeed, kMkMaxMin, kMkMaxMax },
        { SD_K_SLOW, &g_mk.slowPct, kMkSlowMin, kMkSlowMax },
        { SD_K_FAST, &g_mk.fastPct, kMkFastMin, kMkFastMax },
    };
    bool changed = false;
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        BOOL ok = FALSE;
        UINT v = GetDlgItemInt(dlg, items[i].id, &ok, FALSE);
        if (!ok) continue;
        int n = (int)std::max<UINT>((UINT)items[i].lo, std::min<UINT>((UINT)items[i].hi, v));
        if (n != *items[i].dst) {
            *items[i].dst = n;
            changed = true;
        }
    }
    if (changed) {
        MkSync();
    }
    MkPageLoad(dlg);   // 顯示修正後的實際數值
}

static bool MkPageCommand(HWND dlg, int id, int code) {
    if (id < SD_K_MASTER || id > SD_K_FAST) return false;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_K_MASTER:
        if (click) {
            g_mk.master = DlgChecked(dlg, id);
            MkSync();
        }
        break;
    case SD_K_SET:
        if (sel) {
            g_mk.keySet = std::max(0, std::min(2, ComboValue(dlg, id, g_mk.keySet)));
            MkSync();
        }
        break;
    case SD_K_GAMEONLY:
        if (click) {
            g_mk.gameOnly = DlgChecked(dlg, id);
            MkSync();
        }
        break;
    case SD_K_CURVE:
        if (sel) {
            g_mk.curve = ComboValue(dlg, id, g_mk.curve) == 1 ? 1 : 0;
        }
        break;
    case SD_K_MODS:
        if (click) {
            g_mk.mods = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_K_SLOW), g_mk.mods);
            EnableWindow(GetDlgItem(dlg, SD_K_FAST), g_mk.mods);
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) MkPageApplyEdits(dlg);
        break;
    }
    return true;
}

static void MkPageInit(HWND dlg) {
    ComboAdd(dlg, SD_K_SET, T(S_MK_SET_ARROWS), 0);
    ComboAdd(dlg, SD_K_SET, T(S_MK_SET_WASD), 1);
    ComboAdd(dlg, SD_K_SET, T(S_MK_SET_NUMPAD), 2);
    ComboAdd(dlg, SD_K_CURVE, T(S_MK_CURVE_LIN), 0);
    ComboAdd(dlg, SD_K_CURVE, T(S_MK_CURVE_EXP), 1);
    static const int editIds[] = { SD_K_HOLD, SD_K_START, SD_K_ACCEL, SD_K_MAX, SD_K_SLOW, SD_K_FAST };
    for (size_t i = 0; i < sizeof(editIds) / sizeof(editIds[0]); ++i) SendDlgItemMessageW(dlg, editIds[i], EM_LIMITTEXT, 5, 0);
    MkPageLoad(dlg);
}

// ---------------------------------------------------------------------------
//  滑鼠鍵 (輸入方式) 頁：攔截 / 旁聽、遠端控制相容選項、游標移動方式、診斷。和滑鼠鍵頁一樣，變更後立即生效並儲存
// ---------------------------------------------------------------------------
enum MkxDlgIds { SD_X_INTERCEPT = 7100, SD_X_SIM, SD_X_LOOSE, SD_X_MOVE, SD_X_DEBUG, SD_X_BACK };

static void MkxPageLoad(HWND dlg) {
    DlgSetChecked(dlg, SD_X_INTERCEPT, g_mk.intercept);
    DlgSetChecked(dlg, SD_X_SIM, g_mk.acceptSim);
    DlgSetChecked(dlg, SD_X_LOOSE, g_mk.looseExt);
    ComboSelectValue(dlg, SD_X_MOVE, g_mk.moveMode, L"?");
    DlgSetChecked(dlg, SD_X_DEBUG, g_mk.debug);
    EnableWindow(GetDlgItem(dlg, SD_X_LOOSE), g_mk.acceptSim);   // 只對模擬的按鍵有意義
}

static bool MkxPageCommand(HWND dlg, int id, int code) {
    if (id < SD_X_INTERCEPT || id > SD_X_DEBUG) return false;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_X_INTERCEPT:
        if (click) {
            g_mk.intercept = DlgChecked(dlg, id);
            MkSync();   // 攔截 = 低階鍵盤勾點；不攔截 = Raw Input 旁聽
        }
        break;
    case SD_X_SIM:
        if (click) {
            g_mk.acceptSim = DlgChecked(dlg, id);
            EnableWindow(GetDlgItem(dlg, SD_X_LOOSE), g_mk.acceptSim);
        }
        break;
    case SD_X_LOOSE:
        if (click) {
            g_mk.looseExt = DlgChecked(dlg, id);
        }
        break;
    case SD_X_MOVE:
        if (sel) {
            g_mk.moveMode = ComboValue(dlg, id, g_mk.moveMode) == 1 ? 1 : 0;
        }
        break;
    case SD_X_DEBUG:
        if (click) {
            g_mk.debug = DlgChecked(dlg, id);
        }
        break;
    }
    return true;
}

static void MkxPageInit(HWND dlg) {
    ComboAdd(dlg, SD_X_MOVE, T(S_MKX_MOVE_0), 0);
    ComboAdd(dlg, SD_X_MOVE, T(S_MKX_MOVE_1), 1);
    MkxPageLoad(dlg);
}

// ---------------------------------------------------------------------------
//  倒數/計時器頁：此頁的變更立即生效並寫入 ini (不經過下方的「確定 / 取消 / 套用」)，做法同圖片置頂頁
//  上方：全域開關與計時器選擇；下方用標籤頁分成「基本」「預先提醒」「結束通知」「結束音效」
//  音效設定有兩組 (結束音效、預先提醒音效)，各自獨立，控制項的編號為 TSND(組別, 項目)
// ---------------------------------------------------------------------------
static const int kTmrMsgSizes[] = { 12, 14, 16, 18, 20, 24, 28, 32, 36, 48, 64, 72 };
static const int kTmrMsgSizeCount = (int)(sizeof(kTmrMsgSizes) / sizeof(kTmrMsgSizes[0]));
static const int kTmrRateText[8] = { S_TMR_RATE_N2, S_TMR_RATE_N1, S_TMR_RATE_0, S_TMR_RATE_1, S_TMR_RATE_2, S_TMR_RATE_3, S_TMR_RATE_4, S_TMR_RATE_5 };   // 語速 -2 ~ 5

static void SelectPage(HWND dlg, SetCtx* c, int page);
static const int kTmrTabText[4] = { S_TMR_TAB_BASIC, S_TMR_TAB_PRE, S_TMR_TAB_MSG, S_TMR_TAB_SND };

// 正計時模式沒有預先提醒 / 結束通知 / 結束音效：只顯示「基本」標籤；倒數與鬧鐘顯示全部 4 個
static void TmrUpdateTabs(HWND dlg, SetCtx* c) {
    HWND tab = GetDlgItem(dlg, SD_T_TAB);
    int want = (g_tmr[c->tmrSel].mode == 1) ? 1 : 4;   // 只有正計時 (碼錶) 沒有預先提醒 / 結束通知 / 結束音效
    SendMessageW(tab, TMT_SETCOUNT, (WPARAM)want, 0);
    if (c->tmrTab >= want) {   // 目前顯示的標籤頁被隱藏了：回到「基本」
        c->tmrTab = 0;
        SendMessageW(tab, TMT_SETSEL, 0, 0);
        SelectPage(dlg, c, c->page);
    }
}

// 控制項在目前的狀態下是否要顯示 (pg 是 pageOf 的第二個值：1000 + n = 標籤頁 n，1100 + n = 只在倒數模式、1200 + n = 只在鬧鐘模式、1300 + n = 只在鬧鐘的「指定星期」，n 都是標籤頁)
static bool TmrPgVisible(SetCtx* c, WORD id, int pg, int page) {
    if (page != SP_TMR) return false;
    if (id >= SD_T_PRE0 && id <= SD_T_PRE4 && (size_t)(id - SD_T_PRE0) >= g_tmrPresetSec.size()) return false;   // 沒有設定的預設時間按鈕
    if (pg >= 1300) return c->tmrTab == pg - 1300 && g_tmr[c->tmrSel].mode == 2 && g_tmr[c->tmrSel].alarmRepeat == 1;
    if (pg >= 1200) return c->tmrTab == pg - 1200 && g_tmr[c->tmrSel].mode == 2;
    if (pg >= 1100) return c->tmrTab == pg - 1100 && g_tmr[c->tmrSel].mode == 0;
    return c->tmrTab == pg - 1000;
}

// 切換模式 / 計時器後，重新決定各控制項的顯示 (正計時時隱藏倒數專用的項目)
static void TmrApplyVisibility(HWND dlg, SetCtx* c) {
    if (c->page != SP_TMR) return;
    for (size_t k = 0; k < c->pageOf.size(); ++k) {
        int pg = c->pageOf[k].second;
        if (pg < 1000) continue;
        HWND h = GetDlgItem(dlg, c->pageOf[k].first);
        if (h) ShowWindow(h, TmrPgVisible(c, c->pageOf[k].first, pg, SP_TMR) ? SW_SHOWNA : SW_HIDE);
    }
    NoteFitLayout(dlg);   // 顯示的列不同，分頁框高度跟著調整
}

static void TmrNotifyDlg() {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_TMRCHANGED, 0, 0);
}

static void TmrPageFillSel(HWND dlg, SetCtx* c) {
    HWND cb = GetDlgItem(dlg, SD_T_SEL);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    if (c->tmrSel >= g_tmrCount) c->tmrSel = g_tmrCount - 1;
    for (int k = 0; k < g_tmrCount; ++k) {
        wchar_t b[64];
        wsprintfW(b, T(S_TMR_GROUPN), k + 1);
        std::wstring s = b;
        if (!g_tmr[k].name.empty()) {
            s += L" - ";
            s += g_tmr[k].name;
        }
        ComboAdd(dlg, SD_T_SEL, s.c_str(), k);
    }
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)c->tmrSel, 0);
}

static void TmrUpdateSwatch(HWND dlg, SetCtx* c, int idx) {
    static const int editIds[3] = { SD_T_MTEXT, SD_T_MOLC, SD_T_MBG };
    static const int swIds[3] = { SD_T_MTEXTSW, SD_T_MOLSW, SD_T_MBGSW };
    wchar_t b[32];
    b[0] = 0;
    GetDlgItemTextW(dlg, editIds[idx], b, 32);
    bool ok = false;
    unsigned int v = ParseHexColor(b, 0, &ok);
    COLORREF col = ok ? RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF) : RGB(200, 200, 200);
    if (c->tmSw[idx]) DeleteObject(c->tmSw[idx]);
    c->tmSw[idx] = CreateSolidBrush(col);
    InvalidateRect(GetDlgItem(dlg, swIds[idx]), NULL, TRUE);
}

static int CALLBACK TmrFontEnumProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD, LPARAM lp) {
    std::set<std::wstring>* s = (std::set<std::wstring>*)lp;
    if (lf->lfFaceName[0] && lf->lfFaceName[0] != L'@') s->insert(lf->lfFaceName);   // @ 開頭是直排字型
    return 1;
}

static void TmrPageLoad(HWND dlg, SetCtx* c) {
    int i = c->tmrSel;
    const TmrCfg& g = g_tmr[i];
    DlgSetChecked(dlg, SD_T_MASTER, g_tmrMaster);
    TmrPageFillSel(dlg, c);
    TmrUpdateTabs(dlg, c);
    EnableWindow(GetDlgItem(dlg, SD_T_ADD), g_tmrCount < kTmrCount);   // 新增 / 刪除：有上限、至少保留 1 組
    EnableWindow(GetDlgItem(dlg, SD_T_DEL), g_tmrCount > 1);
    // 基本
    DlgSetChecked(dlg, SD_T_ENABLE, g.enabled);
    DlgSetChecked(dlg, SD_T_LOCK, g.locked);
    ImgSetEditText(dlg, SD_T_NAME, g.name);
    ComboSelectValue(dlg, SD_T_MODE, g.mode, L"?");
    ImgSetEditInt(dlg, SD_T_H, g.durSec / 3600, false);
    ImgSetEditInt(dlg, SD_T_M, g.durSec / 60 % 60, false);
    ImgSetEditInt(dlg, SD_T_S, g.durSec % 60, false);
    ComboSelectValue(dlg, SD_T_RUNMODE, g.runMode, L"?");
    ImgSetEditInt(dlg, SD_T_REPEAT, g.repeatMax, false);
    DlgSetChecked(dlg, SD_T_NOTIFYEACH, g.notifyEach);
    ComboSelectValue(dlg, SD_T_FONT, g.fontPt, ComboLabel(0, g.fontPt));
    DlgSetChecked(dlg, SD_T_MINI, g.mini);
    // 預先提醒
    ImgSetEditInt(dlg, SD_T_PRESEC, g.mode == 2 ? g.alarmPreMin : g.preSec, false);   // 鬧鐘：提前幾分鐘；倒數：剩餘幾秒
    SetWindowTextW(GetDlgItem(dlg, SD_T_PRELBL), T(g.mode == 2 ? S_TMR_PREMIN : S_TMR_PRESEC));
    ImgSetEditInt(dlg, SD_T_PREFLASH, g.preFlash, false);
    // 鬧鐘
    {
        wchar_t tb2[8];
        wsprintfW(tb2, L"%02d", g.alarmH);
        ComboSelectValue(dlg, SD_T_AH, g.alarmH, tb2);
        wsprintfW(tb2, L"%02d", g.alarmM);
        ComboSelectValue(dlg, SD_T_AM, g.alarmM, tb2);
        wsprintfW(tb2, L"%02d", g.alarmS);
        ComboSelectValue(dlg, SD_T_AS, g.alarmS, tb2);
    }
    ComboSelectValue(dlg, SD_T_AREP, g.alarmRepeat, L"?");
    {   // 星期：「一次性」時全部勾選並反灰，「指定星期」時才可以選
        bool weekly = (g.alarmRepeat == 1);
        for (int k = 0; k < 7; ++k) {
            DlgSetChecked(dlg, SD_T_AD0 + k, weekly ? (((g.alarmDays >> k) & 1) != 0) : true);
            EnableWindow(GetDlgItem(dlg, SD_T_AD0 + k), weekly);
        }
    }
    ComboSelectValue(dlg, SD_T_BGOP, g.bgTransp, ComboLabel(1, g.bgTransp));
    ImgSetEditText(dlg, SD_T_PMSG, g.preMsg);
    // 結束通知 (訊息)
    ImgSetEditText(dlg, SD_T_MSG, g.msg);
    ComboSelectValue(dlg, SD_T_MPOS, g.msgPos, L"?");
    {
        HWND cb = GetDlgItem(dlg, SD_T_MFACE);
        int idx = (int)SendMessageW(cb, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)g.msgFont.c_str());
        if (idx < 0) idx = (int)SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)g.msgFont.c_str());
        SendMessageW(cb, CB_SETCURSEL, (WPARAM)idx, 0);
    }
    ComboSelectValue(dlg, SD_T_MSIZE, g.msgSize, ComboLabel(0, g.msgSize));
    ComboSelectValue(dlg, SD_T_MOL, g.msgOutline, L"?");
    ImgSetEditText(dlg, SD_T_MTEXT, HexColorText(g.msgText));
    ImgSetEditText(dlg, SD_T_MOLC, HexColorText(g.msgOutlineC));
    ImgSetEditText(dlg, SD_T_MBG, HexColorText(g.msgBg));
    for (int k = 0; k < 3; ++k) TmrUpdateSwatch(dlg, c, k);
    ComboSelectValue(dlg, SD_T_MOPA, g.msgOpacity, ComboLabel(1, g.msgOpacity));
    ImgSetEditInt(dlg, SD_T_MDUR, g.msgDurSec, false);
    // 音效：結束音效 (組別 0) 與預先提醒音效 (組別 1)
    for (int set = 0; set < 2; ++set) {
        const TmrSnd& sn = g.snd[set];
        DlgSetChecked(dlg, TSND(set, 0), sn.file);
        ImgSetEditText(dlg, TSND(set, 1), sn.path);
        DlgSetChecked(dlg, TSND(set, 3), sn.tts);
        ImgSetEditText(dlg, TSND(set, 4), sn.ttsText);
        int sel = 0;   // 0 = 系統預設
        for (size_t k = 0; k < c->voices.size(); ++k) {
            if (c->voices[k].first == sn.voice) sel = (int)k + 1;
        }
        if (sel == 0 && !sn.voice.empty()) sel = 100000;   // 設定檔裡的語音這台電腦沒有：保留原值
        ComboSelectValue(dlg, TSND(set, 5), sel, sn.voice);
        {
            int ri = std::max(-2, std::min(5, sn.rate));
            ComboSelectValue(dlg, TSND(set, 6), ri, T(kTmrRateText[ri + 2]));
        }
        ComboSelectValue(dlg, TSND(set, 7), sn.volume, ComboLabel(1, sn.volume));
        if (set == 0) DlgSetChecked(dlg, TSND(0, 8), sn.loop);
        EnableWindow(GetDlgItem(dlg, TSND(set, 1)), sn.file);
        EnableWindow(GetDlgItem(dlg, TSND(set, 2)), sn.file);
        EnableWindow(GetDlgItem(dlg, TSND(set, 4)), sn.tts);
        EnableWindow(GetDlgItem(dlg, TSND(set, 5)), sn.tts);
        EnableWindow(GetDlgItem(dlg, TSND(set, 6)), sn.tts);
    }
    // 依選項啟用 / 停用相關欄位
    bool cd = (g.mode == 0);
    bool rep = cd && g.runMode == 1;
    EnableWindow(GetDlgItem(dlg, SD_T_H), cd);
    EnableWindow(GetDlgItem(dlg, SD_T_M), cd);
    EnableWindow(GetDlgItem(dlg, SD_T_S), cd);
    for (int k = 0; k < 5; ++k) EnableWindow(GetDlgItem(dlg, SD_T_PRE0 + k), cd && k < (int)g_tmrPresetSec.size());
    EnableWindow(GetDlgItem(dlg, SD_T_RUNMODE), cd);
    EnableWindow(GetDlgItem(dlg, SD_T_REPEAT), rep);
    EnableWindow(GetDlgItem(dlg, SD_T_NOTIFYEACH), rep);
    EnableWindow(GetDlgItem(dlg, SD_T_PRESEC), g.mode != 1);   // 預先提醒適用於倒數與鬧鐘
    EnableWindow(GetDlgItem(dlg, SD_T_PREFLASH), g.mode != 1);
    EnableWindow(GetDlgItem(dlg, SD_T_MRESET), g.msgPos == 2);   // 重置位置只有自訂位置才需要
    EnableWindow(GetDlgItem(dlg, SD_T_MOLC), g.msgOutline > 0);
    TmrApplyVisibility(dlg, c);
}

// 把輸入欄位的內容套用到目前選擇的計時器；只處理和目前不同的欄位
static void TmrPageApplyEdits(HWND dlg, SetCtx* c) {
    int i = c->tmrSel;
    TmrCfg& g = g_tmr[i];
    bool changed = false, nameCh = false, durCh = false, alarmCh = false;
    wchar_t buf[1100];
    BOOL ok = FALSE;
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_T_NAME, buf, 41);
    if (g.name != buf) {
        g.name = buf;
        nameCh = changed = true;
    }
    if (g.mode == 0) {
        BOOL okh = FALSE, okm = FALSE, oks = FALSE;
        UINT h = GetDlgItemInt(dlg, SD_T_H, &okh, FALSE);
        UINT m = GetDlgItemInt(dlg, SD_T_M, &okm, FALSE);
        UINT s = GetDlgItemInt(dlg, SD_T_S, &oks, FALSE);
        if (okh && okm && oks) {
            long long total = (long long)std::min<UINT>(h, 999) * 3600 + (long long)std::min<UINT>(m, 99999) * 60 + (long long)std::min<UINT>(s, 9999999);
            if (total < 1) total = 1;
            if (total > kTmrMaxSec) total = kTmrMaxSec;
            if ((int)total != g.durSec) {
                g.durSec = (int)total;
                durCh = changed = true;
            }
        }
    }
    UINT rp = GetDlgItemInt(dlg, SD_T_REPEAT, &ok, FALSE);
    if (ok && (int)std::min<UINT>(rp, 9999) != g.repeatMax) {
        g.repeatMax = (int)std::min<UINT>(rp, 9999);
        changed = true;
    }
    UINT pr = GetDlgItemInt(dlg, SD_T_PRESEC, &ok, FALSE);
    if (ok) {
        if (g.mode == 2) {   // 鬧鐘的預先提醒單位是分鐘
            int v = (int)std::min<UINT>(pr, 1440);
            if (v != g.alarmPreMin) {
                g.alarmPreMin = v;
                changed = alarmCh = true;
            }
        } else if ((int)std::min<UINT>(pr, 3600) != g.preSec) {
            g.preSec = (int)std::min<UINT>(pr, 3600);
            changed = true;
        }
    }
    UINT pf = GetDlgItemInt(dlg, SD_T_PREFLASH, &ok, FALSE);
    if (ok && (int)std::min<UINT>(pf, 3600) != g.preFlash) {
        g.preFlash = (int)std::min<UINT>(pf, 3600);
        changed = true;
    }
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_T_PMSG, buf, 200);
    if (g.preMsg != buf) {
        g.preMsg = buf;
        changed = true;
    }
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_T_MSG, buf, 200);
    if (g.msg != buf) {
        g.msg = buf;
        changed = true;
    }
    UINT md = GetDlgItemInt(dlg, SD_T_MDUR, &ok, FALSE);
    if (ok && (int)std::min<UINT>(md, 3600) != g.msgDurSec) {
        g.msgDurSec = (int)std::min<UINT>(md, 3600);
        changed = true;
    }
    for (int set = 0; set < 2; ++set) {
        TmrSnd& sn = g.snd[set];
        buf[0] = 0;
        GetDlgItemTextW(dlg, TSND(set, 1), buf, 1000);
        std::wstring p = buf;
        if (p.size() >= 2 && p.front() == L'"' && p.back() == L'"') p = p.substr(1, p.size() - 2);   // 貼上「複製為路徑」時會帶引號
        if (p != sn.path) {
            sn.path = p;
            changed = true;
        }
        buf[0] = 0;
        GetDlgItemTextW(dlg, TSND(set, 4), buf, 200);
        if (sn.ttsText != buf) {
            sn.ttsText = buf;
            changed = true;
        }
    }
    {
        static const int editIds[3] = { SD_T_MTEXT, SD_T_MOLC, SD_T_MBG };
        unsigned* cur[3] = { &g.msgText, &g.msgOutlineC, &g.msgBg };
        for (int k = 0; k < 3; ++k) {
            buf[0] = 0;
            GetDlgItemTextW(dlg, editIds[k], buf, 16);
            bool cok = false;
            unsigned int v = ParseHexColor(buf, *cur[k], &cok);
            if (!cok) {
                ImgSetEditText(dlg, editIds[k], HexColorText(*cur[k]));   // 格式不對時還原成目前的顏色
            } else if (v != *cur[k]) {
                *cur[k] = v;
                changed = true;
            }
        }
    }
    if (!changed) return;
    TmrSaveAll(i);
    if (durCh) TmrReset(i);   // 倒數時間改變：回到初始狀態
    TmrSync(i);
    if (alarmCh) TmrAlarmRearm(i, true);   // 鬧鐘的時間 / 預先提醒改變：重新計算下一次響鈴
    if (nameCh) TmrPageFillSel(dlg, c);
    TmrPageLoad(dlg, c);
}

// 音效控制項 (組別 set = 0 結束音效、1 預先提醒音效；idx = 項目編號)
static void TmrSndCommand(HWND dlg, SetCtx* c, int set, int idx, int code) {
    int i = c->tmrSel;
    TmrSnd& sn = g_tmr[i].snd[set];
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    int id = TSND(set, idx);
    switch (idx) {
    case 0:
        if (click) {
            sn.file = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case 2:
        if (click) {
            std::wstring p = sn.path;
            if (TmrBrowseSound(dlg, p)) {
                sn.path = p;
                TmrSaveAll(i);
                TmrPageLoad(dlg, c);
            }
        }
        break;
    case 3:
        if (click) {
            sn.tts = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case 5:
        if (sel) {
            int d = ComboValue(dlg, id, 0);
            if (d == 0) sn.voice.clear();
            else if (d >= 1 && d <= (int)c->voices.size()) sn.voice = c->voices[(size_t)d - 1].first;
            TmrSaveAll(i);
        }
        break;
    case 6:
        if (sel) {
            sn.rate = std::max(-2, std::min(5, ComboValue(dlg, id, sn.rate)));
            TmrSaveAll(i);
        }
        break;
    case 7:
        if (sel) {
            sn.volume = std::max(0, std::min(100, ComboValue(dlg, id, sn.volume)));
            TmrSaveAll(i);
        }
        break;
    case 8:
        if (click) {
            sn.loop = DlgChecked(dlg, id);
            TmrSaveAll(i);
        }
        break;
    case 9:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            TmrSoundTest(i, set);
        }
        break;
    case 10:
        if (click) TmrSoundStop(i);
        break;
    default:   // 路徑、朗讀內容：離開欄位時套用
        if (code == EN_KILLFOCUS) TmrPageApplyEdits(dlg, c);
        break;
    }
    if (click || sel) {   // 音效設定有變：背景預熱新的檔案 / 語音，並預先準備好
        TmrPrime();
        TmrWarm(i);
    }
}

// 處理倒數/計時器頁的控制項；回傳 true = 已處理
static bool TmrPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_T_MASTER || id > SD_T_LAST) return false;
    if (id == SD_T_TAB) {
        if (code == TMN_SEL) {   // 使用者按了另一個標籤
            c->tmrTab = (int)SendMessageW(GetDlgItem(dlg, SD_T_TAB), TMT_GETSEL, 0, 0);
            SelectPage(dlg, c, c->page);
        }
        return true;
    }
    if (code == EN_CHANGE) {
        if (id == SD_T_MTEXT) TmrUpdateSwatch(dlg, c, 0);
        else if (id == SD_T_MOLC) TmrUpdateSwatch(dlg, c, 1);
        else if (id == SD_T_MBG) TmrUpdateSwatch(dlg, c, 2);
        return true;
    }
    if (id == SD_T_MTEXTSW || id == SD_T_MOLSW || id == SD_T_MBGSW) return true;
    if (id >= SD_T_SND0) {
        int rel = id - SD_T_SND0;
        TmrSndCommand(dlg, c, rel / 16, rel % 16, code);
        return true;
    }
    int i = c->tmrSel;
    TmrCfg& g = g_tmr[i];
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    switch (id) {
    case SD_T_MASTER:
        if (click) {
            g_tmrMaster = DlgChecked(dlg, id);
            SaveInt(L"TimerMaster", g_tmrMaster ? 1 : 0);
            TmrSyncAll();
        }
        break;
    case SD_T_SEL:
        if (sel) {
            int ns = ComboValue(dlg, id, c->tmrSel);   // 先讀取新選的組別 (套用輸入時會重新載入此頁，下拉選單會被重設回舊的選擇)
            TmrPageApplyEdits(dlg, c);   // 再套用上一組還沒套用的輸入
            c->tmrSel = std::max(0, std::min(g_tmrCount - 1, ns));
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_ADD:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            int n = TmrAddGroup();
            if (n >= 0) {
                c->tmrSel = n;
                TmrPageLoad(dlg, c);
            }
        }
        break;
    case SD_T_DEL:
        if (click) {
            wchar_t lb[64];
            wsprintfW(lb, T(S_TMR_GROUPN), i + 1);
            std::wstring label = lb;
            if (!g.name.empty()) label += L" - " + g.name;
            wchar_t mb[512];
            wsprintfW(mb, T(S_GRP_DEL_CONFIRM), label.c_str());
            if (MessageBoxW(dlg, mb, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                TmrDeleteGroup(i);
                c->tmrSel = std::min(i, g_tmrCount - 1);
                TmrPageLoad(dlg, c);
            }
        }
        break;
    case SD_T_AH:
    case SD_T_AM:
    case SD_T_AS:
        if (sel) {
            int v = ComboValue(dlg, id, 0);
            if (id == SD_T_AH) g.alarmH = std::max(0, std::min(23, v));
            else if (id == SD_T_AM) g.alarmM = std::max(0, std::min(59, v));
            else g.alarmS = std::max(0, std::min(59, v));
            TmrSaveAll(i);
            TmrAlarmRearm(i, true);
            TmrSync(i);
        }
        break;
    case SD_T_BGOP:
        if (sel) {
            g.bgTransp = std::max(0, std::min(100, ComboValue(dlg, id, g.bgTransp)));
            TmrSaveAll(i);
            TmrSync(i);
        }
        break;
    case SD_T_AREP:
        if (sel) {
            g.alarmRepeat = ComboValue(dlg, id, g.alarmRepeat);
            if (g.alarmRepeat == 1 && g.alarmDays == 0) g.alarmDays = 0x7F;   // 指定星期但一天都沒勾：預設每天
            TmrSaveAll(i);
            TmrAlarmRearm(i, true);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_ENABLE:
        if (click) {
            g.enabled = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrSync(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_LOCK:
        if (click) {
            g.locked = DlgChecked(dlg, id);
            TmrSaveAll(i);
            TmrRescheduleTick();   // 鎖定位置：非圖示的地方點擊穿透，需要定時檢查滑鼠的位置
        }
        break;
    case SD_T_MODE:
        if (sel) {
            g.mode = ComboValue(dlg, id, g.mode);
            TmrSaveAll(i);
            TmrReset(i);   // 切換模式：回到初始狀態
            TmrSync(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_RUNMODE:
        if (sel) {
            g.runMode = ComboValue(dlg, id, g.runMode);
            TmrSaveAll(i);
            TmrSync(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_NOTIFYEACH:
        if (click) {
            g.notifyEach = DlgChecked(dlg, id);
            TmrSaveAll(i);
        }
        break;
    case SD_T_FONT:
        if (sel) {
            g.fontPt = ComboValue(dlg, id, g.fontPt);
            TmrSaveAll(i);
            TmrSync(i);
        }
        break;
    case SD_T_MINI:
        if (click) {
            g.mini = DlgChecked(dlg, id);
            g_tmrRun[i].miniSuspended = false;
            TmrSaveAll(i);
            TmrSync(i);
        }
        break;
    case SD_T_PMTEST:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            TmrMsgTest(i, 1);   // 預先提醒的訊息 (格式沿用結束通知的設定)
        }
        break;
    case SD_T_MPOS:
        if (sel) {
            g.msgPos = ComboValue(dlg, id, g.msgPos);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_MRESET:
        if (click) {   // 自訂位置回到預設
            g.msgMonitor.clear();
            g.msgX = 400;
            g.msgY = 200;
            TmrSaveAll(i);
            if (g_tmrRun[i].msgHwnd) TmrPlaceMsg(i);
        }
        break;
    case SD_T_MFACE:
        if (sel) {
            wchar_t b[128];
            b[0] = 0;
            LRESULT cs = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
            if (cs >= 0) SendDlgItemMessageW(dlg, id, CB_GETLBTEXT, (WPARAM)cs, (LPARAM)b);
            if (b[0]) {
                g.msgFont = b;
                TmrSaveAll(i);
                TmrSync(i);   // 字型也套用到計時器視窗
            }
        }
        break;
    case SD_T_MSIZE:
        if (sel) {
            g.msgSize = ComboValue(dlg, id, g.msgSize);
            TmrSaveAll(i);
        }
        break;
    case SD_T_MOL:
        if (sel) {
            g.msgOutline = ComboValue(dlg, id, g.msgOutline);
            TmrSaveAll(i);
            TmrPageLoad(dlg, c);
        }
        break;
    case SD_T_MOPA:
        if (sel) {
            g.msgOpacity = ComboValue(dlg, id, g.msgOpacity);
            TmrSaveAll(i);
        }
        break;
    case SD_T_MTEST:
        if (click) {
            TmrPageApplyEdits(dlg, c);
            TmrMsgTest(i, 2);
        }
        break;
    default:
        if (id >= SD_T_AD0 && id <= SD_T_AD6) {   // 鬧鐘：星期幾要響
            if (click) {
                int bit = 1 << (id - SD_T_AD0);
                if (DlgChecked(dlg, id)) g.alarmDays |= bit;
                else g.alarmDays &= ~bit;
                TmrSaveAll(i);
                TmrAlarmRearm(i, true);
            }
        } else if (id >= SD_T_PRE0 && id <= SD_T_PRE4) {   // 預設時間：一鍵套用
            if (click) {
                size_t k = (size_t)(id - SD_T_PRE0);
                if (g.mode == 0 && k < g_tmrPresetSec.size()) {
                    g.durSec = g_tmrPresetSec[k];
                    TmrSaveAll(i);
                    TmrReset(i);
                    TmrSync(i);
                    TmrPageLoad(dlg, c);
                }
            }
        } else if (code == EN_KILLFOCUS) {   // 輸入欄位：離開欄位時套用
            TmrPageApplyEdits(dlg, c);
        }
        break;
    }
    return true;
}

static void TmrPageInit(HWND dlg, SetCtx* c) {
    if (!c->keep) c->tmrSel = 0;
    if (!c->keep) c->tmrTab = 0;
    {
        HWND tab = GetDlgItem(dlg, SD_T_TAB);
        for (int k = 0; k < 4; ++k) SendMessageW(tab, TMT_ADD, 0, (LPARAM)T(kTmrTabText[k]));
        SendMessageW(tab, TMT_SETSEL, (WPARAM)c->tmrTab, 0);
    }
    ComboAdd(dlg, SD_T_MODE, T(S_TMR_MODE_CD), 0);
    ComboAdd(dlg, SD_T_MODE, T(S_TMR_MODE_SW), 1);
    ComboAdd(dlg, SD_T_MODE, T(S_TMR_MODE_AL), 2);
    ComboAdd(dlg, SD_T_RUNMODE, T(S_TMR_RUN_ONCE), 0);
    ComboAdd(dlg, SD_T_RUNMODE, T(S_TMR_RUN_LOOP), 1);
    for (int k = 0; k < kOvFontCount; ++k) ComboAdd(dlg, SD_T_FONT, ComboLabel(0, kOvFontSizes[k]).c_str(), kOvFontSizes[k]);
    ComboAdd(dlg, SD_T_MPOS, T(S_TMR_POS_FOLLOW), 0);   // 下方
    ComboAdd(dlg, SD_T_MPOS, T(S_TMR_POS_RIGHT), 1);    // 右方
    ComboAdd(dlg, SD_T_MPOS, T(S_TMR_POS_CUSTOM), 2);   // 自訂螢幕位置
    {   // 訊息字型：列出系統上所有的字型 (不重複，排序)
        std::set<std::wstring> faces;
        LOGFONTW lf;
        ZeroMemory(&lf, sizeof(lf));
        lf.lfCharSet = DEFAULT_CHARSET;
        HDC dc = GetDC(NULL);
        EnumFontFamiliesExW(dc, &lf, TmrFontEnumProc, (LPARAM)&faces, 0);
        ReleaseDC(NULL, dc);
        for (std::set<std::wstring>::const_iterator it = faces.begin(); it != faces.end(); ++it)
            SendDlgItemMessageW(dlg, SD_T_MFACE, CB_ADDSTRING, 0, (LPARAM)it->c_str());
    }
    for (int k = 0; k < kTmrMsgSizeCount; ++k) ComboAdd(dlg, SD_T_MSIZE, ComboLabel(0, kTmrMsgSizes[k]).c_str(), kTmrMsgSizes[k]);
    ComboAdd(dlg, SD_T_MOL, T(S_TMR_OL_NONE), 0);
    ComboAdd(dlg, SD_T_MOL, T(S_TMR_OL_THIN), 1);
    ComboAdd(dlg, SD_T_MOL, T(S_TMR_OL_THICK), 2);
    for (int k = 0; k < kOvOpacityCount; ++k) ComboAdd(dlg, SD_T_MOPA, ComboLabel(1, kOvOpacities[k]).c_str(), kOvOpacities[k]);
    c->voices.clear();
    TmrEnumVoices(c->voices);
    for (int set = 0; set < 2; ++set) {   // 結束音效 / 預先提醒音效：發音人、語速 (-2 ~ 5，用文字表示)、音量
        ComboAdd(dlg, TSND(set, 5), T(S_TMR_VOICE_DEF), 0);
        for (size_t k = 0; k < c->voices.size(); ++k) ComboAdd(dlg, TSND(set, 5), c->voices[k].second.c_str(), (int)k + 1);
        for (int v = -2; v <= 5; ++v) ComboAdd(dlg, TSND(set, 6), T(kTmrRateText[v + 2]), v);
        for (int v = 100; v >= 10; v -= 10) ComboAdd(dlg, TSND(set, 7), ComboLabel(1, v).c_str(), v);
        SendDlgItemMessageW(dlg, TSND(set, 1), EM_LIMITTEXT, 1000, 0);
        SendDlgItemMessageW(dlg, TSND(set, 4), EM_LIMITTEXT, 200, 0);
    }
    for (int k = 0; k < 5; ++k) {   // 預設時間按鈕 (時間由設定檔的 TimerPresets 決定)
        HWND b = GetDlgItem(dlg, SD_T_PRE0 + k);
        if (k < (int)g_tmrPresetSec.size()) SetWindowTextW(b, TmrFmtPreset(g_tmrPresetSec[(size_t)k]).c_str());
        else ShowWindow(b, SW_HIDE);
    }
    SendDlgItemMessageW(dlg, SD_T_NAME, EM_LIMITTEXT, 40, 0);
    SendDlgItemMessageW(dlg, SD_T_H, EM_LIMITTEXT, 3, 0);
    SendDlgItemMessageW(dlg, SD_T_M, EM_LIMITTEXT, 2, 0);
    SendDlgItemMessageW(dlg, SD_T_S, EM_LIMITTEXT, 2, 0);
    SendDlgItemMessageW(dlg, SD_T_REPEAT, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_T_PRESEC, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_T_PREFLASH, EM_LIMITTEXT, 4, 0);
    for (int v = 0; v < 24; ++v) {   // 鬧鐘時間：時 (0 ~ 23)、分、秒 (0 ~ 59) 都是下拉式選單
        wchar_t tb2[8];
        wsprintfW(tb2, L"%02d", v);
        ComboAdd(dlg, SD_T_AH, tb2, v);
    }
    for (int v = 0; v < 60; ++v) {
        wchar_t tb2[8];
        wsprintfW(tb2, L"%02d", v);
        ComboAdd(dlg, SD_T_AM, tb2, v);
        ComboAdd(dlg, SD_T_AS, tb2, v);
    }
    for (int v = 0; v <= 100; v += 10) ComboAdd(dlg, SD_T_BGOP, ComboLabel(1, v).c_str(), v);   // 背景透明度 0% ~ 100%
    ComboAdd(dlg, SD_T_AREP, T(S_TMR_ALARM_ONCE), 0);
    ComboAdd(dlg, SD_T_AREP, T(S_TMR_ALARM_WEEK), 1);
    for (int k = 0; k < 7; ++k) SetWindowTextW(GetDlgItem(dlg, SD_T_AD0 + k), T(S_TMR_DAY0 + k));
    SendDlgItemMessageW(dlg, SD_T_PMSG, EM_LIMITTEXT, 200, 0);
    SendDlgItemMessageW(dlg, SD_T_MSG, EM_LIMITTEXT, 200, 0);
    SendDlgItemMessageW(dlg, SD_T_MDUR, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_T_MTEXT, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_T_MOLC, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_T_MBG, EM_LIMITTEXT, 7, 0);
    TmrPageLoad(dlg, c);
}

// 從計時器視窗的設定按鈕開啟時，選取該計時器
static void TmrConsumeSelReq(HWND dlg, SetCtx* c) {
    if (g_tmrSelReq < 0) return;
    c->tmrSel = std::max(0, std::min(g_tmrCount - 1, g_tmrSelReq));
    g_tmrSelReq = -1;
    TmrPageLoad(dlg, c);
}

static void ImgNotifyDlg(int idx) {
    if (g_setDlg) PostMessageW(g_setDlg, WM_SD_IMGCHANGED, (WPARAM)idx, 0);
}

// 記錄區塊正在被使用者操作 (選取文字 / 捲動) 時不更新內容
static bool AboutLogBusy(HWND ed) {
    DWORD selStart = 0, selEnd = 0;
    SendMessageW(ed, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
    if (GetFocus() == ed && selStart != selEnd) return true;
    SCROLLINFO si;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_POS;
    if (GetScrollInfo(ed, SB_VERT, &si) && si.nPos != 0) return true;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_POS;
    if (GetScrollInfo(ed, SB_HORZ, &si) && si.nPos != 0) return true;
    return false;
}

static void UpdateAboutLog(HWND dlg, SetCtx* c) {
    if (!c || c->paused) return;
    HWND ed = GetDlgItem(dlg, AB_LOG);
    if (AboutLogBusy(ed)) return;
    std::wstring txt = BuildDebugText();
    if (txt != c->lastLog) {
        c->lastLog = txt;
        SetWindowTextW(ed, txt.c_str());
    }
}

// 切換頁面：只顯示該頁的控制項。效能監控頁開啟期間監控畫面固定顯示 (預覽)；
// 診斷記錄只在「關於」頁顯示期間收集 (不寫入檔案)。
// ---------------------------------------------------------------------------
//  畫面鏡像頁：所有項目都先存在暫存值 (g_mirPend)，按「確定 / 套用」才生效並寫入 ini；按「取消」全部捨棄
// ---------------------------------------------------------------------------
static MirCfg& MirPG(SetCtx* c) {
    c->mirSel = std::max(0, std::min(g_mirPendCount - 1, c->mirSel));
    return g_mirPend[c->mirSel];
}

static std::wstring MirComboSelText(HWND dlg, int id) {
    LRESULT sel = SendDlgItemMessageW(dlg, id, CB_GETCURSEL, 0, 0);
    wchar_t b[64];
    b[0] = 0;
    if (sel >= 0) SendDlgItemMessageW(dlg, id, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)b);
    return b;
}

static void MirPageFillSel(HWND dlg, SetCtx* c) {
    c->mirSel = std::max(0, std::min(g_mirPendCount - 1, c->mirSel));
    HWND cb = GetDlgItem(dlg, SD_R_SEL);
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    for (int k = 0; k < g_mirPendCount; ++k) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUPN), k + 1);
        std::wstring s = b;
        if (!g_mirPend[k].name.empty()) {
            s += L" - ";
            s += g_mirPend[k].name;
        }
        ComboAdd(dlg, SD_R_SEL, s.c_str(), k);
    }
    SendMessageW(cb, CB_SETCURSEL, (WPARAM)c->mirSel, 0);
}

static void MirPageLoadInfo(HWND dlg, SetCtx* c) {
    const MirCfg& g = MirPG(c);
    int dw, dh;
    MirDestSize(g.sw, g.sh, g.zoom100, &dw, &dh);
    wchar_t b[300];
    wsprintfW(b, T(S_MIR_INFO_FMT), dw, dh);
    std::wstring s = b;
    if (g.scaleMode == 1) {
        s += L"\n";
        if (g.refW > 0 && g.refH > 0) {
            wsprintfW(b, T(S_MIR_REF_FMT), g.refW, g.refH);
            s += b;
        } else {
            s += T(S_MIR_REF_NONE);
        }
    }
    if (g_mirExcl) {
        s += L"\n";
        s += T(S_MIR_EXCL_STATUS);
    }
    if (g.scaleMode != 1) s += L"\n ";   // 固定像素模式補一個空行：行數與「依比例」相同，切換時版面不跳動
    ImgSetEditText(dlg, SD_R_INFO, s);
    NoteFitLayout(dlg);
}

static void MirPageLoad(HWND dlg, SetCtx* c, bool refillSel = true) {
    const MirCfg& g = MirPG(c);
    DlgSetChecked(dlg, SD_R_MASTER, g_mirPendMaster);
    if (refillSel) MirPageFillSel(dlg, c);   // 組別清單：只有組別增減 / 改名 / 換組時才需要重建
    EnableWindow(GetDlgItem(dlg, SD_R_ADD), g_mirPendCount < kMirGroups);   // 新增 / 刪除：有上限、至少保留 1 組
    EnableWindow(GetDlgItem(dlg, SD_R_DEL), g_mirPendCount > 1);
    DlgSetChecked(dlg, SD_R_ENABLE, g.enabled);
    ImgSetEditText(dlg, SD_R_NAME, g.name);
    ImgSetEditInt(dlg, SD_R_SX, g.sx, false);
    ImgSetEditInt(dlg, SD_R_SY, g.sy, false);
    ImgSetEditInt(dlg, SD_R_SW, g.sw, false);
    ImgSetEditInt(dlg, SD_R_SH, g.sh, false);
    ComboSelectValue(dlg, SD_R_SCALEMODE, g.scaleMode, L"?");
    ImgSetEditInt(dlg, SD_R_DX, g.dx, true);
    ImgSetEditInt(dlg, SD_R_DY, g.dy, true);
    ImgSetEditText(dlg, SD_R_ZOOM, MirZoomText(g.zoom100) + L"x");
    ComboSelectValue(dlg, SD_R_ALGO, g.smooth, L"?");
    wchar_t ob[32];
    wsprintfW(ob, L"%d%%", g.opacity);
    ComboSelectValue(dlg, SD_R_OPACITY, g.opacity, ob);
    DlgSetChecked(dlg, SD_R_TOPMOST, g.topmost);
    DlgSetChecked(dlg, SD_R_THROUGH, g.through);
    DlgSetChecked(dlg, SD_R_BORDER, g.border);
    wsprintfW(ob, L"%d fps", g.fps);
    ImgSetEditText(dlg, SD_R_FPS, ob);
    DlgSetChecked(dlg, SD_R_ONLYCHG, g.onlyChanged);
    MirPageLoadInfo(dlg, c);
}

// 輸入欄位的內容寫入暫存值；格式不對的欄位還原成目前的值。修改來源座標時，比例基準改成目前遊戲客戶區的大小 (輸入的座標就是以它為準)
static void MirPageApplyEdits(HWND dlg, SetCtx* c) {
    MirCfg& g = MirPG(c);
    wchar_t buf[64];
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_R_NAME, buf, 41);
    bool nameChanged = (g.name != buf);
    g.name = buf;
    BOOL ok = FALSE;
    bool srcChanged = false;
    auto num = [&](int id, int* v, int lo, int hi, bool sg, bool isSrc) {
        UINT u = GetDlgItemInt(dlg, id, &ok, sg ? TRUE : FALSE);
        if (!ok) return;
        int n = std::max(lo, std::min(hi, (int)u));
        if (n != *v) {
            *v = n;
            if (isSrc) srcChanged = true;
        }
    };
    num(SD_R_SX, &g.sx, 0, 100000, false, true);
    num(SD_R_SY, &g.sy, 0, 100000, false, true);
    num(SD_R_SW, &g.sw, 1, 7680, false, true);
    num(SD_R_SH, &g.sh, 1, 7680, false, true);
    num(SD_R_DX, &g.dx, -100000, 100000, true, false);
    num(SD_R_DY, &g.dy, -100000, 100000, true, false);
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_R_ZOOM, buf, 32);
    g.zoom100 = MirParseZoom(buf, g.zoom100);
    buf[0] = 0;
    GetDlgItemTextW(dlg, SD_R_FPS, buf, 32);
    {
        int f = _wtoi(buf);
        if (f >= 1) g.fps = std::min(60, f);
    }
    if (srcChanged) {
        HWND gh = MirGameWindow();
        POINT org;
        int cw = 0, ch = 0;
        if (gh && !IsIconic(gh) && MirClient(gh, &org, &cw, &ch)) {
            g.refW = cw;
            g.refH = ch;
        }
    }
    MirPageLoad(dlg, c, nameChanged);   // 顯示修正後的實際數值 (組別清單只有改名時才重建)
}

static bool MirPageCommand(HWND dlg, SetCtx* c, int id, int code) {
    if (id < SD_R_MASTER || id > SD_R_INFO) return false;
    if (id == SD_R_INFO) return true;
    bool click = (code == BN_CLICKED);
    bool sel = (code == CBN_SELCHANGE);
    MirCfg& g = MirPG(c);
    switch (id) {
    case SD_R_MASTER:
        if (click) g_mirPendMaster = DlgChecked(dlg, id);
        break;
    case SD_R_ADD:
        if (click) {
            MirPageApplyEdits(dlg, c);
            if (g_mirPendCount < kMirGroups) {
                MirSetDefaults(g_mirPend[g_mirPendCount]);
                c->mirSel = g_mirPendCount;
                ++g_mirPendCount;
                MirPageLoad(dlg, c);
            }
        }
        break;
    case SD_R_DEL:
        if (click && g_mirPendCount > 1) {
            int i = c->mirSel;
            wchar_t lb[64];
            wsprintfW(lb, T(S_IMG_GROUPN), i + 1);
            std::wstring label = lb;
            if (!g.name.empty()) label += L" - " + g.name;
            wchar_t mb[512];
            wsprintfW(mb, T(S_GRP_DEL_CONFIRM), label.c_str());
            if (MessageBoxW(dlg, mb, L"Mabinogi Client Manager", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                for (int k = i; k < g_mirPendCount - 1; ++k) g_mirPend[k] = g_mirPend[k + 1];
                --g_mirPendCount;
                MirSetDefaults(g_mirPend[g_mirPendCount]);
                c->mirSel = std::min(i, g_mirPendCount - 1);
                MirPageLoad(dlg, c);
            }
        }
        break;
    case SD_R_SEL:
        if (sel) {
            int ns = ComboValue(dlg, id, c->mirSel);   // 先讀取新選的組別 (套用輸入時會重新載入此頁，下拉選單會被重設回舊的選擇)
            MirPageApplyEdits(dlg, c);   // 再套用上一組還沒套用的輸入
            c->mirSel = std::max(0, std::min(g_mirPendCount - 1, ns));
            MirPageLoad(dlg, c);
        }
        break;
    case SD_R_ENABLE:
        if (click) g.enabled = DlgChecked(dlg, id);
        break;
    case SD_R_SCALEMODE:
        if (sel) {
            g.scaleMode = ComboValue(dlg, id, g.scaleMode) == 1 ? 1 : 0;
            if (g.scaleMode == 1 && g.refW <= 0) {   // 還沒有基準：用目前遊戲客戶區的大小
                HWND gh = MirGameWindow();
                POINT org;
                int cw = 0, ch = 0;
                if (gh && !IsIconic(gh) && MirClient(gh, &org, &cw, &ch)) {
                    g.refW = cw;
                    g.refH = ch;
                }
            }
            MirPageLoadInfo(dlg, c);
        }
        break;
    case SD_R_EDIT:
        if (click) {
            MirPageApplyEdits(dlg, c);
            if (MirEditBegin(MirPG(c), c->mirSel)) ShowWindow(dlg, SW_HIDE);   // 編輯期間先隱藏設定視窗
        }
        break;
    case SD_R_ALGO:
        if (sel) g.smooth = ComboValue(dlg, id, g.smooth) == 1 ? 1 : 0;
        break;
    case SD_R_OPACITY:
        if (sel) g.opacity = std::max(5, std::min(100, ComboValue(dlg, id, g.opacity)));
        break;
    case SD_R_TOPMOST:
        if (click) g.topmost = DlgChecked(dlg, id);
        break;
    case SD_R_THROUGH:
        if (click) g.through = DlgChecked(dlg, id);
        break;
    case SD_R_BORDER:
        if (click) g.border = DlgChecked(dlg, id);
        break;
    case SD_R_ONLYCHG:
        if (click) g.onlyChanged = DlgChecked(dlg, id);
        break;
    case SD_R_ZOOM:
        if (sel) {
            g.zoom100 = MirParseZoom(MirComboSelText(dlg, id).c_str(), g.zoom100);
            MirPageLoadInfo(dlg, c);
        } else if (code == CBN_KILLFOCUS) {
            MirPageApplyEdits(dlg, c);
        }
        break;
    case SD_R_FPS:
        if (sel) {
            int f = _wtoi(MirComboSelText(dlg, id).c_str());
            if (f >= 1) g.fps = std::min(60, f);
        } else if (code == CBN_KILLFOCUS) {
            MirPageApplyEdits(dlg, c);
        }
        break;
    default:   // 輸入欄位：離開欄位時套用
        if (code == EN_KILLFOCUS) MirPageApplyEdits(dlg, c);
        break;
    }
    return true;
}

// 編輯模式結束：儲存座標時寫入暫存值，再把設定視窗顯示回來
static void MirPageEditDone(HWND dlg, SetCtx* c, bool saved) {
    if (saved && g_mirEdResultGroup >= 0 && g_mirEdResultGroup < g_mirPendCount) {
        MirCfg& g = g_mirPend[g_mirEdResultGroup];
        g.sx = g_mirEdResult.sx;
        g.sy = g_mirEdResult.sy;
        g.sw = g_mirEdResult.sw;
        g.sh = g_mirEdResult.sh;
        g.refW = g_mirEdResult.refW;
        g.refH = g_mirEdResult.refH;
        g.dx = g_mirEdResult.dx;
        g.dy = g_mirEdResult.dy;
    }
    MirPageLoad(dlg, c);
    ShowWindow(dlg, SW_SHOW);
    SetForegroundWindow(dlg);
}

// 目前暫存值和已生效的設定是否不同
static bool MirPendDiffers() {
    if (g_mirPendMaster != g_mirMaster || g_mirPendCount != g_mirCount) return true;
    for (int i = 0; i < g_mirCount; ++i) {
        if (!MirCfgEqual(g_mirPend[i], g_mir[i])) return true;
    }
    return false;
}

// 「確定 / 套用」：暫存值生效並寫入 ini
static void MirCommit() {
    if (!MirPendDiffers()) return;
    g_mirMaster = g_mirPendMaster;
    g_mirCount = g_mirPendCount;
    for (int i = 0; i < kMirGroups; ++i) g_mir[i] = g_mirPend[i];
    MirSaveAll();
    MirSync();
}

static void MirPageInit(HWND dlg, SetCtx* c) {
    if (!c->keep) {   // 開啟視窗時，暫存值 = 目前生效的設定
        g_mirPendMaster = g_mirMaster;
        g_mirPendCount = g_mirCount;
        for (int i = 0; i < kMirGroups; ++i) g_mirPend[i] = g_mir[i];
        c->mirSel = 0;
    }
    ComboAdd(dlg, SD_R_SCALEMODE, T(S_MIR_SM_FIXED), 0);
    ComboAdd(dlg, SD_R_SCALEMODE, T(S_MIR_SM_PROP), 1);
    ComboAdd(dlg, SD_R_ALGO, T(S_MAG_ALGO_NN), 0);
    ComboAdd(dlg, SD_R_ALGO, T(S_MAG_ALGO_SMOOTH), 1);
    for (int k = 0; k < kMirOpacityPresetCount; ++k) {
        wchar_t b[16];
        wsprintfW(b, L"%d%%", kMirOpacityPresets[k]);
        ComboAdd(dlg, SD_R_OPACITY, b, kMirOpacityPresets[k]);
    }
    for (int k = 0; k < kMirZoomPresetCount; ++k) SendDlgItemMessageW(dlg, SD_R_ZOOM, CB_ADDSTRING, 0, (LPARAM)(MirZoomText(kMirZoomPresets[k]) + L"x").c_str());
    for (int k = 0; k < kMirFpsPresetCount; ++k) {
        wchar_t b[24];
        wsprintfW(b, L"%d fps", kMirFpsPresets[k]);
        SendDlgItemMessageW(dlg, SD_R_FPS, CB_ADDSTRING, 0, (LPARAM)b);
    }
    SendDlgItemMessageW(dlg, SD_R_NAME, EM_LIMITTEXT, 40, 0);
    SendDlgItemMessageW(dlg, SD_R_SX, EM_LIMITTEXT, 6, 0);
    SendDlgItemMessageW(dlg, SD_R_SY, EM_LIMITTEXT, 6, 0);
    SendDlgItemMessageW(dlg, SD_R_SW, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_R_SH, EM_LIMITTEXT, 4, 0);
    SendDlgItemMessageW(dlg, SD_R_DX, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_R_DY, EM_LIMITTEXT, 7, 0);
    SendDlgItemMessageW(dlg, SD_R_ZOOM, CB_LIMITTEXT, 8, 0);
    SendDlgItemMessageW(dlg, SD_R_FPS, CB_LIMITTEXT, 8, 0);
    MirPageLoad(dlg, c);
}

static void SelectPage(HWND dlg, SetCtx* c, int page) {
    if (page < 0 || page >= SP_COUNT) page = 0;
    c->page = page;
    SendDlgItemMessageW(dlg, SD_NAV, LB_SETCURSEL, (WPARAM)(page == SP_MKX ? SP_MK : page), 0);   // 進階頁沒有自己的分類項目：維持「滑鼠鍵」反白
    for (size_t i = 0; i < c->pageOf.size(); ++i) {
        int pg = c->pageOf[i].second;
        if (pg < 0) continue;
        bool show = (pg >= 1000) ? TmrPgVisible(c, c->pageOf[i].first, pg, page) : (pg == page);   // 1000 + n = 倒數/計時器頁的第 n 個標籤頁，1100 + n = 第 n 個標籤頁且只在倒數模式顯示
        HWND h = GetDlgItem(dlg, c->pageOf[i].first);
        if (h) ShowWindow(h, show ? SW_SHOWNA : SW_HIDE);
    }
    if (page == SP_IMG) ImgPageApplySource(dlg, c);   // 圖片 / 文字便利貼專用的欄位依來源顯示
    bool mon = (page == SP_MON), about = (page == SP_ABOUT);
    if (mon != g_monPreview) {
        g_monPreview = mon;
        OverlayRefresh();
    }
    if (about != g_ovDebug) {
        g_ovDebug = about;
        if (about) {
            ClearDebugText();
            if (g_monWake) SetEvent(g_monWake);
            UpdateAboutLog(dlg, c);
        }
    }
    NoteFitLayout(dlg);   // 分頁框與說明框依目前顯示的內容排版
}

// 效能監控頁：以目前的監控設定初始化控制項
static void MonPageInit(HWND dlg, SetCtx* c) {
    const OvSettings& s = c->monBase;
    DlgSetChecked(dlg, MD_CPU, s.cpu);
    DlgSetChecked(dlg, MD_CPU_PCT, s.cpuPct);
    DlgSetChecked(dlg, MD_CPU_ACT, s.cpuGhz);
    DlgSetChecked(dlg, MD_RAM, s.ram);
    DlgSetChecked(dlg, MD_RAM_PCT, s.ramPct);
    DlgSetChecked(dlg, MD_RAM_ACT, s.ramMb);
    DlgSetChecked(dlg, MD_GPU, s.gpu);
    DlgSetChecked(dlg, MD_VRAM, s.vram);
    DlgSetChecked(dlg, MD_VRAM_PCT, s.vramPct);
    DlgSetChecked(dlg, MD_VRAM_ACT, s.vramMb);
    DlgSetChecked(dlg, MD_FPS, s.fps);
    DlgSetChecked(dlg, MD_ENABLE, s.enabled);
    DlgSetChecked(dlg, MD_LAT, s.latency);
    DlgSetChecked(dlg, MD_LOCKNOBG, s.lockNoBg);
    DlgSetChecked(dlg, MD_FGONLY, s.fgOnly);
    DlgSetChecked(dlg, MD_LOCK, s.locked);
    ComboAdd(dlg, MD_LAYOUT, T(S_MON_VERT), 0);
    ComboAdd(dlg, MD_LAYOUT, T(S_MON_HORZ), 1);
    SendDlgItemMessageW(dlg, MD_LAYOUT, CB_SETCURSEL, (WPARAM)(s.layout == 1 ? 1 : 0), 0);
    SetDlgItemTextW(dlg, MD_SEP, s.separator.c_str());
    SendDlgItemMessageW(dlg, MD_SEP, EM_LIMITTEXT, 12, 0);
    EnableWindow(GetDlgItem(dlg, MD_SEP), s.layout == 1);   // 分隔文字只有橫式用得到
    ComboAdd(dlg, MD_LIMSTYLE, T(S_MON_LS_TEXT), 0);
    ComboAdd(dlg, MD_LIMSTYLE, T(S_MON_LS_SOLID), 1);
    ComboAdd(dlg, MD_LIMSTYLE, T(S_MON_LS_HOLLOW), 2);
    SendDlgItemMessageW(dlg, MD_LIMSTYLE, CB_SETCURSEL, (WPARAM)((s.limitStyle >= 0 && s.limitStyle <= 2) ? s.limitStyle : 0), 0);
    ComboAdd(dlg, MD_METHOD, T(S_METHOD_CYC), 0);
    ComboAdd(dlg, MD_METHOD, T(S_METHOD_TIME), 1);
    ComboAdd(dlg, MD_METHOD, T(S_METHOD_EST), 2);
    SendDlgItemMessageW(dlg, MD_METHOD, CB_SETCURSEL, (WPARAM)((s.cpuMethod >= 0 && s.cpuMethod <= 2) ? s.cpuMethod : 0), 0);
    ComboAdd(dlg, MD_LATMETHOD, T(S_LAT_SAMPLE), 0);
    ComboAdd(dlg, MD_LATMETHOD, T(S_LAT_SMOOTH), 1);
    SendDlgItemMessageW(dlg, MD_LATMETHOD, CB_SETCURSEL, (WPARAM)(s.latMethod == 1 ? 1 : 0), 0);
    for (size_t i = 0; i < s.order.size(); ++i) {
        LRESULT idx = SendDlgItemMessageW(dlg, MD_ORDER, LB_ADDSTRING, 0, (LPARAM)kOvItemNames[s.order[i]]);
        SendDlgItemMessageW(dlg, MD_ORDER, LB_SETITEMDATA, (WPARAM)idx, (LPARAM)s.order[i]);
    }
    MakeDragList(GetDlgItem(dlg, MD_ORDER));   // 可用滑鼠拖曳調整顯示順序
    ComboFill(dlg, MD_INTERVAL, kOvIntervals, kOvIntervalCount, s.intervalMs, 2);
    ComboFill(dlg, MD_FONT, kOvFontSizes, kOvFontCount, s.fontSize, 0);
    ComboFill(dlg, MD_OPACITY, kOvOpacities, kOvOpacityCount, s.opacity, 1);
    SetDlgItemTextW(dlg, MD_TEXTCOLOR, Hex6(s.textColor).c_str());
    SetDlgItemTextW(dlg, MD_OUTLINE, Hex6(s.outlineColor).c_str());
    SetDlgItemTextW(dlg, MD_BGCOLOR, Hex6(s.bgColor).c_str());
    static const int editIds[3] = { MD_TEXTCOLOR, MD_OUTLINE, MD_BGCOLOR };
    for (int i = 0; i < 3; ++i) {
        SendDlgItemMessageW(dlg, editIds[i], EM_LIMITTEXT, 7, 0);
        UpdateSwatch(dlg, c, i);
    }
}

// 設定視窗的下拉式選單不顯示焦點框 (反白的選取項目外面的虛線框)：永遠維持「隱藏焦點框」的狀態，不會因為按了鍵盤而重新出現
static WNDPROC g_cmbOldProc = NULL;
static LRESULT CALLBACK NoFocusComboProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_UPDATEUISTATE) {
        WORD act = LOWORD(wp), fl = HIWORD(wp);
        if (act == UIS_CLEAR) fl &= (WORD)~UISF_HIDEFOCUS;
        else if (act == UIS_INITIALIZE) {
            act = UIS_SET;
            fl = UISF_HIDEFOCUS;
        } else fl |= UISF_HIDEFOCUS;
        if (act == UIS_CLEAR && fl == 0) return 0;
        wp = MAKEWPARAM(act, fl);
    }
    return CallWindowProcW(g_cmbOldProc, h, msg, wp, lp);
}

static BOOL CALLBACK HideComboFocusEnum(HWND h, LPARAM) {
    wchar_t cls[32];
    if (GetClassNameW(h, cls, 32) && lstrcmpiW(cls, L"ComboBox") == 0) {
        WNDPROC cur = (WNDPROC)GetWindowLongPtrW(h, GWLP_WNDPROC);
        if (cur != NoFocusComboProc) {
            if (!g_cmbOldProc) g_cmbOldProc = cur;
            SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)NoFocusComboProc);
        }
        SendMessageW(h, WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
    }
    return TRUE;
}

static void SetupSettingsDlg(HWND dlg, SetCtx* c) {
    EnumChildWindows(dlg, HideComboFocusEnum, 0);
    // 左側選單
    static const int navText[SP_COUNT] = { S_CAT_WINDOW, S_CAT_PRIO, S_CAT_CPU, S_M_MON, S_M_IMG, S_M_TMR, S_M_MAG, S_M_MK, S_M_MIR, S_M_DYE, S_CAT_OTHER, S_ABOUT_TITLE, S_M_MKX };
    for (int i = 0; i < kSpNavCount; ++i) SendDlgItemMessageW(dlg, SD_NAV, LB_ADDSTRING, 0, (LPARAM)T(navText[i]));
    // 遊戲視窗
    ComboAdd(dlg, SD_W_LOCKSTYLE, T(S_LOCKSTYLE_0), 0);
    ComboAdd(dlg, SD_W_LOCKSTYLE, T(S_LOCKSTYLE_1), 1);
    SendDlgItemMessageW(dlg, SD_W_MARGIN, EM_LIMITTEXT, 3, 0);
    // 染色小幫手：可選的按鍵
    {
        std::vector<int> vks = { VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_INSERT, VK_DELETE, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT };
        for (int v = VK_F1; v <= VK_F12; ++v) vks.push_back(v);
        for (int v = 'A'; v <= 'Z'; ++v) vks.push_back(v);
        for (int v = '0'; v <= '9'; ++v) vks.push_back(v);
        static const int sym[] = { VK_OEM_3, VK_OEM_MINUS, VK_OEM_PLUS, VK_OEM_4, VK_OEM_6, VK_OEM_5, VK_OEM_1, VK_OEM_7, VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2 };
        for (size_t k = 0; k < sizeof(sym) / sizeof(sym[0]); ++k) vks.push_back(sym[k]);
        for (int v = VK_NUMPAD0; v <= VK_NUMPAD9; ++v) vks.push_back(v);
        static const int pad[] = { VK_MULTIPLY, VK_ADD, VK_SUBTRACT, VK_DECIMAL, VK_DIVIDE };
        for (size_t k = 0; k < sizeof(pad) / sizeof(pad[0]); ++k) vks.push_back(pad[k]);
        vks.push_back(VK_PAUSE);
        vks.push_back(VK_SCROLL);
        ComboAdd(dlg, SD_D_MOVE, L"SetCursorPos", 0);
        ComboAdd(dlg, SD_D_MOVE, L"SendInput", 1);
        for (int i = 0; i < 4; ++i)
            for (size_t k = 0; k < vks.size(); ++k) ComboAdd(dlg, SD_D_KEY0 + i, DyeKeyName(vks[k]).c_str(), vks[k]);
    }
    // 優先權 / 親和性 (由高到低)
    for (int lv = 6; lv >= 1; --lv) {
        ComboAdd(dlg, SD_P_CPU, PrioName(lv), lv);
        ComboAdd(dlg, SD_P_GPU, PrioName(lv), lv);
    }
    for (int lv = 4; lv >= 1; --lv) ComboAdd(dlg, SD_P_IO, IoName(lv), lv);
    {
        HWND lv = GetDlgItem(dlg, SD_P_AFF);
        ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
        RECT rc;
        GetClientRect(lv, &rc);
        LVCOLUMNW col;
        ZeroMemory(&col, sizeof(col));
        col.mask = LVCF_WIDTH;
        col.cx = std::max<int>(50, (int)rc.right - GetSystemMetrics(SM_CXVSCROLL) - 4);
        SendMessageW(lv, LVM_INSERTCOLUMNW, 0, (LPARAM)&col);
        int row = 0;
        for (int i = 0; i < g_coreCount && i < 64; ++i) {
            if (!((g_maskAll >> i) & 1)) continue;
            wchar_t label[200];
            std::wstring ct = CoreTypeText(i);
            wsprintfW(label, T(S_CORE_ITEM), i, ct.c_str());
            LVITEMW it;
            ZeroMemory(&it, sizeof(it));
            it.mask = LVIF_TEXT | LVIF_PARAM;
            it.iItem = row;
            it.pszText = label;
            it.lParam = i;
            SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it);
            ++row;
        }
    }
    // CPU 限制
    ComboAdd(dlg, SD_C_COND, T(S_C_ALWAYS), 1);
    ComboAdd(dlg, SD_C_COND, T(S_C_MIN), 2);
    ComboAdd(dlg, SD_C_COND, T(S_C_BG), 3);
    for (int i = 0; i < kRatioCount; ++i) ComboAdd(dlg, SD_C_RATIO, ComboLabel(1, kRatios[i]).c_str(), kRatios[i]);
    // 其他
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_SETTINGS), 0);
    ComboAdd(dlg, SD_O_DBL, T(S_M_TOGGLE), 1);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_TASKBAR), 2);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_CPU), 3);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MON), 4);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_IMG), 5);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_TMR), 6);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MAG), 7);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MK), 8);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_MIR), 9);
    ComboAdd(dlg, SD_O_DBL, T(S_DBL_DYE), 10);
    ComboAdd(dlg, SD_O_LANG, T(S_L_AUTO), UL_AUTO);
    for (int l = UL_ZHTW; l <= UL_KO; ++l) ComboAdd(dlg, SD_O_LANG, LangLabel(l), l);
    LoadSetVals(dlg, c->base);
    MonPageInit(dlg, c);
    ImgPageInit(dlg, c);
    TmrPageInit(dlg, c);
    TmrConsumeSelReq(dlg, c);
    MagPageInit(dlg, c);
    MkPageInit(dlg);
    MkxPageInit(dlg);
    MirPageInit(dlg, c);
    // 關於：診斷記錄用等寬字型、連結用底線字型
    c->font = CreateFontW(-MulDiv(9, OverlayDpi(), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    if (c->font) SendDlgItemMessageW(dlg, AB_LOG, WM_SETFONT, (WPARAM)c->font, TRUE);
    {
        HFONT base = (HFONT)SendMessageW(dlg, WM_GETFONT, 0, 0);
        LOGFONTW lf;
        if (base && GetObjectW(base, sizeof(lf), &lf)) {
            lf.lfUnderline = TRUE;
            c->linkFont = CreateFontIndirectW(&lf);
            if (c->linkFont) SendDlgItemMessageW(dlg, AB_LINK, WM_SETFONT, (WPARAM)c->linkFont, TRUE);
        }
    }
    SetTimer(dlg, 1, 1000, NULL);   // 診斷記錄每秒更新一次 (只在「關於」頁)
    SelectPage(dlg, c, c->page);
    SetFocus(GetDlgItem(dlg, SD_NAV));
}

// 設定視窗的工作列按鈕右下角的小圖示：白色齒輪 + 1 px 深色描邊 (16 px，依 DPI 放大)
static HICON MakeGearIcon(int sz) {
    if (!ImgEnsureGdip()) return NULL;
    Gdiplus::Bitmap bmp(sz, sz, PixelFormat32bppARGB);
    Gdiplus::Graphics gfx(&bmp);
    gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
    float fs = (float)sz, c = fs / 2.0f;
    const int teeth = 8;
    const float pi = 3.14159265359f, pi2 = 6.28318530718f;
    float ro = fs * 0.46f, ri = fs * 0.35f, step = pi2 / (float)teeth;   // 齒短而寬、角是圓的；外圍留 0.5 px 給描邊
    std::vector<Gdiplus::PointF> pts;
    const int samples = 16;   // 每個齒取樣的點數
    for (int k = 0; k < teeth; ++k) {
        for (int j = 0; j < samples; ++j) {
            // 以齒中心為 0，d = 與齒中心的角度距離 (單位：一個齒的週期)，範圍 -0.5 ~ 0.5
            float d = ((float)j + 0.5f) / (float)samples - 0.5f;
            float ad = std::fabs(d);
            float r;
            if (ad <= 0.22f) r = ro;                      // 齒頂 (平的)
            else if (ad >= 0.36f) r = ri;                 // 齒根
            else {                                        // 圓滑的過渡，齒的角不會尖
                float t = (ad - 0.22f) / 0.14f;
                r = ro - (ro - ri) * (1.0f - std::cos(pi * t)) / 2.0f;
            }
            float a = ((float)k + d + 0.5f) * step;
            pts.push_back(Gdiplus::PointF(c + r * std::cos(a), c + r * std::sin(a)));
        }
    }
    Gdiplus::GraphicsPath gear;
    gear.AddPolygon(pts.data(), (INT)pts.size());
    Gdiplus::SolidBrush fg(Gdiplus::Color(255, 250, 250, 250));
    gfx.FillPath(&fg, &gear);
    Gdiplus::Pen outline(Gdiplus::Color(255, 30, 34, 40), std::max(1.0f, fs / 16.0f));   // 1 px 深色描邊 (16 px 時)
    outline.SetLineJoin(Gdiplus::LineJoinRound);
    gfx.DrawPath(&outline, &gear);
    float rh = fs * 0.17f;   // 中心圓：填滿深色
    Gdiplus::SolidBrush hole(Gdiplus::Color(255, 30, 34, 40));
    gfx.FillEllipse(&hole, c - rh, c - rh, rh * 2.0f, rh * 2.0f);
    HICON h = NULL;
    bmp.GetHICON(&h);
    return h;
}

static int g_gearTries = 0;   // 開啟設定視窗後，每 250 ms 重新套用一次齒輪 (最多 12 次)，確保工作列按鈕建立後一定設定得到

static void SettingsApplyGearBadge(HWND dlg) {
    if (!g_tbl3) {
        ITaskbarList3* tl = NULL;
        if (FAILED(CoCreateInstance(__uuidof(TaskbarList), NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl))) || !tl) return;
        if (FAILED(tl->HrInit())) {
            tl->Release();
            return;
        }
        g_tbl3 = tl;
    }
    if (!g_gearIcon) g_gearIcon = MakeGearIcon(std::max(16, MulDiv(16, OverlayDpi(), 96)));
    if (!g_gearIcon) return;
    wchar_t title[64];
    title[0] = 0;
    GetWindowTextW(dlg, title, 64);
    g_tbl3->SetOverlayIcon(dlg, g_gearIcon, title);
}

// 以新語言重新建立設定視窗 (保留位置、目前頁面、選擇的組別與尚未套用的內容)
static void SettingsReopen(HWND dlg, SetCtx* c) {
    RECT r;
    if (!IsIconic(dlg) && GetWindowRect(dlg, &r)) {
        c->pos.x = r.left;
        c->pos.y = r.top;
        c->hasPos = true;
    }
    c->carry.clear();
    for (int i = 0; i < kStagedCount && i < (int)c->shown.size(); ++i) {
        std::wstring v = StagedGet(dlg, kStaged[i]);
        if (v != c->shown[i]) c->carry.push_back(std::make_pair(i, v));
    }
    c->keep = true;   // 畫面鏡像的暫存值與各頁選擇的組別一併保留
    c->reopen = true;
    EndDialog(dlg, IDRETRY);
}

static void SettingsLangChanged(HWND dlg, SetCtx* c) {
    // 開著子對話框 (選色、訊息框等) 或正在畫面上編輯時，等結束後再重新建立
    if (!IsWindowVisible(dlg) || !IsWindowEnabled(dlg)) {
        SetTimer(dlg, 3, 300, NULL);
        return;
    }
    KillTimer(dlg, 3);
    // 立即生效的頁面：先套用輸入中的內容
    ImgPageApplyEdits(dlg, c);
    TmrPageApplyEdits(dlg, c);
    MagPageApplyEdits(dlg, c);
    MkPageApplyEdits(dlg);
    MirPageApplyEdits(dlg, c);   // 輸入中的內容寫入暫存值 (尚未套用)
    SettingsReopen(dlg, c);
}

static INT_PTR CALLBACK SettingsDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    SetCtx* c = (SetCtx*)GetWindowLongPtrW(dlg, GWLP_USERDATA);
    if (g_msgTaskbarBtn && msg == g_msgTaskbarBtn) {   // 工作列按鈕建立好了：疊上齒輪圖示
        SettingsApplyGearBadge(dlg);
        return TRUE;
    }
    if (g_dragListMsg && msg == g_dragListMsg && c && lp) {
        DRAGLISTINFO* di = (DRAGLISTINFO*)lp;
        HWND lb = di->hWnd;
        int count = (int)SendMessageW(lb, LB_GETCOUNT, 0, 0);
        LRESULT res = 0;
        auto itemAt = [&](POINT pt) -> int {
            int it = LBItemFromPt(lb, pt, TRUE);
            if (it < 0) {   // 清單的空白處 = 放到最後
                POINT p = pt;
                ScreenToClient(lb, &p);
                RECT rc;
                GetClientRect(lb, &rc);
                if (PtInRect(&rc, p)) it = count;
            }
            return it;
        };
        switch (di->uNotification) {
        case DL_BEGINDRAG:
            c->dragIdx = LBItemFromPt(lb, di->ptCursor, TRUE);
            res = (c->dragIdx >= 0) ? TRUE : FALSE;
            break;
        case DL_DRAGGING: {
            int it = itemAt(di->ptCursor);
            ShowInsertLine(lb, c, it);
            res = (it >= 0) ? DL_MOVECURSOR : DL_STOPCURSOR;
            break;
        }
        case DL_DROPPED: {
            int it = itemAt(di->ptCursor);
            ShowInsertLine(lb, c, -1);
            if (it >= 0 && c->dragIdx >= 0) ListMove(lb, c->dragIdx, it);
            c->dragIdx = -1;
            break;
        }
        case DL_CANCELDRAG:
            ShowInsertLine(lb, c, -1);
            c->dragIdx = -1;
            break;
        }
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, res);
        return TRUE;
    }
    switch (msg) {
    case WM_INITDIALOG:
        c = (SetCtx*)lp;
        SetWindowLongPtrW(dlg, GWLP_USERDATA, (LONG_PTR)c);
        g_setDlg = dlg;
        g_monDlgHwnd = dlg;
        {   // 工作列 / Alt+Tab / 標題列使用程式圖示 (和通知區域圖示同一個圖示檔，依大小各載入一次，共用的圖示不需要釋放)
            HICON big = g_iconNormal;   // 大圖示 (工作列 / Alt+Tab) 和通知區域用同一張 32x32 的圖，顏色才會一致 (圖示檔裡 48 / 64 的版本顏色比較深)
            HICON smallIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
            if (!big) big = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_SHARED);
            if (!smallIcon) smallIcon = g_iconNormal;
            if (big) SendMessageW(dlg, WM_SETICON, ICON_BIG, (LPARAM)big);
            if (smallIcon) SendMessageW(dlg, WM_SETICON, ICON_SMALL, (LPARAM)smallIcon);
        }
        MirUpdateVisibility();   // 設定視窗開啟 (之後前景改變會再判斷一次)
        SetupSettingsDlg(dlg, c);
        StagedRestore(dlg, c);
        NoteLayoutInit(dlg, c);
        // 程式以系統管理員身分執行時，系統預設會擋掉 TaskbarButtonCreated 訊息 (UIPI)，要明確允許；
        // 另外在視窗顯示後的前幾秒定時重試，工作列按鈕建立前呼叫 SetOverlayIcon 不會有效果
        if (g_msgTaskbarBtn) ChangeWindowMessageFilterEx(dlg, g_msgTaskbarBtn, MSGFLT_ALLOW, NULL);
        g_gearTries = 0;
        SettingsApplyGearBadge(dlg);
        SetTimer(dlg, 2, 250, NULL);
        if (c->hasPos) SetWindowPos(dlg, NULL, c->pos.x, c->pos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        return FALSE;   // 焦點已自行設定
    case WM_SD_LANG:
        if (c) SettingsLangChanged(dlg, c);
        return TRUE;
    case WM_SD_SELPAGE:
        if (c) {
            SelectPage(dlg, c, (int)wp);
            if ((int)wp == SP_TMR) TmrConsumeSelReq(dlg, c);
        }
        return TRUE;
    case WM_SD_TMRCHANGED:
        if (c) TmrPageLoad(dlg, c);
        return TRUE;
    case WM_SD_MAGCHANGED:
        if (c) MagPageLoad(dlg, c);
        return TRUE;
    case WM_SD_MIRCHANGED:
        if (c) MirPageLoad(dlg, c);
        return TRUE;
    case WM_SD_MIREDIT:
        if (c) MirPageEditDone(dlg, c, wp != 0);
        return TRUE;
    case WM_SD_DYEEDIT:   // 染色小幫手的畫面編輯結束：儲存時把座標填回設定頁，再顯示設定視窗
        if (wp != 0) {
            for (int i = 0; i < 6; ++i) SetDlgItemInt(dlg, SD_D_GEO0 + i, (UINT)g_dyeEdResult[i], TRUE);
        }
        ShowWindow(dlg, SW_SHOW);
        SetForegroundWindow(dlg);
        return TRUE;
    case WM_SD_MKCHANGED:
        MkPageLoad(dlg);
        return TRUE;

    case WM_SD_IMGCHANGED:
        if (c) {
            int w = (int)wp;
            if (w <= -100) {   // 滑鼠點了畫面上未鎖定的圖片 / 便利貼：選擇組別切換成該組 (wp = -100 - 組別)
                int gi = -100 - w;
                if (gi >= 0 && gi < g_imgCount && gi != c->imgSel) {
                    ImgPageApplyEdits(dlg, c);
                    c->imgSel = gi;
                    ImgPageLoad(dlg, c);
                }
            } else if (w < 0) {
                ImgPageLoad(dlg, c);
            } else if (w == c->imgSel) {
                ImgPageLoadGeom(dlg, c);
            }
        }
        return TRUE;
    case WM_MEASUREITEM: {   // 左側選單：每一項的高度
        MEASUREITEMSTRUCT* mi = (MEASUREITEMSTRUCT*)lp;
        if (mi->CtlID != SD_NAV) break;
        mi->itemHeight = (UINT)MulDiv(24, OverlayDpi(), 96);
        return TRUE;
    }
    case WM_DRAWITEM: {   // 左側選單：選取項目用反白色，文字垂直置中
        const DRAWITEMSTRUCT* di = (const DRAWITEMSTRUCT*)lp;
        if (di->CtlID != SD_NAV) break;
        if ((int)di->itemID < 0) return TRUE;
        bool sel = (di->itemState & ODS_SELECTED) != 0;
        FillRect(di->hDC, &di->rcItem, GetSysColorBrush(sel ? COLOR_HIGHLIGHT : COLOR_WINDOW));
        wchar_t txt[128] = L"";
        SendMessageW(di->hwndItem, LB_GETTEXT, (WPARAM)di->itemID, (LPARAM)txt);
        HFONT f = (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0);
        HGDIOBJ old = f ? SelectObject(di->hDC, f) : NULL;
        SetBkMode(di->hDC, TRANSPARENT);
        SetTextColor(di->hDC, GetSysColor(sel ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
        RECT tr = di->rcItem;
        tr.left += MulDiv(8, OverlayDpi(), 96);
        tr.right -= MulDiv(4, OverlayDpi(), 96);
        DrawTextW(di->hDC, txt, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (old) SelectObject(di->hDC, old);
        // 左側選單不畫鍵盤焦點框 (選取的項目已經用反白顯示)
        return TRUE;
    }
    case WM_TIMER:
        if (wp == 2) {   // 齒輪圖示重試
            SettingsApplyGearBadge(dlg);
            if (++g_gearTries >= 12) KillTimer(dlg, 2);
            return TRUE;
        }
        if (wp == 3) {   // 等子對話框結束後套用新語言
            if (c) SettingsLangChanged(dlg, c);
            return TRUE;
        }
        if (c && c->page == SP_ABOUT) UpdateAboutLog(dlg, c);
        return TRUE;
    case WM_CTLCOLORSTATIC: {
        int id = GetDlgCtrlID((HWND)lp);
        if (c && id == SD_I_COLORSW && c->imgSw) return (INT_PTR)c->imgSw;
        if (c && id == SD_I_NBGSW && c->noteSw[0]) return (INT_PTR)c->noteSw[0];
        if (c && id == SD_I_NFGSW && c->noteSw[1]) return (INT_PTR)c->noteSw[1];
        if (c && id == SD_I_NBCSW && c->noteSw[2]) return (INT_PTR)c->noteSw[2];
        if (c && id == SD_M_CROSSSW && c->magSw) return (INT_PTR)c->magSw;
        if (c && id == SD_T_MTEXTSW && c->tmSw[0]) return (INT_PTR)c->tmSw[0];
        if (c && id == SD_T_MOLSW && c->tmSw[1]) return (INT_PTR)c->tmSw[1];
        if (c && id == SD_T_MBGSW && c->tmSw[2]) return (INT_PTR)c->tmSw[2];
        if (c && id == MD_TEXTSWATCH && c->sw[0]) return (INT_PTR)c->sw[0];
        if (c && id == MD_OUTSWATCH && c->sw[1]) return (INT_PTR)c->sw[1];
        if (c && id == MD_BGSWATCH && c->sw[2]) return (INT_PTR)c->sw[2];
        if (id == SD_D_HIDENOTE) {   // 染色小幫手頁的隱藏提示：紅色文字
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(200, 0, 0));
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
        }
        if (id == AB_LINK) {   // 連結：藍色文字
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(0, 102, 204));
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            return (INT_PTR)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    }
    case WM_SETCURSOR:   // 連結：滑鼠變成手形
        if ((HWND)wp == GetDlgItem(dlg, AB_LINK) && IsWindowVisible((HWND)wp)) {
            SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32649)));   // IDC_HAND
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
            return TRUE;
        }
        break;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (c && ImgPageCommand(dlg, c, id, code)) return TRUE;   // 圖片置頂頁
        if (c && TmrPageCommand(dlg, c, id, code)) return TRUE;   // 倒數/計時器頁
        if (c && MagPageCommand(dlg, c, id, code)) return TRUE;   // 放大鏡頁
        if (c && code == BN_CLICKED && id == SD_K_ADV) {   // 滑鼠鍵頁：輸入方式進階設定
            SelectPage(dlg, c, SP_MKX);
            return TRUE;
        }
        if (c && code == BN_CLICKED && id == SD_X_BACK) {   // 進階頁：回到滑鼠鍵頁
            SelectPage(dlg, c, SP_MK);
            return TRUE;
        }
        if (id == SD_D_GEORESET && code == BN_CLICKED) {   // 恢復預設座標 (按「套用」才生效)
            for (int i = 0; i < 6; ++i) SetDlgItemInt(dlg, SD_D_GEO0 + i, (UINT)kDyeGeoDef[i], TRUE);
            return TRUE;
        }
        if (id == SD_D_GEOEDIT && code == BN_CLICKED) {   // 在畫面上編輯：用設定頁目前的數值 (不是已生效的數值) 當起點
            int v[6];
            for (int i = 0; i < 6; ++i) {
                BOOL ok = FALSE;
                int g = (int)GetDlgItemInt(dlg, SD_D_GEO0 + i, &ok, TRUE);
                v[i] = ok ? std::min(std::max(g, kDyeGeoLo[i]), kDyeGeoHi[i]) : kDyeGeoDef[i];
            }
            ShowWindow(dlg, SW_HIDE);   // 先隱藏設定視窗，才不會蓋住要偵測的色盤；編輯期間也維持隱藏
            Sleep(80);
            if (!DyeEditBegin(v)) {
                ShowWindow(dlg, SW_SHOW);
                SetForegroundWindow(dlg);
            }
            return TRUE;
        }
        if (id == SD_D_RESET && code == BN_CLICKED) {   // 染色小幫手頁：恢復預設按鍵 (按「套用」才生效)
            for (int i = 0; i < 4; ++i) ComboSelectValue(dlg, SD_D_KEY0 + i, kDyeKeyDef[i], DyeKeyName(kDyeKeyDef[i]));
            return TRUE;
        }
        if (c && MirPageCommand(dlg, c, id, code)) return TRUE;   // 畫面鏡像頁
        if (c && MkxPageCommand(dlg, id, code)) return TRUE;      // 滑鼠鍵 (輸入方式) 頁
        if (MkPageCommand(dlg, id, code)) return TRUE;   // 滑鼠鍵頁
        if (id == SD_NAV && code == LBN_SELCHANGE) {
            int sel = (int)SendDlgItemMessageW(dlg, SD_NAV, LB_GETCURSEL, 0, 0);
            if (c && sel >= 0 && sel != c->page) SelectPage(dlg, c, sel);
            return TRUE;
        }
        if (id == MD_LAYOUT && code == CBN_SELCHANGE) {
            EnableWindow(GetDlgItem(dlg, MD_SEP), ComboValue(dlg, MD_LAYOUT, 0) == 1);
            return TRUE;
        }
        if (code == EN_CHANGE && c) {
            if (id == MD_TEXTCOLOR) UpdateSwatch(dlg, c, 0);
            else if (id == MD_OUTLINE) UpdateSwatch(dlg, c, 1);
            else if (id == MD_BGCOLOR) UpdateSwatch(dlg, c, 2);
            return TRUE;
        }
        if (id == SD_W_RESET && code == BN_CLICKED) {   // 重置視窗大小和位置：立即執行 (和選單相同)
            HandleCommand(ID_RESET);
            if (c) {
                c->base.borderless = g_borderless;
                DlgSetChecked(dlg, SD_W_BORDERLESS, g_borderless);
            }
            return TRUE;
        }
        if ((id == SD_P_ALL || id == SD_P_P || id == SD_P_PNOHT || id == SD_P_E) && code == BN_CLICKED) {
            unsigned long long m = (unsigned long long)g_maskAll;
            if (id == SD_P_P) m = (unsigned long long)g_maskP;
            else if (id == SD_P_PNOHT) m = (unsigned long long)g_maskPnoHT;
            else if (id == SD_P_E) m = (unsigned long long)g_maskE;
            AffListSet(GetDlgItem(dlg, SD_P_AFF), m);
            return TRUE;
        }
        if (id == MD_RESETPOS) {
            g_ovX = 20;
            g_ovY = 20;
            g_ovMonitor.clear();
            g_ovPosDirty = true;
            OverlayRefresh();
            return TRUE;
        }
        if (id == AB_LINK && code == 0) {   // STN_CLICKED
            OpenUrl(APP_URL_WSTR);
            return TRUE;
        }
        if (id == AB_COPY) {
            CopyTextToClipboard(dlg, BuildDebugText());   // 立即複製目前的記錄
            return TRUE;
        }
        if (id == AB_PAUSE && c) {
            c->paused = !c->paused;
            SetDlgItemTextW(dlg, AB_PAUSE, T(c->paused ? S_DLG_AUTO_UPDATE : S_DLG_STOP_UPDATE));
            if (!c->paused) UpdateAboutLog(dlg, c);
            return TRUE;
        }
        if (id == MD_APPLY && c) {
            ImgPageApplyEdits(dlg, c);
            TmrPageApplyEdits(dlg, c);
            MagPageApplyEdits(dlg, c);
            MkPageApplyEdits(dlg);
            MirPageApplyEdits(dlg, c);
            bool lc = false;
            bool okc = CommitSettings(dlg, c, &lc);
            if (okc) MirCommit();   // 畫面鏡像：套用 = 生效並儲存
            if (okc && lc) {   // 變更語言後重新建立視窗，套用新語言
                SettingsReopen(dlg, c);
            }
            return TRUE;
        }
        if (id == IDOK && c) {
            ImgPageApplyEdits(dlg, c);
            TmrPageApplyEdits(dlg, c);
            MagPageApplyEdits(dlg, c);
            MkPageApplyEdits(dlg);
            MirPageApplyEdits(dlg, c);
            bool lc = false;
            if (!CommitSettings(dlg, c, &lc)) return TRUE;
            MirCommit();
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        if (id == IDCANCEL) {
            if (c) ApplyOvSettings(c->before);   // 監控設定回復到開啟視窗之前的狀態
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    case WM_DESTROY:
        KillTimer(dlg, 1);
        if (c) {
            for (int i = 0; i < 3; ++i) {
                if (c->sw[i]) DeleteObject(c->sw[i]);
                c->sw[i] = NULL;
            }
            if (c->imgSw) DeleteObject(c->imgSw);
            c->imgSw = NULL;
            for (int k = 0; k < 3; ++k) {
                if (c->noteSw[k]) DeleteObject(c->noteSw[k]);
                c->noteSw[k] = NULL;
            }
            if (c->magSw) DeleteObject(c->magSw);
            c->magSw = NULL;
            for (int i = 0; i < 3; ++i) {
                if (c->tmSw[i]) DeleteObject(c->tmSw[i]);
                c->tmSw[i] = NULL;
            }
            for (int i = 0; i < kTmrCount; ++i) {   // 關閉設定視窗時，停止測試中的訊息 / 音效
                if (g_tmrRun[i].sndTest) TmrSoundStop(i);
                if (g_tmrRun[i].msgTest) TmrStopAlarm(i);
            }
            if (c->font) {
                DeleteObject(c->font);
                c->font = NULL;
            }
            if (c->linkFont) {
                DeleteObject(c->linkFont);
                c->linkFont = NULL;
            }
        }
        g_monDlgHwnd = NULL;
        g_setDlg = NULL;
        g_monPreview = false;
        g_ovDebug = false;
        break;
    }
    return FALSE;
}

// 說明文字整理成條列：每個句子一項 (以「。」或英文句點分開；括號 / 引號內的不分)
static std::wstring NoteBullets(const std::wstring& src) {
    std::wstring out, cur;
    int depth = 0;
    for (size_t i = 0; i <= src.size(); ++i) {
        const wchar_t ch = i < src.size() ? src[i] : L'\n';
        bool end = (ch == L'\n');
        if (!end) {
            cur += ch;
            if (ch == L'(' || ch == L'（' || ch == L'「') ++depth;
            else if ((ch == L')' || ch == L'）' || ch == L'」') && depth > 0) --depth;
            else if (depth == 0 && ch == L'。') end = true;
            else if (depth == 0 && ch == L'.' && i + 1 < src.size() && src[i + 1] == L' ') {
                const size_t n = cur.size();
                end = !(n >= 4 && (cur.compare(n - 4, 4, L"e.g.") == 0 || cur.compare(n - 4, 4, L"i.e.") == 0));
            }
        }
        if (!end) continue;
        depth = 0;
        size_t a = 0;
        while (a < cur.size() && (cur[a] == L' ' || cur[a] == L'•')) ++a;
        if (a < cur.size()) {
            if (!out.empty()) out += L"\r\n";
            out += L"• " + cur.substr(a);
        }
        cur.clear();
    }
    return out;
}

static void BuildSettingsTemplate(std::vector<WORD>& t, SetCtx* c) {
    const WORD BTN = 0x0080, EDT = 0x0081, STC = 0x0082, LST = 0x0083, CMB = 0x0085, NOID = 0xFFFF;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | DS_SETFOREGROUND | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    t.push_back((WORD)(style & 0xFFFF));
    t.push_back((WORD)(style >> 16));
    t.push_back(0);
    t.push_back(0x0004);            // 擴充樣式：WS_EX_APPWINDOW (0x00040000)，設定視窗開啟時在工作列顯示圖示，方便 Alt+Tab 切換
    size_t cditPos = t.size();
    t.push_back(0);                 // 控制項數量 (稍後填入)
    t.push_back(0);
    t.push_back(0);                 // x, y
    t.push_back(416);
    t.push_back(404);               // cx, cy (對話框單位)
    t.push_back(0);                 // 選單
    t.push_back(0);                 // 類別
    TmplStr(t, T(S_SET_TITLE));
    t.push_back(9);                 // 字型大小
    TmplStr(t, L"Segoe UI");

    int n = 0;
    WORD autoId = SD_AUTO_BASE;
    // 一般控制項：page = 所屬頁面 (-1 = 每頁都顯示)；頁面內容的 x 座標以 8 ~ 322 計算，這裡再往右移 (留出左側選單的位置)
    auto raw = [&](int page, DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) {
        if (id == NOID) id = autoId++;
        TmplItem(t, WS_CHILD | WS_VISIBLE | st, (short)x, (short)y, (short)cx, (short)cy, id, cls, text);
        ++n;
        c->pageOf.push_back(std::make_pair(id, page));
    };
    const int OX = 86;
    auto pg = [&](int page, DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) {
        raw(page, st, x + OX, y, cx, cy, id, cls, text);
    };
    const DWORD CHK = BS_AUTOCHECKBOX | WS_TABSTOP;
    const DWORD COMBO = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST;
    const DWORD HEXEDIT = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL | ES_UPPERCASE;
    const DWORD HEXEDIT_PLAIN = WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL;
    const DWORD LISTBOX = LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_BORDER | WS_TABSTOP;
    // 頁面下方的「說明」框 (top ~ bottom)；文字放在唯讀多行框，放不下時可捲動
    g_noteFits.clear();
    g_noteReady = false;
    auto noteBox = [&](int page, int x, int top, int cx, int bottom, WORD id, const std::wstring& text, WORD resBox = 0, WORD resText = 0) {
        NoteFit f = NoteFit();
        f.box = autoId++;
        if (id == NOID) id = autoId++;
        f.text = id;
        f.maxBottom = bottom;
        f.resBox = resBox;
        f.resText = resText;
        f.page = page;
        g_noteFits.push_back(f);
        pg(page, BS_GROUPBOX, x, top, cx, bottom - top, f.box, BTN, T(S_NOTE_GROUP));
        pg(page, ES_MULTILINE | ES_READONLY | WS_VSCROLL, x + 6, top + 12, cx - 10, bottom - top - 19, id, EDT, NoteBullets(text).c_str());
    };

    // 左側選單
    raw(-1, LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_BORDER | WS_TABSTOP, 8, 8, 78, 366, SD_NAV, LST, L"");   // 自行繪製：文字垂直置中

    // ---- 遊戲視窗 ----
    auto win = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_WINDOW, st, x, y, cx, cy, id, cls, text); };
    win(BS_GROUPBOX, 8, 6, 314, 126, NOID, BTN, T(S_G_WINDOW));
    win(CHK, 16, 20, 298, 12, SD_W_BORDERLESS, BTN, T(S_BORDERLESS));
    win(CHK, 16, 36, 298, 12, SD_W_LOCK, BTN, T(S_M_LOCK));
    win(SS_LEFT, 26, 54, 74, 10, NOID, STC, T(S_LOCKSTYLE));
    win(COMBO, 102, 52, 210, 80, SD_W_LOCKSTYLE, CMB, L"");
    win(CHK, 16, 72, 298, 12, SD_W_HIDETB, BTN, T(S_M_HIDE_TASKBAR));
    win(BS_PUSHBUTTON | WS_TABSTOP, 16, 90, 170, 14, SD_W_RESET, BTN, T(S_M_RESET));
    win(SS_LEFT, 16, 110, 298, 18, NOID, STC, T(S_NOTE_WINDOWED));
    win(BS_GROUPBOX, 8, 138, 314, 88, NOID, BTN, T(S_G_MOUSE));
    win(CHK, 16, 152, 298, 12, SD_W_CLIP, BTN, T(S_M_MOUSE_CLIP));
    win(SS_LEFT, 26, 170, 104, 10, NOID, STC, T(S_CLIP_MARGIN));
    win(HEXEDIT_PLAIN | ES_NUMBER, 134, 168, 36, 12, SD_W_MARGIN, EDT, L"");
    win(SS_LEFT, 176, 170, 60, 10, NOID, STC, T(S_CLIP_RANGE));
    win(CHK, 16, 186, 298, 12, SD_W_CLIPBL, BTN, T(S_CLIP_BL));
    win(SS_LEFT, 16, 206, 298, 18, NOID, STC, T(S_TIP_FULLSCREEN));

    // ---- 優先權 / 親和性 ----
    auto pri = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_PRIO, st, x, y, cx, cy, id, cls, text); };
    pri(BS_GROUPBOX, 8, 6, 314, 71, NOID, BTN, T(S_G_PRIO));
    pri(SS_LEFT, 16, 22, 96, 10, NOID, STC, T(S_M_CPUPRIO));
    pri(COMBO, 116, 20, 196, 100, SD_P_CPU, CMB, L"");
    pri(SS_LEFT, 16, 40, 96, 10, NOID, STC, T(S_M_GPUPRIO));
    pri(COMBO, 116, 38, 196, 100, SD_P_GPU, CMB, L"");
    pri(SS_LEFT, 16, 58, 96, 10, NOID, STC, T(S_M_IOPRIO));
    pri(COMBO, 116, 56, 196, 100, SD_P_IO, CMB, L"");
    pri(BS_GROUPBOX, 8, 80, 314, 238, NOID, BTN, T(S_M_CPUAFF));
    pri(BS_PUSHBUTTON | WS_TABSTOP, 16, 94, 150, 14, SD_P_ALL, BTN, T(S_AFF_ALL));
    if (g_hybrid) {
        pri(BS_PUSHBUTTON | WS_TABSTOP, 170, 94, 150, 14, SD_P_P, BTN, T(S_AFF_P));
        pri(BS_PUSHBUTTON | WS_TABSTOP, 16, 110, 150, 14, SD_P_PNOHT, BTN, TS(S_AFF_PNOHT).c_str());
        pri(BS_PUSHBUTTON | WS_TABSTOP, 170, 110, 150, 14, SD_P_E, BTN, T(S_AFF_E));
    } else if (g_maskPnoHT != g_maskAll) {
        pri(BS_PUSHBUTTON | WS_TABSTOP, 170, 94, 150, 14, SD_P_PNOHT, BTN, TS(S_AFF_NOHT).c_str());   // 有超執行緒 / SMT 的一般 CPU
    }
    {
        TmplItemCls(t, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                    (short)(16 + OX), 128, 298, 184, SD_P_AFF, L"SysListView32", L"");
        ++n;
        c->pageOf.push_back(std::make_pair((WORD)SD_P_AFF, (int)SP_PRIO));
    }
    pri(CHK, 8, 324, 314, 12, SD_P_TIP, BTN, T(S_M_TIPSHOW));

    // ---- CPU 限制 ----
    auto cpu = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_CPU, st, x, y, cx, cy, id, cls, text); };
    cpu(BS_GROUPBOX, 8, 6, 314, 91, NOID, BTN, T(S_M_LIMIT));
    cpu(CHK, 16, 20, 298, 12, SD_C_ENABLE, BTN, T(S_M_ENABLE));
    cpu(CHK, 16, 36, 298, 12, SD_C_ECO, BTN, T(S_M_ECO));
    cpu(SS_LEFT, 16, 58, 96, 10, NOID, STC, T(S_M_COND));
    cpu(COMBO, 116, 56, 196, 80, SD_C_COND, CMB, L"");
    cpu(SS_LEFT, 16, 76, 96, 10, NOID, STC, T(S_M_RATIO));
    cpu(COMBO, 116, 74, 90, 100, SD_C_RATIO, CMB, L"");

    // ---- 效能監控 ----
    auto mon = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MON, st, x, y, cx, cy, id, cls, text); };
    // 啟用監控 (最上方)
    mon(CHK, 8, 6, 250, 12, MD_ENABLE, BTN, T(S_MON_ENABLE));

    // 顯示項目 (左) 與顯示順序 (右，用滑鼠拖曳調整)
    mon(BS_GROUPBOX, 8, 22, 212, 106, NOID, BTN, T(S_MON_ITEMS));
    mon(CHK, 14, 36, 38, 12, MD_CPU, BTN, L"CPU");
    mon(CHK, 54, 36, 44, 12, MD_CPU_PCT, BTN, T(S_MON_PCT));
    mon(CHK, 100, 36, 116, 12, MD_CPU_ACT, BTN, T(S_MON_ACTUAL_GHZ));
    mon(CHK, 14, 50, 38, 12, MD_RAM, BTN, L"RAM");
    mon(CHK, 54, 50, 44, 12, MD_RAM_PCT, BTN, T(S_MON_PCT));
    mon(CHK, 100, 50, 116, 12, MD_RAM_ACT, BTN, T(S_MON_ACTUAL_MB));
    mon(CHK, 14, 64, 100, 12, MD_GPU, BTN, L"GPU");
    mon(CHK, 14, 78, 38, 12, MD_VRAM, BTN, L"VRAM");
    mon(CHK, 54, 78, 44, 12, MD_VRAM_PCT, BTN, T(S_MON_PCT));
    mon(CHK, 100, 78, 116, 12, MD_VRAM_ACT, BTN, T(S_MON_ACTUAL_MB));
    mon(CHK, 14, 92, 100, 12, MD_FPS, BTN, L"FPS");
    mon(CHK, 14, 106, 100, 12, MD_LAT, BTN, L"Latency");
    mon(BS_GROUPBOX, 224, 22, 98, 106, NOID, BTN, T(S_MON_ORDER));
    mon(LISTBOX, 230, 36, 86, 82, MD_ORDER, LST, L"");

    // 顯示設定：排列方式 (橫式可設定分隔文字)、更新頻率、CPU 使用率算法
    mon(BS_GROUPBOX, 8, 130, 314, 94, NOID, BTN, T(S_MON_DISPLAY));
    mon(SS_LEFT, 16, 144, 68, 10, NOID, STC, T(S_MON_LAYOUT));
    mon(COMBO, 88, 142, 100, 80, MD_LAYOUT, CMB, L"");
    mon(SS_LEFT, 194, 144, 44, 10, NOID, STC, T(S_MON_SEPARATOR));
    mon(HEXEDIT_PLAIN, 240, 142, 72, 12, MD_SEP, EDT, L"");
    mon(SS_LEFT, 16, 159, 68, 10, NOID, STC, T(S_MON_INTERVAL));
    mon(COMBO, 88, 157, 224, 80, MD_INTERVAL, CMB, L"");
    mon(SS_LEFT, 16, 174, 68, 10, NOID, STC, T(S_MON_LIMITSTYLE));
    mon(COMBO, 88, 172, 224, 80, MD_LIMSTYLE, CMB, L"");
    mon(SS_LEFT, 16, 189, 68, 10, NOID, STC, T(S_MON_METHOD));
    mon(COMBO, 88, 187, 224, 80, MD_METHOD, CMB, L"");
    mon(SS_LEFT, 16, 204, 68, 10, NOID, STC, T(S_MON_LATMETHOD));
    mon(COMBO, 88, 202, 224, 80, MD_LATMETHOD, CMB, L"");

    // 外觀
    mon(BS_GROUPBOX, 8, 228, 314, 116, NOID, BTN, T(S_MON_STYLE));
    mon(SS_LEFT, 16, 244, 90, 10, NOID, STC, T(S_MON_FONTSIZE));
    mon(COMBO, 110, 242, 90, 80, MD_FONT, CMB, L"");
    mon(SS_LEFT, 16, 260, 90, 10, NOID, STC, T(S_LBL_TEXTCOLOR));
    mon(HEXEDIT, 110, 258, 52, 12, MD_TEXTCOLOR, EDT, L"");
    mon(WS_BORDER | SS_LEFT, 168, 258, 14, 12, MD_TEXTSWATCH, STC, L"");
    mon(SS_LEFT, 16, 276, 90, 10, NOID, STC, T(S_LBL_OUTLINECOLOR));
    mon(HEXEDIT, 110, 274, 52, 12, MD_OUTLINE, EDT, L"");
    mon(WS_BORDER | SS_LEFT, 168, 274, 14, 12, MD_OUTSWATCH, STC, L"");
    mon(SS_LEFT, 16, 292, 90, 10, NOID, STC, T(S_MON_OPACITY));
    mon(COMBO, 110, 290, 90, 80, MD_OPACITY, CMB, L"");
    mon(SS_LEFT, 16, 308, 90, 10, NOID, STC, T(S_LBL_BGCOLOR));
    mon(HEXEDIT, 110, 306, 52, 12, MD_BGCOLOR, EDT, L"");
    mon(WS_BORDER | SS_LEFT, 168, 306, 14, 12, MD_BGSWATCH, STC, L"");
    mon(CHK, 16, 322, 290, 12, MD_LOCKNOBG, BTN, T(S_MON_LOCKNOBG));

    // 其他
    mon(CHK, 8, 347, 314, 12, MD_FGONLY, BTN, T(S_MON_FGONLY_DLG));
    mon(CHK, 8, 361, 220, 12, MD_LOCK, BTN, T(S_MON_LOCK));
    mon(BS_PUSHBUTTON | WS_TABSTOP, 236, 359, 86, 14, MD_RESETPOS, BTN, T(S_MON_RESETPOS));

    // ---- 圖片置頂 ----
    auto img = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { const int top = y * 94 / 100;   // 縱向略為壓縮，留出下方說明框的空間
        pg(SP_IMG, st, x, top, cx, cls == BTN && (st & BS_TYPEMASK) == BS_GROUPBOX ? (y + cy) * 94 / 100 - top : cy, id, cls, text);
    };
    const DWORD NUMEDIT = HEXEDIT_PLAIN | ES_NUMBER;
    img(CHK, 8, 6, 314, 12, SD_I_MASTER, BTN, T(S_IMG_MASTER));
    img(BS_GROUPBOX, 8, 20, 314, 288, SD_IMG_GROUP, BTN, T(S_IMG_GROUPBOX));
    // 每一列的高度相同 (間距 18)，文字標籤與輸入欄位同高並垂直置中；輸入欄位的左邊對齊 x = 70。相同類別的項目放在一起：
    //   位置與大小 → (圖片) 縮放 / 翻轉 / 旋轉 / GIF，(便利貼) 文字 / 背景 / 邊框 → 層級與顯示條件 → 重設放在最下面；說明文字在群組框下方。
    //   圖片與文字便利貼共用列位置；層級 / 僅前景顯示 / 重設按鈕的位置依來源調整 (見 ImgPageApplySource)。
    img(SS_LEFT | SS_CENTERIMAGE, 16, 34, 60, 12, NOID, STC, T(S_IMG_SEL));
    img(COMBO, 80, 34, 150, 120, SD_I_SEL, CMB, L"");
    img(BS_PUSHBUTTON | WS_TABSTOP, 234, 33, 38, 14, SD_I_ADD, BTN, T(S_GRP_ADD));
    img(BS_PUSHBUTTON | WS_TABSTOP, 274, 33, 38, 14, SD_I_DEL, BTN, T(S_GRP_DEL));
    img(CHK, 16, 52, 90, 12, SD_I_ENABLE, BTN, T(S_IMG_ENABLE));
    img(CHK, 110, 52, 130, 12, SD_I_LOCK, BTN, T(S_IMG_LOCK));
    img(SS_LEFT | SS_CENTERIMAGE, 16, 70, 60, 12, NOID, STC, T(S_IMG_NAME));
    img(HEXEDIT_PLAIN, 80, 70, 232, 12, SD_I_NAME, EDT, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 16, 88, 60, 12, NOID, STC, T(S_IMG_SRC));
    img(COMBO, 80, 88, 150, 80, SD_I_SRC, CMB, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 236, 88, 8, 12, SD_I_LHASH, STC, L"#");
    img(HEXEDIT_PLAIN, 246, 88, 46, 12, SD_I_COLOR, EDT, L"");
    img(WS_BORDER | SS_LEFT, 296, 88, 14, 12, SD_I_COLORSW, STC, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 16, 106, 60, 12, SD_I_LPATH, STC, T(S_IMG_PATH));
    img(HEXEDIT_PLAIN, 80, 106, 178, 12, SD_I_PATH, EDT, L"");
    img(BS_PUSHBUTTON | WS_TABSTOP, 262, 105, 50, 14, SD_I_BROWSE, BTN, T(S_IMG_BROWSE));
    img(SS_LEFT | SS_CENTERIMAGE, 16, 124, 10, 12, NOID, STC, L"X");
    img(HEXEDIT_PLAIN, 28, 124, 40, 12, SD_I_X, EDT, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 78, 124, 10, 12, NOID, STC, L"Y");
    img(HEXEDIT_PLAIN, 90, 124, 40, 12, SD_I_Y, EDT, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 142, 124, 22, 12, NOID, STC, T(S_IMG_W));
    img(NUMEDIT, 166, 124, 40, 12, SD_I_W, EDT, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 216, 124, 22, 12, NOID, STC, T(S_IMG_H));
    img(NUMEDIT, 240, 124, 40, 12, SD_I_H, EDT, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 16, 142, 62, 12, NOID, STC, T(S_IMG_OPACITY));
    img(NUMEDIT, 80, 142, 32, 12, SD_I_OPACITY, EDT, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 114, 142, 36, 12, NOID, STC, L"(5 ~ 100)");
    img(SS_LEFT | SS_CENTERIMAGE, 152, 142, 56, 12, SD_I_LSCALE, STC, T(S_IMG_SCALE));
    img(NUMEDIT, 210, 142, 34, 12, SD_I_SCALE, EDT, L"");
    img(CHK, 256, 142, 56, 12, SD_I_KEEPRATIO, BTN, T(S_IMG_KEEPRATIO));
    img(CHK, 16, 160, 94, 12, SD_I_FLIP, BTN, T(S_IMG_FLIP));
    img(SS_LEFT | SS_CENTERIMAGE, 112, 160, 48, 12, SD_I_LROT, STC, T(S_IMG_ROT));
    img(COMBO, 166, 160, 56, 80, SD_I_ROT, CMB, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 16, 160, 52, 12, SD_I_NL3, STC, T(S_NOTE_FONT));
    img(COMBO, 80, 160, 104, 120, SD_I_NFONT, CMB, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 190, 160, 26, 12, SD_I_NL4, STC, T(S_NOTE_FSIZE));
    img(COMBO, 218, 160, 60, 120, SD_I_NSIZE, CMB, L"");
    img(CHK, 16, 178, 94, 12, SD_I_GIFPAUSE, BTN, T(S_IMG_GIFPAUSE));
    img(SS_LEFT | SS_CENTERIMAGE, 112, 178, 50, 12, SD_I_LGIF, STC, T(S_IMG_GIFSPEED));
    img(COMBO, 166, 178, 98, 100, SD_I_GIFSPEED, CMB, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 16, 178, 52, 12, SD_I_NL2, STC, T(S_NOTE_FG));
    img(HEXEDIT_PLAIN, 80, 178, 46, 12, SD_I_NFG, EDT, L"");
    img(WS_BORDER | SS_LEFT, 130, 178, 14, 12, SD_I_NFGSW, STC, L"");
    img(CHK, 154, 178, 158, 12, SD_I_NWRAP, BTN, T(S_NOTE_WRAP));
    img(SS_LEFT | SS_CENTERIMAGE, 16, 196, 52, 12, SD_I_LZ, STC, T(S_IMG_Z));
    img(COMBO, 80, 196, 64, 120, SD_I_Z, CMB, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 150, 196, 160, 12, SD_I_LZH, STC, T(S_IMG_ZHINT));
    img(SS_LEFT | SS_CENTERIMAGE, 16, 196, 52, 12, SD_I_NL1, STC, T(S_NOTE_BG));
    img(HEXEDIT_PLAIN, 80, 196, 46, 12, SD_I_NBG, EDT, L"");
    img(WS_BORDER | SS_LEFT, 130, 196, 14, 12, SD_I_NBGSW, STC, L"");
    img(BS_PUSHBUTTON | WS_TABSTOP, 154, 195, 60, 14, SD_I_NRAND, BTN, T(S_NOTE_RANDOM));
    img(CHK, 16, 214, 296, 12, SD_I_FGONLY, BTN, T(S_IMG_FGONLY));
    img(SS_LEFT | SS_CENTERIMAGE, 16, 214, 52, 12, SD_I_NL5, STC, T(S_NOTE_BORDER));
    img(COMBO, 80, 214, 74, 120, SD_I_NBORDER, CMB, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 160, 214, 26, 12, SD_I_NL6, STC, T(S_NOTE_BWIDTH));
    img(COMBO, 188, 214, 44, 120, SD_I_NBWIDTH, CMB, L"");
    img(BS_PUSHBUTTON | WS_TABSTOP, 16, 231, 130, 14, SD_I_RESETSIZE, BTN, T(S_IMG_RESETSIZE));
    img(SS_LEFT | SS_CENTERIMAGE, 16, 232, 52, 12, SD_I_NL7, STC, T(S_NOTE_BCOLOR));
    img(HEXEDIT_PLAIN, 80, 232, 46, 12, SD_I_NBCOLOR, EDT, L"");
    img(WS_BORDER | SS_LEFT, 130, 232, 14, 12, SD_I_NBCSW, STC, L"");
    img(SS_LEFT | SS_CENTERIMAGE, 150, 232, 160, 12, SD_I_NL8, STC, T(S_NOTE_BAUTO));
    noteBox(SP_IMG, 8, 294, 314, 374, SD_I_LNOTE, T(S_IMG_NOTE));
    g_noteFits.back().follow = SD_IMG_GROUP;

    // ---- 倒數/計時器 ----
    auto tmr = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_TMR, st, x, y, cx, cy, id, cls, text); };
    auto tb = [&](int tab, DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { const int top = tab == 1 ? 58 + (y - 58) * 88 / 100 : (tab % 100 == 0 ? 62 + (y - 62) * 88 / 100 : y);   // 「基本」「預先提醒」列距略縮，下方留給說明
        pg(1000 + tab, st, x, top, cx, cy, id, cls, text); };
    tmr(CHK, 8, 6, 314, 12, SD_T_MASTER, BTN, T(S_TMR_MASTER));
    tmr(SS_LEFT, 8, 24, 60, 10, NOID, STC, T(S_TMR_SEL));
    tmr(COMBO, 70, 22, 170, 120, SD_T_SEL, CMB, L"");
    tmr(BS_PUSHBUTTON | WS_TABSTOP, 244, 21, 38, 14, SD_T_ADD, BTN, T(S_GRP_ADD));
    tmr(BS_PUSHBUTTON | WS_TABSTOP, 284, 21, 38, 14, SD_T_DEL, BTN, T(S_GRP_DEL));
    {   // 標籤列 (自己畫的經典樣式)：連同頁面的外框一起，中間用區域挖空，內容的控制項疊在上面
        TmrRegisterTabBar();
        TmplItemCls(t, WS_CHILD | WS_VISIBLE, (short)(8 + OX), 40, 314, 316, SD_T_TAB, L"ClientManagerTabBar", L"");
        ++n;
        c->pageOf.push_back(std::make_pair((WORD)SD_T_TAB, (int)SP_TMR));
    }
    // 一組音效設定 (結束音效 / 預先提醒音效)：y0 = 第一列的位置；回傳下一個可用的 y
    auto sndset = [&](int tab, int set, int y0, bool withLoop) -> int {
        tb(tab, CHK, 16, y0, 296, 12, (WORD)TSND(set, 0), BTN, T(S_TMR_SND_FILE));
        tb(tab, HEXEDIT_PLAIN, 26, y0 + 16, 204, 12, (WORD)TSND(set, 1), EDT, L"");
        tb(tab, BS_PUSHBUTTON | WS_TABSTOP, 236, y0 + 15, 76, 14, (WORD)TSND(set, 2), BTN, T(S_IMG_BROWSE));
        tb(tab, CHK, 16, y0 + 36, 296, 12, (WORD)TSND(set, 3), BTN, T(S_TMR_SND_TTS));
        tb(tab, SS_LEFT, 26, y0 + 54, 64, 10, NOID, STC, T(S_TMR_TTS_TEXT));
        tb(tab, HEXEDIT_PLAIN, 92, y0 + 52, 220, 12, (WORD)TSND(set, 4), EDT, L"");
        tb(tab, SS_LEFT, 26, y0 + 72, 64, 10, NOID, STC, T(S_TMR_VOICE));
        tb(tab, COMBO, 92, y0 + 70, 220, 150, (WORD)TSND(set, 5), CMB, L"");
        tb(tab, SS_LEFT, 26, y0 + 90, 64, 10, NOID, STC, T(S_TMR_RATE));
        tb(tab, COMBO, 92, y0 + 88, 140, 120, (WORD)TSND(set, 6), CMB, L"");
        tb(tab, SS_LEFT, 16, y0 + 108, 74, 10, NOID, STC, T(S_TMR_VOL));
        tb(tab, COMBO, 92, y0 + 106, 100, 120, (WORD)TSND(set, 7), CMB, L"");
        int y = y0 + 126;
        if (withLoop) {
            tb(tab, CHK, 16, y, 296, 12, (WORD)TSND(set, 8), BTN, T(S_TMR_LOOP));
            y += 18;
        }
        tb(tab, BS_PUSHBUTTON | WS_TABSTOP, 16, y, 90, 14, (WORD)TSND(set, 9), BTN, T(S_TMR_SND_TEST));
        tb(tab, BS_PUSHBUTTON | WS_TABSTOP, 110, y, 60, 14, (WORD)TSND(set, 10), BTN, T(S_TMR_SND_STOP));
        return y + 22;
    };
    // 基本 (tb(100, ...) = 只在倒數模式顯示，tb(200, ...) = 只在鬧鐘模式顯示)。每一列的間距都是 18
    tb(0, CHK, 16, 62, 150, 12, SD_T_ENABLE, BTN, T(S_TMR_ENABLE));
    tb(0, CHK, 170, 62, 150, 12, SD_T_LOCK, BTN, T(S_TMR_LOCK));
    tb(0, SS_LEFT, 16, 82, 60, 10, NOID, STC, T(S_TMR_NAME));
    tb(0, HEXEDIT_PLAIN, 80, 80, 232, 12, SD_T_NAME, EDT, L"");
    tb(0, SS_LEFT, 16, 100, 60, 10, NOID, STC, T(S_TMR_MODE));
    tb(0, COMBO, 80, 98, 232, 60, SD_T_MODE, CMB, L"");
    tb(0, SS_LEFT, 16, 118, 60, 10, NOID, STC, T(S_TMR_M_FACE));
    tb(0, COMBO, 80, 116, 232, 150, SD_T_MFACE, CMB, L"");
    tb(0, SS_LEFT, 16, 136, 60, 10, NOID, STC, T(S_TMR_FONT));
    tb(0, COMBO, 80, 134, 100, 100, SD_T_FONT, CMB, L"");
    tb(0, SS_LEFT, 16, 154, 62, 10, NOID, STC, T(S_TMR_BGOP));
    tb(0, COMBO, 80, 152, 100, 120, SD_T_BGOP, CMB, L"");
    tb(0, CHK, 16, 172, 296, 12, SD_T_MINI, BTN, T(S_TMR_MINI));
    tb(0, SS_LEFT, 26, 188, 286, 18, NOID, STC, T(S_TMR_MININOTE));
    tb(100, SS_ETCHEDHORZ, 16, 210, 296, 2, NOID, STC, L"");
    tb(100, SS_LEFT, 16, 224, 60, 10, NOID, STC, T(S_TMR_DUR));
    tb(100, NUMEDIT, 80, 222, 30, 12, SD_T_H, EDT, L"");
    tb(100, SS_LEFT, 113, 224, 16, 10, NOID, STC, T(S_TMR_H));
    tb(100, NUMEDIT, 132, 222, 30, 12, SD_T_M, EDT, L"");
    tb(100, SS_LEFT, 165, 224, 16, 10, NOID, STC, T(S_TMR_MIN));
    tb(100, NUMEDIT, 184, 222, 30, 12, SD_T_S, EDT, L"");
    tb(100, SS_LEFT, 217, 224, 16, 10, NOID, STC, T(S_TMR_SEC));
    tb(100, SS_LEFT, 16, 244, 60, 10, NOID, STC, T(S_TMR_PRESET));
    for (int k = 0; k < 5; ++k) tb(100, BS_PUSHBUTTON | WS_TABSTOP, 80 + k * 46, 242, 42, 14, (WORD)(SD_T_PRE0 + k), BTN, L"");
    tb(100, SS_LEFT, 16, 264, 60, 10, NOID, STC, T(S_TMR_RUNMODE));
    tb(100, COMBO, 80, 262, 232, 60, SD_T_RUNMODE, CMB, L"");
    tb(100, SS_LEFT, 16, 282, 138, 10, NOID, STC, T(S_TMR_REPEAT));
    tb(100, NUMEDIT, 158, 280, 40, 12, SD_T_REPEAT, EDT, L"");
    tb(100, CHK, 16, 298, 296, 12, SD_T_NOTIFYEACH, BTN, T(S_TMR_NOTIFYEACH));
    tb(200, SS_ETCHEDHORZ, 16, 210, 296, 2, NOID, STC, L"");
    tb(200, SS_LEFT, 16, 224, 60, 10, NOID, STC, T(S_TMR_ALARM_TIME));
    tb(200, COMBO, 80, 222, 36, 120, SD_T_AH, CMB, L"");
    tb(200, SS_LEFT, 119, 224, 6, 10, NOID, STC, L":");
    tb(200, COMBO, 128, 222, 36, 120, SD_T_AM, CMB, L"");
    tb(200, SS_LEFT, 167, 224, 6, 10, NOID, STC, L":");
    tb(200, COMBO, 176, 222, 36, 120, SD_T_AS, CMB, L"");
    tb(200, SS_LEFT, 218, 224, 96, 10, NOID, STC, T(S_TMR_ALARM_24H));
    tb(200, SS_LEFT, 16, 244, 60, 10, NOID, STC, T(S_TMR_ALARM_REP));
    tb(200, COMBO, 80, 242, 232, 60, SD_T_AREP, CMB, L"");
    for (int k = 0; k < 7; ++k) tb(200, CHK, 16 + k * 43, 262, 42, 12, (WORD)(SD_T_AD0 + k), BTN, L"");
    // 預先提醒
    tb(1, SS_LEFT, 16, 64, 210, 10, (WORD)SD_T_PRELBL, STC, T(S_TMR_PRESEC));
    tb(1, NUMEDIT, 230, 62, 36, 12, SD_T_PRESEC, EDT, L"");
    tb(1, SS_LEFT, 16, 82, 210, 10, NOID, STC, T(S_TMR_PREFLASH));
    tb(1, NUMEDIT, 230, 80, 36, 12, SD_T_PREFLASH, EDT, L"");
    tb(1, SS_LEFT, 16, 100, 60, 10, NOID, STC, T(S_TMR_PRE_MSG));
    tb(1, HEXEDIT_PLAIN, 92, 98, 220, 12, SD_T_PMSG, EDT, L"");
    tb(1, BS_PUSHBUTTON | WS_TABSTOP, 16, 116, 100, 14, SD_T_PMTEST, BTN, T(S_TMR_TEST_MSG));
    noteBox(1000, 8, 318, 314, 374, NOID, T(S_NOTE_IMMEDIATE));
    int preEnd = sndset(1, 1, 138, false);
    noteBox(1001, 8, 58 + (preEnd - 58) * 88 / 100, 314, 374, NOID, std::wstring(T(S_TMR_PRE_NOTE)) + L"\n" + T(S_TMR_SND_NOTE) + L"\n" + T(S_NOTE_IMMEDIATE));
    // 結束通知 (字型在基本分頁)
    tb(2, SS_LEFT, 16, 64, 60, 10, NOID, STC, T(S_TMR_MSG_TEXT));
    tb(2, HEXEDIT_PLAIN, 80, 62, 232, 12, SD_T_MSG, EDT, L"");
    tb(2, SS_LEFT, 16, 82, 60, 10, NOID, STC, T(S_TMR_MSG_POS));
    tb(2, COMBO, 80, 80, 150, 60, SD_T_MPOS, CMB, L"");
    tb(2, BS_PUSHBUTTON | WS_TABSTOP, 234, 79, 78, 14, SD_T_MRESET, BTN, T(S_TMR_POS_RESET));
    tb(2, SS_LEFT, 16, 100, 60, 10, NOID, STC, T(S_TMR_M_SIZE));
    tb(2, COMBO, 80, 98, 100, 120, SD_T_MSIZE, CMB, L"");
    tb(2, SS_LEFT, 16, 118, 60, 10, NOID, STC, T(S_TMR_M_TEXTC));
    tb(2, HEXEDIT_PLAIN, 80, 116, 46, 12, SD_T_MTEXT, EDT, L"");
    tb(2, WS_BORDER | SS_LEFT, 130, 116, 14, 12, SD_T_MTEXTSW, STC, L"");
    tb(2, SS_LEFT, 16, 136, 60, 10, NOID, STC, T(S_TMR_M_OUTLINE));
    tb(2, HEXEDIT_PLAIN, 80, 134, 46, 12, SD_T_MOLC, EDT, L"");
    tb(2, WS_BORDER | SS_LEFT, 130, 134, 14, 12, SD_T_MOLSW, STC, L"");
    tb(2, COMBO, 152, 134, 60, 60, SD_T_MOL, CMB, L"");
    tb(2, SS_LEFT, 16, 154, 60, 10, NOID, STC, T(S_TMR_M_BG));
    tb(2, HEXEDIT_PLAIN, 80, 152, 46, 12, SD_T_MBG, EDT, L"");
    tb(2, WS_BORDER | SS_LEFT, 130, 152, 14, 12, SD_T_MBGSW, STC, L"");
    tb(2, SS_LEFT, 16, 172, 60, 10, NOID, STC, T(S_TMR_M_OPACITY));
    tb(2, COMBO, 80, 170, 100, 120, SD_T_MOPA, CMB, L"");
    tb(2, SS_LEFT, 16, 190, 132, 20, NOID, STC, T(S_TMR_M_DUR));
    tb(2, NUMEDIT, 152, 188, 36, 12, SD_T_MDUR, EDT, L"");
    tb(2, BS_PUSHBUTTON | WS_TABSTOP, 16, 212, 100, 14, SD_T_MTEST, BTN, T(S_TMR_M_TEST));
    noteBox(1002, 8, 226, 314, 374, NOID, std::wstring(T(S_TMR_M_NOTE)) + L"\n" + T(S_NOTE_IMMEDIATE));
    // 結束音效
    int sndEnd = sndset(3, 0, 62, true);
    noteBox(1003, 8, sndEnd, 314, 374, NOID, std::wstring(T(S_TMR_SND_NOTE)) + L"\n" + T(S_NOTE_IMMEDIATE));

    // ---- 放大鏡 ----
    auto mag = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MAG, st, x, y, cx, cy, id, cls, text); };
    mag(BS_GROUPBOX, 8, 6, 314, 125, NOID, BTN, T(S_MAG_G_MAIN));
    mag(CHK, 16, 19, 298, 12, SD_M_MASTER, BTN, T(S_MAG_MASTER));
    mag(SS_LEFT, 16, 36, 130, 10, NOID, STC, T(S_MAG_RANGE));
    mag(HEXEDIT_PLAIN | ES_NUMBER, 150, 34, 36, 12, SD_M_RANGE, EDT, L"");
    mag(SS_LEFT, 192, 36, 60, 10, NOID, STC, L"(10 ~ 200)");
    mag(SS_LEFT, 16, 51, 130, 10, NOID, STC, T(S_MAG_ZOOM));
    mag(COMBO, 150, 49, 60, 120, SD_M_ZOOM, CMB, L"");
    mag(SS_LEFT, 16, 66, 130, 10, NOID, STC, T(S_MAG_GAP));
    mag(HEXEDIT_PLAIN | ES_NUMBER, 150, 64, 36, 12, SD_M_GAP, EDT, L"");
    mag(SS_LEFT, 192, 66, 60, 10, NOID, STC, L"(0 ~ 200)");
    mag(CHK, 16, 79, 298, 12, SD_M_AVOID, BTN, T(S_MAG_AVOID));
    mag(SS_LEFT, 16, 96, 130, 10, NOID, STC, T(S_MAG_ALGO));
    mag(COMBO, 150, 94, 160, 60, SD_M_ALGO, CMB, L"");
    mag(SS_LEFT, 16, 111, 130, 10, NOID, STC, T(S_MAG_FPS));
    mag(COMBO, 150, 109, 60, 60, SD_M_FPS, CMB, L"");
    mag(BS_GROUPBOX, 8, 134, 314, 44, SD_RES_MAG, BTN, T(S_MAG_G_RESULT));
    mag(SS_LEFT, 16, 147, 298, 28, SD_M_SIZE, STC, L"");
    mag(BS_GROUPBOX, 8, 181, 314, 94, NOID, BTN, T(S_MAG_G_AID));
    mag(CHK, 16, 194, 298, 12, SD_M_CROSS, BTN, T(S_MAG_CROSS));
    mag(SS_LEFT, 26, 211, 120, 10, NOID, STC, T(S_MAG_CROSS_COLOR));
    mag(HEXEDIT, 150, 209, 46, 12, SD_M_CROSSCOLOR, EDT, L"");
    mag(WS_BORDER | SS_LEFT, 200, 209, 14, 12, SD_M_CROSSSW, STC, L"");
    mag(SS_LEFT, 26, 226, 120, 10, NOID, STC, T(S_MAG_CROSS_WIDTH));
    mag(COMBO, 150, 224, 60, 80, SD_M_CROSSW, CMB, L"");
    mag(CHK, 16, 239, 298, 12, SD_M_INFO, BTN, T(S_MAG_INFO));
    mag(CHK, 16, 254, 298, 12, SD_M_PICK, BTN, T(S_MAG_PICK));
    noteBox(SP_MAG, 8, 268, 314, 374, NOID, T(S_MAG_NOTE), SD_RES_MAG, SD_M_SIZE);

    // ---- 滑鼠鍵 ----
    auto mk = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MK, st, x, y, cx, cy, id, cls, text); };
    mk(BS_GROUPBOX, 8, 6, 314, 74, NOID, BTN, T(S_MK_G_MAIN));
    mk(CHK, 16, 20, 298, 12, SD_K_MASTER, BTN, T(S_MK_MASTER));
    mk(SS_LEFT, 16, 40, 130, 10, NOID, STC, T(S_MK_KEYSET));
    mk(COMBO, 154, 38, 156, 60, SD_K_SET, CMB, L"");
    mk(CHK, 16, 58, 298, 12, SD_K_GAMEONLY, BTN, T(S_MK_GAMEONLY));
    mk(BS_GROUPBOX, 8, 84, 314, 101, NOID, BTN, T(S_MK_G_HOLD));
    mk(SS_LEFT, 16, 98, 134, 10, NOID, STC, T(S_MK_HOLD_MS));
    mk(HEXEDIT_PLAIN | ES_NUMBER, 154, 96, 44, 12, SD_K_HOLD, EDT, L"");
    mk(SS_LEFT, 204, 98, 100, 10, NOID, STC, L"(50 ~ 2000)");
    mk(SS_LEFT, 16, 114, 134, 10, NOID, STC, T(S_MK_START));
    mk(HEXEDIT_PLAIN | ES_NUMBER, 154, 112, 44, 12, SD_K_START, EDT, L"");
    mk(SS_LEFT, 204, 114, 100, 10, NOID, STC, L"(10 ~ 3000)");
    mk(SS_LEFT, 16, 130, 134, 10, NOID, STC, T(S_MK_ACCEL));
    mk(HEXEDIT_PLAIN | ES_NUMBER, 154, 128, 44, 12, SD_K_ACCEL, EDT, L"");
    mk(SS_LEFT, 204, 130, 100, 10, NOID, STC, L"(0 ~ 20000)");
    mk(SS_LEFT, 16, 146, 134, 10, NOID, STC, T(S_MK_MAX));
    mk(HEXEDIT_PLAIN | ES_NUMBER, 154, 144, 44, 12, SD_K_MAX, EDT, L"");
    mk(SS_LEFT, 204, 146, 100, 10, NOID, STC, L"(50 ~ 10000)");
    mk(SS_LEFT, 16, 164, 134, 10, NOID, STC, T(S_MK_CURVE));
    mk(COMBO, 154, 162, 90, 60, SD_K_CURVE, CMB, L"");
    mk(BS_GROUPBOX, 8, 189, 314, 70, NOID, BTN, T(S_MK_G_MOD));
    mk(CHK, 16, 203, 298, 12, SD_K_MODS, BTN, T(S_MK_MOD_ENABLE));
    mk(SS_LEFT, 26, 223, 124, 10, NOID, STC, T(S_MK_SLOW));
    mk(HEXEDIT_PLAIN | ES_NUMBER, 154, 221, 44, 12, SD_K_SLOW, EDT, L"");
    mk(SS_LEFT, 204, 223, 100, 10, NOID, STC, L"(5 ~ 100)");
    mk(SS_LEFT, 26, 239, 124, 10, NOID, STC, T(S_MK_FAST));
    mk(HEXEDIT_PLAIN | ES_NUMBER, 154, 237, 44, 12, SD_K_FAST, EDT, L"");
    mk(SS_LEFT, 204, 239, 100, 10, NOID, STC, L"(100 ~ 1000)");
    noteBox(SP_MK, 8, 262, 314, 354, NOID, T(S_MK_NOTE));
    mk(BS_PUSHBUTTON | WS_TABSTOP, 202, 358, 120, 14, SD_K_ADV, BTN, T(S_MK_ADV));   // 輸入方式進階設定：右下角，和進階頁的「返回」按鈕同一列

    // ---- 滑鼠鍵 (輸入方式) ----
    auto mkx = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MKX, st, x, y, cx, cy, id, cls, text); };
    mkx(BS_GROUPBOX, 8, 6, 314, 106, NOID, BTN, T(S_MKX_G_INPUT));
    mkx(CHK | BS_MULTILINE, 16, 20, 298, 22, SD_X_INTERCEPT, BTN, T(S_MKX_INTERCEPT));
    mkx(CHK | BS_MULTILINE, 16, 44, 298, 12, SD_X_SIM, BTN, T(S_MKX_SIM));
    mkx(CHK | BS_MULTILINE, 16, 60, 298, 22, SD_X_LOOSE, BTN, T(S_MKX_LOOSE));
    mkx(SS_LEFT, 16, 90, 110, 10, NOID, STC, T(S_MKX_MOVE));
    mkx(COMBO, 130, 88, 180, 60, SD_X_MOVE, CMB, L"");
    mkx(BS_GROUPBOX, 8, 116, 314, 36, NOID, BTN, T(S_MKX_G_DIAG));
    mkx(CHK | BS_MULTILINE, 16, 130, 298, 12, SD_X_DEBUG, BTN, T(S_MKX_DEBUG));
    noteBox(SP_MKX, 8, 156, 314, 354, NOID, T(S_MKX_NOTE));
    mkx(BS_PUSHBUTTON | WS_TABSTOP, 8, 358, 120, 14, SD_X_BACK, BTN, T(S_MKX_BACK));   // 回到滑鼠鍵頁

    // ---- 畫面鏡像 ----
    auto mir = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_MIR, st, x, y, cx, cy, id, cls, text); };
    const DWORD COMBOEDIT = WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN | CBS_AUTOHSCROLL;
    mir(CHK, 8, 6, 314, 12, SD_R_MASTER, BTN, T(S_MIR_MASTER));
    mir(BS_GROUPBOX, 8, 19, 314, 63, NOID, BTN, T(S_MIR_G_GROUP));
    mir(SS_LEFT, 16, 33, 60, 10, NOID, STC, T(S_IMG_SEL));
    mir(COMBO, 80, 31, 150, 120, SD_R_SEL, CMB, L"");
    mir(BS_PUSHBUTTON | WS_TABSTOP, 234, 30, 38, 14, SD_R_ADD, BTN, T(S_GRP_ADD));
    mir(BS_PUSHBUTTON | WS_TABSTOP, 274, 30, 38, 14, SD_R_DEL, BTN, T(S_GRP_DEL));
    mir(CHK, 16, 47, 130, 12, SD_R_ENABLE, BTN, T(S_IMG_ENABLE));
    mir(SS_LEFT, 16, 63, 60, 10, NOID, STC, T(S_IMG_NAME));
    mir(HEXEDIT_PLAIN, 80, 61, 232, 12, SD_R_NAME, EDT, L"");
    mir(BS_GROUPBOX, 8, 84, 314, 49, NOID, BTN, T(S_MIR_G_SRC));
    mir(SS_LEFT, 16, 99, 10, 10, NOID, STC, L"X");
    mir(NUMEDIT, 28, 97, 48, 12, SD_R_SX, EDT, L"");
    mir(SS_LEFT, 84, 99, 10, 10, NOID, STC, L"Y");
    mir(NUMEDIT, 96, 97, 48, 12, SD_R_SY, EDT, L"");
    mir(SS_LEFT, 156, 99, 14, 10, NOID, STC, T(S_MIR_W));
    mir(NUMEDIT, 172, 97, 48, 12, SD_R_SW, EDT, L"");
    mir(SS_LEFT, 228, 99, 14, 10, NOID, STC, T(S_MIR_H));
    mir(NUMEDIT, 244, 97, 48, 12, SD_R_SH, EDT, L"");
    mir(SS_LEFT, 16, 115, 62, 10, NOID, STC, T(S_MIR_SCALE_MODE));
    mir(COMBO, 80, 113, 100, 60, SD_R_SCALEMODE, CMB, L"");
    mir(BS_PUSHBUTTON | WS_TABSTOP, 196, 112, 118, 14, SD_R_EDIT, BTN, T(S_MIR_EDIT));
    mir(BS_GROUPBOX, 8, 135, 314, 92, NOID, BTN, T(S_MIR_G_DST));
    mir(SS_LEFT, 16, 150, 10, 10, NOID, STC, L"X");
    mir(HEXEDIT_PLAIN, 28, 148, 48, 12, SD_R_DX, EDT, L"");
    mir(SS_LEFT, 84, 150, 10, 10, NOID, STC, L"Y");
    mir(HEXEDIT_PLAIN, 96, 148, 48, 12, SD_R_DY, EDT, L"");
    mir(SS_LEFT, 16, 165, 62, 10, NOID, STC, T(S_MAG_ZOOM));
    mir(COMBOEDIT, 80, 163, 60, 120, SD_R_ZOOM, CMB, L"");
    mir(SS_LEFT, 16, 180, 62, 10, NOID, STC, T(S_MAG_ALGO));
    mir(COMBO, 80, 178, 140, 60, SD_R_ALGO, CMB, L"");
    mir(SS_LEFT, 16, 195, 62, 10, NOID, STC, T(S_IMG_OPACITY));
    mir(COMBO, 80, 193, 60, 120, SD_R_OPACITY, CMB, L"");
    mir(CHK, 16, 207, 90, 12, SD_R_TOPMOST, BTN, T(S_MIR_TOPMOST));
    mir(CHK, 110, 207, 110, 12, SD_R_THROUGH, BTN, T(S_MIR_THROUGH));
    mir(CHK, 224, 207, 90, 12, SD_R_BORDER, BTN, T(S_MIR_BORDER));
    mir(BS_GROUPBOX, 8, 229, 314, 47, NOID, BTN, T(S_MIR_G_UPD));
    mir(SS_LEFT, 16, 244, 60, 10, NOID, STC, T(S_MAG_FPS));
    mir(COMBOEDIT, 80, 242, 60, 120, SD_R_FPS, CMB, L"");
    mir(SS_LEFT, 146, 244, 80, 10, NOID, STC, L"(1 ~ 60)");
    mir(CHK, 16, 256, 298, 12, SD_R_ONLYCHG, BTN, T(S_MIR_ONLYCHG));
    mir(BS_GROUPBOX, 8, 278, 314, 44, SD_RES_MIR, BTN, T(S_MAG_G_RESULT));
    mir(SS_LEFT, 16, 291, 298, 30, SD_R_INFO, STC, L"");
    noteBox(SP_MIR, 8, 302, 314, 374, NOID, T(S_MIR_NOTE), SD_RES_MIR, SD_R_INFO);

    // ---- 染色小幫手 ----
    auto dye = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_DYE, st, x, y, cx, cy, id, cls, text); };
    dye(BS_GROUPBOX, 8, 6, 314, 116, NOID, BTN, T(S_DYE_G_KEYS));
    static const int dyeKeyText[4] = { S_DYE_START, S_DYE_PREV, S_DYE_NEXT, S_DYE_STOP };
    for (int i = 0; i < 4; ++i) {
        dye(SS_LEFT, 16, 20 + i * 16, 134, 10, NOID, STC, T(dyeKeyText[i]));
        dye(COMBO, 154, 18 + i * 16, 90, 120, (WORD)(SD_D_KEY0 + i), CMB, L"");
    }
    dye(CHK, 16, 82, 298, 12, SD_D_BLOCK, BTN, T(S_DYE_BLOCK));
    dye(BS_PUSHBUTTON | WS_TABSTOP, 16, 98, 140, 14, SD_D_RESET, BTN, T(S_DYE_KEYRESET));
    dye(BS_GROUPBOX, 8, 126, 314, 34, NOID, BTN, T(S_DYE_G_MOVE));
    dye(SS_LEFT, 16, 140, 134, 10, NOID, STC, T(S_DYE_MOVE));
    dye(COMBO, 154, 138, 156, 60, SD_D_MOVE, CMB, L"");
    // 座標：兩欄 (左欄標籤 + 輸入框、右欄標籤 + 輸入框)，輸入框大小一致
    // 按鈕座標：一個分類框，裡面分「部位按鈕」「選擇顏色按鈕」兩段 (小標題用文字)，兩欄 (左欄標籤 + 輸入框、右欄標籤 + 輸入框)，輸入框大小一致
    dye(BS_GROUPBOX, 8, 164, 314, 120, NOID, BTN, T(S_DYE_G_BTNS));
    dye(SS_LEFT, 16, 178, 290, 10, NOID, STC, T(S_DYE_G_PART));
    dye(SS_LEFT, 24, 194, 80, 10, NOID, STC, T(S_DYE_PX0));
    dye(HEXEDIT_PLAIN, 106, 192, 44, 12, (WORD)SD_D_GEO0, EDT, L"");
    dye(SS_LEFT, 172, 194, 62, 10, NOID, STC, T(S_DYE_PY0));
    dye(HEXEDIT_PLAIN, 238, 192, 44, 12, (WORD)SD_D_GEO2, EDT, L"");
    dye(SS_LEFT, 24, 210, 80, 10, NOID, STC, T(S_DYE_PX1));
    dye(HEXEDIT_PLAIN, 106, 208, 44, 12, (WORD)SD_D_GEO1, EDT, L"");
    dye(SS_LEFT, 172, 210, 62, 10, NOID, STC, T(S_DYE_PDY));
    dye(HEXEDIT_PLAIN, 238, 208, 44, 12, (WORD)SD_D_GEO3, EDT, L"");
    dye(SS_LEFT, 16, 226, 290, 10, NOID, STC, T(S_DYE_G_SEL));
    dye(SS_LEFT, 24, 242, 80, 10, NOID, STC, L"X");
    dye(HEXEDIT_PLAIN, 106, 240, 44, 12, (WORD)SD_D_GEO4, EDT, L"");
    dye(SS_LEFT, 172, 242, 62, 10, NOID, STC, L"Y");
    dye(HEXEDIT_PLAIN, 238, 240, 44, 12, (WORD)SD_D_GEO5, EDT, L"");
    dye(BS_PUSHBUTTON | WS_TABSTOP, 16, 258, 140, 14, SD_D_GEORESET, BTN, T(S_DYE_GEORESET));
    dye(BS_PUSHBUTTON | WS_TABSTOP, 172, 258, 140, 14, SD_D_GEOEDIT, BTN, T(S_MIR_EDIT));
    noteBox(SP_DYE, 8, 288, 314, 354, NOID, T(S_DYE_KEYNOTE));
    dye(SS_LEFT, 8, 359, 314, 10, SD_D_HIDENOTE, STC, DyeHiddenNote());   // 紅字提示：從小幫手的齒輪開設定、小幫手被暫時隱藏時才有文字

    // ---- 其他 ----
    auto oth = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_OTHER, st, x, y, cx, cy, id, cls, text); };
    oth(SS_LEFT, 8, 12, 120, 10, NOID, STC, T(S_M_DBLCLICK));
    oth(COMBO, 132, 10, 190, 100, SD_O_DBL, CMB, L"");
    oth(SS_LEFT, 8, 32, 120, 10, NOID, STC, T(S_M_LANG));
    oth(COMBO, 132, 30, 190, 100, SD_O_LANG, CMB, L"");

    // ---- 關於 ----
    auto abt = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) { pg(SP_ABOUT, st, x, y, cx, cy, id, cls, text); };
    std::wstring verText = L"Mabinogi Client Manager  v" APP_VERSION_WSTR;
    const DWORD LOGEDIT = ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL | WS_VSCROLL | WS_HSCROLL | WS_BORDER | WS_TABSTOP;
    abt(BS_GROUPBOX, 8, 6, 314, 182, NOID, BTN, T(S_ABOUT_GROUP));
    abt(SS_LEFT, 14, 18, 302, 10, NOID, STC, verText.c_str());
    abt(SS_LEFT | SS_NOTIFY, 14, 29, 175, 10, AB_LINK, STC, APP_URL_WSTR);   // 版本號下一行：GitHub 連結 (點了開啟網址)
    abt(SS_LEFT, 14, 44, 302, 134, NOID, STC, T(S_ABOUT_TEXT));
    abt(BS_GROUPBOX, 8, 190, 314, 178, NOID, BTN, T(S_MON_DEBUG));
    abt(LOGEDIT, 14, 202, 302, 138, AB_LOG, EDT, L"");
    abt(BS_PUSHBUTTON | WS_TABSTOP, 14, 344, 50, 14, AB_COPY, BTN, T(S_DLG_COPY));
    abt(BS_PUSHBUTTON | WS_TABSTOP, 68, 344, 64, 14, AB_PAUSE, BTN, T(S_DLG_STOP_UPDATE));

    // ---- 確定 / 取消 / 套用 (每頁都顯示) ----
    raw(-1, BS_DEFPUSHBUTTON | WS_TABSTOP, 256, 382, 48, 14, IDOK, BTN, T(S_DLG_OK));
    raw(-1, BS_PUSHBUTTON | WS_TABSTOP, 308, 382, 48, 14, IDCANCEL, BTN, T(S_DLG_CANCEL));
    raw(-1, BS_PUSHBUTTON | WS_TABSTOP, 360, 382, 48, 14, MD_APPLY, BTN, T(S_DLG_APPLY));
    t[cditPos] = (WORD)n;
}

static void ShowSettingsDialog(int page = -1) {
    if (g_setDlg) {
        if (page >= 0) PostMessageW(g_setDlg, WM_SD_SELPAGE, (WPARAM)page, 0);
        SetForegroundWindow(g_setDlg);
        return;
    }
    SetCtx ctx;
    ctx.before = CaptureOv();   // 開啟視窗時的監控設定 (按取消時回復)
    ctx.sw[0] = ctx.sw[1] = ctx.sw[2] = NULL;
    ctx.imgSw = NULL;
    ctx.noteSw[0] = ctx.noteSw[1] = ctx.noteSw[2] = NULL;
    ctx.magSw = NULL;
    ctx.tmSw[0] = ctx.tmSw[1] = ctx.tmSw[2] = NULL;
    ctx.tmrSel = 0;
    ctx.tmrTab = 0;
    ctx.dragIdx = -1;
    ctx.insertPos = -1;
    ctx.page = (page >= 0 && page < SP_COUNT) ? page : SP_WINDOW;
    ctx.imgSel = 0;
    ctx.mirSel = 0;
    ctx.font = NULL;
    ctx.linkFont = NULL;
    ctx.paused = false;
    ctx.reopen = false;
    ctx.hasPos = false;
    ctx.keep = false;
    if (!g_dragListMsg) g_dragListMsg = RegisterWindowMessageW(L"commctrl_DragListMsg");
    if (!g_msgTaskbarBtn) g_msgTaskbarBtn = RegisterWindowMessageW(L"TaskbarButtonCreated");
    g_monDlgOpen = true;
    DyeHideForSettings();
    g_magBack = g_mag;
    g_mkBack = g_mk;
    INT_PTR dlgResult = IDCANCEL;
    for (;;) {
        ctx.monBase = CaptureOv();
        ctx.base = CaptureSetVals();
        ctx.lastLog.clear();
        ctx.reopen = false;
        ctx.pageOf.clear();
        ctx.insertPos = -1;
        std::vector<WORD> t;
        BuildSettingsTemplate(t, &ctx);
        INT_PTR r = DialogBoxIndirectParamW(g_hInst, (LPCDLGTEMPLATEW)t.data(), g_hWnd, SettingsDlgProc, (LPARAM)&ctx);
        dlgResult = r;
        if (!(r == IDRETRY && ctx.reopen)) break;
    }
    g_monDlgOpen = false;
    DyeShowAfterSettings();
    g_monPreview = false;
    if (dlgResult != IDOK) {   // 取消：放大鏡 / 滑鼠鍵回復成上次套用的內容
        g_mag = g_magBack;
        g_mk = g_mkBack;
        MagSync();
        MkSync();
    }
    g_mirPreview = false;
    MirUpdateVisibility();
    g_ovDebug = false;
    OverlayRefresh();   // 關閉後依「只在遊戲前景時顯示」等設定重新判斷
}

// ---------------------------------------------------------------------------
//  染色小幫手：在遊戲的染色視窗中，找出色盤上「取樣點剛好落在目標顏色」的游標位置。
//
//  流程 (按 Home 或視窗上的「開始」)：
//   1. 擷取遊戲客戶區，找 256x256 的 1 px 黑框 (色盤，內部 254x254)。
//   2. 游標移到色盤外，等畫面穩定後擷取「乾淨的色盤」(沒有取樣標記)。
//   3. 游標移到色盤中心再擷取：遊戲會在 5 (或 1) 個取樣點畫出「3x3 放大預覽框」(24x24，
//      白框 + 黑框 + 3x3 格，中心格外圍再加一圈白框)，框的左上角 +(-6, +29) 就是取樣點。
//      每個取樣點都用「預覽框 3x3 格的顏色 = 乾淨色盤上該點的 3x3 鄰域」驗證。
//      偏移 = 取樣點 - 游標 (各點都獨立量測，不假設其中一點就是游標)。
//   4. 對色盤上每個游標位置，由各偏移取出取樣色與目標色比對，依符合數排序。
//   5. 把游標移到結果位置；移動後再讀一次預覽框的實際取樣色來驗證。
//  座標一律以遊戲客戶區為基準，只在擷取與移動游標時換算成螢幕座標。
// ---------------------------------------------------------------------------
enum { DYE_MODE_NORMAL = 0, DYE_MODE_NEAR = 1, DYE_MODE_AUTO = 2 };
static const int kDyeWheel = 254;       // 色盤內部大小 (外框 256)
static const int kDyeBox = 24;          // 取樣預覽框大小
static const int kDyeMaxHits = 100;       // 搜尋結果只保留最符合的筆數
static const int kDyeAuto = -32768;     // 視窗位置：自動 (遊戲所在螢幕的正中間)
static const double kDyeNearFixedRGB = 20.0;   // 「最多接近色」使用的固定距離 (歐式距離；其他公式由它換算)
static const int kDyeSlots = 10;        // 歷史色的數量
static const int kDyeFavN = 11;         // 常用色的數量

struct DyeCfg {
    int mode;            // 0 一般 / 1 近似 / 2 自動挑選
    int count;           // 取樣點數：1 (單一選色) 或 5 (五色選色)
    int target;          // 目標顏色 0xRRGGBB
    int fav[kDyeFavN];   // 常用色
    int hist[kDyeSlots]; // 歷史色 (最新的在前面)
    int histN;           // 歷史色的數量
    int nearMode;        // 近似模式：0 最近似結果 / 1 最多接近色 / 2 自訂接近色
    int nearDist;        // 自訂接近色的距離 (以歐式距離表示，1 ~ 100)；Redmean = 距離 x √3，Lab ΔE = 距離 / 4.5
    int nearNeed;        // 自訂接近色：至少要有幾個取樣點接近 (2..4，單一選色時不適用)
    int autoPart;        // 自動挑選換色盤時點的部位：0..5 = A..F
    int autoNeed;        // 自動挑選至少要有幾個取樣點符合 (2..4)
    int autoClick;       // 符合後自動點擊色盤
    int autoMaxTry;      // 自動挑選最多重試幾次 (0 = 無限)
    int moveMode;        // 游標移動：0 = SetCursorPos，1 = SendInput
    int nearAlgo;        // 近似模式的色差算法：0 = RGB 歐氏距離，1 = redmean，2 = Lab ΔE (CIEDE2000)
        int partX0, partX1, partY0, partDY;   // 部位按鈕中心 (相對色盤內部左上角)
    int selX, selY;      // 「選擇顏色」按鈕中心 (相對色盤內部左上角)
    int winX, winY;      // 視窗位置 (kDyeAuto = 自動置中)
};
static DyeCfg g_dye;
static int DyeMoveGet() { return g_dye.moveMode; }
static void DyeMoveSet(int v) { g_dye.moveMode = v; }
static void DyeGeoGet(int v[6]) {
    v[0] = g_dye.partX0; v[1] = g_dye.partX1; v[2] = g_dye.partY0; v[3] = g_dye.partDY; v[4] = g_dye.selX; v[5] = g_dye.selY;
}
static void DyeGeoSet(int i, int val) {
    int* p[6] = { &g_dye.partX0, &g_dye.partX1, &g_dye.partY0, &g_dye.partDY, &g_dye.selX, &g_dye.selY };
    *p[i] = val;
}
static const int kDyeFavDef[kDyeFavN] = { 0xFFFFFF, 0x000000, 0x808080, 0xFF0000, 0xFF8000, 0xFFFF00, 0x00FF00, 0x00A2E8, 0x0000FF, 0x4B0082, 0x8F00FF };

struct DyeImg {
    int w, h;
    std::vector<unsigned> px;
    DyeImg() : w(0), h(0) {}
    unsigned at(int x, int y) const { return px[(size_t)y * w + x] & 0xFFFFFFu; }
};

struct DyeOff { int dx, dy; };
struct DyeHit { short x, y; unsigned char accord; int score; };

struct DyeState {
    bool valid;
    int wx, wy;                  // 色盤內部左上角 (客戶區座標)
    DyeImg base;                 // 乾淨色盤 254x254
    std::vector<DyeOff> offs;    // 各取樣點相對游標的偏移 (順序同遊戲下方的 1~5)
    std::vector<DyeHit> hits;
    int idx;
    unsigned cur[5];             // 目前位置各取樣點的顏色
    int curN;
    DyeState() : valid(false), wx(0), wy(0), idx(0), curN(0) { for (int i = 0; i < 5; ++i) cur[i] = 0; }
};
static DyeState g_dyeSt;

static HWND g_dyeWnd = NULL;
static HHOOK g_dyeHook = NULL;
static HFONT g_dyeFont = NULL, g_dyeFontS = NULL;
static HWND g_dyeEdit = NULL, g_dyeEdit2 = NULL;
static int g_dyeDpi = 96;
static bool g_dyeSetEdit = false;
static HANDLE g_dyeThread = NULL;
static std::atomic<bool> g_dyeBusy(false);
static std::atomic<bool> g_dyeCancel(false);
static int g_dyeCmd = 0;                 // 1 = 開始 / 2 = 下一個 / 3 = 上一個
static std::mutex g_dyeMx;
struct DyeMsg { int id, a, b, c, d; };   // 字串編號 + 數字參數：顯示時才依目前語言組成文字
static std::vector<DyeMsg> g_dyeStatus;
static bool g_dyeKeyDown[256];
static std::wstring g_dyeMonitor;        // 小幫手視窗所在螢幕的裝置名稱 (空白 = 主螢幕)
static bool g_dyePlaced = false;         // 這次動作是否把游標放到了結果的位置
static bool g_dyeClicked = false;        // 這次動作是否已經自動點擊 (顏色已選好)
static HWND g_dyeTipWnd = NULL;          // 色塊的提示視窗
static int g_dyeTipId = 0;               // 目前滑鼠停在哪個按鈕上
static wchar_t g_dyeTipText[400];
static bool g_dyeTrack = false;          // 是否正在追蹤滑鼠離開
static WNDPROC g_dyeEditProc = NULL;     // 輸入框原本的視窗程序 (子類別化)
static int g_dyeFavOld[kDyeFavN];       // 右鍵存入常用色前的舊顏色 (只放在記憶體，用來還原誤存)
static bool g_dyeFavOldValid[kDyeFavN];
static int g_dyeStatH = 0;               // 狀態區高度 (像素)
static const UINT WM_DYE_STATUS = WM_APP + 71;
static const UINT WM_DYE_KEY = WM_APP + 72;

// ---- 設定 ----
static std::wstring DyeTrim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t')) ++a;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t')) --b;
    return s.substr(a, b - a);
}

// 以逗號分隔的 6 位 16 進位顏色清單；回傳解析出的數量
static int DyeParseList(const std::wstring& s, int* out, int maxN) {
    int n = 0;
    size_t i = 0;
    while (n < maxN && i <= s.size()) {
        size_t j = s.find(L',', i);
        if (j == std::wstring::npos) j = s.size();
        std::wstring tok = DyeTrim(s.substr(i, j - i));
        unsigned v;
        if (!tok.empty() && ParseHex6(tok.c_str(), &v)) out[n++] = (int)(v & 0xFFFFFF);
        if (j >= s.size()) break;
        i = j + 1;
    }
    return n;
}

static std::wstring DyeJoinList(const int* a, int n) {
    std::wstring r;
    for (int i = 0; i < n; ++i) {
        if (i) r += L",";
        r += Hex6((unsigned)a[i]);
    }
    return r;
}

static void DyeLoadSettings() {
    ZeroMemory(g_dyeKeyDown, sizeof(g_dyeKeyDown));
    ZeroMemory(g_dyeKeyEat, sizeof(g_dyeKeyEat));
    g_dye.mode = IniInt(L"DyeMode", 0, 0, 2);
    g_dye.count = IniInt(L"DyeCount", 5, 1, 5) == 1 ? 1 : 5;
    g_dye.target = (int)IniColor(L"DyeTarget", 0xFFFFFFu);
    int fav[kDyeFavN];
    int nf = DyeParseList(IniStrS(L"Settings", L"DyeFavorite", 400), fav, kDyeFavN);
    for (int i = 0; i < kDyeFavN; ++i) g_dye.fav[i] = i < nf ? fav[i] : kDyeFavDef[i];
    g_dye.histN = DyeParseList(IniStrS(L"Settings", L"DyeHistory", 400), g_dye.hist, kDyeSlots);
    for (int i = g_dye.histN; i < kDyeSlots; ++i) g_dye.hist[i] = -1;
    g_dye.nearMode = IniInt(L"DyeNearMode", 0, 0, 2);
    g_dye.nearDist = IniInt(L"DyeNearDist", 20, 1, 100);
    g_dye.nearNeed = IniInt(L"DyeNearNeed", 2, 2, 4);
    if (g_dye.count == 1) {   // 單一選色：沒有自動挑選，近似模式也沒有「最多接近色」
        if (g_dye.mode == DYE_MODE_AUTO) g_dye.mode = DYE_MODE_NORMAL;
        if (g_dye.nearMode == 1) g_dye.nearMode = 0;
    }
    g_dye.autoPart = IniInt(L"DyeAutoPart", 0, 0, 5);
    g_dye.autoNeed = IniInt(L"DyeAutoNeed", 2, 2, 4);
    g_dye.autoClick = IniInt(L"DyeAutoClick", 0, 0, 1);
    g_dye.autoMaxTry = IniInt(L"DyeAutoMaxTry", 30, 0, 999);
    g_dye.moveMode = IniInt(L"DyeMoveMode", 1, 0, 1);
    g_dye.nearAlgo = IniInt(L"DyeNearAlgo", 0, 0, 2);
    g_dyeKey[0] = IniInt(kDyeKeyIni[0], kDyeKeyDef[0], 1, 254);
    g_dyeKey[1] = IniInt(kDyeKeyIni[1], kDyeKeyDef[1], 1, 254);
    g_dyeKey[2] = IniInt(kDyeKeyIni[2], kDyeKeyDef[2], 1, 254);
    g_dyeKey[3] = IniInt(kDyeKeyIni[3], kDyeKeyDef[3], 1, 254);
    g_dyeKeyBlock = IniInt(L"DyeKeyBlock", 0, 0, 1);
    g_dye.partX0 = IniInt(kDyeGeoIni[0], kDyeGeoDef[0], kDyeGeoLo[0], kDyeGeoHi[0]);
    g_dye.partX1 = IniInt(kDyeGeoIni[1], kDyeGeoDef[1], kDyeGeoLo[1], kDyeGeoHi[1]);
    g_dye.partY0 = IniInt(kDyeGeoIni[2], kDyeGeoDef[2], kDyeGeoLo[2], kDyeGeoHi[2]);
    g_dye.partDY = IniInt(kDyeGeoIni[3], kDyeGeoDef[3], kDyeGeoLo[3], kDyeGeoHi[3]);
    g_dye.selX = IniInt(kDyeGeoIni[4], kDyeGeoDef[4], kDyeGeoLo[4], kDyeGeoHi[4]);
    g_dye.selY = IniInt(kDyeGeoIni[5], kDyeGeoDef[5], kDyeGeoLo[5], kDyeGeoHi[5]);
    g_dyeMonitor = IniStrS(L"Settings", L"DyeMonitor", 64);
    g_dye.winX = IniInt(L"DyeWindowX", kDyeAuto, kDyeAuto, 32767);
    g_dye.winY = IniInt(L"DyeWindowY", kDyeAuto, kDyeAuto, 32767);
}

static void DyeSaveAll() {
    SaveInt(L"DyeMode", g_dye.mode);
    SaveInt(L"DyeCount", g_dye.count);
    SaveString(L"DyeTarget", Hex6((unsigned)g_dye.target));
    SaveString(L"DyeFavorite", DyeJoinList(g_dye.fav, kDyeFavN));
    SaveString(L"DyeHistory", DyeJoinList(g_dye.hist, g_dye.histN));
    SaveInt(L"DyeNearMode", g_dye.nearMode);
    SaveInt(L"DyeNearDist", g_dye.nearDist);
    SaveInt(L"DyeNearNeed", g_dye.nearNeed);
    SaveInt(L"DyeAutoPart", g_dye.autoPart);
    SaveInt(L"DyeAutoNeed", g_dye.autoNeed);
    SaveInt(L"DyeAutoClick", g_dye.autoClick);
    SaveInt(L"DyeAutoMaxTry", g_dye.autoMaxTry);
}

static void DyeStatusSet(const std::vector<DyeMsg>& m) {
    {
        std::lock_guard<std::mutex> lk(g_dyeMx);
        g_dyeStatus = m;
    }
    if (g_dyeWnd) PostMessageW(g_dyeWnd, WM_DYE_STATUS, 0, 0);
}

// id < 0 = 清除 (回到初始訊息)
static void DyeStatus(int id, int a = 0, int b = 0, int c = 0, int d = 0) {
    std::vector<DyeMsg> m;
    if (id >= 0) {
        DyeMsg x = { id, a, b, c, d };
        m.push_back(x);
    }
    DyeStatusSet(m);
}

static std::wstring DyeFmt(const wchar_t* fmt, int a = 0, int b = 0, int c = 0, int d = 0) {
    wchar_t buf[512];
    wsprintfW(buf, fmt, a, b, c, d);
    return buf;
}

// 目前的狀態文字 (依目前語言)
static std::wstring DyeStatusText() {
    std::vector<DyeMsg> m;
    {
        std::lock_guard<std::mutex> lk(g_dyeMx);
        m = g_dyeStatus;
    }
    std::wstring r;
    for (size_t i = 0; i < m.size(); ++i) r += DyeFmt(T(m[i].id), m[i].a, m[i].b, m[i].c, m[i].d);
    if (r.empty()) r = T(S_DYE_READY);
    static const wchar_t* const token[4] = { L"{start}", L"{prev}", L"{next}", L"{stop}" };
    for (int i = 0; i < 4; ++i) {   // 代號換成目前設定的按鍵名稱
        const std::wstring name = DyeKeyName(g_dyeKey[i]);
        for (size_t p = r.find(token[i]); p != std::wstring::npos; p = r.find(token[i], p + name.size())) r.replace(p, wcslen(token[i]), name);
    }
    return r;
}

static void DyeHex(int rgb, wchar_t* out /* >= 8 */) {
    wsprintfW(out, L"#%02X%02X%02X", (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

static bool DyeParseHex(const wchar_t* s, int* rgb) {
    unsigned v;
    if (!ParseHex6(s, &v)) return false;
    *rgb = (int)(v & 0xFFFFFF);
    return true;
}

static void DyePushHistory(int rgb) {
    int tmp[kDyeSlots];
    int n = 0;
    tmp[n++] = rgb;
    for (int i = 0; i < g_dye.histN && n < kDyeSlots; ++i)
        if (g_dye.hist[i] != rgb) tmp[n++] = g_dye.hist[i];
    for (int i = 0; i < kDyeSlots; ++i) g_dye.hist[i] = i < n ? tmp[i] : -1;
    g_dye.histN = n;
}

// ---- 擷取 / 輸入 ----
static bool DyeGrab(int sx, int sy, int w, int h, DyeImg& out) {
    if (w <= 0 || h <= 0) return false;
    HDC sdc = GetDC(NULL);
    if (!sdc) return false;
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = NULL;
    HBITMAP dib = CreateDIBSection(sdc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    bool ok = false;
    if (mdc && dib && bits) {
        HGDIOBJ old = SelectObject(mdc, dib);
        ok = BitBlt(mdc, 0, 0, w, h, sdc, sx, sy, SRCCOPY) != 0;
        SelectObject(mdc, old);
        if (ok) {
            out.w = w;
            out.h = h;
            out.px.assign((const unsigned*)bits, (const unsigned*)bits + (size_t)w * h);
        }
    }
    if (dib) DeleteObject(dib);
    if (mdc) DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    return ok;
}

static bool DyeSleep(DWORD ms) {
    DWORD t = GetTickCount();
    while (GetTickCount() - t < ms) {
        if (g_dyeCancel) return false;
        Sleep(10);
    }
    return !g_dyeCancel;
}

// 等畫面穩定 (連續兩次擷取相同)；逾時就用最後一張
// cmp 有指定時，只用這個範圍判斷是否穩定 (範圍外可能是半透明介面後面一直在動的遊戲畫面)
static bool DyeSameImg(const DyeImg& a, const DyeImg& b, const RECT* cmp) {
    if (!cmp) return a.px == b.px;
    for (int y = cmp->top; y < cmp->bottom; ++y)
        if (memcmp(&a.px[(size_t)y * a.w + cmp->left], &b.px[(size_t)y * b.w + cmp->left], (size_t)(cmp->right - cmp->left) * sizeof(unsigned)) != 0) return false;
    return true;
}

static bool DyeGrabStable(int sx, int sy, int w, int h, DyeImg& out, DWORD minDelay, DWORD timeout, const RECT* cmp = NULL) {
    if (!DyeSleep(minDelay)) return false;
    DyeImg a;
    if (!DyeGrab(sx, sy, w, h, a)) return false;
    DWORD t0 = GetTickCount();
    for (;;) {
        if (!DyeSleep(40)) return false;
        DyeImg b;
        if (!DyeGrab(sx, sy, w, h, b)) return false;
        if (DyeSameImg(a, b, cmp) || GetTickCount() - t0 > timeout) {
            out = b;
            return true;
        }
        a = b;
    }
}

static void DyeMove(int x, int y) {
    if (g_dye.moveMode == 1) {   // 用 SendInput 產生真正的滑鼠移動事件 (遊戲才會更新取樣標記)
        int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (vw > 0 && vh > 0) {
            int ax = std::max(vx, std::min(vx + vw - 1, x)), ay = std::max(vy, std::min(vy + vh - 1, y));
            INPUT in;
            ZeroMemory(&in, sizeof(in));
            in.type = INPUT_MOUSE;
            in.mi.dx = (LONG)(((long long)(ax - vx) * 65536 + vw - 1) / vw);
            in.mi.dy = (LONG)(((long long)(ay - vy) * 65536 + vh - 1) / vh);
            in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            SendInput(1, &in, sizeof(INPUT));
            Sleep(15);
        }
    }
    // 絕對座標換算會有 1 px 的誤差，而取樣是逐像素的：最後用 SetCursorPos 修正到精確的位置
    for (int i = 0; i < 3; ++i) {
        POINT p;
        if (GetCursorPos(&p) && p.x == x && p.y == y) break;
        SetCursorPos(x, y);
        Sleep(10);
    }
}

// 把視窗帶到前景 (先接上目前前景視窗的輸入執行緒，才不會被系統擋下)
static void DyeFocusWindow(HWND h) {
    if (!h || !IsWindow(h)) return;
    if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
    HWND fg = GetForegroundWindow();
    if (fg == h) return;
    DWORD myTid = GetCurrentThreadId(), fgTid = fg ? GetWindowThreadProcessId(fg, NULL) : 0;
    bool att = fgTid && fgTid != myTid && AttachThreadInput(myTid, fgTid, TRUE);
    SetForegroundWindow(h);
    if (att) AttachThreadInput(myTid, fgTid, FALSE);
}

static void DyeClickHere() {
    INPUT in;
    ZeroMemory(&in, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    SendInput(1, &in, sizeof(INPUT));
    Sleep(50);
    in.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(1, &in, sizeof(INPUT));
}

static void DyeClickAt(int x, int y) {
    DyeMove(x, y);
    DyeSleep(100);
    DyeClickHere();
    DyeSleep(150);
}

// 小幫手視窗是否蓋住了螢幕上的某個區域
static bool DyeWindowCovers(const RECT& screenRect) {
    if (!g_dyeWnd || !IsWindowVisible(g_dyeWnd)) return false;
    RECT wr, ir;
    if (!GetWindowRect(g_dyeWnd, &wr)) return false;
    return IntersectRect(&ir, &wr, &screenRect) != 0;
}

// ---- 偵測 ----
// 找色盤：256x256 的 1 px 純黑框。回傳內部左上角 (客戶區座標)
static bool DyeFindWheel(const DyeImg& im, int* ox, int* oy) {
    const int W = im.w, H = im.h;
    if (W < 258 || H < 258) return false;
    std::vector<unsigned short> hr((size_t)W * H), vr((size_t)W * H);
    for (int y = H - 1; y >= 0; --y) {
        for (int x = W - 1; x >= 0; --x) {
            size_t i = (size_t)y * W + x;
            unsigned p = im.px[i];
            bool k = ((p >> 16) & 255) <= 1 && ((p >> 8) & 255) <= 1 && (p & 255) <= 1;
            hr[i] = k ? (unsigned short)(std::min(65000, (x + 1 < W ? (int)hr[i + 1] : 0) + 1)) : 0;
            vr[i] = k ? (unsigned short)(std::min(65000, (y + 1 < H ? (int)vr[i + W] : 0) + 1)) : 0;
        }
    }
    for (int y = 0; y + 256 <= H; ++y) {
        for (int x = 0; x + 256 <= W; ++x) {
            size_t i = (size_t)y * W + x;
            if (hr[i] < 256 || vr[i] < 256) continue;
            if (hr[(size_t)(y + 255) * W + x] < 256 || vr[(size_t)y * W + x + 255] < 256) continue;
            // 內部不能整片都是黑的
            unsigned c1 = im.at(x + 1, y + 1), c2 = im.at(x + 128, y + 128), c3 = im.at(x + 200, y + 60);
            if (c1 == 0 && c2 == 0 && c3 == 0) continue;
            *ox = x + 1;
            *oy = y + 1;
            return true;
        }
    }
    return false;
}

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
        KillTimer(w, 1);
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
        if (wp == 1 && g_dyeEdDirty) {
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
    SetTimer(g_dyeEdWnd, 1, 16, NULL);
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

// ---- 搜尋 ----
// 一般：取樣色要和目標色完全相同。近似：nearKind 0 = 依最接近的取樣色排序，1 / 2 = 依「差距在 th 以內」的取樣點數排序；
// 差距的算法由 algo 決定 (見 DyeColorDist)，th 是該算法尺度下的門檻 (見 DyeNearThreshold)。
static void DyeSearch(const DyeImg& base, const std::vector<DyeOff>& offs, int target, int mode, int nearKind, double th, int minAcc, int algo, std::vector<DyeHit>& hits) {
    hits.clear();
    const int n = (int)offs.size();
    if (n == 0) return;
    const int tr = (target >> 16) & 255, tg = (target >> 8) & 255, tb = target & 255;
    const bool near_ = mode == DYE_MODE_NEAR;
    std::vector<float> dm;   // 近似模式：色盤上每個像素與目標色的差距 (每個像素只算一次)
    if (near_) {
        dm.resize((size_t)kDyeWheel * kDyeWheel);
        DyeLab labT = DyeToLab(target);
        for (int y = 0; y < kDyeWheel; ++y)
            for (int x = 0; x < kDyeWheel; ++x) dm[(size_t)y * kDyeWheel + x] = (float)DyeColorDist(algo, (int)base.at(x, y), target, labT);
    }
    for (int y = 0; y < kDyeWheel; ++y) {
        for (int x = 0; x < kDyeWheel; ++x) {
            bool ok = true;
            int acc = 0;
            long long totI = 0;
            double best = 1e18;
            for (int k = 0; k < n; ++k) {
                int sx = x + offs[k].dx, sy = y + offs[k].dy;
                if (sx < 0 || sy < 0 || sx >= kDyeWheel || sy >= kDyeWheel) {
                    ok = false;
                    break;
                }
                if (near_) {
                    double d = dm[(size_t)sy * kDyeWheel + sx];
                    if (d <= th) ++acc;
                    if (d < best) best = d;
                } else {
                    unsigned p = base.at(sx, sy);
                    int dr = (int)((p >> 16) & 255) - tr, dg = (int)((p >> 8) & 255) - tg, db = (int)(p & 255) - tb;
                    long long d2 = (long long)dr * dr + (long long)dg * dg + (long long)db * db;
                    if (d2 == 0) ++acc;
                    totI += d2;
                }
            }
            if (!ok) continue;
            if (acc < std::max(1, minAcc) && !(near_ && nearKind == 0)) continue;
            DyeHit h;
            h.x = (short)x;
            h.y = (short)y;
            h.accord = (unsigned char)acc;
            h.score = near_ ? (int)std::min(best * 100.0, 2000000000.0) : (int)std::min<long long>(totI, 2000000000LL);
            hits.push_back(h);
        }
    }
    const bool byScoreOnly = near_ && nearKind == 0;
    std::sort(hits.begin(), hits.end(), [byScoreOnly](const DyeHit& a, const DyeHit& b) {
        if (!byScoreOnly && a.accord != b.accord) return a.accord > b.accord;
        if (a.score != b.score) return a.score < b.score;
        if (a.y != b.y) return a.y < b.y;
        return a.x < b.x;
    });
    if ((int)hits.size() > kDyeMaxHits) {
        hits.resize(kDyeMaxHits);
        hits.shrink_to_fit();
    }
}

// ---- 取得色盤與取樣偏移 ----
// 回傳 0 = 成功，否則為錯誤訊息的字串編號 (-1 = 被停止，-2 = 已顯示訊息)
static int DyeAcquire(const DyeCfg& c) {
    HWND gh = MirGameWindow();
    if (!gh) return S_DYE_E_NOGAME;
    if (IsIconic(gh)) return S_DYE_E_MIN;
    if (MirIsExclusive(gh)) return S_DYE_E_EXCL;
    if (GetForegroundWindow() != gh) {
        DyeFocusWindow(gh);
        if (!DyeSleep(200)) return -1;
    }
    POINT org;
    int cw, ch;
    if (!MirClient(gh, &org, &cw, &ch)) return S_DYE_E_NOGAME;
    DyeImg full;
    if (!DyeGrab(org.x, org.y, cw, ch, full)) return S_DYE_E_CAP;
    int wx = 0, wy = 0;
    bool wheel = DyeFindWheel(full, &wx, &wy);
    // 遊戲在背景時收不到滑鼠移動，仍認為游標停在色盤上，畫出的取樣標記 / 游標圖示可能蓋住黑框：
    // 把游標移到客戶區角落 (避開小幫手視窗) 讓標記消失後再找一次
    for (int k = 0; !wheel && k < 4; ++k) {
        const int kIn = 24;   // 離邊緣的距離 (大於限制滑鼠移動範圍的預設值)
        POINT p = { org.x + ((k == 1 || k == 2) ? cw - kIn : kIn), org.y + ((k & 1) ? ch - kIn : kIn) };
        RECT wr;
        if (g_dyeWnd && GetWindowRect(g_dyeWnd, &wr) && PtInRect(&wr, p)) continue;
        DyeMove(p.x, p.y);
        if (!DyeSleep(200)) return -1;
        if (!DyeGrab(org.x, org.y, cw, ch, full)) return S_DYE_E_CAP;
        wheel = DyeFindWheel(full, &wx, &wy);
    }
    if (!wheel) return S_DYE_E_NOWHEEL;
    RECT wheelRect = { org.x + wx, org.y + wy, org.x + wx + kDyeWheel, org.y + wy + kDyeWheel };
    if (DyeWindowCovers(wheelRect)) return S_DYE_E_COVER;

    // 乾淨的色盤：游標移到色盤外 (取樣標記只在游標位於色盤上時才會出現)
    int offX = org.x + std::max(4, wx - 100), offY = org.y + wy + 10;
    DyeMove(offX, offY);
    DyeImg base;
    if (!DyeGrabStable(org.x + wx, org.y + wy, kDyeWheel, kDyeWheel, base, 120, 1500)) return -1;

    // 游標移到色盤中心：量測各取樣點
    int cx = org.x + wx + kDyeWheel / 2, cy = org.y + wy + kDyeWheel / 2;
    DyeMove(cx, cy);
    DyeImg mk;
    if (!DyeGrabStable(org.x + wx, org.y + wy, kDyeWheel, kDyeWheel, mk, 150, 1500)) return -1;
    POINT cp;
    GetCursorPos(&cp);
    int mx = cp.x - (org.x + wx), my = cp.y - (org.y + wy);   // 游標在色盤內的實際位置

    std::vector<DyeBox> boxes;
    DyeFindBoxes(mk, boxes);
    if ((int)boxes.size() < c.count) DyeFindBoxesRelaxed(mk, boxes, c.count);   // 取樣點靠得很近：補上被蓋住一部分的預覽框
    std::vector<DyeOff> offs;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const DyeBox& b = boxes[i];
        int sx = b.bx - 6, sy = b.by + 29;
        if (b.score < 1.0) {   // 被蓋住一部分的預覽框：中心格的顏色要等於色盤上該取樣點的顏色 (中心格也被蓋住時，要求框線符合度夠高)
            if (sx < 0 || sy < 0 || sx >= kDyeWheel || sy >= kDyeWheel) continue;
            int same = 0;
            for (int yy = 9; yy <= 14; ++yy)
                for (int xx = 9; xx <= 14; ++xx)
                    if (mk.at(b.bx + xx, b.by + yy) == base.at(sx, sy)) ++same;
            if (same < 24 && b.score < 0.7) continue;
        }
        int sc = b.score < 1.0 ? 9 : DyePatchScore(base, sx, sy, b);
        if (sc < 9) {   // 預期位置不符：附近找 3x3 完全相符的位置
            int bestSc = -1, bx2 = sx, by2 = sy;
            for (int yy = sy - 10; yy <= sy + 10; ++yy)
                for (int xx = sx - 10; xx <= sx + 10; ++xx) {
                    int s2 = DyePatchScore(base, xx, yy, b);
                    if (s2 > bestSc) {
                        bestSc = s2;
                        bx2 = xx;
                        by2 = yy;
                    }
                }
            if (bestSc < 9) continue;
            sx = bx2;
            sy = by2;
        }
        DyeOff o;
        o.dx = sx - mx;
        o.dy = sy - my;
        offs.push_back(o);
        if ((int)offs.size() >= c.count) break;
    }
    if (offs.empty()) return S_DYE_E_NOMARK;
    if ((int)offs.size() < c.count) {
        g_dyeSt.hits.clear();
        DyeStatus(S_DYE_E_FEWMARK, (int)offs.size(), c.count);
        return -2;   // 已顯示訊息
    }
    DyeOrderOffs(offs);
    g_dyeSt.valid = true;
    g_dyeSt.wx = wx;
    g_dyeSt.wy = wy;
    g_dyeSt.base = base;
    g_dyeSt.offs = offs;
    g_dyeSt.hits.clear();
    g_dyeSt.idx = 0;
    g_dyeSt.curN = 0;
    return 0;
}

// 游標移到結果位置後，用遊戲畫出的取樣標記做「閉環修正」，再驗證顏色。
// 遊戲畫標記用的是它自己的游標位置，和 Windows 的游標位置可能差 1~2 px (例如游標被 SetCursorPos 修正過)，
// 所以讀回預覽框的實際位置，和預期位置比對，差多少就把游標移回多少 (最多 4 次)。
// 驗證：每個預覽框中心格的實際顏色，要和預測的取樣色 (g_dyeSt.cur) 相同，與目標顏色是否接近無關。
// 回傳：0 = 一致，1 = 有取樣點的實際顏色和預測不同，-1 = 讀不到畫面，-2 = 沒有取樣標記，-3 = 預覽框看不到 (無法驗證)
static int DyeSettle(const DyeCfg& c, const POINT& org, int cw, int ch, const DyeHit& h, int tx, int ty) {
    const int kMargin = 30;
    const int n = (int)std::min<size_t>(5, g_dyeSt.offs.size());
    int fx[5] = { 0, 0, 0, 0, 0 }, fy[5] = { 0, 0, 0, 0, 0 };   // 各取樣點預覽框的位置 (擷取影像座標)
    bool has[5] = { false, false, false, false, false };
    DyeImg mk;
    const RECT inner = { 0, kMargin, kDyeWheel, kDyeWheel + kMargin };   // 擷取影像中的色盤內部
    for (int iter = 0; iter < 4; ++iter) {
        // 預覽框在取樣點的右上方 (+6, -29)，取樣點靠近色盤上緣 / 右緣時會超出色盤，所以多擷取上方 30 px、右方 30 px
        if (!DyeGrabStable(org.x + g_dyeSt.wx, org.y + g_dyeSt.wy - kMargin, kDyeWheel + kMargin, kDyeWheel + kMargin, mk, iter ? 100 : 150, 1000, &inner)) return -1;
        long long sx = 0, sy = 0;
        int found = 0;
        for (int k = 0; k < n; ++k) {   // 每個取樣點：在預期的預覽框位置 ±8 px 內找框線最符合的位置 (被蓋住一部分也找得到)
            int ebx = h.x + g_dyeSt.offs[k].dx + 6, eby = h.y + g_dyeSt.offs[k].dy - 29 + kMargin;
            double best = 0.0;
            int bdx = 0, bdy = 0;
            for (int dy = -8; dy <= 8; ++dy)
                for (int dx = -8; dx <= 8; ++dx) {
                    double s = DyeBoxScore(mk, ebx + dx, eby + dy);
                    if (s > best) {
                        best = s;
                        bdx = dx;
                        bdy = dy;
                    }
                }
            has[k] = best >= 0.5;
            if (has[k]) {
                fx[k] = ebx + bdx;
                fy[k] = eby + bdy;
                sx += bdx;
                sy += bdy;
                ++found;
            }
        }
        if (found == 0) {
            // 預期的預覽框如果超出遊戲畫面，就是被切掉了，無法驗證 (-3)；
            // 否則就是取樣標記消失了：游標移到色盤上卻沒有標記，可能已超過選擇顏色的時間 (-2)
            for (int k = 0; k < n; ++k) {
                int bx = g_dyeSt.wx + h.x + g_dyeSt.offs[k].dx + 6, by = g_dyeSt.wy + h.y + g_dyeSt.offs[k].dy - 29;
                if (bx < 0 || by < 0 || bx + kDyeBox > cw || by + kDyeBox > ch) return -3;
            }
            return -2;
        }
        int ddx = (int)floor((double)sx / found + 0.5), ddy = (int)floor((double)sy / found + 0.5);
        if ((ddx == 0 && ddy == 0) || iter == 3) break;
        tx -= ddx;
        ty -= ddy;
        DyeMove(tx, ty);
    }
    int match = 0, mism = 0;
    for (int k = 0; k < n; ++k) {
        if (!has[k]) continue;
        unsigned first = mk.at(fx[k] + 9, fy[k] + 9);
        int eqPred = 0, eqFirst = 0;
        for (int yy = 9; yy <= 14; ++yy)
            for (int xx = 9; xx <= 14; ++xx) {
                unsigned p = mk.at(fx[k] + xx, fy[k] + yy);
                if (p == g_dyeSt.cur[k]) ++eqPred;
                if (p == first) ++eqFirst;
            }
        if (eqPred >= 29) ++match;        // 中心格 (6x6) 幾乎都是預測的顏色
        else if (eqFirst >= 32) ++mism;   // 中心格是單一顏色，但不是預測的顏色
        // 其他：中心格被蓋住，無法判斷
    }
    if (match == 0 && mism == 0) return -3;
    return mism == 0 ? 0 : 1;
}

static bool DyeGoto(const DyeCfg& c, int idx, bool verify, bool clickAfter = false) {
    if (!g_dyeSt.valid || g_dyeSt.hits.empty()) {
        DyeStatus(S_DYE_E_NOSTATE);
        return false;
    }
    int cnt = (int)g_dyeSt.hits.size();
    idx = std::max(0, std::min(cnt - 1, idx));
    g_dyeSt.idx = idx;
    HWND gh = MirGameWindow();
    POINT org;
    int cw, ch;
    if (!gh || !MirClient(gh, &org, &cw, &ch)) {
        DyeStatus(S_DYE_E_NOGAME);
        return false;
    }
    if (GetForegroundWindow() != gh) {   // 從小幫手視窗按「上一個 / 下一個」時，先把遊戲帶回前景
        DyeFocusWindow(gh);
        DyeSleep(150);
    }
    const DyeHit h = g_dyeSt.hits[idx];
    DyeMove(org.x + g_dyeSt.wx + h.x, org.y + g_dyeSt.wy + h.y);
    // 目前位置各取樣點的顏色 (對應遊戲下方的 1~5)
    g_dyeSt.curN = (int)std::min<size_t>(5, g_dyeSt.offs.size());
    for (int k = 0; k < g_dyeSt.curN; ++k) {
        int sx = h.x + g_dyeSt.offs[k].dx, sy = h.y + g_dyeSt.offs[k].dy;
        g_dyeSt.cur[k] = (sx >= 0 && sy >= 0 && sx < kDyeWheel && sy < kDyeWheel) ? g_dyeSt.base.at(sx, sy) : 0;
    }
    std::vector<DyeMsg> msg;
    if (c.mode == DYE_MODE_NEAR && c.nearMode == 0)   // 最近似結果：沒有門檻，顯示最接近的取樣點的距離
    {
        DyeMsg m = { S_DYE_FOUND_DIST, idx + 1, cnt, h.score / 100, h.score % 100 };
        msg.push_back(m);
    }
    else
    {
        DyeMsg m = { S_DYE_FOUND, idx + 1, cnt, (int)h.accord, (int)g_dyeSt.offs.size() };
        msg.push_back(m);
    }
    DyeStatusSet(msg);   // 游標一到位就先顯示結果與取樣色，不等驗證完成
    if (verify) {
        int v = DyeSettle(c, org, cw, ch, h, org.x + g_dyeSt.wx + h.x, org.y + g_dyeSt.wy + h.y);
        if (v == -2) {   // 游標移到色盤上卻沒有取樣標記：可能超過選擇顏色的時間 (約 60 秒)，已回到尚未選擇顏色的狀態
            g_dyeSt.valid = false;
            g_dyeSt.hits.clear();
            g_dyeSt.curN = 0;
            g_dyeSt.idx = 0;
            DyeStatus(S_DYE_E_EXPIRED);
            return false;
        }
        if (v == 0) msg.push_back(DyeMsg{ S_DYE_VERIFY_OK, 0, 0, 0, 0 });
        else if (v == 1) msg.push_back(DyeMsg{ S_DYE_VERIFY_BAD, 0, 0, 0, 0 });
        else if (v == -3) msg.push_back(DyeMsg{ S_DYE_VERIFY_NA, 0, 0, 0, 0 });
    }
    if (clickAfter) {   // 符合之後選取顏色
        DyeSleep(150);
        DyeClickHere();
        g_dyeClicked = true;
        msg.push_back(DyeMsg{ S_DYE_CLICKED, 0, 0, 0, 0 });
    }
    g_dyePlaced = true;
    DyeStatusSet(msg);
    return true;
}

// 部位按鈕 / 選擇顏色按鈕的客戶區座標
static void DyePartPos(const DyeCfg& c, int part, int* x, int* y) {
    *x = g_dyeSt.wx + (part >= 3 ? c.partX1 : c.partX0);
    *y = g_dyeSt.wy + c.partY0 + (part % 3) * c.partDY;
}

// 部位按鈕是否可用 (停用的按鈕文字是暗灰色，可用的是白字)
static bool DyePartEnabled(const DyeCfg& c, int part, int orgX, int orgY) {
    int px, py;
    DyePartPos(c, part, &px, &py);
    DyeImg im;
    if (!DyeGrab(orgX + px - 22, orgY + py - 13, 44, 26, im)) return true;
    int white = 0;
    for (size_t i = 0; i < im.px.size(); ++i) {
        unsigned p = im.px[i];
        if (((p >> 16) & 255) >= 230 && ((p >> 8) & 255) >= 230 && (p & 255) >= 230) ++white;
    }
    return white >= 12;
}

static void DyeRunStart(const DyeCfg& c) {
    DyePushHistory(c.target);
    DyeSaveAll();
    DyeStatus(S_DYE_BUSY);

    if (c.mode != DYE_MODE_AUTO) {
        int e = DyeAcquire(c);
        if (e == -1) {
            DyeStatus(S_DYE_STOPPED);
            return;
        }
        if (e == -2) return;
        if (e > 0) {
            DyeStatus(e);
            return;
        }
        DyeSearch(g_dyeSt.base, g_dyeSt.offs, c.target, c.mode, c.nearMode, DyeNearThreshold(c), (c.mode == DYE_MODE_NEAR && c.nearMode == 2 && c.count > 1) ? c.nearNeed : 1, c.nearAlgo, g_dyeSt.hits);
        if (g_dyeSt.hits.empty()) {
            DyeStatus(S_DYE_E_NOHIT);
            return;
        }
        DyeGoto(c, 0, true, c.autoClick != 0);
        return;
    }

    // 自動挑選：色盤上沒有足夠的符合就換一張新色盤 (點部位 → 點選擇顏色) 重試，直到找到或被停止
    int need = std::min(c.autoNeed, c.count);
    for (int tryNo = 1; c.autoMaxTry == 0 || tryNo <= c.autoMaxTry; ++tryNo) {
        if (g_dyeCancel) {
            DyeStatus(S_DYE_STOPPED_N, tryNo - 1);
            return;
        }
        int e = DyeAcquire(c);
        if (e == -1) {
            DyeStatus(S_DYE_STOPPED_N, tryNo - 1);
            return;
        }
        if (e > 0 && tryNo == 1) {
            DyeStatus(e);
            return;
        }
        int best = 0;
        if (e == 0) {
            DyeSearch(g_dyeSt.base, g_dyeSt.offs, c.target, DYE_MODE_NORMAL, 0, 0.0, 1, 0, g_dyeSt.hits);
            if (!g_dyeSt.hits.empty()) best = g_dyeSt.hits[0].accord;
        }
        if (e == 0 && best >= need) {
            if (!DyeGoto(c, 0, true)) return;
            if (c.autoClick) {
                DyeSleep(150);
                DyeClickHere();
                g_dyeClicked = true;
                DyeStatus(S_DYE_AUTO_DONE, tryNo);
            } else {
                DyeStatus(S_DYE_AUTO_FOUND, tryNo);
            }
            return;
        }
        if (c.autoMaxTry != 0 && tryNo >= c.autoMaxTry) break;
        DyeStatus(S_DYE_AUTO_TRY, tryNo, best, need);
        // 換色盤
        HWND gh = MirGameWindow();
        POINT org;
        int cw, ch;
        if (!gh || !MirClient(gh, &org, &cw, &ch)) {
            DyeStatus(S_DYE_E_NOGAME);
            return;
        }
        if (!DyePartEnabled(c, c.autoPart, org.x, org.y)) {
            DyeStatus(S_DYE_E_PART, (int)(L'A' + c.autoPart));
            return;
        }
        int px, py;
        DyePartPos(c, c.autoPart, &px, &py);
        DyeClickAt(org.x + px, org.y + py);
        DyeClickAt(org.x + g_dyeSt.wx + c.selX, org.y + g_dyeSt.wy + c.selY);
        // 等新的色盤出現
        bool seen = false;
        for (int w = 0; w < 25 && !seen; ++w) {
            if (!DyeSleep(150)) {
                DyeStatus(S_DYE_STOPPED_N, tryNo);
                return;
            }
            DyeImg f;
            int fx, fy;
            if (DyeGrab(org.x, org.y, cw, ch, f) && DyeFindWheel(f, &fx, &fy)) seen = true;
        }
        if (!seen) {
            DyeStatus(S_DYE_E_NOWHEEL);
            return;
        }
        DyeSleep(200);
    }
    DyeStatus(S_DYE_E_TRY, c.autoMaxTry);
}

static DWORD WINAPI DyeWorker(LPVOID) {
    DyeCfg c = g_dye;
    int cmd = g_dyeCmd;
    // 記住動作前的前景視窗 (遊戲或小幫手) 與滑鼠位置，動作結束後還原
    HWND fg0 = GetForegroundWindow();
    POINT cp0 = { 0, 0 };
    GetCursorPos(&cp0);
    const bool fromHelper = (fg0 != NULL && fg0 == g_dyeWnd);
    g_dyePlaced = false;
    g_dyeClicked = false;
    if (cmd == 1) {
        DyeRunStart(c);
    } else if (cmd == 2 || cmd == 3) {
        if (!g_dyeSt.valid || g_dyeSt.hits.empty()) {
            DyeStatus(S_DYE_E_NOSTATE);
        } else {
            DyeGoto(c, g_dyeSt.idx + (cmd == 2 ? 1 : -1), true);
        }
    }
    // 還原動作前的前景視窗與滑鼠位置。從小幫手視窗操作時一律還原；在遊戲內按快捷鍵時，
    // 「停止 / 失敗」或「已經自動點擊 (顏色已選好)」才還原，否則游標要留在結果的位置，才能直接點擊
    bool restore = fromHelper || !g_dyePlaced || g_dyeClicked;
    if (restore) {
        if (fg0 && IsWindow(fg0)) DyeFocusWindow(fg0);
        DyeMove(cp0.x, cp0.y);
    }
    g_dyeBusy = false;
    if (g_dyeWnd) PostMessageW(g_dyeWnd, WM_DYE_STATUS, 0, 0);
    return 0;
}

// 上一個 / 下一個是否可用
static bool DyeNavEnabled(bool next) {
    if (g_dyeBusy) return false;
    if (!g_dyeSt.valid || g_dyeSt.hits.empty()) return false;
    if (g_dye.autoClick) return false;   // 符合後自動點擊：已經選了，切換沒有意義
    int n = (int)g_dyeSt.hits.size();
    return next ? (g_dyeSt.idx + 1 < n) : (g_dyeSt.idx > 0);
}

static void DyeCommand(int cmd) {   // 1 開始 / 2 下一個 / 3 上一個 / 4 停止
    if (cmd == 4) {
        g_dyeCancel = true;
        return;
    }
    if ((cmd == 2 || cmd == 3) && !DyeNavEnabled(cmd == 2)) return;   // 上一個 / 下一個不可用時，快捷鍵也不作用
    if (g_dyeBusy) return;
    if (g_dyeThread) {
        CloseHandle(g_dyeThread);
        g_dyeThread = NULL;
    }
    if (cmd == 1) {   // 重新開始：清掉上一次的結果，找色失敗時就不能再切換到舊的結果
        g_dyeSt.valid = false;
        g_dyeSt.hits.clear();
        g_dyeSt.curN = 0;
        g_dyeSt.idx = 0;
    }
    g_dyeCancel = false;
    g_dyeCmd = cmd;
    g_dyeBusy = true;
    g_dyeThread = CreateThread(NULL, 0, DyeWorker, NULL, 0, NULL);
    if (!g_dyeThread) g_dyeBusy = false;
    if (g_dyeWnd) InvalidateRect(g_dyeWnd, NULL, FALSE);
}

// ---- 視窗 ----
enum {
    DB_CLOSE = 1, DB_SWATCH, DB_PICK, DB_TYPE1, DB_TYPE5, DB_M0, DB_M1, DB_M2,
    DB_FAV0, DB_FAV1, DB_FAV2, DB_FAV3, DB_FAV4, DB_FAV5, DB_FAV6, DB_FAV7, DB_FAV8, DB_FAV9, DB_FAV10,
    DB_HIST0, DB_HIST1, DB_HIST2, DB_HIST3, DB_HIST4, DB_HIST5, DB_HIST6, DB_HIST7, DB_HIST8, DB_HIST9, DB_TRASH,
    DB_CUR0, DB_CUR1, DB_CUR2, DB_CUR3, DB_CUR4,
    DB_STARTSTOP, DB_PREV, DB_NEXT,
    DB_NEAR0, DB_NEAR1, DB_NEAR2, DB_ALGO0, DB_ALGO1, DB_ALGO2,
    DB_ACLICK, DB_PART0, DB_PART1, DB_PART2, DB_PART3, DB_PART4, DB_PART5,
    DB_NEED2, DB_NEED3, DB_NEED4, DB_TRY0, DB_TRY1, DB_TRY2, DB_TRY3, DB_SET, DB__COUNT
};
static const int kDyeW = 560, kDyeH0 = 350, kDyeTitleH = 30;
static int DyeRowY(int n) { return 204 + n * 28; }
// 右側各模式的設定列：一般 = 符合後選取 (第 0 列)；近似 = 排序、公式、距離、最少符合、符合後選取；自動 = 部位 x2、最少符合、重試、符合後選取
static int DyeRowNeed() { return g_dye.mode == DYE_MODE_AUTO ? 2 : 3; }
static int DyeRowClick() { return g_dye.mode == DYE_MODE_NORMAL ? 0 : 4; }   // 右側設定區的每一列 (和左側共用同一組列：列高 24、間距 28)
static const int kDyeTryVal[4] = { 10, 30, 100, 0 };

static int DyeS(int v) { return MulDiv(v, g_dyeDpi, 96); }

static bool DyeBtnActive(int id) {
    if (id >= DB_NEAR0 && id <= DB_ALGO2) return g_dye.mode == DYE_MODE_NEAR;
    if (id >= DB_PART0 && id <= DB_PART5) return g_dye.mode == DYE_MODE_AUTO;
    if (id >= DB_TRY0 && id <= DB_TRY3) return g_dye.mode == DYE_MODE_AUTO;
    if (id >= DB_NEED2 && id <= DB_NEED4) return g_dye.mode == DYE_MODE_AUTO || g_dye.mode == DYE_MODE_NEAR;
    if (id >= DB_HIST0 && id <= DB_HIST9) return id - DB_HIST0 < g_dye.histN;
    if (id == DB_TRASH) return g_dye.histN > 0;
    return true;   // 「符合之後選取顏色」在每個模式都可以用
}

static bool DyeBtnEnabled(int id) {
    if (id == DB_NEXT) return DyeNavEnabled(true);
    if (id == DB_PREV) return DyeNavEnabled(false);
    if (id == DB_M2) return g_dye.count != 1;                                     // 單一選色沒有自動挑選
    if (id >= DB_CUR1 && id <= DB_CUR4) return g_dye.count != 1;                  // 單一選色只有一個取樣點
    if (id == DB_NEAR1) return g_dye.count != 1;                                  // 單一選色沒有「最多接近色」
    if (id >= DB_NEED2 && id <= DB_NEED4) {                                       // 單一選色沒有「最少符合」；近似模式只有「自訂接近色」用得到
        if (g_dye.count == 1) return false;
        if (g_dye.mode == DYE_MODE_NEAR && g_dye.nearMode != 2) return false;
        return true;
    }
    return true;
}

static RECT DyeRect(int id) {   // 未縮放的版面 (客戶區座標)
    RECT r = { 0, 0, 0, 0 };
    if (id == DB_CLOSE) { r.left = kDyeW - 12 - 22; r.top = 4; r.right = kDyeW - 12; r.bottom = 26; }
    else if (id == DB_SET) { r.left = kDyeW - 12 - 22 - 26; r.top = 4; r.right = r.left + 22; r.bottom = 26; }
    else if (id == DB_SWATCH) { r.left = 12; r.top = 64; r.right = 122; r.bottom = 116; }
    else if (id == DB_PICK) { r.left = 238; r.top = 92; r.right = 316; r.bottom = 116; }
    else if (id == DB_TYPE1) { r.left = 412; r.top = 36; r.right = 478; r.bottom = 60; }
    else if (id == DB_TYPE5) { r.left = 482; r.top = 36; r.right = 548; r.bottom = 60; }
    else if (id >= DB_M0 && id <= DB_M2) { r.left = 340; r.right = 548; r.top = 92 + (id - DB_M0) * 28; r.bottom = r.top + 24; }
    else if (id >= DB_FAV0 && id <= DB_FAV10) { r.left = 12 + (id - DB_FAV0) * 28; r.right = r.left + 24; r.top = 148; r.bottom = 172; }
    else if (id >= DB_HIST0 && id <= DB_HIST9) { r.left = 12 + (id - DB_HIST0) * 28; r.right = r.left + 24; r.top = 204; r.bottom = 228; }
    else if (id == DB_TRASH) { r.left = 12 + g_dye.histN * 28; r.right = r.left + 24; r.top = 204; r.bottom = 228; }
    else if (id >= DB_CUR0 && id <= DB_CUR4) { r.left = 12 + (id - DB_CUR0) * 62; r.right = r.left + 56; r.top = 260; r.bottom = 296; }
    else if (id == DB_STARTSTOP) { r.left = 12; r.top = 304; r.right = 152; r.bottom = 340; }
    else if (id == DB_PREV) { r.left = 158; r.top = 304; r.right = 234; r.bottom = 340; }
    else if (id == DB_NEXT) { r.left = 240; r.top = 304; r.right = 316; r.bottom = 340; }
    else if (id >= DB_NEAR0 && id <= DB_NEAR2) { r.left = 340 + (id - DB_NEAR0) * 71; r.right = r.left + 66; r.top = DyeRowY(0); r.bottom = r.top + 24; }
    else if (id >= DB_ALGO0 && id <= DB_ALGO2) { r.left = 340 + (id - DB_ALGO0) * 71; r.right = r.left + 66; r.top = DyeRowY(1); r.bottom = r.top + 24; }
    else if (id == DB_ACLICK) { r.left = 506; r.top = DyeRowY(DyeRowClick()) + 1; r.right = 548; r.bottom = r.top + 22; }
    else if (id >= DB_PART0 && id <= DB_PART5) {
        int i = id - DB_PART0;
        r.left = 416 + (i % 3) * 45; r.right = r.left + 41; r.top = DyeRowY(i / 3); r.bottom = r.top + 24;
    }
    else if (id >= DB_NEED2 && id <= DB_NEED4) { r.left = 416 + (id - DB_NEED2) * 45; r.right = r.left + 41; r.top = DyeRowY(DyeRowNeed()); r.bottom = r.top + 24; }
    else if (id >= DB_TRY0 && id <= DB_TRY3) { r.left = 416 + (id - DB_TRY0) * 34; r.right = r.left + 30; r.top = DyeRowY(3); r.bottom = r.top + 24; }
    return r;
}

static RECT DyeRectS(int id) {
    RECT r = DyeRect(id);
    r.left = DyeS(r.left);
    r.top = DyeS(r.top);
    r.right = DyeS(r.right);
    r.bottom = DyeS(r.bottom);
    return r;
}

static int DyeHitTest(int x, int y) {
    for (int id = 1; id < DB__COUNT; ++id) {
        if (!DyeBtnActive(id)) continue;
        RECT r = DyeRectS(id);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return id;
    }
    return 0;
}

// 「接近距離」輸入框顯示目前的距離 (整數，三種公式共用)
static void DyeSyncDistEdit() {
    if (!g_dyeEdit2) return;
    wchar_t b[16];
    wsprintfW(b, L"%d", g_dye.nearDist);
    g_dyeSetEdit = true;
    SetWindowTextW(g_dyeEdit2, b);
    g_dyeSetEdit = false;
}

static void DyeLayoutEdits() {
    if (g_dyeEdit) SetWindowPos(g_dyeEdit, NULL, DyeS(132), DyeS(92), DyeS(100), DyeS(24), SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_dyeEdit2) {
        SetWindowPos(g_dyeEdit2, NULL, DyeS(416), DyeS(DyeRowY(2)), DyeS(60), DyeS(24), SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(g_dyeEdit2, g_dye.mode == DYE_MODE_NEAR ? SW_SHOWNA : SW_HIDE);       // 近似模式一律顯示，只有「自訂接近色」可以輸入
        EnableWindow(g_dyeEdit2, g_dye.nearMode == 2);
    }
}

static void DyeSetTarget(int rgb, bool updateEdit) {
    g_dye.target = rgb & 0xFFFFFF;
    DyeSaveAll();
    if (updateEdit && g_dyeEdit) {
        wchar_t b[16];
        DyeHex(g_dye.target, b);
        g_dyeSetEdit = true;
        SetWindowTextW(g_dyeEdit, b);
        g_dyeSetEdit = false;
    }
    if (g_dyeWnd) InvalidateRect(g_dyeWnd, NULL, FALSE);
}

static void DyeMakeFonts() {
    if (g_dyeFont) DeleteObject(g_dyeFont);
    if (g_dyeFontS) DeleteObject(g_dyeFontS);
    g_dyeFont = CreateFontW(-DyeS(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft JhengHei UI");
    g_dyeFontS = CreateFontW(-DyeS(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft JhengHei UI");
    if (g_dyeEdit) SendMessageW(g_dyeEdit, WM_SETFONT, (WPARAM)g_dyeFont, TRUE);
    if (g_dyeEdit2) SendMessageW(g_dyeEdit2, WM_SETFONT, (WPARAM)g_dyeFont, TRUE);
}

static COLORREF DyeTextOn(int rgb) {
    int r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    return (r * 299 + g * 587 + b * 114) / 1000 > 140 ? RGB(0, 0, 0) : RGB(255, 255, 255);
}

static COLORREF DyeRgb(int c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }

static void DyeFill(HDC dc, const RECT& rc, COLORREF col) {
    HBRUSH b = CreateSolidBrush(col);
    FillRect(dc, &rc, b);
    DeleteObject(b);
}

static void DyeText(HDC dc, const wchar_t* s, RECT rc, UINT fmt, COLORREF col, HFONT font) {
    HGDIOBJ of = SelectObject(dc, font);
    SetTextColor(dc, col);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &rc, fmt);
    SelectObject(dc, of);
}

static void DyeDrawBtn(HDC dc, const RECT& rc, COLORREF fill, COLORREF border, const wchar_t* text, COLORREF txt, HFONT font, bool allowHot = true) {
    if (allowHot && fill == RGB(253, 253, 253) && g_dyeTipId > 0 && g_dyeTipId < DB__COUNT) {   // 白色按鈕：滑鼠移上去時變淡藍色底與藍色外框
        const RECT hot = DyeRectS(g_dyeTipId);
        if (EqualRect(&hot, &rc)) {
            fill = RGB(229, 239, 251);
            border = RGB(120, 170, 230);
        }
    }
    DyeFill(dc, rc, border);
    RECT in = rc;
    InflateRect(&in, -1, -1);
    DyeFill(dc, in, fill);
    if (text && *text) {
        RECT t = rc;
        InflateRect(&t, -DyeS(3), 0);
        DyeText(dc, text, t, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, txt, font);
    }
}

// 正方形顏色方塊：灰色外框、裡面一層白色、再來才是顏色；顏色等於目標色時外框變淡藍色 (往外擴一圈，不影響白框與色塊的大小)
static void DyeDrawSquare(HDC dc, const RECT& rc, int rgb, bool selected) {
    const COLORREF blue = RGB(110, 185, 255);
    if (selected) {
        RECT o = rc;
        InflateRect(&o, DyeS(1), DyeS(1));
        DyeFill(dc, o, blue);
    }
    DyeFill(dc, rc, selected ? blue : RGB(150, 150, 150));
    RECT in = rc;
    InflateRect(&in, -DyeS(1), -DyeS(1));
    DyeFill(dc, in, RGB(255, 255, 255));
    InflateRect(&in, -DyeS(2), -DyeS(2));
    DyeFill(dc, in, DyeRgb(rgb));
}

// 以 (cx, cy) 這個「像素邊界」為中心畫一個左右、上下完全對稱的粗 X (每個象限用同一組方塊，鏡射過去)
static void DyeDrawBoldX(HDC dc, int cx, int cy, int d, COLORREF col, int u, bool thick = true) {
    HBRUSH br = CreateSolidBrush(col);
    for (int k = 0; k < d; ++k) {
        const int ks[3][2] = { { k, k }, { k + 1, k }, { k, k + 1 } };
        for (int s = 0; s < (thick ? 3 : 1); ++s) {
            for (int q = 0; q < 4; ++q) {
                int sx = (q & 1) ? 1 : -1, sy = (q & 2) ? 1 : -1;
                int a0 = ks[s][0] * u, b0 = ks[s][1] * u;
                RECT r;
                r.left = sx > 0 ? cx + a0 : cx - a0 - u;
                r.right = r.left + u;
                r.top = sy > 0 ? cy + b0 : cy - b0 - u;
                r.bottom = r.top + u;
                FillRect(dc, &r, br);
            }
        }
    }
    DeleteObject(br);
}

// 清除全部歷史：灰框白底的方塊裡一個紅色的 X
static void DyeDrawTrash(HDC dc, const RECT& rc) {
    DyeFill(dc, rc, RGB(150, 150, 150));
    RECT in = rc;
    InflateRect(&in, -1, -1);
    DyeFill(dc, in, RGB(255, 255, 255));
    DyeDrawBoldX(dc, (rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2, 4, RGB(220, 40, 40), std::max(1, DyeS(1)));
}

static void DyeDrawSwitch(HDC dc, const RECT& rc, bool on) {
    if (!ImgEnsureGdip()) return;
    Gdiplus::Graphics g(dc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    float x = (float)rc.left, y = (float)rc.top, w = (float)(rc.right - rc.left), h = (float)(rc.bottom - rc.top);
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, h, h, 90.0f, 180.0f);
    path.AddArc(x + w - h, y, h, h, 270.0f, 180.0f);
    path.CloseFigure();
    Gdiplus::SolidBrush bg(on ? Gdiplus::Color(255, 64, 64, 255) : Gdiplus::Color(255, 150, 150, 150));
    g.FillPath(&bg, &path);
    float pad = (float)DyeS(3), d = h - 2.0f * pad;
    float kx = on ? x + w - d - pad : x + pad;
    Gdiplus::SolidBrush knob(Gdiplus::Color(255, 255, 255, 255));
    g.FillEllipse(&knob, kx, y + pad, d, d);
}

// 依狀態文字長度決定視窗高度：「狀態」分類框永遠顯示，內容有幾行就長多高
static void DyeRelayout(HWND h) {
    const std::wstring st = DyeStatusText();
    HDC dc = GetDC(h);
    HGDIOBJ of = SelectObject(dc, g_dyeFont);
    RECT r2 = { 0, 0, DyeS(kDyeW - 24 - 20), 0 };
    DrawTextW(dc, st.c_str(), -1, &r2, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    g_dyeStatH = r2.bottom + DyeS(50);   // 分類框上下與文字的距離相同 + 框底與視窗邊緣的距離
    SelectObject(dc, of);
    ReleaseDC(h, dc);
    int wantW = DyeS(kDyeW), wantH = DyeS(kDyeH0) + g_dyeStatH;
    RECT wr;
    GetWindowRect(h, &wr);
    if (wr.right - wr.left != wantW || wr.bottom - wr.top != wantH)
        SetWindowPos(h, NULL, 0, 0, wantW, wantH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// 色塊的提示文字：色碼 / 刪除所有歷史記錄 (自己畫的小視窗，滑鼠停在色塊上 0.4 秒後顯示)
static bool DyeTipText(int id, wchar_t* out, int n) {
    int rgb = -1;
    out[0] = 0;
    if (id == DB_SWATCH) { lstrcpynW(out, T(S_DYE_TIP_SWATCH), n); return true; }
    if (id == DB_SET) { lstrcpynW(out, T(S_DYE_SETTIP), n); return true; }
    if (id >= DB_M0 && id <= DB_M2) { lstrcpynW(out, T(S_DYE_TIP_MODE0 + (id - DB_M0)), n); return true; }
    if (id >= DB_ALGO0 && id <= DB_ALGO2) { lstrcpynW(out, T(S_DYE_TIP_ALGO0 + (id - DB_ALGO0)), n); return true; }
    if (id >= DB_NEAR0 && id <= DB_NEAR2) { lstrcpynW(out, T(S_DYE_TIP_NEAR0 + (id - DB_NEAR0)), n); return true; }
    if (id >= DB_FAV0 && id <= DB_FAV10) rgb = g_dye.fav[id - DB_FAV0];
    else if (id >= DB_HIST0 && id <= DB_HIST9) {
        if (id - DB_HIST0 < g_dye.histN) rgb = g_dye.hist[id - DB_HIST0];
    } else if (id >= DB_CUR0 && id <= DB_CUR4) {
        if (id - DB_CUR0 < g_dyeSt.curN) rgb = (int)g_dyeSt.cur[id - DB_CUR0];
    } else if (id == DB_TRASH && g_dye.histN > 0) {
        lstrcpynW(out, T(S_DYE_TRASHTIP), n);
        return true;
    }
    if (rgb < 0) return false;
    DyeHex(rgb, out);
    return true;
}

static LRESULT CALLBACK DyeTipProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        DyeFill(dc, rc, RGB(255, 255, 225));
        HBRUSH fb = CreateSolidBrush(RGB(118, 118, 118));
        FrameRect(dc, &rc, fb);
        DeleteObject(fb);
        InflateRect(&rc, -DyeS(6), -DyeS(3));
        DyeText(dc, g_dyeTipText, rc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX, RGB(0, 0, 0), g_dyeFont);
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void DyeHideTip() {
    if (g_dyeTipWnd && IsWindowVisible(g_dyeTipWnd)) ShowWindow(g_dyeTipWnd, SW_HIDE);
}

static void DyeShowTip() {
    if (!g_dyeTipWnd) return;
    HDC dc = GetDC(g_dyeTipWnd);
    HGDIOBJ of = SelectObject(dc, g_dyeFont);
    RECT m = { 0, 0, DyeS(280), 0 };   // 說明文字最寬 280，超過就換行
    DrawTextW(dc, g_dyeTipText, -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(dc, of);
    ReleaseDC(g_dyeTipWnd, dc);
    int w = m.right + DyeS(12), hgt = m.bottom + DyeS(6);
    POINT cp;
    GetCursorPos(&cp);
    int x = cp.x + DyeS(14), y = cp.y + DyeS(22);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromPoint(cp, MONITOR_DEFAULTTONEAREST), &mi)) {
        if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
        if (y + hgt > mi.rcWork.bottom) y = cp.y - hgt - DyeS(8);
    }
    SetWindowPos(g_dyeTipWnd, HWND_TOPMOST, x, y, w, hgt, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_dyeTipWnd, NULL, TRUE);
}

static void DyeDrawTitleIcon(HDC dc, int x, int y, int sz);   // 定義在工作列圖示的程式碼旁

// 選項按鈕：選中 = 藍底白字，不可用 = 反灰
static void DyeDrawChoice(HDC dc, int id, const wchar_t* text, bool on) {
    RECT r = DyeRectS(id);
    if (!DyeBtnEnabled(id)) DyeDrawBtn(dc, r, RGB(235, 235, 235), RGB(210, 210, 210), text, RGB(160, 160, 160), g_dyeFont);
    else DyeDrawBtn(dc, r, on ? RGB(64, 64, 255) : RGB(253, 253, 253), on ? RGB(64, 64, 255) : RGB(172, 172, 172), text, on ? RGB(255, 255, 255) : RGB(0, 0, 0), g_dyeFont);
}

// 標題列按鈕 (設定 / 關閉) 滑鼠移上去時的外框
static void DyeDrawHot(HDC dc, RECT r) {
    DyeFill(dc, r, RGB(229, 239, 251));
    HBRUSH fb = CreateSolidBrush(RGB(120, 170, 230));
    FrameRect(dc, &r, fb);
    DeleteObject(fb);
}

static void DyeDrawGear(HDC dc, int cx, int cy, int rad, COLORREF color, int width) {
    const int teeth = 8;
    POINT p[teeth * 4];
    const double step = 2.0 * 3.14159265358979 / teeth;
    const double at[4] = { -0.30, -0.17, 0.17, 0.30 };   // 齒根、齒頂、齒頂、齒根 (以一個齒距為 1)
    for (int i = 0; i < teeth; ++i) {
        for (int k = 0; k < 4; ++k) {
            double a = (i + at[k]) * step, r = (k == 1 || k == 2) ? rad : rad * 0.72;
            p[i * 4 + k].x = cx + (LONG)floor(cos(a) * r + 0.5);
            p[i * 4 + k].y = cy + (LONG)floor(sin(a) * r + 0.5);
        }
    }
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Polygon(dc, p, teeth * 4);
    int in = std::max(2, rad * 3 / 10);
    Ellipse(dc, cx - in, cy - in, cx + in + 1, cy + in + 1);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static void DyePaint(HWND h) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(h, &ps);
    RECT cr;
    GetClientRect(h, &cr);
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, cr.right, cr.bottom);
    HGDIOBJ ob = SelectObject(dc, bmp);
    const COLORREF kBg = RGB(243, 243, 243), kBtn = RGB(253, 253, 253), kBord = RGB(172, 172, 172), kText = RGB(0, 0, 0), kWhite = RGB(255, 255, 255);
    const COLORREF kDisFill = RGB(235, 235, 235), kDisBord = RGB(210, 210, 210), kDisText = RGB(160, 160, 160), kGray = RGB(110, 110, 110);
    DyeFill(dc, cr, kBg);

    // 標題列 (自己畫：不論是否為前景都維持相同顏色，關閉鈕與下面的內容靠右對齊)
    RECT tb = { 0, 0, cr.right, DyeS(kDyeTitleH) };
    DyeFill(dc, tb, kWhite);
    RECT tl = { 0, DyeS(kDyeTitleH) - 1, cr.right, DyeS(kDyeTitleH) };
    DyeFill(dc, tl, RGB(222, 222, 222));
    int ic = DyeS(18);
    DyeDrawTitleIcon(dc, DyeS(12), (DyeS(kDyeTitleH) - ic) / 2, ic);
    RECT tt = { DyeS(12) + ic + DyeS(6), 0, DyeS(300), DyeS(kDyeTitleH) };
    DyeText(dc, T(S_DYE_TITLE), tt, DT_LEFT | DT_VCENTER | DT_SINGLELINE, kText, g_dyeFont);
    if (g_dyeTipId == DB_CLOSE) DyeDrawHot(dc, DyeRectS(DB_CLOSE));
    if (g_dyeTipId == DB_SET) DyeDrawHot(dc, DyeRectS(DB_SET));
    {
        RECT x = DyeRectS(DB_CLOSE);
        DyeDrawBoldX(dc, (x.left + x.right) / 2, (x.top + x.bottom) / 2, std::max(4, DyeS(5)), RGB(120, 120, 120), std::max(1, DyeS(1)), false);
    }

    {   // 詳細設定：空心齒輪
        RECT g = DyeRectS(DB_SET);
        DyeDrawGear(dc, (g.left + g.right) / 2, (g.top + g.bottom) / 2, std::max(7, DyeS(8)), RGB(120, 120, 120), std::max(1, DyeS(1)));
    }

    // 左半邊：目標顏色
    const UINT lf = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX;
    const UINT lv = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
    { RECT r = { DyeS(12), DyeS(36), DyeS(316), DyeS(60) }; DyeText(dc, T(S_DYE_TARGET), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(132), DyeS(64), DyeS(316), DyeS(88) }; DyeText(dc, T(S_DYE_COLORCODE), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(12), DyeS(120), DyeS(330), DyeS(144) }; DyeText(dc, T(S_DYE_FAVTITLE), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(12), DyeS(176), DyeS(330), DyeS(200) }; DyeText(dc, T(S_DYE_HISTTITLE), r, lv, kText, g_dyeFont); }
    { RECT r = { DyeS(12), DyeS(232), DyeS(330), DyeS(256) }; DyeText(dc, T(S_DYE_CURTITLE), r, lv, kText, g_dyeFont); }

    wchar_t hx[16], t[64];
    DyeHex(g_dye.target, hx);
    DyeDrawBtn(dc, DyeRectS(DB_SWATCH), DyeRgb(g_dye.target), kBord, hx, DyeTextOn(g_dye.target), g_dyeFont);
    DyeDrawBtn(dc, DyeRectS(DB_PICK), kBtn, kBord, T(S_DYE_PICK), kText, g_dyeFont);
    // 常用色 / 歷史色
    for (int i = 0; i < kDyeFavN; ++i) DyeDrawSquare(dc, DyeRectS(DB_FAV0 + i), g_dye.fav[i], g_dye.fav[i] == g_dye.target);
    if (g_dye.histN == 0) {
        RECT r = { DyeS(12), DyeS(204), DyeS(120), DyeS(228) };
        DyeText(dc, T(S_DYE_NONE), r, lv, kGray, g_dyeFont);
    } else {
        for (int i = 0; i < g_dye.histN; ++i) DyeDrawSquare(dc, DyeRectS(DB_HIST0 + i), g_dye.hist[i], g_dye.hist[i] == g_dye.target);
        DyeDrawTrash(dc, DyeRectS(DB_TRASH));
    }
    // 目前挑選顏色 (遊戲下方 1~5 的取樣色)，還沒有挑選時顯示「無」
    for (int i = 0; i < 5; ++i) {
        RECT r = DyeRectS(DB_CUR0 + i);
        if (i < g_dyeSt.curN) {
            int c = (int)g_dyeSt.cur[i];
            DyeHex(c, hx);
            DyeDrawBtn(dc, r, DyeRgb(c), kBord, hx, DyeTextOn(c), g_dyeFontS);
        } else if (g_dye.count == 1 && i > 0) {   // 單一選色：第 2~5 個反灰
            DyeDrawBtn(dc, r, kDisFill, kDisBord, T(S_DYE_NONE), kDisText, g_dyeFont);
        } else {
            DyeDrawBtn(dc, r, kBtn, kBord, T(S_DYE_NONE), kGray, g_dyeFont, false);   // 還沒有挑選：點了沒反應，不做 hover 樣式
        }
    }
    // 開始 / 停止、上一個、下一個
    DyeDrawBtn(dc, DyeRectS(DB_STARTSTOP), kBtn, kBord, T(g_dyeBusy ? S_DYE_STOP : S_DYE_START), kText, g_dyeFont);
    for (int k = 0; k < 2; ++k) {
        int id = k ? DB_NEXT : DB_PREV;
        bool en = DyeBtnEnabled(id);
        DyeDrawBtn(dc, DyeRectS(id), en ? kBtn : kDisFill, en ? kBord : kDisBord, T(k ? S_DYE_NEXT : S_DYE_PREV), en ? kText : kDisText, g_dyeFont);
    }

    // 右半邊：染劑類型、選擇模式、各模式的設定
    { RECT r = { DyeS(340), DyeS(36), DyeS(410), DyeS(60) }; DyeText(dc, T(S_DYE_TYPELBL), r, lv, kText, g_dyeFont); }
    DyeDrawChoice(dc, DB_TYPE1, T(S_DYE_TYPE1), g_dye.count == 1);
    DyeDrawChoice(dc, DB_TYPE5, T(S_DYE_TYPE5), g_dye.count != 1);
    { RECT r = { DyeS(340), DyeS(64), DyeS(548), DyeS(88) }; DyeText(dc, T(S_DYE_SELMODE), r, lv, kText, g_dyeFont); }
    for (int i = 0; i < 3; ++i) DyeDrawChoice(dc, DB_M0 + i, T(S_DYE_MODE0 + i), g_dye.mode == i);
    {
        RECT r = { DyeS(340), DyeS(176), DyeS(548), DyeS(200) };
        DyeText(dc, T(g_dye.mode == DYE_MODE_NEAR ? S_DYE_NEARSET : (g_dye.mode == DYE_MODE_AUTO ? S_DYE_AUTOSET : S_DYE_NORMALSET)), r, lv, kText, g_dyeFont);
    }
    // 符合之後選取顏色：一般模式在第 0 列，近似模式與自動挑選在最後一列
    {
        int rc = DyeRowClick();
        RECT r = { DyeS(340), DyeS(DyeRowY(rc)), DyeS(500), DyeS(DyeRowY(rc) + 24) };
        DyeText(dc, T(S_DYE_AUTOCLICK), r, lv, kText, g_dyeFont);
    }
    DyeDrawSwitch(dc, DyeRectS(DB_ACLICK), g_dye.autoClick != 0);
    if (g_dye.mode == DYE_MODE_NEAR) {
        for (int i = 0; i < 3; ++i) DyeDrawChoice(dc, DB_NEAR0 + i, T(S_DYE_NEAR0 + i), g_dye.nearMode == i);
        for (int i = 0; i < 3; ++i) DyeDrawChoice(dc, DB_ALGO0 + i, T(S_DYE_ALGO0 + i), g_dye.nearAlgo == i);
        // 接近距離與最少符合一律顯示，只有「自訂接近色」時才能使用，其他時候反灰
        const bool custom = g_dye.nearMode == 2;
        RECT l = { DyeS(340), DyeS(DyeRowY(2)), DyeS(414), DyeS(DyeRowY(2) + 24) };
        DyeText(dc, T(S_DYE_NEARDIST), l, lv, custom ? kText : kDisText, g_dyeFont);
        lstrcpyW(t, L"(1 ~ 100)");
        RECT rg = { DyeS(482), DyeS(DyeRowY(2)), DyeS(548), DyeS(DyeRowY(2) + 24) };
        DyeText(dc, t, rg, lv, custom ? kGray : kDisText, g_dyeFont);
        RECT l3 = { DyeS(340), DyeS(DyeRowY(3)), DyeS(414), DyeS(DyeRowY(3) + 24) };
        DyeText(dc, T(S_DYE_NEED), l3, lv, DyeBtnEnabled(DB_NEED2) ? kText : kDisText, g_dyeFont);
        for (int i = 0; i < 3; ++i) {
            wsprintfW(t, T(S_DYE_NEEDFMT), i + 2);
            DyeDrawChoice(dc, DB_NEED2 + i, t, g_dye.nearNeed == i + 2);
        }
    } else if (g_dye.mode == DYE_MODE_AUTO) {
        RECT l2 = { DyeS(340), DyeS(DyeRowY(0)), DyeS(414), DyeS(DyeRowY(0) + 24) };
        DyeText(dc, T(S_DYE_PARTSEL), l2, lv, kText, g_dyeFont);
        for (int i = 0; i < 6; ++i) {
            t[0] = (wchar_t)(L'A' + i);
            t[1] = 0;
            DyeDrawChoice(dc, DB_PART0 + i, t, g_dye.autoPart == i);
        }
        RECT l3 = { DyeS(340), DyeS(DyeRowY(2)), DyeS(414), DyeS(DyeRowY(2) + 24) };
        DyeText(dc, T(S_DYE_NEED), l3, lv, kText, g_dyeFont);
        for (int i = 0; i < 3; ++i) {
            wsprintfW(t, T(S_DYE_NEEDFMT), i + 2);
            DyeDrawChoice(dc, DB_NEED2 + i, t, g_dye.autoNeed == i + 2);
        }
        RECT l4 = { DyeS(340), DyeS(DyeRowY(3)), DyeS(414), DyeS(DyeRowY(3) + 24) };
        DyeText(dc, T(S_DYE_TRYSEL), l4, lv, kText, g_dyeFont);
        for (int i = 0; i < 4; ++i) {
            if (kDyeTryVal[i] == 0) lstrcpyW(t, T(S_DYE_UNLIM));
            else wsprintfW(t, L"%d", kDyeTryVal[i]);
            DyeDrawChoice(dc, DB_TRY0 + i, t, g_dye.autoMaxTry == kDyeTryVal[i]);
        }
    }

    // 狀態：分類框永遠顯示，文字上下與框線的距離相同
    const std::wstring st = DyeStatusText();
    {
        const int gap = DyeS(12);
        RECT box = { DyeS(12), DyeS(kDyeH0) + DyeS(8), DyeS(kDyeW - 12), DyeS(kDyeH0) + g_dyeStatH - DyeS(18) };
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(190, 190, 190));
        HGDIOBJ op = SelectObject(dc, pen);
        HGDIOBJ ob2 = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, box.left, box.top, box.right, box.bottom);
        SelectObject(dc, ob2);
        SelectObject(dc, op);
        DeleteObject(pen);
        // 標題 (蓋住框線)
        HGDIOBJ of = SelectObject(dc, g_dyeFont);
        SIZE sz;
        GetTextExtentPoint32W(dc, T(S_DYE_STATUSBOX), lstrlenW(T(S_DYE_STATUSBOX)), &sz);
        SelectObject(dc, of);
        RECT cap = { box.left + DyeS(8), box.top - sz.cy / 2, box.left + DyeS(8) + sz.cx + DyeS(8), box.top + sz.cy / 2 + 1 };
        DyeFill(dc, cap, kBg);
        RECT ct = { cap.left + DyeS(4), cap.top, cap.right, cap.bottom };
        DyeText(dc, T(S_DYE_STATUSBOX), ct, lv, kText, g_dyeFont);
        RECT tx = { box.left + DyeS(10), box.top + gap, box.right - DyeS(10), box.bottom - gap };
        DyeText(dc, st.c_str(), tx, DT_LEFT | DT_VCENTER | DT_WORDBREAK | DT_NOPREFIX, kText, g_dyeFont);
    }

    // 外框
    HBRUSH fb = CreateSolidBrush(RGB(140, 140, 140));
    FrameRect(dc, &cr, fb);
    DeleteObject(fb);

    BitBlt(wdc, 0, 0, cr.right, cr.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

static void DyePickColor() {
    static COLORREF custom[16];
    CHOOSECOLORW cc;
    ZeroMemory(&cc, sizeof(cc));
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = g_dyeWnd;
    cc.rgbResult = DyeRgb(g_dye.target);
    cc.lpCustColors = custom;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&cc)) DyeSetTarget((GetRValue(cc.rgbResult) << 16) | (GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult), true);
}

static void DyeOnClick(int id, bool right) {
    if (id == 0 || !DyeBtnEnabled(id)) return;
    if (right) {
        if (id == DB_SWATCH) {   // 在目標顏色上按右鍵：立刻把這個顏色加入歷史色彩
            DyePushHistory(g_dye.target);
            DyeSaveAll();
            InvalidateRect(g_dyeWnd, NULL, FALSE);
        } else if (id >= DB_FAV0 && id <= DB_FAV10) {
            // 右鍵：把目前的目標色存入這一格，舊顏色暫存在記憶體；
            // 再按一次右鍵時，如果這格的顏色就是目標色，就把舊顏色還原 (避免誤存)
            int k = id - DB_FAV0;
            if (g_dye.fav[k] != g_dye.target) {
                g_dyeFavOld[k] = g_dye.fav[k];
                g_dyeFavOldValid[k] = true;
                g_dye.fav[k] = g_dye.target;
            } else if (g_dyeFavOldValid[k]) {
                g_dye.fav[k] = g_dyeFavOld[k];
                g_dyeFavOldValid[k] = false;
            }
            DyeSaveAll();
            InvalidateRect(g_dyeWnd, NULL, FALSE);
        } else if (id >= DB_HIST0 && id <= DB_HIST9) {   // 右鍵：刪除這一筆歷史色
            int k = id - DB_HIST0;
            for (int i = k; i + 1 < g_dye.histN; ++i) g_dye.hist[i] = g_dye.hist[i + 1];
            if (g_dye.histN > 0) g_dye.hist[--g_dye.histN] = -1;
            DyeSaveAll();
            InvalidateRect(g_dyeWnd, NULL, FALSE);
        }
        return;
    }
    if (id == DB_CLOSE) {
        DestroyWindow(g_dyeWnd);
        return;
    }
    if (id == DB_SET) {
        g_dyeFromGear = true;   // 這時畫面就在設定視窗上：提示放在設定頁裡
        ShowSettingsDialog(SP_DYE);
        g_dyeFromGear = false;
        return;
    }
    if (id == DB_SWATCH) {
        DyePickColor();
        return;
    }
    if (id == DB_PICK) {   // 隨機：把目標顏色換成隨機的顏色
        static bool seeded = false;
        if (!seeded) {
            srand((unsigned)GetTickCount() ^ (unsigned)(UINT_PTR)g_dyeWnd);
            seeded = true;
        }
        DyeSetTarget(((rand() & 0xFF) << 16) | ((rand() & 0xFF) << 8) | (rand() & 0xFF), true);
        return;
    }
    if (id == DB_TYPE1 || id == DB_TYPE5) {
        if (g_dye.count != (id == DB_TYPE1 ? 1 : 5)) {   // 取樣點數不同，舊的搜尋結果不能再用
            g_dyeSt.valid = false;
            g_dyeSt.hits.clear();
            g_dyeSt.curN = 0;
            g_dyeSt.idx = 0;
            DyeStatus(-1);   // 狀態文字也回到初始訊息
        }
        g_dye.count = id == DB_TYPE1 ? 1 : 5;
        if (g_dye.count == 1) {   // 單一選色：沒有自動挑選，近似模式也沒有「最多接近色」
            if (g_dye.mode == DYE_MODE_AUTO) g_dye.mode = DYE_MODE_NORMAL;
            if (g_dye.nearMode == 1) g_dye.nearMode = 0;
        }
    }
    else if (id >= DB_M0 && id <= DB_M2) g_dye.mode = id - DB_M0;
    else if (id >= DB_FAV0 && id <= DB_FAV10) {
        DyeSetTarget(g_dye.fav[id - DB_FAV0], true);
        return;
    } else if (id >= DB_HIST0 && id <= DB_HIST9) {
        DyeSetTarget(g_dye.hist[id - DB_HIST0], true);
        return;
    } else if (id == DB_TRASH) {
        g_dye.histN = 0;
        for (int i = 0; i < kDyeSlots; ++i) g_dye.hist[i] = -1;
    } else if (id >= DB_CUR0 && id <= DB_CUR4) {
        if (id - DB_CUR0 < g_dyeSt.curN) DyeSetTarget((int)g_dyeSt.cur[id - DB_CUR0], true);
        return;
    } else if (id >= DB_NEAR0 && id <= DB_NEAR2) g_dye.nearMode = id - DB_NEAR0;
    else if (id >= DB_ALGO0 && id <= DB_ALGO2) {
        g_dye.nearAlgo = id - DB_ALGO0;
        DyeSyncDistEdit();
    }
    else if (id == DB_ACLICK) g_dye.autoClick = g_dye.autoClick ? 0 : 1;
    else if (id >= DB_PART0 && id <= DB_PART5) g_dye.autoPart = id - DB_PART0;
    else if (id >= DB_NEED2 && id <= DB_NEED4) {
        if (g_dye.mode == DYE_MODE_AUTO) g_dye.autoNeed = id - DB_NEED2 + 2;
        else g_dye.nearNeed = id - DB_NEED2 + 2;
    }
    else if (id >= DB_TRY0 && id <= DB_TRY3) g_dye.autoMaxTry = kDyeTryVal[id - DB_TRY0];
    else if (id == DB_STARTSTOP) DyeCommand(g_dyeBusy ? 4 : 1);
    else if (id == DB_PREV) DyeCommand(3);
    else if (id == DB_NEXT) DyeCommand(2);
    DyeSaveAll();
    DyeLayoutEdits();
    InvalidateRect(g_dyeWnd, NULL, FALSE);
}

// ---- 工作列圖示：主程式圖示 + 右下角疊上「染色劑」小圖示 (做法同設定視窗的齒輪) ----
static const int kDyeIconW = 22, kDyeIconH = 21;
static const unsigned kDyeIconPx[kDyeIconW * kDyeIconH] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0xFFCBFBFB, 0xFF474747, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757, 0xFFA9A9A9,
    0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0xFF474747, 0xFF898989, 0xFF676767, 0xFF474747, 0xFFCBFBFB,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757, 0xFF474747, 0xFF474747,
    0xFF474747, 0xFF898989, 0xFF676767, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF898989, 0xFF898989, 0xFF898989, 0xFF898989, 0xFF676767,
    0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757,
    0xFF898989, 0xFFFBFBFB, 0xFFFBFBFB, 0xFFFBFBFB, 0xFF676767, 0xFF474747, 0xFFCBFBFB, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF898989, 0xFFFBFBFB, 0xFFFBFBFB,
    0xFFFBFBFB, 0xFFFBFBFB, 0xFF676767, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0xFFCBFBFB, 0xFF575757, 0xFFFBDBA9, 0xFFFBFBFB, 0xFFDB5777, 0xFFDB5777, 0xFFDB5777, 0xFFDB5777,
    0xFFDB5777, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFFBFB99,
    0xFFFBFBFB, 0xFFFB9925, 0xFFFB7735, 0xFFFB5735, 0xFFFB4747, 0xFFDB4757, 0xFF474747, 0xFFCBFBFB,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF575757, 0xFFFBFBA9, 0xFFFBFB99, 0xFFFBCB25, 0xFFFBA925,
    0xFFFB8925, 0xFFEB6735, 0xFFCB4747, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFF474747, 0xFFFBFBA9, 0xFFFBFB99, 0xFFEBEB25, 0xFFEBDB25, 0xFFFBB925, 0xFFEB9925, 0xFFB93535,
    0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFDBFBA9, 0xFFEBFBA9,
    0xFFEBEB25, 0xFFEBEB25, 0xFFEBDB25, 0xFFEBCB25, 0xFFB97715, 0xFF474747, 0xFFCBFBFB, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFA9FBA9, 0xFFCBFBA9, 0xFF89EB15, 0xFFCBEB25, 0xFFEBEB25,
    0xFFEBEB25, 0xFFB99915, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFF474747, 0xFF99FB99, 0xFF15DB15, 0xFF67EB15, 0xFF99EB15, 0xFFDBEB25, 0xFFB9A915, 0xFF474747,
    0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF67B967,
    0xFF15CB15, 0xFF25DB15, 0xFF77EB15, 0xFF89A925, 0xFF474747, 0xFFCBFBFB, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF678967, 0xFF477735, 0xFFFBFBFB, 0xFF479935,
    0xFF579935, 0xFF575757, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB,
    0xFF575757, 0xFF898989, 0xFF676767, 0xFF474747, 0xFF474747, 0xFF474747, 0xFF474747, 0xFFCBFBFB,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFFA9A9A9, 0xFF777777,
    0xFF474747, 0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0xFFCBFBFB, 0xFF474747, 0xFF474747, 0xFF474747, 0xFFCBFBFB, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0xFFCBFBFB, 0xFFCBFBFB, 0xFFCBFBFB, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
};
static HICON g_dyeBadgeIcon = NULL;
static int g_dyeBadgeTries = 0;

static void DyeDrawTitleIcon(HDC dc, int x, int y, int sz) {
    if (!ImgEnsureGdip()) return;
    Gdiplus::Bitmap src(kDyeIconW, kDyeIconH, kDyeIconW * 4, PixelFormat32bppARGB, (BYTE*)kDyeIconPx);
    Gdiplus::Graphics gfx(dc);
    gfx.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float sc = (float)sz / (float)std::max(kDyeIconW, kDyeIconH);
    float dw = kDyeIconW * sc, dh = kDyeIconH * sc;
    gfx.DrawImage(&src, Gdiplus::RectF((float)x + ((float)sz - dw) / 2.0f, (float)y + ((float)sz - dh) / 2.0f, dw, dh), 0.0f, 0.0f, (float)kDyeIconW, (float)kDyeIconH, Gdiplus::UnitPixel);
}

static HICON MakeDyeIcon(int sz) {
    if (!ImgEnsureGdip()) return NULL;
    Gdiplus::Bitmap src(kDyeIconW, kDyeIconH, kDyeIconW * 4, PixelFormat32bppARGB, (BYTE*)kDyeIconPx);
    Gdiplus::Bitmap bmp(sz, sz, PixelFormat32bppARGB);
    Gdiplus::Graphics gfx(&bmp);
    gfx.Clear(Gdiplus::Color(0, 0, 0, 0));
    gfx.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    float sc = (float)sz / (float)std::max(kDyeIconW, kDyeIconH);
    float dw = kDyeIconW * sc, dh = kDyeIconH * sc;
    gfx.DrawImage(&src, Gdiplus::RectF(((float)sz - dw) / 2.0f, ((float)sz - dh) / 2.0f, dw, dh), 0.0f, 0.0f, (float)kDyeIconW, (float)kDyeIconH, Gdiplus::UnitPixel);
    HICON h = NULL;
    bmp.GetHICON(&h);
    return h;
}

static void DyeApplyBadge(HWND h) {
    if (!g_tbl3) {
        ITaskbarList3* tl = NULL;
        if (FAILED(CoCreateInstance(__uuidof(TaskbarList), NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&tl))) || !tl) return;
        if (FAILED(tl->HrInit())) {
            tl->Release();
            return;
        }
        g_tbl3 = tl;
    }
    if (!g_dyeBadgeIcon) g_dyeBadgeIcon = MakeDyeIcon(std::max(16, MulDiv(16, OverlayDpi(), 96)));
    if (!g_dyeBadgeIcon) return;
    wchar_t title[64];
    title[0] = 0;
    GetWindowTextW(h, title, 64);
    g_tbl3->SetOverlayIcon(h, g_dyeBadgeIcon, title);
}

// HEX / 數字輸入框：支援 Ctrl+A 全選；HEX 輸入框取得焦點時自動全選
static LRESULT CALLBACK DyeEditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    const bool isHex = (h == g_dyeEdit);
    switch (msg) {
    case WM_CHAR:
        if (wp == 1) {   // Ctrl+A
            SendMessageW(h, EM_SETSEL, 0, -1);
            return 0;
        }
        break;
    case WM_SETFOCUS:
        if (isHex) {
            LRESULT r = CallWindowProcW(g_dyeEditProc, h, msg, wp, lp);
            SendMessageW(h, EM_SETSEL, 0, -1);
            return r;
        }
        break;
    case WM_LBUTTONDOWN:
        if (isHex && GetFocus() != h) {   // 第一下點擊只取得焦點並全選 (不讓點擊位置取消選取)
            SetFocus(h);
            return 0;
        }
        break;
    }
    return CallWindowProcW(g_dyeEditProc, h, msg, wp, lp);
}

static LRESULT CALLBACK DyeKbProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && lp && g_dyeWnd && IsWindowVisible(g_dyeWnd)) {   // 隱藏時 (設定視窗開啟中) 按鍵不作用
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        bool down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN), up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
        // 不過濾「注入」的按鍵：透過 Parsec / 遠端桌面操作時，按鍵都是注入的
        if ((down || up) && k->vkCode < 256) {
            DWORD vk = k->vkCode;
            if (up) {
                g_dyeKeyDown[vk] = false;
                if (g_dyeKeyEat[vk]) {   // 攔截的按鍵：放開也不傳給遊戲
                    g_dyeKeyEat[vk] = false;
                    return 1;
                }
            } else {
                const bool first = !g_dyeKeyDown[vk];
                g_dyeKeyDown[vk] = true;
                if ((int)vk == g_dyeKey[0] || (int)vk == g_dyeKey[1] || (int)vk == g_dyeKey[2] || (int)vk == g_dyeKey[3]) {
                    HWND gh = MirGameWindow(), fg = GetForegroundWindow();
                    bool ok = gh && fg == gh;
                    if (!ok && fg == g_dyeWnd) {   // 在小幫手視窗上也可用 (不在輸入框內打字時)
                        HWND f = GetFocus();
                        ok = f != g_dyeEdit && f != g_dyeEdit2;
                    }
                    if (ok && first) PostMessageW(g_dyeWnd, WM_DYE_KEY, (WPARAM)vk, 0);
                    if (ok && g_dyeKeyBlock) {   // 攔截 (含長按的重複按鍵)
                        g_dyeKeyEat[vk] = true;
                        return 1;
                    }
                }
            }
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);   // 沒有攔截的按鍵一律放行
}

static UINT DyeGetDpi(HWND h) {
    static pfnGetDpiForWindow fn = (pfnGetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn && h) {
        UINT d = fn(h);
        if (d) return d;
    }
    return 96;
}

static LRESULT CALLBACK DyeWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_msgTaskbarBtn && msg == g_msgTaskbarBtn) {   // 工作列按鈕建立好了：疊上染色劑圖示
        DyeApplyBadge(h);
        return 0;
    }
    switch (msg) {
    case WM_CREATE: {
        g_dyeDpi = (int)DyeGetDpi(h);
        {   // 工作列 / Alt+Tab 使用程式圖示 (同設定視窗)；右下角的染色劑小圖示由 DyeApplyBadge 疊上
            HICON big = g_iconNormal;
            HICON smallIcon = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
            if (!big) big = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_SHARED);
            if (!smallIcon) smallIcon = g_iconNormal;
            if (big) SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)big);
            if (smallIcon) SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)smallIcon);
            if (g_msgTaskbarBtn) ChangeWindowMessageFilterEx(h, g_msgTaskbarBtn, MSGFLT_ALLOW, NULL);   // 以系統管理員身分執行時，要明確允許這個訊息
            g_dyeBadgeTries = 0;
            SetTimer(h, 3, 250, NULL);
        }
        g_dyeEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)1001, g_hInst, NULL);
        SendMessageW(g_dyeEdit, EM_SETLIMITTEXT, 7, 0);
        g_dyeEdit2 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL | ES_NUMBER, 0, 0, 10, 10, h, (HMENU)1002, g_hInst, NULL);
        SendMessageW(g_dyeEdit2, EM_SETLIMITTEXT, 3, 0);
        g_dyeEditProc = (WNDPROC)SetWindowLongPtrW(g_dyeEdit, GWLP_WNDPROC, (LONG_PTR)DyeEditProc);
        SetWindowLongPtrW(g_dyeEdit2, GWLP_WNDPROC, (LONG_PTR)DyeEditProc);
        {
            static bool tipReg = false;
            if (!tipReg) {
                WNDCLASSW tc;
                ZeroMemory(&tc, sizeof(tc));
                tc.lpfnWndProc = DyeTipProc;
                tc.hInstance = g_hInst;
                tc.hCursor = LoadCursor(NULL, IDC_ARROW);
                tc.lpszClassName = L"CMDyeTipWnd";
                RegisterClassW(&tc);
                tipReg = true;
            }
            g_dyeTipWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"CMDyeTipWnd", L"", WS_POPUP,
                                          0, 0, 10, 10, h, NULL, g_hInst, NULL);
        }
        DyeMakeFonts();
        DyeLayoutEdits();
        wchar_t b[16];
        DyeHex(g_dye.target, b);
        g_dyeSetEdit = true;
        SetWindowTextW(g_dyeEdit, b);
        g_dyeSetEdit = false;
        DyeSyncDistEdit();
        DyeRelayout(h);
        SetTimer(h, 1, 400, NULL);
        return 0;
    }
    case WM_TIMER:
        if (wp == 1) {   // 有別的最上層視窗 (例如遊戲) 蓋在上面時，才抬回最上層 (沒有被蓋住就不動，避免閃爍)
            if (IsWindowVisible(h) && !IsIconic(h) && GetWindow(h, GW_HWNDPREV) != NULL)
                SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        } else if (wp == 2) {   // 提示：滑鼠停在同一個色塊上夠久了
            KillTimer(h, 2);
            POINT cp;
            GetCursorPos(&cp);
            ScreenToClient(h, &cp);
            if (g_dyeTipId && DyeHitTest(cp.x, cp.y) == g_dyeTipId && DyeTipText(g_dyeTipId, g_dyeTipText, 400)) DyeShowTip();
        } else if (wp == 3) {   // 工作列圖示的小圖示：工作列按鈕建立前設定沒有效果，開啟後前幾秒重試
            DyeApplyBadge(h);
            if (++g_dyeBadgeTries >= 12) KillTimer(h, 3);
        }
        return 0;
    case WM_MOUSEMOVE: {
        if (!g_dyeTrack) {
            TRACKMOUSEEVENT te;
            ZeroMemory(&te, sizeof(te));
            te.cbSize = sizeof(te);
            te.dwFlags = TME_LEAVE;
            te.hwndTrack = h;
            TrackMouseEvent(&te);
            g_dyeTrack = true;
        }
        int id = DyeHitTest((short)LOWORD(lp), (short)HIWORD(lp));
        if (id != g_dyeTipId) {
            g_dyeTipId = id;
            InvalidateRect(h, NULL, FALSE);   // 滑鼠移到不同按鈕：重畫 mouseover 樣式
            DyeHideTip();
            KillTimer(h, 2);
            wchar_t tb[400];
            if (id && DyeTipText(id, tb, 400)) SetTimer(h, 2, 400, NULL);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_dyeTrack = false;
        if (g_dyeTipId != 0) InvalidateRect(h, NULL, FALSE);
        g_dyeTipId = 0;
        KillTimer(h, 2);
        DyeHideTip();
        return 0;
    case WM_DPICHANGED:
        g_dyeDpi = HIWORD(wp);
        DyeMakeFonts();
        DyeLayoutEdits();
        SetWindowPos(h, NULL, ((const RECT*)lp)->left, ((const RECT*)lp)->top, 0, 0, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOSIZE);
        DyeRelayout(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE && !g_dyeSetEdit) {
            wchar_t b[16];
            if (LOWORD(wp) == 1001) {
                GetWindowTextW(g_dyeEdit, b, 16);
                int rgb;
                if (DyeParseHex(b, &rgb)) DyeSetTarget(rgb, false);
            } else if (LOWORD(wp) == 1002) {   // 接近距離：整數 1 ~ 100
                GetWindowTextW(g_dyeEdit2, b, 16);
                int v = _wtoi(b);
                if (v >= 1 && v <= 100) {
                    g_dye.nearDist = v;
                    DyeSaveAll();
                }
            }
        }
        return 0;
    case WM_NCHITTEST: {   // 標題列與沒有按鈕的空白處都可以拖曳視窗
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(h, &pt);
        RECT cr;
        GetClientRect(h, &cr);
        if (pt.x < 0 || pt.y < 0 || pt.x >= cr.right || pt.y >= cr.bottom) return HTCLIENT;
        return DyeHitTest(pt.x, pt.y) == 0 ? HTCAPTION : HTCLIENT;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        DyePaint(h);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(h);
        KillTimer(h, 2);
        DyeHideTip();
        DyeOnClick(DyeHitTest((short)LOWORD(lp), (short)HIWORD(lp)), false);
        return 0;
    case WM_RBUTTONDOWN:
        KillTimer(h, 2);
        DyeHideTip();
        DyeOnClick(DyeHitTest((short)LOWORD(lp), (short)HIWORD(lp)), true);
        return 0;
    case WM_DYE_STATUS:
        DyeRelayout(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_DYE_KEY: {
        int vk = (int)wp;
        if (vk == g_dyeKey[0]) DyeCommand(g_dyeBusy ? 4 : 1);
        else if (vk == g_dyeKey[2]) DyeCommand(2);
        else if (vk == g_dyeKey[1]) DyeCommand(3);
        else if (vk == g_dyeKey[3]) DyeCommand(4);
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: {
        KillTimer(h, 1);
        KillTimer(h, 2);
        KillTimer(h, 3);
        if (g_tbl3) g_tbl3->SetOverlayIcon(h, NULL, L"");
        RECT wr;
        if (GetWindowRect(h, &wr)) {   // 記錄所在螢幕與相對於該螢幕左上角的偏移
            HMONITOR hm = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
            MONITORINFOEXW mi;
            ZeroMemory(&mi, sizeof(mi));
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(hm, (MONITORINFO*)&mi)) {
                g_dyeMonitor = mi.szDevice;
                g_dye.winX = std::max(0, (int)(wr.left - mi.rcMonitor.left));
                g_dye.winY = std::max(0, (int)(wr.top - mi.rcMonitor.top));
                SaveString(L"DyeMonitor", g_dyeMonitor);
                SaveInt(L"DyeWindowX", g_dye.winX);
                SaveInt(L"DyeWindowY", g_dye.winY);
            }
        }
        g_dyeCancel = true;
        if (g_dyeHook) {
            UnhookWindowsHookEx(g_dyeHook);
            g_dyeHook = NULL;
        }
        g_dyeEdit = NULL;
        g_dyeEdit2 = NULL;
        if (g_dyeTipWnd) DestroyWindow(g_dyeTipWnd);
        g_dyeTipWnd = NULL;
        g_dyeTrack = false;
        g_dyeWnd = NULL;
        DyeHiddenNoteRefresh();   // 設定頁開著時，把紅字提示清掉
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void DyeShowAfterSettings() {
    if (!g_dyeWnd) return;
    ShowWindow(g_dyeWnd, SW_SHOWNA);
    SetWindowPos(g_dyeWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);   // 遊戲也是最上層視窗，要主動抬到它上面
    UpdateWindow(g_dyeWnd);
    g_dyeBadgeTries = 0;   // 工作列按鈕重新建立：再疊一次小圖示
    SetTimer(g_dyeWnd, 3, 300, NULL);
}

static void DyeHideForSettings() {
    if (!g_dyeWnd || !IsWindowVisible(g_dyeWnd)) return;
    if (g_dyeBusy) DyeCommand(4);
    DyeHideTip();
    g_dyeTipId = 0;
    KillTimer(g_dyeWnd, 2);
    ShowWindow(g_dyeWnd, SW_HIDE);
    if (!g_dyeFromGear) ShowToast(T(S_DYE_HIDDENTIP));   // 從右鍵選單等處開設定：視線在工作列圖示，用浮動提示
}

// 設定頁「染色小幫手」最上面的紅字提示：小幫手開著、被設定視窗暫時隱藏時才有文字
static const wchar_t* DyeHiddenNote() { return g_dyeWnd ? T(S_DYE_HIDDEN) : L""; }
static void DyeHiddenNoteRefresh() {
    if (g_setDlg) SetDlgItemTextW(g_setDlg, SD_D_HIDENOTE, DyeHiddenNote());
}

static void DyeKeysChanged() {
    if (!g_dyeWnd) return;
    DyeRelayout(g_dyeWnd);
    InvalidateRect(g_dyeWnd, NULL, FALSE);
}

static void DyeOpen() {
    if (g_dyeWnd) {
        if (g_monDlgOpen) {   // 設定視窗開啟中：維持隱藏
            DyeHiddenNoteRefresh();   // 設定頁已經開著：更新頁內的紅字
            if (!g_dyeFromGear) ShowToast(T(S_DYE_HIDDENTIP));
            return;
        }
        ShowWindow(g_dyeWnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_dyeWnd);
        return;
    }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = DyeWndProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hIcon = g_iconNormal;
        wc.lpszClassName = L"CMDyeHelperWnd";
        RegisterClassW(&wc);
        reg = true;
    }
    // 位置：DyeMonitor 螢幕的左上角 + (DyeWindowX, DyeWindowY)；螢幕不存在時退回主螢幕，超出螢幕時修正到螢幕內 (同其他疊加視窗)
    int x, y;
    if (g_dye.winX == kDyeAuto || g_dye.winY == kDyeAuto) {
        // 第一次開啟：放在遊戲所在螢幕 (沒有遊戲就用主螢幕) 工作區的正中間
        HWND gh = MirGameWindow();
        HMONITOR mon = gh ? MonitorFromWindow(gh, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            int ww = DyeS(kDyeW), wh = DyeS(kDyeH0 + 30);
            x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - ww) / 2;
            y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - wh) / 2;
        } else {
            x = 100;
            y = 100;
        }
    } else {
        RECT rc = MonitorRectByName(g_dyeMonitor);
        x = std::max<LONG>(std::min<LONG>(rc.left + g_dye.winX, rc.right - 60), rc.left);
        y = std::max<LONG>(std::min<LONG>(rc.top + g_dye.winY, rc.bottom - 30), rc.top);
    }
    ZeroMemory(g_dyeKeyDown, sizeof(g_dyeKeyDown));
    ZeroMemory(g_dyeKeyEat, sizeof(g_dyeKeyEat));
    g_dyeCancel = false;
    // 不使用「排除在擷取之外」：那樣視窗在遠端串流 (Parsec / Chrome 遠端桌面) 的畫面中會看不到
    g_dyeWnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_APPWINDOW, L"CMDyeHelperWnd", T(S_DYE_TITLE), WS_POPUP,
                               x, y, 100, 100, NULL, NULL, g_hInst, NULL);
    if (!g_dyeWnd) return;
    if (g_monDlgOpen) {   // 設定視窗關閉後才顯示
        DyeHiddenNoteRefresh();
        if (!g_dyeFromGear) ShowToast(T(S_DYE_HIDDENTIP));
    }
    else DyeShowAfterSettings();
    if (!g_dyeHook) g_dyeHook = SetWindowsHookExW(WH_KEYBOARD_LL, DyeKbProc, g_hInst, 0);
}

static void DyeLangChanged() {
    if (!g_dyeWnd) return;
    SetWindowTextW(g_dyeWnd, T(S_DYE_TITLE));
    DyeHideTip();
    DyeRelayout(g_dyeWnd);
    InvalidateRect(g_dyeWnd, NULL, FALSE);
    DyeApplyBadge(g_dyeWnd);
}

static void DyeToggle() {
    if (g_dyeWnd) DestroyWindow(g_dyeWnd);
    else DyeOpen();
}

static void DyeShutdown() {
    g_dyeCancel = true;
    if (g_dyeThread) {
        WaitForSingleObject(g_dyeThread, 3000);
        CloseHandle(g_dyeThread);
        g_dyeThread = NULL;
    }
    if (g_dyeWnd) DestroyWindow(g_dyeWnd);
    if (g_dyeHook) {
        UnhookWindowsHookEx(g_dyeHook);
        g_dyeHook = NULL;
    }
    if (g_dyeFont) DeleteObject(g_dyeFont);
    if (g_dyeFontS) DeleteObject(g_dyeFontS);
    g_dyeFont = g_dyeFontS = NULL;
    if (g_dyeBadgeIcon) {
        DestroyIcon(g_dyeBadgeIcon);
        g_dyeBadgeIcon = NULL;
    }
}

// ---------------------------------------------------------------------------
//  選單 / 命令
// ---------------------------------------------------------------------------
static UINT Chk(bool v) { return v ? MF_CHECKED : 0; }

static void BuildMonitorMenu(HMENU parent) {
    HMENU mon = CreatePopupMenu();
    AppendMenuW(mon, MF_STRING | Chk(g_ovEnabled), ID_OV_ENABLE, T(S_MON_ENABLE));
    AppendMenuW(mon, MF_STRING | Chk(g_ovLocked), ID_OV_LOCK, T(S_MON_LOCK));
    AppendMenuW(mon, MF_SEPARATOR, 0, NULL);
    AppendMenuW(mon, MF_STRING, ID_OV_SETTINGS, T(S_MON_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)mon, T(S_M_MON));
}

static void BuildImageMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_imgMaster), ID_IMG_MASTER, T(S_IMG_MASTER));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_imgCount; ++i) {
        wchar_t b[64];
        wsprintfW(b, T(S_IMG_GROUP), i + 1);
        std::wstring s = b;
        if (!g_img[i].name.empty()) {
            std::wstring nm = g_img[i].name;
            for (size_t k = nm.find(L'&'); k != std::wstring::npos; k = nm.find(L'&', k + 2)) nm.insert(k, 1, L'&');   // 選單的 & 是快速鍵符號
            s += L" - ";
            s += nm;
        }
        AppendMenuW(m, MF_STRING | Chk(g_img[i].enabled), ID_IMG_GROUP_BASE + i, s.c_str());
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_IMG_SETTINGS, T(S_IMG_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_IMG));
}

// 選單裡各組別的項目文字：「啟用第N組」加上組別名稱 (和圖片置頂相同的樣式)
static std::wstring GroupMenuText(int i, const std::wstring& name) {
    wchar_t b[64];
    wsprintfW(b, T(S_IMG_GROUP), i + 1);
    std::wstring s = b;
    if (!name.empty()) {
        std::wstring nm = name;
        for (size_t k = nm.find(L'&'); k != std::wstring::npos; k = nm.find(L'&', k + 2)) nm.insert(k, 1, L'&');   // 選單的 & 是快速鍵符號
        s += L" - ";
        s += nm;
    }
    return s;
}

static void BuildTimerMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_tmrMaster), ID_TMR_MASTER, T(S_TMR_MASTER));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_tmrCount; ++i) AppendMenuW(m, MF_STRING | Chk(g_tmr[i].enabled), ID_TMR_GROUP_BASE + i, GroupMenuText(i, g_tmr[i].name).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_TMR_SETTINGS, T(S_TMR_SETTINGS));
    if (TmrAnyMini()) {   // 有計時器正在微型化 / 滑鼠穿透：提供從選單恢復互動的方法
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, ID_TMR_RESTORE, T(S_TMR_RESTORE));
    }
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_TMR));
}

static void BuildMagMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_mag.master), ID_MAG_MASTER, T(S_MAG_MASTER));
    AppendMenuW(m, MF_STRING, ID_MAG_SETTINGS, T(S_MAG_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_MAG));
}

static void HandleMagCommand(int id) {
    if (id == ID_MAG_SETTINGS) {
        ShowSettingsDialog(SP_MAG);
        return;
    }
    if (id == ID_MAG_MASTER) {
        g_mag.master = !g_mag.master;
        SaveInt(L"MagMaster", g_mag.master ? 1 : 0);
        g_magBack.master = g_mag.master;   // 選單切換立即儲存，之後按「取消」不回復
        MagSync();
    }
    MagNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void BuildMkMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_mk.master), ID_MK_MASTER, T(S_MK_MASTER));
    AppendMenuW(m, MF_STRING, ID_MK_SETTINGS, T(S_MK_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_MK));
}

static void HandleMkCommand(int id) {
    if (id == ID_MK_SETTINGS) {
        ShowSettingsDialog(SP_MK);
        return;
    }
    if (id == ID_MK_MASTER) {
        g_mk.master = !g_mk.master;
        SaveInt(L"MouseKeyMaster", g_mk.master ? 1 : 0);
        g_mkBack.master = g_mk.master;
        MkSync();
    }
    MkNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void BuildMirMenu(HMENU parent) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | Chk(g_mirMaster), ID_MIR_MASTER, T(S_MIR_MASTER));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_mirCount; ++i) AppendMenuW(m, MF_STRING | Chk(g_mir[i].enabled), ID_MIR_GROUP_BASE + i, GroupMenuText(i, g_mir[i].name).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, ID_MIR_SETTINGS, T(S_MIR_SETTINGS));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)m, T(S_M_MIR));
}

static void HandleMirCommand(int id) {
    if (id == ID_MIR_SETTINGS) {
        ShowSettingsDialog(SP_MIR);
        return;
    }
    if (id == ID_MIR_MASTER) {
        g_mirMaster = !g_mirMaster;
        g_mirPendMaster = g_mirMaster;   // 設定視窗開啟時，暫存的總開關也一併更新
        SaveInt(L"MirrorMaster", g_mirMaster ? 1 : 0);
        MirSync();
    } else if (id >= ID_MIR_GROUP_BASE && id < ID_MIR_GROUP_BASE + g_mirCount) {
        int i = id - ID_MIR_GROUP_BASE;
        g_mir[i].enabled = !g_mir[i].enabled;
        if (i < g_mirPendCount) g_mirPend[i].enabled = g_mir[i].enabled;   // 設定視窗開啟時，暫存的啟用狀態也一併更新
        SaveIntS(MirSec(i), L"Enabled", g_mir[i].enabled ? 1 : 0);
        MirSync();
    }
    MirNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void HandleTimerCommand(int id) {
    if (id == ID_TMR_SETTINGS) {
        ShowSettingsDialog(SP_TMR);
        return;
    }
    if (id == ID_TMR_MASTER) {
        g_tmrMaster = !g_tmrMaster;
        SaveInt(L"TimerMaster", g_tmrMaster ? 1 : 0);
        TmrSyncAll();
    } else if (id == ID_TMR_RESTORE) {
        TmrRestoreInteraction();
    } else if (id >= ID_TMR_GROUP_BASE && id < ID_TMR_GROUP_BASE + g_tmrCount) {
        int i = id - ID_TMR_GROUP_BASE;
        g_tmr[i].enabled = !g_tmr[i].enabled;
        TmrSaveAll(i);
        TmrSync(i);
    }
    TmrNotifyDlg();   // 設定視窗開啟時同步更新畫面上的勾選
}

static void HandleImageCommand(int id) {
    if (id == ID_IMG_SETTINGS) {
        ShowSettingsDialog(SP_IMG);
        return;
    }
    if (id == ID_IMG_MASTER) {
        g_imgMaster = !g_imgMaster;
        SaveInt(L"ImageMaster", g_imgMaster ? 1 : 0);
        ImgSyncAll();
    } else if (id >= ID_IMG_GROUP_BASE && id < ID_IMG_GROUP_BASE + g_imgCount) {
        int i = id - ID_IMG_GROUP_BASE;
        g_img[i].enabled = !g_img[i].enabled;
        SaveIntS(ImgSec(i), L"Enabled", g_img[i].enabled ? 1 : 0);
        ImgSync(i, true);
    }
    ImgNotifyDlg(-1);   // 設定視窗開啟時同步更新畫面上的勾選
}

static void HandleOverlayCommand(int id) {
    if (id == ID_OV_SETTINGS) {   // 效能監控設定...：開啟設定視窗的「效能監控」頁
        ShowSettingsDialog(SP_MON);
        return;
    }
    if (g_monDlgOpen) {   // 設定視窗開啟期間，監控選項請在設定視窗內調整
        if (g_monDlgHwnd) SetForegroundWindow(g_monDlgHwnd);
        return;
    }
    if (id == ID_OV_ENABLE) g_ovEnabled = !g_ovEnabled;
    else if (id == ID_OV_LOCK) g_ovLocked = !g_ovLocked;
    OverlayChanged();
}


// ---------------------------------------------------------------------------
//  遊戲未啟動的提示視窗
//  已記錄過遊戲路徑與啟動參數時，多提供「重啟 Client.exe」「重啟 Mabinogi.exe」兩個按鈕
// ---------------------------------------------------------------------------
static INT_PTR CALLBACK NoGameDlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_INITDIALOG:
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == 101 || id == 102 || id == IDCANCEL) {
            EndDialog(dlg, id);
            return TRUE;
        }
        break;
    }
    }
    return FALSE;
}

static void ShowNoGameDialog() {
    if (g_noGameDlgOpen) return;
    std::wstring path = GetCachedPath();
    bool canRestart = !path.empty() && !GetCachedArgs().empty() && FileExists(path);
    bool hasLauncher = false;
    if (canRestart) {
        std::wstring dir = DirOf(path);
        hasLauncher = FileExists(dir + L"\\Mabinogi.exe") || FileExists(dir + L"\\mabinogi.exe");
    }
    const WORD BTN = 0x0080, STC = 0x0082, NOID = 0xFFFF;
    std::vector<WORD> t;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | DS_SETFOREGROUND | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    t.push_back((WORD)(style & 0xFFFF));
    t.push_back((WORD)(style >> 16));
    t.push_back(0x0008);
    t.push_back(0);                 // 擴充樣式：WS_EX_TOPMOST
    size_t cditPos = t.size();
    t.push_back(0);                 // 控制項數量 (稍後填入)
    t.push_back(0);
    t.push_back(0);                 // x, y
    t.push_back(262);
    t.push_back(66);                // cx, cy
    t.push_back(0);
    t.push_back(0);
    TmplStr(t, L"Mabinogi Client Manager");
    t.push_back(9);
    TmplStr(t, L"Segoe UI");
    int n = 0;
    auto add = [&](DWORD st, int x, int y, int cx, int cy, WORD id, WORD cls, const wchar_t* text) {
        TmplItem(t, WS_CHILD | WS_VISIBLE | st, (short)x, (short)y, (short)cx, (short)cy, id, cls, text);
        ++n;
    };
    add(SS_LEFT, 10, 10, 242, 28, NOID, STC, T(S_NO_GAME));
    if (canRestart) {
        add(BS_PUSHBUTTON | WS_TABSTOP, 10, 46, 86, 14, 101, BTN, T(S_DLG_RESTART_CLIENT));
        if (hasLauncher) add(BS_PUSHBUTTON | WS_TABSTOP, 100, 46, 94, 14, 102, BTN, T(S_DLG_RESTART_LAUNCHER));
        add(BS_DEFPUSHBUTTON | WS_TABSTOP, 202, 46, 50, 14, IDCANCEL, BTN, T(S_DLG_CLOSE));
    } else {
        add(BS_DEFPUSHBUTTON | WS_TABSTOP, 106, 46, 50, 14, IDCANCEL, BTN, T(S_DLG_CLOSE));
    }
    t[cditPos] = (WORD)n;
    g_noGameDlgOpen = true;
    INT_PTR r = DialogBoxIndirectParamW(g_hInst, (LPCDLGTEMPLATEW)t.data(), g_hWnd, NoGameDlgProc, 0);
    g_noGameDlgOpen = false;
    if (r == 101) StartRestart(false);
    else if (r == 102) StartRestart(true);
}

// ---------------------------------------------------------------------------
//  圖示上方的短暫提示：連點兩下圖示切換功能後，在通知區域圖示附近顯示「項目：已啟用 / 已關閉」，約 1.8 秒後自動消失
//  (使用標準的 tooltips_class32 追蹤式提示框，不使用系統的「通知」，所以不會被專注輔助或通知設定擋掉)
// ---------------------------------------------------------------------------
static HWND g_toastTip = NULL;
static bool g_toastShown = false;
static std::wstring g_toastText;

static void HideToast() {
    if (g_hWnd) KillTimer(g_hWnd, 8);
    if (!g_toastTip || !g_toastShown) return;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 2;
    SendMessageW(g_toastTip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
    g_toastShown = false;
}

static void ShowToast(const std::wstring& text) {
    SndDbgLog(L"ShowToast：%ls", text.c_str());
    // 設定視窗 (強制回應對話框) 開著時，它的擁有者 (本程式的隱藏主視窗) 是停用狀態，提示框掛在上面可能不會顯示：
    // 主視窗本身沒有任何畫面，重新啟用不會影響操作 (對話框結束時系統也會再啟用一次)
    if (g_hWnd && !IsWindowEnabled(g_hWnd)) EnableWindow(g_hWnd, TRUE);
    if (!g_toastTip) {
        g_toastTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                     CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, g_hWnd, NULL, g_hInst, NULL);
        if (!g_toastTip) return;
        TTTOOLINFOW ti0;
        ZeroMemory(&ti0, sizeof(ti0));
        ti0.cbSize = TTTOOLINFOW_V1_SIZE;
        ti0.uFlags = TTF_TRACK | TTF_ABSOLUTE;   // 追蹤式提示框：位置由我們指定
        ti0.hwnd = g_hWnd;
        ti0.uId = 2;
        ti0.lpszText = (LPWSTR)L"";
        SendMessageW(g_toastTip, TTM_ADDTOOLW, 0, (LPARAM)&ti0);
        SendMessageW(g_toastTip, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, OverlayDpi(), 96));
    }
    g_toastText = text;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 2;
    ti.lpszText = (LPWSTR)g_toastText.c_str();
    SendMessageW(g_toastTip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);

    // 錨點：通知區域圖示 (取不到時用滑鼠位置：連點兩下的當下滑鼠就在圖示上)
    int dpi = OverlayDpi();
    RECT ic;
    NOTIFYICONIDENTIFIER nii;
    ZeroMemory(&nii, sizeof(nii));
    nii.cbSize = sizeof(nii);
    nii.hWnd = g_hWnd;
    nii.uID = 1;
    if (!SUCCEEDED(Shell_NotifyIconGetRect(&nii, &ic))) {
        POINT p;
        GetCursorPos(&p);
        ic.left = ic.right = p.x;
        ic.top = ic.bottom = p.y;
    }
    // 提示框大小
    // (舊版 comctl32 v5.82 不支援 TTM_GETBUBBLESIZE，用字型量測文字寬度來估計，做法同選單提示)
    HFONT f = (HFONT)SendMessageW(g_toastTip, WM_GETFONT, 0, 0);
    HDC dc = GetDC(NULL);
    HGDIOBJ oldf = f ? SelectObject(dc, f) : NULL;
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, g_toastText.c_str(), (int)g_toastText.size(), &sz);
    if (oldf) SelectObject(dc, oldf);
    ReleaseDC(NULL, dc);
    int tw = sz.cx + MulDiv(16, dpi, 96), th = sz.cy + MulDiv(10, dpi, 96);
    // 工作列在哪一邊，就把提示框放在圖示的內側 (工作列在下方 = 顯示在圖示上方)
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromRect(&ic, MONITOR_DEFAULTTONEAREST), &mi);
    int dl = (int)(ic.left - mi.rcMonitor.left), dr = (int)(mi.rcMonitor.right - ic.right);
    int dt = (int)(ic.top - mi.rcMonitor.top), db = (int)(mi.rcMonitor.bottom - ic.bottom);
    int mn = std::min(std::min(dl, dr), std::min(dt, db));
    int gap = MulDiv(6, dpi, 96);
    int cx = (int)((ic.left + ic.right) / 2), cy = (int)((ic.top + ic.bottom) / 2);
    int x, y;
    if (mn == db) {
        x = cx - tw / 2;
        y = (int)ic.top - th - gap;
    } else if (mn == dt) {
        x = cx - tw / 2;
        y = (int)ic.bottom + gap;
    } else if (mn == dl) {
        x = (int)ic.right + gap;
        y = cy - th / 2;
    } else {
        x = (int)ic.left - tw - gap;
        y = cy - th / 2;
    }
    int margin = MulDiv(4, dpi, 96);
    if (x + tw > mi.rcMonitor.right - margin) x = (int)mi.rcMonitor.right - margin - tw;
    if (x < mi.rcMonitor.left + margin) x = (int)mi.rcMonitor.left + margin;
    if (y + th > mi.rcMonitor.bottom - margin) y = (int)mi.rcMonitor.bottom - margin - th;
    if (y < mi.rcMonitor.top + margin) y = (int)mi.rcMonitor.top + margin;
    SendMessageW(g_toastTip, TTM_TRACKPOSITION, 0, MAKELPARAM(x, y));
    SendMessageW(g_toastTip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    SetWindowPos(g_toastTip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);   // 確保顯示在設定視窗上面
    g_toastShown = true;
    SetTimer(g_hWnd, 8, 1800, NULL);   // 重複設定 = 重新計時
}

// 「項目：已啟用 / 已關閉」
static void ToastState(int nameId, bool on) {
    wchar_t b[256];
    wsprintfW(b, T(on ? S_TOAST_ON : S_TOAST_OFF), T(nameId));
    ShowToast(b);
}

// 連點兩下通知區域圖示：依設定的動作執行。
// 「開啟設定頁面」不需要遊戲；其他動作先確認遊戲是否在執行 (沒有就顯示提示視窗)，
// 切換後在圖示上方短暫顯示該項目目前是啟用還是關閉 (動作沒有生效時不顯示)。
static void OnTrayDoubleClick() {
    int a = g_dblAction;
    if (a == 0) {
        ShowSettingsDialog();
        return;
    }
    if (a >= 5) {   // 啟用 / 關閉圖片置頂、計時工具、放大鏡、滑鼠鍵、畫面鏡像 (不需要遊戲正在執行)
        bool before = false, after = false;
        int name = S_M_IMG;
        if (a == 5) {
            before = g_imgMaster;
            HandleImageCommand(ID_IMG_MASTER);
            after = g_imgMaster;
            name = S_M_IMG;
        } else if (a == 6) {
            before = g_tmrMaster;
            HandleTimerCommand(ID_TMR_MASTER);
            after = g_tmrMaster;
            name = S_M_TMR;
        } else if (a == 7) {
            before = g_mag.master;
            HandleMagCommand(ID_MAG_MASTER);
            after = g_mag.master;
            name = S_M_MAG;
        } else if (a == 8) {
            before = g_mk.master;
            HandleMkCommand(ID_MK_MASTER);
            after = g_mk.master;
            name = S_M_MK;
        } else if (a == 9) {
            before = g_mirMaster;
            HandleMirCommand(ID_MIR_MASTER);
            after = g_mirMaster;
            name = S_M_MIR;
        } else {
            before = g_dyeWnd != NULL;
            DyeToggle();
            after = g_dyeWnd != NULL;
            name = S_M_DYE;
        }
        if (after != before) ToastState(name, after);
        return;
    }
    if (GetClientPids().empty()) {
        ShowNoGameDialog();
        return;
    }
    if (a == 1) {
        bool before = g_borderless;
        ToggleBorderless();
        if (g_borderless != before) ToastState(S_BORDERLESS, g_borderless);
    } else if (a == 2) {
        bool before = g_hideTaskbar;
        HandleCommand(ID_HIDE_TASKBAR);
        if (g_hideTaskbar != before) ToastState(S_M_HIDE_TASKBAR, g_hideTaskbar);
    } else if (a == 3) {
        g_cpuEnabled = !g_cpuEnabled;
        SaveInt(L"CpuEnabled", g_cpuEnabled ? 1 : 0);
        WakeEngine();
        ToastState(S_M_LIMIT, g_cpuEnabled);
    } else if (a == 4) {
        bool before = g_ovEnabled;
        HandleOverlayCommand(ID_OV_ENABLE);   // 設定視窗開啟時不會切換 (和選單相同)
        if (g_ovEnabled != before) ToastState(S_M_MON, g_ovEnabled);
    }
}

// ---------------------------------------------------------------------------
//  名稱 / 通知區域提示 (滑鼠停留在通知區域圖示上時才更新，不需要背景輪詢)
// ---------------------------------------------------------------------------
static const wchar_t* PrioName(int lv) { return T(S_PRIO_1 + lv - 1); }
static const wchar_t* IoName(int lv) { return T(S_IO_1 + lv - 1); }

static std::wstring CoreTypeText(int core) {
    switch (g_coreType[core]) {
    case 1: return T(S_CORE_P);
    case 2: return TS(S_CORE_P_HT);
    case 3: return T(S_CORE_E);
    case 4: return TS(S_CORE_E_HT);
    case 5: return T(S_CORE_PHYS);
    case 6: return TS(S_CORE_HT);
    }
    return L"";
}

static std::wstring MaskToText(unsigned long long m) {
    std::wstring r;
    int i = 0;
    while (i < 64) {
        if (!((m >> i) & 1)) {
            ++i;
            continue;
        }
        int j = i;
        while (j + 1 < 64 && ((m >> (j + 1)) & 1)) ++j;
        wchar_t b[32];
        if (j > i) wsprintfW(b, L"%d-%d", i, j);
        else wsprintfW(b, L"%d", i);
        if (!r.empty()) r += L", ";
        r += b;
        i = j + 1;
    }
    return r.empty() ? std::wstring(L"?") : r;
}

// 工具提示文字 (通知區域圖示的提示最多 127 字元)：
//   Mabinogi Client Manager (限制中)
//   (空行)
//   目前的遊戲優先權 / 親和性
//   CPU: ... / GPU: ... / I/O: ... / 核心: ...
static std::wstring BuildTip() {
    std::wstring head = L"Mabinogi Client Manager";
    if (g_throttleOn) head += T(S_TIP_LIMITING);
    if (!g_showTip) return head;
    std::vector<DWORD> pids = GetClientPids();
    if (pids.empty()) return head + L"\n\n" + T(S_TIP_NOGAME);
    DWORD pid = pids[0];
    std::wstring cpuName = L"?", gpuName = L"?", ioName = L"?", cores = L"?";
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (h) {
        int lv = LevelFromPrioClass(GetPriorityClass(h));
        if (lv) cpuName = PrioName(lv);
        DWORD_PTR pm = 0, sm = 0;
        if (GetProcessAffinityMask(h, &pm, &sm) && pm) cores = MaskToText((unsigned long long)pm);
        int io = ReadIoHint(h);
        if (io >= 0) ioName = IoName(io + 1);
        CloseHandle(h);
    }
    LONG st = 0;
    int gc = ReadGpuClassPid(pid, &st);
    if (gc >= 0) {
        gpuName = PrioName(gc + 1);
    } else {
        wchar_t e[32];
        wsprintfW(e, L"?(%08X)", (unsigned int)st);   // 讀取失敗時附上系統狀態碼，方便診斷
        gpuName = e;
    }
    DWORD perr = g_prioErr;
    if (perr) {
        wchar_t e[32];
        wsprintfW(e, L" [!%lu]", (unsigned long)perr);   // 最近一次設定 CPU 優先權失敗的錯誤碼
        cpuName += e;
    }
    wchar_t buf[200];
    std::wstring body;
    wsprintfW(buf, T(S_TIP_CPU), cpuName.c_str());
    body += buf;
    wsprintfW(buf, T(S_TIP_GPU), gpuName.c_str());
    body += L"\n";
    body += buf;
    wsprintfW(buf, T(S_TIP_IO), ioName.c_str());
    body += L"\n";
    body += buf;
    wsprintfW(buf, T(S_TIP_CORES), cores.c_str());
    body += L"\n";
    body += buf;
    std::wstring hdr = T(S_TIP_HEADER);
    // 超過 127 字元時依序省略：空行、標題行 (核心清單在最後，最後才會被截斷)
    std::wstring full = head + L"\n\n" + hdr + L"\n" + body;
    if (full.size() <= 127) return full;
    full = head + L"\n" + hdr + L"\n" + body;
    if (full.size() <= 127) return full;
    return head + L"\n" + body;
}

static void ApplyTrayState() {
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.hIcon = g_throttleOn ? g_iconBlue : g_iconNormal;
    std::wstring tip = BuildTip();
    lstrcpynW(g_nid.szTip, tip.c_str(), 128);
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

static bool CursorOnTrayIcon() {
    NOTIFYICONIDENTIFIER nii;
    ZeroMemory(&nii, sizeof(nii));
    nii.cbSize = sizeof(nii);
    nii.hWnd = g_hWnd;
    nii.uID = 1;
    RECT r;
    if (!SUCCEEDED(Shell_NotifyIconGetRect(&nii, &r))) return false;
    POINT p;
    GetCursorPos(&p);
    return PtInRect(&r, p) != 0;
}

static ULONGLONG g_lastTipTick = 0;

// 滑鼠移到通知區域圖示上時 (系統會傳來 WM_MOUSEMOVE) 更新提示；停留期間每 2 秒再更新一次，離開後自動停止
static void OnTrayHover() {
    ULONGLONG now = GetTickCount64();
    if (now - g_lastTipTick >= 800) {
        g_lastTipTick = now;
        ApplyTrayState();
    }
    SetTimer(g_hWnd, 2, 2000, NULL);
}

// ---------------------------------------------------------------------------
//  選單
// ---------------------------------------------------------------------------
// 優先權等級由高到低顯示 (上面高、下面低)
static void AddLevelMenu(HMENU parent, const wchar_t* title, bool io, int maxLevel, int baseId, int current) {
    HMENU sub = CreatePopupMenu();
    for (int lv = maxLevel; lv >= 1; --lv)
        AppendMenuW(sub, MF_STRING | (current == lv ? MF_CHECKED : 0), baseId + lv, io ? IoName(lv) : PrioName(lv));
    AppendMenuW(parent, MF_POPUP, (UINT_PTR)sub, title);
}

// ---------------------------------------------------------------------------
//  選單提示：滑鼠停在特定選單項目上時 (WM_MENUSELECT)，用標準的 tooltips_class32 在選單旁邊顯示說明
// ---------------------------------------------------------------------------
static HWND g_menuTip = NULL;
static bool g_menuTipShown = false;
static std::wstring g_menuTipText;

static const wchar_t* MenuTipText(UINT id) {
    switch (id) {
    case ID_TOGGLE:
    case ID_LOCK:
    case ID_RESET:
        return T(S_TIP_WINDOWED);
    case ID_MOUSE_CLIP:
        return T(S_TIP_FULLSCREEN);
    }
    return NULL;
}

static void HideMenuTip() {
    if (!g_menuTip || !g_menuTipShown) return;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 1;
    SendMessageW(g_menuTip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
    g_menuTipShown = false;
}

static void ShowMenuTip(HMENU hm, UINT id, const wchar_t* text) {
    int count = GetMenuItemCount(hm), idx = -1;
    for (int i = 0; i < count; ++i) {
        if (GetMenuItemID(hm, i) == id) {
            idx = i;
            break;
        }
    }
    RECT rc;
    if (idx < 0 || !GetMenuItemRect(NULL, hm, (UINT)idx, &rc)) {
        HideMenuTip();
        return;
    }
    if (!g_menuTip) {
        g_menuTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                    CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, g_hWnd, NULL, g_hInst, NULL);
        if (!g_menuTip) return;
        TTTOOLINFOW ti0;
        ZeroMemory(&ti0, sizeof(ti0));
        ti0.cbSize = TTTOOLINFOW_V1_SIZE;
        ti0.uFlags = TTF_TRACK | TTF_ABSOLUTE;   // 追蹤式提示框：位置由我們指定
        ti0.hwnd = g_hWnd;
        ti0.uId = 1;
        ti0.lpszText = (LPWSTR)L"";
        SendMessageW(g_menuTip, TTM_ADDTOOLW, 0, (LPARAM)&ti0);
        SendMessageW(g_menuTip, TTM_SETMAXTIPWIDTH, 0, MulDiv(400, OverlayDpi(), 96));
    }
    g_menuTipText = text;
    TTTOOLINFOW ti;
    ZeroMemory(&ti, sizeof(ti));
    ti.cbSize = TTTOOLINFOW_V1_SIZE;
    ti.hwnd = g_hWnd;
    ti.uId = 1;
    ti.lpszText = (LPWSTR)g_menuTipText.c_str();
    SendMessageW(g_menuTip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
    // 估計提示框大小，決定放在選單項目的右側或左側 (選單靠近螢幕右緣時放左側)
    HFONT f = (HFONT)SendMessageW(g_menuTip, WM_GETFONT, 0, 0);
    HDC dc = GetDC(NULL);
    HGDIOBJ oldf = f ? SelectObject(dc, f) : NULL;
    SIZE sz = { 0, 0 };
    GetTextExtentPoint32W(dc, g_menuTipText.c_str(), (int)g_menuTipText.size(), &sz);
    if (oldf) SelectObject(dc, oldf);
    ReleaseDC(NULL, dc);
    int tw = sz.cx + MulDiv(16, OverlayDpi(), 96), th = sz.cy + MulDiv(10, OverlayDpi(), 96);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST), &mi);
    int gap = MulDiv(4, OverlayDpi(), 96);
    int x = rc.right + gap;
    if (x + tw > mi.rcWork.right) x = rc.left - tw - gap;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    int y = rc.top + ((rc.bottom - rc.top) - th) / 2;
    if (y + th > mi.rcWork.bottom) y = mi.rcWork.bottom - th;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    SendMessageW(g_menuTip, TTM_TRACKPOSITION, 0, MAKELPARAM(x, y));
    SendMessageW(g_menuTip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    g_menuTipShown = true;
}

static void ShowMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);
    int mode = g_mode;
    int ratio = g_ratio;
    HMENU m = CreatePopupMenu();
    // 遊戲正在執行但不是視窗模式 (全螢幕 / 無邊框全視窗)：切換無邊框與重置沒有作用，顯示為灰色 (沒有遊戲時維持可用，按下會顯示「遊戲未啟動」)
    bool inWindowedMode = true;
    {
        std::vector<HWND> gw = GetGameWindows();
        if (!gw.empty()) {
            inWindowedMode = false;
            for (size_t i = 0; i < gw.size(); ++i) {
                if (IsControllable(gw[i], GetState(gw[i]))) inWindowedMode = true;
            }
        }
    }
    UINT grayFlag = inWindowedMode ? 0 : MF_GRAYED;
    AppendMenuW(m, MF_STRING | grayFlag | (g_borderless ? MF_CHECKED : 0), ID_TOGGLE, T(S_M_TOGGLE));
    AppendMenuW(m, MF_STRING | (g_locked ? MF_CHECKED : 0), ID_LOCK, T(S_M_LOCK));
    AppendMenuW(m, MF_STRING | grayFlag, ID_RESET, T(S_M_RESET));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (g_hideTaskbar ? MF_CHECKED : 0), ID_HIDE_TASKBAR, T(S_M_HIDE_TASKBAR));
    AppendMenuW(m, MF_STRING | (g_mouseClip ? MF_CHECKED : 0), ID_MOUSE_CLIP, T(S_M_MOUSE_CLIP));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    HMENU adv = CreatePopupMenu();
    AddLevelMenu(adv, T(S_M_CPUPRIO), false, 6, ID_PRIO_CPU_BASE, g_cfgCpuPrio);

    HMENU aff = CreatePopupMenu();
    unsigned long long curMask = g_cfgAffMask;
    AppendMenuW(aff, MF_STRING, ID_AFF_ALL, T(S_AFF_ALL));
    if (g_hybrid) {
        AppendMenuW(aff, MF_STRING, ID_AFF_P, T(S_AFF_P));
        AppendMenuW(aff, MF_STRING, ID_AFF_PNOHT, TS(S_AFF_PNOHT).c_str());
        AppendMenuW(aff, MF_STRING, ID_AFF_E, T(S_AFF_E));
    } else if (g_maskPnoHT != g_maskAll) {
        AppendMenuW(aff, MF_STRING, ID_AFF_PNOHT, TS(S_AFF_NOHT).c_str());   // 有超執行緒 / SMT 的一般 CPU
    }
    AppendMenuW(aff, MF_SEPARATOR, 0, NULL);
    for (int i = 0; i < g_coreCount; ++i) {
        if (!((g_maskAll >> i) & 1)) continue;
        wchar_t label[200];
        std::wstring ct = CoreTypeText(i);
        wsprintfW(label, T(S_CORE_ITEM), i, ct.c_str());
        AppendMenuW(aff, MF_STRING | (((curMask >> i) & 1) ? MF_CHECKED : 0), ID_AFFCORE_BASE + i, label);
    }
    AppendMenuW(adv, MF_POPUP, (UINT_PTR)aff, T(S_M_CPUAFF));

    AddLevelMenu(adv, T(S_M_GPUPRIO), false, 6, ID_GPU_BASE, g_cfgGpuPrio);
    AddLevelMenu(adv, T(S_M_IOPRIO), true, 4, ID_IO_BASE, g_cfgIoPrio);
    AppendMenuW(adv, MF_SEPARATOR, 0, NULL);
    AppendMenuW(adv, MF_STRING | (g_showTip ? MF_CHECKED : 0), ID_SHOWTIP, T(S_M_TIPSHOW));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)adv, T(S_M_GAMEPRIO));

    HMENU cpu = CreatePopupMenu();
    AppendMenuW(cpu, MF_STRING | (g_cpuEnabled ? MF_CHECKED : 0), ID_CPU_ENABLE, T(S_M_ENABLE));
    AppendMenuW(cpu, MF_STRING | (g_eco ? MF_CHECKED : 0), ID_ECO, T(S_M_ECO));
    HMENU cond = CreatePopupMenu();
    AppendMenuW(cond, MF_STRING | (mode == 1 ? MF_CHECKED : 0), ID_CPU_ALW, T(S_C_ALWAYS));
    AppendMenuW(cond, MF_STRING | (mode == 2 ? MF_CHECKED : 0), ID_CPU_MIN, T(S_C_MIN));
    AppendMenuW(cond, MF_STRING | (mode == 3 ? MF_CHECKED : 0), ID_CPU_BG, T(S_C_BG));
    AppendMenuW(cpu, MF_POPUP, (UINT_PTR)cond, T(S_M_COND));
    HMENU rm = CreatePopupMenu();
    for (int i = 0; i < kRatioCount; ++i) {
        wchar_t label[16];
        wsprintfW(label, L"%d%%", kRatios[i]);
        AppendMenuW(rm, MF_STRING | (ratio == kRatios[i] ? MF_CHECKED : 0), ID_RATIO_BASE + i, label);
    }
    AppendMenuW(cpu, MF_POPUP, (UINT_PTR)rm, T(S_M_RATIO));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)cpu, T(S_M_LIMIT));
    BuildMonitorMenu(m);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    BuildImageMenu(m);
    BuildTimerMenu(m);
    BuildMagMenu(m);
    BuildMkMenu(m);
    BuildMirMenu(m);
    AppendMenuW(m, MF_STRING | Chk(g_dyeWnd != NULL), ID_DYE_TOGGLE, T(S_M_DYE));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    HMENU rs = CreatePopupMenu();
    AppendMenuW(rs, MF_STRING, ID_RESTART_CLIENT, T(S_M_RESTART_CLIENT));
    AppendMenuW(rs, MF_STRING, ID_RESTART_LAUNCHER, T(S_M_RESTART_LAUNCHER));
    AppendMenuW(rs, MF_STRING, ID_TERM, T(S_M_TERM));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)rs, T(S_M_RESTARTMENU));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    HMENU dbl = CreatePopupMenu();
    int da = g_dblAction;
    AppendMenuW(dbl, MF_STRING | (da == 0 ? MF_CHECKED : 0), ID_DBL_BASE + 0, T(S_DBL_SETTINGS));
    AppendMenuW(dbl, MF_STRING | (da == 1 ? MF_CHECKED : 0), ID_DBL_BASE + 1, T(S_M_TOGGLE));
    AppendMenuW(dbl, MF_STRING | (da == 2 ? MF_CHECKED : 0), ID_DBL_BASE + 2, T(S_DBL_TASKBAR));
    AppendMenuW(dbl, MF_STRING | (da == 3 ? MF_CHECKED : 0), ID_DBL_BASE + 3, T(S_DBL_CPU));
    AppendMenuW(dbl, MF_STRING | (da == 4 ? MF_CHECKED : 0), ID_DBL_BASE + 4, T(S_DBL_MON));
    AppendMenuW(dbl, MF_STRING | (da == 5 ? MF_CHECKED : 0), ID_DBL_BASE + 5, T(S_DBL_IMG));
    AppendMenuW(dbl, MF_STRING | (da == 6 ? MF_CHECKED : 0), ID_DBL_BASE + 6, T(S_DBL_TMR));
    AppendMenuW(dbl, MF_STRING | (da == 7 ? MF_CHECKED : 0), ID_DBL_BASE + 7, T(S_DBL_MAG));
    AppendMenuW(dbl, MF_STRING | (da == 8 ? MF_CHECKED : 0), ID_DBL_BASE + 8, T(S_DBL_MK));
    AppendMenuW(dbl, MF_STRING | (da == 9 ? MF_CHECKED : 0), ID_DBL_BASE + 9, T(S_DBL_MIR));
    AppendMenuW(dbl, MF_STRING | (da == 10 ? MF_CHECKED : 0), ID_DBL_BASE + 10, T(S_DBL_DYE));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)dbl, T(S_M_DBLCLICK));

    HMENU lang = CreatePopupMenu();
    int sel = g_langSetting;
    AppendMenuW(lang, MF_STRING | (sel == UL_AUTO ? MF_CHECKED : 0), ID_LANG_BASE + UL_AUTO, T(S_L_AUTO));
    for (int l = UL_ZHTW; l <= UL_KO; ++l) AppendMenuW(lang, MF_STRING | (sel == l ? MF_CHECKED : 0), ID_LANG_BASE + l, LangLabel(l));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)lang, T(S_M_LANG));
    AppendMenuW(m, MF_STRING, ID_SETTINGS, T(S_M_SETTINGS));
    AppendMenuW(m, MF_STRING, ID_EXIT, T(S_M_EXIT));

    SetForegroundWindow(hwnd);
    TrackPopupMenu(m, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, NULL);
    HideMenuTip();
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
}

static void HandleCommand(int id) {
    switch (id) {
    case ID_TOGGLE: ToggleBorderless(); break;
    case ID_RESET: ResetWindow(); break;
    case ID_LOCK: ToggleLock(); break;
    case ID_CPU_ENABLE:
        g_cpuEnabled = !g_cpuEnabled;
        SaveInt(L"CpuEnabled", g_cpuEnabled ? 1 : 0);
        WakeEngine();
        break;
    case ID_CPU_ALW: SetMode(1); break;
    case ID_CPU_MIN: SetMode(2); break;
    case ID_CPU_BG: SetMode(3); break;
    case ID_ECO:
        g_eco = !g_eco;
        SaveInt(L"Eco", g_eco ? 1 : 0);
        WakeEngine();
        break;
    case ID_SHOWTIP:
        g_showTip = !g_showTip;
        SaveInt(L"ShowTip", g_showTip ? 1 : 0);
        ApplyTrayState();
        break;
    case ID_AFF_ALL: SetAffMask((unsigned long long)g_maskAll); break;
    case ID_AFF_P: SetAffMask((unsigned long long)g_maskP); break;
    case ID_AFF_PNOHT: SetAffMask((unsigned long long)g_maskPnoHT); break;
    case ID_AFF_E: SetAffMask((unsigned long long)g_maskE); break;
    case ID_RESTART_CLIENT: StartRestart(false); break;
    case ID_RESTART_LAUNCHER: StartRestart(true); break;
    case ID_TERM:
        if (GetClientPids().empty()) ShowNoGameDialog();
        else TerminateAllClients(0);
        break;
    case ID_HIDE_TASKBAR:
        if (!g_hideTaskbar && GetClientPids().empty()) {   // 遊戲沒有執行時不能開啟 (關閉則隨時可以)
            ShowNoGameDialog();
            break;
        }
        g_hideTaskbar = !g_hideTaskbar;
        SaveInt(L"HideTaskbar", g_hideTaskbar ? 1 : 0);
        g_tbSig = 0;
        ApplyTaskbarButtons(g_hideTaskbar);
        break;
    case ID_MOUSE_CLIP:
        g_mouseClip = !g_mouseClip;
        if (g_mouseClip) LoadMouseClipMargin();   // 開啟時重新讀取隱藏設定，方便測試時修改 ini
        SaveInt(L"MouseClip", g_mouseClip ? 1 : 0);
        UpdateMouseClip();
        break;
    case ID_SETTINGS:
        ShowSettingsDialog();
        break;
    case ID_EXIT:
        DestroyWindow(g_hWnd);
        break;
    default:
        if (id >= ID_RATIO_BASE && id < ID_RATIO_BASE + kRatioCount) {
            g_ratio = kRatios[id - ID_RATIO_BASE];
            SaveInt(L"Ratio", g_ratio);
            WakeEngine();
        } else if (id > ID_PRIO_CPU_BASE && id <= ID_PRIO_CPU_BASE + 6) {
            SetCfg(g_cfgCpuPrio, L"CpuPriority", id - ID_PRIO_CPU_BASE);
            ApplyBaseToAll();
        } else if (id > ID_GPU_BASE && id <= ID_GPU_BASE + 6) {
            SetCfg(g_cfgGpuPrio, L"GpuPriority", id - ID_GPU_BASE);
            ApplyBaseToAll();
        } else if (id > ID_IO_BASE && id <= ID_IO_BASE + 4) {
            SetCfg(g_cfgIoPrio, L"IoPriority", id - ID_IO_BASE);
            ApplyBaseToAll();
        } else if (id >= ID_AFFCORE_BASE && id < ID_AFFCORE_BASE + 64) {
            // 切換單一核心：尚未設定時，以「全部核心」為起點
            unsigned long long cur = g_cfgAffMask;
            if (cur == 0) cur = (unsigned long long)g_maskAll;
            unsigned long long nm = (cur ^ (1ULL << (id - ID_AFFCORE_BASE))) & (unsigned long long)g_maskAll;
            if (nm == 0) Notify(T(S_NEED_ONE_CORE));
            else SetAffMask(nm);
        } else if (id >= ID_DBL_BASE && id <= ID_DBL_BASE + 10) {
            g_dblAction = id - ID_DBL_BASE;
            SaveInt(L"DoubleClick", g_dblAction);
        } else if (id >= ID_OV_ENABLE && id <= ID_OV_LAST) {
            HandleOverlayCommand(id);
        } else if (id >= ID_IMG_MASTER && id <= ID_IMG_LAST) {
            HandleImageCommand(id);
        } else if (id >= ID_TMR_MASTER && id <= ID_TMR_LAST) {
            HandleTimerCommand(id);
        } else if (id >= ID_MAG_MASTER && id <= ID_MAG_LAST) {
            HandleMagCommand(id);
        } else if (id >= ID_MK_MASTER && id <= ID_MK_LAST) {
            HandleMkCommand(id);
        } else if (id == ID_DYE_TOGGLE) {
            DyeToggle();
        } else if (id >= ID_MIR_MASTER && id <= ID_MIR_LAST) {
            HandleMirCommand(id);
        } else if (id >= ID_LANG_BASE && id <= ID_LANG_BASE + kLangCount) {
            const int oldLang = g_lang;
            g_langSetting = id - ID_LANG_BASE;
            ApplyLanguage();
            SaveString(L"Language", LangName(g_langSetting));
            ApplyTrayState();
            if (g_lang != oldLang) {   // 已開啟的視窗立即換成新語言
                DyeLangChanged();
                if (g_setDlg) PostMessageW(g_setDlg, WM_SD_LANG, 0, 0);
            }
        }
        break;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_wmTaskbarCreated && msg == g_wmTaskbarCreated) {
        Shell_NotifyIconW(NIM_ADD, &g_nid);   // explorer 重啟後補回通知區域圖示
        ReleaseTaskbarList();                 // 舊的 COM 物件已失效，下一次偵測時重新建立並再次隱藏
        g_tbLastApply = 0;
        return 0;
    }
    switch (msg) {
    case WM_TRAYICON:
        if (lp == WM_RBUTTONUP) ShowMenu(hwnd);
        else if (lp == WM_LBUTTONDBLCLK) OnTrayDoubleClick();
        else if (lp == WM_MOUSEMOVE) OnTrayHover();
        return 0;
    case WM_TIMER:
        if (wp == 1) {
            SyncWindows();
        } else if (wp == 4) {
            RegrayAllLocked();
            if (--g_regrayLeft <= 0) KillTimer(hwnd, 4);
        } else if (wp == 5) {
            KillTimer(hwnd, 5);
            ModeCheck();
        } else if (wp == 7) {
            UpdateMouseClip();
        } else if (wp == 20) {
            TmrTick();           // 倒數/計時器：計時中每 33 毫秒更新一次
        } else if (wp == 21) {
            TmrCheckCovered();   // 計時工具：被工作列 / 遊戲視窗蓋住時重新置頂
        } else if (wp == 22) {
            TmrHoverPoll();      // 計時工具：鎖定位置時，滑鼠不在圖示上就讓點擊穿透
        } else if (wp == 23) {
            NoteHoverPoll();     // 文字便利貼：鎖定時，滑鼠在捲動條上 (或按住 Ctrl) 才不穿透
        } else if (wp == 9) {
            ImgCheckCovered();   // 圖片置頂：被工作列 / 遊戲視窗蓋住時重新置頂
        } else if (wp == 8) {
            HideToast();   // 圖示上方的提示顯示時間到
        } else if (wp == 2) {
            if (CursorOnTrayIcon()) ApplyTrayState();   // 仍停留在圖示上：更新提示
            else KillTimer(hwnd, 2);                    // 已離開：停止更新
        }
        return 0;
    case WM_DISPLAYCHANGE:
        ImgSyncAll();   // 螢幕解析度 / 數量改變：重新修正圖片的位置
        g_magDirty = true;
        TmrDisplayChange();
        return 0;
    case MM_MCINOTIFY:
        TmrOnMci(wp, lp);   // 倒數/計時器：音效檔播放結束 (循環播放時重新播放)
        return 0;
    case WM_TMR_OPENSET:    // 計時器視窗的設定按鈕
        g_tmrSelReq = (int)wp;
        ShowSettingsDialog(SP_TMR);
        return 0;
    case WM_UI_REAPPLY:
        ApplyBaseSettings((DWORD)wp);
        return 0;
    case WM_UI_THROTTLE:
        g_throttleOn = (wp != 0);
        ApplyTrayState();
        if (g_ovHwnd && IsWindowVisible(g_ovHwnd)) RenderOverlay(false);   // 「(限制中)」標示隨狀態更新
        return 0;
    case WM_UI_OVERLAY:
        UpdateOverlayVisibility();
        if (g_ovHwnd && IsWindowVisible(g_ovHwnd)) RenderOverlay(false);
        return 0;
    case WM_MENUSELECT: {
        UINT flags = HIWORD(wp);
        if (flags == 0xFFFF && lp == 0) {   // 選單已關閉
            HideMenuTip();
            break;
        }
        if (flags & (MF_POPUP | MF_SYSMENU)) {   // 子選單標題：不顯示提示
            HideMenuTip();
            break;
        }
        const wchar_t* tip = MenuTipText(LOWORD(wp));
        if (tip) ShowMenuTip((HMENU)lp, LOWORD(wp), tip);
        else HideMenuTip();
        break;
    }
    case WM_COMMAND:
        HandleCommand((int)LOWORD(wp));
        return 0;
    case WM_QUERYENDSESSION:
        return TRUE;
    case WM_ENDSESSION:
        if (wp) ShutdownEngine();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
//  進入點
// ---------------------------------------------------------------------------
int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    g_hInst = hInstance;
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (hNt) {
        g_NtSuspend = (pfnNtProc)GetProcAddress(hNt, "NtSuspendProcess");
        g_NtResume = (pfnNtProc)GetProcAddress(hNt, "NtResumeProcess");
        g_NtQuery = (pfnNtQueryInformationProcess)GetProcAddress(hNt, "NtQueryInformationProcess");
        g_NtSetInfo = (pfnNtSetInformationProcess)GetProcAddress(hNt, "NtSetInformationProcess");
    }
    HMODULE hK = GetModuleHandleW(L"kernel32.dll");
    if (hK) g_SetProcInfo = (pfnSetProcessInformation)GetProcAddress(hK, "SetProcessInformation");
    HMODULE hGdi = LoadLibraryW(L"gdi32.dll");
    if (hGdi) {
        g_D3dkmtSetPrio = (pfnD3dkmtSetPriority)GetProcAddress(hGdi, "D3DKMTSetProcessSchedulingPriorityClass");
        g_D3dkmtGetPrio = (pfnD3dkmtGetPriority)GetProcAddress(hGdi, "D3DKMTGetProcessSchedulingPriorityClass");
    }

    // 救援參數：ClientManager.exe /resume  只解除遊戲暫停後離開
    // 結束參數：ClientManager.exe /exit  要求正在執行的本工具正常結束 (讓它先還原遊戲的圖示、優先權與暫停狀態) 後離開；
    // 給 build.bat 重新建置前使用，避免強制終止造成遊戲狀態殘留
    if (wcsstr(GetCommandLineW(), L"/exit") != NULL) {
        HWND other = FindWindowW(L"MabinogiClientManagerClass", NULL);
        if (other) {
            DWORD opid = 0;
            GetWindowThreadProcessId(other, &opid);
            HANDLE hp = opid ? OpenProcess(SYNCHRONIZE, FALSE, opid) : NULL;
            PostMessageW(other, WM_CLOSE, 0, 0);
            if (hp) {
                WaitForSingleObject(hp, 8000);
                CloseHandle(hp);
            }
        }
        return 0;
    }
    if (wcsstr(GetCommandLineW(), L"/resume") != NULL) {
        ResumeAllClients();
        RecoverStaleIcons();   // 遊戲視窗若還留著藍色圖示也一併換回去
        return 0;
    }

    g_mutex = CreateMutexW(NULL, TRUE, L"MabinogiClientManager_Mutex");
    if (!g_mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        LoadSettings();
        ApplyLanguage();
        MessageBoxW(NULL, T(S_ALREADY_RUNNING), L"Mabinogi Client Manager", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    // 讓座標與縮放比例 (125%/150%) 下的視窗計算正確
    HMODULE hU = GetModuleHandleW(L"user32.dll");
    if (hU) {
        pfnSetProcessDpiAwarenessContext setDpi = (pfnSetProcessDpiAwarenessContext)GetProcAddress(hU, "SetProcessDpiAwarenessContext");
        if (setDpi) setDpi((HANDLE)-4);   // PER_MONITOR_AWARE_V2
    }

    SetUnhandledExceptionFilter(CrashFilter);
    EnablePrivilege(L"SeIncreaseBasePriorityPrivilege");   // 設定即時優先權 / 高 I/O 優先權需要
    InitCpuTopology();
    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    g_qpcFreq = (double)fq.QuadPart;

    LoadSettings();
    ApplyLanguage();
    TmrLoadSettings();   // 預設的提示訊息依介面語言，所以要在語言套用之後讀取
    MagLoadSettings();
    MkLoadSettings();
    MirLoadSettings();
    DyeLoadSettings();
    MkSync();
    SndDbgStart();       // 聲音除錯 (ini 的 SoundDebug=1 才會啟用)

    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_pauseAck = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_monWake = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, SYNCHRONIZE | TIMER_MODIFY_STATE);
    g_hiRes = (g_timer != NULL);
    if (!g_timer) g_timer = CreateWaitableTimerW(NULL, FALSE, NULL);

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);   // ITaskbarList 需要
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);   // 選單提示 (tooltips_class32) 需要
    g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"MabinogiClientManagerClass";
    RegisterClassExW(&wc);
    g_hWnd = CreateWindowExW(0, L"MabinogiClientManagerClass", L"ClientManager", WS_OVERLAPPEDWINDOW, 0, 0, 0, 0, NULL, NULL, hInstance, NULL);

    g_iconNormal = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    if (g_iconNormal) {
        g_iconNormalOwned = true;
    } else {
        g_iconNormal = (HICON)LoadImageW(NULL, (ExeDir() + L"\\icon.ico").c_str(), IMAGE_ICON, 32, 32, LR_LOADFROMFILE);
        if (g_iconNormal) g_iconNormalOwned = true;
    }
    if (!g_iconNormal) g_iconNormal = LoadIconW(NULL, MAKEINTRESOURCEW(32512));
    g_iconBlue = CreateBlueIcon(g_iconNormal);

    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_hWnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = g_iconNormal;
    lstrcpynW(g_nid.szTip, L"Mabinogi Client Manager", 128);
    Shell_NotifyIconW(NIM_ADD, &g_nid);

    ResumeAllClients();   // 上次若被強制關閉，遊戲可能還停在暫停狀態
    RecoverStaleIcons();  // 以及還留著藍色圖示
    InitialSync();
    SaveAllSettings();
    SetTimer(g_hWnd, 1, g_syncInterval, NULL);
    if (g_affReset) Notify(T(S_AFF_RESET));   // 設定檔的核心配置與這台電腦不同，已重設親和性

    g_hook1 = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook2 = SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook3 = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook4 = SetWinEventHook(EVENT_SYSTEM_MENUSTART, EVENT_SYSTEM_MENUPOPUPSTART, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);

    g_engine = std::thread(EngineThread);
    CreateOverlayWindow();
    ImgSyncAll();
    TmrSyncAll();
    MagSync();
    MirSync();
    SndDbgDumpTimers();
    StartMonitor();
    UpdateFpsSession();
    UpdateOverlayVisibility();

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    SndDbgStop();
    DyeShutdown();
    MirShutdown();
    DyeEditShutdown();
    MkShutdown();
    MagShutdown();
    TmrShutdown();
    ImgShutdown();
    ReleaseMouseClip();                              // 結束本工具前先放掉滑鼠範圍限制
    if (g_menuTip) DestroyWindow(g_menuTip);
    if (g_toastTip) DestroyWindow(g_toastTip);
    if (g_hideTaskbar) ApplyTaskbarButtons(false);   // 結束本工具前先恢復遊戲的工作列按鈕 (設定仍保留，下次啟動會再套用)
    ReleaseTaskbarList();
    CoUninitialize();
    StopMonitor();
    StopFps();
    if (g_ovHwnd) DestroyWindow(g_ovHwnd);
    ShutdownEngine();
    if (g_hook1) UnhookWinEvent(g_hook1);
    if (g_hook2) UnhookWinEvent(g_hook2);
    if (g_hook3) UnhookWinEvent(g_hook3);
    if (g_hook4) UnhookWinEvent(g_hook4);
    if (g_hookGame) UnhookWinEvent(g_hookGame);
    KillTimer(g_hWnd, 1);
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    if (g_iconBlue && g_iconBlue != g_iconNormal) DestroyIcon(g_iconBlue);
    if (g_iconNormalOwned && g_iconNormal) DestroyIcon(g_iconNormal);
    if (g_timer) CloseHandle(g_timer);
    if (g_wake) CloseHandle(g_wake);
    if (g_pauseAck) CloseHandle(g_pauseAck);
    if (g_monWake) CloseHandle(g_monWake);
    if (g_mutex) {
        ReleaseMutex(g_mutex);
        CloseHandle(g_mutex);
    }
    return 0;
}
