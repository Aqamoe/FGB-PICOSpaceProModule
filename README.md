# FGB PICOSpaceProModule

[FaceGaze Bridge](https://github.com/Aqamoe/FaceGaze-Bridge) 的 PICO 面捕原生模块，
面向 **PICO Space Pro**，映射取向是"尽量少加工"。

直接接收 **PICO 互联（PICO Connect）** 发出的 UDP 面捕数据，输出 Unified Expressions 表情、
睁眼度与逐眼方向。整个链路都在 FaceGaze Bridge 内完成：不注入任何进程，也不需要管理员权限。

> 状态：0.1.1。协议解析、映射层与 ABI 生命周期有单元测试；走真实 ABI 的合成 UDP 冒烟
> 需要空闲端口。真机（PICO Space Pro）验收待补，见「已知限制」。

本模块是 [FGB-PicoFaceModule](https://github.com/Aqamoe/FGB-PicoFaceModule) 的兄弟模块：
协议层、宿主接口、眼睛处理完全一致，**只替换了表情映射里的三处逻辑**。

## 与 FGB-PicoFaceModule 的差异

| 项 | PicoFaceModule（PICO 4 取向） | 本模块（Space Pro 取向） |
|---|---|---|
| 皱眉 | `JawOpen > 0.1` 折半、`MouthRollLower > 0.2` 时 ×2.5 再加 roll | 直接透传，不做任何改写 |
| 微笑 | 左侧 `MouthCornerSlant` 比右侧多减一次 `MouthRollLower` | 两侧同构，Pull 与 Slant 相等 |
| 唇形 | `pucker > 0.3 && press < 0.2` 的硬开关把 Pucker 顶到 Funnel | 连续插值（见下） |
| 鼓腮 | 嘴角偏移超过阈值时把鼓腮叠到被拉开的那一侧 | **相同**，保留分流 |
| 其余 | 眉、眼周、下颌、鼻、唇、舌、眼睛 | 完全相同 |

皱眉与微笑这两条都是给 PICO 4 / PICO Connect 旧固件的系数耦合做的补偿。Space Pro 的 52 维
输出更接近 ARKit 原始语义，这些补偿反而会把真实表情削掉或掰歪，所以在本模块里去掉。

鼓腮分流则保留：它要解决的不是基线问题，而是"PICO 只给一个合并的 `CheekPuff`、没有左右分量"
——这个限制在 Space Pro 上同样存在，去掉分流会让单侧鼓腮看起来像正前方鼓起。

### 唇形为什么这样改

PICO 的 `MouthFunnel` 长期偏低报告，真正做 "o" 型时往往只体现为 `MouthPucker`。
原实现因此加了一条替代规则，但它有两个副作用：

1. **硬阈值跳变**：`pucker` 从 0.299 跨到 0.301 时，Funnel 会从 `MouthFunnel` 直接跳到 `pucker`，
   幅度可能相差一倍，观感上是一次"啪"的弹跳。
2. **同一条肌肉被驱动两次**：替代期间 Pucker 仍然满值，LipFunnel 与 LipPucker 同时拉满，
   头像会做出一个比动作本身更用力的口型。

本模块把它换成同一条连续曲线：

```
amount      = smoothstep(0.15, 0.35, pucker)   嘟得越明显，越可能是在做 Funnel
release     = smoothstep(0.30, 0.12, press)    唇压越轻，越可能是在做 Funnel
w           = amount * release                 0 -> 1 连续过渡

funnel_out  = lerp(funnel, pucker, w)
pucker_out  = pucker * (1 - w)
```

- **两端与原实现一致**：`w = 0` 时 Funnel 取原值、Pucker 满值；`w = 1` 时 Funnel 取 Pucker、Pucker 归零。
- **中间没有台阶**：0.30 与 0.31 之间的输出差小于 0.05（有单测守着）。
- **总量守恒**：`funnel_out + pucker_out = pucker + (1 - w) * funnel`，
  所谓"替代"只是在两个出口之间搬运同一份幅度，不会把口型做大。
- **左右独立**：唇压是逐侧的，所以 `w` 也逐侧计算，不会一边压唇把另一边也带偏。

## 功能

- **表情**：52 个 ARKit 系数 → 58 个 Unified Expressions 形状。
- **眼睛**：`openness = 1 - EyeBlink`；方向由 `EyeLookIn/Out/Up/Down` 合成，正前方 `(0,0,-1)` 是合法结果。
- **两种传输协议都支持**：
  - `faceTrackingTransferProtocol = 2` → UDP **29765**，16 字节头，`trackingType == 2` 才是面部数据；
  - `faceTrackingTransferProtocol = 1` → UDP **29763**，早期协议：没有头，从偏移 0 开始是同样的 892 字节体。
- **断连可恢复**：10 秒没有数据时在模块卡片提示原因，数据恢复后自动回到活跃。
- **可诊断**：端口冲突、包长异常、非面部 `trackingType` 都有明确日志，不静默失败。

## 不提供

| 数据 | 原因 |
|---|---|
| 瞳孔直径 | 面捕包没有该字段 |
| 2D 注视点 | 面捕包没有；逐眼 2D 点请用 PICO gaze 模块 |
| 头姿 | 面捕包没有，由其它头姿源提供 |
| 精确 3D 眼球方向 | 方向来自表情系数，置信度标 0.6；适合头像眼睛，不用于 foveation |

## 环境要求

| 项 | 要求 |
|---|---|
| 系统 | Windows 10 / 11 x64 |
| 宿主 | FaceGaze Bridge，需支持原生模块 ABI v2 |
| 头显 | PICO Space Pro，头显内已开启面部追踪/眼动并完成校准 |
| 串流 | PICO 互联已连接（USB 或局域网均可） |
| SteamVR | **必须先进入 SteamVR 串流会话**：PICO 互联只在会话建立后才打开面捕通道 |
| 端口 | 29765/29763 需空闲；若本机同时还开着其它 PICO 面捕接收端，先关掉它 |

> PICO 4 Pro / Enterprise 也能用（协议相同），但映射是按 Space Pro 的原始输出调的；
> 旧固件的静止基线（例如 `MouthFrown ≈ 0.14`）会被原样输出，观感可能不如
> FGB-PicoFaceModule。要补偿基线请用那个模块。

## 安装

1. 从 Releases 下载 `pico-space-pro-face-*.zip`，或按「从源码构建」自行打包。
2. FaceGaze Bridge →「模块库 → 原生模块 → 安装原生模块 (.zip)」。
3. 「模块」页把 **PICO Space Pro Face** 设为启动，按需分配角色（通常是 `expression` 与 `eyes`）。
4. 重启引擎；戴上头显**进入 SteamVR 串流界面**后，模块卡片才会显示活跃。

### 配置 PICO 互联

PC 端打开 PICO 互联，在「设置 → 表情模拟」里把模式切换为 **「兼容 VRCFT」**
（这是 PICO 互联自己的选项名，选它才会把面捕数据发到 UDP 端口上）。
切换后 `%APPDATA%\PICO Connect\settings.json` 会写入：

```json
{
  "faceTrackingMode": 1,
  "faceTrackingTransferProtocol": 2
}
```

串流异常时先复查这两项——该文件有时会被客户端改回去。手动改文件的话，改完要重启 PICO 互联。

### 必须先进入 SteamVR 串流

PICO 互联把面捕通道挂在 **SteamVR 会话**上：只有戴上头显、真正进到 SteamVR 的 VR 界面
（串流会话已建立）之后，它才会通过 UDP 发送面捕数据。以下三种情况都**不会**有数据：

- 只连上 PICO 互联，没有进 VR；
- 只在桌面上启动了 SteamVR，但还没戴头显进 VR 界面；
- 头显独立运行（PICO OS 内直接开应用），没有 SteamVR 会话。

此时 29765/29763 上不会有任何包，模块停在「等待数据」，10 秒后报未收到面捕——这是预期行为，
不是故障。先戴上头显进 SteamVR 串流界面，再去查配置。

## 从源码构建

需要 Visual Studio 2022（x64）与 CMake ≥ 3.24。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

本地已有 Kit 源码时可用 `-DFGB_KIT_DIR=<Kit 源码目录>` 跳过归档下载；
同理 `-DFETCHCONTENT_SOURCE_DIR_FACEGAZE_SDK=<已解压的 SDK 目录>` 可以跳过 SDK 下载。

产物在 `build/Release/`：`pico-space-pro-face.dll`、`fgb-native.json`、`icon.svg`。

打包成可安装的 zip：

```powershell
cmake --build build --config Release --target package-modules
# → build/Release/pico-space-pro-face-<version>.zip
```

## 测试

```powershell
ctest --test-dir build -C Release --output-on-failure
```

- `pico-face-protocol-tests`：新旧协议解析、长度与 `trackingType` 校验、NaN 清洗。
- `pico-face-mapping-tests`：形状映射、皱眉线性、微笑对称、鼓腮镜像、唇形连续插值、
  眼睛方向、数值夹取、`shape_count` / `struct_size` 兼容。

端到端冒烟（会绑定 29765/29763，先关掉占用这两个端口的程序，例如正在运行的 fgb-cli）：

```powershell
cmake --build build --config Release --target smoke-test
```

## 排错

| 现象 | 处理 |
|---|---|
| 卡片显示「无法绑定 UDP 29765：端口已被占用」 | 关掉占用该端口的程序（已运行的 fgb-cli，或其它 PICO 面捕接收端）后重启引擎 |
| 10 秒后提示未收到面捕 | **戴头显进入 SteamVR 串流界面**（只在桌面启动 SteamVR 不够）；再确认 PICO 互联已连接、头显面捕已开、面捕模式为「兼容 VRCFT」 |
| 表情不动、眼睛正常 | 角色没分给 `expression`，或头显只开了眼动 |
| 静止时嘴角一直有点下垂 | 这是原始系数（无基线补偿）的预期结果，见上文 |
| 日志出现「忽略非面部数据」 | 29765 上收到了 `trackingType != 2` 的包，通常是其它追踪数据 |

## 已知限制

- 真机验收待补：目前只在合成 UDP 包上做过端到端验证。
- 逐眼方向由表情系数推导，仅适合头像眼睛；渲染注视请使用真正的 GAZE 源。
- 不做静止基线补偿：`MouthFrown` / `MouthRollLower` 等通道的硬件底噪会原样输出。
- 面捕依赖 SteamVR 会话：头显独立运行、或没有建立 SteamVR 串流会话时，PICO 互联不会发送
  面捕数据，本模块自然收不到。
- 不支持 wink latch：PICO 在"单眼 WINK + 另一眼看向边缘"时的对称塌陷会直接传递出来。
- 仅支持 Windows x64。

## 致谢

- 协议解析与映射骨架来自 [FGB-PicoFaceModule](https://github.com/Aqamoe/FGB-PicoFaceModule)。
- UDP 包格式与表情映射规则参考 [VRCFTPicoModule](https://github.com/lonelyicer/VRCFTPicoModule)；
  上游未声明许可证，本仓库是独立的 C++ 实现。
- ABI 头与宿主：[FaceGaze Bridge](https://github.com/Aqamoe/FaceGaze-Bridge)。

## 许可

Apache License 2.0，见 [LICENSE](LICENSE) 与 [NOTICE](NOTICE)。
