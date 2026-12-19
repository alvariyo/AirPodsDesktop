// SPDX-License-Identifier: GPL-3.0-only
// Build with the WPods 0.4.5 user application. The Windows service is unchanged.
using System.IO.Pipes;
using System.Text.Json;
using WPods.Core;

namespace WPods.Ui;

internal sealed partial class TrayApp
{
    private readonly CancellationTokenSource _desktopStop = new();

    // All continuations run on the Windows Forms context, like the tray commands.
    // One request at a time. Never expose a raw AAP or service command.
    private async Task ServeDesktopAsync()
    {
        CancellationToken stop = _desktopStop.Token;
        while (!stop.IsCancellationRequested)
        {
            try
            {
                using var pipe = new NamedPipeServerStream("AirPodsDesktop.WPods.v1",
                    PipeDirection.InOut, 1, PipeTransmissionMode.Byte,
                    PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly, 1024, 4096);
                await pipe.WaitForConnectionAsync(stop);
                await ServePanelAsync(pipe, stop);
            }
            catch (OperationCanceledException) when (stop.IsCancellationRequested)
            {
                return;
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException
                or JsonException or InvalidOperationException or OperationCanceledException
                or ArgumentException)
            {
                // A disconnected or malformed client must not affect audio or the tray app.
                await Task.Delay(750);
            }
        }
    }

    private async Task ServePanelAsync(Stream pipe, CancellationToken stop)
    {
        byte[] buffer = new byte[512];
        AapSession? previous = null;
        AapSession? startedHere = null;
        string token = "";
        try
        {
            while (!stop.IsCancellationRequested)
            {
                using var timeout = CancellationTokenSource.CreateLinkedTokenSource(stop);
                timeout.CancelAfter(TimeSpan.FromSeconds(10));
                int used = 0;
                do
                {
                    if (used == buffer.Length) return;
                    int count = await pipe.ReadAsync(buffer.AsMemory(used), timeout.Token);
                    if (count == 0) return;
                    used += count;
                } while (buffer[used - 1] != '\n');

                using JsonDocument doc = JsonDocument.Parse(buffer.AsMemory(0, used));
                JsonElement request = doc.RootElement;
                if (request.ValueKind != JsonValueKind.Object ||
                    !request.TryGetProperty("action", out JsonElement field)) return;
                string? action = field.GetString();
                AapSession? current = _connections.Session;
                bool ok = action == "read";
                if (current is not null && current == previous && !ok &&
                    current.State.Status == SessionStatus.Ready &&
                    request.TryGetProperty("token", out JsonElement key) && key.GetString() == token &&
                    request.TryGetProperty("value", out JsonElement arg) && arg.TryGetInt32(out int value))
                {
                    bool running = current.State.HeartRate is HeartRateStatus.Starting or HeartRateStatus.Streaming;
                    ok = await ApplyDesktopCommandAsync(current, action, value, timeout.Token);
                    if (ok && action == "pulse")
                    {
                        if (value == 1 && !running) startedHere = current;
                        if (value == 0) startedHere = null;
                    }
                }
                if (current != _connections.Session)
                {
                    ok = false;
                    current = null;
                }
                if (current != previous)
                {
                    previous = current;
                    token = Guid.NewGuid().ToString("N");
                }
                object reply = current?.State.Status == SessionStatus.Ready
                    ? DesktopState(current, token, ok)
                    : new { ready = false, ok };
                await pipe.WriteAsync(JsonSerializer.SerializeToUtf8Bytes(reply), timeout.Token);
                await pipe.WriteAsync(new byte[] { 10 }, timeout.Token);
            }
        }
        finally
        {
            // Do not stop a stream that the user started in WPods.
            if (startedHere is not null && startedHere == _connections.Session && !_exiting)
                await startedHere.SetHeartRateAsync(false);
        }
    }

    private object DesktopState(AapSession session, string token, bool ok)
    {
        DeviceState s = session.State;
        bool Has(DeviceCapabilities flag) => s.Capabilities.HasFlag(flag);
        bool stereo = Models.FromModelNumber(s.ModelNumber)?.StereoMic == true;
        var mic = _settings.Mic;
        return new
        {
            ready = true, ok, token,
            address = session.Address.ToString("X12"),
            model = s.ModelName ?? Models.FromModelNumber(s.ModelNumber)?.Name,
            left = s.LeftBattery.Percent, right = s.RightBattery.Percent, @case = s.CaseBattery.Percent,
            leftCharging = s.LeftBattery.Status == BatteryStatus.Charging,
            rightCharging = s.RightBattery.Status == BatteryStatus.Charging,
            caseCharging = s.CaseBattery.Status == BatteryStatus.Charging,
            leftEar = s.LeftEar?.ToString(), rightEar = s.RightEar?.ToString(),
            mode = (int?)s.ListeningMode, noise = Has(DeviceCapabilities.ListeningMode),
            adaptive = Has(DeviceCapabilities.Adaptive), off = s.AllowOff != false,
            conversation = Has(DeviceCapabilities.ConversationAwareness) ? s.ConversationAwareness : null,
            volume = Has(DeviceCapabilities.PersonalizedVolume) ? s.PersonalizedVolume : null,
            ear = Has(DeviceCapabilities.EarDetection) ? s.EarDetection : null,
            one = Has(DeviceCapabilities.OneBudAnc) ? s.OneBudAnc : null,
            side = Has(DeviceCapabilities.MicSide) ? (int?)s.MicSide : null,
            stereo, mic = (int)mic.EffectiveMode(_settings.Get(session.Address).MicMode),
            modes = mic.Modes.Select(m => (int)m).ToArray(), micStatus = _mic.Status.ToString(),
            pulse = s.HeartRateSupported ? s.HeartRate.ToString() : null,
            bpm = s.HeartRate == HeartRateStatus.Streaming ? s.HeartRateBpm : null
        };
    }

    private async Task<bool> ApplyDesktopCommandAsync(AapSession session, string? action, int value,
        CancellationToken cancel)
    {
        DeviceState s = session.State;
        bool Has(DeviceCapabilities flag) => s.Capabilities.HasFlag(flag);
        bool on = value == 1;
        switch (action)
        {
            case "mode" when Has(DeviceCapabilities.ListeningMode) && value is >= 1 and <= 4:
                if ((value == 1 && s.AllowOff == false) ||
                    (value == 4 && !Has(DeviceCapabilities.Adaptive))) return false;
                return await session.SetListeningModeAsync((ListeningMode)value, cancel);
            case "side" when value is >= 0 and <= 2 && Has(DeviceCapabilities.MicSide):
                return await session.SetMicSideAsync((MicSide)value, cancel);
            case "mic" when value is >= 0 and <= 2 &&
                Models.FromModelNumber(s.ModelNumber)?.StereoMic == true &&
                _settings.Mic.Modes.Contains((MicMode)value):
                return await ApplyHostSettingsAsync(session.Address,
                    h => h with { MicMode = (MicMode)value }, toast: false);
        }
        if (value is not (0 or 1)) return false;
        return action switch
        {
            "conversation" when Has(DeviceCapabilities.ConversationAwareness) =>
                await session.SetConversationAwarenessAsync(on, cancel),
            "volume" when Has(DeviceCapabilities.PersonalizedVolume) =>
                await session.SetPersonalizedVolumeAsync(on, cancel),
            "ear" when Has(DeviceCapabilities.EarDetection) =>
                await session.SetEarDetectionAsync(on, cancel),
            "one" when Has(DeviceCapabilities.OneBudAnc) =>
                await session.SetOneBudAncAsync(on, cancel),
            "pulse" when s.HeartRateSupported => await session.SetHeartRateAsync(on),
            _ => false
        };
    }
}
