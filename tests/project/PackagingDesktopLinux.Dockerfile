# Dependencies remain inside this campaign's worker image.
FROM codex-lui-application-packaging:20261209
RUN apt-get update && apt-get install -y --no-install-recommends libgtk-4-dev xvfb xauth dbus-x11
COPY InstallPackagingLinuxSdk.py /tmp/InstallPackagingLinuxSdk.py
RUN python3 /tmp/InstallPackagingLinuxSdk.py
ENV DOTNET_ROOT=/opt/lui-dotnet PATH=/opt/lui-dotnet:$PATH DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_GENERATE_ASPNET_CERTIFICATE=false
