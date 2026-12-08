-- Synthetic framework workload; deliberately contains no application domain.
local PostgreSQL=require('@PostgreSQL/PostgreSQL')
local Json=require('@Json/Json')
local Service=require('@Service/Service')
local Performance=app:GetService('PerformanceService')
local Server=app:GetService('HttpServerService'):CreateServer({Address='127.0.0.1',Port=__PORT__,MaxConnections=64,TimeoutMs=1500,MaxRequestBytes=4096,MaxResponseBytes=65536})
local Running,Loading=true,false
local Sockets={}
local Counts={Queries=0,DatabaseOk=0,DatabaseErrors=0,Refused=0,NativeAdmissionErrors=0,UnexpectedAdmissionErrors=0,Http=0,Messages=0,Ws=0,WsPeak=0,WsProtocolErrors=0,Callbacks=0}
local LatestPool={}
local StatsPolling=true
local Pool=nil
local TickTimes={}
local TickIndex=1
local Last=os.clock()
local function Tick()
    if not Running then return end
    local Now=os.clock();TickTimes[TickIndex]=(Now-Last)*1000;Last=Now;TickIndex=TickIndex%1024+1
    task.delay(0.01,Tick)
end
local function Query(Again)
    if not Running or not Loading then return end
    Counts.Queries+=1
    local Accepted,Error=pcall(function() Pool:Query('SELECT $1::int8, pg_sleep(0.002)',{{Value='9223372036854775807',Oid=20}},function(Result,Failure)
        Counts.Callbacks+=1
        if Failure=='WouldBlock' or Failure=='LimitExceeded' then Counts.Refused+=1
        elseif not Failure and Result.Ok then assert(Result.Rows[1][1]=='9223372036854775807');Counts.DatabaseOk+=1
        else Counts.DatabaseErrors+=1 end
        if Running and Loading and Again then task.delay(0.02,function() Query(true) end) end
    end) end)
    if not Accepted then
        if not (string.find(tostring(Error),'LimitExceeded') or string.find(tostring(Error),'WouldBlock')) then
            Counts.UnexpectedAdmissionErrors+=1;Counts.LastAdmissionError=string.sub(tostring(Error),1,512)
        end
        Counts.NativeAdmissionErrors+=1;Counts.Refused+=1
        if Running and Loading and Again then task.delay(0.02,function() Query(true) end) end
    end
end
local function Stats()
    if not Running or not StatsPolling then return end
    Pool:GetStats(function(Value,Failure)
        if not Failure then LatestPool=Value end
        if Running and StatsPolling then task.delay(0.2,Stats) end
    end)
end
Server:Route('GET','/start',function()
    if not Loading then Loading=true;for _=1,4 do Query(true) end end
    return {Body='started'}
end)
Server:Route('GET','/idle',function()
    Loading=false;StatsPolling=false
    task.delay(0.5,function() if Running then Pool:GetStats(function(Value,Failure) if not Failure then LatestPool=Value end end) end end)
    return {Body='idle'}
end)
Server:Route('GET','/burst',function() for _=1,48 do Query(false) end;return {Body='burst'} end)
Server:Route('POST','/echo',function(Request) Counts.Http+=1;return {Body=Request.Body} end)
Server:Route('GET','/large',function() return {Body=string.rep('s',65536)} end)
Server:Route('GET','/stats',function()
    local Perf=Performance:GetStats()
    assert(Perf.IsHeadless)
    local Ticks=table.clone(TickTimes);table.sort(Ticks)
    return {Body=Json.Encode({Counts=Counts,Pool=LatestPool,Performance={LuaMemoryBytes=Perf.LuaMemoryBytes,QueuedEvents=Perf.QueuedEvents,QueuedBytes=Perf.QueuedBytes,LiveInstances=Perf.LiveInstances,IsHeadless=Perf.IsHeadless},
        OwnerDelay={Samples=#Ticks,P95Ms=Ticks[math.max(1,math.ceil(#Ticks*0.95))] or 0,MaxMs=Ticks[#Ticks] or 0}})}
end)
Server:RouteWebSocket('/ws',function(Socket)
    Sockets[Socket]=true;Counts.Ws+=1;Counts.WsPeak=math.max(Counts.WsPeak,Counts.Ws)
    local Ok=pcall(function() while Running do
        local Message=Socket:ReceiveAsync()
        if not Message then break end
        Counts.Messages+=1;Socket:SendAsync(Message.Data,Message.Binary)
    end end)
    if not Ok then Counts.WsProtocolErrors+=1;Socket:Close() end
    Sockets[Socket]=nil;Counts.Ws-=1
end,{MaxQueuedBytes=65536,MaxQueuedMessages=16,MaxMessageBytes=4096,MaxFrameBytes=4096,CloseTimeoutMs=1000})
Service.OnStopping(function()
    Running=false;Loading=false
    for Socket in Sockets do Socket:Close() end
    if Pool then Pool:Close() end
end)
Server:Route('GET','/stop',function() Service.Stop();return {Body='stopping'} end)
PostgreSQL.Open('Qualification',function(Opened,Failure)
    assert(Opened and not Failure,Failure);Pool=Opened
    Server:Start();Tick();Stats();assert(Service.Ready())
end)
