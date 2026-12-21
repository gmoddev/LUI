"""Actual SDK/libpq verify-full and credential/redaction checks, synthetic CA only."""
import argparse
import copy
import json
import os
from pathlib import Path
import tempfile
from Harness import Sdk, Program, Hash


def Main():
    Parser=argparse.ArgumentParser(description=__doc__)
    Parser.add_argument('--sdk',type=Path,required=True)
    Parser.add_argument('--profile',type=Path,required=True)
    Parser.add_argument('--certificates',type=Path,required=True)
    Parser.add_argument('--server-case',choices=['valid','expired'],default='valid')
    Parser.add_argument('--output',type=Path,required=True)
    Options=Parser.parse_args()
    Bundle=Sdk(Options.sdk);Profile=json.loads(Options.profile.read_text());Certificates=Options.certificates.resolve()
    Profile['AllowInsecureLoopback']=False;Profile['RootCertificate']=str(Certificates/'CA.crt');Profile['Host']='localhost'
    Report={'SchemaVersion':1,'SdkManifestSha256':Bundle.ManifestHash,'SourceRevision':Bundle.Manifest['SourceRevision'],'ServerCase':Options.server_case,'Cases':[],'CertificateSha256':{P.name:Hash(P) for P in Certificates.glob('*.crt')}}
    Report['HarnessFiles']={Name:Hash(Path(__file__).with_name(Name)) for Name in ['Tls.py','Harness.py']}
    def Case(Name,Config,Accept=False,Environment=None,ExpectedExit=0):
        Body="""Pool:Query('SELECT ssl FROM pg_stat_ssl WHERE pid=pg_backend_pid()',{},function(R,E)
Record({Result=R or Json.Null,Failure=E or Json.Null});
"""+ ("assert(not E and R.Ok and R.Rows[1][1]=='t')" if Accept else "assert(not E and not R.Ok and R.Code=='ConnectionFailed' and R.Outcome=='NotSent')")+";Pool:Close() end)"
        Result=Bundle.Run(Program(Body),Config,Environment=Environment)
        Result.update(Name=Name,Passed=Result['Exit']==ExpectedExit and (ExpectedExit!=0 or bool(Result['Records'])) and 'LUI_REDACTION_PASSWORD_CANARY' not in Result['Stdout']+Result['Stderr'])
        if Name=='ambient-credential-rejected':Result['Passed']=Result['Passed'] and 'AmbientPostgreSQLEnvironmentDenied' in Result['Stderr']
        Report['Cases'].append(Result);Options.output.write_text(json.dumps(Report,indent=2));print(json.dumps({'Name':Name,'Passed':Result['Passed']}),flush=True)
    if Options.server_case=='expired':
        Case('expired-server-certificate',Profile)
    else:
        Case('verified-certificate-and-hostname',Profile,True)
        Wrong=copy.deepcopy(Profile);Wrong['Host']='wrong.synthetic.invalid';Case('hostname-mismatch',Wrong)
        Wrong=copy.deepcopy(Profile);Wrong['RootCertificate']=str(Certificates/'UntrustedCA.crt');Case('untrusted-certificate',Wrong)
        Wrong=copy.deepcopy(Profile);Wrong['RootCertificate']=str(Certificates/'Invalid.pem');Case('invalid-certificate-file',Wrong)
        with tempfile.TemporaryDirectory(prefix='LuiCredential-') as Folder:
            Secret=Path(Folder)/'Password';Secret.write_text('LUI_REDACTION_PASSWORD_CANARY')
            Wrong=copy.deepcopy(Profile);Wrong['PasswordFile']=str(Secret);Case('incorrect-password-and-redaction',Wrong)
        Environment=os.environ.copy();Environment['PGPASSWORD']='LUI_REDACTION_PASSWORD_CANARY';Case('ambient-credential-rejected',Profile,Environment=Environment,ExpectedExit=1)
    Report['Passed']=all(C['Passed'] for C in Report['Cases']);Options.output.write_text(json.dumps(Report,indent=2))
    raise SystemExit(0 if Report['Passed'] else 1)


if __name__=='__main__':Main()
