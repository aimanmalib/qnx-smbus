#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Plays video/steps.txt for the terminal take. Each command line is typed after a "qnx-target$"
# prompt and then runs, unchanged, on the QNX target over SSH (one connection per line), in
# $DEMO_DIR with the built tools on PATH. "@mark NAME" appends the take time to $MARKS.
# PART=host plays only the lines after "@host" instead: each runs here, in the repository, after a
# "host" prompt (the host clip; nothing in it reaches the target).
#   SSH_CONFIG=cfg [TARGET=qnx-target] [DEMO_DIR=qnx-smbus/src] bash video/play.sh video/steps.txt
#   PART=host bash video/play.sh video/steps.txt
set -u
steps=${1:?usage: play.sh STEPS}
part=${PART:-target}
repo=$(cd "$(dirname "$0")/.." && pwd)
[ "$part" = host ] || cfg=${SSH_CONFIG:?set SSH_CONFIG to an ssh config that defines the target}
target=${TARGET:-qnx-target}
dir=${DEMO_DIR:-qnx-smbus/src}
delay=${TYPE_DELAY:-0.03}
marks=${MARKS:-/dev/null}
start=$(date +%s.%N)
path='$PWD/build/qnx:/usr/bin:/bin:/usr/sbin:/sbin:/proc/boot:/system/bin'

prompt() {
  if [ "$part" = host ]; then printf '\033[38;2;139;152;165mhost\033[0m:\033[38;2;122;136;150m~/qnx-smbus\033[0m$ '
  else printf '\033[38;2;227;155;91mqnx-target\033[0m:\033[38;2;122;136;150m~/qnx-smbus\033[0m$ '; fi
}
typed() {
  local s=$1 i
  for ((i = 0; i < ${#s}; i++)); do printf '%s' "${s:i:1}"; sleep "$delay"; done
  printf '\n'
}

on=$([ "$part" = host ] && echo 0 || echo 1)
while IFS= read -r line || [ -n "$line" ]; do
  case $line in
    '' | '#'*) continue ;;
    '@host') [ "$part" = host ] && on=1 || break; continue ;;
  esac
  [ "$on" = 1 ] || continue
  case $line in
    '@pause '*) sleep "${line#@pause }" ;;
    '@mark '*) echo "${line#@mark } $(echo "$(date +%s.%N) - $start" | bc)" >> "$marks" ;;
    '@note '*) printf '\033[38;2;122;136;150m# %s\033[0m\n' "${line#@note }"; sleep 1.5 ;;
    *)
      prompt; sleep 0.5; typed "$line"
      if [ "$part" = host ]; then (cd "$repo" && bash -c "$line") < /dev/null 2>&1
      # braces: a trailing "&" sends only the typed command to the background, so SSH returns
      else ssh -n -F "$cfg" "$target" "cd $dir && PATH=$path && export PATH && { $line
}" 2>&1; fi
      rc=$?
      [ "$rc" = 0 ] && c='124;196;154' || c='224;122;108'
      printf '\033[38;2;%sm[exit %s]\033[0m\n\n' "$c" "$rc"
      sleep 1.4 ;;
  esac
done < "$steps"
prompt; sleep 1.5
