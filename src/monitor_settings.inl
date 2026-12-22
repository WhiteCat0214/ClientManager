// ClientManager 模組：效能監控設定視窗 (套用 / 確定 / 取消)
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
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

