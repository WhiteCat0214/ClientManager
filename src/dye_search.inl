// ClientManager 模組：染色小幫手：搜尋、取得色盤、移動游標、執行緒
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。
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
