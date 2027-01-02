# 色彩科學與實拍驗收

## 這套暗房的取捨

希望讓攝影師可以預測一個動作會改變什麼，並能在離線狀態用原檔重做同一張成品。以下是目前能從程式和測試驗證的行為。不同相機的顏色準確度、膚色喜好以及和 Lightroom 的相似度，需要各自的驗證。

| 攝影師的動作 | 處理方式 | 實際影響與限制 |
| --- | --- | --- |
| 增加一級曝光 | [基礎光色](../core/tone.hpp)以線性光乘上 2 的 EV 次方。一般影像的色溫增益會按亮度正規化，有相機資訊的 RAW 另做相機白平衡。 | 在色調映射前，+1 EV 對應兩倍訊號。螢幕數字和亮部不會一律翻倍。JPEG 已裁掉的亮部無法還原。 |
| 在青藍交界調海水 | [目標取色](../core/render.cpp)依相機、白平衡和基礎顯影後的取樣結果計算相鄰色帶權重，主色帶接受完整位移，鄰帶依比例連動。 | 不必猜選青或藍。近灰處不修改。作用於全圖相近色相，若要只改海水請先用遮色片。取樣不包含所有後續局部效果。 |
| 選底片描述檔再沖印 | [顯影核心](../core/tone.hpp)和「Film Print」分開處理描述檔與沖印。底片及相紙曝光可獨立調整，保留其他手動設定。 | 可在同一曝光下換紙、比較、撤銷。這些是設計的色調模型，未用實物底片光譜校正。 |
| 匯出至不同色域 | 線性運算可保留負值與高於白點的分量。新版部分光色調整使用 BT.2020 原色，輸出時依目的色域的亮度權重向中性軸收斂，並嵌入 ICC。 | 對超出 SDR 色域的顏色，避免逐通道硬切造成色偏。這條 RGB 路徑未保證感知色相絕對不變。預覽為 SDR sRGB。 |

## RAW 初始顯色與機內參考

[Adobe 的 RAW 預設](https://blog.adobe.com/en/publish/2020/06/16/streamline-edits-with-the-improved-raw-defaults)在匯入時已有 Adobe Color、銳化和降噪。[Adobe Adaptive 的技術說明](https://blog.adobe.com/en/publish/2024/10/14/the-adobe-adaptive-profile)區分固定描述檔、依照片而變的映射及具空間範圍的亮暗調整。[行動版自動調整](https://helpx.adobe.com/lightroom/mobile/adjust-light-and-color/apply-auto-settings.html)另處理光線與色彩滑桿。

暗房用相機白平衡和矩陣取得場景線性顏色。缺失拍攝白平衡時，只在中性樣本和全圖估計有足夠支持時提供可編輯的估算。自然顯色對暗部、明亮中間調和強光使用連續的曲線，保護有色燈光，並依相機矩陣增益降低深暗處的雜色。

[機內參考](../core/reference.hpp)比較同一張 RAW 的感光樣本和內嵌預覽。畫面亮度相關、反差和色度通過檢查，才從分位數擬合三條各 17 點的有界曲線，再估計六個色相區間的剩餘偏差。只保存曲線與色彩修正，沒有把 JPEG 的像素細節貼回照片。這讓不同相機各自保留部分機內顯色。內嵌 JPEG 也可能帶有使用者設定的風格，必要時可將「參考機內色彩」關閉。這是對該張照片的外觀匹配，沒有使用標靶建立雙光源 DCP，也沒有還原 Adobe 的專有模型。

自動測光在底片風格之前進行。切換膠卷不會改寫自動光色，舊版已存照片要再按一次「自動」才會更新基礎設定。局部對比與細部重建採雙尺度亮度差並抑制噪聲和強邊。缺失的感光訊號只能估計。參見[實拍對照和限制](LIGHTROOM-QA.md)。

## 可重現的廣色域測試

執行[離線網頁版的建置與測試步驟](PWA.md)。[網頁測試](../web/tests/pwa.py)以輸出的 ICC 建立帶方向資料的 JPEG，讀回同色域成品，再以 64 × 64 的三組色階檢查色域邊界。測試直接取樣解碼後的像素，排除顯示器和截圖的差異。獨立測試者另用 30 色樣本及 LittleCMS 交叉檢查三種輸入和三種輸出。

舊版在讀取 JPEG 時依賴瀏覽器提供 sRGB 像素，原本超過 sRGB 的色彩即使選擇廣色域輸出也無法恢復。現在對符合條件的 Display P3 與 Adobe RGB (1998) JPEG 保留來源色彩。相片資訊顯示的是輸入色域。底片描述檔則會主動改變影像外觀，兩者作用不同。數值驗收與已知限制見 [0.23.4 測試紀錄](LIGHTROOM-QA.md)。

## 從其他軟體學到什麼

- [Adobe 的行動手勢](https://www.adobe.com/learn/lightroom-cc/web/gesture-shortcuts-lightroom-mobile)與[效果說明](https://helpx.adobe.com/lightroom/mobile/adjust-light-and-color/adjust-effects-in-lightroom-for-mobile.html)把放大檢查、紋理、清晰度與去朦朧分開。暗房以原圖像素驗收放大，另外量亮邊寬度。相同滑桿數字不代表兩個引擎採用相同強度。
- darktable 的[曝光](https://docs.darktable.org/usermanual/stable/en/module-reference/processing-modules/exposure/)和[色彩等化器](https://docs.darktable.org/usermanual/stable/en/module-reference/processing-modules/color-equalizer/)提供以曝光級數和色相範圍調整的參考。暗房目前採八色帶和連續權重。下一步應在漸層、暗部雜訊與膚色邊界檢查色帶跳變，評估是否需要引導式平滑。
- [Capture One 的膚色工具](https://support.captureone.com/hc/en-us/articles/360002596077-Color-Editor-Skin-Tone)能分開收斂色相、飽和度和明度。暗房現有目標調整可一起移動相關色帶，仍缺少這種向參考膚色收斂的功能。
- [ACES 的色域壓縮](https://docs.acescentral.com/system-components/output-transforms/technical-details/gamut-compression/)在感知模型內固定色相、調整明度和彩度。暗房沒有採用該轉換。可用漸增彩度的藍、紫和橘紅色階，分別比較色相漂移、亮度和階調分離，決定是否值得增加運算量。

## 每輪比較方式

1. 企劃與搜尋人員查對官方說明、版本和已知限制，針對一個攝影問題先列基準圖、可接受的偏差與失敗案例。
2. 測試者固定原檔、方向、裁切、白平衡、描述檔、輸出 ICC 和品質。對照組先全歸零，再一次改一項，最後才套用複合配方。私人照片只在本機使用。對外服務僅用合成測試圖。
3. 開發人員以原檔重算。檢查高反差邊緣的過衝、灰階偏色、膚色色相、紋理保留、觸控錨點及記憶體。驗證色域往返先比對原檔解碼值和相同 ICC 成品。跨色域比較先用 LittleCMS 統一色彩空間。記明色差公式與白點，ΔE76 和 ΔE00 的數字不可互換。
4. 獨立測試者重跑新版和前一版，保留負面結果。只有取得兩套軟體的同圖匯出才計算成品色差。對風格偏好另做隨機順序盲評。實測紀錄見 [Lightroom 驗收](LIGHTROOM-QA.md)，包含尚未驗證的裝置及操作。
