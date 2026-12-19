// SPDX-License-Identifier: GPL-3.0-only
using System.IO.Pipes;
using System.Text.Json;
using System.Text.Json.Nodes;
using WPods.Core;

namespace WPods.Ui;

internal sealed partial class TrayApp
{
    private sealed class Host
    {
        public volatile AapSession? Session;
        public Host Mic => this;
        public string Status => "NotActive";
        public MicMode[] Modes => [MicMode.Standard, MicMode.VoiceIsolation];
        public MicMode EffectiveMode(MicMode mode) => mode;
        public HostSettings Current { get; set; } = new(MicMode.Standard);
        public HostSettings Get(ulong address) => Current;
    }

    private readonly Host _connections = new(), _settings = new(), _mic = new();
    private bool _exiting => false;
    private Task<bool> ApplyHostSettingsAsync(ulong address, Func<HostSettings, HostSettings> set, bool toast)
    {
        _settings.Current = set(_settings.Current);
        return Task.FromResult(true);
    }

    private static void Check(bool success, string reason)
    {
        if (!success) throw new InvalidOperationException(reason);
    }

    public static Task Main() => new TrayApp().RunAsync().WaitAsync(TimeSpan.FromSeconds(20));

    private async Task RunAsync()
    {
        var server = ServeDesktopAsync();
        var original = new AapSession(0x2027);
        var other = new AapSession(0x200E);
        using (var client = new NamedPipeClientStream(".", "AirPodsDesktop.WPods.v1",
                   PipeDirection.InOut, PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly))
        {
            await client.ConnectAsync(3000);
            using var reader = new StreamReader(client);
            string token = "";
            async Task<JsonNode> Send(string action, int value = 0, bool accepted = true)
            {
                var bytes = JsonSerializer.SerializeToUtf8Bytes(new { action, value, token });
                await client.WriteAsync(bytes);
                await client.WriteAsync(new byte[] { 10 });
                var reply = JsonNode.Parse((await reader.ReadLineAsync())!)!;
                Check(reply["ok"]!.GetValue<bool>() == accepted, action);
                return reply;
            }

            Check(!(await Send("read"))["ready"]!.GetValue<bool>(), "No pair");
            _connections.Session = original;
            var state = await Send("read");
            Check(state["address"]!.GetValue<string>() == "000000002027", "Address");
            Check(state["left"]!.GetValue<int>() == 73 && state["case"] is null, "Battery");
            Check(state["bpm"] is null, "Sensor must not start on read");
            await Send("mode", 2, false);
            token = state["token"]!.GetValue<string>();
            await Send("mode", 1, false);
            await Send("mode", 4, false);
            original.State.Capabilities |= DeviceCapabilities.Adaptive;
            Check((await Send("mode", 4))["mode"]!.GetValue<int>() == 4, "Adaptive");
            await Send("volume", 2, false);
            await Send("volume", 1);
            await Send("conversation", 1);
            await Send("ear", 0);
            await Send("one", 1, false);
            await Send("side", 2);
            await Send("mic", 2, false);
            await Send("mic", 1);
            Check(original.State.PersonalizedVolume == true && original.State.EarDetection == false &&
                  original.State.ConversationAwareness == true && original.State.MicSide == MicSide.Left &&
                  _settings.Current.MicMode == MicMode.VoiceIsolation, "Forwarded controls");
            await Send("unsupported", 1, false);
            _connections.Session = other;
            await Send("mode", 2, false);
            await Send("mode", 2, false);
            Check(other.State.ListeningMode is null, "Stale request reached a different pair");
            token = (await Send("read"))["token"]!.GetValue<string>();
            Check((await Send("pulse", 1))["bpm"]!.GetValue<int>() == 82, "Pulse");
        }
        for (int i = 0; i < 50 && other.State.HeartRate != HeartRateStatus.Off; ++i)
            await Task.Delay(20);
        Check(other.State.HeartRate == HeartRateStatus.Off, "Sensor still on after disconnect");
        _desktopStop.Cancel();
        await server;
        Console.WriteLine("OK: pipe, device binding, controls, capability checks and pulse cleanup.");
    }
}
