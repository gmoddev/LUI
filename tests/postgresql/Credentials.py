"""Synthetic native credential consumer checks against a source-pinned SDK.

The supervisor delivery / process identity is qualified separately. No external
credential provisioning, service account creation or machine policy changes.
"""
import argparse
import copy
import ctypes
import getpass
import json
import os
import secrets
from pathlib import Path
import tempfile
from Harness import Sdk, Program, Hash


def Protect(Plain):
    from ctypes import wintypes
    class Blob(ctypes.Structure):
        _fields_ = [('Size', wintypes.DWORD), ('Bytes', ctypes.POINTER(ctypes.c_ubyte))]
    Crypt = ctypes.WinDLL('crypt32', use_last_error=True)
    Kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    Crypt.CryptProtectData.argtypes = [ctypes.POINTER(Blob), wintypes.LPCWSTR, ctypes.c_void_p,
        ctypes.c_void_p, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(Blob)]
    Kernel.LocalFree.argtypes = [ctypes.c_void_p]
    Input = (ctypes.c_ubyte * len(Plain)).from_buffer_copy(Plain)
    Source, Output = Blob(len(Plain), Input), Blob()
    try:
        assert Crypt.CryptProtectData(ctypes.byref(Source), None, None, None, None, 1, ctypes.byref(Output)), 'NoninteractiveProtectionUnavailable'
        return ctypes.string_at(Output.Bytes, Output.Size)
    finally:
        ctypes.memset(Input, 0, len(Plain))
        if Output.Bytes:
            Kernel.LocalFree(Output.Bytes)


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--sdk', type=Path, required=True)
    Parser.add_argument('--profile', type=Path, required=True, help='Task-owned synthetic fixture only')
    Parser.add_argument('--output', type=Path, required=True)
    Parser.add_argument('--rotate-synthetic-role', choices=('postgres',), help='Opt-in write to the disposable luiqualification fixture only')
    Options = Parser.parse_args()
    if os.name == 'nt':
        ctypes.windll.kernel32.SetErrorMode(0x8003)
    Bundle = Sdk(Options.sdk)
    Profile = json.loads(Options.profile.read_text())
    Plain = bytearray(Path(Profile['PasswordFile']).read_bytes())
    Report = {'SchemaVersion': 1, 'Scope': 'Synthetic native credential consumer; exact current identity only',
              'SourceRevision': Bundle.Manifest['SourceRevision'], 'SdkManifestSha256': Bundle.ManifestHash,
              'DriverSha256': Hash(Path(__file__)), 'Identity': getpass.getuser(), 'Cases': [],
              'Limitations': ['No arbitrary service-account, reboot, hardware isolation or complete secret-erasure claim.',
                              'Supervisor credentials directory is supplied by this harness; real supervisor delivery is separate.',
                              'PasswordFile remains an explicitly selected development compatibility input.']}
    Query = Program("Pool:Query('SELECT 937::int8',{},function(R,E) assert(not E and R.Ok and R.Rows[1][1]=='937');Record({Ok=true});Pool:Close() end)")
    Canaries=[bytes(Plain)]
    def Case(Name, Config, Valid, Environment=None, Source=None):
        Value = Bundle.Run(Source or Query, Config, Environment=Environment)
        Encoded = (Value['Stdout'] + Value['Stderr'] + Value['TypesOutput']).encode()
        assert all(Canary not in Encoded for Canary in Canaries), 'SyntheticCredentialDisclosed'
        Value.update(Name=Name, Passed=(Value['Exit'] == 0 and Value['TypesExit'] == 0 and bool(Value['Records']) and 'NativeResources=0' in Value['Stdout']) if Valid else (Value['Exit'] != 0 and not Value['Records']))
        Report['Cases'].append(Value)
        Options.output.write_text(json.dumps(Report, indent=2))
        print(json.dumps({'Name': Name, 'Passed': Value['Passed']}), flush=True)
    try:
        with tempfile.TemporaryDirectory(prefix='LuiCredentialConsumer-') as Temporary:
            Root = Path(Temporary)
            if os.name != 'nt':
                Root.chmod(0o700)
            Config = copy.deepcopy(Profile)
            del Config['PasswordFile']
            if os.name == 'nt':
                Protected = Root / 'Synthetic.dpapi'
                Protected.write_bytes(Protect(Plain))
                Config['Credential'] = {'Kind': 'WindowsDpapi', 'Path': str(Protected)}
                Case('current-identity-dpapi-query', Config, True)
                # New provider generation rereads the same externally provisioned
                # source; a corrupt replacement must not reuse the prior secret.
                Bytes = bytearray(Protected.read_bytes()); Bytes[len(Bytes)//2] ^= 1
                Protected.write_bytes(Bytes)
                Case('corrupt-next-generation-fails-closed', Config, False)
                Replacement = Root / 'Replacement.dpapi'; Replacement.write_bytes(Protect(Plain)); Replacement.replace(Protected)
                Case('explicit-restart-next-generation', Config, True)
                Protected.unlink()
                Case('missing-protected-source', Config, False)
            else:
                Secret = Root / 'postgresql-password'; Secret.write_bytes(Plain); Secret.chmod(0o600)
                Config['Credential'] = {'Kind': 'Supervisor', 'Id': Secret.name}
                Environment = os.environ.copy(); Environment['CREDENTIALS_DIRECTORY'] = str(Root)
                Case('supervisor-reference-query', Config, True, Environment)
                Missing = os.environ.copy(); Missing.pop('CREDENTIALS_DIRECTORY', None)
                Case('missing-supervisor-context', Config, False, Missing)
                Other = copy.deepcopy(Config); Other['Credential'] = {'Kind': 'WindowsDpapi', 'Path': str(Secret)}
                Case('unsupported-mechanism-no-fallback', Other, False)
            Ambiguous = copy.deepcopy(Config); Ambiguous['PasswordFile'] = Profile['PasswordFile']
            Case('ambiguous-credential-source', Ambiguous, False)
            Extra = copy.deepcopy(Config); Extra['Credential']['Unexpected'] = True
            Case('unknown-credential-option', Extra, False)
            Traversal = copy.deepcopy(Config); Traversal['Credential'] = {'Kind': 'Supervisor', 'Id': '../escape'}
            Case('supervisor-reference-traversal', Traversal, False)
            if Options.rotate_synthetic_role:
                assert Profile['Id']=='Qualification' and Profile['Address']=='127.0.0.1' and Profile['Database']=='luiqualification' and Profile['User']=='postgres'
                from FixtureControl import Control
                Original=Control(Bundle,Profile)
                NextSecret=bytearray(('LUI_ROTATION_SYNTHETIC_'+secrets.token_hex(16)).encode())
                Canaries.append(bytes(NextSecret))
                # This temporary file belongs only to the external fixture
                # provisioner. The application still consumes its native reference.
                ProvisionerFile=Root/'SyntheticProvisioner';ProvisionerFile.write_bytes(NextSecret)
                if os.name!='nt':ProvisionerFile.chmod(0o600)
                NextProfile=copy.deepcopy(Profile);NextProfile['PasswordFile']=str(ProvisionerFile)
                ReplacementOracle=Control(Bundle,NextProfile)
                def PasswordSql(Value):return "ALTER ROLE postgres PASSWORD '"+Value.decode().replace("'","''")+"'"
                Rotated=False
                try:
                    Original.SQL(PasswordSql(NextSecret));Rotated=True
                    Stale=copy.deepcopy(Config)
                    if os.name=='nt':
                        Protected.write_bytes(Protect(Plain))
                    Environment=None if os.name=='nt' else Environment
                    Denied=Program("Pool:Query('SELECT 937',{},function(R,E) assert(not E and not R.Ok and R.Outcome=='NotSent');Record({Ok=true,Code=R.Code,Outcome=R.Outcome});Pool:Close() end)")
                    Case('old-secret-new-generation-denied',Stale,True,Environment,Denied)
                    if os.name=='nt':
                        Replacement=Root/'Next.dpapi';Replacement.write_bytes(Protect(NextSecret));Replacement.replace(Protected)
                    else:
                        Replacement=Root/'Next';Replacement.write_bytes(NextSecret);Replacement.chmod(0o600);Replacement.replace(Secret)
                    Case('rotated-secret-new-generation-query',Config,True,Environment)
                finally:
                    if Rotated:ReplacementOracle.SQL(PasswordSql(Plain))
                    NextSecret[:]=b'\0'*len(NextSecret)
                Case('restored-fixture-development-compatibility',Profile,True)
        Report['Passed'] = all(Case['Passed'] for Case in Report['Cases'])
        Options.output.write_text(json.dumps(Report, indent=2))
        return 0 if Report['Passed'] else 1
    finally:
        Plain[:] = b'\0' * len(Plain)


if __name__ == '__main__':
    raise SystemExit(Main())
