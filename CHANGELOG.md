# 更新日志

## [0.1.0]
首个版本：从 FGB-PicoFaceModule 派生，面向 PICO Space Pro 的透传取向映射。

### 映射差异（相对 PicoFaceModule）
- **皱眉改为线性**：去掉 `JawOpen > 0.1` 折半与 `MouthRollLower > 0.2` 的 ×2.5+roll 改写。
- **微笑左右同构**：左侧 `MouthCornerSlant` 不再多减一次 `MouthRollLower`。
- **鼓腮不再分流**：`CheekPuff` 直接镜像到左右，不再按 `MouthLeft/MouthRight` 偏移挪到对侧。
- **唇形连续化**：`pucker > 0.3 && press < 0.2` 的硬开关换成 smoothstep 加权的
  Funnel/Pucker 交叉淡化；两端行为不变，中间无台阶，总量不放大。

### 不变
- 协议解析（UDP 29765 新协议 / 29763 旧协议）、端口、72 项系数顺序。
- 眼睛：`openness = 1 - EyeBlink`、逐眼方向合成、置信度。
- 眉、眼周、下颌、鼻、其余唇形、舌。
- 宿主 ABI v2、包结构与 `ModuleId` 命名空间（`com.picogaze.*`）。
