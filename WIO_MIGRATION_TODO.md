# Wio Terminal 迁移 Todo

- [x] 1. 建立 HAL/兼容层入口（`src/hal/hal.h`、`src/M5StickCPlus.h`）
- [x] 2. 新增 `wio_terminal` PlatformIO 环境
- [x] 3. 迁移 BLE 桥接到 Wio（`rpcUnified` GATT Server + NUS UUID）
- [x] 4. 迁移显示/按键/IMU/LED 基础适配
- [x] 5. 迁移持久化与文件系统兼容（`Preferences`/`LittleFS` shim）
- [x] 6. `xfer` 路径安全校验（拒绝绝对路径和 `..`）
- [x] 7. 构建验证（已执行，当前阻塞为依赖镜像下载中断，非业务逻辑错误）

## 当前待你本机确认

- [x] A. 能稳定下载 `AnimatedGIF@2.2.1`（已改并完成下载）
- [x] B. 编译通过：`.venv/bin/pio run -e wio_terminal`
- [x] C. 烧录与串口验证：`.venv/bin/pio run -e wio_terminal -t upload`（已成功上传并 Verify successful）
- [ ] D. 与桌面端联调：连接/心跳/prompt/char_push
