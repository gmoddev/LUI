"""Correlate diagnostic observations per mutation; never substitute for acceptance."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import statistics

Parser = argparse.ArgumentParser(description=__doc__)
Parser.add_argument('Directory', type=Path)
Root = Parser.parse_args().Directory
Runs = json.loads((Root / 'Runs.json').read_text())


def Stats(Values):
    Ordered = sorted(Values)
    return {'Count': len(Ordered), 'Median': statistics.median(Ordered),
            'P95': Ordered[math.ceil(.95 * len(Ordered)) - 1], 'Maximum': max(Ordered)}


Cases = []
for Run in Runs:
    Path = Root / Run['Name'] / 'Report.json'
    assert Run['Exit'] == 0 and Run['Timeout'] == 'False'
    assert hashlib.sha256(Path.read_bytes()).hexdigest() == Run['ReportSha256']
    Report = json.loads(Path.read_text())
    assert Report['Controls'] == 30 and Report['FixtureSha256'].lower() == '8ad950ecc8348cd859d29e9146346c72f480c9a2c35a6cf849699416dab1ecd7'
    Values = Report['LegacyMutationSamplesMs']
    assert len(Values) == 200
    Timing = Report['TimingDiagnostic']
    assert Timing['Observed'] == Run['Observed']
    Columns = Timing['Columns']
    Rows = [dict(zip(Columns, Timing['Rows'][Index:Index + len(Columns)]))
            for Index in range(0, len(Timing['Rows']), len(Columns))]
    Case = {Key: Run[Key] for Key in ['Name', 'Pair', 'Phase', 'Observed']}
    Case.update(Workload=Run.get('Workload', 'Combined'), TotalMs=Stats(Values),
                Os=Report['Os'], RuntimeVersion=Report['RuntimeVersion'],
                MaximumSampleIndex=max(range(200), key=Values.__getitem__))
    if Rows:
        assert len(Rows) == 201 and [Row['Iteration'] for Row in Rows] == list(range(201))
        Measured = Rows[1:]
        for Row in Rows:
            for Name in ['Script', 'Pump', 'Property', 'Arrange']:
                Row[Name + 'Ms'] = Row[Name + 'Ticks'] / Timing['Frequency'] * 1000
            Row['ScriptOutsideCallbacksMs'] = Row['ScriptMs'] - Row['PropertyMs'] - Row['ArrangeMs']
            if 'PresentTicks' in Row:
                Row['PresentMs'] = Row['PresentTicks'] / Timing['Frequency'] * 1000
                Row['ScriptOutsideCallbacksMs'] -= Row['PresentMs']
            if 'LastLayoutNanoseconds' in Row:
                Row['LastLayoutMs'] = Row['LastLayoutNanoseconds'] / 1000000
        Case['PerMutation'] = Measured
        Case['PhaseMs'] = {Name: Stats([Row[Name] for Row in Measured])
                           for Name in ['ScriptMs', 'PumpMs', 'PropertyMs', 'ArrangeMs', 'ScriptOutsideCallbacksMs'] + (['PresentMs'] if 'PresentTicks' in Columns else [])}
        Case['CountAndAllocation'] = {Name: Stats([Row[Name] for Row in Measured])
                                       for Name in ['PropertyCount', 'ArrangeCount', 'StyleCount', 'StyleCharacters', 'ManagedAllocatedBytes'] + (['PresentCount'] if 'PresentTicks' in Columns else [])}
        Case['Collections'] = [Row for Row in Measured if any(Row[Name] for Name in ['Gen0Collections', 'Gen1Collections', 'Gen2Collections'])]
        Case['MaximumSampleObservation'] = Measured[Case['MaximumSampleIndex']]
        if 'LastLayoutNanoseconds' in Columns:
            Case['LastLayoutMs'] = Stats([Row['LastLayoutMs'] for Row in Measured])
            Case['LayoutPassDeltas'] = dict(Counter(Rows[Index]['LayoutPasses'] - Rows[Index - 1]['LayoutPasses'] for Index in range(1, len(Rows))))
    Cases.append(Case)
assert len({(Case['Os'], Case['RuntimeVersion']) for Case in Cases}) == 1
Pairs = []
for Workload in sorted({Case['Workload'] for Case in Cases}):
    for Observed in [False, True]:
        for Pair in sorted({Case['Pair'] for Case in Cases}):
            Members = [Case for Case in Cases if (Case['Workload'], Case['Observed'], Case['Pair']) == (Workload, Observed, Pair)]
            if not Members:
                continue
            assert len(Members) == 2
            Baseline = next(Case for Case in Members if Case['Phase'] == 'Baseline')
            Candidate = next(Case for Case in Members if Case['Phase'] == 'Candidate')
            Item = {'Workload': Workload, 'Observed': Observed, 'Pair': Pair,
                    'DeltaMedianMs': Candidate['TotalMs']['Median'] - Baseline['TotalMs']['Median'],
                    'DeltaP95Ms': Candidate['TotalMs']['P95'] - Baseline['TotalMs']['P95']}
            if Observed:
                Item['PhaseMedianDeltasMs'] = {Name: Candidate['PhaseMs'][Name]['Median'] - Baseline['PhaseMs'][Name]['Median'] for Name in Baseline['PhaseMs']}
            Pairs.append(Item)
Summary = {'DiagnosticOnly': True, 'ProductionAcceptance': False,
           'Scope': 'Original fixture in isolated managed source copies, frozen native DLLs; no runtime implementation change',
           'Cases': Cases, 'Pairs': Pairs,
           'Limitations': ['Phase p95 values are not summed.', 'Callbacks exclude native marshalling and other interop work.',
                           'CLR collections are process-wide; allocations cover the owner thread only.',
                           'Public stats queries, when present, run after measurements and perturb this diagnostic cohort.',
                           'A collection at the maximum sample does not explain a 200-sample p95 breach.',
                           'LastLayoutMs is the latest pass, not an additional disjoint script phase; verify pass deltas.',
                           'No completed paint or physical feedback measurement.']}
(Root / 'Summary.json').write_text(json.dumps(Summary, indent=2))
print(json.dumps({'Cases': len(Cases), 'DiagnosticOnly': True, 'Pairs': Pairs}, indent=2))
