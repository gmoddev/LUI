// Test-only entry point. Exercise the same adapter and unmanaged value layout
// used by Direct2D and WinUI without enumerating, opening or changing any apps.
using System.Globalization;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using System.Text;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    public static int Main()
    {
        try
        {
            DesktopMetrics.VerifyLease();
            DesktopMetrics.VerifySearch();
            return 0;
        }
        catch (Exception Error)
        {
            Console.Error.WriteLine("[LUI:DesktopSearch] " + Error);
            return 1;
        }
    }

    protected sealed partial class DesktopMetrics
    {
        // A private anonymous mapping exercises the production timeout
        // predicate. No desktop, live guard or Explorer access is required.
        public static void VerifyLease()
        {
            using var Map = MemoryMappedFile.CreateNew(null, 40, MemoryMappedFileAccess.ReadWrite);
            using var View = Map.CreateViewAccessor();
            const int Guard = 123;
            void Check(int Pulse, int Now, bool Expected, int? Updated = null, int Owner = Guard)
            {
                View.Write(GuardPid, Owner);
                View.Write(GuardPulse, Updated ?? Pulse);
                if (GuardExpired(View, Guard, Pulse, Now) != Expected)
                    throw new InvalidOperationException("Incorrect cross-process timeout");
            }
            Check(100, 100, false);
            Check(100, 3600, false);
            Check(100, 3601, true);
            Check(-16, 16, false);
            Check(-16, 3485, true);
            Check(int.MaxValue - 10, int.MinValue + 9, false);
            Check(100, 4000, false, 3990);
            Check(100, 4000, false, Owner: Guard + 1);
            // Forced interleaving. The old sequence samples time, then reads
            // the newer pulse. The production sequence sees a nonnegative age.
            const int Before = 100, NewPulse = 116;
            if (unchecked((uint)(Before - NewPulse)) <= 3500)
                throw new InvalidOperationException("Fault injection did not expose the unsigned age");
            Check(Before, NewPulse, false, NewPulse);
            Check(NewPulse, NewPulse, false);
            Console.WriteLine("[LUI:DesktopShell] Verified heartbeat order, timeout, rollover, update and replacement");
        }

        private sealed partial class Catalog
        {
            public static Catalog Sample(int Count)
            {
                var Result = new Catalog(true, false, null) { Ready = true };
                string[] Names = ["日本語", "自動化", "Crème", "Cafe\u0301", "İstanbul", "Σίσυφος", "календарь",
                    "서울", "示例", "\U0001F680", "مثال", "Edit", "i", "Team", "Plain"];
                for (int I = 0; I < Count; I++)
                {
                    string Key = I.ToString("X32", CultureInfo.InvariantCulture);
                    string Token = Names[I % Names.Length];
                    // A late exact match must displace earlier substring matches.
                    string Name = I == Count-1 ? "Target" : I % 7 == 0 ? "Equal" : Token + " Target " + (I % 13);
                    var App = new Launcher(Key, Name, "");
                    string? File = I % 3 == 0 ? null : (I % 11 == 0 ? "Target" : Token + ".exe");
                    List<string>? Other = I % 5 == 0 ? ["Alias " + Token, I % 10 == 0 ? "Target" : "Target-dev"] : null;
                    Result.SearchEntries.Add(new SearchEntry(App, File, Other));
                }
                return Result;
            }

            // Keep the previous string comparisons and stable sort independent
            // of the bounded implementation. Compare all returned bytes.
            public string Reference(string Text)
            {
                string Query = Text.Trim();
                if (Encoding.UTF8.GetByteCount(Text) > 256) return "";
                int Score(SearchEntry Entry)
                {
                    if (Query.Length == 0) return 0;
                    int Label = Entry.App.Name.IndexOf(Query, StringComparison.CurrentCultureIgnoreCase);
                    int File = Entry.File?.IndexOf(Query, StringComparison.OrdinalIgnoreCase) ?? -1;
                    int Best = Label == 0 ? (Entry.App.Name.Length == Query.Length ? 0 : 2) : Label > 0 ? 4 : 6;
                    if (File >= 0) Best = Math.Min(Best, File > 0 ? 5 : Entry.File!.Length == Query.Length ? 1 : 3);
                    if (Entry.Aliases != null)
                        foreach (string Alias in Entry.Aliases)
                        {
                            int At = Alias.IndexOf(Query, StringComparison.CurrentCultureIgnoreCase);
                            if (At >= 0) Best = Math.Min(Best, At > 0 ? 5 : Alias.Length == Query.Length ? 1 : 3);
                        }
                    return Best;
                }
                return string.Join("\n", SearchEntries.Select(E => (E.App.Key, Rank: Score(E)))
                    .Where(E => E.Rank < 6).OrderBy(E => E.Rank).Take(96).Select(E => E.Key));
            }
        }

        private unsafe void CheckSearch(string Text, string Expected)
        {
            var Bytes = Encoding.UTF8.GetBytes(Text);
            fixed (byte* Input = Bytes)
            {
                var Raw = new Value { Size = (uint)sizeof(Value), Type = 3, Text = (nint)Input, TextLength = (ulong)Bytes.Length };
                if (SearchApplications(0, (nint)(&Raw), 1, out var Reply) != 1 || Reply.Type != 3 ||
                    Reply.TextLength != (ulong)Expected.Length || Reply.TextLength > 3167 ||
                    !new ReadOnlySpan<byte>((void*)Reply.Text, (int)Reply.TextLength).SequenceEqual(Encoding.ASCII.GetBytes(Expected)))
                    throw new InvalidOperationException("Search order, length or truncation mismatch");
            }
        }

        public static unsafe void VerifySearch()
        {
            if (sizeof(Value) != 40 || Marshal.SizeOf<Value>() != sizeof(Value) ||
                Marshal.OffsetOf<Value>(nameof(Value.TextLength)).ToInt32() != 24)
                throw new InvalidOperationException("Unexpected x64 extension layout");
            var Host = new DesktopMetrics();
            Host.CheckSearch("", "");
            Host.ApplicationAccess = true;
            Host.CheckSearch("", "");
            string[] Terms = ["", " ", "  Equal  ", "e", "exe", "Target", "TARGET", "target-dev", "tar",
                "i", "İ", "İstanbul", "t", "Alias", "別名", "한", "서울", "示例", "カ", "か", "日本語", "自動", "ΣΊΣ",
                "Crème", "Café", "Cafe\u0301", "кале", "مثال", "\U0001F680", "\u00a0Edit\u3000", "absent", "T\0x",
                "i" + new string(' ', 255), "i" + new string(' ', 256), new string('界', 86)];
            int Cases = 0;
            foreach (string Culture in new[] { "en-US", "ja-JP", "zh-CN", "tr-TR", "de-DE", "ar-EG" })
            {
                CultureInfo.CurrentCulture = CultureInfo.GetCultureInfo(Culture);
                foreach (int Count in new[] { 0, 1, 95, 96, 97, 490, 3072 })
                {
                    var Items = Host.Launchers = Catalog.Sample(Count);
                    foreach (string Text in Terms)
                    {
                        Host.CheckSearch(Text, Items.Reference(Text));
                        Cases++;
                    }
                }
            }
            Host.Launchers!.Ready = false;
            Host.CheckSearch("Target", "");
            Host.Launchers.Ready = true;
            Host.ApplicationAccess = false;
            Host.CheckSearch("Target", "");
            Host.ApplicationAccess = true;
            var Invalid = new Value { Type = 3, TextLength = 1 };
            if (Host.SearchApplications(0, (nint)(&Invalid), 1, out var Empty) != 1 || Empty.TextLength != 0 ||
                Host.SearchApplications(0, 0, 0, out _) != 0)
                throw new InvalidOperationException("Invalid argument handling");
            if (Host.Launchers.Search("Target", new byte[31]) != 0)
                throw new InvalidOperationException("Truncated launcher key");
            Host.Launchers = Catalog.Sample(490);
            var Query = Encoding.UTF8.GetBytes("target");
            long Delta;
            fixed (byte* Input = Query)
            {
                var Raw = new Value { Size = (uint)sizeof(Value), Type = 3, Text = (nint)Input, TextLength = (ulong)Query.Length };
                for (int I = 0; I < 40; I++) Host.SearchApplications(0, (nint)(&Raw), 1, out _);
                long Start = GC.GetAllocatedBytesForCurrentThread();
                for (int I = 0; I < 2048; I++)
                {
                    if (Host.SearchApplications(0, (nint)(&Raw), 1, out var Reply) != 1 || Reply.TextLength != 3167)
                        throw new InvalidOperationException("Missing ranked results");
                }
                Delta = GC.GetAllocatedBytesForCurrentThread()-Start;
            }
            Console.WriteLine($"[LUI:DesktopSearch] {Cases} ordered comparisons, 2048 hot queries allocated {Delta} managed bytes on this thread");
            if (Delta > 4096) throw new InvalidOperationException("Unexpected per-query allocation");
        }
    }
}
