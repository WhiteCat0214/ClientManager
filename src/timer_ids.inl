// ClientManager 模組：計時器編號 (SetTimer / KillTimer / WM_TIMER)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
// 編號只需要在「同一個視窗」內不重複，所以依視窗分組
enum {   // 主視窗 g_hWnd
    TIMER_SYNC = 1,          // 同步遊戲視窗狀態
    TIMER_TRAYHOVER = 2,     // 滑鼠停在通知區域圖示上時更新提示
    TIMER_REGRAY = 4,        // 限制樣式連續重塗
    TIMER_MODECHECK = 5,     // 延後確認無邊框 / 鎖定狀態
    TIMER_CLIP = 7,          // 鎖定滑鼠範圍
    TIMER_TOAST = 8,         // 圖示上方提示的顯示時間
    TIMER_IMGCOVER = 9,      // 圖片置頂：被蓋住時重新置頂
    TIMER_TMRTICK = 20,      // 計時工具：計時中更新畫面
    TIMER_TMRCOVER = 21,     // 計時工具：被蓋住時重新置頂
    TIMER_TMRHOVER = 22,     // 計時工具：鎖定位置時的滑鼠偵測
    TIMER_NOTEHOVER = 23,    // 文字便利貼：鎖定時的滑鼠偵測
    TIMER_UPDATE = 24,       // 自動更新：定時檢查
    TIMER_UPDAPPLY = 25,     // 自動更新：等設定視窗關閉後安裝
    TIMER_CLOCK = 26,        // 計時工具：時鐘更新 (一次性，每次重新算下一次的時刻)
    TIMER_TMRSIZE = 27       // 計時工具：滑鼠在浮層上時偵測 Ctrl (顯示縮放邊框)
};
enum { TIMER_SD_LOG = 1, TIMER_SD_GEAR = 2, TIMER_SD_LANG = 3, TIMER_SD_SCROLL = 4 };            // 設定視窗
enum { TIMER_DYE_TOPMOST = 1, TIMER_DYE_TIP = 2, TIMER_DYE_BADGE = 3 };     // 染色小幫手視窗
enum { TIMER_DYEEDIT_REDRAW = 1 };                                          // 染色小幫手的座標編輯
enum { TIMER_MAG_FRAME = 1, TIMER_MAG_PICKTIP = 2 };                        // 放大鏡 (畫面 / 「已複製」提示)
enum { TIMER_MIR_FRAME = 1 };                                               // 畫面鏡像
enum { TIMER_MIREDIT_PREVIEW = 1 };                                         // 畫面鏡像的編輯工具列
enum { TIMER_OV_COVER = 3 };                                                // 效能監控浮層
enum { TIMER_IMG_FRAME = 1 };                                               // 圖片置頂視窗 (GIF 下一格)
enum { TIMER_NOTE_FILE = 1, TIMER_NOTE_SBHIDE = 2 };                        // 文字便利貼視窗
enum { TIMER_NOTEEDIT_SCROLL = 1 };                                         // 便利貼編輯層
