"""Acquire private libpq development files on an already provisioned worker.

No installer, executable from the archive, toolchain or machine-wide setting is
used. Run only inside the admitted worker window and an explicitly owned cache.
The first download records its exact digest; subsequent runs require that record.
"""
import argparse
import hashlib
import json
from pathlib import Path
import urllib.request
import zipfile


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument("--cache", dest="Cache", type=Path, required=True)
    Options = Parser.parse_args()
    Root = Path(__file__).resolve().parents[2]
    Dependency = json.loads((Root / "native/postgresql/Dependencies.json").read_text())["WindowsX64"]
    Cache = Options.Cache.resolve()
    if not str(Cache).lower().startswith("c:\\sandbox\\codex\\cache\\"):
        Parser.error("Use the task's owned worker dependency cache")
    Cache.mkdir(parents=True, exist_ok=True)
    Archive = Cache / "postgresql-18.7-1-windows-x64-binaries.zip"
    Record = Cache / "Artifacts.json"
    if not Archive.exists():
        Partial = Cache / "postgresql-18.7-1.partial"
        with urllib.request.urlopen(Dependency["Url"], timeout=60) as Response, Partial.open("xb") as Output:
            while True:
                Data = Response.read(1048576)
                if not Data:
                    break
                Output.write(Data)
        Partial.rename(Archive)
    with Archive.open("rb") as Stream:
        Digest = hashlib.file_digest(Stream, "sha256").hexdigest()
    Expected = Dependency.get("Sha256")
    if Record.is_file():
        Previous = json.loads(Record.read_text())
        assert Previous["ArchiveSha256"] == Digest, "Cached archive digest changed"
    if Expected:
        assert Expected == Digest, "Archive differs from admitted source record"
    Destination = Cache / "Extracted"
    Files = []
    with zipfile.ZipFile(Archive) as Zip:
        Selected = []
        for Item in Zip.infolist():
            Name = Item.filename
            Lower = Name.lower()
            if Item.is_dir():
                continue
            if (Lower.startswith("pgsql/include/") or Lower == "pgsql/lib/libpq.lib" or
                (Lower.startswith("pgsql/bin/") and Lower.endswith(".dll")) or
                (Lower.startswith("pgsql/") and any(Part in Lower for Part in ("copyright", "license", "licence")))):
                assert ".." not in Path(Name).parts and not Path(Name).is_absolute()
                Selected.append(Item)
        assert sum(Item.file_size for Item in Selected) <= 128 * 1024 * 1024
        for Item in Selected:
            Target = Destination / Item.filename
            Target.parent.mkdir(parents=True, exist_ok=True)
            Bytes = Zip.read(Item)
            Target.write_bytes(Bytes)
            Files.append({"Path": Item.filename, "Bytes": len(Bytes), "Sha256": hashlib.sha256(Bytes).hexdigest()})
    Value = {"Url": Dependency["Url"], "ArchiveSha256": Digest, "ArchiveBytes": Archive.stat().st_size,
             "ExtractedBytes": sum(Item["Bytes"] for Item in Files), "Files": Files,
             "Scope": "Private library/headers/notices only; no installer or archived executable was run"}
    Record.write_text(json.dumps(Value, indent=2))
    print(json.dumps({Key: Value[Key] for Key in ("ArchiveSha256", "ArchiveBytes", "ExtractedBytes", "Scope")}))
    print(json.dumps([Item["Path"] for Item in Files if Item["Path"].count("/")==1 and any(Word in Item["Path"].lower() for Word in ("license", "copyright", "licence"))]))


if __name__ == "__main__":
    Main()
