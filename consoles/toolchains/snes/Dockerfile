# The assembler for the Super Nintendo (ca65 and ld65), gcc for packing sounds, and Python. Packages as Debian had them on one day.
FROM debian:bookworm-slim@sha256:8fc23199a66929a35c183c2592c022cd5a99f07fd512fc0e1b9cee4b7329fe2c
RUN rm -rf /etc/apt/sources.list.d/* && echo 'deb [check-valid-until=no] http://snapshot.debian.org/archive/debian/20260901T000000Z bookworm main' > /etc/apt/sources.list \
 && apt-get update && apt-get install -y --no-install-recommends --allow-downgrades cc65 python3 && rm -rf /var/lib/apt/lists/* && ca65 --version
