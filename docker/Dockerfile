FROM debian:trixie

RUN dpkg --add-architecture arm64 && \
    apt-get update && \
    apt-get install -y --no-install-recommends \
        crossbuild-essential-arm64 \
        cmake \
        make \
        python3 \
        aidl \
        pkg-config \
        libasound2-dev:arm64 \
        libjson-c-dev:arm64 && \
    rm -rf /var/lib/apt/lists/*

WORKDIR /src
