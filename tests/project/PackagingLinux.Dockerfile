# Existing trusted toolchain; the worker driver records/verifies its local image ID.
# Adds development headers only inside this task-owned image, never on the host.
FROM codex-carbonluau-tooling-a:net10
RUN apt-get update && apt-get install -y --no-install-recommends libssl-dev
