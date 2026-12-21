"""Compare existing snapshot retained-data accounting, independently of process RSS.

No VM entry. Uses the unchanged project summary ABI and the new authenticated
package admission API. These values are conservative admission charges, not
allocator telemetry or retained working-set measurements.
"""
import argparse
import ctypes as C
import json
import os
from pathlib import Path


class Options(C.Structure):
    _fields_ = [('Size', C.c_uint32), ('Version', C.c_uint32), ('Reserved', C.c_uint64),
                ('Context', C.c_void_p), ('Canceled', C.c_void_p),
                *[(Name, C.c_uint64) for Name in ['Manifest', 'Lock', 'Owners', 'Files', 'File', 'Source', 'Artifact', 'Bytecode', 'Retained']]]


class Summary(C.Structure):
    _fields_ = [*[(Name, C.c_uint32) for Name in ['Size', 'Version', 'Preparation', 'Count']],
                *[(Name, C.c_void_p) for Name in ['Entry', 'SourceDigest', 'CompiledDigest', 'Descriptor']],
                *[(Name, C.c_uint64) for Name in ['DescriptorBytes', 'BytecodeBytes', 'RetainedBytes']]]


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    for Name in ['runtime', 'manifest', 'package', 'signature', 'publisher-key', 'output']:
        Parser.add_argument('--'+Name, type=Path, required=True)
    Settings = Parser.parse_args()
    if os.name == 'nt':
        C.windll.kernel32.SetErrorMode(0x0001 | 0x0002 | 0x8000)
    Library = C.CDLL(str(Settings.runtime.resolve()))
    Library.Lui_ProjectPrepare.argtypes = [C.POINTER(Options), C.c_char_p, C.c_uint64, C.POINTER(C.c_void_p), C.c_void_p, C.c_uint64]
    Library.Lui_ApplicationPrepareV1.argtypes = [C.c_char_p, C.c_char_p, C.c_char_p, C.POINTER(C.c_void_p), C.c_void_p, C.c_uint64]
    Library.Lui_ProjectGetSummary.argtypes = [C.c_void_p, C.POINTER(Summary)]
    Library.Lui_ProjectRelease.argtypes = [C.c_void_p]
    Report = {'Scope': 'Conservative immutable snapshot admission accounting; not process RSS or VM retained memory'}
    for Kind in ['Source', 'Compiled']:
        Handle = C.c_void_p(); Error = C.create_string_buffer(256)
        try:
            if Kind == 'Source':
                PathBytes = str(Settings.manifest.resolve()).encode('utf-8')
                Input = Options(Size=C.sizeof(Options), Version=1)
                Success = Library.Lui_ProjectPrepare(C.byref(Input), PathBytes, len(PathBytes), C.byref(Handle), Error, len(Error))
            else:
                Paths = [str(Value.resolve()).encode('utf-8') for Value in [Settings.package, Settings.signature, Settings.publisher_key]]
                Success = Library.Lui_ApplicationPrepareV1(*Paths, C.byref(Handle), Error, len(Error))
            if not Success:
                raise RuntimeError(Error.value.decode('utf-8'))
            Value = Summary(Size=C.sizeof(Summary), Version=1)
            if not Library.Lui_ProjectGetSummary(Handle, C.byref(Value)):
                raise RuntimeError('SummaryUnavailable')
            Report[Kind] = {'Modules': Value.Count, 'BytecodeBytes': Value.BytecodeBytes,
                            'RetainedAdmissionBytes': Value.RetainedBytes, 'DescriptorBytes': Value.DescriptorBytes}
        finally:
            if Handle.value:
                Library.Lui_ProjectRelease(Handle)
    with Settings.output.open('x', encoding='utf-8') as Output:
        json.dump(Report, Output, indent=2)
    print(json.dumps(Report))


if __name__ == '__main__':
    Main()
