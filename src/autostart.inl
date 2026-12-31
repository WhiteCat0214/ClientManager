// ClientManager 模組：開機 (登入 Windows) 後自動啟動
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。

// ---------------------------------------------------------------------------
// 本程式需要系統管理員權限，「啟動」資料夾和 Run 登錄機碼無法啟動這種程式，
// 所以用工作排程器：使用者登入時，以最高權限執行目前這個 exe。
// 工作的內容直接用字串交給工作排程器 (COM)，不經過暫存檔，避免檔案在寫入與讀取之間被換掉。
static const wchar_t* const kAutoStartTask = L"MabinogiClientManager";

static std::wstring XmlEscape(const std::wstring& s) {
    std::wstring r;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'&') r += L"&amp;";
        else if (s[i] == L'<') r += L"&lt;";
        else if (s[i] == L'>') r += L"&gt;";
        else r += s[i];
    }
    return r;
}

// 排程預設值要改掉的部分：使用電池時也啟動、不限執行時間 (預設 3 天後停止)、一般優先權 (預設是低於一般)
static std::wstring AutoStartXml(const std::wstring& exe, const std::wstring& dir, const std::wstring& user) {
    std::wstring u = XmlEscape(user);
    return L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>"
           L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
           L"<RegistrationInfo><Description>Mabinogi Client Manager</Description></RegistrationInfo>"
           L"<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>" + u + L"</UserId></LogonTrigger></Triggers>"
           L"<Principals><Principal id=\"Author\"><UserId>" + u + L"</UserId>"
           L"<LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
           L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
           L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
           L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
           L"<Enabled>true</Enabled><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>"
           L"<Actions Context=\"Author\"><Exec><Command>" + XmlEscape(exe) + L"</Command>"
           L"<WorkingDirectory>" + XmlEscape(dir) + L"</WorkingDirectory></Exec></Actions></Task>";
}

// 建立 (on = true) 或刪除排程工作；回傳是否成功。呼叫的執行緒要已初始化 COM
static bool AutoStartApply(bool on) {
    ITaskService* svc = NULL;
    if (FAILED(CoCreateInstance(CLSID_TaskScheduler, NULL, CLSCTX_INPROC_SERVER, IID_ITaskService, (void**)&svc))) return false;
    VARIANT none;
    VariantInit(&none);
    ITaskFolder* root = NULL;
    BSTR rootPath = SysAllocString(L"\\");
    BSTR name = SysAllocString(kAutoStartTask);
    HRESULT hr = svc->Connect(none, none, none, none);
    if (SUCCEEDED(hr)) hr = svc->GetFolder(rootPath, &root);
    if (SUCCEEDED(hr) && on) {
        wchar_t exe[MAX_PATH * 2], domain[256], user[256];
        exe[0] = domain[0] = user[0] = 0;
        GetModuleFileNameW(NULL, exe, MAX_PATH * 2);
        GetEnvironmentVariableW(L"USERDOMAIN", domain, 256);
        GetEnvironmentVariableW(L"USERNAME", user, 256);
        // 工作已經存在、啟用中且指向目前的 exe：不重寫 (每次啟動都改寫排程，容易被防毒軟體當成可疑行為)
        {
            IRegisteredTask* old = NULL;
            bool same = false;
            if (SUCCEEDED(root->GetTask(name, &old)) && old) {
                VARIANT_BOOL enabled = VARIANT_FALSE;
                BSTR cur = NULL;
                if (SUCCEEDED(old->get_Enabled(&enabled)) && enabled != VARIANT_FALSE && SUCCEEDED(old->get_Xml(&cur)) && cur) {
                    same = std::wstring(cur).find(L"<Command>" + XmlEscape(exe) + L"</Command>") != std::wstring::npos;
                }
                if (cur) SysFreeString(cur);
                old->Release();
            }
            if (same) {
                root->Release();
                svc->Release();
                SysFreeString(rootPath);
                SysFreeString(name);
                return true;
            }
        }
        BSTR xml = SysAllocString(AutoStartXml(exe, ExeDir(), std::wstring(domain) + L"\\" + user).c_str());
        IRegisteredTask* task = NULL;
        hr = root->RegisterTask(name, xml, TASK_CREATE_OR_UPDATE, none, none, TASK_LOGON_INTERACTIVE_TOKEN, none, &task);
        if (task) task->Release();
        SysFreeString(xml);
    } else if (SUCCEEDED(hr)) {
        hr = root->DeleteTask(name, 0);
        if (hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) hr = S_OK;   // 本來就沒有
    }
    if (root) root->Release();
    svc->Release();
    SysFreeString(rootPath);
    SysFreeString(name);
    return SUCCEEDED(hr);
}

// 啟動時：已勾選的話重新登記一次 (資料夾搬移過，或工作被刪掉時可以補回)。在背景執行，不拖慢啟動
static void AutoStartRefresh() {
    if (!g_autoStart) return;
    std::thread([] {
        if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) return;
        AutoStartApply(true);
        CoUninitialize();
    }).detach();
}
