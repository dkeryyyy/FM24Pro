# 从源码构建与验证

只想玩游戏可直接看 [玩家安装说明](../README.md)。下文所有命令都从仓库根目录执行。建议使用单独工作副本，不在原版游戏目录编译。构建脚本会读取本地游戏资料，产物与测试目录不应提交到仓库。

## 从哪里改

| 入口 | 用途 |
| --- | --- |
| `macos/source/host/fm24/` | Mac 原生接入、双阶段比赛、战术、存档关联与训练。先读 `fm24_phase_drag.c`、`fm24_phase_engine.h` 和 `fm24_tactics_roles.h` |
| `macos/source/fmpro/`、`scripts/`、`tools/` | 职责目录、资源读取、原版界面生成和角色表生成器。`macos/kit/delta.py` 是两个平台生成皮肤的公共入口。动图与图标位于 `assets/roles/graphics/` |
| `macos/kit/` | 检查原版、生成面板差异、编译签名、制作 ZIP、启动与回退 |
| `windows/win-hook-proto/` | Windows 入口、`fm24pro_bridge.c`、`fm24pro_full_port.c`、系统接口转发和编译脚本 |
| `windows/src/`、`windows/win-full-port/`、`windows/win-ui-logic/` | 移植的比赛计算、兼容层、球员资料和训练、界面逻辑。桥接代码直接引用 `src` 下部分头文件，另一些文件通过编译器搜索路径优先使用 `win-full-port`。改同名文件前先检查实际引用 |
| `windows/installer/` | Windows 安装器、47 份界面的本地重建、平台差异和玩家包清单 |
| `tests/`、`macos/source/tests/` | 通用校验入口和 Mac 端 C 测试。当前目录保留平台拆分，行为变更应核对另一端 |

职责弹窗的动图、图标布局以及素材测试见 [职责素材说明](role-assets.md)。

## 环境

本次在 Apple 芯片 Mac、macOS 26.6、Apple 命令行开发工具、Python 3.9.6 和 Python zstandard 0.25.0 下构建。Windows 包使用 Zig 0.14.1 交叉编译。这里没有在 Windows 主机原生编译整包的脚本。不要使用 `python -O`，构建流程使用断言进行校验。

```sh
python3 -m venv .venv
. .venv/bin/activate
python3 -m pip install zstandard==0.25.0
python3 tests/check_catalog.py
python3 tests/check_role_visuals.py
bash tests/mac.sh
```

第一项从职责 JSON 重新生成临时头文件并比较四份使用中的表。第二项检查素材与路径。最后一项在临时目录编译并运行 15 个 C 测试，无需启动游戏。部分原生接入在测试宿主中预期跳过，不能由此推断游戏内效果。阵型、训练、校准和教练偏好等使用仓库内现成的表，仓库不含原始数据库或全部历史提取工具。构建不需要 FM27。

### Mac 玩家 ZIP

将 `ORIG` 换成自己安装的、同时包含 `fm.app` 和 `data` 的 Epic 版 FM24 根目录。两个构建脚本首次会获取 Zstandard 1.5.7 源码并核验 SHA-256。离线时可预先将同一归档放入 `macos/build/zstd.tgz` 和 `windows/build/zstd.tgz`。

```sh
export ORIG="/path/to/FootballManager24"
bash macos/kit/rebuild.sh
bash macos/kit/retest.sh
```

输出在 `macos/artifacts/`。构建时对比两次生成的界面。第二条脚本使用 APFS 文件克隆，原版和测试目录要在支持克隆的同一卷。它会在 `macos/tests/` 创建完整游戏副本和测试用户，检查安装、损坏处理、重装、模拟启动、卸载和存档保留。商店启动由模拟客户端验证。使用干净工作副本复测，以免复用旧测试目录。确认不再需要时，只清理本次新建的 `macos/tests/` 和 `macos/build/`，不要混淆 `macos/source/tests/`。

### Windows 玩家 ZIP

准备与目标 Epic 构建一致的 `panels.fmf` 和 `skins.fmf` 所在目录。脚本会核对两者的完整摘要。请保留整个源码目录，Windows 界面生成也使用 Mac 目录中的 Python 工具。

```sh
export ZIG="/path/to/zig"
export FM24_DATA="/path/to/FootballManager24/data/game"
bash windows/build-package.sh
```

输出在 `windows/artifacts/`。Windows 核心会写入 UTC 构建标识，安装器还会嵌入对应的 DLL 校验值。重复构建的 ZIP 摘要可能不同。测试、发布和卸载均使用同一个完整构建，不要混用文件。

### Windows 离线回归

在 Mac 上运行两个合成比赛测试。第一项使用 Epic 桥接入口，覆盖五人换人后的进球直跳、顺播、倒回、AI 先进入回放、无球队数据库链接、未命中历史时的只读回退、损坏的 .fmr 文件、32 场和 4 MiB 上限以及并发重置。第二项验证纯数值版本链、淘汰和待生效换人。两者都无需启动游戏。

```sh
set -e
out=$(mktemp -d)
for src in windows/tests/test_phase_*.c; do
  bin="$out/$(basename "$src" .c)"
  for mode in address,undefined thread leaks; do
    set -- -std=c11 -O1 -g -UNDEBUG -pthread -Wall -Wextra -Werror -Wno-unused-function
    if [ "$mode" = leaks ]; then
      clang "$@" "$src" -o "$bin"
      leaks --atExit -- "$bin"
    else
      clang "$@" -fsanitize="$mode" -fno-sanitize-recover=all "$src" -o "$bin"
      "$bin"
      if [ "$(basename "$src")" = test_phase_sync.c ]; then
        history=$(mktemp -d "$out/replay.XXXXXXXX")
        "$bin" --write "$history"
        "$bin" --read "$history"
      fi
    fi
  done
done
```

`--write` 模拟一场有五次换人和换位的比赛，在退出时写出历史。`--read` 从另一个进程直接跳到末球，再倒回并核对双方职责。两端的 .fmr 文件仅供各自平台使用。Windows 通过生涯、球队和开场种子识别比赛，校验场上阵容，有对手数据库链接时再比对对方球队。只有核对过临场战术界面的阵容或有已生效临场调整的比赛才会写入。遇到未缓存的其他比赛，使用初始生涯战术，不确认正在进行的比赛中的换人。

### Windows 安装回归

在 Windows 11 测试机上完全退出 FM。从原版**复制** `fm.exe` 和 `data/game/` 下的两个原版资源包到全新的测试目录，保持相对结构。另建空白测试用户目录，在 `games` 和其他皮肤目录放入用于比对的假文件。将玩家 ZIP 完整解压到第三个目录。可以从 PowerShell 用下列入口验证。务必将两个示例路径换成测试副本。

```powershell
$gameCopy = 'D:\QA\游戏 Game'
$userCopy = 'D:\QA\用户 User'
$arguments = @('--install', ('"' + $gameCopy + '"'), ('"' + $userCopy + '"'))
$process = Start-Process -FilePath '.\FM24Pro.exe' -ArgumentList $arguments -Wait -PassThru
$process.ExitCode
```

检查返回值 0、两份 DLL、48 份 XML、79 个 JSB、52 个 PNG 及原有假文件。再次安装应通过。将 `--install` 改为 `--uninstall` 再执行，确认补丁文件移除且其他文件完整。独立测试同名 DLL 冲突、改动过的 XML、错误原版和损坏的包。命令行与图形入口共用 `change()`。这组检查不覆盖文件选择窗口、商店启动或游戏内表现。

## 两包合并校验

把两个 ZIP 放入一个空目录，合并两个 `artifacts/SHA256SUMS` 为该目录的 `SHA256SUMS`。运行以下命令，检查摘要、ZIP 成员、权限、处理器架构、文档、许可及 180 个 Windows 转发项。

```sh
python3 tests/check_packages.py "/path/to/both-packages"
```

需要实际游戏的步骤见 [社区测试](community-testing.md)。提交前排除游戏副本、本机生成的 XML、凭据、测试档、日志及编译输出。并请核对 [第三方来源](../THIRD_PARTY_NOTICES.md)。
