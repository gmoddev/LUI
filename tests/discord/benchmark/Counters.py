"""Process-only counters on a Windows x64 benchmark worker. No sampling agent."""
import ctypes as C
from ctypes import wintypes as W
from dataclasses import dataclass

Kernel = C.WinDLL('kernel32', use_last_error=True)
Psapi = C.WinDLL('psapi', use_last_error=True)


class MemoryInfo(C.Structure):
    _fields_ = [('Size', W.DWORD), ('Faults', W.DWORD)] + [
        (Field, C.c_size_t) for Field in ('PeakWorkingSet', 'WorkingSet', 'PeakPaged', 'Paged',
                                        'PeakNonPaged', 'NonPaged', 'Pagefile', 'PeakPagefile', 'Private')]


def Function(Library, Name, Result, *Arguments):
    Value = getattr(Library, Name)
    Value.argtypes, Value.restype = Arguments, Result
    return Value


Int64 = C.POINTER(C.c_longlong)
QueryFrequency = Function(Kernel, 'QueryPerformanceFrequency', W.BOOL, Int64)
QueryCounter = Function(Kernel, 'QueryPerformanceCounter', W.BOOL, Int64)
Open = Function(Kernel, 'OpenProcess', W.HANDLE, W.DWORD, W.BOOL, W.DWORD)
Close = Function(Kernel, 'CloseHandle', W.BOOL, W.HANDLE)
ProcessTimes = Function(Kernel, 'GetProcessTimes', W.BOOL, W.HANDLE, Int64, Int64, Int64, Int64)
ProcessCycles = Function(Kernel, 'QueryProcessCycleTime', W.BOOL, W.HANDLE, Int64)
Memory = Function(Psapi, 'GetProcessMemoryInfo', W.BOOL, W.HANDLE, C.POINTER(MemoryInfo), W.DWORD)
Frequency = C.c_longlong()
if not QueryFrequency(C.byref(Frequency)):
    raise C.WinError(C.get_last_error())


def Now():
    # Same machine-wide QPC epoch as MSVC steady_clock and libuv hrtime.
    Tick = C.c_longlong()
    if not QueryCounter(C.byref(Tick)):
        raise C.WinError(C.get_last_error())
    return Tick.value * 1000 / Frequency.value


@dataclass
class Sample:
    TimeMs: float
    CpuMs: float
    WorkingMiB: float
    PrivateMiB: float
    PeakWorkingMiB: float
    Cycles: int


class Process:
    def __init__(self, Pid):
        self.Handle = Open(0x0410, False, Pid)  # QUERY_INFORMATION | VM_READ
        if not self.Handle:
            raise C.WinError(C.get_last_error())

    def Read(self):
        Created, Ended, System, User, Cycles = (C.c_longlong() for _ in range(5))
        Info = MemoryInfo()
        Info.Size = C.sizeof(Info)
        if not ProcessTimes(self.Handle, C.byref(Created), C.byref(Ended), C.byref(System), C.byref(User)):
            raise C.WinError(C.get_last_error())
        if not Memory(self.Handle, C.byref(Info), Info.Size):
            raise C.WinError(C.get_last_error())
        if not ProcessCycles(self.Handle, C.byref(Cycles)):
            raise C.WinError(C.get_last_error())
        return Sample(Now(), (System.value + User.value) / 10000, Info.WorkingSet / 1048576,
                      Info.Private / 1048576, Info.PeakWorkingSet / 1048576, Cycles.value)

    def Close(self):
        Close(self.Handle)
