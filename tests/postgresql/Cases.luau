--!strict
local PostgreSQL = require('@PostgreSQL/PostgreSQL')
local Json = require('@Json/Json')
local Pool: any = nil
local Transaction: any = nil
local Cases: {{Name: string, Run: (() -> ()) -> ()}} = {}
local function Case(Name: string, Run: (() -> ()) -> ()) table.insert(Cases, {Name=Name,Run=Run}) end
local function Query(Sql: string, Parameters: any?, Check: (any) -> (), Next: () -> ())
    Pool:Query(Sql, Parameters or {}, function(Result: any, Failure: string?)
        assert(Result and not Failure, Failure); Check(Result); Next()
    end)
end
Case('host-registration-and-owned-pool', function(Next)
    PostgreSQL.Open('Qualification', function(Opened, Failure)
        assert(Opened and not Failure, Failure); Pool=Opened; Next()
    end)
end)
Case('parameters-exact-int64-null-unicode-bytea', function(Next)
    Query('SELECT $1::int8, $2::text, NULL::text, $3::bytea', {
        {Value='9223372036854775807',Oid=20},
        {Value="SYNTHETIC_SQL_CANARY'); DROP TABLE qualification; -- μ",Oid=25},
        {Value='\\x610062',Oid=17}}, function(Result)
        assert(Result.Ok and Result.Rows[1][1]=='9223372036854775807')
        assert(Result.Rows[1][2]=="SYNTHETIC_SQL_CANARY'); DROP TABLE qualification; -- μ")
        assert(Result.Rows[1][3]==Json.Null and Result.Rows[1][4]=='\\x610062' and Result.Columns[1].Oid==20)
    end, Next)
end)
Case('synthetic-schema', function(Next)
    Query('DROP TABLE IF EXISTS qualification', {}, function(Result) assert(Result.Ok) end, function()
        Query('CREATE TABLE qualification (id int PRIMARY KEY, value text)', {}, function(Result) assert(Result.Ok) end, Next)
    end)
end)
Case('exclusive-transaction-rollback', function(Next)
    Pool:Begin({Isolation='Serializable'}, function(Opened: any, Result: any, Failure: string?)
        assert(Opened and Result.Ok and not Failure); Transaction=Opened
        Transaction:Query('INSERT INTO qualification VALUES ($1,$2)', {{Value='1',Oid=23},{Value='rollback',Oid=25}}, function(Insert: any, Why: string?)
            assert(Insert.Ok and not Why)
            Transaction:Rollback(function(Rollback: any, Error: string?)
                assert(not Error and Rollback.Ok and Rollback.Outcome=='RolledBack')
                Query('SELECT count(*) FROM qualification', {}, function(Value) assert(Value.Rows[1][1]=='0') end, Next)
            end)
        end)
    end)
end)
Case('exclusive-transaction-commit', function(Next)
    Pool:Begin(nil, function(Opened: any, Result: any, Failure: string?)
        assert(Opened and Result.Ok and not Failure); Transaction=Opened
        Transaction:Query("INSERT INTO qualification VALUES (1,'commit')", {}, function(Insert: any, Why: string?)
            assert(Insert.Ok and not Why)
            Transaction:Commit(function(Commit: any, Error: string?)
                assert(not Error and Commit.Ok and Commit.Outcome=='Committed')
                Query('SELECT count(*) FROM qualification', {}, function(Value) assert(Value.Rows[1][1]=='1') end, Next)
            end)
        end)
    end)
end)
Case('sqlstate-without-server-message', function(Next)
    Query("INSERT INTO qualification VALUES (1,'duplicate')", {}, function(Result)
        assert(not Result.Ok and Result.SqlState=='23505' and Result.Code=='SqlError')
    end, Next)
end)
Case('server-notice-redacted', function(Next)
    Query("DO $$ BEGIN RAISE NOTICE 'SYNTHETIC_PRIVATE_NOTICE'; END $$", {}, function(Result) assert(Result.Ok) end, Next)
end)
Case('session-reset-before-reuse', function(Next)
    Query("SET application_name='must-reset'", {}, function(Result) assert(Result.Ok) end, function()
        Query("SELECT bool_and(application_name='LUIPostgreSQL') FROM pg_stat_activity WHERE datname=current_database()", {}, function(Result) assert(Result.Rows[1][1]=='t') end, Next)
    end)
end)
Case('failed-transaction-commit-reports-rollback', function(Next)
    Pool:Begin(nil, function(Opened: any, Result: any, Failure: string?)
        assert(Opened and Result.Ok and not Failure)
        Opened:Query("INSERT INTO qualification VALUES (1,'duplicate')", {}, function(Error: any, Why: string?)
            assert(not Why and not Error.Ok and Error.SqlState=='23505')
            Opened:Commit(function(Committed: any, Other: string?)
                assert(not Other and not Committed.Ok and Committed.Outcome=='RolledBack'); Next()
            end)
        end)
    end)
end)
Case('bounded-queue-overload', function(Next)
    local Remaining=8; local Blocked=0; local Accepted=0
    for _=1,8 do
        Pool:Query('SELECT pg_sleep(0.06)', {}, function(Result: any, Failure: string?)
            if Failure=='WouldBlock' then Blocked+=1 else assert(Result and Result.Ok, Failure); Accepted+=1 end
            Remaining-=1
            if Remaining==0 then assert(Blocked>0 and Accepted>0); Next() end
        end)
    end
end)
Case('cancel-and-connection-retirement', function(Next)
    local Request=Pool:Query('SELECT pg_sleep(10)', {}, function(_, Failure: string?)
        assert(Failure=='Canceled', Failure)
        Query('SELECT 7', {}, function(Result) assert(Result.Rows[1][1]=='7') end, Next)
    end)
    task.delay(0.03, function() Request:Cancel() end)
end)
Case('leased-executor-and-queued-work-lifetimes', function(Next)
    -- One executor retains a normal transaction while the other repeatedly
    -- drains queued work. Timed waits must own their deadline independently.
    Pool:Begin(nil, function(Held: any, Begun: any, Failure: string?)
        assert(Held and Begun.Ok and not Failure)
        local Count=0
        local function Step()
            if Count==32 then
                Held:Rollback(function(Result: any, Error: string?) assert(Result and Result.Ok and not Error);Next() end)
                return
            end
            Count+=1
            Pool:Query('SELECT $1::int, pg_sleep(0.001)',{{Value=tostring(Count),Oid=23}},function(Result: any, Error: string?)
                assert(Result and Result.Ok and not Error and Result.Rows[1][1]==tostring(Count));Step()
            end)
        end
        Step()
    end)
end)
Case('queued-deadline-while-all-connections-leased', function(Next)
    Pool:Begin(nil, function(First: any, Begun: any, Failure: string?)
        assert(First and Begun.Ok and not Failure)
        Pool:Begin(nil, function(Second: any, Result: any, Why: string?)
            assert(Second and Result.Ok and not Why)
            Pool:Query('SELECT 9', {}, function(_, Deadline: string?)
                assert(Deadline=='DeadlineExceeded', Deadline)
                First:Rollback(function(A: any, Error: string?)
                    assert(not Error and A.Ok)
                    Second:Rollback(function(B: any, Other: string?) assert(not Other and B.Ok); Next() end)
                end)
            end)
        end)
    end)
end)
Case('finite-operation-deadline', function(Next)
    Pool:Query('SELECT pg_sleep(3)', {}, function(Result: any, Failure: string?)
        assert(Failure=='DeadlineExceeded' or (Result and Result.SqlState=='57014'))
        Query('SELECT 8', {}, function(Value) assert(Value.Rows[1][1]=='8') end, Next)
    end)
end)
Case('stats-and-deterministic-close', function(Next)
    Pool:GetStats(function(Stats: any, Failure: string?)
        assert(not Failure and Stats.Ok and Stats.Connections<=2 and Stats.PeakPending<=4 and Stats.Rejected>0 and Stats.Transactions==0)
        Query('DROP TABLE qualification', {}, function(Result) assert(Result.Ok) end, function() Pool:Close(); Next() end)
    end)
end)
Case('closed-pool-generation-can-reopen-after-retirement', function(Next)
    local Attempts=0
    local function Open()
        Attempts+=1; assert(Attempts<200)
        PostgreSQL.Open('Qualification', function(Opened, Failure)
            if not Opened then assert(Failure=='WouldBlock',Failure);task.delay(0.001,Open);return end
            Pool=Opened
            Query('SELECT 12', {}, function(Result) assert(Result.Rows[1][1]=='12') end, function() Pool:Close();Next() end)
        end)
    end
    task.defer(Open)
end)
local function Run(Index: number)
    local Current=Cases[Index]
    if not Current then return end
    Current.Run(function()
        print('[LUI:PostgreSQLTest] '..Current.Name)
        task.defer(function() Run(Index+1) end)
    end)
end
Run(1)
