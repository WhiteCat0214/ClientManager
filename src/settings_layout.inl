// ClientManager 模組：設定視窗頁面的版面常數
// 由 ClientManager.cpp 依序 #include 組成同一個編譯單元，不可單獨編譯，也不可任意調換 #include 的順序。

// ---------------------------------------------------------------------------
//  設定視窗的頁面版面 (單位：對話框單位)
//  頁面內容的 x 座標以 8 ~ 322 計算 (BuildSettingsTemplate 的 pg() 會再往右移，留出左側選單的位置)。
//  每一頁的群組框與控制項都用這裡的常數推算位置，不要各頁各寫一組數字，才不會對不齊：
//    - 群組框：x = PageX、寬 = PageW；群組框內左右各留 Pad，控制項的左緣 = InX、右緣 = InR
//    - 群組框之間 = Gap；群組框頂端到第一列 = Top；列與列之間 = Row (控制項都同高 ChkH，間隙固定 Space)
//    - 群組框底端：最後一列是控制項時留 BotPad，使上下兩側的視覺距離相等；最後一項是說明文字時留 BotPadNote
//    - 標籤 (靜態文字) 比同一列的控制項低 LblDY，讓文字與輸入框裡的文字水平對齊
//    - 同一頁中「標籤 + 下拉選單 / 輸入框」的控制項一律靠右對齊到 InR
// ---------------------------------------------------------------------------
namespace Lay {
    const int PageTop = 6;                  // 每一頁第一個元件的 y
    const int PageBottom = 394;             // 頁面內容的下緣 (和左側選單的下緣對齊)；以「效能監控」頁 (固定版面最長的一頁) 剛好放得下為準，其他語言的說明較長時說明框會出現捲軸
    const int PageX = 8;                    // 群組框的 x
    const int PageW = 314;                  // 群組框的寬
    const int Pad = 8;                      // 群組框內左右的留白
    const int InX = PageX + Pad;            // 群組框內控制項的左緣 (16)
    const int InW = PageW - Pad * 2;        // 群組框內可用的寬 (298)
    const int InR = PageX + PageW - Pad;    // 群組框內控制項的右緣 (314)
    const int CtlX = 116;                   // 「標籤 + 控制項」那一欄：控制項的 x (標籤欄寬 96)
    const int Ctl2X = 154;                  // 標籤比較長的頁面 (滑鼠鍵、染色小幫手) 的控制項欄 (標籤欄寬 134)
    const int ChkH = 12;                    // 核取方塊 / 按鈕 / 下拉選單 / 單行輸入框的高 (全部同高，列距才能一致)
    const int BtnH = ChkH;                  // 按鈕的高
    const int LblH = 10;                    // 單行標籤的高
    const int LblDY = 2;                    // 標籤比同一列控制項低多少
    const int Chk2H = 22;                   // 兩行文字的核取方塊的高
    const int Note2 = 18;                   // 兩行說明文字的高 (為了其他語言換行而預留，單行時底下會有空白)
    const int NoteDY = 2;                   // 說明文字是靠上對齊，字的上方空隙比核取方塊 / 按鈕小，所以要比同一列往下 2，上下的視覺間距才會和其他列相等
    const int Row = 16;                     // 列距 (控制項頂端到下一列頂端)
    const int Space = Row - ChkH;           // 控制項之間的垂直間隙 (4)
    const int Gap = 4;                      // 群組框之間的間距
    const int Top = 14;                     // 群組框頂端 -> 第一列
    const int CapHalf = 4;                  // 群組框的框線畫在標題文字的中央，所以框線離第一列比 Top 少半個標題高
    const int BotPad = Top - CapHalf;       // 最後一列 (控制項) -> 群組框底端：與框線到第一列的視覺距離相等 (10)
    const int BotPadNote = 2;               // 最後一項是說明文字時的底部留白 (說明文字的方塊本身已預留空白)
    // ---- 設定視窗的外框 ----
    const int DlgW = 416;                   // 視窗的寬
    const int BtnRowY = PageBottom + 8;     // 「確定 / 取消 / 套用」那一列的 y
    const int DlgH = BtnRowY + BtnH + 8;    // 視窗的高 (按鈕列下緣再留 8)
    // ---- 圖片置頂頁：每一列的 y (圖片與文字便利貼共用，依來源顯示不同的欄位) ----
    const int ImgG = PageTop + Row;         // 群組框頂端 (在最上面的「啟用」核取方塊下面)
    const int ImgR0 = ImgG + Top;           // 第 1 列
    inline int ImgRow(int k) { return ImgR0 + (k < 2 ? k : k + 1) * Row; }   // 第 1、2 列之間插入「僅在前景時顯示」
    const int ImgColR = 130;            // 第一欄輸入框的右緣 (和 Y 輸入框對齊)
    const int ImgColB = 142;            // 第二欄的左緣 (和「寬」對齊)
    const int ImgNoteB = 154;           // 便利貼右側項目的左緣 (和「自動換行」對齊)
    // ---- 計時工具頁：分頁標籤 (自己畫的) 的框與裡面的內容 ----
    const int TmrFrameY = PageTop + Row * 2;    // 分頁框頂端 (在組別選單那一列的下面)
    const int TmrBody = TmrFrameY + 22;         // 分頁內容的第 1 列 (標籤列的高度約 13 + 留白)
    const int TmrPad = 9;                       // 分頁內容最後一列 -> 分頁框下緣 (和標籤列到第 1 列的留白相等)
}
