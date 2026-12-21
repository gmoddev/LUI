using System.IO;
using System.Runtime.InteropServices;

namespace Lui.Desktop;

internal abstract partial class WindowsDesktopHost
{
    protected sealed partial class DesktopMetrics
    {
        // Read each shell entry on the catalog STA, then release its COM
        // interfaces there. Only immutable managed values leave that thread.
        [ComImport, Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IShellEntry
        {
            [PreserveSig] int BindToHandler(nint Context, ref Guid Handler, ref Guid Interface, out IEntryEnumerator Items);
            [PreserveSig] int GetParent(out nint Parent);
            [PreserveSig] int GetDisplayName(uint Form, out nint Display);
        }

        [ComImport, Guid("70629033-E363-4A28-A567-0DB78006E6D7"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IEntryEnumerator
        {
            [PreserveSig] int Next(uint Count, out IShellEntry Item, out uint Fetched);
        }

        [ComImport, Guid("7E9FB0D3-919F-4307-AB2E-9B1860310C93"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
        private interface IShellDetails
        {
            [PreserveSig] int BindToHandler(nint Context, ref Guid Handler, ref Guid Interface, out nint Pointer);
            [PreserveSig] int GetParent(out nint Parent);
            [PreserveSig] int GetDisplayName(uint Form, out nint Display);
            [PreserveSig] int GetAttributes(uint Mask, out uint Attributes);
            [PreserveSig] int Compare(nint Item, uint Hint, out int Order);
            [PreserveSig] int GetPropertyStore(uint Flags, ref Guid Interface, out IPropertyStore Store);
        }

        [DllImport("shell32", ExactSpelling = true)]
        private static extern int SHGetKnownFolderItem(ref Guid Folder, uint Flags, nint Token, ref Guid Interface,
            out IShellEntry Item);
        [DllImport("shell32", EntryPoint = "SHCreateItemFromParsingName", CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern int ShellEntry(string Name, nint Context, ref Guid Interface, out IShellEntry Item);

        private static readonly PropertyKey ApplicationProperty = new() {
            Format = new("9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3"), Id = 5 };
        private static readonly PropertyKey LinkTargetProperty = new() {
            Format = new("B9B4B3FC-2B51-4A42-B5D8-324146AFCF25"), Id = 2 };

        private static readonly PropertyKey LinkArgumentsProperty = new() {
            Format = new("436F2667-14E2-4FEB-B30A-146C53B5B674"), Id = 100 };

        private static string? ReadProperty(IPropertyStore Store, PropertyKey Property)
        {
            if (Store.GetValue(ref Property, out var Value) < 0) return null;
            try { return Value.Type == 31 && Value.Text != 0 ? Marshal.PtrToStringUni(Value.Text) : null; }
            finally { PropVariantClear(ref Value); }
        }

        private static string? ShellName(IShellEntry Item, uint Form)
        {
            if (Item.GetDisplayName(Form, out var Text) < 0 || Text == 0) return null;
            try { return Marshal.PtrToStringUni(Text); }
            finally { Marshal.FreeCoTaskMem(Text); }
        }

        private sealed record ApplicationInfo(string Title, string? AppId, string? Target, bool HasArguments = false);

        private static ApplicationInfo? DescribeEntry(IShellEntry Item)
        {
            string? Title = ShellName(Item, 0);
            if (string.IsNullOrWhiteSpace(Title) || Title.Length > 128 || Item is not IShellDetails Details) return null;
            Guid Id = typeof(IPropertyStore).GUID;
            if (Details.GetPropertyStore(0, ref Id, out var Store) < 0) return null;
            try
            {
                var AppId = ReadProperty(Store, ApplicationProperty);
                var Target = ReadProperty(Store, LinkTargetProperty);
                return new(Title, AppId is { Length: > 0 and <= 512 } ? AppId : null, Target);
            }
            finally { Marshal.ReleaseComObject(Store); }
        }

        private static ApplicationInfo? DescribeShortcut(string Full)
        {
            Guid Id = typeof(IShellEntry).GUID;
            if (ShellEntry(Full, 0, ref Id, out var Entry) < 0) return null;
            try { return DescribeEntry(Entry); }
            finally { Marshal.ReleaseComObject(Entry); }
        }

        private sealed partial class Catalog
        {
            private void LoadRegistered()
            {
                Guid Apps = new("1E87508D-89C2-42F0-8A7E-645A0F50CA58"), EntryId = typeof(IShellEntry).GUID;
                if (SHGetKnownFolderItem(ref Apps, 0, 0, ref EntryId, out var Folder) < 0) return;
                try
                {
                    Guid Enumerate = new("94F60519-2850-4924-AA5A-D15E84868039"), Enumerator = typeof(IEntryEnumerator).GUID;
                    if (Folder.BindToHandler(0, ref Enumerate, ref Enumerator, out var Items) < 0) return;
                    try
                    {
                        for (int I = 0; I < 2048 && !Stopped && Items.Next(1, out var Item, out var Fetched) == 0 && Fetched == 1; ++I)
                        {
                            try
                            {
                                if (DescribeEntry(Item) is not { AppId: { } Id } Details) continue;
                                // Limit activation to the AppsFolder item actually enumerated.
                                if (!string.Equals(Id, ShellName(Item, 0x80018001), StringComparison.OrdinalIgnoreCase)) continue;
                                string Key = ApplicationKey(Id);
                                var App = new Launcher(Key, Details.Title, @"shell:AppsFolder\" + Id, AppId: Id, Target: Details.Target);
                                Entries.TryAdd(Key, App);
                                Matches[Id] = App;
                                string? Target = Details.Target;
                                if (!ProgramPath(Target)) continue;
                                if (!Matches.TryAdd(Target!, App) && Matches[Target!]?.Key != Key) Matches[Target!] = null;
                            }
                            catch (Exception) { /* A broken registration does not invalidate other apps. */ }
                            finally { Marshal.ReleaseComObject(Item); }
                        }
                    }
                    finally { Marshal.ReleaseComObject(Items); }
                }
                finally { Marshal.ReleaseComObject(Folder); }
            }
        }
    }
}
