"""Exercise the publication guard using a real PRI and derived broken indices."""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import xml.etree.ElementTree as Xml

Parser = argparse.ArgumentParser(description=__doc__)
Parser.add_argument('--host', required=True, type=Path)
Parser.add_argument('--makepri', required=True, type=Path)
Parser.add_argument('--output', required=True, type=Path)
Arguments = Parser.parse_args()
Root = Path(__file__).resolve().parents[2]
Output = Arguments.output.resolve()
Output.mkdir(parents=True, exist_ok=False)
MakePri = Arguments.makepri.resolve()
Original = Arguments.host.resolve() / 'Lui.WinUI.pri'
OriginalHash = hashlib.sha256(Original.read_bytes()).hexdigest()
Flags = subprocess.CREATE_NO_WINDOW

def Native(Command):
    Result = subprocess.run([str(Part) for Part in Command], capture_output=True, creationflags=Flags)
    if Result.returncode:
        raise RuntimeError('[LUI:ResourceTest] MakePri failed: ' + str(Result.returncode))

Native([MakePri, 'dump', '/if', Original, '/of', Output / 'Original.xml', '/dt', 'detailed'])
Tree = Xml.parse(Output / 'Original.xml')
Config = '<resources targetOsVersion="10.0.0" majorVersion="1"><index root="." startIndexAt="inputs.resfiles"><default><qualifier name="Language" value="en-US" /></default><indexer-config type="RESFILES" qualifierDelimiter="." /><indexer-config type="priinfo" emitStrings="true" emitPaths="true" emitEmbeddedData="true" /></index></resources>'

def Generate(Name, RemoveTheme=False):
    Directory = Output / Name
    Directory.mkdir()
    Copy = Xml.fromstring(Xml.tostring(Tree.getroot()))
    for Parent in Copy.iter():
        for Node in list(Parent):
            Uri = Node.attrib.get('uri', '')
            if Node.tag == 'NamedResource' and Uri == 'ms-resource://Lui.WinUI/Files/App.xbf' and not RemoveTheme:
                Node.set('name', 'WinUIApp.xbf')
                Node.set('uri', 'ms-resource://Lui.WinUI/Files/WinUIApp.xbf')
            if RemoveTheme and Uri in ['ms-resource://Lui.WinUI/Files/Microsoft.UI.Xaml/Themes/generic.xbf', 'ms-resource://Lui.WinUI/Files/Microsoft.UI.Xaml/Themes/themeresources.xbf']:
                Parent.remove(Node)
    Xml.ElementTree(Copy).write(Directory / 'Input.pri.xml', encoding='utf-8', xml_declaration=True)
    (Directory / 'inputs.resfiles').write_text('Input.pri.xml\n')
    (Directory / 'priconfig.xml').write_text(Config)
    Native([MakePri, 'new', '/pr', Directory, '/cf', Directory / 'priconfig.xml', '/of', Directory / 'Lui.WinUI.pri', '/in', 'Lui.WinUI'])
    return Directory

Good = Output / 'Good'
Good.mkdir()
shutil.copyfile(Original, Good / 'Lui.WinUI.pri')
BadName = Generate('WrongApplicationName')
NoTheme = Generate('MissingThemes', True)
Malformed = Output / 'Malformed'
Malformed.mkdir()
(Malformed / 'Lui.WinUI.pri').write_bytes(b'Not a package resource index')
Missing = Output / 'Missing'
Missing.mkdir()
Results = []
for Name, Directory, Expected, Message in [
    ('Good', Good, True, 'resources verified'),
    ('WrongApplicationName', BadName, False, 'App.xbf'),
    ('MissingThemes', NoTheme, False, 'generic.xbf'),
    ('Malformed', Malformed, False, 'inspection failed'),
    ('Missing', Missing, False, 'PRI is missing'),
]:
    Quote = lambda Value: "'" + str(Value).replace("'", "''") + "'"
    Script = '& ([ScriptBlock]::Create([IO.File]::ReadAllText(' + Quote(Root / 'scripts/Test-WinUIResources.ps1') + '))) -HostDirectory ' + Quote(Directory) + ' -MakePriPath ' + Quote(MakePri)
    Result = subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-EncodedCommand', base64.b64encode(Script.encode('utf-16le')).decode()], capture_output=True, text=True, creationflags=Flags)
    Combined = Result.stdout + Result.stderr
    Passed = (Result.returncode == 0) == Expected and Message in Combined
    Results.append({'Case': Name, 'ExpectedSuccess': Expected, 'Exit': Result.returncode, 'Passed': Passed, 'Stdout': Result.stdout, 'Stderr': Result.stderr})
    (Output / 'Results.json').write_text(json.dumps(Results, indent=2))
    assert Passed, '[LUI:ResourceTest] ' + Name
assert hashlib.sha256(Original.read_bytes()).hexdigest() == OriginalHash
print('[LUI:ResourceTest] Five package-resource checks passed; source PRI unchanged')
