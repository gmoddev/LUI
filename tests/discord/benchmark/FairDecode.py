"""Steady-state parser plus checksum. Timed batches exclude startup, I/O and scheduling."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

from Compare import FreshProject, GetTimes, Summary
from Fair import Event
from Workloads import Message, Packet

Luau = """
local Json = require('@Json/Json')
local Sockets = app:GetService('WebSocketService')
local Bind = (Sockets :: any).GetJsonDecoder
local Decode = Bind(Sockets,Json.Null,getmetatable(Json.Array()),getmetatable(Json.Object()))
local Clock = app:GetService('PerformanceService')
local Packets = {__DATA__}
local Sum = 0
local function Batch(I: number)
    local Start = Clock:GetTime()
    for Round = 1,4 do
        for _, Text in Packets do
            local P = Decode(Text)
            Sum += P.s + #P.t + #P.d.guild_id
        end
    end
    local Took = Clock:GetTime() - Start
    if I > 32 then print(string.format('[Bench:Us] %.6f',Took*1000/256)) end
    if I < 160 then task.defer(function() Batch(I+1) end) else print(string.format('[Bench:Sum] %d',Sum)) end
end
task.defer(function() Batch(1) end)
"""

Node = """
const Packets = [__DATA__];
const Decode = JSON.parse;
let Sum = 0;
function Batch(I) {
    const Start = process.hrtime.bigint();
    for(let Round=0;Round<4;Round++) {
        for(const Text of Packets) {
            const P = Decode(Text);
            Sum += P.s + P.t.length + P.d.guild_id.length;
        }
    }
    const Took = Number(process.hrtime.bigint()-Start);
    if(I>32) console.log('[Bench:Us]',Took/256000);
    if(I<160) setImmediate(Batch,I+1);
    else console.log('[Bench:Sum]',Sum);
}
setImmediate(Batch,1);
"""


def Run(Client, Source, Expected):
    with tempfile.TemporaryDirectory(prefix='Parser-') as Folder:
        if Client == 'LUI':
            Project = FreshProject(Folder,None)
            (Project/'Src/Main.luau').write_text(Luau.replace('__DATA__',Source),encoding='utf-8')
            Command = [Args.host,'--project',Project/'lui.json','--grant','network.client',
                       '--http-origin','http://127.0.0.1:12345','--context',
                       '--poll-ms','1','--timeout-ms','30000','--diagnostics','development']
        else:
            Script = Path(Folder)/'Parse.cjs'
            Script.write_text(Node.replace('__DATA__',Source),encoding='utf-8')
            Command = [Args.node,Script]
        Result = subprocess.run(Command,capture_output=True,encoding='utf-8',timeout=35)
        Output = Result.stdout
        assert Result.returncode==0, (Output[-700:],Result.stderr[:600])
        Times = GetTimes(Output,'Us')
        assert len(Times)==128 and GetTimes(Output,'Sum')==[Expected],Output[-500:]
        return dict(Client=Client,MeanUs=sum(Times)/128,BatchUsPerEvent=Summary(Times),Checksum=Expected)


if __name__ == '__main__':
    Parser = argparse.ArgumentParser()
    Parser.add_argument('--host',required=True)
    Parser.add_argument('--node',required=True)
    Parser.add_argument('--output',type=Path,required=True)
    Parser.add_argument('--runs',type=int,default=4)
    Args = Parser.parse_args()
    Rows = []
    for Shape in ('Small','Embed','Guild','Rich','Mixed'):
        Cases = []
        Total = 0
        for I in range(1,65):
            Name,D = Event(I,Shape=='Mixed')[:2] if Shape in ('Rich','Mixed') else ('MESSAGE_CREATE',Message(I,Shape))
            Cases.append(Packet(lambda _,Body:Body.decode(),0,D,Name,I+5))
            Total += I+5+len(Name)+len(D['guild_id'])
        Source = ',\n'.join(json.dumps(Text,ensure_ascii=False) for Text in Cases)
        Digest = hashlib.sha256(''.join(Cases).encode()).hexdigest()
        for Index in range(Args.runs):
            for Client in (('LUI','Node') if Index%2==0 else ('Node','LUI')):
                Row = Run(Client,Source,Total*640)
                Row.update(Profile=Shape,Run=Index+1,Sha256=Digest)
                Rows.append(Row)
                print('[Bench:Decode]',Shape,Client,round(Row['MeanUs'],3))
                Args.output.write_text(json.dumps(Rows,indent=2),encoding='utf-8')
