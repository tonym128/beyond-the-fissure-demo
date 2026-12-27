FROM debian:bookworm-slim
RUN dpkg --add-architecture i386 && apt-get update && apt-get install -y --no-install-recommends make libc6:i386 && rm -rf /var/lib/apt/lists/*
