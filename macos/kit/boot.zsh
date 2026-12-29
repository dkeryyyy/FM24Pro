#!/bin/zsh -f
set -euo pipefail
umask 077
runtime=${0:A:h}
app="$runtime/fm.app"
store=$(<"$runtime/store")
typeset -a extra
extra=()
case "$store" in
    Epic)
        [[ "${1:-}" == "$app/Contents/MacOS/fm" ]] || exit 2
        shift
        ;;
    Steam)
        (( $# == 0 )) || exit 2
        extra=(--env SteamAppId=2252570 --env SteamGameId=2252570)
        ;;
    *) exit 2 ;;
esac
[[ -n "${FMPRO_START_LOG:-}" && "$FMPRO_START_LOG" == "$runtime:h"/.startup.* && -f "$FMPRO_START_LOG" && ! -L "$FMPRO_START_LOG" ]] || exit 2
if /usr/bin/pgrep -x fm >/dev/null; then exit 3; fi
cd "$runtime"
exec /usr/bin/open -n --env "DYLD_INSERT_LIBRARIES=$runtime/phase.dylib" "${extra[@]}" \
    --env "FMPRO_REPLAY_DIR=$runtime:h/User Data/fmpro-replay-history" \
    --stdout /dev/null --stderr "$FMPRO_START_LOG" -a "$app" --args "$@" "--user_data_location=$runtime:h/User Data"
