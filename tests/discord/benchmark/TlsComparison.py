"""Isolate the provider build. Both benchmark hosts must use the same fixture patch."""
import argparse
import json
from pathlib import Path

from Compare import Here, Root, Sha
from Fair import Prepare, Trial
from Workloads import Profile


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--portable', type=Path, required=True)
    Parser.add_argument('--accelerated', type=Path, required=True)
    Parser.add_argument('--output', type=Path, required=True)
    Parser.add_argument('--checker')
    Parser.add_argument('--openssl', default=r'C:\Program Files\Git\usr\bin\openssl.exe')
    Args = Parser.parse_args()
    if not __debug__:
        Parser.error('Verification requires assertions')
    Hosts = {'Portable': Args.portable, 'Accelerated': Args.accelerated}
    Inputs = [Here/'Fair.py', Here/'Fair.luau', Here/'FairHost.py',
              *sorted((Root/'libraries/Discord').glob('*.luau'))]
    Data = {
        'Inputs': {PathName.relative_to(Root).as_posix(): Sha(PathName) for PathName in Inputs},
        'Runtime': {Name: Sha(Host.with_name('LuiRuntime.dll')) for Name, Host in Hosts.items()},
        'Trials': [],
    }
    assert len(set(Data['Runtime'].values())) == 2
    for ProfileName in ('Cache', 'TLS', 'GatewayTLS'):
        Plan = Profile(ProfileName, 32768, 4096, 8)
        Prepared = Prepare(Plan, 200, False)
        for Index in range(4):
            for Provider in (list(Hosts) if Index%2 == 0 else list(reversed(Hosts))):
                Args.host = Hosts[Provider]
                Row = Trial(Args, 'LUI', Plan, Prepared, ProfileName != 'Cache', False, 200)
                Row.update(Run=Index+1, Provider=Provider)
                Data['Trials'].append(Row)
                print('[Bench:Provider]', ProfileName, Provider, Row['EventsPerSecond'], Row['CpuUsPerEvent'])
                Args.output.write_text(json.dumps(Data, indent=2), encoding='utf-8')


if __name__ == '__main__':
    Main()
