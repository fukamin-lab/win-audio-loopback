using System.Diagnostics;
using System.Runtime.InteropServices;
using NAudio.CoreAudioApi;

namespace Wvac.LiveAudio;

// Shared-mode diagnostics. No waveform or device identifiers leave the process.
internal static class QualityCheck
{
    const int Rate = 48_000, Block = 480, Window = 10 * Rate;
    static readonly double[] Levels = [-48, -36, -32, -31, -30.5, -30, -29.5, -29, -24, -18, -12, -6, 0];
    const int Step = Rate / 2;

    // Two independent 9-bit symbols per frame. Odd/even frames use disjoint
    // left symbols. Four-frame matches are required when acquiring a new lag.
    static short Symbol(int cable, int frame, int channel)
    {
        uint x = unchecked((uint)frame + (uint)(cable * 2 + channel) * 0x9e3779b9u);
        x = unchecked((x ^ (x >> 16)) * 0x7feb352du);
        x = unchecked((x ^ (x >> 15)) * 0x846ca68bu);
        int v = (int)((x ^ (x >> 16)) & 511);
        if (channel == 0) v = (v & ~1) | (frame & 1);
        return (short)(v * 4 - 1022);
    }

    static short Send(int cable, int frame, int channel, bool sweep)
    {
        if (!sweep || frame < Rate) return Symbol(cable, frame, channel);
        int step = (frame - Rate) / Step;
        if (step >= Levels.Length) return 0;
        double phase = 2 * Math.PI * (frame % 48) / 48;
        return (short)Math.Round(32767 * Math.Pow(10, Levels[step] / 20)
            * (channel == 0 ? Math.Sin(phase) : Math.Cos(phase)));
    }

    sealed class Meter
    {
        double xx, yy, xy, error;
        int n;
        public int Peak, Clipped;
        public double Correlation => xy / Math.Max(1, Math.Sqrt(xx * yy));
        public double Ratio => Math.Sqrt(yy / Math.Max(1, xx));
        public double Snr => 10 * Math.Log10(Math.Max(1, xx) / Math.Max(1e-12, error));
        public void Add(double expected, int actual)
        {
            xx += expected * expected;
            xy += expected * actual;
            yy += (double)actual * actual;
            error += (actual - expected) * (actual - expected);
            Peak = Math.Max(Peak, Math.Abs(actual));
            if (Math.Abs(actual) >= 32766) Clipped++;
            n++;
        }
        public object SweepRow(double db) => new { db, n, Peak, Clipped, Correlation, Ratio, Snr };
    }

    sealed class Analysis(int cable, int seconds, bool sweep)
    {
        readonly Meter[] levels = Levels.Select(_ => new Meter()).ToArray();
        readonly List<double> early = [], late = [];
        readonly long[] submitted = new long[1000];
        readonly short[] history = new short[8];
        readonly List<object> windows = [];
        Meter left = new(), right = new();
        int baselinePeak, baselineN, peak;
        double baselinePower;
        int received, origin = -1, lag, bad, firstBad, measured;
        public int Missing, Duplicate, Unknown, Silence, Matched, FailedWindows;
        public int WindowCount => windows.Count;
        public double MinCorrelation = 1, MinSnr = 300, MinGain = double.MaxValue, MaxGain;
        public void Sent(int block, long ticks) => submitted[block % submitted.Length] = ticks;

        bool Match(int frame, int index)
        {
            if (frame < 0) return false;
            int pos = 2 * (index & 3);
            return Math.Abs(history[pos] - Symbol(cable, frame, 0)) <= 2 &&
                   Math.Abs(history[pos + 1] - Symbol(cable, frame, 1)) <= 2;
        }

        bool Sync(int frame)
        {
            for (int k = 0; k < 4; ++k)
                if (!Match(frame - k, received - k)) return false;
            return true;
        }

        public void Sample(short l, short r, long ticks)
        {
            peak = Math.Max(peak, Math.Max(Math.Abs((int)l), Math.Abs((int)r)));
            int pos = 2 * (++received & 3);
            history[pos] = l;
            history[pos + 1] = r;
            if (origin < 0)
            {
                if (received <= 2400)
                {
                    baselinePeak = Math.Max(baselinePeak, Math.Max(Math.Abs((int)l), Math.Abs((int)r)));
                    baselinePower += (double)l * l + (double)r * r;
                    baselineN += 2;
                }
                if (received >= 4 && Sync(3)) origin = received - 3;
                return;
            }
            int t = received - origin;
            if (seconds == 0)
            {
                if (Match(t, received)) Matched++;
                return;
            }
            if (t >= seconds * Rate || t < Rate) return;
            measured++;
            if (sweep)
            {
                int step = (t - Rate) / Step;
                if (step >= Levels.Length || (t - Rate) % Step is < 2400 or >= Step - 2400) return;
                levels[step].Add(Send(cable, t, 0, true), l);
                levels[step].Add(Send(cable, t, 1, true), r);
                return;
            }

            // Fixed capture windows. A resync never hides a loss from SNR/correlation.
            left.Add(Symbol(cable, t, 0), l);
            right.Add(Symbol(cable, t, 1), r);
            if (measured % Window == 0)
            {
                double corr = Math.Min(left.Correlation, right.Correlation);
                double snr = Math.Min(left.Snr, right.Snr);
                double lo = Math.Min(left.Ratio, right.Ratio), hi = Math.Max(left.Ratio, right.Ratio);
                MinCorrelation = Math.Min(MinCorrelation, corr);
                MinSnr = Math.Min(MinSnr, snr);
                MinGain = Math.Min(MinGain, lo);
                MaxGain = Math.Max(MaxGain, hi);
                if (corr < .999 || snr < 60 || lo < .995 || hi > 1.005) FailedWindows++;
                windows.Add(new { corr, snr, lo, hi });
                left = new();
                right = new();
            }
            int frame = t + lag;
            if (!Match(frame, received) || bad != 0)
            {
                if (bad++ == 0) firstBad = t;
                if (Math.Abs((int)l) <= 2 && Math.Abs((int)r) <= 2) { Silence++; return; }
                if (bad < 4 || (bad > 12 && bad % 480 != 0)) return;
                int delta = 0;
                while (delta <= Rate && !Sync(frame + delta) &&
                       (delta == 0 || !Sync(frame - delta))) delta++;
                if (delta > Rate) return;
                if (!Sync(frame + delta)) delta = -delta;
                if (delta > 0) Missing += delta;
                if (delta < 0) Duplicate -= delta;
                // Account for unrecognised frames separately from inferred index jumps.
                Unknown += Math.Max(0, t - firstBad - 3 - Math.Max(0, -delta));
                lag += delta;
                frame += delta;
                bad = 0;
            }
            Matched++;
            if (frame % Block != 0 || frame < Rate || frame >= seconds * Rate) return;
            long sent = submitted[frame / Block % submitted.Length];
            if (sent == 0 || ticks < sent) return;
            double ms = Stopwatch.GetElapsedTime(sent, ticks).TotalMilliseconds;
            if (frame < Rate + Window) early.Add(ms);
            if (frame >= seconds * Rate - Window) late.Add(ms);
        }

        static double? Median(List<double> samples)
        {
            if (samples.Count < 900) return null;
            samples.Sort();
            return samples[samples.Count / 2];
        }

        public bool Detected => origin >= 0 && Matched >= Block;
        public object Report()
        {
            var start = Median(early);
            var end = Median(late);
            return new { baselinePeak, baselineN, baselineRms = baselinePower > 0 ?
                    10 * Math.Log10(baselinePower / baselineN / 1073741824) : (double?)null,
                cable, received, peak, origin, measured, Matched, Missing, Duplicate,
                Unknown, pending = bad, Silence, MinCorrelation, MinSnr, MinGain, MaxGain,
                FailedWindows, windows, start, end, delta = end - start,
                firstSamples = early.Count, lastSamples = late.Count,
                sweep = sweep ? levels.Select((m, i) => m.SweepRow(Levels[i])) : null };
        }
    }

    sealed class Pair : IDisposable
    {
        readonly int cable, seconds;
        readonly bool sweep;
        readonly AudioClient input, output;
        readonly AutoResetEvent ready = new(false);
        public void WaitForPeriod() => ready.WaitOne(10);
        readonly AudioCaptureClient capture;
        readonly AudioRenderClient render;
        readonly short[] tx = new short[Block * 2], rx;
        public readonly Analysis Analyzer;
        int sent, packets, discontinuities, underruns, timestampErrors;
        long previousWrite;
        double maxWriteInterval;
        bool recording, playing;
        public int StopErrors;
        public bool InstrumentFault => discontinuities != 0 || underruns != 0;
        public bool Complete => sent >= (seconds + 1) * Rate;

        public Pair(EndpointSet devices, int number, int duration, bool measureLevels)
        {
            cable = number;
            seconds = duration == 0 ? 1 : duration;
            sweep = measureLevels;
            Analyzer = new(cable, duration, sweep);
            input = devices[number == 1 ? EndpointRole.CableARecording : EndpointRole.CableBRecording].AudioClient;
            output = devices[number == 1 ? EndpointRole.CableAPlayback : EndpointRole.CableBPlayback].AudioClient;
            input.Initialize(AudioClientShareMode.Shared, AudioClientStreamFlags.None,
                2_000_000, 0, EndpointSet.CanonicalFormat, Guid.Empty);
            output.Initialize(AudioClientShareMode.Shared, AudioClientStreamFlags.EventCallback,
                2_000_000, 0, EndpointSet.CanonicalFormat, Guid.Empty);
            output.SetEventHandle(ready.SafeWaitHandle.DangerousGetHandle());
            capture = input.AudioCaptureClient;
            render = output.AudioRenderClient;
            rx = new short[input.BufferSize * 2];
        }

        public void Record() { input.Start(); recording = true; }
        public void Play() { Write(); output.Start(); playing = true; }

        public void Write()
        {
            int padding = output.CurrentPadding;
            if (playing && padding == 0 && sent < seconds * Rate + 12 * Block) underruns++;
            while (padding + Block <= Math.Min(4 * Block, output.BufferSize) && !Complete)
            {
                for (int i = 0; i < Block; i++)
                    for (int ch = 0; ch < 2; ch++)
                        tx[i * 2 + ch] = sent < 12 * Block || sent >= seconds * Rate + 12 * Block ? (short)0 :
                            Send(cable, sent + i - 12 * Block, ch, sweep);
                IntPtr data = render.GetBuffer(Block);
                Marshal.Copy(tx, 0, data, tx.Length);
                render.ReleaseBuffer(Block, AudioClientBufferFlags.None);
                long now = Stopwatch.GetTimestamp();
                if (previousWrite != 0)
                    maxWriteInterval = Math.Max(maxWriteInterval,
                        Stopwatch.GetElapsedTime(previousWrite, now).TotalMilliseconds);
                previousWrite = now;
                if (sent >= 12 * Block) Analyzer.Sent(sent / Block - 12, now);
                padding += Block;
                sent += Block;
            }
        }

        public void Read()
        {
            while (capture.GetNextPacketSize() > 0)
            {
                IntPtr data = capture.GetBuffer(out int frames, out var flags);
                long now = Stopwatch.GetTimestamp();
                try
                {
                    if (packets++ > 0 && flags.HasFlag(AudioClientBufferFlags.DataDiscontinuity))
                        discontinuities++;
                    if (flags.HasFlag(AudioClientBufferFlags.TimestampError)) timestampErrors++;
                    if (flags.HasFlag(AudioClientBufferFlags.Silent)) Array.Clear(rx, 0, frames * 2);
                    else Marshal.Copy(data, rx, 0, frames * 2);
                }
                finally { capture.ReleaseBuffer(frames); }
                for (int i = 0; i < frames; ++i)
                    Analyzer.Sample(rx[2 * i], rx[2 * i + 1], now);
            }
        }

        public void Stop()
        {
            try { if (playing) output.Stop(); } catch { StopErrors++; }
            try { if (recording) input.Stop(); } catch { StopErrors++; }
            playing = recording = false;
        }

        public object Report() => new { packets, discontinuities, underruns, timestampErrors,
            maxWriteInterval, StopErrors, sent, data = Analyzer.Report() };

        public void Dispose()
        {
            Stop();
            input.Dispose();
            output.Dispose();
            ready.Dispose();
            Array.Clear(rx);
            Array.Clear(tx);
        }
    }

    static object Measure(EndpointSet devices, DefaultEndpointSnapshot defaults,
        int seconds, bool playbackFirst, out bool passed, out int stopErrors)
    {
        using var a = new Pair(devices, 1, seconds, seconds == 8);
        using var b = new Pair(devices, 2, seconds, seconds == 8);
        var timer = Stopwatch.StartNew();
        try
        {
            if (playbackFirst) { a.Play(); b.Play(); a.Record(); b.Record(); }
            else { a.Record(); b.Record(); a.Play(); b.Play(); }
            while (!a.Complete || !b.Complete)
            {
                a.Write();
                b.Write();
                a.Read();
                b.Read();
                if (seconds == 0 && timer.ElapsedMilliseconds >= 350) break;
                if (timer.Elapsed.TotalSeconds > seconds + 30) throw new TimeoutException();
                a.WaitForPeriod();
            }
        }
        finally { a.Stop(); b.Stop(); }
        if (!defaults.IsUnchangedStrict()) throw new InvalidOperationException("Defaults changed");
        stopErrors = a.StopErrors + b.StopErrors;
        bool fault = a.InstrumentFault || b.InstrumentFault;
        passed = !fault && stopErrors == 0 && a.Analyzer.Detected && b.Analyzer.Detected;
        return new { seconds, playbackFirst, elapsed = timer.Elapsed.TotalSeconds,
            fault, stopErrors, a = a.Report(), b = b.Report() };
    }

    static object PositiveRequest(AudioEndpointVolume volume)
    {
        // Only a documented range rejection or a clamp to unity is acceptable.
        int hr = 0;
        try { volume.MasterVolumeLevel = 6f; }
        catch (Exception ex) when (ex.HResult == unchecked((int)0x80070057)) { hr = ex.HResult; }
        return new { requestedDb = 6, hresult = $"0x{hr:X8}", readDb = volume.MasterVolumeLevel };
    }

    static object Controls(EndpointSet devices, DefaultEndpointSnapshot defaults, string mode)
    {
        var a = devices[EndpointRole.CableARecording];
        var b = devices[EndpointRole.CableBRecording];
        var va = a.AudioEndpointVolume;
        var vb = b.AudioEndpointVolume;
        object State() => new { a = EndpointSet.Snapshot(a), b = EndpointSet.Snapshot(b) };
        object? positive = null;
        object before, result, after;
        try
        {
            if (mode == "maximum")
            {
                positive = new { a = PositiveRequest(va), b = PositiveRequest(vb) };
                va.MasterVolumeLevel = vb.MasterVolumeLevel = -6f;
                if (va.MasterVolumeLevel != -6f || vb.MasterVolumeLevel != -6f)
                    throw new InvalidOperationException();
                va.MasterVolumeLevelScalar = vb.MasterVolumeLevelScalar = 1f;
            }
            else
            {
                var muteA = mode == "mute-a";
                (muteA ? va : vb).Mute = true;
                (muteA ? vb : va).MasterVolumeLevel = -6f;
            }
            before = State();
            result = Measure(devices, defaults, mode == "maximum" ? 8 : 2, false, out _, out _);
            after = State();
        }
        finally
        {
            foreach (var v in new[] { va, vb })
            {
                v.MasterVolumeLevel = 0f;
                v.Mute = false;
            }
        }
        if (!defaults.IsUnchangedStrict() || !EndpointSet.IsVolumeReady(a) || !EndpointSet.IsVolumeReady(b))
            throw new InvalidOperationException();
        return new { positive, before, result, after, restored = State() };
    }

    public static object Run(string mode)
    {
        if (!EndpointSet.HostedProbe) throw new InvalidOperationException();
        using var defaults = DefaultEndpointSnapshot.TakeStrict();
        var visibility = EndpointSet.InspectVisibility().EnumeratedFlows[DataFlow.Capture];
        if (visibility.TotalCount != 2 || visibility.ActiveCount != 2)
            throw new InvalidOperationException();
        if (mode != "repeat")
        {
            using var devices = EndpointSet.FindAndValidate();
            if (!devices.IsComplete) throw new InvalidOperationException();
            if (mode is "maximum" or "mute-a" or "mute-b")
                return Controls(devices, defaults, mode);
            return Measure(devices, defaults, mode == "levels" ? 8 : 1801, false, out _, out _);
        }

        int recordFirstOk = 0, playFirstOk = 0, stops = 0;
        var failures = new List<object>();
        for (int i = 0; i < 200; ++i)
        {
            using var devices = EndpointSet.FindAndValidate();
            if (!devices.IsComplete) throw new InvalidOperationException();
            bool playFirst = i % 2 != 0;
            var result = Measure(devices, defaults, 0, playFirst, out bool ok, out int errors);
            stops += errors;
            if (!ok) failures.Add(new { index = i, result });
            else if (playFirst) playFirstOk++;
            else recordFirstOk++;
            if (stops != 0) break;
        }
        return new { recordFirstOk, playFirstOk, stops, failures };
    }

    public static bool SelfTest()
    {
        static Analysis Simulate(int slip)
        {
            var a = new Analysis(1, 11, false);
            for (int i = 0; i < 11 * Rate; ++i)
            {
                int frame = i + (i >= 2 * Rate ? slip : 0);
                short Sample(int channel) => Symbol(1, frame, channel);
                a.Sample(Sample(0), Sample(1), 0);
            }
            return a;
        }
        var clean = Simulate(0);
        var drop = Simulate(1);
        var duplicate = Simulate(-1);
        return clean.WindowCount == 1 && clean.FailedWindows == 0 &&
            clean.Matched == Window && clean.Missing == 0 && clean.Duplicate == 0 &&
            drop.Missing == 1 && drop.Duplicate == 0 && drop.FailedWindows == 1 &&
            duplicate.Duplicate == 1 && duplicate.Missing == 0 && duplicate.FailedWindows == 1;
    }
}
