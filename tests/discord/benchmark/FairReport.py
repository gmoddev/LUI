"""Verify complete, comparable trials and reduce independent process runs to medians."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
from statistics import median

if not __debug__:
    raise RuntimeError('Verification requires assertions')
Parser = argparse.ArgumentParser(description=__doc__)
Parser.add_argument('Folder', type=Path)
Parser.add_argument('--typed', action='store_true', help='Require the new typed accessor variant')
Parser.add_argument('--baseline', type=Path, help='Verify payloads and application output against an earlier run')
Parser.add_argument('--providers', type=Path, help='Verify and reduce a separate TlsComparison.py control')
Parser.add_argument('--repeat', type=Path, help='Validate a balanced 12-run TLS follow-up separately')
Parser.add_argument('--soak', type=Path, help='Primary run used to qualify FairSoak.json')
Args = Parser.parse_args()
Folder = Args.Folder


def Read(Name, Directory=Folder):
    return json.loads((Directory/f'Fair{Name}.json').read_bytes())


def Write(Name, Rows):
    with (Folder/f'Fair{Name}.csv').open('w',newline='',encoding='utf-8') as Stream:
        Writer = csv.DictWriter(Stream,fieldnames=Rows[0].keys(),lineterminator='\n')
        Writer.writeheader()
        Writer.writerows(Rows)


def Group(Rows, Profile, Client, Runs=4):
    Values = [R for R in Rows if R['Client']==Client and R['Profile']==Profile]
    assert sorted(R['Run'] for R in Values)==list(range(1,Runs+1)), (Profile, Client)
    return Values


def Aggregate(Rows, Profile, Client, Runs=4):
    Values = Group(Rows,Profile,Client,Runs)
    Rates = [R['EventsPerSecond'] for R in Values]
    Out = dict(Profile=Profile,Client=Client,MinRate=min(Rates),MaxRate=max(Rates))
    for Key in ('EventsPerSecond','CpuUsPerEvent','CpuPercentOneCore','CyclesPerEvent',
                'WorkingMiB','PeakWorkingMiB','PrivateMiB'):
        Out[Key] = round(median(R[Key] for R in Values),3)
    for Key in ('P50','P95','P99'):
        Out['Handler'+Key+'Ms'] = round(median(R['HandlerMs'][Key] for R in Values),6)
    Out['BatchP95Ms'] = round(median(R['BatchRoundTripMs']['P95'] for R in Values),6)
    return Out


Clients = ['LUI','Default','Direct','NoMessages']
Variants = ['LUI','Channels','IdOnly','Direct']
if Args.typed:
    Clients.append('Typed')
    Variants.append('Typed')
Trials = Read('Plain')+Read('Wire')+Read('Control')
Profiles = ('Rich','Cache','Mixed','TLS','GatewayTLS','Zlib','Both','MixedBoth')
assert len(Trials)==4*len(Profiles)*len(Clients)
Summary = []
for Profile in Profiles:
    Same = [R for R in Trials if R['Profile']==Profile]
    assert len(Same)==4*len(Clients)
    assert len({(R['Sha256'],R['WireBytes'],R['Validation']) for R in Same})==1
    assert all(R['Events']==32768 and R['Warm']==4096 for R in Same)
    for Client in Clients:
        Summary.append(Aggregate(Same,Profile,Client))
for Names in (('Cache','TLS','GatewayTLS','Zlib','Both'),('Mixed','MixedBoth')):
    assert len({(R['Sha256'],R['Validation']) for R in Trials if R['Profile'] in Names})==1
Write('',Summary)

Decodes = Read('Decode')
assert len(Decodes)==40
Parsed = []
for Shape in ('Small','Embed','Guild','Rich','Mixed'):
    assert len({(R['Sha256'],R['Checksum']) for R in Decodes if R['Profile']==Shape})==1
    for Client in ('LUI','Node'):
        Grouped = Group(Decodes,Shape,Client)
        Entry = dict(Profile=Shape,Client=Client,MeanUs=round(median(R['MeanUs'] for R in Grouped),4))
        for Key in ('P50','P95','P99'):
            Entry['Batch'+Key+'UsPerEvent'] = round(median(R['BatchUsPerEvent'][Key] for R in Grouped),4)
        Parsed.append(Entry)
Write('Decode',Parsed)
Tune = Read('Tune')
assert len(Tune)==4*len(Variants)
assert len({(R['Sha256'],R['Validation']) for R in Tune+Trials if R['Profile']=='Cache'})==1
Write('Tune',[Aggregate(Tune,'Cache',Client) for Client in Variants])
if Args.providers:
    Control = json.loads(Args.providers.read_bytes())
    assert set(Control['Runtime']) == {'Portable','Accelerated'} and len(set(Control['Runtime'].values())) == 2
    assert len(Control['Trials']) == 24
    Rows = []
    for Trial in Control['Trials']:
        assert Trial['Client'] == 'LUI'
        Rows.append(dict(Trial,Client=Trial['Provider']))
    Report = []
    for Profile in ('Cache','TLS','GatewayTLS'):
        Same = [R for R in Rows+Trials if R['Profile']==Profile]
        assert len({(R['Sha256'],R['WireBytes'],R['Validation'],R['Warm'],R['Events']) for R in Same})==1
        for Provider in ('Portable','Accelerated'):
            Report.append(Aggregate(Rows,Profile,Provider))
    Write('Providers',Report)
    print('[Bench:Providers] Verified',len(Rows))
if Args.repeat:
    Repeats = json.loads(Args.repeat.read_bytes())
    Order = ['LUI','Default','Typed','NoMessages']
    assert len(Repeats) == 96
    Summary = []
    for Profile in ('TLS','GatewayTLS'):
        Same = [R for R in Repeats+Trials if R['Profile']==Profile]
        assert len({(R['Sha256'],R['WireBytes'],R['Validation'],R['Warm'],R['Events']) for R in Same})==1
        for Run in range(12):
            Sequence = [R['Client'] for R in Repeats if R['Profile']==Profile and R['Run']==Run+1]
            Offset = Run % len(Order)
            assert Sequence == Order[Offset:]+Order[:Offset]
        for Client in Order:
            Summary.append(Aggregate(Repeats,Profile,Client,12))
    Write('Repeat',Summary)
    print('[Bench:Repeat] Verified',len(Repeats))
if Args.soak:
    Soak = Read('Soak')
    Reference = Args.soak.read_bytes()
    assert Soak['Reference']==hashlib.sha256(Reference).hexdigest()
    assert Soak['Runtime']==json.loads(Reference)['Runtime']
    Long = Soak['Trials']
    assert len(Long)==16 and all(R['Profile']=='TLS' and R['Warm']==1015808 and R['Events']==32768 for R in Long)
    assert len({(R['Sha256'],R['WireBytes'],R['Validation']) for R in Long})==1
    assert Long[0]['Validation'].startswith('[Bench:Cache] 1048572 1047776 ')
    Order = ['LUI','Default','Typed','NoMessages']
    for Index in range(4):
        assert [R['Client'] for R in Long if R['Run']==Index+1]==Order[Index:]+Order[:Index]
    Extended = []
    for Client in Order:
        Values = Group(Long,'TLS',Client)
        Entry = Aggregate(Long,'TLS',Client)
        Entry['LargestPeakMiB'] = max(R['PeakWorkingMiB'] for R in Values)
        for Key in ('ActiveEventsPerSecond','ActiveCpuUsPerEvent',
                    *(f'WarmQ{Index}{Metric}' for Metric in ('WorkingMiB','PrivateMiB') for Index in range(1,5))):
            Entry[Key] = round(median(R[Key] for R in Values),3)
        Extended.append(Entry)
    Write('Soak',Extended)
    print('[Bench:TlsSoak] Verified',len(Long))
if Args.baseline:
    for Suite in ('Plain','Wire','Control','Tune','Decode'):
        Fields = ('Profile','Sha256','Checksum') if Suite=='Decode' else (
            'Profile','Sha256','Events','Warm','WireBytes','Validation')
        def Signatures(Rows):
            return {tuple(Row[Key] for Key in Fields) for Row in Rows}
        assert Signatures(Read(Suite))==Signatures(Read(Suite,Args.baseline)), Suite
    print('[Bench:Baseline] All workloads and application checksums match')
print('[Bench:Verified]',len(Trials),len(Decodes),len(Tune))
