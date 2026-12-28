# macOS 源码导览（Apple Silicon ARM64）

**中文 · [English](README.en.md)**

本目录是 FM24Pro macOS 版（`phase.dylib` 与配套皮肤生成脚本）的完整源码。构建与测试方式见 [docs/build-and-test.md](../../docs/build-and-test.md)。

## 目录分工

| 目录 | 作用 |
| --- | --- |
| `host/fm24/` | C / ARM64 汇编核心模块，编译为 `phase.dylib` |
| `tests/` | 15 个 C 单元测试文件，与 `host/fm24/` 模块一一对应 |
| `scripts/` | Python 皮肤面板补丁生成脚本（按游戏页面拆分） |
| `fmpro/` | FM27 职责目录真源（`fm27_role_catalog.json`）与资源包读取工具 |
| `tools/` | C 头文件代码生成器、职责动图/图标索引脚本、存档读取工具 |
| `skins/fmpro-native/` | 补丁皮肤基础配置（`skin_config.xml`） |

## 从哪里开始读代码（`host/fm24/`）

核心入口是 **[`host/fm24/fm24_phase_drag.c`](host/fm24/fm24_phase_drag.c)**（dylib 入口与挂钩装配，负责把各子模块串起来）。其余头文件按职责分为 6 组：

1. **双阶段比赛引擎（核心求解与状态机）**
   - `fm24_phase_engine.h`：有球 / 无球阶段切换、玩家与 AI 双侧槽位
   - `fm24_phase_attack.h` / `fm24_phase_defence.h` / `fm24_phase_lanes.h` / `fm24_phase_coordination.h` / `fm24_phase_allocation.h` / `fm24_phase_expressive.h` / `fm24_phase_calibration.h`：各阶段跑位、压迫、走廊与职责参数校准
   - `fm24_phase_role_map.h`：FM27 职责到 FM24 底层职责的映射
   - `fm24_phase_save.h` / `fm24_phase_archive.h`：双阶段数据持久化读写
2. **赛中交互与阵型同步**
   - `fm24_phase_inmatch.h` / `fm24_phase_inmatch_native.h`：赛中单独拖动无球板、换人/红牌同步与更衣室状态保持
   - `fm24_phase_lineup.h` / `fm24_single_tactic_native.h`：首发同步与单套主战术槽位管理
3. **战术板、职责菜单与球队/球员指令**
   - `fm24_tactics_roles.h` / `fm24_tactics_roles_native.h`：79 个 FM27 职责弹窗、特征图标与演示动图切换
   - `fm24_team_instructions.h` / `fm24_team_instructions_modal.h` / `fm24_team_instructions_native.h`：有球 / 无球双阶段球队指令
   - `fm24_player_instructions_controls.h` / `fm24_player_instructions_native.h` / `fm24_player_instructions_visibility.h`：球员个人指令联动
4. **AI 教练双阵型与赛前简报**
   - `fm24_staff_formations.h` / `fm24_staff_profile_native.h` / `fm24_prematch_briefing_native.h` / `fm24_ai_tactics.h`：接入 FM27 教练原生有球/无球偏好，保留阵型家族规则兜底
5. **球员资料、球探、对比、训练与成长**
   - `fm24_overview_roles.h` / `fm24_role_views_native.h` / `fm24_phase_compare.h`：球员资料页、球探列表/悬浮卡、球员对比页的有球/无球职责展示
   - `fm24_training_roles.h` / `fm24_training_roles_native.h` / `fm24_planner_native.h` / `fm24_promises_native.h`：个人训练、加盟承诺与阵容规划
   - `fm24_progression*.h` & `fm24_progression_arm64.s`：训练成长路径与 ARM64 挂钩
6. **内置静态数据表（由脚本生成）**
   - `fm27_role_catalog_data.h`：79 个 FM27 职责表
   - `fm27_formation_data.h`：64 套 FM27 阵型定义
   - `fm27_staff_formations_data.h`：11,363 名 FM27 教练原生偏好表
   - `fm27_training_catalog_data.h` / `fm24_phase_calibration_data.h`：训练与校准常量表
