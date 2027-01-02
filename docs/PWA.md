# Digital Darkroom 0.23.7 · 離線網頁版

[在 Safari 開啟 Digital Darkroom](https://laiting20021202.github.io/Digital-Darkroom/)

## 更新舊版

若底欄顯示 800% 卻沒有「1:1」，請先保留原檔、匯出未儲存的作品，在原本使用的 Safari 連網開啟[更新入口](https://laiting20021202.github.io/Digital-Darkroom/update.html)。更新頁會安裝新版並開啟暗房，舊分頁不會自行重載。點「⋯」核對版本。無須清除網站資料，清除可能刪掉圖庫。

主畫面版可能使用獨立的儲存空間。請在該版本內開啟「⋯ → 安裝與離線使用 → 重新檢查」，有提示時點「更新並重新開啟」。更早的版本請在下載更新後關閉所有暗房視窗再開啟。舊配方不會自動重新測光，需要再次點「自動」。

## 第一次在 iPad 使用

1. 使用一般 Safari 分頁開啟上方網址。先前已經開啟的舊版本可先關閉所有暗房分頁與主畫面視窗，再連網開啟一次。
2. 點 Safari 的「分享」→「檢視更多內容」→「加入主畫面」。如有「打開為網頁 App」，請開啟後點「加入」。不同 iPadOS 版本的選單會有差異，詳見 [Apple 操作說明](https://support.apple.com/zh-tw/guide/ipad/ipad8f1f7a29/ipados)。
3. **從主畫面開啟並保持連網**。點右上「⋯」→「安裝與離線使用」，確認顯示「離線就緒」。示範照片可直接調色、匯出。首次快取約 2.2 MB，無需 Apple 開發者會員或註冊帳號。
4. 點一下「匯入」，直接用系統選擇器從照片圖庫或「檔案」挑選。可一次選多張，無需指定格式。不同系統的選項名稱可能不同。
5. 可先用一張不重要的相片試用，開飛航模式再重開，確認能調色並匯出後再開始正式工作。

**Safari 網頁和加入主畫面後的 App 可能有各自的圖庫。** [WebKit 的說明](https://webkit.org/blog/14787/webkit-features-in-safari-17-2/)指出建立主畫面 App 時，不會複製完整的網站儲存內容。原圖複本與版本在本機 IndexedDB，與 Ubuntu、原生 iPad、其他瀏覽器或裝置不互通。保留獨立的原始檔和成品。清除網站資料、移除 App 或裝置空間不足可能造成資料遺失。App 會嘗試申請[持久儲存](https://webkit.org/blog/14403/updates-to-storage-policy/)，是否核准由瀏覽器決定。若系統無法儲存，請在關閉前先匯出。

## 確認匯入的是 RAW

- 想試用 Sony RAW，可以先將 [α7 III 測試原檔](https://github.com/tellodaniel/revelraw-sample-raw-files/releases/download/v1/Sony-a7III.ARW)下載至「檔案」，點「匯入」後選取該檔。相片左下角應顯示 **RAW**，點檔名可查看相機資訊與尺寸。這份範例顯影後為 6024 × 4024。
- 左下角若顯示 **JPEG** 或 **HEIF**，表示系統送到網頁的是一般影像。若要使用感光資料，請從「檔案」或記憶卡選 .ARW、.DNG 等原檔。若原檔只在「照片」，請參照 [Apple 說明](https://support.apple.com/zh-tw/108306)，點「分享」→「輸出未修改的原始檔」並存到「檔案」。更改副檔名無法還原 RAW。
- 僅存在 iCloud 的檔案需先下載。若完全無法讀取，畫面會保留目前相片並顯示原因，點「重新選取」可直接再試。更新時先連網，在「⋯ → 安裝與離線使用」點「重新檢查」，下載完關閉所有暗房分頁與視窗再開啟。請保留網站資料。

## 操作

- 點「光線」旁的箭頭切換 11 組工具。橫向使用側欄，直向在下方面板操作。面板可捲動，滑桿旁有加減按鈕，點數值還原預設。雙點相片可在手指位置切換 100% 原圖和符合畫面。點「1:1」會讓每個原圖像素對應一個螢幕實體像素。雙指可一起縮放與平移，開啟筆刷後也可使用。
- 新匯入的 RAW 在「描述檔 → RAW 自然顯色」預設採「中性校正」。面板標示相機矩陣或 DNG 單／雙光源矩陣，以及白平衡的來源。需要手動校正時，在「顏色 → 顏色 → 白平衡選擇器」點選與主體同一光源下的灰卡。選擇器按原圖取樣，請避開暗部、強光和物體邊緣。
- 按「自動」調整取景範圍內的明暗。中性模式保留目前白平衡，將自然飽和度、飽和度兩個滑桿歸零。再選 400H 等底片，切換底片不會改寫曝光。選底片列表的「中性」可移除底片，Film Print 有自己的開關。
- 想要機內 JPEG 的外觀時，切至「機內顯色」。切換底色保留滑桿，按「自動」可重新測光和調整色彩。在「⋯」可將顯色、描述檔與沖印存為該機型的預設。只有合格的內嵌預覽且未開 HDR 時才會出現機內顯色。32 位元浮點輸出不套 SDR 參考曲線。
- 更新會保留既有配方。舊照片可先儲存版本，在「描述檔」開啟自然顯色、選中性校正，再按「自動」。校正 DNG 感光電平和矩陣後，原本相同的滑桿數值也可能產生不同結果。
- 放大檢查細字時先雙點該處，或按「1:1」。RAW 先顯影視野中央，再補齊邊緣。平移時會保留仍在畫面內的細節。100% 以上放大用於檢視原始像素，不能恢復原圖沒有記錄的細節。
- 「光線 → 描述檔」可收藏或分類 20 款膠卷，搭配 Film Print 的負片、相紙、兩段曝光、顆粒與光暈。按住照片或點比較圖示可暫時關閉描述檔與沖印，其他工具中則比較整體調整前後，保留構圖。
- 「顏色 → 混合」選下方的目標調整，再在相片上向右或向上拖曳增加，反向減少。青藍等過渡色可同時調整相鄰兩帶，點一下復原即可一起撤銷。「曲線」可直接拖動控制點。效果、細節、光學、裁切幾何與精選風格透過同一選單開啟。
- 「遮色片」可畫筆刷、漸層、選色或選明度，往下捲動調整選區的光色或細節。每張最多 32 個圖層，每層可追加或減去 128 個元件。「移除」可用仿製或修復，點「指定來源」後再點相片取樣。
- 點左下相片名稱可填標題、相簿、關鍵字、評等及旗標。「⋯」可切換深淺外觀、儲存版本、建立預設集、複製或貼上設定。多選時在圖庫勾選縮圖左上方，批次貼上調色會保留目標構圖與局部修圖並建立「貼上前」版本。圖庫縮圖顯示匯入時的照片。
- 「匯出」可選 JPEG、16 位元 TIFF、32 位元浮點 HDR TIFF 與原始檔複本，成品支援 sRGB、Adobe RGB (1998) 和 Display P3。點「產生全尺寸相片」後逐一下載，系統允許時也能「分享或儲存」。JPEG 每批最多四張，TIFF 每批一張，請存好再產生下一批。成品不含原始 EXIF 或 GPS，原始檔複本保有原本中繼資料。

## 支援範圍

- 符合畫面時預覽長邊上限為 1440 像素。放大或平移後稍停，等「載入細節」消失，會顯示目前視野的高解析影像。較寬的視野使用長邊最多 3072 像素的中間預覽，範圍縮小後會讀取原圖像素。匯出會重新讀取原始檔，以原始尺寸和當前裁切範圍逐帶顯影。畫面預覽為 SDR sRGB，32 位元輸出保留線性資料。
- 內嵌可辨識的 Display P3 或 Adobe RGB (1998) 矩陣 ICC 的 8 位元 RGB／YCbCr JPEG，會直接從原圖解碼。點左下檔名，在相片資訊確認輸入色域。匯出選同色域可保留更多高飽和色。先前匯入的影像保有原檔時，重開即可採用新版。若系統已將檔案轉為 sRGB 則無法恢復超出的顏色。
- 廣色域 JPEG 以 256 MiB 壓縮檔、120 MP 與 1 MiB 內嵌 ICC 為處理範圍。大型漸進式 JPEG 另需容納掃描係數，可能先達到記憶體限制。其他描述檔、未標記影像與其他一般格式使用瀏覽器的 8 位元 sRGB 路徑，透明區以白色合成。TIFF 與 HEIC 匯入依系統而異。
- RAW 使用 LibRaw 解包並沿用桌面版顯影，支援核心能辨識的 Bayer RAW 與三色整數 Linear DNG。沒有 X-Trans 或所有壓縮變體的支援保證。單一 RAW 檔案上限 256 MiB，解碼器另有 384 MiB 限制。普通影像的程式上限為 120 MP、寬 16384，仍受瀏覽器解碼能力和可用記憶體限制。已用 9504 × 6336 JPEG 驗證全尺寸 Display P3、品質 100。記憶體不足仍可能造成分頁重載，尤其是高像素 Linear DNG 和浮點 TIFF。
- 沒有登入、分析追蹤或上傳相片的請求。網站由 GitHub Pages 提供程式及示範圖，安裝及檢查更新需連線。瀏覽器和系統仍負責色彩管理、儲存及分享。尚未驗證 iPad 實機記憶體、Apple Pencil 或系統分享。原生版的浮水印、輸出縮放和中繼資料選擇目前未移植。

## 從 GitHub 重建

以下以 Ubuntu 24.04 為例。首次建置要下載 Emscripten、LibRaw 及 libjpeg-turbo。後兩者的來源與雜湊在 [建置腳本](../web/build-codec.sh)，授權見 [第三方聲明](../web/licenses.txt) 和 [Allura](../web/assets/Allura-OFL.txt)。示範圖為本專案生成的地中海海岸場景。

```bash
sudo apt-get install -y git curl cmake build-essential python3-venv liblcms2-dev libjpeg-dev libtiff-dev libpng-dev
git clone --depth 1 --branch 4.0.15 https://github.com/emscripten-core/emsdk.git build/emsdk
build/emsdk/emsdk install 4.0.15
build/emsdk/emsdk activate 4.0.15
source build/emsdk/emsdk_env.sh
bash web/build.sh
python3 -m http.server 8765 --bind 127.0.0.1 --directory build
```

在同一台電腦開啟 [本機測試頁](http://127.0.0.1:8765/web/)。其他裝置需 HTTPS。直接雙擊 HTML 無法安裝。若只改了靜態檔，執行 `python3 web/pack.py`，關閉同一來源下的舊分頁再測。第二個終端機執行以下指令。

```bash
python3 -m venv build/qa
source build/qa/bin/activate
python -m pip install playwright numpy Pillow tifffile
python -m playwright install --with-deps chromium webkit
python web/tests/pwa.py
```

[GitHub Actions](../.github/workflows/pwa.yml) 負責乾淨編譯、執行瀏覽器驗收並保留靜態 ZIP。正式網址從 gh-pages 分支根目錄發布。驗收後只同步完整的 build/web 目錄到獨立發行分支，保留 .nojekyll，勿將整個 build、原始照片、編輯記錄或測試檔發布。每次更新要同時發布 sw.js 和其引用的檔案。發行後從正式網址重跑驗收。

```bash
python web/tests/pwa.py https://laiting20021202.github.io/Digital-Darkroom/
```
