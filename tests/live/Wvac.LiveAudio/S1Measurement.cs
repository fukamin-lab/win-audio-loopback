using System.Runtime.InteropServices;
using System.Security.Cryptography;

namespace Wvac.LiveAudio;

// Only the 12 s unselected shared diagnostic retains this bounded copy.
// The strict streaming analysis consumes the same blocks independently.
internal sealed class S1Measurement(int cable, SignalProfile profile) : IDisposable
{
    private const int Rate = EndpointSet.SampleRate;
    private const int Window = Rate / 10;
    private const int Millisecond = Rate / 1000;
    private const double Threshold = 0.999;
    private static readonly int PlaybackDb = EndpointSet.HostedProbe ? 0 : -30;
    internal static readonly double PlaybackScale = Math.Pow(10, PlaybackDb / 20.0);
    internal const int Capacity = 15 * EndpointSet.BytesPerSecond;
    internal const int MaximumBytes = 2 * Capacity + 2 * 12 * EndpointSet.BytesPerSecond;
    private readonly byte[] buffer = new byte[Capacity];
    private int bytes;
    private bool overflow;

    internal void Append(ReadOnlySpan<byte> pcm)
    {
        if (pcm.Length > buffer.Length - bytes) { overflow = true; return; }
        pcm.CopyTo(buffer.AsSpan(bytes));
        bytes += pcm.Length;
    }

    public void Dispose() => CryptographicOperations.ZeroMemory(buffer);

    private sealed record Result(bool valid, int captured_frames, int? inactive_peak_lsb,
        int? onset_frame, double[] correlations, int[] offsets_frames, int[] interruptions_ms)
    {
        public int good_windows => correlations.Count(c => c >= Threshold);
        public int interruption_count => interruptions_ms.Length;
        public bool passed => valid && (inactive_peak_lsb is int peak ? peak <= 1 : good_windows >= 95);
    }

    internal static object Report(S1Measurement a, S1Measurement b, bool transport)
    {
        var left = a.Measure();
        var right = b.Measure();
        var good = Enumerable.Range(0, 100).Count(i =>
            (left.inactive_peak_lsb.HasValue || left.correlations[i] >= Threshold) &&
            (right.inactive_peak_lsb.HasValue || right.correlations[i] >= Threshold));
        return new
        {
            passed = transport && left.passed && right.passed && good >= 95,
            playback_db = PlaybackDb,
            transport, good_windows = good, window_ms = 100, threshold = Threshold,
            interruption_resolution_ms = 1, cable_a = left, cable_b = right
        };
    }

    private Result Measure()
    {
        var data = MemoryMarshal.Cast<byte, short>(buffer.AsSpan(0, bytes));
        var frames = data.Length / 2;
        var valid = !overflow && frames >= 12 * Rate;
        if (cable == 0)
        {
            int peak = 0;
            foreach (var sample in data) peak = Math.Max(peak, Math.Abs((int)sample));
            return new(valid, frames, peak, null, [], [], []);
        }

        int onset = 0;
        while (onset < frames && Math.Abs((int)data[2 * onset]) < 512 &&
            Math.Abs((int)data[2 * onset + 1]) < 512) onset++;
        var scores = new double[100];
        var offsets = new int[100];
        if (!valid || onset > 3 * Rate || onset + 11 * Rate > frames)
            return new(false, frames, null, null, scores, offsets, []);

        // Never move or skip a capture window. Realign the known reference only.
        var reference = DeterministicSignal.Create(cable, 12 * Rate, profile);
        var expected = MemoryMarshal.Cast<byte, short>(reference);
        var gaps = new List<int>();
        int gap = 0, lag = 0;
        for (int i = 0; i < 100; ++i)
        {
            int start = Rate + i * Window;
            var block = data.Slice((onset + start) * 2, Window * 2);
            var score = Compare(block, expected, start + lag);
            if (score < Threshold)
            {
                // A short marker nominates a lag. Only both full channels can pass it.
                foreach (int marker in new[] { 0, Window / 2, Window - Millisecond })
                {
                    int candidate = FindLag(block, expected, start, marker, lag);
                    double aligned = Compare(block, expected, start + candidate);
                    if (aligned > score) { lag = candidate; score = aligned; }
                    if (score >= Threshold) break;
                }
            }
            offsets[i] = lag;
            scores[i] = score;
            // Group consecutive 1 ms correlation losses across 100 ms boundaries.
            // Reacquire after a slip so a short loss is not counted as a whole window.
            int localLag = i == 0 ? lag : offsets[i - 1];
            for (int m = 0; m < Window; m += Millisecond)
            {
                var slice = block.Slice(m * 2, Millisecond * 2);
                bool lost = Compare(slice, expected, start + m + localLag) < Threshold;
                if (lost)
                {
                    gap++;
                    if (Compare(slice, expected, start + m + lag) >= Threshold) localLag = lag;
                    else if (gap == 1 || gap % 10 == 0)
                    {
                        var candidate = FindLag(block, expected, start, m, localLag);
                        if (Compare(slice, expected, start + m + candidate) >= Threshold)
                            localLag = candidate;
                    }
                }
                else if (gap > 0) { gaps.Add(gap); gap = 0; }
            }
        }
        if (gap > 0) gaps.Add(gap);
        CryptographicOperations.ZeroMemory(reference);
        return new(true, frames, null, onset, scores, offsets, gaps.ToArray());
    }

    private static int FindLag(ReadOnlySpan<short> block, ReadOnlySpan<short> expected,
        int start, int marker, int prior)
    {
        var probe = block.Slice(2 * marker, 2 * Millisecond);
        int best = prior;
        double highest = 0.9;
        for (int delta = -Window; delta <= Window; delta++)
        {
            int lag = prior + delta;
            if (start + lag < 0 || start + lag + Window > expected.Length / 2) continue;
            double score = Compare(probe, expected, start + marker + lag);
            if (score > highest) { highest = score; best = lag; }
        }
        return best;
    }

    // Signed normalized correlation, with one common lag and the worse stereo score.
    private static double Compare(ReadOnlySpan<short> block, ReadOnlySpan<short> reference, int frame)
    {
        double minimum = 1;
        if (frame < 0 || frame * 2 + block.Length > reference.Length) return 0;
        for (int channel = 0; channel < 2; channel++)
        {
            double dot = 0, xx = 0, yy = 0;
            for (int i = channel; i < block.Length; i += 2)
            {
                double x = block[i], y = reference[2 * frame + i];
                dot += x * y;
                xx += x * x;
                yy += y * y;
            }
            if (xx == 0 || yy == 0) return 0;
            minimum = Math.Min(minimum, dot / Math.Sqrt(xx * yy));
        }
        return minimum;
    }

    internal static bool SelfTest()
    {
        foreach (var profile in new[] { SignalProfile.IndependentStereo, SignalProfile.QuadratureTone })
        {
            var provider = new DeterministicSignalProvider(1, Window, profile, s1Level: true);
            var lead = EndpointSet.BytesPerSecond / 2;
            var output = new byte[lead + Window * 4];
            int n = provider.Read(output, 0, lead + 3);
            if (n != lead + 3 || provider.Read(output, n, output.Length - n) != output.Length - n)
                return false;
            var sent = MemoryMarshal.Cast<byte, short>(output.AsSpan(lead));
            var original = MemoryMarshal.Cast<byte, short>(DeterministicSignal.Create(1, Window, profile));
            for (int i = 0; i < sent.Length; i++)
                if (Math.Abs((int)sent[i]) > 1036 || Math.Abs(sent[i] - original[i] * PlaybackScale) > 0.5)
                    return false;
            if (Compare(sent, original, 0) < Threshold) return false;
        }
        using var active = new S1Measurement(1, SignalProfile.IndependentStereo);
        active.Append(DeterministicSignal.Create(1, 12 * Rate));
        if (active.Measure() is not { passed: true, good_windows: 100, interruption_count: 0 })
            return false;
        active.buffer.AsSpan(Rate * 4, 5 * Window * 4).Clear();
        if (active.Measure() is not { passed: true, good_windows: 95, interruptions_ms: [500] })
            return false;
        active.buffer.AsSpan((Rate + 5 * Window) * 4, Window * 4).Clear();
        if (active.Measure() is not { passed: false, good_windows: 94 }) return false;
        using var inactive = new S1Measurement(0, SignalProfile.IndependentStereo);
        inactive.bytes = 12 * EndpointSet.BytesPerSecond;
        inactive.buffer[0] = 1;
        if (!inactive.Measure().passed) return false;
        inactive.buffer[0] = 2;
        if (inactive.Measure().passed) return false;

        using var tone = new S1Measurement(2, SignalProfile.QuadratureTone);
        tone.Append(DeterministicSignal.Create(2, 12 * Rate, SignalProfile.QuadratureTone));
        if (tone.Measure() is not { passed: true, good_windows: 100 }) return false;
        // A slip at a block boundary must not condemn all subsequent windows.
        var shifted = DeterministicSignal.Create(1, 12 * Rate);
        shifted.AsSpan(3 * Rate * 4 + 48).CopyTo(shifted.AsSpan(3 * Rate * 4));
        shifted.CopyTo(active.buffer, 0);
        return active.Measure() is { passed: true, good_windows: 100, interruption_count: 1 };
    }
}
