<div align="center">

<img src="docs/pet.gif" width="360" alt="小脆 · Pixel animation">

# 敲敲脆 · QiaoQiaoCui

[简体中文](README.md)　·　[English](README_EN.md)　·　[模拟器 / Simulator](https://liuxingyue23.github.io/QiaoQiaoCui/)

</div>

A pixel companion for M5Stack StickS3. It types while Qoder works, celebrates completed replies and keeps a separate focus timer running.

## Try it locally

Extract the project and open **docs/index.html**. The simulator uses Chinese labels. Choose **开始演示** to start an eight-second simulated reply. Open **专注计时** and press **开始** to run a 30-second focus session in parallel. **成长图鉴** shows your progress and lets you preview accessories.

Tap A to pet the character or hold for 800 ms to feed it. In focus mode, tap A to start or pause and hold to reset. Tap B to change scenes. Double-tap B to simulate a reply or cycle idle focus presets. Hold B to toggle sound.

The browser stores completed sessions locally when storage is available. Refreshing stops active timers. The simulator runs without a USB connection.

## Hardware photos

| ![Sleep](docs/photos/01-sleep.jpg) | ![Touch](docs/photos/02-touch.jpg) |
|:---:|:---:|
| 待机打盹 · Sleep | 按键互动 · Touch |
| ![Focus](docs/photos/03-focus.jpg) | ![Stats](docs/photos/04-stats.jpg) |
| 专注计时 · Focus | AI 统计 · Stats |

The header GIF is a pixel animation. The photos show the physical device.

## Build on Windows

Use Arduino CLI, a USB data cable and the StickS3. Run these commands from the repository root. Replace COM9 with your device port. Reconnect USB after upload if needed.

```powershell
$board = "esp32:esp32:esp32s3:FlashSize=8M,PSRAM=opi,CDCOnBoot=cdc,USBMode=hwcdc"
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "M5GFX@0.3.1" "M5Unified@0.3.1"
arduino-cli compile --fqbn $board --build-path build firmware/QiaoQiaoCui
arduino-cli upload -p COM9 --fqbn $board --input-dir build firmware/QiaoQiaoCui
powershell -NoProfile -File CheckPet.ps1 -Port COM9
```

After the board returns `QIAOQIAOCUI_READY`, edit a copy of [the hook template](pc_bridge/qoder-hooks.example.json). Replace the placeholder paths with absolute paths to hook.ps1 and merge the hooks into your Qoder project's .qoder/settings.json.

Qoder events pass through a session-aware PowerShell bridge. WORKING starts timing, DONE completes a task for 2 XP and IDLE cancels it. Only status words travel to the board over USB serial at 115200 8N1. A full 25 minutes of focus earns 10 XP. The demo preset earns none.

## Verification

Run `node tests/simulator.cjs` for offline simulator checks. See [hardware notes](TESTING.md) for previous results and pending checks. Future work includes disconnect recovery tests and evaluation of additional coding assistants.

## License

Original code is covered by the [MIT license](LICENSE). All rights reserved for the hardware photographs. Pixel artwork is excluded from the code license.