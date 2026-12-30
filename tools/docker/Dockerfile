# The build tools for Pocket Pumpkin, arm64. Sources and build trees are not in the image: they live in the volume
# "pumpkin-work", mounted at /work. See tools/docker/README.md.
FROM ubuntu:24.04
RUN apt-get update -q && DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends \
    ca-certificates curl git patch make file unzip xz-utils zstd pkg-config python3 python3-pil \
    gcc-9 g++-9 libc6-dev libsdl2-dev \
    gcc-9-arm-linux-gnueabihf g++-9-arm-linux-gnueabihf libc6-dev-armhf-cross \
 && ln -s /usr/bin/gcc-9 /usr/local/bin/gcc && ln -s /usr/bin/g++-9 /usr/local/bin/g++ \
 && ln -s /usr/bin/gcc-9 /usr/local/bin/cc \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /work
