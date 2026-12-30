# Build container

    sh tools/docker/run.sh              # a shell: the repository at /repo, the build trees at /work
    docker build -t pumpkin-build tools/docker     # after a change of the Dockerfile

`/work` is the Docker volume `pumpkin-work`: a case-sensitive Linux filesystem, which PumpkinOS needs. Nothing in it
is the only copy of anything. The steps themselves are in [docs/BUILDING.md](../../docs/BUILDING.md).

So far the image holds the compilers (GCC 9, native and armhf). Building against the Kindle's glibc 2.20 is not set
up yet.
