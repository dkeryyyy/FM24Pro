# FM24Pro 0.1.2  ·  macOS 13+  ·  arm64
set -euo pipefail
umask 077
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
fail() { print -ru2 -- "FM24Pro · $*"; exit 1; }
[[ -n "$HOME" && "$HOME" == /* && "$HOME" != / ]] || fail "没有找到用户主目录。"
root="$HOME/Library/Application Support/FM24Pro/0.1.2"
runtime="$root/Runtime"
data_dir="$root/User Data"
skin="$data_dir/skins/fm24pro_012"
app="$runtime/fm.app"
tag=FM24Pro-0.1.2
previous_version_notice() {
    local version old
    for version in 0.1.1 0.1.0; do
        old="$root:h/$version"
        if [[ -d "$old/Runtime" || -d "$old/User Data/skins/fm24pro_${version//./}" ]]; then
            print "已保留 $version 的独立目录。停用旧版请使用旧包的「卸载补丁.command」。"
            print "使用旧档时，请将测试档和同名 .fmpro-* 文件一起复制到新版 User Data/games。"
        fi
    done
}
check_mac() {
    local system=$(/usr/bin/sw_vers -productVersion)
    [[ $(/usr/bin/uname -m) == arm64 && ${system%%.*} -ge 13 ]] || fail "需要 Apple 芯片 Mac 和 macOS 13 或更高版本。请以原生模式打开终端。"
}
no_link() {
    local f
    for f in "$root:h" "$root" "$runtime" "$data_dir" "$data_dir/skins" "$skin"; do
        [[ ! -L "$f" ]] || fail "发现重定向目录，未作改动  $f"
    done
}
check_managed() {
    no_link
    local f
    for f in "$runtime" "$skin"; do
        if [[ -e "$f" ]]; then
            [[ -d "$f" && -f "$f/.fm24pro" && ! -L "$f/.fm24pro" && "$(<"$f/.fm24pro")" == "$tag" ]] || fail "存在同名的其他目录，已保留  $f"
        fi
    done
    if [[ -f "$app/Contents/MacOS/fm" ]] && /usr/sbin/lsof -t "$app/Contents/MacOS/fm" >/dev/null 2>&1; then
        fail "补丁版 FM24 正在运行，请保存并退出后再操作。"
    fi
}
typeset lockfd
stage=''
release_lock() {
    if [[ -n "$stage" && "$stage" == "$root"/.install.* && -d "$stage" ]]; then /bin/rm -rf -- "$stage"; fi
}
lock_root() {
    no_link
    /bin/mkdir -p "$root"
    zmodload zsh/system || fail "需要 macOS 自带的 zsh/system。"
    [[ ! -L "$root/.operation" ]] || fail "无法使用当前安装目录。"
    : >> "$root/.operation"
    zsystem flock -t 0 -f lockfd "$root/.operation" || fail "另一个补丁操作还在运行，请稍后再试。"
    trap 'exit 1' INT HUP TERM
    check_managed
}
# Finder may paste a shell-quoted path with spaces. Remove the quoting without evaluating it.
read_folder() {
    local pasted=''
    print -r -- "请将游戏的 fm.app 或同时含有 fm.app 和 data 的文件夹拖到这里，再按回车。"
    IFS= read -r pasted || fail "已取消。"
    pasted=${pasted% }
    [[ -n "$pasted" ]] || fail "已取消。"
    if [[ ! -e "$pasted" ]]; then pasted=${(Q)pasted}; fi
    REPLY=$pasted
}
check_files() {
    local folder=$1
    [[ -x "$folder/fmcheck" && -r "$folder/phase.dylib" && -r "$folder/ui.delta" ]] || fail "补丁文件不全，请完整解压 ZIP。"
    /usr/bin/codesign --verify --strict "$folder/fmcheck" "$folder/phase.dylib" || fail "补丁文件签名校验失败。"
}
verify_install() {
    local folder=$1 ui=$2 source_game=$3
    check_files "$folder"
    [[ -L "$folder/data" && "$folder/data" -ef "$source_game/data" ]] || fail "找不到原有游戏资源，请重新安装补丁。"
    "$folder/fmcheck" verify "$source_game" "$folder" "$ui" "$folder/fm.app" || fail "请重新安装同版完整补丁。"
    /usr/bin/codesign --verify --strict "$folder/fm.app" || fail "游戏副本校验失败，请重新安装补丁。"
}
archive_current() {
    previous=''
    if [[ -e "$runtime" || -e "$skin" ]]; then
        previous=$(/usr/bin/mktemp -d "$root/已停用-$(/bin/date +%Y%m%d-%H%M%S)-XXXXXXXX")
        if [[ -e "$runtime" ]]; then /bin/mv "$runtime" "$previous/Runtime" || return 1; fi
        if [[ -e "$skin" ]] && ! /bin/mv "$skin" "$previous/fm24pro_012"; then
            if [[ -e "$previous/Runtime" ]]; then /bin/mv "$previous/Runtime" "$runtime"; fi
            return 1
        fi
    fi
}
