FROM fedora:44

ARG USERNAME=vscode
ARG USER_UID=1000
ARG USER_GID=1000

# ---------------------------------------------------------------------------
# Base development tools
# ---------------------------------------------------------------------------

RUN dnf -y update && \
    dnf -y install \
        gcc \
        gcc-c++ \
        gcc-g++ \
        gdb \
        git \
        make \
        ninja-build \
        cmake \
        meson \
        pkgconf-pkg-config \
        \
        boost-devel \
        \
        gtk4-devel \
        gstreamer1-devel \
        gstreamer1-plugins-base-devel \
        \
        gtest-devel \
        gmock-devel \
        \
        freetype-devel \
        harfbuzz-devel \
        \
        libX11-devel \
        libXrandr-devel \
        libXcursor-devel \
        libXi-devel \
        libXinerama-devel \
        \
        mesa-libGL-devel \
        mesa-libEGL-devel \
        \
        libjpeg-turbo-devel \
        \
        flac-devel \
        libogg-devel \
        libvorbis-devel \
        \
        systemd-devel \
        libudev-devel \
        \
        openssl-devel \
        \
        pkgconf \
        \
        sudo \
        which \
        file \
        tar \
        gzip \
        unzip \
        \
        openal-soft \
        openal-soft-devel \
        pulseaudio-libs \
        pulseaudio-utils \
        \
        bash-completion \
    && dnf clean all \
    && rm -rf /var/cache/dnf

# ---------------------------------------------------------------------------
# Create the VS Code development user
# ---------------------------------------------------------------------------

RUN groupadd --gid ${USER_GID} ${USERNAME} && \
    useradd \
        --uid ${USER_UID} \
        --gid ${USER_GID} \
        --create-home \
        --shell /bin/bash \
        ${USERNAME} && \
    echo "${USERNAME} ALL=(root) NOPASSWD:ALL" > /etc/sudoers.d/${USERNAME} && \
    chmod 0440 /etc/sudoers.d/${USERNAME}

ENV PKG_CONFIG_PATH="/usr/local/lib64/pkgconfig:/usr/local/lib/pkgconfig"

# ---------------------------------------------------------------------------
# Development environment
# ---------------------------------------------------------------------------

ENV PATH="/usr/local/bin:${PATH}"

WORKDIR /workspace

USER ${USERNAME}

CMD ["/bin/bash"]