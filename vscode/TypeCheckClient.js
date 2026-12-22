'use strict';

const { spawn: Spawn } = require('node:child_process');
const { EventEmitter } = require('node:events');
const Path = require('node:path');
const {ProjectDiagnostics}=require('./ProjectProtocol');

function ValidateDiagnostics(Result, SourceName, Source) {
    if (!Result || Result.version !== 1 || Result.source !== SourceName.replaceAll('\\', '/') ||
        typeof Result.truncated !== 'boolean' || !Array.isArray(Result.diagnostics) || Result.diagnostics.length > 256)
        throw new Error('Invalid type diagnostic envelope');
    const Lines = Source.split('\n');
    const Position = Value => Value && Number.isSafeInteger(Value.line) && Number.isSafeInteger(Value.column) &&
        Value.line >= 0 && Value.line < Lines.length && Value.column >= 0 && Value.column <= Lines[Value.line].length;
    for (const Diagnostic of Result.diagnostics) {
        const Start = Diagnostic?.range?.start;
        const End = Diagnostic?.range?.end;
        if (!['type', 'syntax'].includes(Diagnostic?.kind) || typeof Diagnostic.message !== 'string' ||
            !Diagnostic.message.length || Diagnostic.message.length > 2048 || !Position(Start) || !Position(End) ||
            End.line < Start.line || (End.line === Start.line && End.column < Start.column))
            throw new Error('Invalid type diagnostic range or message');
    }
    return Result;
}

const ProjectFailures = new Map([
    ['PolicyNotSupported', 'Set Diagnostics.Mode to Development in lui.json to check project sources.'],
    ['InvalidManifest', 'Check the project manifest against the LUI schema.'],
    ['UnsupportedFeature', 'The checker rejected a project feature. Check the selected SDK version.'],
    ['DefinitionsInvalid', 'The checker could not load its type definitions. Check the selected SDK and definitions.'],
    ['LimitExceeded', 'Project checking reached a resource limit.'],
    ['MissingFile', 'A declared project file is missing. Check lui.json and the exact filename.'],
    ['MissingModule', 'A required module is missing. Check the project imports and module declarations.'],
    ['InvalidLock', 'The project module lock is invalid.'],
    ['DependencyMismatch', 'A dependency differs from its module lock entry.'],
    ['Canceled', 'Project checking was canceled.'],
    ['AnalysisFailed', 'The project analyzer failed before returning diagnostics.'],
]);

function ProjectFailure(Errors) {
    const Match = /^\[LUI:CLI\] \[LUI:(?:Project|TypeCheck)\] ([A-Za-z]+)$/.exec(Errors.trim());
    if (Errors === '[LUI:CLI] Project checker exceeded the 60 second process limit')
        return 'Project type checking exceeded the 60 second analyzer limit.';
    if (!Match) return 'Project checker did not return valid diagnostics.';
    const Advice = ProjectFailures.get(Match[1]);
    return Advice ? '[LUI:TypeCheck] ' + Match[1] + ' — ' + Advice : 'Project checker rejected the project. Run lui check for details.';
}

// A session owns one process. Invalidation suppresses replies from earlier saves/edits.
class TypeCheckSession extends EventEmitter {
    constructor(SpawnProcess = Spawn) {
        super();
        this.SpawnProcess = SpawnProcess;
        this.Job = null;
    }

    Start({ Manifest, Cli, Checker, Definitions, SourceName, Source, Modular=false }) {
        this.Stop();
        const Arguments = ['check', Manifest, '--checker', Checker, '--definitions', Definitions, '--format', 'json'];
        if(Modular) Arguments.push('--mode','project','--diagnostics','development');
        const IsDll = Cli.toLowerCase().endsWith('.dll');
        if (IsDll) Arguments.unshift(Cli);
        const Child = this.SpawnProcess(IsDll ? 'dotnet' : Cli, Arguments, {
            cwd: Path.dirname(Manifest), windowsHide: true, shell: false, detached: process.platform !== 'win32',
            stdio: ['ignore', 'pipe', 'pipe'],
        });
        const Job = { Child, Timer: null, Output: [], Errors: [], OutputBytes: 0, ErrorBytes: 0 };
        this.Job = Job;
        const Fail = Message => {
            if (this.Job !== Job) return;
            this.Stop();
            this.emit('failure', Message);
        };
        // The CLI gives the native project analyzer 60 seconds. Leave time for CLI
        // validation and JSON output before killing the full process tree.
        const Timeout = Modular ? 65000 : 35000;
        Job.Timer = setTimeout(() => Fail('Type checking exceeded the ' + (Timeout / 1000) + ' second process limit'), Timeout);
        for (const [Stream, Parts, Counter, Limit] of [[Child.stdout, Job.Output, 'OutputBytes', 4 * 1024 * 1024],
            [Child.stderr, Job.Errors, 'ErrorBytes', 64 * 1024]]) {
            Stream.on('data', Chunk => {
                if (this.Job !== Job) return;
                const Bytes = Buffer.from(Chunk);
                Job[Counter] += Bytes.length;
                if (Job[Counter] > Limit) { Fail('Type checker output exceeded its limit'); return; }
                Parts.push(Bytes);
            });
        }
        Child.on('error', Error => Fail(Modular ? 'Could not start the project checker. Check the selected LUI SDK.' : 'Could not start type checker: ' + Error.message));
        Child.on('close', Code => {
            if (this.Job !== Job) return;
            clearTimeout(Job.Timer);
            this.Job = null;
            try {
                if (Code !== 0 && Code !== 1) throw new Error('Type checker exited: ' + Code);
                const Json = new TextDecoder('utf-8', { fatal: true }).decode(Buffer.concat(Job.Output));
                const Result = Modular?ProjectDiagnostics(JSON.parse(Json),Path.dirname(Manifest)):ValidateDiagnostics(JSON.parse(Json), SourceName, Source);
                const Success = Result.diagnostics.length === 0 && (!Modular || !Result.truncated);
                if ((Code === 0) !== Success || (Code === 0 && Result.truncated))
                    throw new Error('Type checker status disagrees with diagnostics');
                this.emit('result', Result);
            } catch (Error) {
                const Errors = Buffer.concat(Job.Errors).toString('utf8').trim();
                this.emit('failure', Modular ? ProjectFailure(Errors) : Errors || Error.message);
            }
        });
    }

    Stop() {
        const Job = this.Job;
        this.Job = null;
        if (Job) {
            clearTimeout(Job.Timer);
            if (Number.isSafeInteger(Job.Child.pid) && Job.Child.pid > 0) {
                if (process.platform === 'win32') {
                    // Include the native analyzer owned by the CLI, without opening a console window.
                    const Killer = Spawn('taskkill', ['/pid', String(Job.Child.pid), '/T', '/F'], {
                        windowsHide: true, shell: false, stdio: 'ignore',
                    });
                    Killer.on('error', () => Job.Child.kill());
                } else {
                    try { process.kill(-Job.Child.pid, 'SIGTERM'); }
                    catch { Job.Child.kill(); }
                }
            } else Job.Child.kill();
        }
    }
}

module.exports = { TypeCheckSession, ValidateDiagnostics };
