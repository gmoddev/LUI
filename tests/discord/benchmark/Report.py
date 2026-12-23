"""Validate and summarize a complete paired run without importing Windows-only counters."""
import argparse
import csv
import json
import math
from pathlib import Path
import statistics


Metrics = (
    'EventsPerSecond', 'ListenerPerSecond', 'CpuPercentOneCore', 'CpuUsPerEvent', 'CyclesPerEvent',
    'IdleCpuPercentOneCore', 'IdleWorkingMiB', 'WorkingMiB', 'PeakWorkingMiB', 'PrivateMiB',
    'LaunchToIdleMs', 'HandlerMs.P50', 'HandlerMs.P95', 'HandlerMs.P99',
    'BatchRoundTripMs.P50', 'BatchRoundTripMs.P95', 'BatchRoundTripMs.P99',
    'OutboundMs.P50', 'OutboundMs.P95', 'OutboundMs.P99', 'ReplyMs.P50', 'ReplyMs.P95', 'ReplyMs.P99',
    'SendJitterMs.P50', 'SendJitterMs.P95', 'SendJitterMs.P99',
)


def Metric(Trial, Name):
    Value = Trial
    for Key in Name.split('.'):
        if Key not in Value:
            return None
        Value = Value[Key]
    if not math.isfinite(Value):
        raise ValueError(f'Invalid {Name}')
    return Value


def VerifyWorkloads(Source, Reference):
    """Check that the application, wire bytes, measurement tools and run order match."""
    Summarize(Reference)
    for Key in ('ProcessorName', 'Processors', 'System', 'QpcHz', 'Python', 'Node', 'DiscordJs',
                'Clients', 'Profiles', 'Runs', 'Quick', 'IdleSeconds', 'Workloads'):
        if Source[Key] != Reference[Key]:
            raise ValueError(f'Comparison mismatch in {Key}')

    def Order(Data):
        return [(T['Profile'], T['Client'], T['Run']) for T in Data['Trials']]

    if Order(Source) != Order(Reference):
        raise ValueError('Comparison mismatch in trial order')
    Files = ('Client.luau', 'Client.cjs', 'Peer.py', 'Counters.py', 'Workloads.py', 'package-lock.json')
    if any('Shards' in Plan for Plan in Source['Workloads'].values()):
        Files += ('Partitions.luau', 'Partitions.cjs', 'Partitions.py')
    if 'Diverse' in Source['Profiles']:
        Files += ('Diverse.py',)
    for Key in ('examples/headless-websocket/Fixture.py', *(f'tests/discord/benchmark/{Name}' for Name in Files)):
        if Source['Source'][Key] != Reference['Source'][Key]:
            raise ValueError(f'Comparison mismatch in {Key}')
    print(f'[Discord:Report] Matched all {len(Source["Profiles"])} workloads, trial order and {len(Files) + 1} inputs')


def Summarize(Source):
    Clients, Profiles, Runs = Source['Clients'], Source['Profiles'], Source['Runs']
    Expected = {(Name, Client, N) for Name in Profiles for Client in Clients for N in range(1, Runs + 1)}
    Trials = Source['Trials']
    Keys = {(T['Profile'], T['Client'], T['Run']) for T in Trials}
    if Keys != Expected or len(Keys) != len(Trials) or not Trials:
        raise ValueError('Incomplete or duplicated benchmark trials')
    for Trial in Trials:
        Work = Source['Workloads'][Trial['Profile']]
        if Trial['Events'] != Work['Count'] or Trial['EventsPerSecond'] <= 0 or Trial['MemorySamples'] < 2:
            raise ValueError('Invalid sample count or rate')
        Required = ['HandlerMs', 'SendJitterMs' if Work['Offered'] else 'BatchRoundTripMs']
        if Trial['Profile'] == 'Reply':
            Required.extend(['ReplyMs', 'OutboundMs'])
        for Group in Required:
            Values = Trial[Group]
            if not Values['P50'] <= Values['P95'] <= Values['P99'] <= Values['Max']:
                raise ValueError(f'Invalid percentile order for {Group}')
    Rows = {}
    for Name in Profiles:
        for Client in Clients:
            Selected = [T for T in Trials if T['Client'] == Client and T['Profile'] == Name]
            Row = {'Profile': Name, 'Client': Client, 'Runs': Runs, 'EventsPerRun': Selected[0]['Events']}
            for Key in Metrics:
                Values = [Metric(T, Key) for T in Selected]
                if None not in Values:
                    Row[Key] = round(statistics.median(Values), 6)
                elif any(Value is not None for Value in Values):
                    raise ValueError(f'Missing {Key} in one run')
            Row.update(MinEventsPerSecond=min(T['EventsPerSecond'] for T in Selected),
                       MaxEventsPerSecond=max(T['EventsPerSecond'] for T in Selected))
            Rows[Name, Client] = Row
    return Rows


def Markdown(Source, Rows, Input, Csv, Method='../README.md'):
    Labels = {'Previous': 'LUI ' + Source.get('PreviousVersion', 'earlier'),
              'LUI': 'LUI ' + Source.get('ClientVersion', '0.3.0'),
              'Default': 'discord.js', 'NoMessages': 'discord.js / no messages cached'}
    Clients, Profiles = Source['Clients'], Source['Profiles']
    Sharded = any('Shards' in Plan for Plan in Source['Workloads'].values())
    Lines = []
    Write = Lines.append
    Titles = {'Feedback': '# Listener acknowledgment interval on Windows x64',
              'Soak': '# Sustained Discord client memory on Windows x64'}
    Write(Titles.get(Source.get('Mode'), '# Automatic sharding on Windows x64' if Sharded
                     else '# Discord client measurements on Windows x64'))
    Write('')
    if Source['Quick']:
        Write('**Smoke run only.** The reduced workload has little warmup. Do not use this file for ranking.')
        Write('')
    Total = sum(T['Events'] for T in Source['Trials'])
    Write(f"{Source['StartedUtc'][:10]} UTC · {Source['ProcessorName']} · {Source['System']} · "
          f"Node {Source['Node']} · discord.js {Source['DiscordJs']} · Python {Source['Python']}")
    Write('')
    Write(f"{Total:,} measured events across {len(Source['Trials'])} fresh client processes. "
          f"Each cell is the median of {Source['Runs']} runs per client and workload. "
          "For percentiles, the median is taken across the run-level percentiles. "
          "All clients had to deliver every event in order within each shard.")
    Write('')
    Write(f'[Raw trials and hashes]({Input.name}) · [Summary CSV]({Csv.name}) · [Method and reproduction]({Method})')
    Write('')
    Write('## Throughput and handler latency')
    Write('')
    if Source.get('Mode') == 'Soak':
        Write('Each process handled 1,048,576 consecutive guild messages. The measured window covers only the '
              'last 32,768. Peak working set includes the first 1,015,808 messages. Each listener used the same '
              'timing arrays as the primary comparison. Client order rotated across three runs.')
        Write('')
    elif Source.get('Mode') == 'Feedback':
        Write('Every row uses the primary guild frame stream. Only the number of messages per listener acknowledgment '
              'changes. The primary comparison uses eight. More messages per group can raise both throughput and '
              'the time spent waiting behind earlier messages.')
        Write('')
    elif Sharded:
        Digests = {Value['PayloadSha256'] for Value in Source['Workloads'].values() if 'Shards' in Value}
        if len(Digests) != 1:
            raise ValueError('Inconsistent sharding payloads')
        Write('The Gateway recommends one or four shards for the same four guilds. The peer sends one event per '
              'guild every 8 ms. The aggregate target is 500/s. Only the Gateway sequence numbers differ. '
              'The listener checks guild ownership and per-guild order. The runner checks monotonic times per shard.')
        Write('')
        Write(f"Message body SHA-256 across configurations `{next(iter(Digests))}`.")
        Write('')
    else:
        Write('Burst groups wait for a receipt from the final listener. Paced tests have a fixed send rate.')
        Write('')
    Write('Handler timing starts at the peer and stops on entry to the application callback. All times are in milliseconds.')
    Write('')
    Write('| Workload | Client | Events/s | Run range | p50 | p95 | p99 |')
    Write('| --- | --- | ---: | ---: | ---: | ---: | ---: |')
    for (Name, Client), R in Rows.items():
        Places = 2 if Source['Workloads'][Name]['Offered'] else 0
        Write(f"| {Name} | {Labels[Client]} | {R['EventsPerSecond']:,.{Places}f} | "
              f"{R['MinEventsPerSecond']:,.{Places}f}–{R['MaxEventsPerSecond']:,.{Places}f} | "
              f"{R['HandlerMs.P50']:.3f} | {R['HandlerMs.P95']:.3f} | {R['HandlerMs.P99']:.3f} |")
    Write('')
    Write('## Client CPU and memory')
    Write('')
    Write('CPU is a percentage of one logical processor summed across client threads. '
          'The process CPU counter advances in coarse increments on this machine. '
          'Use the cycle counts alongside light-load CPU estimates. Working set and private commit are different measures. '
          'Peak is the process high-water mark through the end of the measured stream, including startup.')
    Write('')
    Write('| Workload | Client | CPU % | CPU µs/event | Cycles/event | Working MiB | Peak MiB | Private MiB |')
    Write('| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |')
    for (Name, Client), R in Rows.items():
        Write(f"| {Name} | {Labels[Client]} | {R['CpuPercentOneCore']:.2f} | {R['CpuUsPerEvent']:.2f} | "
              f"{R['CyclesPerEvent']:,.0f} | {R['WorkingMiB']:.2f} | {R['PeakWorkingMiB']:.2f} | {R['PrivateMiB']:.2f} |")
    Write('')
    if 'Reply' in Profiles:
        Write('## Ping to Pong')
        Write('')
        Write('Milliseconds from the synthetic Gateway send to the HTTP peer receiving the request headers '
              'and to the client receiving the successful REST result. Both use a real HTTP connection on loopback.')
        Write('')
        Write('| Client | HTTP p50 | HTTP p95 | HTTP p99 | Result p50 | Result p95 | Result p99 |')
        Write('| --- | ---: | ---: | ---: | ---: | ---: | ---: |')
        for Client in Clients:
            R = Rows['Reply', Client]
            Values = [R[f'{Group}.P{Q}'] for Group in ('OutboundMs', 'ReplyMs') for Q in (50, 95, 99)]
            Write(f'| {Labels[Client]} | ' + ' | '.join(f'{X:.3f}' for X in Values) + ' |')
        Write('')
    Write('## Idle interval and startup')
    Write('')
    Write(f"Each process idled for {Source['IdleSeconds']:g} seconds after a Gateway probe. "
          "Medians below use all processes per client. The launch interval includes the peer’s 100 ms settling delay. "
          "A zero CPU sample can reflect counter resolution.")
    Write('')
    Write('| Client | Launch to idle ms | Idle CPU % | Idle working MiB |')
    Write('| --- | ---: | ---: | ---: |')
    for Client in Clients:
        Values = [T for T in Source['Trials'] if T['Client'] == Client]
        Measures = (statistics.median(T[Key] for T in Values)
                    for Key in ('LaunchToIdleMs', 'IdleCpuPercentOneCore', 'IdleWorkingMiB'))
        Write(f'| {Labels[Client]} | ' + ' | '.join(f'{V:.2f}' for V in Measures) + ' |')
    Write('')
    Write('## Inputs')
    Write('')
    Write('The wire hash covers uncompressed, framed messages in order, including warmup. '
          'The mean frame size covers measured messages. Each client received the same bytes per workload.')
    Write('')
    Write('| Workload | Measured | Warmup | Group | Offered/s | Mean bytes | Wire SHA-256 |')
    Write('| --- | ---: | ---: | ---: | ---: | ---: | --- |')
    for Name in Profiles:
        W = Source['Workloads'][Name]
        Write(f"| {Name} | {W['Count']:,} | {W['Warm']:,} | {W['Batch']} | {W['Offered'] or 'burst'} | "
              f"{W['BytesPerEvent']:.2f} | `{W['Sha256']}` |")
    Write('')
    Write(f"* Host `{Source['Host']}`")
    Write(f"* Runtime `{Source['Runtime']}`")
    if Source['Previous']:
        Write(f"* Previous archive `{Source['Previous']}`")
        if 'PreviousHost' in Source:
            Write(f"* Previous host `{Source['PreviousHost']}`")
            Write(f"* Previous runtime `{Source['PreviousRuntime']}`")
    Write('')
    Write('This measures one client process at a time with an uncompressed loopback Gateway. '
          'It excludes Internet delay, TLS, audio and the sender’s CPU time. '
          + ('These fixed-rate runs measure the cost of spreading four guilds across sockets in a single process. '
             'They cannot establish saturation throughput or cross-machine scaling.'
             if Sharded else 'The single-guild burst rate includes waiting for the peer. '
             'Neither the burst rate nor the paced result predicts a live REST send rate.'))
    return '\n'.join(Lines) + '\n'


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('Input', type=Path)
    Parser.add_argument('--same-workloads', type=Path, help='Require identical workloads to this earlier JSON run')
    Parser.add_argument('--method', default='../README.md', help='Relative link to the methodology from the published report')
    Args = Parser.parse_args()
    Source = json.loads(Args.Input.read_bytes())
    Rows = Summarize(Source)
    if Args.same_workloads:
        VerifyWorkloads(Source, json.loads(Args.same_workloads.read_bytes()))
    Csv, Report = Args.Input.with_suffix('.csv'), Args.Input.with_suffix('.md')
    if Args.Input.suffix.lower() != '.json':
        Parser.error('Expected a benchmark JSON document')
    Fields = list(dict.fromkeys(Key for Row in Rows.values() for Key in Row))
    Contents = Markdown(Source, Rows, Args.Input, Csv, Args.method)
    with Csv.open('w', encoding='utf-8', newline='') as File:
        Writer = csv.DictWriter(File, fieldnames=Fields, lineterminator='\n')
        Writer.writeheader()
        Writer.writerows(Rows.values())
    Report.write_text(Contents, encoding='utf-8', newline='\n')
    print(f'[Discord:Report] {len(Source["Trials"])} trials, {len(Rows)} rows, {Csv.name}, {Report.name}')


if __name__ == '__main__':
    Main()
