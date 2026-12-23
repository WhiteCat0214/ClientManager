// ClientManager 模組：輸入執行緒 (滑鼠 / 鍵盤攔截與滑鼠鍵)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。

// ---------------------------------------------------------------------------
// 低階攔截 (WH_MOUSE_LL / WH_KEYBOARD_LL) 是同步的：安裝它的執行緒沒空時，整個系統的滑鼠與鍵盤都要等。
// 所以裝在專用的執行緒上，介面執行緒在忙 (畫面鏡像、放大鏡、開視窗…) 不會拖慢輸入。
//   * 安裝 / 移除攔截、滑鼠鍵的計時器與 Raw Input 視窗：一律用 InputCall 在輸入執行緒上執行
//   * InputCall 會等執行完才返回，執行期間介面執行緒停在原地，所以兩邊不會同時改同一份資料
//   * 攔截函式需要介面的狀態時，只在少數情況用 SendMessageTimeout 問主視窗 (下面兩個訊息)
#define WM_IN_TMRHOVER (WM_APP + 50)   // 主視窗：滑鼠在鎖定的計時器上 (wp = x, lp = y)
#define WM_IN_MAGMID   (WM_APP + 51)   // 主視窗：按下中鍵，回傳 1 = 取色模式要吃掉這次按鍵
#define WM_IN_CALL     (WM_APP + 52)   // 輸入執行緒：執行一個函式

static std::thread g_inThread;
static HWND g_inWnd = NULL;   // 輸入執行緒的訊息視窗 (NULL = 沒有啟動，InputCall 直接在呼叫端執行)

static LRESULT CALLBACK InputProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_IN_CALL) {
        (*(const std::function<void()>*)lp)();
        return 0;
    }
    if (msg == WM_CLOSE) {
        DestroyWindow(h);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void InputCall(const std::function<void()>& fn) {
    if (g_inWnd) SendMessageW(g_inWnd, WM_IN_CALL, 0, (LPARAM)&fn);
    else fn();
}

static void InputStart() {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = InputProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = L"MabinogiClientManagerInput";
    if (!RegisterClassExW(&wc)) return;
    HANDLE ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ready) return;
    g_inThread = std::thread([ready] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        g_inWnd = CreateWindowExW(0, L"MabinogiClientManagerInput", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInst, NULL);
        bool ok = g_inWnd != NULL;
        SetEvent(ready);
        if (!ok) return;
        MSG m;
        while (GetMessageW(&m, NULL, 0, 0) > 0) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    });
    WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
}

// 結束：攔截要先移除完 (各功能的 Shutdown) 才呼叫
static void InputStop() {
    if (!g_inThread.joinable()) return;
    if (g_inWnd) PostMessageW(g_inWnd, WM_CLOSE, 0, 0);
    g_inThread.join();
    g_inWnd = NULL;
}

// 安裝或移除一個低階攔截
static void InputHook(HHOOK* hook, int id, HOOKPROC proc, bool want) {
    if (want == (*hook != NULL)) return;   // *hook 只在 InputCall 期間改變，這裡讀是安全的
    InputCall([=] {
        if (want) {
            if (!*hook) *hook = SetWindowsHookExW(id, proc, g_hInst, 0);
        } else if (*hook) {
            UnhookWindowsHookEx(*hook);
            *hook = NULL;
        }
    });
}
