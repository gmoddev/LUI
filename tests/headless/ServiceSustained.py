"""Bounded sustained actual SDK workload and OS resource sampling.

External standard-library runner. No compiler/presentation dependency is added to
the service. Record raw samples and failures; finite runs do not prove a 12h soak.
"""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import ctypes
import hashlib
import http.client
import importlib.util
import json
import math
import os
from pathlib import Path
import socket
import statistics
import subprocess
import sys
import tempfile
import threading
import time

Root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(Root/'tests/postgresql'))
from Harness import Sdk,Hash
Spec=importlib.util.spec_from_file_location('ExistingWebSocket',Root/'examples/headless-websocket/Fixture.py')
FrameModule=importlib.util.module_from_spec(Spec);Spec.loader.exec_module(FrameModule)
Spec=importlib.util.spec_from_file_location('ExistingServiceSocket',Root/'tests/headless/ServiceWebSocket.py')
SocketModule=importlib.util.module_from_spec(Spec);Spec.loader.exec_module(SocketModule)


def Distribution(Values):
    Values=sorted(Values)
    return {'Samples':len(Values),'MedianMs':statistics.median(Values),'P95Ms':Values[math.ceil(len(Values)*.95)-1],'P99Ms':Values[math.ceil(len(Values)*.99)-1],'MaxMs':Values[-1]} if Values else {'Samples':0}


def Resources(Pid):
    if os.name=='nt':
        from ctypes import wintypes
        class Counters(ctypes.Structure):
            _fields_=[('Size',wintypes.DWORD),('PageFaults',wintypes.DWORD)]+[(Name,ctypes.c_size_t) for Name in ['PeakWorkingSet','WorkingSet','QuotaPeakPagedPool','QuotaPagedPool','QuotaPeakNonPagedPool','QuotaNonPagedPool','Pagefile','PeakPagefile','Private']]
        Kernel=ctypes.WinDLL('kernel32',use_last_error=True);Psapi=ctypes.WinDLL('psapi',use_last_error=True)
        Kernel.OpenProcess.restype=wintypes.HANDLE;Kernel.OpenProcess.argtypes=[wintypes.DWORD,wintypes.BOOL,wintypes.DWORD]
        Kernel.CloseHandle.argtypes=[wintypes.HANDLE];Kernel.GetProcessTimes.argtypes=[wintypes.HANDLE,*([ctypes.POINTER(wintypes.FILETIME)]*4)]
        Psapi.GetProcessMemoryInfo.argtypes=[wintypes.HANDLE,ctypes.c_void_p,wintypes.DWORD]
        Kernel.GetProcessHandleCount.argtypes=[wintypes.HANDLE,ctypes.POINTER(wintypes.DWORD)]
        Handle=Kernel.OpenProcess(0x410,False,Pid);assert Handle
        try:
            Value=Counters();Value.Size=ctypes.sizeof(Value);assert Psapi.GetProcessMemoryInfo(Handle,ctypes.byref(Value),Value.Size)
            Times=[wintypes.FILETIME() for _ in range(4)];assert Kernel.GetProcessTimes(Handle,*[ctypes.byref(X) for X in Times])
            Handles=wintypes.DWORD();assert Kernel.GetProcessHandleCount(Handle,ctypes.byref(Handles))
            Cpu=sum((X.dwHighDateTime<<32)+X.dwLowDateTime for X in Times[2:])*1e-7
            return {'WorkingSetBytes':Value.WorkingSet,'PrivateBytes':Value.Private,'CpuSeconds':Cpu,'Handles':Handles.value}
        finally:Kernel.CloseHandle(Handle)
    Status={}
    for Line in Path(f'/proc/{Pid}/smaps_rollup').read_text().splitlines():
        Key,_,Value=Line.partition(':')
        if Value.strip():Status[Key]=int(Value.split()[0])*1024
    Stat=Path(f'/proc/{Pid}/stat').read_text().rsplit(')',1)[1].split()
    return {'WorkingSetBytes':Status['Rss'],'PrivateBytes':Status.get('Private_Clean',0)+Status.get('Private_Dirty',0),'CpuSeconds':(int(Stat[11])+int(Stat[12]))/os.sysconf('SC_CLK_TCK'),'Handles':len(list(Path(f'/proc/{Pid}/fd').iterdir()))}


def Main():
    Parser=argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--sdk',type=Path,required=True);Parser.add_argument('--profile',type=Path,required=True)
    Parser.add_argument('--output',type=Path,required=True);Parser.add_argument('--seconds',type=int,default=540)
    Parser.add_argument('--fixture',type=Path,help='Explicit candidate fixture; SDK artifact remains immutable')
    Parser.add_argument('--vm-memory-mib',type=int,default=16)
    Parser.add_argument('--vm-interrupts',type=int,default=10000)
    Parser.add_argument('--docker',default='docker');Parser.add_argument('--container')
    Options=Parser.parse_args();assert 120<=Options.seconds<=3600
    if os.name=='nt':ctypes.windll.kernel32.SetErrorMode(0x8003)
    Bundle=Sdk(Options.sdk);Report={'SchemaVersion':1,'SdkManifestSha256':Bundle.ManifestHash,'SourceRevision':Bundle.Manifest['SourceRevision'],'SecondsPlanned':Options.seconds,'Samples':[],'NativeSamples':[],'Faults':[],'ClientFailures':[],'ClientFailureCounts':{},'Scope':'Finite synthetic HTTP/WebSocket/PostgreSQL; no CAD/production/12h qualification'}
    HttpTimes,WsTimes=[],[];Mutex=threading.Lock();Load=threading.Event();Stop=threading.Event();Logs=[]
    with tempfile.TemporaryDirectory(prefix='LuiSustained-') as Folder:
        Project=Path(Folder)
        with socket.socket() as Reservation:Reservation.bind(('127.0.0.1',0));Port=Reservation.getsockname()[1]
        Fixture=Options.fixture or Path(__file__).with_suffix('.luau')
        Source=Fixture.read_text().replace('__PORT__',str(Port))
        Manifest=Bundle.Prepare(Project,Source,ServiceMode=True);Manifest['Capabilities'].append('network.server')
        Manifest['Sandbox']={'MaxMemoryBytes':Options.vm_memory_mib*1024*1024,'MaxInterrupts':Options.vm_interrupts};Report['VmBudget']=Manifest['Sandbox']
        Manifest['NetworkPolicy']={'ServerLoopbackOnly':True,'ClientLoopbackOnly':True,'ServerPortMin':Port,'ServerPortMax':Port,'ClientPortMin':1,'ClientPortMax':65535}
        (Project/'lui.json').write_text(json.dumps(Manifest));(Project/'Profile.json').write_bytes(Options.profile.read_bytes())
        Command=[str(Bundle.Native/('LuiHeadlessHost'+Bundle.Suffix)),'--project',str(Project/'lui.json'),'--postgresql-profile',str(Project/'Profile.json'),'--service','--grant','network.server','--shutdown-timeout-ms','8000','--resource-sample-ms','1000','--diagnostics','development']
        Flags={'creationflags':subprocess.CREATE_NO_WINDOW} if os.name=='nt' else {}
        Child=subprocess.Popen(Command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,**Flags)
        Started=time.perf_counter()
        def Reader(Stream):
            for Line in Stream:
                Logs.append(Line.rstrip())
                if '"Code":"ResourceSample"' in Line:
                    Report['NativeSamples'].append({'Seconds':time.perf_counter()-Started,'Stats':json.loads(Line)})
        Readers=[threading.Thread(target=Reader,args=(S,),daemon=True) for S in [Child.stdout,Child.stderr]]
        for Thread in Readers:Thread.start()
        def Request(PathValue,Body=None):
            Connection=http.client.HTTPConnection('127.0.0.1',Port,timeout=3)
            try:
                Connection.request('POST' if Body is not None else 'GET',PathValue,Body);Response=Connection.getresponse();Data=Response.read();assert Response.status==200;return Data
            finally:Connection.close()
        def Failure(Kind,Error):
            with Mutex:
                Report['ClientFailureCounts'][Kind]=Report['ClientFailureCounts'].get(Kind,0)+1
                if len(Report['ClientFailures'])<256:Report['ClientFailures'].append({'Kind':Kind,'Error':type(Error).__name__,'Seconds':time.perf_counter()-Started})
        def Http(Index):
            Connection=None;Count=0
            try:
                while not Stop.wait(.05):
                    if not Load.is_set():continue
                    Begin=time.perf_counter()
                    try:
                        if Connection is None:Connection=http.client.HTTPConnection('127.0.0.1',Port,timeout=2)
                        Payload=b'Synthetic\0'+str(Count).encode();Connection.request('POST','/echo',Payload);Response=Connection.getresponse();assert Response.status==200 and Response.read()==Payload
                        with Mutex:HttpTimes.append((time.perf_counter()-Begin)*1000)
                        Count+=1
                        if Count%5==0:Connection.close();Connection=None
                    except Exception as Error:
                        Failure('Http',Error)
                        if Connection:Connection.close();Connection=None
            finally:
                if Connection:Connection.close()
        def WebSocket(Index):
            while not Stop.wait(.1):
                if not Load.is_set():continue
                Peer=None;Stream=None
                try:
                    Peer=socket.create_connection(('127.0.0.1',Port),timeout=3);Stream=Peer.makefile('rb')
                    Key=base64.b64encode(b'0123456789abcdef').decode()
                    Peer.sendall((f'GET /ws HTTP/1.1\r\nHost: localhost\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: {Key}\r\n\r\n').encode())
                    assert Stream.readline().startswith(b'HTTP/1.1 101')
                    while Stream.readline()!=b'\r\n':pass
                    for Number in range(100):
                        if Stop.is_set() or not Load.is_set():break
                        Payload=f'Synthetic-{Index}-{Number}'.encode();Begin=time.perf_counter();Peer.sendall(FrameModule.Frame(1,Payload,Masked=True))
                        assert SocketModule.ReadFrame(Stream)==(1,Payload)
                        with Mutex:WsTimes.append((time.perf_counter()-Begin)*1000)
                        if Stop.wait(.1):break
                    Peer.sendall(FrameModule.Frame(8,b'\x03\xe8',Masked=True));assert SocketModule.ReadFrame(Stream)[0]==8
                except Exception as Error:Failure('WebSocket',Error)
                finally:
                    if Stream:Stream.close()
                    if Peer:Peer.close()
        Threads=[threading.Thread(target=Http,args=(I,),daemon=True) for I in range(6)]+[threading.Thread(target=WebSocket,args=(I,),daemon=True) for I in range(16)]
        Slow=[];Previous=None
        try:
            Deadline=time.perf_counter()+8
            while not any('"Code":"Ready"' in X for X in Logs):
                assert Child.poll() is None and time.perf_counter()<Deadline,Logs
                time.sleep(.02)
            for Thread in Threads:Thread.start()
            LoadStart=30;LoadEnd=Options.seconds-30;Outage=False;Recovered=False;Burst=False;SlowDone=False;Malformed=False
            while time.perf_counter()-Started<Options.seconds:
                Now=time.perf_counter()-Started
                if Now>=LoadStart and not Load.is_set() and Now<LoadEnd:Request('/start');Load.set()
                if Now>=LoadEnd and Load.is_set():Load.clear();Request('/idle')
                if Now>=Options.seconds*.35 and not Burst:
                    Request('/burst');Burst=True;Report['Faults'].append({'Kind':'PoolAdmissionBurst48','Seconds':Now})
                    Peer=socket.create_connection(('127.0.0.1',Port),timeout=2);Peer.sendall(b'GET /large HTTP/1.1\r\nHost: localhost\r\n\r\n');Slow.append(Peer)
                    Peer=socket.create_connection(('127.0.0.1',Port),timeout=2);Stream=Peer.makefile('rb')
                    Key=base64.b64encode(b'0123456789abcdef').decode()
                    Peer.sendall((f'GET /ws HTTP/1.1\r\nHost: localhost\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: {Key}\r\n\r\n').encode())
                    assert Stream.readline().startswith(b'HTTP/1.1 101')
                    while Stream.readline()!=b'\r\n':pass
                    Stream.close();Peer.settimeout(.1);Data=FrameModule.Frame(1,b's'*4096,Masked=True)*256;Sent=0
                    try:
                        while Sent<len(Data):Sent+=Peer.send(Data[Sent:])
                    except OSError as Error:Report['Faults'].append({'Kind':'SlowWebSocketClosedOrBackpressured','Error':type(Error).__name__,'Seconds':time.perf_counter()-Started})
                    Slow.append(Peer);Report['Faults'].append({'Kind':'SlowWebSocketReader','SentBytes':Sent,'Seconds':Now})
                    for _ in range(70):
                        try:
                            Peer=socket.create_connection(('127.0.0.1',Port),timeout=.1);Peer.sendall(b'POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Length: 4096\r\n\r\nx');Slow.append(Peer)
                        except OSError:pass
                    Report['Faults'].append({'Kind':'SlowIncompleteAndOverload','Opened':len(Slow),'Seconds':Now})
                if Slow and Now>=Options.seconds*.35+3:
                    for Peer in Slow:Peer.close()
                    Slow=[];SlowDone=True
                if Now>=Options.seconds*.45 and not Malformed:
                    for Payload in [b'INVALID\r\n\r\n',b'GET / HTTP/1.1\r\nContent-Length: -1\r\n\r\n',b'POST / HTTP/1.1\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n']:
                        with socket.create_connection(('127.0.0.1',Port),timeout=2) as Peer:Peer.sendall(Payload)
                    Malformed=True;Report['Faults'].append({'Kind':'MalformedFrames','Seconds':Now})
                if Options.container and Now>=Options.seconds*.55 and not Outage:
                    subprocess.run([Options.docker,'stop','--timeout','1',Options.container],check=True,capture_output=True,**Flags);Outage=True;Report['Faults'].append({'Kind':'DatabaseStopped','Seconds':Now})
                if Options.container and Outage and not Recovered and Now>=Options.seconds*.55+5:
                    subprocess.run([Options.docker,'start',Options.container],check=True,capture_output=True,**Flags);Recovered=True;Report['Faults'].append({'Kind':'DatabaseRestarted','Seconds':Now})
                Sample=Resources(Child.pid);Sample['Seconds']=Now;Sample['Phase']='IdleBefore' if Now<LoadStart else 'Load' if Now<LoadEnd else 'Recovery'
                if Previous:Sample['CpuPercentOneCore']=100*(Sample['CpuSeconds']-Previous['CpuSeconds'])/(Now-Previous['Seconds'])
                Previous=Sample
                try:Sample['Application']=json.loads(Request('/stats'))
                except Exception as Error:Sample['StatsError']=type(Error).__name__
                Report['Samples'].append(Sample);Options.output.write_text(json.dumps(Report,indent=2));assert Child.poll() is None,Logs
                Stop.wait(1)
            Stop.set();Load.clear()
            for Thread in Threads:Thread.join(4)
            Report['BeforeStop']=json.loads(Request('/stats'));Shutdown=time.perf_counter();Request('/stop');Child.wait(timeout=11);Report['ShutdownSeconds']=time.perf_counter()-Shutdown
            for Thread in Readers:Thread.join(1)
            Report.update(Exit=Child.returncode,ActualSeconds=time.perf_counter()-Started,Http=Distribution(HttpTimes),WebSocket=Distribution(WsTimes),Logs=Logs,HostSha256=Hash(Bundle.Native/('LuiHeadlessHost'+Bundle.Suffix)),FixtureSha256=Hash(Fixture))
            Report['FunctionalPassed']=Child.returncode==0 and any('NativeResources=0' in X for X in Logs) and len(HttpTimes)>100 and len(WsTimes)>100 and Report['BeforeStop']['Counts']['DatabaseOk']>100
            Report['QuiescencePassed']=Report['BeforeStop']['Pool'].get('Pending')==0 and Report['BeforeStop']['Pool'].get('Transactions')==0 and Report['BeforeStop']['Counts']['Ws']==0
            Native=Report['NativeSamples'][-1]['Stats'] if Report['NativeSamples'] else {}
            Report['NativeQueuesRecovered']=bool(Native) and all(Native.get(K)==0 for K in ['WebSocketInboundBytes','WebSocketOutboundBytes','WebSocketPendingSends','PendingOperations','NativeRequests'])
            Report['Passed']=Report['FunctionalPassed'] and Report['QuiescencePassed'] and Report['NativeQueuesRecovered'] and Report['BeforeStop']['Counts'].get('UnexpectedAdmissionErrors',0)==0
        finally:
            Stop.set()
            for Peer in Slow:Peer.close()
            if Child.poll() is None:Child.kill();Child.wait()
            Report['Logs']=Logs;Options.output.write_text(json.dumps(Report,indent=2))
    print(json.dumps({K:Report.get(K) for K in ['Passed','Exit','ActualSeconds','Http','WebSocket','ShutdownSeconds']}))
    raise SystemExit(0 if Report.get('Passed') else 1)


if __name__=='__main__':Main()
