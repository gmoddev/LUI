"""Qualify actual pinned SDK against a task-owned synthetic PostgreSQL fixture.

Provisioning/TLS variants are supplied by the external worker runner. No domain
SQL, automatic mutation retries, toolchain installation or real credentials.
"""
import argparse
import copy
import json
from pathlib import Path
import subprocess
import socket
import time
from Harness import Sdk, Program, Hash
from FaultProxy import Proxy
from FixtureControl import Control


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--sdk', required=True, type=Path)
    Parser.add_argument('--profile', required=True, type=Path)
    Parser.add_argument('--output', required=True, type=Path)
    Parser.add_argument('--wrapper-overlay', type=Path, help='Explicit public-wrapper source candidate; subject SDK remains immutable')
    Options = Parser.parse_args()
    Bundle = Sdk(Options.sdk)
    Profile = json.loads(Options.profile.read_text())
    Oracle = Control(Bundle, Profile)
    Report = {'SchemaVersion': 1, 'SdkManifestSha256': Bundle.ManifestHash, 'SourceRevision': Bundle.Manifest['SourceRevision'],
        'HostSha256': Hash(Bundle.Native / ('LuiHeadlessHost' + Bundle.Suffix)), 'Cases': [], 'Scope': 'Synthetic provider faults; not CAD or production qualification',
        'HarnessFiles':{Name:Hash(Path(__file__).with_name(Name)) for Name in ['Foundation.py','Harness.py','FaultProxy.py','FixtureControl.py']},
        'Profile':{K:V for K,V in Profile.items() if K!='PasswordFile'}}
    Options.output.parent.mkdir(parents=True, exist_ok=True)
    def Configure(Project):
        if Options.wrapper_overlay:
            File=Project/'Vendor/PostgreSQL/PostgreSQL.luau';File.write_bytes(Options.wrapper_overlay.read_bytes())
            Lock=json.loads((Project/'Modules.lock.json').read_text())
            next(P for P in Lock['Packages'] if P['Alias']=='PostgreSQL')['Files'][0]['Sha256']=Hash(File)
            (Project/'Modules.lock.json').write_text(json.dumps(Lock))
    if Options.wrapper_overlay:Report['PublicWrapperOverlaySha256']=Hash(Options.wrapper_overlay)
    def Save(): Options.output.write_text(json.dumps(Report, indent=2))
    def SQL(Text):
        return Oracle.SQL(Text)
    def Case(Name, Body, Config=None, Check=None, VmBudget=None, **Arguments):
        def ConfigureCase(Project):
            Configure(Project)
            if VmBudget:
                File=Project/'lui.json';Manifest=json.loads(File.read_text());Manifest['Sandbox']=VmBudget;File.write_text(json.dumps(Manifest))
        Value = Bundle.Run(Program(Body), Config or Profile, Configure=ConfigureCase, **Arguments)
        Passed = Value['Exit'] == 0 and Value['TypesExit'] == 0 and 'NativeResources=0' in Value['Stdout'] and bool(Value['Records'])
        if Check: Passed = Passed and Check(Value)
        Value.update(Name=Name, Passed=Passed)
        if VmBudget:Value['VmBudget']=VmBudget
        Value['Profile']={K:V for K,V in (Config or Profile).items() if K!='PasswordFile'}
        Report['Cases'].append(Value)
        Save()
        print(json.dumps({'Name': Name, 'Passed': Passed}), flush=True)
        return Value
    SQL('CREATE TABLE IF NOT EXISTS foundation_commit(id text PRIMARY KEY); DELETE FROM foundation_commit;')
    Case('exact-typed-results', """Pool:Query("SELECT $1::int8, $2::int8, 12345678901234567890.123456::numeric, true, '2026-12-08T00:00:00Z'::timestamptz, '00112233-4455-6677-8899-aabbccddeeff'::uuid, NULL::text, ''::text",{{Value='9223372036854775807',Oid=20},{Value='-9223372036854775808',Oid=20}},function(R,E)
assert(not E and R.Ok and R.Rows[1][1]=='9223372036854775807' and R.Rows[1][2]=='-9223372036854775808' and R.Rows[1][3]=='12345678901234567890.123456')
assert(R.Rows[1][4]=='t' and R.Columns[1].Oid==20 and R.Columns[3].Oid==1700 and R.Columns[5].Oid==1184 and R.Columns[6].Oid==2950 and R.Rows[1][7]==Json.Null and R.Rows[1][8]=='')
Record({Ok=true});Pool:Close() end)""")
    for Name, Statement in [('row-limit', 'SELECT generate_series(1,100)'), ('field-limit', "SELECT repeat('x',1048576)")]:
        Config = copy.deepcopy(Profile); Config.update(MaxRows=4, MaxResultBytes=4096)
        Case(Name, "Pool:Query(" + json.dumps(Statement) + ",{},function(R,E) assert(not E and not R.Ok and R.Code=='ResultLimit'); Pool:Query('SELECT 8',{},function(V,F) assert(not F and V.Ok and V.Rows[1][1]=='8');Record({Ok=true,Code=R.Code});Pool:Close() end) end)", Config)
    Case('large-ascii-bounded-result', "Pool:Query(\"SELECT repeat('x',262144)\",{},function(R,E) assert(not E and R.Ok and #R.Rows[1][1]==262144);Record({Ok=true,Bytes=#R.Rows[1][1]});Pool:Close() end)",VmBudget={'MaxMemoryBytes':16777216,'MaxInterrupts':10000000})
    Config=copy.deepcopy(Profile);Config['MaxResultBytes']=4096
    Case('escaped-result-still-bounded', "Pool:Query('SELECT repeat(chr(1),1024)',{},function(R,E) assert(not E and not R.Ok and R.Code=='ResultLimit');Pool:Query('SELECT 8',{},function(V,F) assert(not F and V.Ok);Record({Ok=true,Code=R.Code});Pool:Close() end) end)",Config)
    with socket.socket() as Reservation:
        Reservation.bind(('127.0.0.1',0))
        Config = copy.deepcopy(Profile); Config['Port'] = Reservation.getsockname()[1]
        Case('unavailable-at-connect', "Pool:Query('SELECT 1',{},function(R,E) assert(not E and not R.Ok and R.Outcome=='NotSent');Record(R);Pool:Close() end)", Config)
    Case('backend-termination-during-query', "Pool:Query('SELECT pg_terminate_backend(pg_backend_pid())',{},function(R,E) assert(not E and not R.Ok);Record(R);Pool:Query('SELECT 9',{},function(V,F) assert(not F and V.Ok);Record({Recovered=true});Pool:Close() end) end)")
    Case('termination-in-transaction', """Pool:Begin(nil,function(T,R,E) assert(T and not E and R.Ok)
T:Query('SELECT pg_terminate_backend(pg_backend_pid())',{},function(V,F) assert((V and not V.Ok) or F);Record({Terminated=true});T:Close();Pool:Query('SELECT 9',{},function(A,B) assert(not B and A.Ok);Record({Recovered=true});Pool:Close() end) end) end)""")
    for Mode in ['BeforeForward', 'During', 'AfterCommitBeforeAck', 'AfterAckBeforeReset']:
        def CommitBarrier():
            Deadline=time.monotonic()+.5
            while time.monotonic()<Deadline:
                if SQL("SELECT count(*) FROM pg_stat_activity WHERE application_name='LUIPostgreSQL' AND query='COMMIT' AND state='active' AND wait_event='PgSleep';")=='1':return True
                time.sleep(.001)
            return False
        ProxyServer = Proxy(Profile['Port'], Mode, CommitBarrier=CommitBarrier)
        Config = copy.deepcopy(Profile); Config['Port'] = ProxyServer.Port
        if Mode == 'During':
            SQL("CREATE OR REPLACE FUNCTION foundation_delay() RETURNS trigger LANGUAGE plpgsql AS $$ BEGIN PERFORM pg_sleep(0.2); RETURN NEW; END $$; CREATE CONSTRAINT TRIGGER foundation_deferred AFTER INSERT ON foundation_commit DEFERRABLE INITIALLY DEFERRED FOR EACH ROW EXECUTE FUNCTION foundation_delay();")
        try:
            Expected="C and C.Ok and C.Outcome=='Committed' and not Failure" if Mode=='AfterAckBeforeReset' else "C and not C.Ok and C.Outcome=='Unknown'"
            Value = Case('commit-loss-' + Mode, """Pool:Begin(nil,function(T,R,E) assert(T and not E and R.Ok)
T:Query('INSERT INTO foundation_commit VALUES ($1)',{{Value=""" + json.dumps(Mode) + """,Oid=25}},function(V,F) assert(not F and V.Ok)
T:Commit(function(C,Failure) Record({Result=C or Json.Null,Failure=Failure or Json.Null});assert("""+Expected+""");Pool:Close() end) end) end)""", Config)
            time.sleep(.3)
            Value['ProxyEvents'] = ProxyServer.Events
            Value['StoredRows'] = int(SQL("SELECT count(*) FROM foundation_commit WHERE id='" + Mode + "';"))
            Value['CommitParseCount'] = sum(X['Name']=='CommitParseObserved' for X in ProxyServer.Events)
            Value['Passed'] = Value['Passed'] and Value['CommitParseCount']==1
            if Mode == 'BeforeForward': Value['Passed'] = Value['Passed'] and Value['StoredRows']==0
            if Mode == 'AfterCommitBeforeAck': Value['Passed'] = Value['Passed'] and Value['StoredRows']==1 and any(X['Name']=='ServerCommitAcknowledged' for X in ProxyServer.Events)
            if Mode == 'AfterAckBeforeReset': Value['Passed'] = Value['Passed'] and Value['StoredRows']==1 and any(X['Name']=='ClientResetAfterCommitProof' for X in ProxyServer.Events)
            if Mode == 'During': Value['Passed'] = Value['Passed'] and any(X['Name']=='CommitExecutionBarrierObserved' for X in ProxyServer.Events)
            Save()
        finally:
            ProxyServer.Close()
            if Mode == 'During': SQL('DROP TRIGGER foundation_deferred ON foundation_commit;')
    SQL("CREATE CONSTRAINT TRIGGER foundation_deferred AFTER INSERT ON foundation_commit DEFERRABLE INITIALLY DEFERRED FOR EACH ROW EXECUTE FUNCTION foundation_delay();")
    try:
        Case('canceled-commit-explicit-uncertainty', """Pool:Begin(nil,function(T,R,E) assert(T and not E and R.Ok)
T:Query("INSERT INTO foundation_commit VALUES ('CancelCommit')",{},function(V,F) assert(not F and V.Ok)
local Request=T:Commit(function(C,Failure) Record({Result=C or Json.Null,Failure=Failure or Json.Null});assert(C and not C.Ok and C.Outcome=='Unknown' and Failure=='Canceled');Pool:Close() end)
task.delay(0.03,function() Request:Cancel() end)
end) end)""")
    finally:
        SQL('DROP TRIGGER foundation_deferred ON foundation_commit;')
    Case('cancel-completion-races-and-recovery', """local Done,Ok,Canceled=0,0,0
local function Recover()
local Started=os.clock();local Deadline=Started+2;local Initial=nil
local function Observe()
Pool:GetStats(function(S,E)
if not Initial then Initial=S end
if not E and S.Pending>0 and os.clock()<Deadline then task.delay(0.01,Observe);return end
Record({Completed=Done,Ok=Ok,Canceled=Canceled,Initial=Initial,Stats=S,Failure=E,RetirementWaitMs=(os.clock()-Started)*1000})
assert(not E and S.Pending==0 and S.Connections<=2)
Pool:Query('SELECT 42',{},function(R,F) Record({Stage='Recovery',Result=R,Failure=F});assert(not F and R.Ok and R.Rows[1][1]=='42');Pool:Close() end)
end)
end
Observe()
end
local function Run(Index)
if Index>24 then Recover();return end
local Calls=0
local Request=Pool:Query('SELECT pg_sleep(0.015)',{},function(R,E)
Calls+=1;if Calls~=1 or not (E=='Canceled' or (not E and R.Ok)) then Record({Stage='UnexpectedCompletion',Index=Index,Calls=Calls,Result=R,Failure=E}) end
assert(Calls==1);assert(E=='Canceled' or (not E and R.Ok));if E then Canceled+=1 else Ok+=1 end;Done+=1;task.defer(function() Run(Index+1) end) end)
task.delay((Index%3)*0.015,function() Request:Cancel() end)
end
Run(1)""")
    Config=copy.deepcopy(Profile);Config['TimeoutMs']=100
    Case('cancel-operation-deadline-races', """local Done,Ok,Canceled,Expired=0,0,0,0
local function Run(Index)
if Index>12 then Record({Completed=Done,Ok=Ok,Canceled=Canceled,Expired=Expired});Pool:Close();return end
local Calls=0;local Sleep=if Index%3==1 then '0.2' elseif Index%3==2 then '0.08' else '0.03'
local Request=Pool:Query('SELECT pg_sleep('..Sleep..')',{},function(R,E)
Calls+=1;Record({Index=Index,Calls=Calls,Result=R,Failure=E})
local ServerDeadline=not E and R and not R.Ok and R.Code=='SqlError' and R.SqlState=='57014' and R.Outcome=='KnownFailure'
assert(Calls==1 and (E=='Canceled' or E=='DeadlineExceeded' or ServerDeadline or (not E and R.Ok)))
if E=='Canceled' then Canceled+=1 elseif E=='DeadlineExceeded' or ServerDeadline then Expired+=1 else Ok+=1 end
Done+=1;task.defer(function() Run(Index+1) end)
end)
task.delay(if Index%3==2 then 0.08 else 0.11,function() Request:Cancel() end)
end
Run(1)""",Config)
    Case('pool-exhaustion-and-recovery', """local Left,Blocked,Ok=12,0,0
for _=1,12 do Pool:Query('SELECT pg_sleep(0.03)',{},function(R,E)
if E=='WouldBlock' then Blocked+=1 else assert(not E and R.Ok);Ok+=1 end
Left-=1;if Left==0 then assert(Blocked>0 and Ok>0);Pool:Query('SELECT 10',{},function(A,B) assert(not B and A.Ok);Record({Ok=Ok,Refused=Blocked});Pool:Close() end) end end) end""")
    Case('shutdown-with-outstanding-database-work', """local Service=require('@Service/Service');Service.Ready()
for _=1,4 do Pool:Query('SELECT pg_sleep(10)',{},function() end) end
Service.OnStopping(function() Pool:Close() end)
task.delay(0.05,function() Service.Stop() end)
Record({OutstandingAtStop=4})""", Arguments=('--service','--shutdown-timeout-ms','2000'))
    Report['Passed'] = all(Case['Passed'] for Case in Report['Cases'])
    Save()
    raise SystemExit(0 if Report['Passed'] else 1)


if __name__ == '__main__': Main()
