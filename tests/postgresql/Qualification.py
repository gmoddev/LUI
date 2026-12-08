"""Actual optional host + synthetic disposable PostgreSQL server.

Usage: Qualification.py <host> <port> <output> [checker]
Server must be a task-owned loopback fixture with the synthetic credential below.
This is independent capability evidence, not PSAP-CAD or production qualification.
"""
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import tempfile

Root = pathlib.Path(__file__).resolve().parents[2]


def Main():
    Host = pathlib.Path(sys.argv[1]).resolve()
    Port = int(sys.argv[2])
    Output = pathlib.Path(sys.argv[3])
    with tempfile.TemporaryDirectory(prefix="LuiPostgreSQL-") as Folder:
        Project = pathlib.Path(Folder)
        (Project / "Src").mkdir()
        (Project / "Src/Main.luau").write_bytes((Root / "tests/postgresql/Cases.luau").read_bytes())
        Dependencies, Packages = [], []
        for Alias in ("Json", "PostgreSQL"):
            Directory = Project / "Vendor" / Alias
            Directory.mkdir(parents=True)
            Name = Alias + ".luau"
            Bytes = (Root / "libraries" / Alias / Name).read_bytes()
            (Directory / Name).write_bytes(Bytes)
            Dependencies.append({"Alias": Alias, "Root": "Vendor/" + Alias, "Files": [Name], "Requires": ["Json"] if Alias == "PostgreSQL" else []})
            Packages.append({"Alias": Alias, "Provenance": {"Kind": "LocalVendor", "Id": "LUI-PostgreSQL-qualification"}, "Files": [{"Path": Name, "Sha256": hashlib.sha256(Bytes).hexdigest()}]})
        (Project / "PostgreSQL.json").write_bytes((Root / "libraries/PostgreSQL/Host.json").read_bytes())
        Manifest = {"SchemaVersion": 2, "Script": "Src/Main.luau", "Capabilities": ["HostServices"], "Extensions": [],
            "Assets": [], "ExtensionDeclarations": ["PostgreSQL.json"], "Diagnostics": {"Mode": "Development"},
            "Modules": {"Root": "Src", "Files": ["Main.luau"], "Requires": ["Json", "PostgreSQL"], "Lock": "Modules.lock.json", "Dependencies": Dependencies}}
        (Project / "lui.json").write_text(json.dumps(Manifest))
        (Project / "Modules.lock.json").write_text(json.dumps({"SchemaVersion": 1, "Packages": Packages}))
        Secret = Project / "SyntheticPassword"
        Secret.write_text("LUI_Qualification_Only")
        if os.name != "nt":
            Secret.chmod(0o600)
        Profile = {"Id": "Qualification", "Address": "127.0.0.1", "Host": "localhost", "Port": Port,
            "Database": "luiqualification", "User": "postgres", "PasswordFile": str(Secret), "AllowInsecureLoopback": True,
            "MaxConnections": 2, "MaxPending": 4, "TimeoutMs": 1000}
        (Project / "Profile.json").write_text(json.dumps(Profile))
        Types = None
        Generated = None
        if len(sys.argv) > 5:
            Merged = subprocess.run([str(pathlib.Path(sys.argv[5]).resolve()), "--types", str(Project / "lui.json"), str(Root / "types/LUI.d.luau")], capture_output=True, text=True, timeout=10)
            assert Merged.returncode == 0 and 'Name: "PostgreSQL"' in Merged.stdout and "read TransactionQuery:" in Merged.stdout, Merged.stderr
            GeneratedPath = Output.parent / "PostgreSQL.generated.d.luau"
            GeneratedPath.write_text(Merged.stdout, encoding="utf-8")
            Generated = {"Path": GeneratedPath.name, "Sha256": hashlib.sha256(GeneratedPath.read_bytes()).hexdigest()}
        if len(sys.argv) > 4:
            Checked = subprocess.run([str(pathlib.Path(sys.argv[4]).resolve()), str(Root / "types/LUI.d.luau"), "--project", str(Project / "lui.json"), "--diagnostics", "development"], capture_output=True, text=True, timeout=30)
            Types = {"Exit": Checked.returncode, "Output": Checked.stdout + Checked.stderr}
        Result = subprocess.run([str(Host), "--project", str(Project / "lui.json"), "--postgresql-profile", str(Project / "Profile.json"), "--diagnostics", "development", "--timeout-ms", "20000"], capture_output=True, text=True, timeout=25)
        Runtime = Host.parent / ("LuiRuntime.dll" if os.name == "nt" else "libLuiRuntime.so")
        Report = {"HostSha256": hashlib.sha256(Host.read_bytes()).hexdigest(), "RuntimeSha256": hashlib.sha256(Runtime.read_bytes()).hexdigest(),
            "FixtureSha256": hashlib.sha256((Root / "tests/postgresql/Cases.luau").read_bytes()).hexdigest(), "Types": Types, "Generated": Generated,
            "Exit": Result.returncode, "Stdout": Result.stdout, "Stderr": Result.stderr,
            "Scope": "Synthetic independent libpq capability; no CAD integration or production admission"}
        Output.write_text(json.dumps(Report, indent=2))
        assert Result.returncode == 0 and "NativeResources=0" in Result.stdout and "stats-and-deterministic-close" in Result.stdout, Report
        assert "SYNTHETIC_PRIVATE_NOTICE" not in Result.stdout + Result.stderr, Report
        if Types:
            assert Types["Exit"] == 0, Types
        print(json.dumps(Report, indent=2))


if __name__ == "__main__":
    Main()
