# 版本记录

## v0.1.2

修复 v0.1.1 的跨日冷回放回归。游戏日期推进后，首次打开没有缓存的战报，Mac 版可能完全丢失战术投影。现在两端在没有匹配历史时，仍会用生涯战术计算可识别阵容的站位。

两端新增跨进程回放历史。补丁将双方的站位、职责和临场调整单独保存为 `.fmr` 文件，重启游戏后可按回放时间恢复，最多保留 32 场，合计不超过 4 MiB。**仅对升级后新踢且能识别的比赛生效**，无法补录旧比赛，不改写原存档或 REC 文件。

Mac 版需识别到直播会话或已生效的临场调整。Windows 版使用生涯、球队、开场种子和场上阵容匹配，需有可核实的临场战术记录。历史缺失、被淘汰或阵容不匹配时，无法保证还原每次换人和换位。

Fixes a v0.1.1 regression on Mac that could disable all tactical projection when opening an uncached match report after advancing the in-game date. Both platforms now use career tactics for a recognized lineup when no matching history is available.

Both platforms now save tactical history in separate `.fmr` files. After restarting FM24, replays can restore both teams’ positions, roles and changes at the selected time. The cache holds up to 32 matches and 4 MiB in total. **Only identifiable matches played after upgrading are eligible.** Earlier matches cannot be reconstructed. Original saves and REC files are unchanged.

Mac requires a registered live session or an effective in-match edit. Windows matches the career, team, opening seed and players on the pitch and requires evidence from live match tactics. Missing or evicted history and mismatched lineups can prevent exact reconstruction of substitutions and positional swaps.

## v0.1.1

修复多次换人、换位后，赛后直接跳到进球片段可能与直播不一致的问题。补丁在同一游戏进程内保留最近 8 场可识别比赛的战术历史，按回放时间恢复双方无球站位和职责。退出游戏、缓存淘汰或无法识别比赛时，无法恢复这段历史。不会重建升级前的比赛，也不会改写比分或进球筛选。

Seeking directly to a goal after several substitutions or positional swaps could show a different passage of play. The patch restores both teams’ out-of-possession positions and roles at the selected time. It keeps up to eight identifiable matches in memory within the same game process. Restarting the game, cache eviction or an unmatched fixture makes that history unavailable. Matches played before the update cannot be reconstructed. Scores and the goal filter are unchanged.

## v0.1.0 · 首次社区测试

面向 Epic 版 FM24 24.4.2（2081827）的 Windows x64 和 Apple 芯片 Mac。两个平台各用独立的安装包，安装时从玩家本机的原版资源生成 47 份界面文件，另有 1 份图形配置。

- 职责弹窗提供 79 个动图和 26 组标准与高清特征图标，两端使用同一套素材。
- 加入有球和无球战术板、分阶段指令、职责选择和临场调整。玩家队没有有效手选记录时，在支持的位置按卡片默认职责执行。
- 使用 FM24 原生比赛行为模拟新职责。电脑球队的无球安排参考教练偏好和阵型配对。
- 接入球员资料、比较、规划、个人训练与成长。保存配套记录，备份时请同时保留。
- 增加安装校验、卸载和中文反馈模板。Windows 不接管旧测试 DLL 或自动迁入内部测试数据。Mac 在独立目录运行本地副本。

[下载方式](README.md) · [功能及限制](docs/features.md) · [需要复测的场景](docs/community-testing.md)
