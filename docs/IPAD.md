# Digital Darkroom 0.23.0 · iPad 原生預覽

若要直接在 iPad 安裝，請參考 [PWA 網頁版](PWA.md)。以下為需要 Apple 工具鏈的原生程式。

這是整套相片編輯器的 iPad 專案。包內含 SwiftUI、ImageIO、Core Image 與 C++20 程式，沒有網頁、遠端服務、內嵌私人相片或預先計算的試印。開啟後從自己的「檔案」或「照片」開始。專案宣告 iPadOS 17 起，實際建置和安裝還受開發工具及裝置版本影響。

## 取得與開啟

1. 可以從 [iPad editor](https://github.com/Laiting20021202/Digital-Darkroom/actions/workflows/ipad.yml) 通過驗收的建置下載 DigitalDarkroom.swiftpm.zip，或在專案根目錄執行 `python3 ipad/package.py`。會產生完整的 `build/iPad/DigitalDarkroom.swiftpm` 及同名 ZIP。打包只需要 Python 3，請勿只複製原始的 ipad 資料夾，共用引擎位於 core。
2. 若使用 iPad，將 ZIP 存入「檔案」，點一下解壓縮，嘗試以 [Swift Playground](https://apps.apple.com/tw/app/swift-playground/id908519492) 開啟整個 DigitalDarkroom.swiftpm，按執行。這是含本機 C++ 目標的 App Playground。尚未確認 iPad 內的 Swift Playground 能編譯這個混合語言專案，請保留 Mac 建置途徑。
3. Mac 使用 Xcode 開啟整個套件，選擇 DigitalDarkroom、iPad 模擬器或已信任的實體 iPad，按 Run。實機需在 Signing & Capabilities 選擇自己的 Team，必要時更改 bundle identifier。請維持相同識別碼及簽署團隊以沿用本機圖庫。
4. 要驗證乾淨建置可在有 Xcode 和 iOS Simulator runtime 的 Mac，從版本庫根目錄執行 `bash ipad/test-apple.sh`。該腳本另建及清除專用模擬器，無須使用個人相片。裝置建置關閉簽署，無法當成 IPA 安裝。

## 觸控操作

- **匯入與圖庫**　先將原始照片下載到裝置。點「開啟相片」可從「檔案」多選，建議相機 RAW 從此處匯入。點「照片圖庫」可用系統挑選器。圖庫保存沙盒複本、縮圖、版本及配方，按檔名、標題、相機、鏡頭、關鍵字、評等或旗標查找。再次匯入相同相片會建立另一份複本。
- **調整**　點工具標題選光線、顏色、曲線、效果、細節、光學等面板。滑桿可拖曳，也能點減號和加號。點數值列回到預設。按住照片或點眼睛比較，點兩下或用雙指縮放。直向小視窗使用下方編輯面板。
- **描述檔**　選中性、彩色、單色或 20 款底片，可收藏、分類和調總量。開啟 Film Print 後獨立選負片、相紙、兩段曝光、顆粒及光暈。點眼睛在這一頁比較時會保留手動調整，暫時關閉描述檔與沖印。相機預設只對之後新匯入、能辨識機型的 RAW 生效。
- **局部與幾何**　可直接在畫面畫遮色片、拖裁切或拉出引導線。選「新增」另建一層。「來源位置」可調整仿製與修復取樣。拖曳到右下「放開取消」放棄本筆。畫面上顯示操作輪廓，實際羽化和色彩範圍由核心依像素計算。
- **記錄與批次**　資訊頁可設旗標、星等和版本。右上「⋯」複製設定，回格點選取多張再貼上。只貼調色會保留對方的構圖和局部調整。批次貼上前建立「貼上前」版本，點版本可回復。手動復原與重做保存於本次編輯階段。
- **輸出**　點分享圖示選「匯出為」，可輸出 JPEG、16 位元 TIFF、32 位元浮點 HDR TIFF 或原始複本。編輯成品可選 sRGB、Adobe RGB、Display P3，選擇尺寸、銳利化、浮水印及中繼資料。預設不含 GPS。原始複本包含原有的所有資訊。完成後在系統選擇器指定寫入位置。

## 資料與平台差異

| 項目 | iPad 預覽版 |
|---|---|
| 顯影 | Swift 經 C 介面傳遞參數和影像，與 Ubuntu 共用 C++ 的顏色、局部編輯、顯影與幾何演算法 |
| RAW | Apple CIRAWFilter 解碼，支援機型依 iPadOS 而定。與 Ubuntu LibRaw 解碼及亮部重建不同，初始曝光及像素可能有差異 |
| 即時預覽 | 目前長邊 1600，放大以此預覽檢視。全尺寸匯出重新解碼原檔 |
| 輸出與記憶體 | 依列處理輸出，完整解碼仍需線性 RGB 緩衝及解碼器工作空間。超過可用記憶體保護值會回報錯誤。顯影運算為 CPU，Apple 解碼與系統 UI 的硬體使用由平台決定 |
| 編輯記錄 | 本機 Application Support/Darkroom 內為獨立圖庫，未實作 Ubuntu .ddedit 直接互匯及跨裝置同步。刪除 App 前請另存原檔及成品 |
| 上架 | 專案包供建置，並非已簽署 App。上架前仍需實機驗證、正式圖示、簽署及 App Store 送審 |

## 實機驗收順序

先在飛航模式從「檔案」開啟本機 JPEG、HEIF、PNG、TIFF、受支援的 DNG 及相機 RAW。驗證橫直向與多工視窗、系統照片權限、兩指縮放、拖曳時照片穩定度、背景切換、色域及 24 MP 以上匯出峰值。分別以 sRGB 與 Adobe RGB 輸出一張帶底片沖印與局部筆刷的照片並以色彩管理軟體回讀。模擬器驗收和 Ubuntu 合成影像測試無法取代實機步驟。
