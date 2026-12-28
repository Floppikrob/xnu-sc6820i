#!/bin/bash
# commit message in $1: push, start the build in two queues, keep the one that gets a machine first, wait for its kernel, download it
cd "$(dirname "$0")/repo" || exit 1; R="-R ${GH_REPO:?set GH_REPO to your fork, for example name/xnu-sc6820i}"
git add -A && git commit -q -m "$1"
git -c credential.helper= -c credential.helper='!gh auth git-credential' push -q || exit 1
job() { gh run view $1 $R --json jobs -q '.jobs[]|select(.name=="build")|.status+" "+(.conclusion//"")'; }
A=$(gh workflow run build.yml $R -f runner=macos-15 | grep -oE '[0-9]+$'); B=$(gh workflow run build.yml $R -f runner=macos-15-intel | grep -oE '[0-9]+$')
[ -n "$A" ] && [ -n "$B" ] || { echo "not started: '$A' '$B'"; exit 1; }
echo "waiting: M1 $A, Intel $B"; ID=; T=$SECONDS
while [ -z "$ID" ] && [ $((SECONDS - T)) -lt 1500 ]; do
  case "$(job $A)" in in_progress*|completed*) ID=$A; O=$B;; *) case "$(job $B)" in in_progress*|completed*) ID=$B; O=$A;; esac;; esac
  [ -z "$ID" ] && sleep 4
done
# Intel came first: M1 needs only a third of the time, so it gets 40 s more to appear while Intel is already working
[ "$ID" = "$B" ] && for i in $(seq 1 10); do case "$(job $A)" in in_progress*|completed*) ID=$A; O=$B; break;; esac; sleep 4; done
[ -n "$ID" ] || { echo "no machine"; gh run cancel $A $R; gh run cancel $B $R; exit 1; }
gh run cancel $O $R > /dev/null 2>&1; echo "run $ID"; echo "machine after $((SECONDS - T)) s"
for i in $(seq 1 240); do S=$(job $ID); case "$S" in completed*) break;; esac; sleep 4; done
echo "$S"; echo "kernel after $((SECONDS - T)) s"; mkdir -p ../logs/$ID/build-log; gh run download $ID $R -n build-log -D ../logs/$ID/build-log; find ../logs/$ID -type f | head
sed "s#.*/xnu-src/##" ../logs/$ID/build-log/build.log | grep -E 'error:|fatal:|\*\*\*|Undefined symbols' | sort | uniq -c | head -60
