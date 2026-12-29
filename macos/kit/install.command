#!/bin/zsh -f
set -eu
kit=${0:A:h}/Files
source "$kit/common.zsh"
check_mac
check_files "$kit"
print -r -- "FM24Pro 0.1.1   •   安装功能补丁"
previous_version_notice
probe=0
if [[ "${1:-}" == --check ]]; then probe=1; shift; fi
typeset -aU found libraries
typeset game='' channel='' REPLY=''
add_game() {
    local folder=$1
    if [[ -f "$folder/fm.app/Contents/MacOS/fm" && -f "$folder/data/game/panels.fmf" ]]; then
        found+=("$folder:A")
    fi
    return 0
}
if (( $# )); then
    game=$1
else
    steam="$HOME/Library/Application Support/Steam"
    libraries=("$steam")
    for config in "$steam/steamapps/libraryfolders.vdf" "$steam/config/libraryfolders.vdf"; do
        if [[ -r "$config" ]]; then
            while IFS= read -r lib; do
                if [[ "$lib" == /* ]]; then libraries+=("$lib"); fi
            done < <(/usr/bin/awk -F '"' '$2=="path" {print $4}' "$config")
        fi
    done
    for library in "${libraries[@]}"; do
        manifest="$library/steamapps/appmanifest_2252570.acf"
        if [[ -r "$manifest" ]]; then
            directory=$(/usr/bin/awk -F '"' '$2=="installdir"{print $4; exit}' "$manifest")
            if [[ -n "$directory" && "$directory" != */* ]]; then add_game "$library/steamapps/common/$directory"; fi
        fi
        add_game "$library/steamapps/common/Football Manager 2024"
    done
    for base in "$HOME/Games" "$HOME/Games/Epic Games" "$HOME/Applications" "/Users/Shared/Epic Games" "/Users/Shared" "/Applications/Epic Games" "/Applications"; do
        for folder in FootballManager24 FootballManager2024 'Football Manager 2024'; do
            add_game "$base/$folder"
        done
    done
    if (( $#found == 1 )); then
        game=$found[1]
    elif (( $#found > 1 )); then
        print "找到多个安装，请输入序号。"
        for ((i=1;i<=$#found;i++)); do print -r -- "$i) $found[i]"; done
        read -r selected || fail "已取消。"
        [[ "$selected" == <-> && "$selected" -gt 0 && "$selected" -le $#found ]] || fail "序号无效。"
        game=$found[$selected]
    else
        read_folder; game=$REPLY
    fi
fi
[[ -d "$game" ]] || fail "未找到此目录，请将游戏文件夹拖入终端。"
game=$game:A
if [[ "$game:t" == fm.app ]]; then game=$game:h; fi
[[ -f "$game/fm.app/Contents/MacOS/fm" && -d "$game/data/game" ]] || fail "目录里需要同时包含 fm.app 和 data。"
[[ "$game" != "$root"/* && ! -e "$game/.fm24pro" && ! -L "$game/data" && ! -L "$game/fm.app" ]] || fail "请选择商店安装的原版游戏目录。"
[[ "$game" != *$'\n'* && "$game" != *:* && "$root" != *:* && "$root" != *$'\n'* ]] || fail "路径中含有换行或冒号，请更换目录。"
if [[ "$game" == */steamapps/common/* || -f "$game/steam.txt" ]]; then
    channel=Steam
elif [[ -f "$game/epic.txt" || -d "$game/.egstore" ]]; then
    channel=Epic
else
    print "选择你安装游戏的商店。输入 1 选择 Steam 或输入 2 选择 Epic。"
    read -r choice || fail "已取消。"
    case $choice in
        1) channel=Steam ;;
        2) channel=Epic ;;
        *) fail "已取消。" ;;
    esac
fi
print -r -- "$channel  ·  $game"
if [[ "$channel" == Steam ]]; then
    print "Steam 为实验支持，需使用已登录且拥有游戏的 Steam 客户端。"
else
    print "Epic 启动需自行配置已登录且识别此 Mac 版游戏的 Legendary。"
fi
/usr/bin/codesign --verify --strict "$game/fm.app" || fail "原版游戏签名未通过，请在商店验证游戏文件。"
if (( probe )); then
    "$kit/fmcheck" probe "$game" "$kit" - -
    print "原版构建和游戏面板兼容，未安装或启动游戏。"
    exit 0
fi
trap release_lock EXIT
lock_root
stage=$(/usr/bin/mktemp -d "$root/.install.XXXXXXXX")
next="$stage/Runtime"
new_skin="$stage/fm24pro_011"
/bin/mkdir "$next"
"$kit/fmcheck" build "$game" "$kit" "$new_skin" -
print "正在准备独立的运行副本，原版目录保持不变。"
/usr/bin/ditto "$game/fm.app" "$next/fm.app"
[[ ! -L "$next/fm.app/Contents" && ! -L "$next/fm.app/Contents/MacOS" && ! -L "$next/fm.app/Contents/MacOS/fm" && ! -L "$next/fm.app/Contents/_CodeSignature" && ! -L "$next/fm.app/Contents/_CodeSignature/CodeResources" && ! "$next/fm.app/Contents/MacOS/fm" -ef "$game/fm.app/Contents/MacOS/fm" ]] || fail "无法隔离游戏副本。"
/usr/bin/codesign --force --sign - --timestamp=none --options runtime --entitlements "$kit/runtime.plist" "$next/fm.app" || fail "无法签名独立副本，原版未修改。"
/bin/ln -s "$game/data" "$next/data"
if [[ "$channel" == Epic ]]; then
    : > "$next/epic.txt"
elif [[ -f "$game/steam.txt" ]]; then
    /bin/cp "$game/steam.txt" "$next/steam.txt"
fi
/bin/cp "$kit"/{fmcheck,ui.delta,phase.dylib,boot.zsh} "$next/"
print -r -- "$game" > "$next/game-path"
print -r -- "$channel" > "$next/store"
print -r -- "$tag" > "$next/.fm24pro"
print -r -- "$tag" > "$new_skin/.fm24pro"
verify_install "$next" "$new_skin" "$game"
/bin/mkdir -p "$data_dir/skins" "$data_dir/games" "$data_dir/tactics"
trap '' INT TERM HUP
archive_current || fail "无法保留上一次安装，已停止。"
if ! /bin/mv "$next" "$runtime" || ! /bin/mv "$new_skin" "$skin"; then
    if [[ -e "$runtime" ]]; then /bin/mv "$runtime" "$stage/Runtime"; fi
    if [[ -n "$previous" ]]; then
        if [[ -e "$previous/Runtime" ]]; then /bin/mv "$previous/Runtime" "$runtime"; fi
        if [[ -e "$previous/fm24pro_011" ]]; then /bin/mv "$previous/fm24pro_011" "$skin"; fi
    fi
    fail "未能完成安装。请检查空间及权限。"
fi
print "安装成功。请保留解压后的文件夹，双击「启动补丁版.command」。"
print "首次进入游戏请在偏好设置中选择 FM24Pro 0.1.1 并重新加载皮肤。"
print -r -- "存档副本目录  $data_dir/games"
if [[ -n "$previous" ]]; then print -r -- "旧版已停用并保留在  $previous"; fi
