# 開發紀錄與跨機交接

更新於 2026-12-31。基準版本為 0.10.0，主分支為 `main`。先在 Ubuntu 實用驗收，得到使用者確認之後，才以 Mac 建立 iPad 版本。優先讓兩個平台共用演算法與驗收樣本。

## 接手時先做的事

1. 新電腦依 [README](../README.md) 複製專案。舊電腦先執行 `git status -sb`，保留自己的修改。乾淨時用 `git switch main` 和 `git pull --ff-only`。用 `git rev-parse HEAD` 核對版本。
2. 依平台重建，建置目錄不能複製到另一台機器。Ubuntu 安裝 xvfb 和 xauth 後可執行完整測試，沒有 xvfb-run 會略過 editor，macOS 僅執行共享核心測試。測試使用程式生成的影像，不需連網或下載個人相片。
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

目前沒有 Xcode App 專案。Homebrew 產生的主機函式庫不能直接連入 iPad。iPad 階段應先為 iPhoneOS arm64 及模擬器分別產出可連結的相依庫，停用指向主機的 pkg-config 探測，以目標 SDK 建置核心，再以 SwiftUI 連接共用運算核心。匯入、預覽、編輯和全尺寸匯出均須能離線以 CPU 執行。

## 模組責任

| 位置 | 責任 |
|---|---|
| [core/image.hpp](../core/image.hpp) | 不依賴 GTK 的 C++20 資料與操作介面。三通道交錯、線性 sRGB、D65，顯影期間保留超過 1 的亮部 |
| [core/raw.cpp](../core/raw.cpp) | LibRaw 解包感光資料及讀取相機參數。自行處理黑白電平、白平衡、Bayer 內插、顏色矩陣與方向 |
| [core/render.cpp](../core/render.cpp) | 線性縮圖、曝光估計、亮暗部與色彩調整、sRGB 編碼、八色混色和四條曲線 |
| [core/geometry.cpp](../core/geometry.cpp) | 依有效影像方向計算旋轉、拉直和裁切。render_span 只取可見部分，render_row 輸出整列，兩者共用 develop_span |
| [core/codecs.cpp](../core/codecs.cpp) | JPEG 輸入、ICC、EXIF 方向、JPEG / 16-bit、32-bit TIFF 逐列輸出、ICC 轉換與降尺寸。暫存檔和目標同一目錄，發布成品時禁止覆蓋 |
| [desktop](../desktop) | GTK 操作、預覽及前後比較、直方圖、非同步讀寫、使用者目錄與檔案鎖。iPad 不應連結本模組 |
| [tests](../tests) | RAW、色彩與預覽、編解碼、編輯儲存及原像素顯示測試 |

0.2.0 的相片在記憶體中佔用約 12 bytes/像素，另有解碼器、快取與畫布開銷。逐列輸出只控制輸出暫存，沒有解決整張 RAW 解碼與完整浮點影像所需的記憶體。大檔及不同 RAM 壓力的量測仍是下一個技術關卡。

## 0.10.0 · 2026-12-31 · Ubuntu 預覽版

配方 v10 分開記錄顯影流程、描述檔、總量與亮部重建。感光增益透過相機矩陣與逆矩陣轉到工作空間，略過已套用白平衡的輸入。以鄰域可靠通道比例估算接近飽和的色彩，全通道飽和只做平順過渡。描述檔為本程式自有外觀。無已校正的機型溫度曲線，保留相對值。

舊照片在明確升級前沿用原演算法。新照片可依機型載入描述檔和總量，檔案放在資料目錄 cameras。切換流程、重建或復原前釋放預覽快取。v0.9.0 的 Ubuntu 24.04 CI 定位到顏色分級四個等寬按鈕使側欄多 4 像素，已改動態分配並縮短橫向間距。

## 0.9.0 · 2026-12-31 · Ubuntu 預覽版

單一背景消費者只保留最後一個待處理請求，切換原圖或重建預覽前先取消並等待讀取結束。前段快取限制為 180 萬像素，約 20.6 MiB。原圖、座標區域、局部、效果、細節、白平衡或顯影流程變動會失效。螢幕轉換僅在接收有效結果後套用。測試對照未快取逐像素和色階分佈圖、快速連續改值、取消、切換 ROI、旋轉與遮色片失效。

v0.8.0 的 Ubuntu 24.04 CI 曾回報側欄裁切。驗證時發現強制所有頁籤等寬會讓預設集改變畫布 64 像素，已撤回這個嘗試，改為控制文字換行、長名稱上限以及禁止水平捲出。Ubuntu 22.04 本機 13/13 測試通過。

## 0.8.0 · 2026-12-31 · Ubuntu 預覽版

v0.7.0 → v0.8.0。保留成像與配方格式，編輯器的暫時預覽、手勢與格點集中於 desktop/workspace.inc，格點與底片共用縮圖並限制每頁 48 張。功能對照見 [核准基線](lightroom-matrix.csv)。編譯使用 GCC、GTK 4.6、Ubuntu 22.04，13/13 CTest 和 DEB 通過。修正頁面切換改變相片寬度與最小視窗超寬。

鍵鼠對應依 Adobe 繁中 iOS 文件。觸控裝置、精確 iPad 排序與手勢門檻尚未實機核定。左手偏好與舊鍵位切換限目前視窗。未導入 iPad 專案。

## 0.7.0 開發紀錄

接續 `45f07b9`。透視與伸縮走同一個正反向投影，依畸變及裁切計算可見範圍。浮點 TIFF 直接接線性掃描列，參考白 1.0，最高值為 2 的亮部餘量次方。顯示工具用可逆亮部壓縮，SDR 預覽及輸出再量化。Little CMS 處理輸出色域與選用的顯示器轉換，兩者分離。降尺寸採線性光面積平均，保留一列跨界樣本。HDR 不需要 GPU。版本 6 未分配相片檔案格式，讀到未知版本拒絕覆寫。

Ubuntu 22.04.5 Release 十三套測試及 DEB 通過。Linux Clang 14 搭配 libstdc++ 11 另建共用核心，八套測試通過。透視極值、旋轉與裁切組合 864 組，零透視與舊版輸出逐位元相同。三代舊 SDR 流程抽測 524,288 像素逐值相同。顯影與 HDR 路徑分別做過 ASan、UBSan。測試涵蓋 RGB 顯示器 ICC 拒絕錯誤輸入、還原、輸出 ICC、P3 浮點批次縮放與避免覆寫。

實拍的 Sony 6024×4024 在無 GTK 行程讀入、加 1 EV、開 HDR 與透視後，逐列匯出全尺寸線性 P3 TIFF 的峰值約 100 MiB。另開九張混合膠卷測試 Xvfb 1360×860，經 850×520、切頁、調色與 Sony 換 Canon，GTK 峰值約 366 MiB。重新執行 quality_probe，Sony 開片／換片 100／166 MiB，三張飽和度新增觸底率與 v0.3.0 紀錄一致。

## 0.6.0 開發紀錄

接續 `6f3a074`。相簿與旗標使用本機標準化路徑，寫入鎖後重讀再原子替換。原始檔搬家後需重新加入。自訂預設使用既有配方校驗且不含取景、局部與鏡頭校正，拒絕同名覆蓋。批次執行時固定篩選清單與目前相片，一次僅額外開一張，失敗逐張略過，停止要求在下一張之前生效，設定套用僅影響輸出。相簿和預設資料另存，相片配方仍是 v5。

Ubuntu 22.04.5 Release 十套測試及 DEB 通過。新增跨程序競爭、舊確認防護、無效相簿拒寫、篩選導覽、同名預設衝突、批次取消、壞檔與拒絕覆蓋測試。分頁改用各頁的最小寬度，側欄至少 340 像素，八頁測試檢查畫布寬度相同及無水平截斷。v0.4.0、v0.5.0 的 GitHub Actions Ubuntu 雙版本和 macOS 核心均已通過。

## 0.5.0 開發紀錄

接續 `73a11db`。紋理與清晰度分別從小、大鄰域估算局部對比，去朦朧採有下限的透射率。邊緣補光依原圖半徑，暗角和可重現的顆粒依成品座標。畸變使用徑向模型，內裁避開空白，不匹配鏡頭資料庫。非 RAW 來源以每個掃描區段的固定大小快取避免重算鄰域細節。

Ubuntu 22.04.5 Release 九套測試及 DEB 通過。畸變 ±100、旋轉及拉直反查測試誤差 <1e−8 像素。三份 RAW 同時開啟五種局部、效果、拉直及畸變，抽查六列，整列與每 129 像素分段完全一致。全效果與降噪銳化的單執行緒 640×428 壓力測試從 1.50 秒降到約 0.22 秒，Sony 24MP 核心約 9.36 秒，不含成品編碼，效果全開時仍可能感到延遲。

## 0.4.0 開發紀錄

接續 `aef84fd`。局部處理位於場景線性階段。仿製從未疊加局部圖層的源影像取樣，修復另以圓環上 12 對樣本估計顏色偏移，無有效樣本時退回仿製，來源越界處不變。每張 32 層，每筆最多 512 點，超過時壓縮路徑，分段索引略過無關區域。當前照片復原資料預算約 8 MiB，最近 15 張合計約 16 MiB。將顯示遮罩與輸出分離。

Ubuntu 22.04.5 Release 八套測試及 DEB 通過。局部核心另跑 ASan、UBSan。三張 RAW 疊五層、旋轉 90°、拉直 −5°、裁切及銳化，整列與 129 像素分段最大差 1/65535。前版 GitHub Actions 兩套 Ubuntu 已通過。

## 0.3.0 開發紀錄

接續 `1c45caf`。新 RAW 保留 CFA，按需建立帶重疊區的區塊。每渲染執行緒的 RGB 快取限 24 MiB，LibRaw 仍會解壓完整影像。符合視窗固定使用同一張 1600 長邊預覽或小裁切原圖。每次僅有一項背景調色和一項待處理更新，先前的渲染工作結束後才釋放相片。v1、v2 和 v3 的檔案版本與顯影模式分開讀取。灰點校正採相對增益，未實作雙光源相機校準。

Ubuntu 22.04.5 Release 七套測試及 DEB 通過。四種 Bayer 排列的合成斜紋偽色殘值約為舊版 12.4%。三份舊模式 RAW 原始浮點與 1600 預覽串接的雜湊與 0.2.0 一致。用 `cmake --build build --target quality_probe` 建置離線工具，再執行 `build/quality_probe --memory A.ARW A.ARW` 量測開片／換片峰值，省略 `--memory` 則統計全尺寸 16-bit 輸出碰界率。Sony 6024×4024 的 Session 峰值約 100／166 MiB，舊版約 331／653 MiB。九張混合膠卷從 Sony 換 Canon 的完整 GTK 行程峰值約 336 MiB，舊版約 758 MiB。數值限本機樣本。

## 0.2.0 開發紀錄

接續 `5121f97`。CPU 顯影優先，未啟動 Apple 應用開發。UI 依 [SwiftUI Liquid Glass 技能](https://github.com/openai/plugins/tree/main/plugins/build-ios-apps/skills/swiftui-liquid-glass) 將相關控制集中於單一工具列，Ubuntu 使用 GTK 和 Cairo。只對工具列下方做小範圍取樣、柔化、折射偏移與高亮壓低。玻璃不進相片資料及直方圖。原生 SwiftUI 材質待 iPad 階段再評估。

- 新 RAW 以長邊 1600 的線性縮圖估算亮度中位數及高光分位，限制在 −1 至 +2 EV，搭配 −15 的高光設定。既有配方沿用儲存參數。亮部利用現存超白資料，無法找回感光元件已完全飽和的資訊。
- 拖曳時使用 640 像素代理圖，停止約 145 ms 後刷新正常預覽。整數旋轉精確取樣，拉直在線性 RGB 雙線性取樣後顯影。取景操作先暫存，完成時新增一筆歷史。分隔比較沿用相同幾何，以本版初始顯影為基準。
- 多選、拖放與命令列進入同一膠卷，縮圖在一條背景佇列中解碼。未選照片暫用相機預覽，開啟後改用本機顯影。歷史快取只存配方，不保留其他照片像素或檔案鎖。換片期間先保留目前工作階段，成功再交換，失敗仍能繼續編輯。
- 相片清單及過往操作歷史只存在該視窗。每次切換與關閉前保存目前配方。若另一視窗在換片期間改過磁碟設定，切回來時會捨棄與現況不符的歷史。

### 本機實測

Ubuntu 22.04.5 x86_64，GCC 11.4 Release，GTK 4.6.9。使用 Xvfb 停用 GLX 啟動實際程式，含曲線、玻璃層及多張 RAW 膠卷。GSK 預設 Cairo。[GTK 執行環境](https://docs.gtk.org/gtk4/running.html) 支援的版本也停用 GL 和 Vulkan。未要求顯示卡或 GPU 運算套件。

| 驗收 | 結果與限制 |
|---|---|
| CTest | geometry、render、raw、codec、session、view、editor 通過。editor 使用獨立 XDG 目錄及無 GLX 虛擬螢幕，測壞檔、切換、複製、復原、取消、關窗與匯出 |
| 顯影 | 與 0.1.0 比較 24 萬隨機像素及 30 套舊參數，結果一致。合成測試保留 v1 固定輸出。顯影、幾何及膠卷另做 ASan 和 UBSan 抽測 |
| 實拍 | 下面三份 RAW 的曝光建議分別為 Nikon +1.69、Canon +0.29、Sony +1.44 EV。Sony 調曲線與 HSL，裁切、拉直 −4.3° 加順時針 90°，16 位元 TIFF 為 2547 × 4152。將中央 240 × 160 區域轉成同位深，和 100% 畫布取樣逐像素吻合 |
| CPU | i5-14600K，單執行緒，三張長邊 1600 的預覽，逐列呼叫 develop_span 各五次取中位數。新 RAW 預設 18–24 ms，加主曲線和兩個 HSL 色區 60–77 ms。未含解碼、直方圖、繪製與視窗操作 |
| 記憶體 | 只測 Session 的 VmHWM，單張 Sony 約 331 MiB，切到 Canon 約 592 MiB，連切兩張同尺寸 Sony 約 653 MiB。GTK、字型及顯示驅動另計。120 MP 是尺寸保護上限，無法保證裝置一定能載入 |
| 操作 | 850 × 520、1360 × 860、2 倍縮放抽測。測試代理重現並複驗的問題見 [Lightroom 測試紀錄](LIGHTROOM-QA.md)。尚未實測實體 iPad、macOS 視窗、Wayland 與專業色彩校準 |

## 編輯配方 v2 與 v1 相容

目前讀取 v1、v2，修改後原子寫入 v2。v1 讀入時使用舊版亮暗部演算法，直到重設全部參數或貼入現代顯影配方。新版本轉存後，舊程式遇到 v2 會拒絕載入。若需回退，請先獨立備份配方。

| v2 新欄位 | 規則 |
|---|---|
| modern | 0 保留舊版色調，1 套用新版演算法 |
| turns、angle | 順時針 0 至 3 個直角，再拉直 −45 至 +45 度 |
| left、top、right、bottom | 拉直內接畫框的 0 至 1 比例，左上須小於右下 |
| curveI_J | I 依序為主、紅、綠、藍，J 為輸入 0、25、50、75、100% 的節點，均從零編號。值為 0 至 1 的輸出，以保形三次插值連接 |
| colorI_hue、colorI_saturation、colorI_luminance | I 由 0 至 7，依序紅、橙、黃、綠、青、藍、紫、洋紅。各項 −100 至 100 |

### 歷史 v1 定義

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

先收集 Ubuntu 版實拍檔案的觀感及效能回饋。優先評估分塊顯影與低記憶體換片、色彩校正、燈光下膚色、亮暗剪裁警示和分項批次套用。等 Ubuntu 可用性獲確認，再實作 iPad 的安全檔案存取、原生操作介面和離線原尺寸交件。維持免登入、無遙測、無雲端服務的原則。

發布前逐項審查相依庫、專案授權、素材、模型與 App Store 條款。此版本未指定對外的專案授權，沒有代替所有人選定開源條款。LibRaw 提供 LGPL 2.1 或 CDDL 1.0 選項，選擇與履行方式需在散布時依目標平台核實。請參考 [LibRaw](https://www.libraw.org/about)、[Little CMS](https://github.com/mm2/Little-CMS)、[libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo)、[LibTIFF](https://libtiff.gitlab.io/libtiff/) 及 [GTK](https://www.gtk.org/)。
