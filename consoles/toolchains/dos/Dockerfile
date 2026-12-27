# The compiler and assembler for DOS: Open Watcom 2, as it was on one day.
FROM debian:bookworm-slim@sha256:8fc23199a66929a35c183c2592c022cd5a99f07fd512fc0e1b9cee4b7329fe2c
ADD --checksum=sha256:9d9d823c2ee040a38484ad74ad4a594e904672184e4e8fff84b3bac7090c9f6c https://github.com/open-watcom/open-watcom-v2/releases/download/2026-11-01-Build/open-watcom-2_0-c-linux-x64 /tmp/ow.zip
RUN apt-get update && apt-get install -y --no-install-recommends unzip && rm -rf /var/lib/apt/lists/* \
 && mkdir /ow && { unzip -q /tmp/ow.zip 'binl64/*' 'h/*' 'lib286/*' -d /ow || [ $? -le 2 ]; } && chmod -R a+rX /ow && chmod a+x /ow/binl64/* && rm /tmp/ow.zip
ENV WATCOM=/ow PATH=/ow/binl64:/usr/bin:/bin INCLUDE=/ow/h
