#!/bin/zsh -f
set -eu
source "${0:A:h}/Files/common.zsh"
check_mac
[[ -f "$runtime/.fm24pro" && -f "$skin/.fm24pro" ]] || fail "请先双击「安装补丁.command」。"
trap release_lock EXIT
lock_root
game=$(<"$runtime/game-path")
channel=$(<"$runtime/store")
print -r -- "FM24Pro 0.1.2  ·  $channel"
verify_install "$runtime" "$skin" "$game"
[[ -x "$runtime/boot.zsh" ]] || fail "缺少启动文件，请重新安装。"
if [[ "${1:-}" == --verify ]]; then
    print "文件完整性通过。未启动游戏。"
    exit 0
fi
if /usr/bin/pgrep -x fm >/dev/null; then fail "FM24 已经在运行，请先保存并正常退出。"; fi
typeset client=''
case "$channel" in
    Steam)
        if ! /usr/bin/pgrep -ix 'steam_osx|steam' >/dev/null; then fail "请打开 Steam，登录拥有 FM24 的账号，再双击启动补丁版。"; fi
        ;;
    Epic)
        for exe in "$HOME/.local/bin/legendary" /opt/homebrew/bin/legendary /usr/local/bin/legendary "$HOME/Applications/legendary" /Applications/legendary; do
            if [[ -f "$exe" && -x "$exe" ]]; then client=$exe; break; fi
        done
        if [[ -z "$client" ]]; then
            print "Epic 需要你自己的 Legendary。请先按 README 登录并让它识别游戏，再把 legendary 可执行文件拖入这里，按回车。"
            IFS= read -r candidate || fail "未找到 Legendary。"
            candidate=${candidate% }
            client=${(Q)candidate}
            [[ -f "$client" && -x "$client" ]] || fail "未找到 Legendary 可执行文件。"
        fi
        ;;
    *) fail "商店信息无效，请重新安装补丁。" ;;
esac
export FMPRO_START_LOG=$(/usr/bin/mktemp "$root/.startup.XXXXXXXX")
cleanup_start() { /bin/rm -f -- "$FMPRO_START_LOG"; release_lock; }
trap cleanup_start EXIT
print "正在启动并检查功能，请在确认加载后再打开测试存档。"
if [[ "$channel" == Steam ]]; then
    "$runtime/boot.zsh" || fail "启动失败，请确认 Steam 已登录，游戏可从客户端正常运行。"
else
    # Legendary parses the wrapper with POSIX shlex. Do not print or persist its arguments.
    wrapper=${(qq)runtime}/boot.zsh
    PATH="/opt/homebrew/bin:/usr/local/bin:$PATH" "$client" launch da2038ef19e94554898056d79168b3f8 \
        --override-exe "$app/Contents/MacOS/fm" --wrapper "$wrapper" >/dev/null 2>&1 || fail "Epic 启动失败。请检查 Legendary 登录和 Mac 版游戏导入状态。"
fi
markers=('FM24 right tactics drag loaded' 'FM24 tactics roles loaded' 'FM24 dual phase engine loaded' 'match tactics drafts loaded' 'FM24 individual training roles loaded' 'FM24 progression loaded')
for i in {1..45}; do
    if /usr/bin/grep -Fq '[FMPro] match tactics drafts loaded' "$FMPRO_START_LOG"; then break; fi
    /bin/sleep 1
done
missing=0
for msg in "${markers[@]}"; do
    if ! /usr/bin/grep -Fq "[FMPro] $msg" "$FMPRO_START_LOG"; then
        print -ru2 -- "未确认  $msg"
        missing=1
    fi
done
(( missing == 0 )) || fail "未确认全部功能已加载。请勿覆盖存档。若商店重新打开了原版，请退出后在 Issues 反馈。"
print "双阵型引擎、战术、训练和成长模块已加载。请在游戏内确认正在使用 FM24Pro 0.1.2 皮肤。"
