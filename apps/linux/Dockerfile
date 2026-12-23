# Ambiente de compilação: Ubuntu 22.04 (glibc 2.35), para rodar em sistemas de 2022 em diante e no Steam Deck
FROM docker.io/library/ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
  build-essential cmake ninja-build pkg-config squashfs-tools zstd fonts-dejavu-core file \
  libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev libibus-1.0-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libdrm-dev libgbm-dev \
  libgl1-mesa-dev libegl1-mesa-dev libgles2-mesa-dev libusb-1.0-0-dev && rm -rf /var/lib/apt/lists/*
COPY vendor/SDL3-3.4.22.tar.gz /tmp/
RUN cd /tmp && tar xf SDL3-3.4.22.tar.gz && cmake -S SDL3-3.4.22 -B b -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DCMAKE_INSTALL_PREFIX=/opt/sdl3 -DCMAKE_INSTALL_LIBDIR=lib \
  && cmake --build b && cmake --install b --strip && cp SDL3-3.4.22/LICENSE.txt /opt/sdl3/ && rm -rf b SDL3-3.4.22
