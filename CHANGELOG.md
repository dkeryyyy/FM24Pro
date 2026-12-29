# 版本记录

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
