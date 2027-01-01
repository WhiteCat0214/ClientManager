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
#include <functional>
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
#include <dwmapi.h>      // 畫面鏡像的 DWM thumbnail
#include <taskschd.h>    // 開機自動啟動 (工作排程器)
#include <bcrypt.h>      // 自動更新：SHA-256 與簽章驗證
#include <winhttp.h>     // 自動更新：下載
#include "version.h"
#include "update_key.h"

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
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "taskschd.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "winhttp.lib")

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

#define WM_TRAYICON    (WM_APP + 1)
#define WM_UI_THROTTLE (WM_APP + 2)
#define WM_UI_OVERLAY  (WM_APP + 4)   // 取樣執行緒通知 UI 重繪監控視窗
#define WM_UI_REAPPLY  (WM_APP + 3)   // 限制解除後，請 UI 執行緒再套用一次優先權 / 親和性設定
#define WM_UPD_CHECKED    (WM_APP + 60)   // 自動更新：檢查完畢 (lp = UpdResult*)
#define WM_UPD_DOWNLOADED (WM_APP + 61)   // 自動更新：下載完畢 (lp = UpdResult*)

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
    ID_DYE_TOGGLE = 2100,      // 染色小幫手：開啟 / 關閉視窗
    ID_UPDATE = 2200           // 有新版本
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
static bool g_autoStart = false;   // 開機 (登入) 後自動啟動 (ini 的 AutoStart)
static bool g_autoUpdate = true;   // 自動檢查更新 (ini 的 AutoUpdate)
static int g_updHours = 6;         // 自動檢查的間隔，小時 (ini 的 UpdateHours)
static const int kUpdHours[6] = { 1, 3, 6, 12, 24, 168 };
static bool UpdHoursValid(int h) {
    for (int v : kUpdHours) {
        if (v == h) return true;
    }
    return false;
}
static UINT UpdEveryMs() { return (UINT)g_updHours * 60u * 60u * 1000u; }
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
static std::atomic<bool> g_ovFgOnly(false);         // 僅在遊戲視窗於前景時顯示 (開啟監控設定視窗期間不受影響)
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
static void TmrUpdateVisibility();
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

// ============================================================================
//  功能模組：依序 #include 組成同一個編譯單元 (順序不可任意調換)
// ============================================================================
#include "lang.inl"
#include "timer_ids.inl"
#include "core_config.inl"
#include "update_core.inl"
#include "input.inl"
#include "stage.inl"
#include "process.inl"
#include "autostart.inl"
#include "game_window.inl"
#include "cpu_limit.inl"
#include "guard.inl"
#include "tray.inl"
#include "monitor.inl"
#include "image_pin.inl"
#include "note.inl"
#include "pin_windows.inl"
#include "tts_text.inl"
#include "tmr_sound.inl"
#include "timer.inl"
#include "tmr_clock.inl"
#include "tmr_resize.inl"
#include "tmr_chime.inl"
#include "monitor_settings.inl"
#include "magnifier.inl"
#include "mirror.inl"
#include "mouse_keys.inl"
#include "settings_layout.inl"
#include "settings_core.inl"
#include "settings_scroll.inl"
#include "settings_check.inl"
#include "settings_image.inl"
#include "settings_notefit.inl"
#include "settings_magnifier.inl"
#include "settings_mouse_keys.inl"
#include "settings_mouse_input.inl"
#include "settings_chime.inl"
#include "settings_timer.inl"
#include "settings_mirror.inl"
#include "settings_dialog.inl"
#include "dye_core.inl"
#include "dye_edit.inl"
#include "dye_search.inl"
#include "dye_window.inl"
#include "update.inl"
#include "menu.inl"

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

    // 守護行程：ClientManager.exe /guard 主行程ID 序號 (由本程式自己啟動，見 guard.inl)
    DWORD guardPid = 0;
    unsigned guardSeq = 0;
    if (GuardParseArgs(GetCommandLineW(), &guardPid, &guardSeq)) {
        GuardRun(guardPid, guardSeq);
        return 0;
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
        LoadSettings();
        RecoverStalePriority();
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
    InputStart();        // 輸入攔截專用的執行緒 (input.inl)
    SndThreadStart();   // 計時工具的聲音執行緒 (tmr_sound.inl)
    MkSync();
    SndDbgStart();       // 聲音除錯 (ini 的 SoundDebug=1 才會啟用)

    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_pauseAck = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_monWake = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, SYNCHRONIZE | TIMER_MODIFY_STATE);
    g_hiRes = (g_timer != NULL);
    if (!g_timer) g_timer = CreateWaitableTimerW(NULL, FALSE, NULL);

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);   // ITaskbarList 需要
    TmrRefreshDefaults();   // 預設文字跟著介面語言 (查發音人語系需要 COM)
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
    RecoverStalePriority();   // 以及停在低優先權 / 節能模式
    InitialSync();
    SaveAllSettings();
    AutoStartRefresh();
    SetTimer(g_hWnd, TIMER_SYNC, g_syncInterval, NULL);
    if (g_affReset) Notify(T(S_AFF_RESET));   // 設定檔的核心配置與這台電腦不同，已重設親和性

    g_hook1 = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook2 = SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook3 = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    g_hook4 = SetWinEventHook(EVENT_SYSTEM_MENUSTART, EVENT_SYSTEM_MENUPOPUPSTART, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);

    g_engine = std::thread(EngineThread);
    GuardSync();
    CreateOverlayWindow();
    ImgSyncAll();
    TmrSyncAll();
    MagSync();
    MirSync();
    SndDbgDumpTimers();
    StartMonitor();
    UpdateFpsSession();
    UpdateOverlayVisibility();
    SetTimer(g_hWnd, TIMER_UPDATE, kUpdFirstMs, NULL);
    UpdCleanupStart(GetCommandLineW());  // 要在回報之前：此時舊程序一定還在
    UpdSignalReady(GetCommandLineW());   // 由更新啟動時：回報啟動完成
    if (wcsstr(GetCommandLineW(), L"/updatefailed") != NULL) Notify(T(S_UPD_ROLLED));

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    ShutdownEngine();   // 最先解除遊戲的暫停：後面任何一個關閉動作卡住，遊戲也不會停在暫停狀態
    SndDbgStop();
    DyeShutdown();
    MirShutdown();
    DyeEditShutdown();
    MkShutdown();
    MagShutdown();
    TmrShutdown();
    ImgShutdown();
    InputStop();
    SndThreadStop();
    ReleaseMouseClip();                              // 結束本工具前先放掉滑鼠範圍限制
    if (g_menuTip) DestroyWindow(g_menuTip);
    if (g_toastTip) DestroyWindow(g_toastTip);
    if (g_hideTaskbar) ApplyTaskbarButtons(false);   // 結束本工具前先恢復遊戲的工作列按鈕 (設定仍保留，下次啟動會再套用)
    ReleaseTaskbarList();
    CoUninitialize();
    StopMonitor();
    StopFps();
    if (g_ovHwnd) DestroyWindow(g_ovHwnd);
    if (g_hook1) UnhookWinEvent(g_hook1);
    if (g_hook2) UnhookWinEvent(g_hook2);
    if (g_hook3) UnhookWinEvent(g_hook3);
    if (g_hook4) UnhookWinEvent(g_hook4);
    if (g_hookGame) UnhookWinEvent(g_hookGame);
    KillTimer(g_hWnd, TIMER_SYNC);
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
    if (g_updApply) {   // 各功能都已正常結束，可以替換程式
        DestroyWindow(g_hWnd);
        UpdSwapAndRestart();
    }
    return 0;
}
