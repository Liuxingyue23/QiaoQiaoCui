# pc_bridge — StickS3 「敲敲脆」电脑端串口桥

把 Qoder 的 Hook 事件经会话门控转成串口文本发给 StickS3:
- `UserPromptSubmit` → `hook.ps1 -Event working` → 发送 `WORKING`
- `Stop`（Agent 完成本轮响应）→ `hook.ps1 -Event done` → 发送 `DONE`
- `SessionEnd`（会话结束）→ `hook.ps1 -Event idle` → 发送 `IDLE`

`hook.ps1` 维护 `state/active.json`（仅保存会话 id 与时间戳），只有发起当前任务的
会话才能发送 DONE/IDLE，因此其他会话的 SessionEnd 不会误取消当前任务；
Stop 与 SessionEnd 也不再争抢顺序（IDLE 先到导致任务未结算的问题已消除）。

参数:115200 波特率、8N1、ASCII、每条消息以换行 `\n` 结尾。
端口查找顺序:`-Port` → 环境变量 `STICKS3_PORT` → 自动探测 ESP32-S3 原生 USB 串口(VID_303A,如 `USB JTAG/serial debug unit (COMx)`)→ 找不到就静默跳过。
串口打不开/写失败只会记日志,**脚本恒以退出码 0 结束,Qoder 不受影响**;不读取、不记录任何提示词或代码内容。

稳定性措施:
- 同一状态在 `-DedupeMs`(默认 1500ms)内重复发送会被跳过,`-DedupeMs 0` 可关闭去重。
- 每次发送时即时打开、写完立即关闭串口,平时不占用,故不影响后续烧录。
- 打开串口时关闭 DTR/RTS,避免复位 StickS3 的 USB CDC。
- 失败时日志写一行 `SKIP port=... error=...`,不弹窗、不阻塞。

> 注意:`NOPORT`(未检测到开发板)与 `SKIP`(端口打开失败)都会直接跳过,不会让 Hook 报错。
> 因此**断开开发板时 Qoder 完全不受影响**,只是宠物没有反应。

## 文件

| 文件 | 说明 |
|---|---|
| `hook.ps1` | Hook 入口：会话门控 + 状态机，保证 DONE 只结算一次、外会话不误取消 |
| `sticks3-serial.ps1` | 串口发送脚本(三种模式:`send` / `test` / `manual`,自动探测端口 + 状态去重) |
| `status.ps1` | 发送 `STATUS` 并打印固件回读（等级/经验/电量/番茄状态，便于无屏测试） |
| `verify-link.ps1` | 一键真机联调:PING→READY、IDLE 3s、WORKING 8s、DONE 3s、IDLE,结束释放串口 |
| `qoder-hooks.example.json` | 项目级 Qoder Hooks 配置模板（路径需改成本机项目目录） |
| `logs/serial.log` | 运行日志(自动生成,只记录端口/消息/错误,不含提示词) |
| `logs/last_state.txt` | 去重状态(内部文件) |
| `logs/hook.log` | 门控决策日志（只记录事件与动作，不含提示词与会话内容） |
| `state/active.json` | 当前活动任务所属会话 id（自动生成，不包含提示词） |

## 手动测试

```powershell
# 在项目根目录运行

# 1) 离线自检:不碰串口,只打印将发送的帧
powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\sticks3-serial.ps1 -Mode test -DryRun

# 2) 真机手动测试:依次发 WORKING、DONE
powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\sticks3-serial.ps1 -Mode test

# 3) 发单条(自动探测端口)
powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\sticks3-serial.ps1 -Message WORKING

# 4) 交互模式,逐行手动发送
powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\sticks3-serial.ps1 -Mode manual

# 5) 指定端口
powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\sticks3-serial.ps1 -Message DONE -Port COM5
```

完整联动序列一键执行(推荐,自动探测端口并读回 PING 应答,结束自动释放串口):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\verify-link.ps1
# 或指定端口
powershell -NoProfile -ExecutionPolicy Bypass -File pc_bridge\verify-link.ps1 -Port COM9
```

等价的逐步手工序列(只发不读):

```powershell
$s = "pc_bridge\sticks3-serial.ps1"
powershell -NoProfile -ExecutionPolicy Bypass -File $s -Message IDLE      ; Start-Sleep 3
powershell -NoProfile -ExecutionPolicy Bypass -File $s -Message WORKING   ; Start-Sleep 8
powershell -NoProfile -ExecutionPolicy Bypass -File $s -Message DONE      ; Start-Sleep 3
powershell -NoProfile -ExecutionPolicy Bypass -File $s -Message IDLE
```

## 项目级 Qoder Hooks 配置

1. 打开 [配置模板](qoder-hooks.example.json)，把三条命令中 C:/path/to/QiaoQiaoCui 换成当前仓库的绝对路径。保留正斜线和引号转义。
2. 将 hooks 中的事件合并进使用 Qoder 编程的项目下的 .qoder/settings.json。已有同名事件时合并数组，保留其他设置。
3. 在 Qoder 的钩子设置中检查 UserPromptSubmit、Stop、SessionEnd 是否已加载。

## 自定义端口

- 临时:加 `-Port COM5`。
- 长期:设置用户环境变量 `STICKS3_PORT=COM5`(脚本优先读它),或直接改 Hooks 命令加 `-Port`。
- 自动探测优先匹配 `VID_303A`(ESP32-S3),其次 `JTAG/Espressif/CH340/CP210/USB Serial`,最后若系统只有一个串口则用它。

## 日志

`pc_bridge/logs/serial.log` 每行一条:`时间 OK/SKIP/DRYRUN/DEDUPE/PORT/NOPORT/FATAL 端口 消息 错误`。
只含 `WORKING`/`DONE`/`IDLE` 等固定词或手动输入,不含对话内容。

## 验证真实联动

1. 设备管理器确认 StickS3 串口出现(或运行 `powershell -File CheckPet.ps1` 收到 `QIAOQIAOCUI_READY`)。
2. `设置 → 钩子` 中确认三个事件已加载(Local 项目级)。
3. 在 Qoder 中提一个简单问题:提交时小脆切换为敲键盘动画(`WORKING`);
   回答结束时变为庆祝动画(`DONE`);关闭/结束会话后回到休息(`IDLE`)。
4. 对照 `pc_bridge/logs/serial.log` 中新增的 `OK ... sent=WORKING/DONE/IDLE` 行。
5. 若日志只有 `NOPORT`/`SKIP`,说明板子没连或端口被占用,Hook 本身仍算正常触发。

