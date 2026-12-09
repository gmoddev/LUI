"""Instrument a private diagnostic source copy; never edit a retained bundle.

The original fixture and acceptance metric remain authoritative. Observer-off
and observer-on use this same diagnostic build. Counters are preallocated and
serialized after the measurement loop; collection queries are outside timing.
"""
import argparse
import hashlib
import json
import pathlib


def ReplaceOnce(Text, Old, New):
    assert Text.count(Old) == 1, ("UnexpectedSource", Old[:100])
    return Text.replace(Old, New, 1)


def Prepare(Source):
    Backend = Source / "backends/winui3/WinUIBackend.cs"
    Harness = Source / "backends/winui3/WinUIBackend.AppearanceQualification.cs"
    Before = {str(Path.relative_to(Source)): hashlib.sha256(Path.read_bytes()).hexdigest()
              for Path in [Backend, Harness]}
    Text = Backend.read_text(encoding="utf-8-sig")
    Text = ReplaceOnce(Text, "    public WinUIBackend(PreparedProject? Project=null)", """    private long TimingPropertyTicks, TimingArrangeTicks, TimingPropertyCount, TimingArrangeCount;
    private long TimingStyleCount, TimingStyleCharacters, TimingPresentTicks, TimingPresentCount;
    private double TimingLastLayoutMs;
    private long TimingLuaMemoryBytes, TimingLayoutPasses, TimingPresentationCalls;
    private readonly bool TimingObserved = Environment.GetEnvironmentVariable("LUI_APPEARANCE_PHASES") == "1";

    public WinUIBackend(PreparedProject? Project=null)""")
    Text = ReplaceOnce(Text, "        PropertyCallback = OnProperty;", """        PropertyCallback = OnProperty;
        if(TimingObserved) PropertyCallback = (Context, Id, Name, Value) => {
            long At = Stopwatch.GetTimestamp();
            try { return OnProperty(Context, Id, Name, Value); }
            finally {
                TimingPropertyTicks += Stopwatch.GetTimestamp()-At; TimingPropertyCount++;
                if(Name == "__Style") { TimingStyleCount++; TimingStyleCharacters += Value.Length; }
            }
        };""")
    Text = ReplaceOnce(Text, "        ArrangeCallback = OnArrange;", """        ArrangeCallback = OnArrange;
        if(TimingObserved) ArrangeCallback = (Context, Id, X, Y, Width, Height, ResizeWindow) => {
            long At = Stopwatch.GetTimestamp();
            try { return OnArrange(Context, Id, X, Y, Width, Height, ResizeWindow); }
            finally { TimingArrangeTicks += Stopwatch.GetTimestamp()-At; TimingArrangeCount++; }
        };""")
    Text = ReplaceOnce(Text, "        PresentCallback = OnPresent;", """        PresentCallback = OnPresent;
        if(TimingObserved) PresentCallback = (Context, Id, HasClip, X, Y, Width, Height, Rank, InputVisible) => {
            long At = Stopwatch.GetTimestamp();
            try { return OnPresent(Context, Id, HasClip, X, Y, Width, Height, Rank, InputVisible); }
            finally { TimingPresentTicks += Stopwatch.GetTimestamp()-At; TimingPresentCount++; }
        };""")
    Text = ReplaceOnce(Text, "        LogCallback = OnNativeLog;", """        LogCallback = OnNativeLog;
        if(TimingObserved) LogCallback = (Context, Level, Message) => {
            if(Message.StartsWith("[LUI:TimingProbe]\\t",StringComparison.Ordinal)) {
                var Parts=Message.Split('\\t');
                if(Parts.Length!=5) throw new InvalidOperationException("TimingStatsShape");
                TimingLastLayoutMs=double.Parse(Parts[1],CultureInfo.InvariantCulture);
                TimingLuaMemoryBytes=checked((long)double.Parse(Parts[2],CultureInfo.InvariantCulture));
                TimingLayoutPasses=checked((long)double.Parse(Parts[3],CultureInfo.InvariantCulture));
                TimingPresentationCalls=checked((long)double.Parse(Parts[4],CultureInfo.InvariantCulture));
            } else OnNativeLog(Context,Level,Message);
        };""")
    Backend.write_text(Text, encoding="utf-8")
    Text = Harness.read_text(encoding="utf-8-sig")
    Text = ReplaceOnce(Text, "            void Script(string Source) {", """            long TimingScriptTicks=0, TimingPumpTicks=0;
            void Script(string Source) {
                if(TimingObserved) {
                    long At=Stopwatch.GetTimestamp();
                    int Result=Native.Lui_RunScript(Runtime,Source,"AppearanceQualification");
                    long PumpAt=Stopwatch.GetTimestamp();Pump();
                    TimingScriptTicks=PumpAt-At;TimingPumpTicks=Stopwatch.GetTimestamp()-PumpAt;
                    if(Result!=1) throw new InvalidOperationException("AppearanceScriptFailed");
                    return;
                }""")
    Text = ReplaceOnce(Text, "            var LegacySamples=new List<double>();", """            var LegacySamples=new List<double>();
            string TimingWorkload=Environment.GetEnvironmentVariable("LUI_APPEARANCE_WORKLOAD")??"Combined";
            if(TimingWorkload!="Combined" && TimingWorkload!="FontOnly" && TimingWorkload!="ResizeOnly") throw new InvalidOperationException("TimingWorkload");
            long[] TimingRows=new long[201*19];
            long AllocatedBefore=0;int Gen0Before=0,Gen1Before=0,Gen2Before=0;""")
    OriginalMutation = '''                Script("local W=app:GetService('WindowService'):GetWindows()[1];for _, V in W:GetDescendants() do if V.ClassName=='TextButton' then V.TextSize="+(Index%2==0?"14":"16")+";break end end;W.Size=UDim2.fromOffset("+(Index%2==0?"780":"900")+",760)");'''
    Text = ReplaceOnce(Text, OriginalMutation, '''                if(TimingWorkload=="FontOnly") Script("local W=app:GetService('WindowService'):GetWindows()[1];for _, V in W:GetDescendants() do if V.ClassName=='TextButton' then V.TextSize="+(Index%2==0?"14":"16")+";break end end");
                else if(TimingWorkload=="ResizeOnly") Script("local W=app:GetService('WindowService'):GetWindows()[1];W.Size=UDim2.fromOffset("+(Index%2==0?"780":"900")+",760)");
                else ''' + OriginalMutation.strip())
    Text = ReplaceOnce(Text, "            if(Input is not null) Input.Select(1,3);", """            bool EditChecksRequested=Environment.GetEnvironmentVariable("LUI_APPEARANCE_EDIT_CHECKS")=="1";
            bool EditChecksPassed=false;
            if(EditChecksRequested) {
                if(LegacyOnly || Input is null || !FocusAdmitted) throw new InvalidOperationException("NativeEditFixtureUnavailable");
                string OriginalText=Input.Text;
                Input.Select(Input.Text.Length,0);Input.SelectedText=" native edit qualification";Pump();
                string EditedText=Input.Text;
                if(EditedText==OriginalText || !Input.CanUndo) throw new InvalidOperationException("NativeUndoSetupUnavailable");
                for(int Change=0;Change<32;Change++) {
                    Script("local W=app:GetService('WindowService'):GetWindows()[1];W.AppearanceProfile='"+(Change%2==0?"Native":"Portable")+"';W.ColorMode='"+(Change%2==0?"Light":"Dark")+"'");
                    if(Input.Text!=EditedText || !Input.CanUndo || !Views.Values.Any(View=>ReferenceEquals(View.Content??View.Element,Input)))
                        throw new InvalidOperationException("NativeUndoLostAcrossAppearance");
                }
                Input.Undo();Pump();
                if(Input.Text!=OriginalText || !Input.CanRedo) throw new InvalidOperationException("NativeUndoFailed");
                Input.Redo();Pump();if(Input.Text!=EditedText) throw new InvalidOperationException("NativeRedoFailed");
                Input.Undo();Pump();if(Input.Text!=OriginalText) throw new InvalidOperationException("NativeEditRestoreFailed");
                EditChecksPassed=true;
            }
            if(Input is not null) Input.Select(1,3);""")
    Text = ReplaceOnce(Text, "            for(int Index=0;Index<201;Index++) {", """            for(int Index=0;Index<201;Index++) {
                if(TimingObserved) {
                    TimingPropertyTicks=TimingArrangeTicks=TimingPropertyCount=TimingArrangeCount=TimingStyleCount=TimingStyleCharacters=0;
                    TimingPresentTicks=TimingPresentCount=0;
                    AllocatedBefore=GC.GetAllocatedBytesForCurrentThread();
                    Gen0Before=GC.CollectionCount(0);Gen1Before=GC.CollectionCount(1);Gen2Before=GC.CollectionCount(2);
                }""")
    Text = ReplaceOnce(Text, "                if(Index>0) LegacySamples.Add(Stopwatch.GetElapsedTime(At).TotalMilliseconds);", """                if(Index>0) LegacySamples.Add(Stopwatch.GetElapsedTime(At).TotalMilliseconds);
                if(TimingObserved) {
                    int Row=Index*19;
                    TimingRows[Row]=Index;TimingRows[Row+1]=TimingScriptTicks;TimingRows[Row+2]=TimingPumpTicks;
                    TimingRows[Row+3]=TimingPropertyTicks;TimingRows[Row+4]=TimingArrangeTicks;
                    TimingRows[Row+5]=TimingPropertyCount;TimingRows[Row+6]=TimingArrangeCount;
                    TimingRows[Row+7]=TimingStyleCount;TimingRows[Row+8]=TimingStyleCharacters;
                    TimingRows[Row+9]=GC.GetAllocatedBytesForCurrentThread()-AllocatedBefore;
                    TimingRows[Row+10]=GC.CollectionCount(0)-Gen0Before;
                    TimingRows[Row+11]=GC.CollectionCount(1)-Gen1Before;
                    TimingRows[Row+12]=GC.CollectionCount(2)-Gen2Before;
                    TimingRows[Row+17]=TimingPresentTicks;TimingRows[Row+18]=TimingPresentCount;
                    // Public stats query is AFTER the measured mutation and allocation/GC snapshots.
                    // It perturbs the diagnostic workload; observer-off controls remain necessary.
                    if(Native.Lui_RunScript(Runtime,"local S=app:GetService('PerformanceService'):GetStats();print('[LUI:TimingProbe]',S.LastLayoutMs,S.LuaMemoryBytes,S.LayoutPasses,S.PresentationCalls)","TimingStats")!=1)
                        throw new InvalidOperationException("TimingStatsQueryFailed");
                    TimingRows[Row+13]=(long)Math.Round(TimingLastLayoutMs*1000000);
                    TimingRows[Row+14]=TimingLuaMemoryBytes;TimingRows[Row+15]=TimingLayoutPasses;
                    TimingRows[Row+16]=TimingPresentationCalls;
                }""")
    Text = ReplaceOnce(Text, "                LegacyMutationSamplesMs=LegacySamples,", """                LegacyMutationSamplesMs=LegacySamples,
                NativeEditChecks=new {Requested=EditChecksRequested,Passed=EditChecksPassed,Scope="Public native TextBox SelectedText/Undo/Redo; no physical input or IME"},
                TimingDiagnostic=new {Observed=TimingObserved,Stopwatch.Frequency,TimingWorkload,
                    Columns=new[]{"Iteration","ScriptTicks","PumpTicks","PropertyTicks","ArrangeTicks","PropertyCount","ArrangeCount","StyleCount","StyleCharacters","ManagedAllocatedBytes","Gen0Collections","Gen1Collections","Gen2Collections","LastLayoutNanoseconds","LuaMemoryBytes","LayoutPasses","PresentationCalls","PresentTicks","PresentCount"},
                    Rows=TimingObserved?TimingRows:Array.Empty<long>(),
                    Scope="Diagnostic source copy; callback times exclude marshalling; allocations are owner-thread only; not acceptance evidence"},""")
    Harness.write_text(Text, encoding="utf-8")
    After = {str(Path.relative_to(Source)): hashlib.sha256(Path.read_bytes()).hexdigest()
             for Path in [Backend, Harness]}
    return {"Before": Before, "After": After, "ProductionChange": False,
            "ObserverEnvironment": "LUI_APPEARANCE_PHASES=1", "DefaultObserver": False}


if __name__ == "__main__":
    Parser = argparse.ArgumentParser()
    Parser.add_argument("--source", required=True, type=pathlib.Path)
    Parser.add_argument("--receipt", required=True, type=pathlib.Path)
    Args = Parser.parse_args()
    assert not Args.receipt.exists(), "PreserveExistingReceipt"
    Args.receipt.write_text(json.dumps(Prepare(Args.source), indent=2), encoding="utf-8")
