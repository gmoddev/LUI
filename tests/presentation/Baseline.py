"""Bounded shared-runtime appearance probe; no native UI or OS setting changes."""

import argparse
import ctypes as C
from datetime import datetime, timezone
import hashlib
import json
import math
from pathlib import Path
import platform
import statistics
import subprocess
import time


def Distribution(Values):
    Ordered = sorted(Values)
    return {"Samples": len(Values), "MedianMs": statistics.median(Values),
            "P95Ms": Ordered[math.ceil(len(Values) * 0.95) - 1], "MaxMs": Ordered[-1]}


class Probe:
    def __init__(Self, RuntimePath):
        if platform.system() == "Windows":
            C.windll.kernel32.SetErrorMode(0x8003)
        Self.Native = C.CDLL(str(RuntimePath))
        Self.Runtime = None
        Self.Styles = {}
        Self.StyleWrites = 0
        Self.Created = 0
        Self.Destroyed = 0
        Ptr, Int, Double, String = C.c_void_p, C.c_int, C.c_double, C.c_char_p

        def Bind(Name, Result, *Arguments):
            Function = getattr(Self.Native, "Lui_" + Name)
            Function.restype, Function.argtypes = Result, list(Arguments)
            return Function

        class Policy(C.Structure):
            _fields_ = [(Name, C.c_uint32) for Name in ("Size", "Abi", "Mode", "Reserved")]

        CreateCallback = C.CFUNCTYPE(Int, Ptr, Int, String)
        PropertyCallback = C.CFUNCTYPE(Int, Ptr, Int, String, String)
        ParentCallback = C.CFUNCTYPE(Int, Ptr, Int, Int)
        ArrangeCallback = C.CFUNCTYPE(Int, Ptr, Int, Double, Double, Double, Double, Int)
        DestroyCallback = C.CFUNCTYPE(Int, Ptr, Int)

        class Backend(C.Structure):
            _fields_ = [("Context", Ptr), ("Create", CreateCallback), ("Property", PropertyCallback),
                        ("Parent", ParentCallback), ("Arrange", ArrangeCallback), ("Destroy", DestroyCallback)]

        PresentCallback = C.CFUNCTYPE(Int, Ptr, Int, Int, Double, Double, Double, Double, Int, Int)

        class Presentation(C.Structure):
            _fields_ = [("Size", C.c_uint32), ("Abi", C.c_uint32), ("Context", Ptr), ("Present", PresentCallback)]

        def Created(Context, Id, ClassName):
            Self.Created += 1
            return 1

        def Changed(Context, Id, Name, Value):
            if Name == b"__Style":
                Self.StyleWrites += 1
                Self.Styles[Id] = Value.decode("utf-8")
            return 1

        def Destroyed(Context, Id):
            Self.Destroyed += 1
            return 1

        Self.Callbacks = Backend(None, CreateCallback(Created), PropertyCallback(Changed),
                                 ParentCallback(lambda *Args: 1), ArrangeCallback(lambda *Args: 1),
                                 DestroyCallback(Destroyed))
        Self.Presentation = Presentation(C.sizeof(Presentation), 1, None, PresentCallback(lambda *Args: 1))
        Self.Run = Bind("RunScript", Int, Ptr, String, String)
        Self.Pump = Bind("Pump", Int, Ptr)
        Self.Error = Bind("GetLastError", String, Ptr)
        Self.Tree = Bind("GetPreviewTreeJson", String, Ptr)
        Self.Theme = Bind("SystemThemeChanged", Int, Ptr, String)
        Self.Resize = Bind("WindowResized", Int, Ptr, Int, Double, Double)
        Self.Activate = Bind("Activate", Int, Ptr, Int)
        Self.Edit = Bind("TextChanged", Int, Ptr, Int, String)
        Self.Performance = Bind("GetPerformanceJson", String, Ptr)
        Self.Release = Bind("Destroy", None, Ptr)
        Create = Bind("CreateWithPolicy", Ptr, C.POINTER(Policy))
        Self.Runtime = Create(C.byref(Policy(C.sizeof(Policy), 1, 1, 0)))
        if not Self.Runtime:
            raise RuntimeError("RuntimeCreationFailed")
        try:
            Bind("SetBackend", None, Ptr, Backend)(Self.Runtime, Self.Callbacks)
            if hasattr(Self.Native, "Lui_SetAppearanceSupportV1"):
                Self.Require(Bind("SetAppearanceSupportV1", Int, Ptr, C.c_uint32)(Self.Runtime, 1))
            Self.Require(Bind("SetPresentationCallbacks", Int, Ptr, C.POINTER(Presentation))(
                Self.Runtime, C.byref(Self.Presentation)))
        except Exception:
            Self.Close()
            raise

    def Require(Self, Result):
        if not Result:
            raise RuntimeError((Self.Error(Self.Runtime) or b"OperationFailed").decode("utf-8"))

    def Script(Self, Source):
        Self.Require(Self.Run(Self.Runtime, Source.encode("utf-8"), b"PresentationBaseline"))
        Self.Flush()

    def Flush(Self):
        # Pump returns dispatched work, including zero for a healthy idle owner.
        Self.Pump(Self.Runtime)
        if Self.Error(Self.Runtime):
            Self.Require(False)

    def Snapshot(Self):
        Value = Self.Tree(Self.Runtime)
        Self.Require(Value)
        return json.loads(Value)

    def Close(Self):
        if Self.Runtime:
            Self.Release(Self.Runtime)
            Self.Runtime = None


def Measure(Operation, Count=31):
    Operation()  # Excluded warm-up.
    Values = []
    for Index in range(Count):
        Start = time.perf_counter_ns()
        Operation()
        Values.append((time.perf_counter_ns() - Start) / 1e6)
    return Distribution(Values)


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument("--runtime", required=True, type=Path)
    Parser.add_argument("--output", required=True, type=Path)
    Options = Parser.parse_args()
    Root = Path(__file__).resolve().parents[2]
    RuntimePath = Options.runtime.resolve()
    SourcePath = Root / "examples/gallery/Legacy.luau"
    Source = SourcePath.read_text(encoding="utf-8")
    ProbeValue = Probe(RuntimePath)
    try:
        ProbeValue.Script(Source)
        Initial = ProbeValue.Snapshot()
        ByName = {Row["name"]: Row for Row in Initial}
        Window = ByName["GalleryWindow"]["id"]
        Save = ByName["SaveDefault"]["id"]
        Input = ByName["InputDefault"]["id"]
        ProbeValue.Script("Baseline = {}; for _, Node in app:GetService('WindowService'):GetWindows()[1]:GetDescendants() do Baseline[Node.Name] = Node end")
        Styles = {Row["name"]: json.loads(ProbeValue.Styles[Row["id"]])
                  for Row in Initial if Row["id"] in ProbeValue.Styles}
        assert Styles["SaveDefault"]["CornerRadius"] == 0
        assert Styles["SaveDefault"]["TextSize"] == 14
        assert Styles["SaveExplicit"]["CornerRadius"] == 6
        assert Styles["InheritedLabel"]["TextSize"] == 18
        ProbeValue.Require(ProbeValue.Activate(ProbeValue.Runtime, Save))
        ProbeValue.Require(ProbeValue.Edit(ProbeValue.Runtime, Input, b"Synthetic workspace"))
        ProbeValue.Script("assert(Baseline.Status.Text == 'Saved synthetic workspace (1).' and Baseline.InputDefault.Text == 'Synthetic workspace')")
        Created = ProbeValue.Created
        ThemeSamples = {}
        for Theme in ("Light", "Dark", "HighContrast"):
            ProbeValue.Require(ProbeValue.Theme(ProbeValue.Runtime, Theme.encode()))
            ProbeValue.Flush()
            ProbeValue.Script("assert(Baseline.InputDefault.Text == 'Synthetic workspace')")
            assert json.loads(ProbeValue.Styles[Save])["HighContrast"] == (Theme == "HighContrast")
            ThemeSamples[Theme] = {"SaveStyle": json.loads(ProbeValue.Styles[Save]),
                                   "Bounds": next(Row["bounds"] for Row in ProbeValue.Snapshot() if Row["id"] == Save)}
        assert ProbeValue.Created == Created and ProbeValue.Destroyed == 0
        ProbeValue.Require(ProbeValue.Theme(ProbeValue.Runtime, b"Light"))
        ProbeValue.Flush()
        Writes = ProbeValue.StyleWrites
        Idle = Measure(ProbeValue.Flush, 101)
        assert ProbeValue.StyleWrites == Writes
        # First assignment changes authored provenance (and JSON numeric encoding).
        ProbeValue.Script("Baseline.SaveDefault.TextSize = 14")
        FirstAssignmentWrites = ProbeValue.StyleWrites - Writes
        Writes = ProbeValue.StyleWrites
        SameStyle = Measure(lambda: ProbeValue.Script("Baseline.SaveDefault.TextSize = 14"))
        assert ProbeValue.StyleWrites == Writes
        ResizeIndex = 0

        def Resize():
            nonlocal ResizeIndex
            ResizeIndex += 1
            ProbeValue.Require(ProbeValue.Resize(ProbeValue.Runtime, Window, 480 if ResizeIndex % 2 else 1024, 760))
            ProbeValue.Flush()

        ResizeTimes = Measure(Resize)
        Widths = {}
        for Width in (480, 780, 1024):
            ProbeValue.Require(ProbeValue.Resize(ProbeValue.Runtime, Window, Width, 760))
            ProbeValue.Flush()
            Rows = ProbeValue.Snapshot()
            Widths[str(Width)] = Rows
            Bounds = next(Row["bounds"] for Row in Rows if Row["id"] == Save)
            assert abs(Bounds["width"] - ((Width - 40) * 0.5 - 6)) < 0.01
        MutationTimes = Measure(lambda: ProbeValue.Script(
            "Baseline.SaveDefault.TextSize = if Baseline.SaveDefault.TextSize == 14 then 16 else 14"))
        OwnerStartup = []
        for Index in range(8):
            Start = time.perf_counter_ns()
            Other = Probe(RuntimePath)
            try:
                Other.Script(Source)
                Elapsed = (time.perf_counter_ns() - Start) / 1e6
                if Index:
                    OwnerStartup.append(Elapsed)
            finally:
                Other.Close()
        Report = {"SchemaVersion": 1, "Scope": "SharedRuntimeWithPythonRecordingBackend",
                  "ObservedAtUtc": datetime.now(timezone.utc).isoformat(),
                  "SourceRevision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=Root, text=True).strip(),
                  "Host": platform.platform(), "Python": platform.python_version(),
                  "RuntimeSha256": hashlib.sha256(RuntimePath.read_bytes()).hexdigest(),
                  "GallerySha256": hashlib.sha256(SourcePath.read_bytes()).hexdigest(),
                  "ProbeSha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
                  "NativeCapture": "NotRun", "NativeMemory": "NotMeasured",
                  "FirstExplicitDefaultAssignmentStyleWrites": FirstAssignmentWrites,
                  "Limitations": ["Binary source revision is not inferred from checkout HEAD.",
                                  "Warm in-process timings include Python callback/FFI overhead.",
                                  "No process startup, native paint, text measurement, screen reader or focus qualification."],
                  "Checks": ["GalleryExecution", "SaveActivation", "TextEdit", "ThemeDelivery",
                             "RetainedIdentity", "InheritedStyle", "NoRedundantStyleProjection", "ResizeBounds"],
                  "Metrics": {"WarmRuntimeAndGallery": Distribution(OwnerStartup), "IdlePump": Idle,
                              "SameStyleAssignment": SameStyle, "AlternatingResize": ResizeTimes,
                              "AlternatingTextSize": MutationTimes},
                  "InitialTree": Initial, "InitialStyles": Styles, "ThemeSamples": ThemeSamples,
                  "ResizedTrees": Widths, "RuntimeCounters": json.loads(ProbeValue.Performance(ProbeValue.Runtime))}
        # Match an adjacent extracted SDK inventory if present; unbundled builds
        # remain valid probes without inventing a source or release identity.
        ManifestPath = RuntimePath.parent.parent / "SdkManifest.json"
        if ManifestPath.is_file():
            Manifest = json.loads(ManifestPath.read_text(encoding="utf-8"))
            Relative = RuntimePath.relative_to(ManifestPath.parent).as_posix()
            Expected = Manifest.get("Files", {}).get(Relative)
            if Expected != Report["RuntimeSha256"]:
                raise RuntimeError("SdkRuntimeInventoryMismatch")
            Report["SdkIdentity"] = {"Version": Manifest["SdkVersion"], "Target": Manifest["Target"],
                                     "ManifestSha256": hashlib.sha256(ManifestPath.read_bytes()).hexdigest(),
                                     "RuntimeInventoryMatch": True}
        Options.output.parent.mkdir(parents=True, exist_ok=True)
        Options.output.write_text(json.dumps(Report, indent=2) + "\n", encoding="utf-8")
        print("[LUI:PresentationBaseline] " + json.dumps({"Checks": len(Report["Checks"]), "Metrics": Report["Metrics"]}))
    finally:
        ProbeValue.Close()


if __name__ == "__main__":
    Main()
