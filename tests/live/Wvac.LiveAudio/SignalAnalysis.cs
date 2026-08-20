using System.Buffers.Binary;
using System.Security.Cryptography;

namespace Wvac.LiveAudio;

internal static class DeterministicSignal
{
    public static byte[] Create(int cable, int frames)
    {
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(frames);
        if (cable is not (1 or 2))
        {
            throw new ArgumentOutOfRangeException(nameof(cable));
        }

        var bytes = new byte[checked(frames * EndpointSet.BytesPerFrame)];
        for (var frame = 0; frame < frames; frame++)
        {
            for (var channel = 0; channel < EndpointSet.Channels; channel++)
            {
                var state = unchecked((ulong)(uint)frame
                    ^ ((ulong)(uint)cable << 48)
                    ^ ((ulong)(uint)channel << 56)
                    ^ 0x9E3779B97F4A7C15UL);
                state += 0x9E3779B97F4A7C15UL;
                state = (state ^ (state >> 30)) * 0xBF58476D1CE4E5B9UL;
                state = (state ^ (state >> 27)) * 0x94D049BB133111EBUL;
                state ^= state >> 31;
                BinaryPrimitives.WriteInt16LittleEndian(
                    bytes.AsSpan(frame * EndpointSet.BytesPerFrame + channel * 2),
                    unchecked((short)(state >> 48)));
            }
        }
        return bytes;
    }

    public static byte[] MixHalf(ReadOnlySpan<byte> first, ReadOnlySpan<byte> second)
    {
        var output = new byte[Math.Min(first.Length, second.Length)];
        output = output[..(output.Length - output.Length % 2)];
        for (var offset = 0; offset < output.Length; offset += 2)
        {
            var a = BinaryPrimitives.ReadInt16LittleEndian(first[offset..]);
            var b = BinaryPrimitives.ReadInt16LittleEndian(second[offset..]);
            BinaryPrimitives.WriteInt16LittleEndian(output.AsSpan(offset),
                (short)Math.Clamp(a / 2 + b / 2, short.MinValue, short.MaxValue));
        }
        return output;
    }
}

internal readonly record struct SignalMetrics(
    bool MarkerFound,
    int AlignmentFrames,
    double Correlation,
    double MinimumWindowCorrelation,
    double MinimumWindowSnrDb,
    double Gain,
    double Rmse,
    double SnrDb,
    int MaximumWindowLagDriftFrames,
    bool ExactBytes);

internal readonly record struct IsolationMetrics(int Peak, double RmsDbfs);

internal readonly record struct GuardSilenceMetrics(
    bool SufficientDuration,
    int Peak,
    double LeadingRmsDbfs,
    double TrailingRmsDbfs);

internal readonly record struct MixCoefficients(double Own, double Opposite);

internal static class SignalAnalyzer
{
    private const int MarkerFrames = 256;

    public static SignalMetrics Analyze(ReadOnlySpan<byte> captured, ReadOnlySpan<byte> expected)
    {
        if (captured.Length % EndpointSet.BytesPerFrame != 0 ||
            expected.Length % EndpointSet.BytesPerFrame != 0 || expected.IsEmpty ||
            captured.Length < expected.Length)
        {
            return default;
        }

        var alignment = FindAlignment(captured, expected, EndpointSet.SampleRate * 3);
        if (alignment < 0)
        {
            return default;
        }

        var aligned = captured.Slice(alignment * EndpointSet.BytesPerFrame, expected.Length);
        var aggregate = Correlate(aligned, expected);
        var exact = CryptographicOperations.FixedTimeEquals(
            SHA256.HashData(aligned), SHA256.HashData(expected));

        var windowFrames = Math.Min(expected.Length / EndpointSet.BytesPerFrame,
            EndpointSet.SampleRate * 10);
        var minimumWindow = 1d;
        var minimumWindowSnr = double.PositiveInfinity;
        var minimumLag = 0;
        var maximumLag = 0;
        var totalFrames = expected.Length / EndpointSet.BytesPerFrame;
        for (var start = 0; start < totalFrames; start += windowFrames)
        {
            var count = Math.Min(windowFrames, totalFrames - start);
            var local = FindLocalWindow(captured, expected, alignment, start, count);
            minimumWindow = Math.Min(minimumWindow, local.Correlation);
            minimumWindowSnr = Math.Min(minimumWindowSnr, local.SnrDb);
            minimumLag = Math.Min(minimumLag, local.LagDelta);
            maximumLag = Math.Max(maximumLag, local.LagDelta);
        }

        return new SignalMetrics(true, alignment, aggregate.Correlation, minimumWindow, minimumWindowSnr,
            aggregate.Gain, aggregate.Rmse, aggregate.SnrDb,
            maximumLag - minimumLag, exact);
    }

    public static IsolationMetrics MeasureSilence(ReadOnlySpan<byte> captured)
    {
        if (captured.Length < 2)
        {
            return new IsolationMetrics(0, double.NegativeInfinity);
        }

        var peak = 0;
        double energy = 0;
        var samples = captured.Length / 2;
        for (var offset = 0; offset + 1 < captured.Length; offset += 2)
        {
            var value = BinaryPrimitives.ReadInt16LittleEndian(captured[offset..]);
            peak = Math.Max(peak, Math.Abs((int)value));
            energy += (double)value * value;
        }
        var rms = Math.Sqrt(energy / Math.Max(1, samples));
        var dbfs = rms == 0 ? double.NegativeInfinity : 20 * Math.Log10(rms / short.MaxValue);
        return new IsolationMetrics(peak, dbfs);
    }

    public static GuardSilenceMetrics MeasureGuardSilence(ReadOnlySpan<byte> captured,
        int alignmentFrames, int payloadBytes)
    {
        var payloadStart = checked(alignmentFrames * EndpointSet.BytesPerFrame);
        var payloadEnd = checked(payloadStart + payloadBytes);
        if (payloadStart < 0 || payloadEnd > captured.Length)
        {
            return default;
        }

        var leading = MeasureSilence(captured[..payloadStart]);
        var trailing = MeasureSilence(captured[payloadEnd..]);
        var minimumGuardBytes = EndpointSet.BytesPerSecond / 10;
        return new GuardSilenceMetrics(
            payloadStart >= minimumGuardBytes && captured.Length - payloadEnd >= minimumGuardBytes,
            Math.Max(leading.Peak, trailing.Peak),
            leading.RmsDbfs,
            trailing.RmsDbfs);
    }

    public static MixCoefficients EstimateMix(ReadOnlySpan<byte> captured, ReadOnlySpan<byte> own,
        ReadOnlySpan<byte> opposite, int alignmentFrames)
    {
        var bytes = Math.Min(Math.Min(own.Length, opposite.Length),
            captured.Length - alignmentFrames * EndpointSet.BytesPerFrame);
        if (bytes < EndpointSet.BytesPerFrame)
        {
            return new MixCoefficients(double.NaN, double.NaN);
        }

        double xx = 0, zz = 0, xz = 0, xy = 0, zy = 0;
        var aligned = captured[(alignmentFrames * EndpointSet.BytesPerFrame)..];
        for (var offset = 0; offset + 1 < bytes; offset += 2)
        {
            var x = BinaryPrimitives.ReadInt16LittleEndian(own[offset..]);
            var z = BinaryPrimitives.ReadInt16LittleEndian(opposite[offset..]);
            var y = BinaryPrimitives.ReadInt16LittleEndian(aligned[offset..]);
            xx += (double)x * x;
            zz += (double)z * z;
            xz += (double)x * z;
            xy += (double)x * y;
            zy += (double)z * y;
        }

        var determinant = xx * zz - xz * xz;
        if (Math.Abs(determinant) < 1)
        {
            return new MixCoefficients(double.NaN, double.NaN);
        }
        return new MixCoefficients(
            (xy * zz - zy * xz) / determinant,
            (zy * xx - xy * xz) / determinant);
    }

    private static int FindAlignment(ReadOnlySpan<byte> captured, ReadOnlySpan<byte> expected,
        int maximumLagFrames)
    {
        var capturedFrames = captured.Length / EndpointSet.BytesPerFrame;
        var expectedFrames = expected.Length / EndpointSet.BytesPerFrame;
        var maximum = Math.Min(maximumLagFrames, capturedFrames - expectedFrames);
        if (maximum < 0)
        {
            return -1;
        }

        var marker = Math.Min(MarkerFrames, expectedFrames);
        var bestCorrelation = double.NegativeInfinity;
        var bestLag = -1;
        for (var lag = 0; lag <= maximum; lag++)
        {
            var candidate = captured.Slice(lag * EndpointSet.BytesPerFrame,
                marker * EndpointSet.BytesPerFrame);
            var reference = expected[..(marker * EndpointSet.BytesPerFrame)];
            var correlation = Correlate(candidate, reference).Correlation;
            if (correlation > bestCorrelation)
            {
                bestCorrelation = correlation;
                bestLag = lag;
            }
        }
        return bestCorrelation >= 0.90 ? bestLag : -1;
    }

    private static (double Correlation, double SnrDb, int LagDelta) FindLocalWindow(ReadOnlySpan<byte> captured,
        ReadOnlySpan<byte> expected, int alignment, int startFrame, int frameCount)
    {
        var bestCorrelation = double.NegativeInfinity;
        var bestSnr = double.NegativeInfinity;
        var bestDelta = 0;
        for (var delta = -4; delta <= 4; delta++)
        {
            var capturedStart = alignment + startFrame + delta;
            if (capturedStart < 0 || capturedStart + frameCount >
                captured.Length / EndpointSet.BytesPerFrame)
            {
                continue;
            }
            var capturedWindow = captured.Slice(capturedStart * EndpointSet.BytesPerFrame,
                frameCount * EndpointSet.BytesPerFrame);
            var expectedWindow = expected.Slice(startFrame * EndpointSet.BytesPerFrame,
                frameCount * EndpointSet.BytesPerFrame);
            var measurement = Correlate(capturedWindow, expectedWindow);
            if (measurement.Correlation > bestCorrelation)
            {
                bestCorrelation = measurement.Correlation;
                bestSnr = measurement.SnrDb;
                bestDelta = delta;
            }
        }
        return (bestCorrelation, bestSnr, bestDelta);
    }

    private static (double Correlation, double Gain, double Rmse, double SnrDb) Correlate(
        ReadOnlySpan<byte> captured, ReadOnlySpan<byte> expected)
    {
        var bytes = Math.Min(captured.Length, expected.Length);
        double dot = 0, capturedEnergy = 0, expectedEnergy = 0, errorEnergy = 0;
        var sampleCount = bytes / 2;
        for (var offset = 0; offset + 1 < bytes; offset += 2)
        {
            var actual = BinaryPrimitives.ReadInt16LittleEndian(captured[offset..]);
            var wanted = BinaryPrimitives.ReadInt16LittleEndian(expected[offset..]);
            dot += (double)actual * wanted;
            capturedEnergy += (double)actual * actual;
            expectedEnergy += (double)wanted * wanted;
            var error = actual - wanted;
            errorEnergy += (double)error * error;
        }

        var correlation = dot / Math.Sqrt(Math.Max(1, capturedEnergy * expectedEnergy));
        var gain = dot / Math.Max(1, expectedEnergy);
        var rmse = Math.Sqrt(errorEnergy / Math.Max(1, sampleCount)) / short.MaxValue;
        var snr = 10 * Math.Log10(Math.Max(1, expectedEnergy) / Math.Max(1, errorEnergy));
        return (correlation, gain, rmse, snr);
    }
}

internal sealed record SelfTestResult(bool Passed, object PublicDetails);

internal static class SelfTests
{
    private const string ExpectedThreeSecondCableAHash =
        "34B3A62B282FAD4933E1C22466F8905E2DE2EF2BC990A34534B5065E60553762";

    public static SelfTestResult Run()
    {
        var a = DeterministicSignal.Create(1, EndpointSet.SampleRate * 3);
        var b = DeterministicSignal.Create(2, EndpointSet.SampleRate * 3);
        var same = DeterministicSignal.Create(1, EndpointSet.SampleRate * 3);
        var leading = new byte[EndpointSet.BytesPerSecond];
        var capture = new byte[leading.Length + a.Length + EndpointSet.BytesPerSecond / 2];
        a.CopyTo(capture.AsSpan(leading.Length));
        var metrics = SignalAnalyzer.Analyze(capture, a);
        var guards = SignalAnalyzer.MeasureGuardSilence(capture, metrics.AlignmentFrames, a.Length);
        var coefficients = SignalAnalyzer.EstimateMix(capture, a, b, metrics.AlignmentFrames);
        var cross = SignalAnalyzer.EstimateMix(capture, b, a, metrics.AlignmentFrames);
        var mixed = DeterministicSignal.MixHalf(a, b);
        var mixedCapture = new byte[leading.Length + mixed.Length];
        mixed.CopyTo(mixedCapture.AsSpan(leading.Length));
        var mixedMetrics = SignalAnalyzer.Analyze(mixedCapture, mixed);
        var mixedCoefficients = SignalAnalyzer.EstimateMix(mixedCapture, a, b,
            mixedMetrics.AlignmentFrames);
        capture[^2] = 64;
        var contaminatedGuards = SignalAnalyzer.MeasureGuardSilence(capture,
            metrics.AlignmentFrames, a.Length);
        capture[^2] = 0;

        var dropped = a[..^EndpointSet.BytesPerFrame];
        var inserted = new byte[a.Length + EndpointSet.BytesPerFrame];
        a.AsSpan(0, a.Length / 2).CopyTo(inserted);
        a.AsSpan(a.Length / 2).CopyTo(inserted.AsSpan(a.Length / 2 + EndpointSet.BytesPerFrame));
        var dropDetected = !SignalAnalyzer.Analyze(dropped, a).MarkerFound;
        var insertMetric = SignalAnalyzer.Analyze(inserted, a);
        var insertDetected = !insertMetric.MarkerFound || insertMetric.Correlation < 0.999;
        var tailDiscontinuous = (byte[])capture.Clone();
        var tailDropOffset = leading.Length + a.Length - 100 * EndpointSet.BytesPerFrame;
        Buffer.BlockCopy(tailDiscontinuous, tailDropOffset + EndpointSet.BytesPerFrame,
            tailDiscontinuous, tailDropOffset, 99 * EndpointSet.BytesPerFrame);
        Array.Clear(tailDiscontinuous, leading.Length + a.Length - EndpointSet.BytesPerFrame,
            EndpointSet.BytesPerFrame);
        var tailMetric = SignalAnalyzer.Analyze(tailDiscontinuous, a);
        var tailDiscontinuityDetected = tailMetric.MinimumWindowSnrDb < 60;
        var deterministic = a.AsSpan().SequenceEqual(same);
        var hash = Convert.ToHexString(SHA256.HashData(a));

        var passed = deterministic && hash == ExpectedThreeSecondCableAHash &&
                     metrics.MarkerFound && metrics.ExactBytes &&
                     metrics.Correlation == 1 && metrics.Gain == 1 && metrics.Rmse == 0 &&
                     Math.Abs(coefficients.Own - 1) < 0.000001 &&
                     Math.Abs(coefficients.Opposite) < 0.01 &&
                     Math.Abs(cross.Opposite - 1) < 0.000001 &&
                     guards.SufficientDuration && guards.Peak == 0 && contaminatedGuards.Peak > 1 &&
                     mixedMetrics.MarkerFound && mixedMetrics.ExactBytes &&
                     Math.Abs(mixedCoefficients.Own - 0.5) < 0.0001 &&
                     Math.Abs(mixedCoefficients.Opposite - 0.5) < 0.0001 &&
                     dropDetected && insertDetected && tailDiscontinuityDetected;

        Array.Clear(a);
        Array.Clear(b);
        Array.Clear(same);
        Array.Clear(capture);
        Array.Clear(mixed);
        Array.Clear(mixedCapture);
        Array.Clear(dropped);
        Array.Clear(inserted);
        Array.Clear(tailDiscontinuous);

        return new SelfTestResult(passed, new
        {
            deterministic,
            hash,
            marker_found = metrics.MarkerFound,
            exact_bytes = metrics.ExactBytes,
            correlation = metrics.Correlation,
            gain = metrics.Gain,
            rmse = metrics.Rmse,
            snr_db = metrics.SnrDb,
            opposite_coefficient = coefficients.Opposite,
            guard_silence = guards.SufficientDuration && guards.Peak == 0,
            trailing_contamination_detected = contaminatedGuards.Peak > 1,
            mixed_own_coefficient = mixedCoefficients.Own,
            mixed_opposite_coefficient = mixedCoefficients.Opposite,
            drop_detected = dropDetected,
            insert_detected = insertDetected,
            tail_discontinuity_detected = tailDiscontinuityDetected
        });
    }
}
