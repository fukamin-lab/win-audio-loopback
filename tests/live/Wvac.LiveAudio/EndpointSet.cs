using System.Buffers.Binary;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using NAudio.CoreAudioApi;
using NAudio.Wave;

namespace Wvac.LiveAudio;

internal enum EndpointRole
{
    CableAPlayback,
    CableARecording,
    CableBPlayback,
    CableBRecording
}

internal sealed class EndpointSet : IDisposable
{
    public const int SampleRate = 48_000;
    public const int Channels = 2;
    public const int BitsPerSample = 16;
    public const int BytesPerFrame = 4;
    public const int BytesPerSecond = SampleRate * BytesPerFrame;
    public static WaveFormat CanonicalFormat => new WaveFormatExtensible(SampleRate, BitsPerSample, Channels);

    private static readonly IReadOnlyDictionary<EndpointRole, (string Name, DataFlow Flow)> Contract =
        new Dictionary<EndpointRole, (string, DataFlow)>
        {
            [EndpointRole.CableAPlayback] = ("Virtual Cable A Playback", DataFlow.Render),
            [EndpointRole.CableARecording] = ("Virtual Cable A Recording", DataFlow.Capture),
            [EndpointRole.CableBPlayback] = ("Virtual Cable B Playback", DataFlow.Render),
            [EndpointRole.CableBRecording] = ("Virtual Cable B Recording", DataFlow.Capture)
        };

    private readonly Dictionary<EndpointRole, MMDevice> _devices;

    private EndpointSet(Dictionary<EndpointRole, MMDevice> devices, bool exactNames, bool exactFlows,
        bool formatSupported, bool volumeReady, bool duplicateFree)
    {
        _devices = devices;
        ExactNames = exactNames;
        ExactFlows = exactFlows;
        FormatSupported = formatSupported;
        VolumeReady = volumeReady;
        DuplicateFree = duplicateFree;
    }

    public bool ExactNames { get; }
    public bool ExactFlows { get; }
    public bool FormatSupported { get; }
    public bool VolumeReady { get; }
    public bool DuplicateFree { get; }
    public bool IsComplete => _devices.Count == Contract.Count && ExactNames && ExactFlows &&
                              FormatSupported && VolumeReady && DuplicateFree;

    public MMDevice this[EndpointRole role] => _devices[role];

    public static EndpointSet FindAndValidate()
    {
        using var enumerator = new MMDeviceEnumerator();
        var matches = new Dictionary<EndpointRole, List<(MMDevice Device, DataFlow Flow)>>();
        foreach (var role in Contract.Keys)
        {
            matches[role] = new List<(MMDevice, DataFlow)>();
        }

        foreach (var flow in new[] { DataFlow.Render, DataFlow.Capture })
        {
            foreach (var device in enumerator.EnumerateAudioEndPoints(flow, DeviceState.Active))
            {
                EndpointRole? matchedRole = null;
                foreach (var pair in Contract)
                {
                    if (StringComparer.Ordinal.Equals(pair.Value.Name, device.FriendlyName))
                    {
                        matchedRole = pair.Key;
                        break;
                    }
                }
                if (matchedRole is { } role)
                {
                    matches[role].Add((device, flow));
                }
                else
                {
                    device.Dispose();
                }
            }
        }

        var duplicateFree = matches.Values.All(list => list.Count <= 1);
        var exactNames = matches.Values.All(list => list.Count == 1);
        var exactFlows = exactNames && matches.All(pair => pair.Value[0].Flow == Contract[pair.Key].Flow);
        var selected = new Dictionary<EndpointRole, MMDevice>();
        foreach (var pair in matches)
        {
            if (pair.Value.Count == 1 && pair.Value[0].Flow == Contract[pair.Key].Flow)
            {
                selected[pair.Key] = pair.Value[0].Device;
            }
            else
            {
                foreach (var match in pair.Value)
                {
                    match.Device.Dispose();
                }
            }
        }

        var formatSupported = selected.Count == Contract.Count && selected.Values.All(SupportsContractFormat);
        var volumeReady = selected.Count == Contract.Count && selected.Values.All(IsVolumeReady);
        return new EndpointSet(selected, exactNames, exactFlows, formatSupported, volumeReady, duplicateFree);
    }

    private static bool SupportsContractFormat(MMDevice device)
    {
        try
        {
            using var client = device.AudioClient;
            var format = CanonicalFormat;
            return client.IsFormatSupported(AudioClientShareMode.Shared, format) &&
                   client.IsFormatSupported(AudioClientShareMode.Exclusive, format);
        }
        catch (COMException)
        {
            return false;
        }
    }

    private static bool IsVolumeReady(MMDevice device)
    {
        try
        {
            var volume = device.AudioEndpointVolume;
            return !volume.Mute && volume.MasterVolumeLevelScalar >= 0.99f;
        }
        catch (COMException)
        {
            return false;
        }
    }

    public void Dispose()
    {
        foreach (var device in _devices.Values)
        {
            device.Dispose();
        }
        _devices.Clear();
    }
}

internal sealed class DefaultEndpointSnapshot : IDisposable
{
    private readonly MMDeviceEnumerator _enumerator;
    private readonly Dictionary<(DataFlow Flow, Role Role), string?> _ids;

    private DefaultEndpointSnapshot(MMDeviceEnumerator enumerator,
        Dictionary<(DataFlow Flow, Role Role), string?> ids)
    {
        _enumerator = enumerator;
        _ids = ids;
    }

    public static DefaultEndpointSnapshot Take()
    {
        var enumerator = new MMDeviceEnumerator();
        var ids = new Dictionary<(DataFlow, Role), string?>();
        foreach (var flow in new[] { DataFlow.Render, DataFlow.Capture })
        {
            foreach (var role in new[] { Role.Console, Role.Multimedia, Role.Communications })
            {
                ids[(flow, role)] = TryGetDefaultId(enumerator, flow, role);
            }
        }
        return new DefaultEndpointSnapshot(enumerator, ids);
    }

    public bool IsUnchanged()
    {
        return _ids.All(pair => StringComparer.Ordinal.Equals(
            pair.Value, TryGetDefaultId(_enumerator, pair.Key.Flow, pair.Key.Role)));
    }

    public string CreateDigest(ReadOnlySpan<byte> key)
    {
        var keyCopy = key.ToArray();
        try
        {
            using var hmac = new HMACSHA256(keyCopy);
            foreach (var pair in _ids.OrderBy(pair => (int)pair.Key.Flow).ThenBy(pair => (int)pair.Key.Role))
            {
                var valueBytes = pair.Value is null ? Array.Empty<byte>() : Encoding.UTF8.GetBytes(pair.Value);
                var header = new byte[7];
                header[0] = checked((byte)(int)pair.Key.Flow);
                header[1] = checked((byte)(int)pair.Key.Role);
                header[2] = pair.Value is null ? (byte)0 : (byte)1;
                BinaryPrimitives.WriteInt32LittleEndian(header.AsSpan(3), valueBytes.Length);

                hmac.TransformBlock(header, 0, header.Length, null, 0);
                if (valueBytes.Length > 0)
                {
                    hmac.TransformBlock(valueBytes, 0, valueBytes.Length, null, 0);
                }

                CryptographicOperations.ZeroMemory(header);
                CryptographicOperations.ZeroMemory(valueBytes);
            }

            hmac.TransformFinalBlock(Array.Empty<byte>(), 0, 0);
            var hash = hmac.Hash!;
            try
            {
                return Convert.ToHexString(hash);
            }
            finally
            {
                CryptographicOperations.ZeroMemory(hash);
            }
        }
        finally
        {
            CryptographicOperations.ZeroMemory(keyCopy);
        }
    }

    private static string? TryGetDefaultId(MMDeviceEnumerator enumerator, DataFlow flow, Role role)
    {
        try
        {
            using var device = enumerator.GetDefaultAudioEndpoint(flow, role);
            return device.ID;
        }
        catch (COMException)
        {
            return null;
        }
    }

    public void Dispose() => _enumerator.Dispose();
}
