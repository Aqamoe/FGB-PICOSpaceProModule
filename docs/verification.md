# 真机验收清单

> 0.1.0 起记录：协议解析与映射有单测；下表为 **真机（PICO Space Pro）** 验收项，
> 仍未逐项完成。合成 UDP 冒烟需要 29765/29763 空闲。

| 项 | 值 |
|---|---|
| 头显 | PICO Space Pro（记录固件版本） |
| 串流 | PICO 互联（记录版本） |
| 宿主 | FaceGaze Bridge（记录版本） |
| 模块 | Release tag |

- [ ] `%APPDATA%\PICO Connect\settings.json`：`faceTrackingMode = 1`、`faceTrackingTransferProtocol = 2`
- [ ] 关闭 VRCFT 与已运行的 fgb-cli（29765/29763 冲突）
- [ ] 安装 zip → 设为启动 → 重启引擎 → 连接头显后卡片显示活跃
- [ ] 眨眼 / 张嘴 / 微笑 / 皱眉 逐项对照 UR 参数
- [ ] 皱眉：张嘴与不张嘴时幅度一致（验证已去掉 `JawOpen` 折半）
- [ ] 微笑：左右嘴角 Pull 与 Slant 观感对称（验证已去掉左侧二次减 roll）
- [ ] 鼓腮：只鼓腮不歪嘴时两侧同时、等幅起；明显歪嘴时鼓腮叠到被拉开的那一侧，不出现反向鼓
- [ ] 唇形：从嘟嘴过渡到 "o" 型全程无跳变；Funnel 与 Pucker 不同时拉满
- [ ] 左右眼方向：看左、看右、看上、看下，确认没有反轴
- [ ] 断开串流 10 秒内卡片提示断流；重连后自动恢复
- [ ] 把 `faceTrackingTransferProtocol` 改成 1（旧协议 29763）重复上面的检查
