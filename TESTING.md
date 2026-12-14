# 测试记录

日期：2026-12-13　固件：stage 7（v7-final）　端口：COM9（VID_303A&PID_1001）

> 说明：本文件只记录真实执行过的结果。未能执行的项目明确标注"待实测"，
> 未在真机确认的视觉效果不作为通过项。

## 1. 编译

| 项 | 命令 | 结果 |
|---|---|---|
| v7 编译 | `arduino-cli compile --fqbn esp32:esp32:esp32s3:... --build-path qbuild2 QiaoQiaoCui` | 通过：639,955 B（48% Flash），92,540 B（28% RAM），无报错 |

## 2. 串口协议（stage 6 / v7 实测）

| 项 | 结果 |
|---|---|
| `PING` | 收到 `QIAOQIAOCUI_READY`（COM9） |
| `WORKING` 后保持 10 秒再 `PING` | 计时运行期间仍正常响应 |
| `IDLE` 取消进行中的任务 | 立即取消，未产生统计写入 |
| 上传后 RTS 复位 | 旧固件上传后曾停在 esptool stub；v7 整片烧录后 RTS 复位生效 |
| v7 `WORKING` | `ai=1`，计时期间 `PING` 仍返回 READY |
| v7 `DONE` | `tasks 0→1`、`xp 0→2`；重复 `DONE` 后数值不变 |
| v7 `WORKING`→`IDLE` | 任务取消，`tasks`/`xp` 不变 |
| v7 XP 累计 | 连续 10 次 `DONE` 后 `xp=20`、`lv=2` |
| v7 重启持久化 | watchdog 复位后 `tasks=10`、`xp=20`、`lv=2` 保持不变 |

## 3. Qoder Hooks 会话门控（v7 新增，离线 DryRun 实测）

| 场景 | 结果 |
|---|---|
| 会话 s1 `working` | 发送 WORKING，记录活动会话 s1 |
| 会话 s2 `idle`（无关会话结束） | 跳过，**不取消** s1 的任务 |
| 会话 s1 `done` | 发送 DONE 并清除活动状态 |
| 会话 s1 `idle`（已结算后） | 跳过，不会出现 WORKING→IDLE→DONE 的误取消 |
| 会话 s2 `working`（另一会话发起新任务） | 先 IDLE 再 WORKING，正确切换任务 |
| 无 session_id（旧环境回退） | working → done 正常结算；随后 idle 跳过 |

实现要点：`pc_bridge/hook.ps1` 文件锁串行化 Stop/SessionEnd；只读取 `session_id`，
不保存提示词内容。Stop 改为同步执行。

## 4. 烧录（v7）

| 项 | 结果 |
|---|---|
| `arduino-cli upload -p COM9` | **失败**：`Could not open COM9 ... 设备没有发挥作用`（PermissionError 13） |
| 诊断 | 端口枚举存在且状态 OK，但 CDC 不响应；esptool 同样无法打开；无残留进程占用 |
| 原因 | S3 USB-JTAG CDC 被置入下载态（此前 RTS/DTR 操作可能触发），需物理复位 |
| 处理 | 已请求按 RST 或拔插 USB；复位后执行 `esptool ... --after watchdog-reset run` 再验证 |
| 后续 | 用 `CheckPet.ps1 -Port COM9`、`pc_bridge/status.ps1` 验收 |
| 复测 | 打包前再次运行 `CheckPet.ps1 -Port COM9`，仍报“设备没有发挥作用”，等待物理复位 |
| 恢复 | 拔插 USB 后设备重新枚举为 COM9（VID_303A&PID_1001） |
| 烧录 | `esptool --chip esp32s3 -p COM9 -b 460800 write_flash 0x0 merged.bin` 成功，8,388,608 B，压缩写入 386,374 B，哈希校验通过 |
| 复位 | 烧录后 RTS 复位本次生效，`CheckPet.ps1` 返回 `QIAOQIAOCUI_READY`；`--before no-reset` 因芯片已启动而连接失败，不影响运行 |
| 验收 | `STATUS` 返回 `QQC ai=0 xp=0 lv=1 batt=45 chg=1 pomo=READY tasks=0` |

## 5. v7 新增功能（部分实测，其余待真机确认）

> 整片合并镜像会擦除全部 Flash（含 NVS），首次烧录后统计从 0 开始；
> 之后若只需升级应用，可写 `QiaoQiaoCui.ino.bin` 到 0x10000 以保留统计。

- [ ] 开机动画：弹跳、挥手、星星、标题、进度条，约 2 秒；WORKING 提前结束
- [ ] 顶部紧凑通知条（AI DONE + 耗时 / FOCUS DONE + XP），多事件顺序展示
- [ ] 主页等级徽章与经验条、静音图标、电量图标（仅在 PMIC 有效时显示）
- [ ] 统计页图标布局与 XP 行
- [ ] 帮助页：A 翻页 / B 退出
- [ ] 页面切换 2 秒按键提示自动消失
- [ ] B 双击 400ms / 长按 800ms 无重复触发
- [ ] 呼吸、眨眼、张望、90 秒睡眠与唤醒
- [ ] 摸头爱心/喂食碎屑粒子
- [ ] 番茄钟：READY/FOCUS/PAUSED/BREAK、三档预设、完成→休息→READY
- [ ] 番茄完成时 AI 仍运行：庆祝后回到敲键盘状态，AI 计时继续
- [ ] 双计时并行、页面切换/摸头/喂食不打断计时
- [ ] 等级升级动画与装饰（LV2–LV5）
- [x] 断电重启后统计与 XP/等级保持（串口读数确认，屏幕显示未目视）
- [ ] USB 断开 3 秒后 AI 状态自动取消（"AI LINK LOST"）

## 6. 测试步骤摘要

1. `CheckPet.ps1 -Port COM9` 应返回 READY。
2. `pc_bridge/status.ps1 -Port COM9` 查看等级/经验/电量/番茄状态。
3. 发 `WORKING`，观察主页计时与 30s/60s/180s/300s 动画阶梯；发 `PING` 确认不阻塞。
4. 发 `DONE`，确认通知条、统计 +1、经验 +2；再发一次 `DONE` 应无变化。
5. 发 `WORKING` 后发 `IDLE`，统计与经验均不变。
6. FOCUS 页用 B 双击切到 DEMO，验证 30s 专注/10s 休息流程（DEMO 不计数）。
7. 正式预设（STD/DEEP）完成一次，确认 POMOS/FOCUS 与 XP 增加、通知条显示 XP。
8. 重启设备，确认 STATS 数据仍在。
9. 按 BUTTONS.md 逐项验证按键、帮助页、静音与体感。
