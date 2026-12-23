"""Create a disposable Windows benchmark source mirror. Never distribute this host."""
import argparse
from pathlib import Path
import shutil

Parser = argparse.ArgumentParser()
Parser.add_argument('Source', type=Path)
Parser.add_argument('Destination', type=Path)
Args = Parser.parse_args()
if Args.Destination.exists():
    raise FileExistsError(Args.Destination)
shutil.copytree(Args.Source, Args.Destination)
Network = Args.Destination / 'runtime/network'


def Change(File, Mark, New):
    Source = File.read_text(encoding='utf-8')
    assert Source.count(Mark) == 1
    File.write_text(Source.replace(Mark, New), encoding='utf-8')


Change(Network / 'tls/Provider.cpp', 'if (Text.empty()) return LoadSystemTrust(Context);',
       '''if (Text.empty()) {
        char File[4096];
        DWORD Size = GetEnvironmentVariableA("FAIR_CERT", File, sizeof(File));
        if (Size && Size < sizeof(File))
            return SSL_CTX_load_verify_locations(Context.native_handle(), File, nullptr) == 1;
        return LoadSystemTrust(Context);
    }''')
Reader = Network / 'websocket/Json.cpp'
if 'DecodeWebSocketMessage(' in Reader.read_text(encoding='utf-8'):
    Change(Reader, 'if (Binary) Reject(State, "[LUI:WebSocket] BinaryMessage");',
           'if (Binary && (!Length || static_cast<unsigned char>(Data[0]) != 0x78)) Reject(State);')
Change(Reader, '#include <cmath>', '#include <cmath>\n#include <windows.h>')
Change(Reader, '    if (Length > MaxBytes)', r'''    // Benchmark-only per-message zlib adapter, bounded to the synthetic fixture size.
    thread_local char Plain[65536];
    if (Length && static_cast<unsigned char>(Data[0]) == 0x78) {
        using Expand = int (*)(unsigned char*, unsigned long*, const unsigned char*, unsigned long);
        static auto Library = LoadLibraryW(L"C:\\Program Files\\Git\\mingw64\\bin\\zlib1.dll");
        static auto Inflate = Library ? reinterpret_cast<Expand>(GetProcAddress(Library, "uncompress")) : nullptr;
        unsigned long Bytes = sizeof(Plain);
        if (!Inflate || Length > MaxBytes || Inflate(reinterpret_cast<unsigned char*>(Plain), &Bytes,
            reinterpret_cast<const unsigned char*>(Data), static_cast<unsigned long>(Length)) != 0)
            Reject(State, "[Bench:Inflate] Failed");
        Data = Plain;
        Length = Bytes;
    }
    if (Length > MaxBytes)''')
