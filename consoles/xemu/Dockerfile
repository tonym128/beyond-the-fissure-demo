# xemu on a screen that is not there. xemu itself, the BIOS and the disk come from .dev/consoles/xemu.
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends xvfb xdotool ffmpeg python3-numpy \
    libgl1 libglx-mesa0 libegl1 libgl1-mesa-dri libgtk-3-0t64 libpulse0 libsm6 libxext6 libxi6 libxcursor1 libxrandr2 libxss1 libusb-1.0-0 libgpg-error0 \
    && rm -rf /var/lib/apt/lists/*
