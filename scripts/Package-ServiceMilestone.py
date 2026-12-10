#!/usr/bin/env python3
"""Stage a source-pinned native service SDK milestone without a desktop/.NET dependency.

Uses existing library catalogs and SDK hashing. MilestoneManifest.json deliberately
does not impersonate the full SdkManifest.json / LuiToolchain.json admission.
Run qualification and a clean-recipient check on the staged bytes before admission.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import re
import shutil
import subprocess
import tarfile


def Load(Name, Path):
    Spec = importlib.util.spec_from_file_location(Name, Path)
    Module = importlib.util.module_from_spec(Spec)
    Spec.loader.exec_module(Module)
    return Module


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument("--build", dest="Build", type=Path, required=True)
    Parser.add_argument("--output", dest="Output", type=Path, required=True)
    Parser.add_argument("--source-revision", dest="SourceRevision", required=True)
    Parser.add_argument("--target", dest="Target", choices=("LinuxX64", "WindowsX64"), required=True)
    Parser.add_argument("--flavor", dest="Flavor", choices=("Service", "PostgreSQL"), required=True)
    Parser.add_argument("--dependency-root", dest="DependencyRoot", type=Path)
    Parser.add_argument("--source-inventory", dest="SourceInventory", type=Path, help="Exact commit/file inventory from the trusted producer when the build container has no Git metadata")
    Options = Parser.parse_args()
    Root = Path(__file__).resolve().parents[1]
    if not re.fullmatch("[0-9a-f]{40}", Options.SourceRevision):
        Parser.error("Use an immutable source commit")
    SourceRoots = ("CMakeLists.txt", "cmake", "native", "runtime", "ui", "backends", "schema", "tools", "libraries", "types", "scripts", "tests", "third_party", "examples/headless-websocket/Fixture.py")
    Packager = Load("ExistingSdkPackaging", Root / "scripts/Package-Sdk.py")
    SourceInventory = None
    if Options.SourceInventory:
        SourceInventory = json.loads(Options.SourceInventory.read_text())
        if SourceInventory.get("SourceRevision") != Options.SourceRevision or SourceInventory.get("SchemaVersion") != 1:
            Parser.error("Source inventory differs from the immutable commit")
        for Relative, Expected in SourceInventory["Files"].items():
            File = (Root / Relative).resolve()
            if not File.is_relative_to(Root) or Packager.Hash(File) != Expected:
                Parser.error("Source input mismatch: " + Relative)
        Actual = set()
        for Name in SourceRoots:
            Start = Root / Name
            for File in ([Start] if Start.is_file() else Start.rglob("*")):
                if File.is_file() and "__pycache__" not in File.parts:
                    Actual.add(File.relative_to(Root).as_posix())
        if Actual != set(SourceInventory["Files"]):
            Parser.error("Source inventory is not the exact selected source set")
    else:
        subprocess.run(["git", "diff", "--exit-code", Options.SourceRevision, "--", *SourceRoots], cwd=Root, check=True, capture_output=True)
        Untracked = subprocess.check_output(["git", "ls-files", "--others", "--exclude-standard", "--", *SourceRoots], cwd=Root, text=True)
        if Untracked:
            Parser.error("Commit the implemented source before packaging")
    Build = Options.Build.resolve()
    Cache = (Build / "CMakeCache.txt").read_text()
    Enabled = bool(re.search(r"^LUI_POSTGRESQL:(?:BOOL|UNINITIALIZED)=ON$", Cache, re.M))
    Workstation = bool(re.search(r"^LUI_BUILD_VERIFIED_WORKSTATION:(?:BOOL|UNINITIALIZED)=ON$", Cache, re.M))
    if Enabled != (Options.Flavor == "PostgreSQL"):
        Parser.error("Build flavor differs from requested capability")
    if Options.Output.exists():
        Parser.error("Output must be a new staging directory")
    Sdk = Options.Output.resolve()
    Sdk.mkdir(parents=True)
    Libraries = Load("ExistingLibraryCatalogs", Root / "scripts/Stage-LibraryExample.py")
    Windows = Options.Target == "WindowsX64"
    Binaries = Build / "Release" if Windows else Build
    Native = Sdk / "Native" / Options.Target
    Native.mkdir(parents=True)
    Suffix = ".exe" if Windows else ""
    Names = ["LuiHeadlessHost" + Suffix, "LuiTypeCheck" + Suffix, "LuiProjectTool" + Suffix,
             "LuiRuntime.dll" if Windows else "libLuiRuntime.so"]
    for Name in Names:
        shutil.copy2(Binaries / Name, Native / Name)
    for Name in ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll") if Windows else ():
        if (Binaries / Name).is_file():
            shutil.copy2(Binaries / Name, Native / Name)
    DependencyRecord = None
    if Enabled:
        if not Options.DependencyRoot:
            Parser.error("PostgreSQL flavor requires its exact private dependency tree")
        Dependency = Options.DependencyRoot.resolve()
        if Windows:
            Dlls = list((Dependency / "bin").glob("*.dll"))
            if not any(File.name.lower() == "libpq.dll" for File in Dlls):
                Parser.error("Private dependency tree lacks libpq.dll")
            for File in Dlls:
                shutil.copy2(File, Native / File.name)
            Notice = Dependency / "server_license.txt"
            DependencyRecord = {"Source": "EDB PostgreSQL 18.7-1 binary archive", "PrivateDlls": sorted(File.name for File in Dlls)}
        else:
            Library = (Dependency / "usr/lib/x86_64-linux-gnu/libpq.so.5").resolve()
            if not Library.is_relative_to(Dependency):
                Parser.error("Dependency symlink escapes its extracted tree")
            shutil.copy2(Library, Native / "libpq.so.5")
            Notice = Dependency / "usr/share/doc/libpq5/copyright"
            DependencyRecord = json.loads((Dependency / "Artifacts.json").read_text())
        if not Notice.is_file():
            Parser.error("Upstream PostgreSQL license notice is required")
        Destination = Sdk / "THIRD-PARTY-LICENSES"
        Destination.mkdir(exist_ok=True)
        shutil.copy2(Notice, Destination / "PostgreSQL.txt")
        if Windows:
            shutil.copy2(Dependency / "commandlinetools_3rd_party_licenses.txt", Destination / "PostgreSQLClientDependencies.txt")
    for Name in ("Service", "Json", *(('PostgreSQL',) if Enabled else ()), *(('Workstation',) if Workstation else ())):
        Source = Root / "libraries" / Name
        _, Modules = Libraries.GetFiles(Source)
        Destination = Sdk / "libraries" / Name
        Destination.mkdir(parents=True)
        for File in ("Library.json", "README.md", *Modules, *(File.name for File in sorted(Source.glob("Host*.json")))):
            shutil.copy2(Source / File, Destination / File)
    for Directory in ("types", "native/abi"):
        shutil.copytree(Root / Directory, Sdk / Directory)
    (Sdk / "docs/decisions").mkdir(parents=True)
    for Name in ("SERVICE-RUNTIME.md", "INFRASTRUCTURE-IMPLEMENTATION.md", "NATIVE-SERVICES.md", "BUILD.md"):
        shutil.copy2(Root / "docs" / Name, Sdk / "docs" / Name)
    shutil.copy2(Root / "docs/decisions/0097-service-host-resources-and-postgresql.md", Sdk / "docs/decisions/0097-service-host-resources-and-postgresql.md")
    for Name in ("INFRASTRUCTURE-FOUNDATION-QUALIFICATION.md", "CREDENTIALS-AND-DURABILITY-PLAN.md"):
        shutil.copy2(Root / "docs" / Name, Sdk / "docs" / Name)
    for File in Root.glob("LICENSE*"):
        if File.is_file():
            shutil.copy2(File, Sdk / File.name)
    Notices = Binaries / "THIRD-PARTY-LICENSES"
    if not Notices.is_dir():
        Parser.error("Build the project tool with its dependency notices first")
    shutil.copytree(Notices, Sdk / "THIRD-PARTY-LICENSES", dirs_exist_ok=True)
    # Asio is header-only; its notice is present in the exact CMake source cache.
    Asio = re.search(r"^(?:LUI_ASIO_SOURCE_DIR|FETCHCONTENT_SOURCE_DIR_ASIO|asio_SOURCE_DIR):[^=]+=(.+)$", Cache, re.M)
    if not Asio or not (Path(Asio[1]) / "asio/LICENSE_1_0.txt").is_file():
        Parser.error("Exact Asio source/license cache is required")
    shutil.copy2(Path(Asio[1]) / "asio/LICENSE_1_0.txt", Sdk / "THIRD-PARTY-LICENSES/Asio.txt")
    for Name in ("Service.py", "ServiceWebSocket.py", "ServicePreflight.py", "ServiceAttribution.py", "ServiceRegression.py", "SdkRecipient.py",
                 *(("ServiceSustained.py", "ServiceSustained.luau", "ServiceSupervision.py", "VmBudgetAttribution.py") if Enabled else ())):
        Destination = Sdk / "tests/headless" / Name
        Destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(Root / "tests/headless" / Name, Destination)
    Destination = Sdk / "examples/headless-websocket/Fixture.py"
    Destination.parent.mkdir(parents=True)
    shutil.copy2(Root / "examples/headless-websocket/Fixture.py", Destination)
    if Enabled:
        shutil.copytree(Root / "tests/postgresql", Sdk / "tests/postgresql", ignore=shutil.ignore_patterns("__pycache__"))
    if Workstation:
        shutil.copytree(Root / "tests/workstation", Sdk / "tests/workstation", ignore=shutil.ignore_patterns("__pycache__"))
        shutil.copy2(Root / "docs/VERIFIED-WORKSTATION.md", Sdk / "docs/VERIFIED-WORKSTATION.md")
        shutil.copy2(Root / "third_party/licenses/JwtCpp.txt", Sdk / "THIRD-PARTY-LICENSES/JwtCpp.txt")
    (Sdk / "README.md").write_text(
        "# LUI service SDK milestone\n\nNative development capability artifact. Use the exact manifest digest and source pin. "
        "Run Native/" + Options.Target + "/LuiHeadlessHost directly. Full desktop SDK / LuiToolchain.json entry gates remain independent. "
        "See libraries/Service/README.md" + (" and libraries/PostgreSQL/README.md" if Enabled else "") +
        ". No release, downstream integration or production readiness is implied by staging.\n", encoding="utf-8")
    Files = {File.relative_to(Sdk).as_posix(): Packager.Hash(File) for File in sorted(Sdk.rglob("*")) if File.is_file()}
    Manifest = {"SchemaVersion": 1, "Profile": "LUIServiceMilestoneV1", "BaseSdkVersion": "0.1.0-preview.3",
        "SourceRevision": Options.SourceRevision, "Target": Options.Target, "Flavor": Options.Flavor,
        "VerifiedWorkstation": Workstation,
        "Admission": "Staged; qualification report must identify these exact bytes and permitted use",
        "Dependencies": DependencyRecord, "SourceInputs": SourceInventory, "Files": Files}
    ManifestPath = Sdk / "MilestoneManifest.json"
    ManifestPath.write_text(json.dumps(Manifest, indent=2) + "\n", encoding="utf-8")
    Archive = Path(str(Sdk) + ".tar.gz")
    if Archive.exists():
        Parser.error("Archive already exists")
    with tarfile.open(Archive, "x:gz") as Tar:
        Tar.add(Sdk, arcname=Sdk.name)
    print(json.dumps({"ManifestSha256": Packager.Hash(ManifestPath), "ArchiveSha256": Packager.Hash(Archive), "Files": len(Files)}))


if __name__ == "__main__":
    Main()
