"""Attribute JSON parsing cost separately from the socket and client."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from Compare import FreshProject, Here, Root, Sha
from Workloads import Message, Packet


def Main():
    Parser = argparse.ArgumentParser()
    Parser.add_argument('--host', type=Path, required=True)
    Parser.add_argument('--checker', type=Path)
    Parser.add_argument('--previous', type=Path)
    Parser.add_argument('--previous-host', type=Path, help='Matching executable for the previous archive')
    Parser.add_argument('--output', type=Path, help='Save JSON Lines alongside console output')
    Args = Parser.parse_args()
    Rows = []
    Names = ['Small', 'Embed', 'Guild']
    Files = [Packet(lambda Op, Payload: Payload, 0, Message(10000, Name), 'MESSAGE_CREATE', 10002)
             for Name in Names]
    Literal = ','.join('[=[' + Payload.decode() + ']=]' for Payload in Files)
    for Baseline in ([Args.previous, None] if Args.previous else [None]):
        Host = (Args.previous_host or Args.host) if Baseline else Args.host
        with tempfile.TemporaryDirectory(prefix='Decode-') as Folder:
            Project = FreshProject(Folder, Baseline)
            Source = (Here / 'Decode.luau').read_text(encoding='utf-8')
            Source = Source.replace('{} -- FIXTURES', '{' + Literal + '}')
            if Baseline:
                Source = Source.replace('true -- USE_HOST_DECODER', 'false')
            (Project / 'Src/Main.luau').write_text(Source, encoding='utf-8')
            if Args.checker:
                Checked = subprocess.run([Args.checker, Root / 'types/LUI.d.luau', '--project', Project / 'lui.json',
                                          '--diagnostics', 'development'], capture_output=True, text=True, timeout=30)
                if Checked.returncode:
                    raise RuntimeError(Checked.stdout + Checked.stderr)
            Result = subprocess.run([Host, '--project', Project / 'lui.json', '--context',
                                     '--diagnostics', 'development', '--poll-ms', '1',
                                     '--grant', 'network.client', '--http-origin', 'http://127.0.0.1'],
                                    capture_output=True, text=True, timeout=25)
            Output = Result.stdout + Result.stderr
            if Result.returncode or Output.count('[Bench:Decode]') != len(Names) or 'NativeResources=0' not in Output:
                raise RuntimeError(Output)
            for Line in Output.splitlines():
                if '[Bench:Decode]' in Line:
                    Index, Bytes, Median, P95, Decoder = Line.split('[Bench:Decode] ')[1].split()
                    Row = {'Profile': Names[int(Index) - 1], 'Bytes': int(Bytes), 'Decoder': Decoder,
                           'Client': 'Previous' if Baseline else 'LUI', 'MedianUs': float(Median),
                           'P95Us': float(P95), 'Host': Sha(Host), 'Runtime': Sha(Host.with_name('LuiRuntime.dll'))}
                    Rows.append(json.dumps(Row))
                    print(Rows[-1])
    if Args.output:
        Args.output.parent.mkdir(parents=True, exist_ok=True)
        Args.output.write_text('\n'.join(Rows) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    Main()
