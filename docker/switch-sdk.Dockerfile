# Horizon homebrew SDK: devkitA64 + libnx + Mesa/SDL2 portlibs.
# Pin the base tag; do not COPY ROMs or RecompiledFuncs into the image.
# CODEGEN_POLICY=host-only: scripts/switch-sh bind-mounts JFG_PC_RECOMP.
FROM devkitpro/devkita64:20260219

ENV DEBIAN_FRONTEND=noninteractive \
    DEVKITPRO=/opt/devkitpro \
    JFGNX_IN_CONTAINER=1 \
    JFGNX_SWITCH_SDK=1

ENV PATH="${DEVKITPRO}/tools/bin:${DEVKITPRO}/devkitA64/bin:${DEVKITPRO}/portlibs/switch/bin:${PATH}"

# Host cmake/ninja drive Switch.cmake; portlibs supply SDL2 + Mesa/EGL/GL.
RUN apt-get update && apt-get install -y --no-install-recommends \
        cmake \
        ninja-build \
        pkg-config \
        ca-certificates \
        file \
    && rm -rf /var/lib/apt/lists/*

RUN dkp-pacman -Syu --noconfirm \
    && dkp-pacman -S --noconfirm --needed \
        switch-sdl2 \
        switch-mesa \
        switch-glad \
        switch-cmake \
        switch-pkg-config \
    && printf 'y\ny\n' | dkp-pacman -Scc

COPY switch-sdk-entrypoint.sh /usr/local/bin/jfgnx-switch-entrypoint.sh
RUN chmod +x /usr/local/bin/jfgnx-switch-entrypoint.sh \
    && printf '%s\n' '. /opt/devkitpro/switchvars.sh' > /etc/profile.d/devkit-jfgnx.sh \
    && printf '\n%s\n' '. /opt/devkitpro/switchvars.sh' >> /etc/bash.bashrc

WORKDIR /work
ENTRYPOINT ["/usr/local/bin/jfgnx-switch-entrypoint.sh"]
CMD ["bash"]
