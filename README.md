# Digital-Darkroom · 數位暗房

[![Build and test](https://github.com/Laiting20021202/Digital-Darkroom/actions/workflows/build.yml/badge.svg)](https://github.com/Laiting20021202/Digital-Darkroom/actions/workflows/build.yml)

**0.10.0 · Ubuntu 預覽版**。本機多張 RAW / JPEG 匯入、無損編輯與全尺寸輸出。顯影、裁切、調色與匯出全程可用 CPU，桌面預設使用 Cairo。執行時不需要登入、網路或遠端運算。介面使用繁體中文，沒有上傳照片的功能。

### 0.8.0 使用方式

G 開格點，E 編輯，R 進入資訊與評等。0–5 設星等、P/U/X 換旗標。左半上下拖曳改星等，右半改旗標。長按照片查看調整前，放開還原。I 循環資訊。Ctrl+0 顯示色階分佈圖，Ctrl+1–5 切換光線、顏色、效果、細節、光學。M 遮色片、H 移除、Shift+P 預設集、Shift+E 匯出為。顏色 → 混合 → 目標調整支援垂直和水平拖曳，白平衡選擇器取樣後按完成或 Enter。右上選單可切換左手編輯及舊鍵位。

### 0.10.0 使用方式

光線 → 描述檔（Shift+B）選擇中性、彩色、單色。彩色可調總量，RAW 可切換亮部重建並儲存此機型的描述檔預設。舊配方須明確點「升級顯影」，可復原。顯影流程與編輯檔案版本分開記錄。請先備份整個資料目錄。

## 在 Ubuntu 開始使用

支援從原始碼建置。先安裝開發套件，再從 GitHub 取得專案。

```bash
sudo apt-get update
sudo apt-get install -y git build-essential cmake ninja-build pkg-config libgtk-4-dev libraw-dev libjpeg-dev libtiff-dev liblcms2-dev xvfb xauth
git clone https://github.com/Laiting20021202/Digital-Darkroom.git
cd Digital-Darkroom
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/digital-darkroom
```

可一次拖入多張相片，或用 `./build/digital-darkroom "/path/to/a.ARW" "/path/to/b.jpg"` 開啟膠卷。若要安裝至目前使用者的應用程式選單，執行 `cmake --install build --prefix "$HOME/.local"`，並確認登入環境的 PATH 包含 `$HOME/.local/bin`。也可用 `(cd build && cpack -G DEB)` 產生目前 Ubuntu 版本的安裝包。兩種安裝方式擇一。

| 操作 | 方法 |
|---|---|
| 開啟 RAW 或 JPEG | Ctrl+O 多選、拖放或命令列。點縮圖或按 ← → 換片，按 / 收合膠卷。焦點在滑桿時方向鍵微調 |
| 裁切與水平校正 | 按 C。拖出範圍、移動框內或拉動邊角，選比例與 ±45° 角度。按完成或在畫布按 Enter 套用，Esc 取消 |
| 旋轉 | Ctrl+[ 逆時針，Ctrl+] 順時針，每次 90° |
| 編修 | 曝光度、對比、亮部、陰影、白色、黑色、白平衡選擇器、色溫、色調、自然飽和度、飽和度。J 顯示輸出剪裁 |
| 分級與細節 | 四輪分級、混合、平衡、明度與色彩降噪、銳化量、半徑與遮蔽。數值可直接輸入，Shift 拖曳精調，雙擊滑塊重設 |
| 曲線 | 選 RGB 主曲線或單一色版，亦可切至明度。按曲線新增點、拖曳改位置，右鍵或 Delete 刪除內點 |
| HSL | 選八個色系之一，調整色相、飽和度、明亮度，可用目標調整朝任意方向拖曳與單獨重設，黑白模式依來源色系調明度 |
| 複製調色 | 先選欲複製的設定，Ctrl+C 鎖定選取範圍，切換照片後 Ctrl+V 貼上，保留目標取景。只在同一視窗內有效 |
| 重設 | 點單項數值歸零，曲線節點回到對角線。「重設所有調整」回到本版初始顯影 |
| 復原和重做 | Ctrl+Z、Ctrl+Shift+Z 或 Ctrl+Y |
| 分隔比較 | 按「比較」或反斜線鍵，左側為初始顯影，右側為調整結果。拖曳分隔線，Esc 返回 |
| 檢查細節 | Ctrl++ 切換到 100%，拖曳平移。Ctrl+- 顯示完整相片 |
| 匯出 | 右上方選 JPEG、16 位元 TIFF 或 32 位元 HDR TIFF。Ctrl+E 直接開啟 JPEG 儲存視窗 |

### 局部調整

選「遮色片」或「移除」後，在相片上拖曳。線性從最強拖到最弱，放射從中心拖到橢圓外框角。筆刷沿路徑上色，仿製與修復從來源拖到目的地。每次放開新增一層，Esc 取消這次操作。選擇圖層後可設定局部光色、羽化及不透明度，前三種可反相。紅色遮罩不會匯出。每張最多 32 層，長筆畫會簡化。複製調色保留目的照片原有的局部修圖。

### 效果與鏡頭

「效果」提供紋理、清晰度、去朦朧、暈映與顆粒。「光學」中的手動鏡頭校正可抑制高反差邊緣的紫綠色、調整邊角亮度及畸變。正值修正桶狀，負值修正枕狀。鏡頭校正會改變可見範圍，請先調整再精修構圖。使用 100% 檢視檢查顆粒及細節。

### 相簿、預設和批次

「相簿」可建立與重開多個相簿，將目前相片或膠卷加入。0–5 設星等，P 挑選、X 拒絕、U 清除旗標。用最低星等、旗標和相簿篩選膠卷。清除條件即可看全部相片。

「預設集」可將目前全域調色存成具名預設，套用後可復原。下方可對篩選後的整個膠卷批次匯出，選擇保留各張原設定或統一套用目前調色。逐張建立帶序號的新檔，重名會略過，停止時會完成手上的一張。個別照片的調整和原始檔均保留。

### 透視、HDR 與色彩管理

- 按 C 在裁切頁調整垂直、水平與長寬伸縮，自動內裁。按完成才寫入，Esc 放棄。
- 在「光線」開啟 HDR，亮部餘量 1–4 EV 對應參考白的 2–16 倍。Ubuntu 以 SDR 色調映射顯示。線性 32 位元浮點 TIFF 自動使用 HDR 顯影，建議先開啟 HDR 看映射效果。JPEG、16 位元 TIFF 使用 SDR 成品。
- 右上「匯出」可選 sRGB、Display P3 或 Adobe RGB 相容色域。長邊 0 保留裁切後原尺寸，指定長邊只縮小。單張及批次共用色域、尺寸、壓縮與品質。JPEG 品質預設 95，可調 1–100。
- 有顯示器校色資料時，可在匯出面板選擇 RGB 顯示器 ICC。只對目前視窗的相片預覽轉色，直方圖、取樣、縮圖和匯出不套用。若系統已轉色，使用預設模式可避免重複轉換。

## 支援範圍與資料安全

- 讀取一般 RGB / 灰階 JPEG、LibRaw 可解包且有相機校色資料的標準 Bayer RAW，以及部分三色整數 Linear DNG。檔案副檔名不能保證相容。X-Trans、浮點 DNG、特殊壓縮及部分相機模式尚未支援。解碼失敗不以內嵌 JPEG 代替。
- CPU 顯影，採方向感知去馬賽克、相機白平衡與線性 sRGB 工作空間。色溫是相對調整值。首次開啟 RAW 自動估算曝光，預設高光 −15。調整全程固定取景，預覽最長邊 1600 像素。100% 檢視和匯出使用原始有效像素。拉直會自動內裁以免黑角，狀態列顯示裁切後的全尺寸。輸入上限 120 MP，需有足夠記憶體，尚無跨裝置效能保證。
- JPEG 或 TIFF 均嵌入所選色域的 ICC，不複製來源 EXIF、GPS 或拍攝時間。請用新檔名，既有檔案一律不覆蓋。原始相片不改寫。
- 最後的調整自動存入 `$XDG_DATA_HOME/digital-darkroom/edits/`，一般為 `~/.local/share/digital-darkroom/edits/`。以檔案內容識別相片，因此內容完全相同的複本共用設定。編輯期間會鎖定，結束後留下的空白鎖檔不含相片。每張最多 200 個操作狀態，在復原記憶體預算內保留目前和最近 15 張已編輯照片的歷史。重新啟動只恢復最後儲存的設定。v1、v2 保留舊顯影，可選「升級顯影」後使用新工具，第一次寫回時保留 .legacy。修改後轉為 v7，先前的程式無法讀取 v7。若需要退版，請在修改前備份使用者資料。
- 膠卷是這次開啟的清單。初次選取前，縮圖取自 JPEG 或相機內嵌預覽，缺圖顯示編號。選取後才顯示本機顯影結果及已編輯標記。遇到無效檔案可按方向鍵跳過。
- 搬移工作時分別備份原始檔及整個 `digital-darkroom` 使用者資料夾，包含 edits、presets 與 library.ini。相簿依本機路徑索引，換機需保留原始路徑或重新加入相簿。先關閉應用程式再還原。GitHub 只承載程式和測試，不會同步相片或個人設定。

[版本紀錄](CHANGELOG.md) · [開發與跨機交接](docs/DEVELOPMENT.md) · [Lightroom 測試紀錄](docs/LIGHTROOM-QA.md) · [編譯與測試狀態](https://github.com/Laiting20021202/Digital-Darkroom/actions)
