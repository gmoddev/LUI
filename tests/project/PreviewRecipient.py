"""Exercise an extracted SDK in a fresh directory. Only use trusted candidate archives."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import zipfile


def Hash(File):
    with File.open("rb") as Stream:
        return hashlib.file_digest(Stream, "sha256").hexdigest()


def Main():
    Parser = argparse.ArgumentParser()
    Parser.add_argument("Archive", type=Path)
    Parser.add_argument("Report", type=Path)
    Parser.add_argument("--version", choices=("0.1.0-preview.6", "0.1.0-preview.6c"), default="0.1.0-preview.6")
    Parser.add_argument("--fixture", type=Path, help="Native package test executable for disposable test keys")
    Parser.add_argument("--desktop", action="store_true", help="Open a short-lived starter on an isolated test desktop")
    Args = Parser.parse_args()
    Windows = os.name == "nt"
    Target = "WindowsX64" if Windows else "LinuxX64"
    Version = Args.version
    Archive = Args.Archive.resolve(strict=True)
    Digest = Hash(Archive)
    if Path(str(Archive) + ".sha256").read_text().split() != [Digest, Archive.name]:
        raise ValueError("Archive checksum mismatch")
    Report = dict(Platform=Target, Version=Version, ArchiveSha256=Digest, Passed=False, Checks=[])
    def Save():
        Args.Report.write_text(json.dumps(Report, indent=2) + "\n", encoding="utf-8")
    Save()
    Env = {K: V for K, V in os.environ.items() if not K.startswith(("DOTNET_", "LUI_", "NUGET_"))}
    Env["PATH"] = os.path.join(Env["SYSTEMROOT"], "System32") if Windows else "/usr/bin:/bin"
    with tempfile.TemporaryDirectory(prefix="LUI recipient ") as Folder:
        Root = Path(Folder)
        if Windows:
            with zipfile.ZipFile(Archive) as Source:
                Source.extractall(Root)
        else:
            with tarfile.open(Archive) as Source:
                Source.extractall(Root, filter="data")
        Sdk, = Root.iterdir()
        Metadata = json.loads((Sdk / "SdkManifest.json").read_bytes())
        if Metadata["SdkVersion"] != Version or Metadata["Target"] != Target:
            raise ValueError("Unexpected SDK identity")
        Found = {F.relative_to(Sdk).as_posix(): Hash(F) for F in Sdk.rglob("*")
                 if F.is_file() and F != Sdk / "SdkManifest.json"}
        if Found != Metadata["Files"]:
            raise ValueError("Incomplete or modified SDK")
        Report["VerifiedFiles"] = len(Found)
        Cli = Sdk / Metadata["Components"]["Cli"]

        def Run(Name, Command, Input=None, Refused=False):
            Result = subprocess.run([str(V) for V in Command], cwd=Root, env=Env, input=Input or b"",
                                    capture_output=True, timeout=90,
                                    creationflags=subprocess.CREATE_NO_WINDOW if Windows else 0)
            Passed = (Result.returncode != 0) == Refused
            Report["Checks"].append(dict(Name=Name, Exit=Result.returncode, Passed=Passed))
            Save()
            if not Passed:
                print((Result.stdout + Result.stderr).decode(errors="replace")[-1100:])
                raise RuntimeError(Name)
            return Result.stdout

        Run("doctor", [Cli, "doctor", "--sdk", Sdk, "--format", "json"])
        Starter = Root / "Starter"
        Run("new", [Cli, "new", Starter, "--sdk", Sdk])
        Run("check", [Cli, "check", Starter / "lui.json", "--sdk", Sdk])
        Frames = Run("preview", [Cli, "preview", Starter / "lui.json", "--sdk", Sdk, "--mode", "project"],
                     b'{"version":2,"type":"shutdown"}\n')
        if not any(json.loads(Line).get("type") == "hello" for Line in Frames.splitlines()):
            raise ValueError("No preview handshake")
        if Args.desktop:
            with (Starter / "Src/Main.luau").open("a", encoding="utf-8") as Script:
                Script.write("\ntask.delay(0.6, function() Window:Destroy() end)\n")
            Manifest = Starter / "lui.json"
            Host = Sdk / Metadata["Components"]["NativeHost"]
            if Windows:
                Launcher = Path(__file__).resolve().with_name("NativeDesktopLaunch.py")
                for Name, Binary in (("Direct2D", Sdk / "Cli/Lui.Direct2D.Native.exe"), ("WinUI", Host)):
                    Run(Name, [sys.executable, "-B", Launcher, "--starter", "--host", Binary,
                               "--input", Manifest, "--report", Root / (Name + ".json")])
            else:
                Run("GTK", [Host, "--project", Manifest])
        Examples = {File.parent.name: File for File in (Sdk / "Examples").glob("*/lui.json")}
        Missing = {"desktop-dock", "dock-editor", "digest", "ffi-callback", "ffi-isolated"} - Examples.keys()
        if Missing:
            raise ValueError(f"Missing examples {sorted(Missing)}")
        for Example, Manifest in sorted(Examples.items()):
            Run(Example, [Cli, "check", Manifest, "--sdk", Sdk])
        Report["Examples"] = len(Examples)
        if Args.fixture:
            Keys = Root / "Ephemeral"
            if not Windows:
                Env["LD_LIBRARY_PATH"] = str(Sdk / "Native/lib")
            Run("fixture", [Args.fixture.resolve(strict=True), Keys])
            Env.pop("LD_LIBRARY_PATH", None)
            Package = Root / "Example.lpac"
            Signature = Root / "Example.sig"
            Debug = Root / "Example.ldbg"
            Run("package", [Cli, "build", Sdk / "Examples/digest/lui.json", "--sdk", Sdk, "--format",
                            "lpac", "--identity", "test.crypto", "--version", "1.0.0", "--target", Target,
                            "--output", Package, "--debug-output", Debug])
            Run("sign", [Cli, "sign", Package, "--sdk", Sdk, "--key", Keys / "Private.pem", "--output", Signature])
            Trust = ["--sdk", Sdk, "--signature", Signature, "--publisher-key", Keys / "Publisher.pem"]
            Run("verify", [Cli, "verify", Package, *Trust, "--debug", Debug])
            Dist = Root / "Standalone"
            Run("distribute", [Cli, "build", Package, *Trust, "--mode", "headless", "--providers", "Crypto", "--output", Dist])
            if list(Dist.rglob("*.luau")) or list(Dist.rglob("LuiTypeCheck*")):
                raise ValueError("Development inputs in distribution")
            # The signed index authenticates content. Debug sidecars also pin the exact ZIP.
            Repacked = Root / "Repacked.lpac"
            Corrupt = Root / "Changed.lpac"
            with zipfile.ZipFile(Package) as Input, zipfile.ZipFile(Repacked, "x") as Copy, zipfile.ZipFile(Corrupt, "x") as Changed:
                Module = json.loads(Input.read("LuiApplication.json"))["Modules"][0]["Member"]
                for Name in reversed(Input.namelist()):
                    Data = Input.read(Name)
                    Copy.writestr(Name, Data)
                    Changed.writestr(Name, Data + b"!" if Name == Module else Data)
            Run("repacked", [Cli, "verify", Repacked, *Trust])
            Run("debug mismatch", [Cli, "verify", Repacked, *Trust, "--debug", Debug], Refused=True)
            Run("changed module", [Cli, "verify", Corrupt, *Trust], Refused=True)
            Sdk.rename(Root / "Original SDK offline")
            # Compiled packages use a wrapper to supply the signature and publisher key.
            Cmd = [Env["COMSPEC"], "/d", "/c", Dist / "Start-LUI.cmd"] if Windows else [Dist / "Start-LUI.sh"]
            if Run("standalone", [*Cmd, "--stdio"], b"abc").strip() != hashlib.sha256(b"abc").hexdigest().encode():
                raise ValueError("Incorrect application output")
    Report["Passed"] = True
    Save()
    print("[LUI:Recipient]", Target, Report["VerifiedFiles"], "files verified")


if __name__ == "__main__":
    Main()
