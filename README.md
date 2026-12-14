<div align="center">

<img src="docs/pet.gif" width="360" alt="小脆 · Pixel animation">

# 敲敲脆 · QiaoQiaoCui

[简体中文](README.md)　·　[English](README_EN.md)　·　[模拟器 / Simulator](https://liuxingyue23.github.io/QiaoQiaoCui/)

</div>

**AI 写代码时，小脆陪你敲键盘。** 你可以切去读书，等它跳起来报喜，再回来看回复。专注倒计时会继续走。

## 先玩一轮

下载并解压项目，双击 **docs/index.html**。点击「开始演示」，切到「专注计时」并开始 30 秒体验。第 8 秒观察 AI 完成提示，再看专注倒计时继续。点击首页「实机与操作」可看照片和按键说明。

网页用模拟事件运行，不连接串口。正式专注有 25/5 和 50/10 分钟两档。已完成的统计保存在当前浏览器，刷新会结束尚未完成的计时。若浏览器限制本地存储，可在项目根目录运行 `python -m http.server 8000 --bind 127.0.0.1 --directory docs`，打开 [本地体验页](http://127.0.0.1:8000)。

## 手里的小脆

| ![Sleep](docs/photos/01-sleep.jpg) | ![Touch](docs/photos/02-touch.jpg) |
|:---:|:---:|
| 待机打盹 · Sleep | 按键互动 · Touch |
| ![Focus](docs/photos/03-focus.jpg) | ![Stats](docs/photos/04-stats.jpg) |
| 专注计时 · Focus | AI 统计 · Stats |

顶部 GIF 来自像素动画素材。四张照片拍摄于实体 M5Stack StickS3。

## 它如何知道 AI 忙完了？

Qoder 的 UserPromptSubmit、Stop 和 SessionEnd 事件由 Windows 上的 [PowerShell 脚本](pc_bridge/README.md) 处理。脚本核对会话后，通过 USB 串口以 115200 8N1 发送状态词。开发板只需读取状态词。

| 信号 | 屏幕反馈 | 记录 |
|---|---|---|
| WORKING | 开始打字，随时长加速、冒汗、喝咖啡、冒火 | 开始计时 |
| DONE | 跳跃庆祝 | 有效任务记一次，增加 2 XP |
| IDLE | 回到待机 | 取消未完成任务 |

短按 A 摸头，长按 A 投喂。短按 B 在宠物、专注、统计三页循环。专注页短按 A 开始或暂停，长按重置。每完成 25 分钟正式专注增加 10 XP。演示番茄钟不计经验。[完整按键表](BUTTONS.md)

## 装到 StickS3

准备支持数据传输的 USB 线、Windows PowerShell 和 Arduino CLI。在项目根目录执行，先把 COM9 换成设备管理器中对应的端口。上传后若屏幕未启动，重新插拔 USB，再运行最后一行。

```powershell
$board = "esp32:esp32:esp32s3:FlashSize=8M,PSRAM=opi,CDCOnBoot=cdc,USBMode=hwcdc"
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "M5GFX@0.3.1" "M5Unified@0.3.1"
arduino-cli compile --fqbn $board --build-path build firmware/QiaoQiaoCui
arduino-cli upload -p COM9 --fqbn $board --input-dir build firmware/QiaoQiaoCui
powershell -NoProfile -File CheckPet.ps1 -Port COM9
```

收到 `QIAOQIAOCUI_READY` 后，按[串口桥说明](pc_bridge/README.md)配置 Qoder。请将示例里的路径替换为本地路径。

## 测试与后续计划

运行 `node tests/simulator.cjs` 可离线检查网页计时、重复结算、按键与存储。工作流在推送或拉取请求时检查模拟器并编译固件。[上次实机测试记录](TESTING.md)列出了仍待确认的项目。

后续优先验证长任务动画和断连恢复，再评估 Codex 与 Claude Code 的事件接入。

## 授权

原创代码按 [MIT](LICENSE) 授权。实物照片保留全部权利，转载或再分发需另获许可。像素素材不在代码许可范围内。