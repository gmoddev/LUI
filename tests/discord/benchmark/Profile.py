"""Measure the live Gateway path in disposable client copies. Never used for ranking."""
import argparse
import json
from pathlib import Path
import statistics

from Compare import Fixture, GetTimes, Sha, Trial
from Workloads import Profiles


class GatewayProbe:
    @staticmethod
    def Instrument(Project, Plan):
        Target = Project / 'Vendor/Discord/Gateway.luau'
        Source = Target.read_text(encoding='utf-8')

        def Insert(Point, Replacement):
            nonlocal Source
            if Source.count(Point) != 1:
                raise ValueError(f'Expected one probe point at {Point}')
            Source = Source.replace(Point, Replacement)

        Start = """
        local Clock = app:GetService('PerformanceService')
        local Seen, Parse, Enqueue, Inside, Between = 0, 0, 0, 0, 0
        local Last = 0"""
        if 'Packet = ReceiveJson(Socket, Decode)' in Source:
            Insert('while not Stopped do\n            local Packet: any', Start + """
        while not Stopped do
            local ReceivedAt: number
            local Packet: any""")
            Insert('Packet = ReceiveJson(Socket, Decode)', 'Packet = ReceiveJson(Socket, Decode)\n                ReceivedAt = Clock:GetTime()')
            Insert('local Frame = Receive(Socket)', 'local Frame = Receive(Socket)\n                ReceivedAt = Clock:GetTime()')
            Parsed = 'if ReceiveJson then ReceivedAt else Clock:GetTime()'
        else:
            Receive = 'Receive(Socket)' if 'local Receive = Socket.ReceiveAsync' in Source else 'Socket:ReceiveAsync()'
            Insert('while not Stopped do\n            local Frame = ' + Receive, Start + f"""
        while not Stopped do
            local Frame = {Receive}
            local ReceivedAt = Clock:GetTime()""")
            Parsed = 'Clock:GetTime()'
        Insert('local Op, Data = Packet.op, Packet.d', f"""local ParsedAt = {Parsed}
            local Op, Data = Packet.op, Packet.d""")
        Insert('Dispatch(Packet.t, Data)', f"""Dispatch(Packet.t, Data)
                if Packet.t == 'MESSAGE_CREATE' then
                    local Now = Clock:GetTime()
                    Seen += 1
                    if Seen > {Plan.Warm} then
                        Parse += ParsedAt - ReceivedAt
                        Enqueue += Now - ParsedAt
                        if Seen % {Plan.Batch} ~= 1 then Inside += ReceivedAt - Last
                        elseif Seen > {Plan.Warm + 1} then Between += ReceivedAt - Last end
                    end
                    Last = Now
                    if Seen == {Plan.Warm + Plan.Count} then
                        print(string.format('[Bench:Segments] %.6f %.6f %.6f %.6f', Parse, Enqueue, Inside, Between))
                    end
                end""")
        Target.write_text(Source, encoding='utf-8', newline='\n')

    @staticmethod
    def Read(Output, Plan):
        Decode, Dispatch, Inside, Between = GetTimes(Output, 'Segments')
        Groups = Plan.Count // Plan.Batch
        assert Groups > 1 and min(Dispatch, Inside, Between) > 0 and Decode >= 0
        Result = {
            'Dispatch': round(Dispatch * 1000 / Plan.Count, 4),
            'InsideGap' if Decode else 'InsideWithDecode': round(Inside * 1000 / (Plan.Count - Groups), 4),
            'BoundaryGap' if Decode else 'BoundaryWithDecode': round(Between * 1000 / (Groups - 1), 4),
        }
        if Decode:
            Result['Decode'] = round(Decode * 1000 / Plan.Count, 4)
        return Result


def Main():
    if not __debug__:
        raise RuntimeError('Profiling requires Python assertions')
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--host', required=True, type=Path)
    Parser.add_argument('--previous', type=Path)
    Parser.add_argument('--runs', type=int, default=3)
    Parser.add_argument('--output', type=Path, required=True)
    Args = Parser.parse_args()
    Args.checker = None
    Args.idle = 0.2
    if Args.runs < 1:
        Parser.error('At least one run is required')
    Results = {'Host': Sha(Args.host), 'Runtime': Sha(Args.host.with_name('LuiRuntime.dll')),
               'Archive': Sha(Args.previous) if Args.previous else None, 'Profiles': {}}
    for Name, Plan in Profiles().items():
        if Plan.Offered:
            continue
        Wires, Digest = Plan.Prepare(Fixture.Frame)
        Samples = []
        for _ in range(Args.runs):
            Record = Trial(Args, 'Previous' if Args.previous else 'LUI', Plan, Wires, GatewayProbe)
            Samples.append(Record['ProfileUs'])
        Medians = {Key: statistics.median(Sample[Key] for Sample in Samples) for Key in Samples[0]}
        Results['Profiles'][Name] = {'EventsPerRun': Plan.Count, 'Group': Plan.Batch, 'Sha256': Digest,
                                     'SamplesUs': Samples, 'MediansUs': Medians}
        print(f'[Discord:Profile] {Name} {Medians}', flush=True)
    Args.output.parent.mkdir(parents=True, exist_ok=True)
    Args.output.write_text(json.dumps(Results, indent=2) + '\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    Main()
