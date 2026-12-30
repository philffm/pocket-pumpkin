#!/bin/sh
# Runs a command in the build container, with the repository at /repo and the build trees at /work.
#   sh tools/docker/run.sh [command ...]        (no command: a shell)
set -eu
repo=$(cd "$(dirname "$0")/../.." && pwd)
docker image inspect pumpkin-build >/dev/null 2>&1 || docker build -t pumpkin-build "$repo/tools/docker"
tty=; [ -t 0 ] && tty=-t
exec docker run --rm -i $tty -v "$repo:/repo" -v pumpkin-work:/work pumpkin-build "${@:-bash}"
