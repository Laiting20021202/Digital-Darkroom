# 開發紀錄與跨機交接

更新於 2026-12-31。基準版本為 0.1.0，主分支為 `main`。先在 Ubuntu 實用驗收，得到使用者確認之後，才以 Mac 建立 iPad 版本。優先讓兩個平台共用演算法與驗收樣本。

## 接手時先做的事

1. 新電腦依 [README](../README.md) 複製專案。舊電腦先執行 `git status -sb`，保留自己的修改。乾淨時用 `git switch main` 和 `git pull --ff-only`。用 `git rev-parse HEAD` 核對版本。
2. 依平台重建，建置目錄不能複製到另一台機器。Ubuntu 執行五套測試，macOS 共享核心執行三套。測試使用程式生成的影像，不需連網或下載個人相片。
3. 用 `git switch -c codex/short-description` 分開工作。每個變更一個目的，提交前檢查 `git diff --check` 和 `git diff --cached --stat`。勿提交原始照片、個人調整檔、簽署憑證、建置產物或私人路徑。
4. 發行前同步更新根目錄 CMake 版本、[CHANGELOG](../CHANGELOG.md) 和這份交接紀錄。記錄驗收環境、失敗條件與尚未驗證事項。依 GitHub Actions 在 Ubuntu 22.04、24.04 及 Apple Silicon macOS 上的實際結果判讀。

## Mac 接手方法

先安裝 Xcode Command Line Tools 與 Homebrew。下列指令只建置無桌面依賴的核心和測試，適用於新的 Mac 工作目錄。

```bash
git clone https://github.com/Laiting20021202/Digital-Darkroom.git
cd Digital-Darkroom
brew install cmake ninja pkgconf libraw jpeg-turbo libtiff little-cms2
export CMAKE_PREFIX_PATH="$(brew --prefix jpeg-turbo):$(brew --prefix)"
cmake -S . -B build-core -G Ninja -DCMAKE_BUILD_TYPE=Release -DDD_BUILD_DESKTOP=OFF
cmake --build build-core --parallel 3
ctest --test-dir build-core --output-on-failure
```

目前沒有 Xcode App 專案。Homebrew 產生的主機函式庫不能直接連入 iPad。iPad 階段應先為 iPhoneOS arm64 及模擬器分別產出可連結的相依庫，停用指向主機的 pkg-config 探測，以目標 SDK 建置核心，才進行 SwiftUI 與 Metal 整合。保留 CPU 輸出作為比色基準。

## 模組責任

| 位置 | 責任 |
|---|---|
| [core/image.hpp](../core/image.hpp) | 不依賴 GTK 的 C++20 資料與操作介面。三通道交錯、線性 sRGB、D65，顯影期間保留超過 1 的亮部 |
| [core/raw.cpp](../core/raw.cpp) | LibRaw 解包感光資料及讀取相機參數。自行處理黑白電平、白平衡、Bayer 內插、顏色矩陣與方向 |
| [core/render.cpp](../core/render.cpp) | 線性縮圖、參數調整、轉為 sRGB 16 位元。預覽和匯出使用同一個列渲染函式 |
| [core/codecs.cpp](../core/codecs.cpp) | JPEG 輸入、ICC、EXIF 方向、JPEG / TIFF 逐列輸出。暫存檔和目標同一目錄，發布成品時禁止覆蓋 |
| [desktop](../desktop) | GTK 操作、預覽及前後比較、直方圖、非同步讀寫、使用者目錄與檔案鎖。iPad 不應連結本模組 |
| [tests](../tests) | RAW、色彩與預覽、編解碼、編輯儲存及原像素顯示測試 |

目前相片在記憶體中佔用約 12 bytes/像素，另有解碼器、快取與畫布開銷。逐列輸出只控制輸出暫存，沒有解決整張 RAW 解碼與完整浮點影像所需的記憶體。大檔及不同 RAM 壓力的量測仍是下一個技術關卡。

## 編輯配方 v1

Ubuntu 編輯狀態使用 GLib KeyFile。檔名為原圖位元組的 SHA-256 加上 `.ddedit`。鍵在 `[edit]` 內，`version=1`。曝光單位 EV、範圍 -5 至 +5。contrast、highlights、shadows、temperature、tint、vibrance、saturation 範圍均為 -100 至 100。全部為 0 時套用初始顯影。若缺少欄位、版本未知或數值越界就拒讀，以避免舊版重寫新資料。未來調整參數定義或顯影預設時需提供版本遷移和回歸測試。

## 初次開發紀錄

| 提交或階段 | 交付與驗證 |
|---|---|
| `4cbad49` | 初始化公開儲存庫 |
| `134417d` | 共享影像核心、合成 DNG、JPEG 與 TIFF 測試 |
| `07dc5fa` | Ubuntu 原生編輯器、配方 v1、檔案鎖、像素檢視、桌面啟動器與 DEB 打包 |
| `e474e58` | 建立持續整合。首次跨機測試發現 macOS 的測試暫存檔相容性與 Ubuntu 24.04 的 TIFF 標籤支援差異 |
| 0.1.0 交接 | 測試改用標準 C++ 建立暫存目錄，僅在 libtiff 缺少 CFA 標籤時補註冊，保留四種 Bayer 排列與完整像素檢查。補齊重建和接手說明 |

Ubuntu 22.04.5 x86_64 環境使用 GCC 11.4、GTK 4.6.9、LibRaw 0.20.2、libtiff 4.3、Little CMS 2.12。獨立審查重現並複驗了同內容相片多視窗鎖定、存檔失敗後的重試或放棄，以及 100% 檢視在奇數邊界的模糊問題。另測試過同名匯出競爭、磁碟短寫和錯誤輸入。尚未完成真實斷電、長時間壓力、實體 HiDPI、Wayland 或專業色彩校準驗收。

### 手動回歸樣本

可使用下列公開開發測試檔，樣本及其成片不放入儲存庫。各來源的授權與署名要求須個別確認。有效像素尺寸依測試版本紀錄，可能和相機標示或機內 JPEG 尺寸不同。

| 來源 | 機身 | 本次有效像素 |
|---|---|---|
| [NEF](https://github.com/letmaik/rawpy/blob/5ab750e3044b55549bf2b21ada46df815a016103/test/iss030e122639.NEF) | Nikon D3S | 4284 × 2844 |
| [CR2](https://raw.pixls.us/data/Canon/EOS%205D%20Mark%20II/08.canon.raw.cr2) | Canon EOS 5D Mark II | 5634 × 3752 |
| [ARW](https://raw.pixls.us/data/Sony/ILCE-6000/DSC01542.ARW) | Sony ILCE-6000 | 6024 × 4024 |

1. 確認原始檔雜湊，離線開檔，調整曝光、陰影與色溫，觀察直方圖。切換比較、拖動分隔線，以 100% 檢視邊緣。
2. 復原、重做、換圖重開，確認最後一次設定。第二個視窗同時編輯同一內容應被拒絕。
3. 匯出 JPEG 與 16 位元 TIFF，核對尺寸、ICC、位深、實際可讀取及原始雜湊未變。再次使用同名路徑，既有成品不得被替換。
4. 記錄峰值記憶體與顯影時間。不能把單張通過解讀為同品牌其他模式也通過。

## 下一步

先收集 Ubuntu 版實拍檔案的觀感及效能回饋。優先補上曝光基準、色彩及亮部過渡、分塊渲染、裁切與曲線。等 Ubuntu 可用性獲確認，再實作 iPad 的安全檔案存取、原生操作介面和離線原尺寸交件。維持免登入、無遙測、無雲端服務的原則。

發布前逐項審查相依庫、專案授權、素材、模型與 App Store 條款。此版本未指定對外的專案授權，沒有代替所有人選定開源條款。LibRaw 提供 LGPL 2.1 或 CDDL 1.0 選項，選擇與履行方式需在散布時依目標平台核實。請參考 [LibRaw](https://www.libraw.org/about)、[Little CMS](https://github.com/mm2/Little-CMS)、[libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo)、[LibTIFF](https://libtiff.gitlab.io/libtiff/) 及 [GTK](https://www.gtk.org/)。
