--!strict
-- External harness replaces only the fixed port/case literals. This is not CAD.
local PostgreSQL = require('@PostgreSQL/PostgreSQL')
local Workstation = require('@Workstation/Workstation')
local Json = require('@Json/Json')
local Service = app:GetService('ServiceHost')
local Case = '__CASE__'
local Bound,Server = pcall(function() return app:GetService('HttpServerService'):CreateServer({Address='__ADDRESS__',Port=__PORT__,TLS=true,MaxConnections=1,MaxRequestBytes=65536,MaxResponseBytes=65536}) end)
if not Bound then
    print(if string.find(tostring(Server),'[LUI:Network] AddressInUse',1,true)~=nil then '[LUI:WorkstationTest] BindAddressInUse' else '[LUI:WorkstationTest] BindFailed')
    error('[LUI:WorkstationTest] BindFailed')
end
local function Handler(Request: HttpRequest, Respond: (HttpReplyOptions) -> boolean)
    local Context = assert(Request.Context)
    Workstation.Inspect(Context,function(Identity,_,InspectError)
        assert(Identity and not InspectError and Identity.Subject=='synthetic-operator')
    Workstation.BeginAuthorityChange(function(_, Change, BeginError)
        assert(Change and not BeginError)
        Workstation.CaptureOutput(Context,function(_, Lease, CaptureError)
            assert(Lease and not CaptureError)
            Workstation.ObserveRelease(Context,function(Data, _, ObserveError)
                assert(Data and not ObserveError)
                print('[LUI:WorkstationTest] Release '..Json.Encode(Data))
                Lease:Close();Context:Close();Change:Close();Service:Stop()
            end)
            PostgreSQL.Open('Foreground',function(Pool, OpenError)
                assert(Pool and not OpenError)
                local function Finish(Success: boolean)
                    Pool:Close()
                    -- This separate native instance intentionally has no user
                    -- grant. Its SQL-role boundary is independently qualified.
                    PostgreSQL.Open('Audit',function(Audit, AuditError)
                        assert(Audit and not AuditError)
                        Audit:Query('SELECT 1',{},function(Result, Error)
                            assert(Result and Result.Ok and not Error)
                            Audit:Close();print('[LUI:WorkstationTest] AuditAfterForeground')
                            local Attempts=0
                            local function Complete()
                                if not Success then assert(Respond({Body='synthetic-protected-output',Release=Lease}));return end
                                Workstation.CompleteAuthorityChange(Change,function(_, _, CompleteError)
                                    if CompleteError=='WouldBlock' and Attempts<100 then Attempts+=1;task.delay(0.01,Complete);return end
                                    assert(not CompleteError)
                                    assert(Respond({Body='synthetic-protected-output',Release=Lease}))
                                end)
                            end
                            Complete()
                        end)
                    end,app:GetService('PostgreSQLAudit'))
                end
                if Case=='database-commit-expiry' then
                    Pool:Begin(nil,function(Transaction, _, Error)
                        assert(Transaction and not Error)
                        Transaction:Query('INSERT INTO workstation_wait DEFAULT VALUES',{},function(Result, QueryError)
                            assert(Result and Result.Ok and not QueryError)
                            Transaction:Commit(function(CommitResult, CommitError)
                                assert(CommitError and CommitResult and CommitResult.Outcome=='Unknown')
                                print('[LUI:WorkstationTest] UnknownCommit')
                                Finish(false)
                            end)
                            print('[LUI:WorkstationTest] DatabaseWaiting')
                        end)
                    end)
                else
                    local Waiting = Case~='database'
                    local Query = Pool:Query(if Waiting then 'SELECT pg_sleep(2)' else 'SELECT 1',{},function(Result, Error)
                        if Waiting then assert(Error and not Result) else assert(Result and Result.Ok and not Error) end
                        Finish(not Waiting)
                    end)
                    if Waiting then print('[LUI:WorkstationTest] DatabaseWaiting') end
                    if Case=='database-cancel' then task.delay(0.2,function() assert(Query:Cancel()) end) end
                end
            end)
        end)
    end)
    end)
end
Server:RouteAsync('GET','/entries',Handler)
Service.Stopping:Connect(function() Server:Close() end)
Server:Start();Service:Ready()
