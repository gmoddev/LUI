'use strict';

const Messages = Object.freeze({
    UnknownCapability: 'lui.json Capabilities contains an unknown name. Use network.client for HttpService or network.server for HttpServerService. Service names are not capability names.',
    DuplicateCapability: 'lui.json Capabilities repeats a token. Keep each capability only once.',
    NetworkClientRequired: 'Declare network.client in lui.json Capabilities for outbound HTTP or networking, and use a host that grants it.',
    NetworkServerRequired: 'Declare network.server in lui.json Capabilities for HttpServerService or inbound networking, and use a host that grants it.',
    NetworkRawRequired: 'NetworkService needs network.raw plus network.client or network.server for the operation. HTTP services do not need network.raw.',
    HostServicesRequired: 'This provider needs HostServices and a trusted host installation. A manifest declaration alone does not install it.',
    ClipboardUnavailable: 'ClipboardService needs Clipboard in lui.json Capabilities and a host with clipboard support.',
    DialogsUnavailable: 'DialogService needs Dialogs in lui.json Capabilities and a host with file-picker support.',
    ProviderUnavailable: 'The requested native service is not installed. Check its platform support and host setup; adding a capability alone does not install it.',
    InspectorUnsupported: 'Inspect Layout cannot run privileged capabilities or native extensions. Use Run App to test this project.',
    CapabilityDenied: 'The host did not grant a requested capability. Check supported capabilities and explicit native-provider trust settings.',
    StorageUnavailable: 'Check application-data permissions or close another running copy. Application storage is unavailable; no temporary fallback was granted.',
    InvalidManifest: 'Check lui.json schema, required fields and exact-case declared files, then run Check Types.',
    MissingFile: 'A declared project file is missing. Check lui.json and the exact-case relative filename.',
    CompileFailed: 'A declared Luau source could not be compiled.',
    InvalidPath: 'An import uses an invalid project-relative path.',
    MissingModule: 'A required module was not found in the declared project sources.',
    ForbiddenImport: 'An import points to an undeclared dependency.',
    EntryImportDenied: 'A module cannot require the project entry point.',
    Cycle: 'A circular require prevents the project from loading.',
    InvalidResult: 'A module must return exactly one non-nil value.',
    LoadFailed: 'A required module failed during initialization.',
    InitializationEffect: 'A module performed an operation that is unavailable during initialization.',
    YieldNotAllowed: 'A module attempted to yield during initialization.',
    OperationFailed: 'Run Check Types and reproduce the last action. Private source and exception text are omitted from this diagnostic.',
    StartupFailed: 'Run Check Types, confirm the selected SDK with lui doctor, and check declared files and host requirements. No detailed startup reason was available.',
});

function ReadDiagnostic(Line) {
    const Prefix = '[LUI:Diagnostic] ';
    if (Line.length > 1024 || !Line.startsWith(Prefix)) return null;
    let Value;
    try { Value = JSON.parse(Line.slice(Prefix.length)); } catch { return null; }
    if (!Value || Array.isArray(Value) || typeof Value.Code !== 'string' || !Object.hasOwn(Messages, Value.Code) ||
        (Value.Phase !== 'Startup' && Value.Phase !== 'Runtime')) return null;
    const Shape = Object.keys(Value).sort().join(',');
    let Reason = Messages[Value.Code];
    if (Value.Version === 2 && Shape === 'Code,Location,Phase,Version' && Value.Phase === 'Startup') {
        const Site = Value.Location;
        if (!Site || Object.keys(Site).sort().join(',') !== 'Column,Line,Path' ||
            typeof Site.Path !== 'string' || Site.Path.length > 512 || !Site.Path.endsWith('.luau') ||
            Site.Path.split('/').some(Part => !/^[A-Za-z0-9_.-]+$/.test(Part) || Part.endsWith('.')) ||
            ![Site.Line, Site.Column].every(NumberValue => Number.isSafeInteger(NumberValue) && NumberValue > 0 && NumberValue <= 8388609))
            return null;
        Reason = [Site.Path, Site.Line, Site.Column].join(':') + ': ' + Reason;
    } else if (Value.Version !== 1 || Shape !== 'Code,Phase,Version') return null;
    return { Code: Value.Code, Phase: Value.Phase,
        Message: '[LUI:App] ' + (Value.Phase === 'Startup' ? 'Startup failed. ' : 'An app callback or operation failed; the window may still be open. ') + Reason };
}

module.exports = { ReadDiagnostic };
