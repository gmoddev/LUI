"""Extract exact PostgreSQL client dependency artifacts in an existing Linux build container.

Requires its existing Python/dpkg-deb. Does not install compilers or alter the host.
The two library dependencies are recorded as transport pins, not production SDK admission.
"""
import argparse
import hashlib
import json
import pathlib
import subprocess
import urllib.request

Profile = json.loads((pathlib.Path(__file__).resolve().parents[2] / "native/postgresql/Dependencies.json").read_text())["LinuxX64"]
Base, Packages = Profile["BaseUrl"], Profile["Packages"]
Parser = argparse.ArgumentParser(description=__doc__)
Parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("/work/deps/PostgreSQL-18.7"))
Root = Parser.parse_args().output.resolve()
Root.mkdir(parents=True, exist_ok=True)
Records = []
for Name, Expected in Packages.items():
    Archive = Root / Name
    if not Archive.is_file():
        with urllib.request.urlopen(Base + Name, timeout=30) as Response:
            Data = Response.read(1048576)
        assert hashlib.sha256(Data).hexdigest() == Expected
        Archive.write_bytes(Data)
    assert hashlib.sha256(Archive.read_bytes()).hexdigest() == Expected
    subprocess.run(["dpkg-deb", "-x", str(Archive), str(Root)], check=True)
    Records.append({"Url": Base + Name, "Sha256": Expected, "Bytes": Archive.stat().st_size})
(Root / "Artifacts.json").write_text(json.dumps(Records, indent=2))
print(json.dumps(Records, indent=2))
