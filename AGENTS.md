# 數位暗房開發交接

先讀 [開發紀錄](docs/DEVELOPMENT.md) 與 [Lightroom 驗收紀錄](docs/LIGHTROOM-QA.md)。維持本機離線、CPU 可用、原圖不改寫。先完成 Ubuntu，使用者明確確認後才開發 iPad 應用。

- 每版安排獨立的 `lightroom_tester` 對照 Lightroom 的本機工作流程，重現問題並在作者修正後複驗。若環境未載入專案角色，請由 reviewer 依 [.codex/agents/lightroom_tester.toml](.codex/agents/lightroom_tester.toml) 執行。
- 介面變更由 `ui_designer` 或負責介面的 developer 檢查實際畫面、鍵盤焦點及小視窗。參考 [swiftui-liquid-glass](https://github.com/openai/plugins/tree/main/plugins/build-ios-apps/skills/swiftui-liquid-glass)，材質只用於控制項，相片、比色區與成品保持原色。
- 主代理整合，獨立 reviewer 驗收重要變更。記錄實測條件和未驗證的平台。版本更新同步修改 CMake 版本、CHANGELOG.md 和 docs/DEVELOPMENT.md，推送 GitHub，檢查 CI 和遠端提交。勿提交個人照片、配方、憑證或編譯產物。
