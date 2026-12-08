"""Observe the cost of bounded native admission under explicit public VM budgets.

The default profile is measured, not required to fail. Raising the interrupt
budget never raises the provider's connection, pending-work or result limits.
"""
import argparse
import json
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'postgresql'))
from Harness import Sdk,Program,Hash

def Main():
    Parser=argparse.ArgumentParser(description=__doc__)
    for Name in ['sdk','profile','output']:Parser.add_argument('--'+Name,type=Path,required=True)
    Options=Parser.parse_args();Bundle=Sdk(Options.sdk);Profile=json.loads(Options.profile.read_text())
    Source=Program("""
local Finished,Refused=0,0
local function Complete()
    Finished+=1
    if Finished==48 then Record({Finished=Finished,Refused=Refused});Pool:Close() end
end
for _=1,48 do
    local Ok=pcall(function()
        Pool:Query('SELECT $1::int8,pg_sleep(0.002)',{{Value='9223372036854775807',Oid=20}},function(R,E)
            if E then assert(E=='WouldBlock');Refused+=1 else assert(R.Ok) end
            Complete()
        end)
    end)
    if not Ok then Refused+=1;Complete() end
end
""")
    Report={'SdkManifestSha256':Bundle.ManifestHash,'SourceRevision':Bundle.Manifest['SourceRevision'],'DriverSha256':Hash(Path(__file__)),'Cases':[]}
    for Memory,Interrupts in [(16,10000),(64,10000),(16,100000),(64,100000)]:
        def Configure(Project):
            P=Project/'lui.json';V=json.loads(P.read_text());V['Sandbox']={'MaxMemoryBytes':Memory*1024*1024,'MaxInterrupts':Interrupts};P.write_text(json.dumps(V))
        V=Bundle.Run(Source,Profile,Configure=Configure);V.update(MemoryMiB=Memory,Interrupts=Interrupts);Report['Cases'].append(V)
        Options.output.write_text(json.dumps(Report,indent=2))
    Report['RaisedProfileCompleted']=all(V['Exit']==0 and V['TypesExit']==0 and len(V['Records'])==1 and V['Records'][0]['Finished']==48 and 'NativeResources=0' in V['Stdout'] for V in Report['Cases'] if V['Interrupts']==100000)
    Options.output.write_text(json.dumps(Report,indent=2));print(json.dumps({'RaisedProfileCompleted':Report['RaisedProfileCompleted']}))
    raise SystemExit(0 if Report['RaisedProfileCompleted'] else 1)

if __name__=='__main__':Main()
