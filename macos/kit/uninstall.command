#!/bin/zsh -f
set -eu
source "${0:A:h}/Files/common.zsh"
previous_version_notice
if [[ ! -e "$runtime" && ! -e "$skin" ]]; then print "没有已安装的 FM24Pro 0.1.1。"; exit 0; fi
trap release_lock EXIT
lock_root
print "将移出运行副本和功能皮肤。存档、战术和原版游戏都会保留。"
print "输入 Y 后按回车确认卸载，直接回车取消。"
IFS= read -r choice || exit 0
[[ "$choice" == [Yy] ]] || exit 0
trap '' INT TERM HUP
archive_current || fail "移出失败，请检查权限。"
print "卸载完成。请从商店启动原版并选择默认皮肤。"
print -r -- "数据保留在  $data_dir"
print -r -- "确认无需回退后可自行删除停用副本  $previous"
