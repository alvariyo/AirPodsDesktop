// SPDX-License-Identifier: GPL-3.0-only
using System.Diagnostics;

namespace WPods.Ui;

internal sealed partial class TrayApp
{
    // Only the private copy launched by the portable panel has these two variables.
    // Ask the normal WinForms exit handler to stop audio and dispose the session.
    private void WatchPortablePanel()
    {
        if (!int.TryParse(Environment.GetEnvironmentVariable("APD_PANEL_PID"), out int pid) ||
            Environment.GetEnvironmentVariable("APD_PANEL_CLOSE") is not string closed)
            return;

        Process? parent = null;
        EventWaitHandle? signal = null;
        try
        {
            parent = Process.GetProcessById(pid);
            signal = EventWaitHandle.OpenExisting(closed);
        }
        catch (Exception ex) when (ex is ArgumentException or WaitHandleCannotBeOpenedException
            or InvalidOperationException or UnauthorizedAccessException)
        {
            parent?.Dispose();
            _ui.Post(_ => Exit(), null);
            return;
        }
        var watch = new System.Windows.Forms.Timer { Interval = 500 };
        watch.Tick += (_, _) =>
        {
            if (!_exiting && !signal.WaitOne(0) && !parent.HasExited)
                return;
            watch.Dispose();
            signal.Dispose();
            parent.Dispose();
            if (!_exiting)
                Exit();
        };
        watch.Start();
    }
}
