using System.Diagnostics;
using System.Net;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Web;
using Lui.Identity;

static class Qualification
{
    static int Assertions, Cases;
    static readonly List<object> Results = [];
    static string Oracle = "";
    static readonly RSA SigningKey = RSA.Create(2048);
    static readonly RSA WrongKey = RSA.Create(2048);
    static readonly RecipientBinding Recipient = new("synthetic-center", "synthetic-device", "synthetic-channel");
    static readonly DateTimeOffset Epoch = DateTimeOffset.FromUnixTimeMilliseconds(1800000000000);
    static CodeFlowProfile Profile => new("synthetic-idp", "https://issuer.invalid", "synthetic-client", "trust-1",
        new("https://issuer.invalid/authorize"), new("https://issuer.invalid/token"), new("http://127.0.0.1:49152/lui-callback"), Epoch.AddMinutes(10));
    static void Check(bool Value) { ++Assertions; if (!Value) throw new InvalidOperationException("[LUI:Identity] Assertion failed"); }
    static async Task Run(string Name, Func<Task> Body)
    {
        var Before = Assertions;
        try
        {
            await Body(); Check(NativeExchange.Live == 0); ++Cases;
            Results.Add(new { Name, Passed = true, Assertions = Assertions - Before });
            Console.WriteLine("[LUI:Identity] Passed " + Name);
        }
        catch { Results.Add(new { Name, Passed = false, Assertions = Assertions - Before }); throw; }
    }
    sealed class FixtureClock : TimeProvider
    {
        public long Ms;
        public override DateTimeOffset GetUtcNow() => Epoch.AddMilliseconds(Ms);
        public override long TimestampFrequency => 1000;
        public override long GetTimestamp() => Ms;
    }
    sealed class NativeExchange : ITrustedIdentityExchange
    {
        readonly Process Child;
        bool Consumed;
        int Disposed;
        public static int Live;
        public int Calls;
        public long AdvanceMs;
        public string Nonce { get; private set; } = "";
        NativeExchange(Process Child) { this.Child = Child; Interlocked.Increment(ref Live); }
        public static async Task<NativeExchange> Begin()
        {
            var Start = new ProcessStartInfo(Oracle) { UseShellExecute = false, RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true, CreateNoWindow = true };
            var Child = Process.Start(Start) ?? throw new InvalidOperationException("Oracle start failed");
            var Exchange = new NativeExchange(Child);
            try
            {
                await Child.StandardInput.WriteLineAsync(JsonSerializer.Serialize(new { PublicPem = SigningKey.ExportSubjectPublicKeyInfoPem() }));
                using var Reply = JsonDocument.Parse(await Child.StandardOutput.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(5)) ?? "{}");
                Exchange.Nonce = Reply.RootElement.GetProperty("Nonce").GetString()!; return Exchange;
            }
            catch { await Exchange.DisposeAsync(); throw; }
        }
        public async ValueTask<VerifiedIdentityEvidence?> CompleteAsync(string IdToken, RecipientBinding Expected, CancellationToken Cancellation)
        {
            ++Calls; Cancellation.ThrowIfCancellationRequested();
            if (Consumed || Expected != Recipient) return null; Consumed = true;
            await Child.StandardInput.WriteLineAsync(JsonSerializer.Serialize(new { IdToken, AdvanceMs }).AsMemory(), Cancellation);
            var Line = await Child.StandardOutput.ReadLineAsync(Cancellation).AsTask().WaitAsync(TimeSpan.FromSeconds(5), Cancellation);
            using var Reply = JsonDocument.Parse(Line ?? "{}"); var R = Reply.RootElement;
            if (!R.GetProperty("Accepted").GetBoolean()) return null;
            return new(R.GetProperty("Provider").GetString()!, R.GetProperty("Issuer").GetString()!, R.GetProperty("Subject").GetString()!,
                R.GetProperty("TrustRevision").GetString()!, DateTimeOffset.FromUnixTimeMilliseconds(R.GetProperty("ExpiresAtUtcMs").GetInt64()),
                DateTimeOffset.FromUnixTimeMilliseconds(R.GetProperty("AuthenticatedAtUtcMs").GetInt64()), "RS256");
        }
        public async ValueTask DisposeAsync()
        {
            if (Interlocked.Exchange(ref Disposed, 1) != 0) return;
            try
            {
                Child.StandardInput.Close();
                try { await Child.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(2)); }
                catch (TimeoutException) { Child.Kill(entireProcessTree: true); await Child.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(2)); throw new InvalidOperationException("Oracle retirement timeout"); }
                var Diagnostic = await Child.StandardError.ReadToEndAsync();
                if (Child.ExitCode != 0 || Diagnostic.Length != 0) throw new InvalidOperationException("Oracle exit/diagnostic refusal");
            }
            finally { Child.Dispose(); Interlocked.Decrement(ref Live); }
        }
    }
    static string Encode(byte[] Bytes) => Convert.ToBase64String(Bytes).TrimEnd('=').Replace('+', '-').Replace('/', '_');
    static string Token(string Nonce, bool BadSignature = false)
    {
        var Header = Encode(JsonSerializer.SerializeToUtf8Bytes(new { alg = "RS256", typ = "JWT", kid = "key-1" }));
        var Payload = Encode(JsonSerializer.SerializeToUtf8Bytes(new { iss = "https://issuer.invalid", sub = "synthetic-subject", aud = "synthetic-client",
            nonce = Nonce, exp = 1800000300, iat = 1800000000, auth_time = 1800000000 }));
        var Input = Header + "." + Payload;
        return Input + "." + Encode((BadSignature ? WrongKey : SigningKey).SignData(Encoding.ASCII.GetBytes(Input), HashAlgorithmName.SHA256, RSASignaturePadding.Pkcs1));
    }
    sealed class Provider(NativeExchange Exchange) : HttpMessageHandler
    {
        public string Challenge = "";
        public string? Body;
        public string ContentType = "application/json";
        public HttpStatusCode Status = HttpStatusCode.OK;
        public bool BadSignature, WrongNonce, MissingIdToken, ThrowIo, Wait;
        public int Calls;
        public readonly TaskCompletionSource Entered = new(TaskCreationOptions.RunContinuationsAsynchronously);
        protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage Request, CancellationToken Cancellation)
        {
            ++Calls; Entered.TrySetResult();
            if (Wait) await Task.Delay(Timeout.InfiniteTimeSpan, Cancellation);
            if (ThrowIo) throw new HttpRequestException("synthetic failure");
            Check(Request.RequestUri!.AbsoluteUri == Profile.TokenEndpoint.AbsoluteUri);
            var Form = HttpUtility.ParseQueryString(await Request.Content!.ReadAsStringAsync(Cancellation));
            Check(Form["grant_type"] == "authorization_code" && Form["code"] == "synthetic-code" && Form["client_id"] == Profile.ClientId);
            Check(Form["redirect_uri"] == Profile.RedirectUri.AbsoluteUri && Form["client_secret"] == null);
            Check(Form["code_verifier"] is { Length: >= 43 });
            Check(Encode(SHA256.HashData(Encoding.ASCII.GetBytes(Form["code_verifier"]!))) == Challenge);
            var Values = new Dictionary<string, object> { ["access_token"] = "synthetic-unused-access", ["token_type"] = "Bearer", ["expires_in"] = 300 };
            if (!MissingIdToken) Values["id_token"] = Token(WrongNonce ? "other" : Exchange.Nonce, BadSignature);
            return new(Status) { Content = new StringContent(Body ?? JsonSerializer.Serialize(Values), Encoding.UTF8, ContentType) };
        }
    }
    sealed class Scene : IAsyncDisposable
    {
        public NativeExchange Exchange = null!;
        public Provider Provider = null!;
        public CodeFlowAttempt Attempt = null!;
        public FixtureClock Clock = new();
        public string State = "";
        public static async Task<Scene> Begin(CodeFlowProfile? Config = null)
        {
            var S = new Scene(); S.Exchange = await NativeExchange.Begin(); S.Provider = new Provider(S.Exchange);
            try
            {
                S.Attempt = await CodeFlowAttempt.BeginAsync(Config ?? Profile, Recipient, S.Exchange, S.Clock, S.Provider);
                var Query = HttpUtility.ParseQueryString(new Uri(S.Attempt.AuthorizationUrl).Query);
                S.State = Query["state"]!; S.Provider.Challenge = Query["code_challenge"]!;
                Check(Query["response_type"] == "code" && Query["code_challenge_method"] == "S256" && Query["scope"] == "openid");
                Check(Query["nonce"] == S.Exchange.Nonce && Query["max_age"] == "300" && S.State.Length >= 32);
                return S;
            }
            catch { await S.Exchange.DisposeAsync(); throw; }
        }
        public string Callback => Profile.RedirectUri.AbsoluteUri + "?code=synthetic-code&state=" + Uri.EscapeDataString(State) + "&iss=" + Uri.EscapeDataString(Profile.Issuer);
        public ValueTask DisposeAsync() => Attempt.DisposeAsync();
    }
    public static async Task<int> Main(string[] Args)
    {
        var Passed = false; Oracle = Args[0]; var Output = Args[1];
        try
        {
            await Run("maintained PKCE/state flow into actual native evidence verifier", async () =>
            {
                await using var S = await Scene.Begin(); var R = await S.Attempt.CompleteAsync(S.Callback, Recipient);
                Check(R.Outcome == CodeFlowOutcome.EvidenceAccepted && R.Evidence?.Subject == "synthetic-subject");
                Check(S.Provider.Calls == 1 && S.Exchange.Calls == 1);
                Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Denied);
            });
            await Run("wrong state burns attempt without token request", async () =>
            {
                await using var S = await Scene.Begin();
                Check((await S.Attempt.CompleteAsync(S.Callback.Replace(S.State, "wrong"), Recipient)).Outcome == CodeFlowOutcome.Denied);
                Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Denied); Check(S.Provider.Calls == 0);
            });
            await Run("exact callback origin port and path", async () =>
            {
                foreach (var Prefix in new[] { "http://localhost:49152/lui-callback", "http://127.0.0.1:49153/lui-callback", "http://127.0.0.1:49152/other", "http://127.0.0.1:49152/x/../lui-callback" })
                {
                    await using var S = await Scene.Begin();
                    Check((await S.Attempt.CompleteAsync(Prefix + S.Callback[Profile.RedirectUri.AbsoluteUri.Length..], Recipient)).Outcome == CodeFlowOutcome.Denied);
                    Check(S.Provider.Calls == 0);
                }
            });
            await Run("wrong recipient binding before code disclosure", async () =>
            {
                await using var S = await Scene.Begin(); Check((await S.Attempt.CompleteAsync(S.Callback, Recipient with { Device = "other" })).Outcome == CodeFlowOutcome.Denied); Check(S.Provider.Calls == 0);
            });
            await Run("duplicate callback parameters and wrong response issuer", async () =>
            {
                foreach (var Extra in new[] { "&state=other", "&code=other", "&STATE=other", "#fragment" })
                {
                    await using var S = await Scene.Begin(); Check((await S.Attempt.CompleteAsync(S.Callback + Extra, Recipient)).Outcome == CodeFlowOutcome.Denied); Check(S.Provider.Calls == 0);
                }
                await using var Other = await Scene.Begin(); Check((await Other.Attempt.CompleteAsync(Other.Callback.Replace(Uri.EscapeDataString(Profile.Issuer), Uri.EscapeDataString("https://other.invalid")), Recipient)).Outcome == CodeFlowOutcome.Denied); Check(Other.Provider.Calls == 0);
            });
            await Run("provider rejection does not disclose descriptions", async () =>
            {
                await using var S = await Scene.Begin(); var Callback = Profile.RedirectUri.AbsoluteUri + "?error=access_denied&error_description=synthetic-sensitive-marker&state=" + S.State;
                var R = await S.Attempt.CompleteAsync(Callback, Recipient); Check(R.Outcome == CodeFlowOutcome.Denied && R.Evidence == null); Check(S.Provider.Calls == 0);
            });
            await Run("cancellation before send", async () =>
            {
                await using var S = await Scene.Begin(); using var Cancel = new CancellationTokenSource(); Cancel.Cancel();
                Check((await S.Attempt.CompleteAsync(S.Callback, Recipient, Cancel.Token)).Outcome == CodeFlowOutcome.Canceled); Check(S.Provider.Calls == 0);
            });
            await Run("in-flight cancellation reports uncertain redemption without retry", async () =>
            {
                await using var S = await Scene.Begin(); S.Provider.Wait = true; using var Cancel = new CancellationTokenSource();
                var Work = S.Attempt.CompleteAsync(S.Callback, Recipient, Cancel.Token); await S.Provider.Entered.Task; Cancel.Cancel();
                Check((await Work).Outcome == CodeFlowOutcome.Unknown); Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Denied); Check(S.Provider.Calls == 1);
            });
            await Run("concurrent disposal drains owned cancellation", async () =>
            {
                var S = await Scene.Begin(); S.Provider.Wait = true; var Work = S.Attempt.CompleteAsync(S.Callback, Recipient); await S.Provider.Entered.Task;
                await Task.WhenAll(S.Attempt.DisposeAsync().AsTask(), S.Attempt.DisposeAsync().AsTask()); Check((await Work).Outcome == CodeFlowOutcome.Unknown); Check(NativeExchange.Live == 0);
                Check(S.Attempt.AuthorizationUrl.Length == 0); Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Denied);
            });
            await Run("redirect and malformed token responses refused", async () =>
            {
                for (var Mode = 0; Mode < 4; ++Mode)
                {
                    await using var S = await Scene.Begin();
                    if (Mode == 0) S.Provider.Status = HttpStatusCode.Redirect;
                    if (Mode == 1) S.Provider.Body = "{";
                    if (Mode == 2) S.Provider.Body = new string('x', 32769);
                    if (Mode == 3) S.Provider.ContentType = "text/plain";
                    var R = await S.Attempt.CompleteAsync(S.Callback, Recipient); Check(R.Outcome == CodeFlowOutcome.Denied && R.Evidence == null); Check(S.Provider.Calls == 1 && S.Exchange.Calls == 0);
                }
            });
            await Run("no identity token cannot become implicit success", async () =>
            {
                await using var S = await Scene.Begin(); S.Provider.MissingIdToken = true; var R = await S.Attempt.CompleteAsync(S.Callback, Recipient); Check(R.Outcome == CodeFlowOutcome.Denied && R.Evidence == null); Check(S.Exchange.Calls == 0);
            });
            await Run("wrong signature and nonce fail in native authority", async () =>
            {
                for (var Mode = 0; Mode < 2; ++Mode)
                {
                    await using var S = await Scene.Begin(); S.Provider.BadSignature = Mode == 0; S.Provider.WrongNonce = Mode == 1;
                    var R = await S.Attempt.CompleteAsync(S.Callback, Recipient); Check(R.Outcome == CodeFlowOutcome.Denied && R.Evidence == null); Check(S.Exchange.Calls == 1);
                }
            });
            await Run("native expiry after token response withholds evidence", async () =>
            {
                await using var S = await Scene.Begin(); S.Exchange.AdvanceMs = 120000;
                Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Denied); Check(S.Exchange.Calls == 1);
            });
            await Run("expired managed attempt refuses before send", async () =>
            {
                await using var S = await Scene.Begin(); S.Clock.Ms = 120000;
                Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Denied); Check(S.Provider.Calls == 0);
            });
            await Run("trust revision mismatch cannot reuse native evidence", async () =>
            {
                await using var S = await Scene.Begin(Profile with { Revision = "other-revision" });
                Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Denied); Check(S.Exchange.Calls == 1);
            });
            await Run("ambiguous network outcome is not retried", async () =>
            {
                await using var S = await Scene.Begin(); S.Provider.ThrowIo = true;
                Check((await S.Attempt.CompleteAsync(S.Callback, Recipient)).Outcome == CodeFlowOutcome.Unknown); Check(S.Provider.Calls == 1);
            });
            await Run("concurrent callbacks have one code-redemption winner", async () =>
            {
                await using var S = await Scene.Begin(); var Work = await Task.WhenAll(S.Attempt.CompleteAsync(S.Callback, Recipient), S.Attempt.CompleteAsync(S.Callback, Recipient));
                Check(Work.Count(R => R.Outcome == CodeFlowOutcome.EvidenceAccepted) == 1 && Work.Count(R => R.Outcome == CodeFlowOutcome.Denied) == 1); Check(S.Provider.Calls == 1);
            });
            await Run("abandoned attempts retire native ownership", async () =>
            {
                var Scenes = new List<Scene>(); for (var Index = 0; Index < 4; ++Index) Scenes.Add(await Scene.Begin());
                Check(NativeExchange.Live == 4); foreach (var S in Scenes) await S.DisposeAsync(); Check(NativeExchange.Live == 0);
            });
            await Run("invalid profile disposes transferred ownership", async () =>
            {
                try { _ = await Scene.Begin(Profile with { TokenEndpoint = new("http://issuer.invalid/token") }); Check(false); }
                catch (ArgumentException) { Check(NativeExchange.Live == 0); }
            });
            Passed = true; Console.WriteLine($"[LUI:Identity] Managed flow completed cases={Cases} assertions={Assertions}; synthetic only"); return 0;
        }
        catch (Exception) { Console.Error.WriteLine($"[LUI:Identity] Managed flow failed case={Cases + 1} assertion={Assertions}"); return 1; }
        finally
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(Output))!);
            await File.WriteAllTextAsync(Output, JsonSerializer.Serialize(new { Passed, Cases, Assertions, NativeOwnedProcesses = NativeExchange.Live,
                Framework = System.Runtime.InteropServices.RuntimeInformation.FrameworkDescription, Architecture = System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture.ToString(), Results }, new JsonSerializerOptions { WriteIndented = true }));
            SigningKey.Dispose(); WrongKey.Dispose();
        }
    }
}
