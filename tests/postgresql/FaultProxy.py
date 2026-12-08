"""Synthetic plaintext loopback fault injector, not a PostgreSQL client/provider.

Frames are forwarded unchanged. Only Parse(COMMIT), Sync and server COMMIT
acknowledgements are observed to place a fault. Never used for real credentials.
"""
import socket
import socketserver
import threading
import time


def Read(Stream, Count):
    Data = Stream.read(Count)
    if len(Data) != Count:
        raise EOFError()
    return Data


class Proxy:
    def __init__(Self, Port, Mode, TargetCommit=1, CommitBarrier=None, IdleTimeout=5, NoDelay=False):
        assert 0.1 <= IdleTimeout <= 3600
        Self.Events = []
        Self.Mode = Mode
        Self.CommitCount = 0
        class Handler(socketserver.BaseRequestHandler):
            def handle(HandlerSelf):
                Client = HandlerSelf.request
                Server = socket.create_connection(('127.0.0.1', Port), timeout=3)
                Client.settimeout(IdleTimeout)
                Server.settimeout(IdleTimeout)
                if NoDelay:
                    Client.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
                    Server.setsockopt(socket.IPPROTO_TCP,socket.TCP_NODELAY,1)
                State = {'FaultCommit': False, 'CommitAcknowledged': False}
                def Close():
                    for Peer in [Client, Server]:
                        try: Peer.shutdown(socket.SHUT_RDWR)
                        except OSError: pass
                def Event(Name):
                    Self.Events.append({'Name': Name, 'Time': time.perf_counter()})
                def Front():
                    Stream = Client.makefile('rb')
                    try:
                        Header = Read(Stream, 4)
                        Server.sendall(Header + Read(Stream, int.from_bytes(Header, 'big') - 4))
                        Commit = False
                        while True:
                            Tag = Read(Stream, 1)
                            Header = Read(Stream, 4)
                            Size = int.from_bytes(Header, 'big')
                            assert 4 <= Size <= 2 * 1024 * 1024
                            Body = Read(Stream, Size - 4)
                            if Tag == b'P' and Body.split(b'\0')[1].upper() == b'DISCARD ALL' and State['CommitAcknowledged'] and Self.Mode == 'AfterAckBeforeReset':
                                Event('ClientResetAfterCommitProof')
                                Close()
                                return
                            if Tag == b'P' and Body.split(b'\0')[1].upper() == b'COMMIT':
                                Commit = True
                                Self.CommitCount += 1
                                State['FaultCommit'] = Self.CommitCount == TargetCommit
                                Event('CommitParseObserved')
                                if State['FaultCommit'] and Self.Mode == 'BeforeForward':
                                    Event('DroppedBeforeForward')
                                    Close()
                                    return
                            Server.sendall(Tag + Header + Body)
                            if Commit and State['FaultCommit'] and Tag == b'S' and Self.Mode == 'During':
                                Event('CommitSyncForwarded')
                                if CommitBarrier:
                                    if not CommitBarrier():
                                        Event('CommitExecutionBarrierFailed')
                                        Close()
                                        return
                                    Event('CommitExecutionBarrierObserved')
                                else:
                                    time.sleep(.02)
                                Event('DroppedDuringDeferredCommit')
                                Close()
                                return
                    except (OSError, EOFError): pass
                    finally: Close(); Stream.close()
                Thread = threading.Thread(target=Front, daemon=True)
                Thread.start()
                Stream = Server.makefile('rb')
                try:
                    while True:
                        Tag = Read(Stream, 1)
                        Header = Read(Stream, 4)
                        Size = int.from_bytes(Header, 'big')
                        assert 4 <= Size <= 2 * 1024 * 1024
                        Body = Read(Stream, Size - 4)
                        if Tag == b'C' and Body == b'COMMIT\0':
                            Event('ServerCommitAcknowledged')
                            if State['FaultCommit'] and Self.Mode == 'AfterCommitBeforeAck':
                                Event('DroppedCommitAcknowledgement')
                                Close()
                                break
                            State['CommitAcknowledged'] = True
                        Client.sendall(Tag + Header + Body)
                except (OSError, EOFError): pass
                finally: Close(); Stream.close(); Thread.join(1); Server.close()
        class Listener(socketserver.ThreadingTCPServer):
            daemon_threads = True
            allow_reuse_address = False
        Self.Listener = Listener(('127.0.0.1', 0), Handler)
        Self.Port = Self.Listener.server_address[1]
        Self.Thread = threading.Thread(target=Self.Listener.serve_forever, daemon=True)
        Self.Thread.start()

    def Close(Self):
        Self.Listener.shutdown()
        Self.Listener.server_close()
        Self.Thread.join(2)
