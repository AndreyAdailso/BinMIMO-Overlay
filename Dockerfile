FROM ubuntu:22.04

ENV DEBIAN_FRONTEND=noninteractive
ENV PYTHONUNBUFFERED=1

RUN apt-get update && apt-get install -y \
    build-essential \
    g++ \
    cmake \
    ninja-build \
    pkg-config \
    python3 \
    python3-pip \
    python3-numpy \
    python3-matplotlib \
    libgsl-dev \
    libsqlite3-dev \
    libxml2-dev \
    ca-certificates \
    git \
    nano \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace

CMD ["bash"]
