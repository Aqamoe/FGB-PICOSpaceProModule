# 更新日志

## [0.1.1]
### 文案
- 去掉"无需 VRCFT / No VRCFT required"这类定位表述：本模块是 FaceGaze Bridge 的原生模块，
  与其它面捕软件无关，没必要拿它做卖点。
- 端口提示改为条件式：只在"本机同时还开着其它 PICO 面捕接收端"时才提，不再默认把端口冲突
  当成模块的固有前提。
- 协议说明里"VRCFT 1.3 之前的裸结构"改为"早期协议"。

「表情模拟 → 兼容 VRCFT」是 **PICO 互联自己的选项名**，保留不动。

## [0.1.0]
首个版本：从 FGB-PicoFaceModule 派生，面向 PICO Space Pro 的透传取向映射。

### 映射差异（相对 PicoFaceModule）
- **皱眉改为线性**：去掉 `JawOpen > 0.1` 折半与 `MouthRollLower > 0.2` 的 ×2.5+roll 改写。
- **微笑左右同构**：左侧 `MouthCornerSlant` 不再多减一次 `MouthRollLower`。
- **唇形连续化**：`pucker > 0.3 && press < 0.2` 的硬开关换成 smoothstep 加权的
  Funnel/Pucker 交叉淡化；两端行为不变，中间无台阶，总量不放大。

### 不变
- 协议解析（UDP 29765 新协议 / 29763 旧协议）、端口、72 项系数顺序。
- 眼睛：`openness = 1 - EyeBlink`、逐眼方向合成、置信度。
- 鼓腮分流：仍按嘴角偏移把鼓腮叠到被拉开的那一侧（PICO 只给合并 `CheekPuff`）。
- 眉、眼周、下颌、鼻、其余唇形、舌。
- 宿主 ABI v2、包结构与 `ModuleId` 命名空间（`com.fgbbridge.*`）。

### 提示与文档
- 超时提示改为指向 **未进入 SteamVR 串流会话**，并在日志里说明"PICO 互联只在 SteamVR 会话建立后才打开面捕通道"。
- 「等待数据」状态追加「需进入 SteamVR 串流界面」。
- 使用说明与 README 的配置步骤改为 PICO 互联「设置 → 表情模拟 → 兼容 VRCFT」，不再让用户手改 `settings.json`；
  并明确"桌面启动 SteamVR 但没有进 VR 界面"同样收不到数据。
