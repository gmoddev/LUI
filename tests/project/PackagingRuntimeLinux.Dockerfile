# Recipient-only system profile: no compiler, CMake, .NET SDK or source worktree.
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends python3 libgtk-4-1 libssl3t64 libicu74 zlib1g libgcc-s1 libstdc++6 xvfb xauth dbus-x11
ENV GDK_BACKEND=x11 GSK_RENDERER=cairo GTK_A11Y=none GTK_USE_PORTAL=0
