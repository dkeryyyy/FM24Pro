# 职责动图和特征图标

Mac 和 Windows 共用职责目录。弹窗的右侧可以显示当前职责的示意动图，每行可以显示最多两个特征图标。**这些图只解释职责，不参与比赛计算。** 球队在实战中的跑位、对抗和动作由 FM24 引擎模拟。

**Mac 和 Windows 玩家包已自带全部素材。** 选择 FM24Pro 0.1.1 皮肤，点开球场上的任意职责即可查看，无需复制额外文件。若刚从之前的测试包更新，先按平台安装说明完成重装并重新加载皮肤。

[职责素材索引](role-assets-index.tsv) 包含 40 个有球职责、39 个无球职责和 26 种特征图标的对应关系。[素材校验清单](../assets/roles/SHA256SUMS) 列出 79 份 JSB、26 份标准 PNG 和 26 份高清 PNG。此批素材由项目维护者提供，未纳入 MIT 代码许可。公开分发前须另行核对相应权利。

## 给美术作者

用表格软件打开 `role-assets-index.tsv`，按阶段和中文职责名筛选。每一行对应一个职责，列出动图位置、特征文案和图标位置。索引路径相对于源码的 `assets/roles/` 或安装后的 `skins/fm24pro_011/`。动图文件使用 `.jsb` 扩展名，高清图标在 `.png` 前加 `@2x`。

- **动图**　右栏的显示区域为 252 × 388，比例为 37∶57。程序通过不带扩展名的路径请求 FM24 界面动画资源。请使用目标界面支持的动画格式，普通 GIF 或视频改名无法使用。
- **特征图标**　图标列宽 16，等比缩放。不同职责可以共用一个 PNG。文字独立显示，图标无需包含汉字。
- **实机观察**　打开同一位置的两个职责，再从有球切到无球。留意右侧标题、动图与选中行是否同步，图标是否对应旁边的文字，以及没有第二项特征时是否出现上一行残留。

## 给界面开发者

两个平台都通过 `macos/kit/delta.py` 构建皮肤。生成器保留动图面板、特征图标列及图形配置，按校验清单加载素材。Mac 把素材封装到 `Files/ui.delta`，Windows 将其嵌入 `FM24Pro.exe`，安装时在皮肤目录生成 179 个文件，另有安装凭证。每项素材有独立的 SHA-256。Windows 安装器发现已修改的素材时会拒绝卸载，Mac 会将旧版皮肤整体移入“已停用”。

在仓库根目录按 [构建指南](build-and-test.md) 准备 Python 环境。`FM24_DATA` 指向本机游戏的 `data/game` 目录。

```sh
python3 macos/source/tools/role_visuals.py
python3 tests/check_role_visuals.py "$FM24_DATA/panels.fmf"
```

第一条检查素材清单。第二条验证职责索引、四份头文件中的资源路径、标准与高清尺寸以及实际生成的皮肤。省略面板路径时仅跳过生成皮肤的测试。安装后的修改不会自动同步到包中，维护者修改美术资源时需更新相应摘要并重建两个安装包。

### 代码入口

| 功能 | 源码位置 |
| --- | --- |
| 核对清单与素材文件 | [role_visuals.py](../macos/source/tools/role_visuals.py) |
| 生成弹窗、职责行、图形配置 | [build_fmpro_dual_experiment.py](../macos/source/scripts/build_fmpro_dual_experiment.py) |
| Mac 更新动图和图标 | [fm24_tactics_roles_native.h](../macos/source/host/fm24/fm24_tactics_roles_native.h) |
| Windows 读取资源名、更新所选行 | [fm24pro_full_port.c](../windows/win-hook-proto/fm24pro_full_port.c) 和 [fm24pro_bridge.c](../windows/win-hook-proto/fm24pro_bridge.c) |
| 两端共用的校验 | [check_role_visuals.py](../tests/check_role_visuals.py) |

职责目录变更后，从仓库根目录执行 `python3 macos/source/tools/role_visuals.py --index > docs/role-assets-index.tsv` 重新生成清单。仅核对索引时可执行 `python3 tests/check_role_visuals.py`，面板测试会跳过。
