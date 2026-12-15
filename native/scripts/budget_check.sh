#!/bin/bash
# "Hidden in tray" budget check (plan section 6). macOS for now.
#
#   native/scripts/budget_check.sh --data <userData folder> [--app <Shiba Track.app or binary>]
#                                  [--duration 60] [--warmup 10]
#                                  [--max-cpu 0.1] [--max-rss-mb 40]
#
# Copies --data into a temporary folder (the original is never opened), starts
# the app with --hidden on that copy, waits --warmup seconds for start-up work
# to settle, then samples RSS and CPU once a second for --duration seconds.
# Average CPU comes from the process's cputime over the window (ps %cpu is a
# decaying average and too coarse at this level); RSS is the largest sample.
# Fails if average CPU >= --max-cpu percent or peak RSS >= --max-rss-mb.
# The app is then asked to quit with SIGTERM (it exits through its normal quit
# path) and killed only if it has not exited after 10 s.
#
# Default --app: the packaged bundle from native/packaging/macos/package.sh.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
native="$(cd "$here/.." && pwd)"
lsregister=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister

app="$native/build/packaging/stage/Shiba Track.app"
data=""
duration=60
warmup=10
max_cpu=0.1
max_rss_mb=40
while [ $# -gt 0 ]; do
  case "$1" in
    --app) app="$2"; shift ;;
    --data) data="$2"; shift ;;
    --duration) duration="$2"; shift ;;
    --warmup) warmup="$2"; shift ;;
    --max-cpu) max_cpu="$2"; shift ;;
    --max-rss-mb) max_rss_mb="$2"; shift ;;
    -h|--help) sed -n '2,18p' "$0"; exit 0 ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done

fail() { echo "error: $*" >&2; exit 1; }
[ "$(uname)" = "Darwin" ] || fail "macOS only for now"
[ -n "$data" ] || fail "--data <userData folder> is required (a scratch copy, never the real folder)"
[ -d "$data" ] || fail "no such folder: $data"
real_data="$HOME/Library/Application Support/productivityhub"
if [ -d "$real_data" ] && [ "$(cd "$data" && pwd -P)" = "$(cd "$real_data" && pwd -P)" ]; then
  fail "refusing to use the real data folder"
fi

if [ -d "$app" ]; then
  bundle="$app"
  exe="$app/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$app/Contents/Info.plist")"
else
  bundle=""
  exe="$app"
fi
[ -x "$exe" ] || fail "app binary not found: $exe"

scratch="$(mktemp -d)"
cp -R "$data" "$scratch/userData"
log="$scratch/app.log"
pid=""

cleanup() {
  if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
    kill -TERM "$pid" 2>/dev/null || true
    for _ in $(seq 1 100); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
    kill -0 "$pid" 2>/dev/null && kill -KILL "$pid" 2>/dev/null || true
  fi
  # A bundle run directly may get registered; never leave it claiming shibatrack://.
  [ -n "$bundle" ] && "$lsregister" -u "$bundle" >/dev/null 2>&1 || true
  rm -rf "$scratch"
}
trap cleanup EXIT

# ps cputime ([[dd-]hh:]mm:ss.cc) -> seconds
cpu_seconds() {
  ps -o time= -p "$1" | awk '{
    t = $1; d = 0
    if (index(t, "-")) { split(t, a, "-"); d = a[1]; t = a[2] }
    n = split(t, p, ":"); s = 0
    for (i = 1; i <= n; i++) s = s * 60 + p[i]
    printf "%.3f", s + d * 86400
  }'
}

echo "app:      $exe"
echo "data:     copy of $data"
SHIBA_USER_DATA_DIR="$scratch/userData" SHIBA_HEARTBEAT_PORT=0 SHIBA_ALERTS_LOG_ONLY=1 \
  "$exe" --hidden -ApplePersistenceIgnoreState YES >"$log" 2>&1 &
pid=$!
echo "pid:      $pid (warm-up ${warmup}s, sampling ${duration}s)"

sleep "$warmup"
kill -0 "$pid" 2>/dev/null || { cat "$log"; fail "app exited during warm-up"; }

t0="$(date +%s)"
c0="$(cpu_seconds "$pid")"
rss_max=0
rss_sum=0
pcpu_max=0
n=0
end=$((t0 + duration))
while [ "$(date +%s)" -lt "$end" ]; do
  sleep 1
  kill -0 "$pid" 2>/dev/null || { cat "$log"; fail "app exited while sampling"; }
  read -r rss pcpu < <(ps -o rss=,%cpu= -p "$pid")
  rss_sum=$((rss_sum + rss))
  [ "$rss" -gt "$rss_max" ] && rss_max=$rss
  pcpu_max="$(awk -v a="$pcpu" -v b="$pcpu_max" 'BEGIN { print (a > b) ? a : b }')"
  n=$((n + 1))
done
t1="$(date +%s)"
c1="$(cpu_seconds "$pid")"

# Quit through the normal path and time it.
kill -TERM "$pid"
exited=0
for _ in $(seq 1 100); do
  if ! kill -0 "$pid" 2>/dev/null; then exited=1; break; fi
  sleep 0.1
done
status="exited cleanly on SIGTERM"
if [ "$exited" = 1 ]; then
  wait "$pid" 2>/dev/null && rc=0 || rc=$?
  status="exited on SIGTERM (exit code $rc)"
else
  kill -KILL "$pid" 2>/dev/null || true
  status="did NOT exit within 10 s of SIGTERM (killed)"
fi
pid=""

awk -v c0="$c0" -v c1="$c1" -v t0="$t0" -v t1="$t1" -v n="$n" -v rss_sum="$rss_sum" -v rss_max="$rss_max" \
    -v pcpu_max="$pcpu_max" -v max_cpu="$max_cpu" -v max_rss="$max_rss_mb" -v status="$status" -v exited="$exited" 'BEGIN {
  el = t1 - t0
  cpu = (c1 - c0) / el * 100
  printf "samples:  %d over %d s\n", n, el
  printf "cpu:      %.3f%% average (cputime +%.3f s), ps %%cpu peak %.1f%%  [budget < %s%%]\n", cpu, c1 - c0, pcpu_max, max_cpu
  printf "rss:      %.1f MB peak, %.1f MB average  [budget < %s MB]\n", rss_max / 1024, rss_sum / n / 1024, max_rss
  printf "quit:     %s\n", status
  ok = (cpu < max_cpu) && (rss_max / 1024 < max_rss) && exited
  print (ok ? "RESULT:   PASS" : "RESULT:   FAIL")
  exit ok ? 0 : 1
}'
