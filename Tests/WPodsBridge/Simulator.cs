// SPDX-License-Identifier: GPL-3.0-only
// Only the WPods host and hardware are simulated. The pipe and request handler are production code.
namespace WPods.Core;

[Flags]
internal enum DeviceCapabilities
{
    ListeningMode = 1, Adaptive = 2, MicSide = 4, ConversationAwareness = 8,
    PersonalizedVolume = 16, EarDetection = 32, OneBudAnc = 64
}

internal enum SessionStatus { Initializing, Ready }
internal enum ListeningMode { Off = 1, NoiseCancellation, Transparency, Adaptive }
internal enum MicSide { Automatic, Right, Left }
internal enum MicMode { Standard, VoiceIsolation, WideSpectrum }
internal enum BatteryStatus { Charging, Discharging }
internal enum HeartRateStatus { Off, Starting, Streaming }
internal record Battery(int? Percent, BatteryStatus Status);
internal record HostSettings(MicMode MicMode);
internal record Model(string Name, bool StereoMic);
internal static class Models
{
    public static Model FromModelNumber(string number) => new("AirPods Pro 3", true);
}

internal class DeviceState
{
    public DeviceCapabilities Capabilities { get; set; } = DeviceCapabilities.ListeningMode |
        DeviceCapabilities.MicSide | DeviceCapabilities.ConversationAwareness |
        DeviceCapabilities.PersonalizedVolume | DeviceCapabilities.EarDetection;
    public SessionStatus Status { get; set; } = SessionStatus.Ready;
    public string ModelNumber => "A3063";
    public string? ModelName => null;
    public Battery LeftBattery => new(73, BatteryStatus.Discharging);
    public Battery RightBattery => new(87, BatteryStatus.Discharging);
    public Battery CaseBattery => new(null, BatteryStatus.Charging);
    public string? LeftEar => "InEar";
    public string? RightEar => "InCase";
    public ListeningMode? ListeningMode { get; set; }
    public bool? AllowOff => false;
    public bool? ConversationAwareness { get; set; } = false;
    public bool? PersonalizedVolume { get; set; } = false;
    public bool? EarDetection { get; set; } = true;
    public bool? OneBudAnc { get; set; }
    public MicSide? MicSide { get; set; }
    public bool HeartRateSupported { get; set; } = true;
    public HeartRateStatus HeartRate { get; set; }
    public byte? HeartRateBpm => 82;
}

internal sealed class AapSession(ulong address)
{
    public ulong Address { get; } = address;
    public DeviceState State { get; } = new();
    public ValueTask<bool> SetListeningModeAsync(ListeningMode mode, CancellationToken ct)
    {
        State.ListeningMode = mode;
        return new(true);
    }
    public ValueTask<bool> SetMicSideAsync(MicSide side, CancellationToken ct)
    {
        State.MicSide = side;
        return new(true);
    }
    public ValueTask<bool> SetConversationAwarenessAsync(bool on, CancellationToken ct)
    {
        State.ConversationAwareness = on;
        return new(true);
    }
    public ValueTask<bool> SetPersonalizedVolumeAsync(bool on, CancellationToken ct)
    {
        State.PersonalizedVolume = on;
        return new(true);
    }
    public ValueTask<bool> SetEarDetectionAsync(bool on, CancellationToken ct)
    {
        State.EarDetection = on;
        return new(true);
    }
    public ValueTask<bool> SetOneBudAncAsync(bool on, CancellationToken ct)
    {
        State.OneBudAnc = on;
        return new(true);
    }
    public Task<bool> SetHeartRateAsync(bool on)
    {
        State.HeartRate = on ? HeartRateStatus.Streaming : HeartRateStatus.Off;
        return Task.FromResult(true);
    }
}
