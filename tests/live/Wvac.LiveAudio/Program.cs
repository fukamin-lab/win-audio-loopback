using System.Text.Json;
using System.Text.Json.Nodes;

namespace Wvac.LiveAudio;

internal static class Program
{
    private const int MaximumSeconds = 1_800;

    public static async Task<int> Main(string[] args)
    {
        try
        {
            if (args.Length == 0)
            {
                return Emit(ExitCode.InvalidArguments, "invalid_arguments", false);
            }

            return args[0].ToLowerInvariant() switch
            {
                "selftest" when args.Length == 1 => RunSelfTest(),
                "quality" when args is [_, "levels" or "maximum" or "mute-a" or "mute-b" or "repeat" or "long"] && EndpointSet.HostedProbe =>
                    Emit(ExitCode.Success, "quality_measured", true, QualityCheck.Run(args[1])),
                "probe" when args.Length == 1 => RunProbe(),
                "verify" => await RunVerifyAsync(args[1..])
                    .ConfigureAwait(false),
                _ => Emit(ExitCode.InvalidArguments, "invalid_arguments", false)
            };
        }
        catch (Exception ex) when (ex is not OutOfMemoryException)
        {
            // Exception messages can contain endpoint IDs or COM paths.
            return Emit(ExitCode.RuntimeFailure, "runtime_failure", false,
                new { exception = ex.GetType().Name, hresult = $"0x{ex.HResult:X8}" });
        }
    }

    private static int RunSelfTest()
    {
        var result = SelfTests.Run();
        var selection = EndpointSet.SelectionSelfTest();
        var s1 = S1Measurement.SelfTest();
        var details = JsonSerializer.SerializeToNode(result.PublicDetails)?.AsObject() ?? [];
        details["endpoint_selection"] = selection;
        details["s1"] = s1;
        var quality = QualityCheck.SelfTest();
        details["quality"] = quality;
        var passed = result.Passed && selection && s1 && quality;
        return Emit(
            passed ? ExitCode.Success : ExitCode.SelfTestFailure,
            passed ? "selftest_pass" : "selftest_failure",
            false,
            details);
    }

    private static int RunProbe()
    {
        using var defaults = DefaultEndpointSnapshot.TakeStrict();
        using var endpoints = EndpointSet.FindAndValidate(prepareHostedVolume: true);
        var visibility = EndpointSet.InspectVisibility();
        var unchanged = defaults.IsUnchangedStrict();

        if (!unchanged)
        {
            return Emit(ExitCode.DefaultEndpointChanged, "defaults_changed", false,
                new
                {
                    endpoint_contract = endpoints.IsComplete,
                    visibility = visibility.PublicDetails
                });
        }

        return Emit(
            endpoints.IsComplete ? ExitCode.Success : ExitCode.PrerequisiteFailure,
            endpoints.IsComplete ? "diagnostic_probe_pass" :
                "diagnostic_endpoint_contract_failure",
            true,
            new
            {
                endpoint_contract = endpoints.IsComplete,
                exact_names = endpoints.ExactNames,
                display_names = endpoints.HostedNames,
                levels = endpoints.HostedLevels,
                preparation = endpoints.Preparation,
                exact_flows = endpoints.ExactFlows,
                format_supported = endpoints.FormatSupported,
                volume_ready = endpoints.VolumeReady,
                duplicate_free = endpoints.DuplicateFree,
                visibility = visibility.PublicDetails
            });
    }

    private static async Task<int> RunVerifyAsync(
        string[] args)
    {
        if (!VerifyOptions.TryParse(args, MaximumSeconds, out var options))
        {
            return Emit(ExitCode.InvalidArguments, "invalid_arguments", false);
        }

        using var cancellation = new CancellationTokenSource();
        ConsoleCancelEventHandler handler = (_, eventArgs) =>
        {
            eventArgs.Cancel = true;
            cancellation.Cancel();
        };
        Console.CancelKeyPress += handler;

        try
        {
            using var defaults = DefaultEndpointSnapshot.TakeStrict();
            using var endpoints = EndpointSet.FindAndValidate();
            if (!endpoints.IsComplete)
            {
                return Emit(ExitCode.PrerequisiteFailure, "endpoint_contract_failure",
                    defaults.IsUnchangedStrict(), new { endpoint_contract = false });
            }

            LiveAudioReport report;
            try
            {
                report = await LiveAudioRunner.RunAsync(endpoints, defaults, options, cancellation.Token)
                    .ConfigureAwait(false);
            }
            catch (OperationCanceledException)
            {
                var unchangedAfterCancellation = defaults.IsUnchangedStrict();
                return Emit(
                    unchangedAfterCancellation ? ExitCode.RuntimeFailure : ExitCode.DefaultEndpointChanged,
                    unchangedAfterCancellation ? "cancelled" : "defaults_changed",
                    unchangedAfterCancellation);
            }
            var unchanged = defaults.IsUnchangedStrict();
            if (!unchanged)
            {
                return Emit(ExitCode.DefaultEndpointChanged, "defaults_changed", false,
                    report.PublicDetails);
            }

            return Emit(report.ExitCode,
                report.ExitCode == ExitCode.Success ? "diagnostic_verify_pass" : report.Status,
                true, report.PublicDetails);
        }
        finally
        {
            Console.CancelKeyPress -= handler;
        }
    }

    private static int Emit(int code, string status, bool defaultsUnchanged, object? details = null)
    {
        Console.WriteLine(SerializePublicWire(status, defaultsUnchanged, details));
        return code;
    }

    internal static string SerializePublicWire(
        string status, bool defaultsUnchanged, object? details = null) =>
        JsonSerializer.Serialize(new
        {
            status,
            defaults_unchanged = defaultsUnchanged,
            details
        });
}

internal static class ExitCode
{
    public const int Success = 0;
    public const int InvalidArguments = 2;
    public const int SelfTestFailure = 3;
    public const int PrerequisiteFailure = 4;
    public const int IntegrityFailure = 5;
    public const int IsolationFailure = 6;
    public const int DefaultEndpointChanged = 7;
    public const int RuntimeFailure = 8;
}

internal sealed record VerifyOptions(string Mode, IReadOnlyList<string> Cases, int Seconds)
{
    public bool Exclusive => StringComparer.Ordinal.Equals(Mode, "exclusive");

    public static bool TryParse(string[] args, int maximumSeconds, out VerifyOptions options)
    {
        var mode = "shared";
        var requestedCase = "all";
        var seconds = 10;
        var seen = new HashSet<string>(StringComparer.Ordinal);

        for (var index = 0; index < args.Length; index++)
        {
            var name = args[index];
            if (name is not ("--mode" or "--case" or "--seconds") ||
                !seen.Add(name) || ++index >= args.Length)
            {
                options = default!;
                return false;
            }

            var value = args[index];
            switch (name)
            {
                case "--mode" when value is "shared" or "exclusive":
                    mode = value;
                    break;
                case "--case" when value is "a" or "b" or "simultaneous" or "all":
                    requestedCase = value;
                    break;
                case "--seconds" when int.TryParse(value, out var parsed) &&
                                            parsed is >= 3 && parsed <= maximumSeconds:
                    seconds = parsed;
                    break;
                default:
                    options = default!;
                    return false;
            }
        }

        IReadOnlyList<string> cases = requestedCase == "all"
            ? new[] { "a", "b", "simultaneous" }
            : new[] { requestedCase };
        options = new VerifyOptions(mode, cases, seconds);
        return true;
    }
}
