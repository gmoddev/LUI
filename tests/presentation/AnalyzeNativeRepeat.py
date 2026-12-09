"""Summarize matched native repetitions without pooling run percentiles."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
import statistics

Parser = argparse.ArgumentParser(description=__doc__)
Parser.add_argument('Directory', type=Path)
Arguments = Parser.parse_args()
Root = Arguments.Directory
Plan = json.loads((Root / 'Plan.json').read_text())
Runs = json.loads((Root / 'Runs.json').read_text())
assert len(Runs) == 2 * (Plan['ComparisonPairs'] + Plan['SameBinaryPairs']) and all(Run['Exit'] == 0 and Run['Timeout'] == 'False' for Run in Runs)
Inputs = json.loads((Root / 'Inputs.json').read_text())
assert all(Phase['Lui.WinUI.pri'] == Plan['CorrectedPriSha256'] for Phase in Inputs.values())

def Stats(Values):
    Ordered = sorted(Values)
    return {'Count': len(Ordered), 'MedianMs': statistics.median(Ordered),
            'P95Ms': Ordered[math.ceil(len(Ordered) * .95) - 1],
            'P99Ms': Ordered[math.ceil(len(Ordered) * .99) - 1], 'MaxMs': Ordered[-1]}

Cases = []
for Run in Runs:
    File = Root / Run['Name'] / 'Report.json'
    assert hashlib.sha256(File.read_bytes()).hexdigest() == Run['ReportSha256']
    Report = json.loads(File.read_text())
    Values = Report['LegacyMutationSamplesMs']
    assert len(Values) == Plan['SamplesPerRun'] and Report['FixtureSha256'].lower() == Plan['FixtureSha256']
    assert Report['Scope'] == 'NativeXamlRenderTarget' and Report['Controls'] == 30
    Cases.append({**{Key: Run[Key] for Key in ['Name', 'Phase', 'Kind', 'Pair', 'Side']}, **Stats(Values),
                  'FirstHalf': Stats(Values[:100]), 'SecondHalf': Stats(Values[100:]),
                  'SlowestTenSampleIndices': sorted(range(len(Values)), key=lambda Index: Values[Index], reverse=True)[:10],
                  'Os': Report['Os'], 'RuntimeVersion': Report['RuntimeVersion']})
assert len({(Case['Os'], Case['RuntimeVersion']) for Case in Cases}) == 1

def Intervals(Values):
    Generator = random.Random(9608)
    Boot = sorted(statistics.median(Generator.choices(Values, k=len(Values))) for _ in range(20000))
    return {'MedianMs': statistics.median(Values), 'MinimumMs': min(Values), 'MaximumMs': max(Values),
            'BootstrapMedian95PercentIntervalMs': [Boot[499], Boot[19499]], 'Resamples': 20000, 'Seed': 9608}

Comparisons, Controls = [], []
for Kind, Count in [('Comparison', Plan['ComparisonPairs']), ('SameBinary', Plan['SameBinaryPairs'])]:
    for Pair in range(1, Count + 1):
        Members = [Case for Case in Cases if Case['Kind'] == Kind and Case['Pair'] == Pair]
        assert len(Members) == 2
        if Kind == 'Comparison':
            Baseline = next(Case for Case in Members if Case['Phase'] == 'Baseline')
            Candidate = next(Case for Case in Members if Case['Phase'] == 'Candidate')
            Allowance = max(.2, .1 * Baseline['P95Ms'])
            Delta = Candidate['P95Ms'] - Baseline['P95Ms']
            Comparisons.append({'Pair': Pair, 'Order': [Case['Phase'] for Case in Members],
                                'BaselineP95Ms': Baseline['P95Ms'], 'CandidateP95Ms': Candidate['P95Ms'],
                                'DeltaP95Ms': Delta, 'AllowanceMs': Allowance, 'ExcessMs': Delta - Allowance,
                                'WithinBudget': Delta <= Allowance,
                                'DeltaMedianMs': Candidate['MedianMs'] - Baseline['MedianMs']})
        else:
            assert Members[0]['Phase'] == Members[1]['Phase']
            Controls.append({'Pair': Pair, 'Phase': Members[0]['Phase'],
                             'FirstP95Ms': Members[0]['P95Ms'], 'SecondP95Ms': Members[1]['P95Ms'],
                             'DeltaP95Ms': Members[1]['P95Ms'] - Members[0]['P95Ms']})
Cohort = Plan.get('CohortKind', 'Diagnostic' if 'EnvironmentChange' in Plan else 'Primary')
Summary = {'Scope': Plan['Scope'], 'Cases': Cases, 'ComparisonPairs': Comparisons, 'SameBinaryPairs': Controls,
           'Cohort': Cohort, 'PrimaryAcceptanceProfile': Cohort == 'Primary',
           'PairedP95Deltas': Intervals([Pair['DeltaP95Ms'] for Pair in Comparisons]),
           'PairedMedianDeltas': Intervals([Pair['DeltaMedianMs'] for Pair in Comparisons]),
           'BudgetExcess': Intervals([Pair['ExcessMs'] for Pair in Comparisons]),
           'SameBinaryP95Variance': Intervals([Pair['DeltaP95Ms'] for Pair in Controls]) if Controls else None,
           'BudgetBreaches': sum(not Pair['WithinBudget'] for Pair in Comparisons),
           'AllPairsWithinBudget': all(Pair['WithinBudget'] for Pair in Comparisons),
           'OriginalFailuresSuperseded': False, 'CausalAttributionEstablishedByThisAnalysisAlone': False}
(Root / 'Summary.json').write_text(json.dumps(Summary, indent=2))
print(json.dumps({Key: Value for Key, Value in Summary.items() if Key not in ['Cases', 'ComparisonPairs', 'SameBinaryPairs']}, indent=2))
