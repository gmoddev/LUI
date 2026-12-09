using System.Globalization;
using System.Net;
using System.Security.Claims;
using System.Web;
using Duende.IdentityModel;
using Duende.IdentityModel.Client;
using Duende.IdentityModel.OidcClient;
using Duende.IdentityModel.OidcClient.Results;
using Microsoft.Extensions.Logging.Abstractions;

namespace Lui.Identity;

public sealed record RecipientBinding(string Audience, string Device, string Channel);
public sealed record CodeFlowProfile(string Provider, string Issuer, string ClientId, string Revision,
    Uri AuthorizeEndpoint, Uri TokenEndpoint, Uri RedirectUri, DateTimeOffset ExpiresAt,
    uint MaximumAuthenticationAgeSeconds = 300);
public sealed record VerifiedIdentityEvidence(string Provider, string Issuer, string Subject, string TrustRevision,
    DateTimeOffset ExpiresAt, DateTimeOffset AuthenticatedAt, string SignatureAlgorithm);

// Trusted host implementation only. Not a plugin/client assertion. A qualified
// verifier/bridge must own the nonce, validate the token and preserve bindings.
// This assembly deliberately supplies no accepting default implementation.
public interface ITrustedIdentityExchange : IAsyncDisposable
{
    string Nonce { get; }
    ValueTask<VerifiedIdentityEvidence?> CompleteAsync(string IdToken, RecipientBinding Expected, CancellationToken Cancellation);
}
public enum CodeFlowOutcome { EvidenceAccepted, Denied, Canceled, Unknown }
public sealed record CodeFlowResult(CodeFlowOutcome Outcome, VerifiedIdentityEvidence? Evidence = null);

// Development managed-desktop-host component. Does not launch a browser, bind a
// callback listener, authorize a CAD user or supply a server authentication API.
public sealed class CodeFlowAttempt : IAsyncDisposable
{
    private readonly CodeFlowProfile Profile;
    private readonly RecipientBinding Binding;
    private readonly ITrustedIdentityExchange Exchange;
    private readonly TimeProvider Clock;
    private readonly DateTimeOffset Started;
    private readonly long StartedTick;
    private readonly CancellationTokenSource Lifetime = new();
    private readonly TokenHandler Transport;
    private readonly OidcClient Client;
    private readonly EvidenceValidator Validator;
    private readonly object Gate = new();
    private readonly List<HttpClient> Clients = [];
    private AuthorizeState State = null!;
    private Task<CodeFlowResult>? Completion;
    private Task? Retirement;
    private bool Consumed;
    private int Disposed;
    public string AuthorizationUrl => Volatile.Read(ref Disposed) == 0 ? State.StartUrl : string.Empty;

    private CodeFlowAttempt(CodeFlowProfile Profile, RecipientBinding Binding, ITrustedIdentityExchange Exchange,
        TimeProvider Clock, HttpMessageHandler Handler)
    {
        this.Profile = Profile with { };
        this.Binding = Binding with { };
        this.Exchange = Exchange;
        this.Clock = Clock;
        Started = Clock.GetUtcNow(); StartedTick = Clock.GetTimestamp();
        Transport = new TokenHandler(Profile.TokenEndpoint, Handler);
        Validator = new EvidenceValidator(this);
        var Options = new OidcClientOptions
        {
            Authority = Profile.Issuer, ClientId = Profile.ClientId, Scope = "openid", RedirectUri = Profile.RedirectUri.AbsoluteUri,
            ProviderInformation = new ProviderInformation
            {
                IssuerName = Profile.Issuer, AuthorizeEndpoint = Profile.AuthorizeEndpoint.AbsoluteUri,
                TokenEndpoint = Profile.TokenEndpoint.AbsoluteUri, TokenEndPointAuthenticationMethods = ["none"]
            },
            LoadProfile = false, DisablePushedAuthorization = true, StateLength = 32,
            RefreshDiscoveryDocumentForLogin = false, RefreshDiscoveryOnSignatureFailure = false,
            IdentityTokenValidator = Validator, LoggerFactory = NullLoggerFactory.Instance,
            Policy = new Policy { RequireIdentityTokenSignature = true, ValidateTokenIssuerName = true,
                ValidSignatureAlgorithms = ["RS256"], Discovery = new DiscoveryPolicy { RequireKeySet = false } },
            HttpClientFactory = _ =>
            {
                var Http = new HttpClient(Transport, disposeHandler: false) { Timeout = TimeSpan.FromSeconds(10) };
                lock (Clients) Clients.Add(Http);
                return Http;
            }
        };
        Client = new OidcClient(Options);
    }

    public static Task<CodeFlowAttempt> BeginAsync(CodeFlowProfile Profile, RecipientBinding Binding,
        ITrustedIdentityExchange Exchange, TimeProvider Clock, CancellationToken Cancellation = default) =>
        BeginAsync(Profile, Binding, Exchange, Clock,
            new SocketsHttpHandler { AllowAutoRedirect = false, UseCookies = false }, Cancellation);

    // Test-only transport injection; not exposed as a production TLS bypass.
    internal static async Task<CodeFlowAttempt> BeginAsync(CodeFlowProfile Profile, RecipientBinding Binding,
        ITrustedIdentityExchange Exchange, TimeProvider Clock, HttpMessageHandler Handler, CancellationToken Cancellation = default)
    {
        CodeFlowAttempt? Attempt = null;
        try
        {
            if (!Valid(Profile, Binding) || string.IsNullOrEmpty(Exchange.Nonce) || Exchange.Nonce.Length > 128)
                throw new ArgumentException("[LUI:Identity] Invalid code-flow profile");
            Cancellation.ThrowIfCancellationRequested();
            Attempt = new CodeFlowAttempt(Profile, Binding, Exchange, Clock, Handler);
            if (!Attempt.Current()) throw new ArgumentException("[LUI:Identity] Expired code-flow profile");
            Attempt.State = await Attempt.Client.PrepareLoginAsync(new Parameters
            {
                { "nonce", Exchange.Nonce },
                { "max_age", Profile.MaximumAuthenticationAgeSeconds.ToString(CultureInfo.InvariantCulture) }
            }, Cancellation);
            if (Attempt.State.IsError || Attempt.AuthorizationUrl.Length > 8192) throw new InvalidOperationException("[LUI:Identity] Preparation refused");
            return Attempt;
        }
        catch
        {
            if (Attempt != null) await Attempt.DisposeAsync();
            else { Handler.Dispose(); await Exchange.DisposeAsync(); }
            throw;
        }
    }

    private static bool Text(string Value, int Max = 512) => !string.IsNullOrEmpty(Value) && Value.Length <= Max && !Value.Contains('\0');
    private static bool Https(Uri Value) => Value.IsAbsoluteUri && Value.Scheme == "https" && Value.UserInfo.Length == 0 && Value.Fragment.Length == 0 && Value.Query.Length == 0 && Value.AbsoluteUri.Length <= 2048;
    private static bool Valid(CodeFlowProfile P, RecipientBinding B) => Text(P.Provider) && Text(P.ClientId) && Text(P.Revision, 128) &&
        Text(P.Issuer, 2048) && Uri.TryCreate(P.Issuer, UriKind.Absolute, out var Issuer) && Https(Issuer) &&
        Https(P.AuthorizeEndpoint) && Https(P.TokenEndpoint) &&
        P.RedirectUri.IsAbsoluteUri && P.RedirectUri.Scheme == "http" && P.RedirectUri.Host == "127.0.0.1" &&
        !P.RedirectUri.IsDefaultPort && P.RedirectUri.UserInfo.Length == 0 && P.RedirectUri.Query.Length == 0 && P.RedirectUri.Fragment.Length == 0 &&
        P.RedirectUri.AbsoluteUri.Length <= 1024 && P.MaximumAuthenticationAgeSeconds is > 0 and <= 3600 &&
        Text(B.Audience) && Text(B.Device) && Text(B.Channel);
    private bool Current()
    {
        var Now = Clock.GetUtcNow();
        return Volatile.Read(ref Disposed) == 0 && Now >= Started && Now < Profile.ExpiresAt &&
            Now - Started < TimeSpan.FromSeconds(120) && Clock.GetElapsedTime(StartedTick) < TimeSpan.FromSeconds(120);
    }
    private bool Callback(string Data)
    {
        if (Data.Length > 8192 || Data.Contains('#') || !Data.StartsWith(Profile.RedirectUri.AbsoluteUri + "?", StringComparison.Ordinal)) return false;
        var Query = HttpUtility.ParseQueryString(Data[(Data.IndexOf('?') + 1)..]);
        foreach (var Name in new[] { "code", "state", "iss", "error", "error_description", "session_state" })
            if (Query.GetValues(Name)?.Length > 1) return false;
        return Query["iss"] == null || Query["iss"] == Profile.Issuer;
    }
    public Task<CodeFlowResult> CompleteAsync(string CallbackUrl, RecipientBinding Expected, CancellationToken Cancellation = default)
    {
        lock (Gate)
        {
            if (Consumed || Volatile.Read(ref Disposed) != 0) return Task.FromResult(new CodeFlowResult(CodeFlowOutcome.Denied));
            Consumed = true;
            Completion = CompleteCoreAsync(CallbackUrl, Expected, Cancellation);
            return Completion;
        }
    }
    private async Task<CodeFlowResult> CompleteCoreAsync(string CallbackUrl, RecipientBinding Expected, CancellationToken Cancellation)
    {
        using var Linked = CancellationTokenSource.CreateLinkedTokenSource(Cancellation, Lifetime.Token);
        Linked.CancelAfter(TimeSpan.FromSeconds(10));
        try
        {
            Linked.Token.ThrowIfCancellationRequested();
            if (!Current() || Binding != Expected || !Callback(CallbackUrl)) return new(CodeFlowOutcome.Denied);
            var Result = await Client.ProcessResponseAsync(CallbackUrl, State, cancellationToken: Linked.Token);
            Linked.Token.ThrowIfCancellationRequested();
            if (!Current()) return new(CodeFlowOutcome.Denied);
            var Evidence = Validator.Accepted;
            if (Result.IsError || Evidence == null || Evidence.ExpiresAt <= Clock.GetUtcNow())
                return new(Transport.Issued && !Transport.Responded ? CodeFlowOutcome.Unknown : CodeFlowOutcome.Denied);
            return new(CodeFlowOutcome.EvidenceAccepted, Evidence);
        }
        catch (OperationCanceledException) { return new(Transport.Issued ? CodeFlowOutcome.Unknown : CodeFlowOutcome.Canceled); }
        catch (Exception) { return new(Transport.Issued && !Transport.Responded ? CodeFlowOutcome.Unknown : CodeFlowOutcome.Denied); }
    }

    private sealed class EvidenceValidator(CodeFlowAttempt Owner) : IIdentityTokenValidator
    {
        public VerifiedIdentityEvidence? Accepted { get; private set; }
        public void Clear() => Accepted = null;
        public async Task<IdentityTokenValidationResult> ValidateAsync(string Token, OidcClientOptions Options, CancellationToken Cancellation = default)
        {
            if (Token.Length > 32768 || !Owner.Current()) return new() { Error = "verification_denied" };
            var Evidence = await Owner.Exchange.CompleteAsync(Token, Owner.Binding, Cancellation);
            Cancellation.ThrowIfCancellationRequested();
            if (Evidence == null || !Owner.Current() || Evidence.Issuer != Owner.Profile.Issuer || Evidence.Provider != Owner.Profile.Provider ||
                Evidence.TrustRevision != Owner.Profile.Revision || !Text(Evidence.Subject, 255) ||
                Evidence.SignatureAlgorithm != "RS256" || Evidence.ExpiresAt <= Owner.Clock.GetUtcNow()) return new() { Error = "verification_denied" };
            Accepted = Evidence;
            return new()
            {
                SignatureAlgorithm = "RS256",
                User = new ClaimsPrincipal(new ClaimsIdentity([
                    new Claim("iss", Evidence.Issuer), new Claim("sub", Evidence.Subject),
                    new Claim("auth_time", Evidence.AuthenticatedAt.ToUnixTimeSeconds().ToString(CultureInfo.InvariantCulture))], "host-evidence"))
            };
        }
    }
    public ValueTask DisposeAsync()
    {
        lock (Gate)
        {
            if (Retirement == null)
            {
                Volatile.Write(ref Disposed, 1); Lifetime.Cancel();
                Retirement = RetireAsync(Completion);
            }
            return new ValueTask(Retirement);
        }
    }
    private async Task RetireAsync(Task<CodeFlowResult>? Pending)
    {
        try { if (Pending != null) await Pending; }
        finally
        {
            try { await Exchange.DisposeAsync(); }
            finally
            {
                lock (Clients) { foreach (var Http in Clients) Http.Dispose(); Clients.Clear(); }
                // Release owned references after drain; immutable string copies
                // still have ordinary GC lifetimes, not guaranteed erasure.
                if (State != null) { State.CodeVerifier = ""; State.State = ""; State.StartUrl = ""; State.RedirectUri = ""; }
                Validator.Clear();
                lock (Gate) Completion = null;
                Transport.Dispose(); Lifetime.Dispose();
            }
        }
    }
    private sealed class TokenHandler(Uri Endpoint, HttpMessageHandler Handler) : DelegatingHandler(Handler)
    {
        public bool Issued { get; private set; }
        public bool Responded { get; private set; }
        protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage Request, CancellationToken Cancellation)
        {
            if (Request.Method != HttpMethod.Post || Request.RequestUri?.AbsoluteUri != Endpoint.AbsoluteUri || Request.Content == null ||
                Request.Content.Headers.ContentType?.MediaType != "application/x-www-form-urlencoded" ||
                (await Request.Content.ReadAsByteArrayAsync(Cancellation)).Length > 32768) throw new HttpRequestException("[LUI:Identity] Request refused");
            Issued = true;
            var Response = await base.SendAsync(Request, Cancellation); Responded = true;
            try
            {
                if ((int)Response.StatusCode is >= 300 and < 400 || Response.Content.Headers.ContentType?.MediaType != "application/json")
                    throw new HttpRequestException("[LUI:Identity] Response refused");
                await using var Stream = await Response.Content.ReadAsStreamAsync(Cancellation);
                using var Buffer = new MemoryStream(); var Chunk = new byte[4096];
                int Read;
                while ((Read = await Stream.ReadAsync(Chunk, Cancellation)) > 0)
                {
                    if (Buffer.Length + Read > 32768) throw new HttpRequestException("[LUI:Identity] Response limit");
                    Buffer.Write(Chunk, 0, Read);
                }
                Response.Content.Dispose(); Response.Content = new ByteArrayContent(Buffer.ToArray());
                Response.Content.Headers.ContentType = new("application/json"); return Response;
            }
            catch { Response.Dispose(); throw; }
        }
    }
}
