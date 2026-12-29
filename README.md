# FM24Pro

**中文 · [English](README.en.md)**

**一套首发，两种阵型。把 FM27 风格的有球 / 无球双阶段战术完整带回《足球经理 2024》。**

> 拿球摆规整的 **4-2-3-1**，丢球自动落位 **无锋 4-4-2（双前腰）**。内含源自 **FM27** 体系的 **40 个有球职责**、**39 个无球职责**、**79 组职责演示动图**与 **26 组特征图标**，全程由 **FM24 原生比赛引擎**实时模拟，不修改原版游戏文件，随时可一键卸载。

**v0.1.2** · Epic 24.4.2（2081827） · [Windows 安装](windows/installer/README.md) · [Mac 安装](macos/kit/README.md) · [完整功能说明](docs/features.md) · [校验下载](docs/verify-download.md)

修复 v0.1.1 的跨日冷回放回归。游戏日期推进后，首次打开没有缓存的战报，Mac 版可能完全丢失战术投影。现在两端在没有匹配历史时，仍会用生涯战术计算可识别阵容的站位。

两端新增跨进程回放历史。补丁将双方的站位、职责和临场调整单独保存为 `.fmr` 文件，重启游戏后可按回放时间恢复，最多保留 32 场，合计不超过 4 MiB。**仅对升级后新踢且能识别的比赛生效**，无法补录旧比赛，不改写原存档或 REC 文件。 [版本记录](CHANGELOG.md#v012)

![FM24Pro 双阶段战术板实机：左有球 4-2-3-1，右无球 4-4-2（双前腰）](assets/screens/tactics.jpg)

---

## 同一场比赛，有球与无球实时变阵（2D 实机）

![阿森纳 2D 实机：有球 4-2-3-1 自动切换无球 4-4-2 双前腰](assets/match/phase-compare.gif)

![同一场比赛关键帧对比：07:55 有球 4-2-3-1 vs 10:21 无球 4-4-2 双前腰](assets/match/formations.jpg)

| 阶段 | 实机定格 | 阿森纳场上站位变化（向左进攻） |
| --- | --- | --- |
| **有球 · 4-2-3-1** | [07:55 原图](assets/screens/phase-ip.jpg) | 9 号热苏斯突前；11、7、10 号在身后拉开宽度；双后腰（赖斯、帕尔特伊）居中调度；四后卫推进 |
| **无球 · 4-4-2（双前腰）** | [10:21 原图](assets/screens/phase-oop.jpg) | 9 号回撤与 7 号并排形成**双前腰**第一道压迫；11、10 号退回中场两侧组成**四人中场**；四后卫紧凑落位 |

---

## 三步看懂核心体验

### 01 · 赛前双战术板与双阶段球队指令

有球与无球彻底拆开：单独拖动右侧无球站位，左侧保持不动；换人或红牌时两边首发自动同步。

| 有球阶段 · 怎么把球送上去 | 无球阶段 · 从哪里开始抢 |
| :---: | :---: |
| ![有球阶段球队指令](assets/screens/attack.jpg) | ![无球阶段球队指令](assets/screens/defend.jpg) |

<details>
<summary>赛前简报同时支持查看对手的两套预计阵型（有球 vs 无球）</summary>

| 对手有球预计 | 对手无球预计 |
| :---: | :---: |
| ![对手有球预计](assets/screens/lin-ip.jpg) | ![对手无球预计](assets/screens/lin-oop.jpg) |

</details>

### 02 · 79 个 FM27 职责，边看原版演示动图边选

点开球衣下方职责条，左侧按当前阶段与位置过滤合法的 **FM27 职责** 并显示星级和特征图标，右侧实时播放 **源自 FM27 的跑位演示动图**（已内置在安装包中，无需另装素材包；实际场上跑位由 FM24 引擎执行）。

![无球职责切换与演示动图播放](assets/screens/fullback.gif)

- **无球左后卫对比**：[压迫型边后卫](assets/screens/press.jpg)（增加压迫、主动上抢）vs [固守型边后卫](assets/screens/hold.jpg)（较少压迫、保护身后）
- **有球中场示例**：[肋部中场](assets/screens/midfield.jpg) → [前场组织核心](assets/screens/playmaker.jpg) · [查看实录视频](assets/screens/midfield.mp4)

### 03 · 比赛中实时只改无球站位

暂停比赛即可单独调整无球板上的站位与职责，左侧有球站位纹丝不动；确认后在下一次死球生效。

![赛中单独拖动无球板](assets/screens/drag.gif)

[调整前](assets/screens/before.jpg) · [调整后](assets/screens/after.jpg) · [回追型中锋弹窗](assets/screens/tracking.jpg) · [完整拖动录像](assets/screens/drag.mp4)

### 04 · 球员资料、球探与对比页同步适配

不只是战术板——日常看人、选人、球探筛查和球员对比也全部接入了 FM27 分阶段职责与属性高亮：

- **球员资料页有球 / 无球一键切换**（本杰明·怀特：有球展示「内收型边翼卫 / 组织型边翼卫」，切到无球立即显示「固守型边后卫 / 压迫型边后卫」并联动高亮关键属性）

![球员资料页有球与无球职责切换](assets/screens/profile-phase.gif)

[资料页 · 有球原图](assets/screens/profile-ip.jpg) · [资料页 · 无球原图](assets/screens/profile-oop.jpg)

| 球探列表灰字显示 FM27 职责 | 悬浮小人卡显示「有球最佳」 |
| :---: | :---: |
| ![球探列表灰字显示肋部前锋、肋部中场、靠前边翼卫等 FM27 职责](assets/screens/scouting-list.jpg) | ![悬浮球员卡显示最擅长职责：肋部前锋（有球最佳）](assets/screens/scouting-card.jpg) |

<details>
<summary>球员对比页同样支持独立「有球 / 无球」切换与 FM27 职责属性高亮</summary>

![本杰明·怀特 vs 富安健洋：无球阶段「固守型边后卫」属性对比高亮](assets/screens/comparison-roles.jpg)

</details>

---

## 快速下载与安装（普通玩家）

> **不要点仓库右上角的 `Code → Download ZIP` 或 `Source code`（那是开发源码，无法直接安装）。**  
> 请前往仓库右侧 **Releases → v0.1.2 → Assets**，按系统只下载下面对应的 ZIP 并**完整解压**（保留里面的 `Files` 目录）。

当前测试版正式支持 **Epic 桌面版 FM24 24.4.2（2081827）**，单机生涯测试。安装前请退出游戏并备份原存档。

- **关于 Steam 版本**：由于 FM24Pro 在运行时直接 Hook 主程序内部函数（而非仅替换 `data/` 下的资源包），不同商店的主程序二进制偏移存在差异：
  - **Mac 端**：安装器已内置 **Steam 实验性检测与启动逻辑（未经实机测试）**；若 Steam 版底层二进制与 Epic 版不同，安装器会自动安全拦截并显示 UUID，不会损坏游戏文件。
  - **Windows 端**：因 Steam 版与 Epic 版 `fm.exe` 编译与偏移地址不同，**当前尚未对 Windows Steam 版做适配**。
  - 欢迎持有 Steam 版 FM24 的玩家试测（Mac）及各位开发者参与 Steam 偏移表与实机适配（[贡献指南](CONTRIBUTING.md) / **Issues**）。

| 平台 | 下载包（在 Releases → Assets） | 详细说明 |
| --- | --- | --- |
| **Windows 11 x64** | `FM24Pro-0.1.2-windows-epic-x64.zip` | [安装与卸载指南](windows/installer/README.md) |
| **Apple Silicon Mac** | `FM24Pro-0.1.2-macos-epic-arm64.zip` | [安装与 Legendary 指南](macos/kit/README.md) |

- **Windows**：双击 `FM24Pro.exe` → 选「是」并定位 `fm.exe` → 确认用户数据目录 → 以后照常从 **Epic** 启动。
- **Mac**：用 Legendary 登录 Epic 并导入游戏 → 双击 `安装补丁.command` → 以后双击 `启动补丁版.command` 进入游戏。
- **两端最后一步**：进入 **偏好设置 → 界面 → 皮肤**，选择 **FM24Pro 0.1.2** 并重载即可。
- 首次下载校验见 [SHA-256 校验说明](docs/verify-download.md)，遇到问题欢迎在 **Issues** 反馈（请附平台、版本与步骤，勿上传存档或账号信息）。

---

## 开发者与源码结构

想阅读代码、自行编译打包或参与开发，直接从 [macOS 源码导览](macos/source/README.md)、[从源码构建与测试](docs/build-and-test.md)、[贡献指南](CONTRIBUTING.md) 与 [动图与特征图标接入](docs/role-assets.md) 开始：

```text
FM24Pro/
├── macos/          # Apple Silicon Mac 版源码（source/，结构较完整）与安装套件（kit/）
├── windows/        # Windows x64 版移植源码、代理 DLL、安装器与构建脚本（build-package.sh）
├── assets/         # README 展示图/动图（match/、screens/）与 131 个内置职责动图/图标（roles/）
├── docs/           # 功能说明、构建与测试、社区测试清单、素材索引与校验指南
├── tests/          # 职责目录、角色素材、打包结构与 Mac 端校验入口
└── licenses/       # 第三方上游许可文本（Zstandard 等）
```

> **平台维护说明（诚实告知）**：作者日常主力开发与测试环境均为 **macOS**，因此 `macos/` 端的代码结构、模块拆分和实机验证都相对完整（详见 [macOS 源码导览](macos/source/README.md)）。**Windows 端**因本地调试环境受限、实机测试次数较少，目前目录结构偏粗糙（存在历史移植子目录与部分重复共享头文件）。**非常欢迎熟悉 Windows 开发的社区朋友直接接手精简 `windows/` 结构、补充实机测试，以及协助补齐 Windows / Mac 的 Steam 版偏移适配。**

更多文档：[逐项功能与局限](docs/features.md) · [第一次测试建议](docs/community-testing.md) · [版本记录](CHANGELOG.md)

<details>
<summary>模拟原理、已知边界与开源许可说明</summary>

1. **模拟原理**：FM24Pro 在运行时按球权阶段切换职责映射、站位与指令倾向，**最终跑位、对抗与比分仍由 FM24 原生比赛引擎模拟**，没有移植 FM27 比赛引擎，也不会修改游戏原版可执行文件。
2. **素材来源**：79 个职责配置、79 组职责演示动图与 26 组特征图标均源自 FM27 体系；动图仅用于界面说明，实际场上动作由 FM24 引擎生成。
3. **已知边界**：
   - **单套主战术设计**：右侧无球战术板复用了 FM24 原生 UI 中**第二套战术槽位**的数据与渲染通路；若同时保留原生多套战术切换会产生槽位冲突，因此补丁移除了多套战术槽位的切换与储存功能，统一围绕**一套主战术（有球 + 无球双板）**工作。
   - **平台与校验**：Steam 版目前仅在 Mac 端内置未经实测的实验性识别/启动逻辑，Windows 端尚未适配 Steam 版（欢迎开发者协助补齐 Steam 偏移表）；Intel Mac、联机及其他构建暂不在本次支持范围；两端安装包未做商业代码签名或 Apple 公证，下载后请核对 [SHA-256](docs/verify-download.md)；跨平台补丁记录不可直接互换。
4. **开源与素材许可**：FM24Pro 自有代码采用 [MIT](LICENSE) 协议，署名 FM24Pro contributors。游戏界面截图、队徽、特征图标及职责演示动图归各自权利人所有，详见 [来源与许可说明](THIRD_PARTY_NOTICES.md)。

</details>

---

## 特别鸣谢

感谢在项目逆向调研、开发实现、跨平台移植与文档整理过程中提供大力支持的 AI 模型：**ChatGPT**、**Gemini**、**Qwen4 35B-A3B**、**Glimmer 30B**。
