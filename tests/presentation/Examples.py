"""Exercise Stage 2 public examples with the real runtime and recording backend."""
import argparse
import json
from pathlib import Path
from Baseline import Probe


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument("--runtime", type=Path, required=True)
    Options = Parser.parse_args()
    Root = Path(__file__).resolve().parents[2]
    for Name in ("gallery", "settings"):
        Runtime = Probe(Options.runtime.resolve())
        try:
            Runtime.Script((Root / f"examples/{Name}/Main.luau").read_text(encoding="utf-8"))

            def Node(Text=None, Name=None):
                return next(Row for Row in Runtime.Snapshot() if Row["name"] == Name) if Name else next(
                    Row for Row in Runtime.Snapshot() if Row["text"] == Text)

            def Click(Text):
                Target = Node(Text=Text)
                Height = next(Row["bounds"]["height"] for Row in Runtime.Snapshot() if Row["className"] == "Window")
                if Target["bounds"]["y"] < 0 or Target["bounds"]["y"] + Target["bounds"]["height"] > Height:
                    Delta = Target["bounds"]["y"] - 100
                    Runtime.Script("for _, V in app:GetService('WindowService'):GetWindows()[1]:GetDescendants() do if V.ClassName=='ScrollingFrame' then V.CanvasPosition=Vector2.new(0,V.AbsoluteCanvasPosition.Y+" + str(Delta) + ") end end")
                Runtime.Require(Runtime.Activate(Runtime.Runtime, Target["id"]))
                Runtime.Flush()

            Created = Runtime.Created
            InputName = "RetainedInput" if Name == "gallery" else "WorkspaceName"
            Input = Node(Name=InputName)
            Runtime.Require(Runtime.Edit(Runtime.Runtime, Input["id"], b"Synthetic edited workspace"))
            Runtime.Script("for _, V in app:GetService('WindowService'):GetWindows()[1]:GetDescendants() do if V.Name=='" + InputName + "' then V.SelectionStart=2;V.SelectionLength=3 end end")
            if Name == "gallery":
                Click("Native")
                Click("Portable")
                Click("Dark")
                Click("Compact")
                assert Runtime.Activate(Runtime.Runtime, Node(Text="Unavailable")["id"]) == 0
                Click("Reset appearance")
                Override = Node(Name="Override")
                Style = json.loads(Runtime.Styles[Override["id"]])
                assert Style["CornerRadius"] == 6 and Style["BorderSizePixel"] == 1
            else:
                Click("Dark")
                Click("Apply changes")
                assert Node(Name="Feedback")["text"] == "Preferences applied for this session."
                Runtime.Require(Runtime.Edit(Runtime.Runtime, Input["id"], b""))
                Click("Apply changes")
                assert Node(Name="Feedback")["text"] == "Enter a workspace name and connection address."
                Runtime.Require(Runtime.Edit(Runtime.Runtime, Input["id"], b"Synthetic edited workspace"))
                # Reset intentionally edits the model; test it after retention.
            assert Node(Name=InputName)["id"] == Input["id"]
            assert Node(Name=InputName)["text"] == "Synthetic edited workspace"
            assert Runtime.Created == Created and Runtime.Destroyed == 0
            if Name == "gallery":
                Runtime.Script("for _, V in app:GetService('WindowService'):GetWindows()[1]:GetDescendants() do if V.Name=='RetainedInput' then assert(V.SelectionStart==2 and V.SelectionLength==3) end end")
            else:
                Click("Restore defaults")
                assert Node(Name=InputName)["text"] == "My workspace"
            print(f"[LUI:AppearanceExamples] {Name}: actions, validation and retained controls passed")
        finally:
            Runtime.Close()


if __name__ == "__main__":
    Main()
