# Digital-Darkroom · 數位暗房

[![Build and test](https://github.com/Laiting20021202/Digital-Darkroom/actions/workflows/build.yml/badge.svg)](https://github.com/Laiting20021202/Digital-Darkroom/actions/workflows/build.yml)

**0.1.0 · Ubuntu 技術預覽版**。本機單張 RAW / JPEG 顯影與全尺寸輸出。執行時不需要登入、網路或遠端運算。介面使用繁體中文，沒有上傳照片的功能。

## 在 Ubuntu 開始使用

支援從原始碼建置。先安裝開發套件，再從 GitHub 取得專案。

```bash
sudo apt-get update
sudo apt-get install -y git build-essential cmake ninja-build pkg-config libgtk-4-dev libraw-dev libjpeg-dev libtiff-dev liblcms2-dev
git clone https://github.com/Laiting20021202/Digital-Darkroom.git
cd Digital-Darkroom
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/digital-darkroom
```

可將相片拖進視窗，或用 `./build/digital-darkroom "/path/to/photo.ARW"` 開啟單檔。若要安裝至目前使用者的應用程式選單，執行 `cmake --install build --prefix "$HOME/.local"`，並確認登入環境的 PATH 包含 `$HOME/.local/bin`。也可用 `(cd build && cpack -G DEB)` 產生目前 Ubuntu 版本的安裝包。兩種安裝方式擇一。

| 操作 | 方法 |
|---|---|
| 開啟 RAW 或 JPEG | Ctrl+O、拖放或命令列 |
| 編修 | 曝光、對比、高光、陰影、色溫、色調、自然飽和度、飽和度 |
| 重設 | 點該列數值，或按「重設所有調整」 |
| 復原和重做 | Ctrl+Z、Ctrl+Shift+Z 或 Ctrl+Y |
| 分隔比較 | 按「比較」或反斜線鍵，左側為初始顯影，右側為調整結果。拖曳分隔線，Esc 返回 |
| 檢查細節 | 1 切換到 100%，拖曳平移。0 顯示完整相片 |
| 匯出 | 右上方選 JPEG 或 16 位元 TIFF。Ctrl+E 直接開啟 JPEG 儲存視窗 |

## 支援範圍與資料安全

- 讀取一般 RGB / 灰階 JPEG、LibRaw 可解包且有相機校色資料的標準 Bayer RAW，以及部分三色整數 Linear DNG。檔案副檔名不能保證相容。X-Trans、浮點 DNG、特殊壓縮及部分相機模式尚未支援。解碼失敗不以內嵌 JPEG 代替。
- CPU 顯影，初版採雙線性去馬賽克、相機白平衡與線性 sRGB 工作空間。色溫是相對調整值。預覽長邊最多 1600 像素，100% 檢視和匯出使用原始有效像素。輸入上限 120 MP，需有足夠記憶體，尚無跨裝置效能保證。
- JPEG 品質 95 或 RGB 16-bit TIFF，嵌入 sRGB ICC，不複製來源 EXIF、GPS 或拍攝時間。請用新檔名，既有檔案一律不覆蓋。原始相片不改寫。
- 最後的調整自動存入 `$XDG_DATA_HOME/digital-darkroom/edits/`，一般為 `~/.local/share/digital-darkroom/edits/`。以檔案內容識別相片，因此內容完全相同的複本共用設定。編輯期間會鎖定，結束後留下的空白鎖檔不含相片。每次開圖最多保留 200 個操作狀態，重開僅恢復最後儲存的設定。
- 搬移工作時分別備份原始檔與 `*.ddedit`，先關閉應用程式再還原。GitHub 只承載程式和測試，不會同步相片或個人設定。

[版本紀錄](CHANGELOG.md) · [開發與跨機交接](docs/DEVELOPMENT.md) · [編譯與測試狀態](https://github.com/Laiting20021202/Digital-Darkroom/actions)
