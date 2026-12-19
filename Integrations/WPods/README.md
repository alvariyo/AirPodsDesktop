# Optional WPods client for AirPodsDesktop

This GPL-3.0 integration extends the [WPods 0.4.5](https://github.com/FPNDev/wpods/tree/v0.4.5)
desktop client. It leaves the service and drivers unchanged. A stock WPods client does not
expose the control channel. The AirPodsDesktop panel works with basic Bluetooth data without it.

Build with PowerShell 7, Git and .NET SDK 10.0.402 on Windows x64. Run
`./Build.ps1` from this folder. This fetches the pinned release, adds the partial class and
two lifecycle calls and builds a managed client in `Build/WPods/client`. To rebuild offline
from the source archive, extract it, apply the same changes in Build.ps1 and use the same
dotnet build command with a local NuGet cache.

## Using the portable panel

The Controles x64 build includes the modified WPods.dll and its source. It never installs
the WPods service, a driver or a startup entry. Windows output volume and mute work on
the bound Bluetooth pair without the WPods service. The panel only offers advanced controls
when a session reports the same Bluetooth address as the bound AirPods.

If the WPods 0.4.5 service is already running and its client is in the default Program Files
directory, exit the regular WPods tray client, leave its service running, then press
**Iniciar complemento de WPods**. This creates a temporary copy of the user client,
substitutes the matching managed assembly there and starts the copy. The panel signals
the temporary client to exit on shutdown. The original installation stays intact.

## Using the optional client

1. Only proceed on a machine with a working WPods 0.4.5 installation. WPods takes control
   of the Bluetooth adapter and presents a virtual one to Windows. Review its hardware and
   driver requirements first. This build does not install WPods or any drivers.
2. Exit the WPods tray client. Keep its service running. Make a separate private copy of
   the complete 0.4.5 client program directory, including native audio libraries, web UI,
   models and locales. Replace only WPods.dll in that copy with this build.
3. Launch WPods.exe from that copy as the same Windows user as AirPodsDesktop. Only one
   WPods client may run. Both programs must select the same pair. Open the AirPodsDesktop
   tray menu and choose **AirPods controls**. Use only one app for automatic pause.
4. To revert, exit the modified client and start the original. Never copy this assembly
   into a different version. The stock client may start instead after sign-in.

The local pipe is available to the current Windows user. It carries device status, including
the address for matching, and a short list of control requests. It never streams audio.
Start pulse readings explicitly. Stop them before leaving the panel. No history is stored
by AirPodsDesktop. The virtual microphone is provided by WPods. Choose its A2DP recording
endpoint in the calling application. Microphone processing runs on the PC.

This is an experimental independent integration. It is not endorsed by WPods or Apple.
The companion archive contains upstream source, the changes and build instructions.
