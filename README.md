# FireStarter Bridge — JUCE Plugin

A small **JUCE 8** plugin (VST3 + Standalone) that reads the host DAW's
tempo, playhead position, time signature and transport, and broadcasts
them as JSON over localhost UDP (port 48131, ~20 Hz + heartbeat). The
**FireStarter app** listens: its DAW tempo follows the host exactly,
and its Session grid locks to the host's bar lines — auditions and
stacks locked to the playing beat, which is impossible from outside
a DAW without this bridge.

Audio passes through untouched. The editor is a native status
readout (tempo / bar / beat / link state) — no WebView, no sidecar
files. In the Standalone, an internal 120 BPM clock drives the same
broadcast so the link can be tested without a DAW.

---

## One-time repo setup (your only manual build steps)

1. Create a **new private repo** on GitHub named `FireStarter-Plugin`.
2. The project files get pushed into it (root of the repo = this
   folder) — everything **except** `WORKFLOW_build.yml`.
3. **Paste the workflow (once):** in the GitHub web UI choose
   *Add file → Create new file*, name it `.github/workflows/build.yml`,
   and paste the full contents of `WORKFLOW_build.yml`. Commit.
   (The Muse GitHub App can't push workflow files — this paste is
   the one step only you can do, same as Harmony Web.)
4. The Actions build starts on the push (or **Actions** tab →
   *Build (Windows)* → *Run workflow*).

## Every build after that

- Push any change → **Actions** → download the
  **FireStarterBridge-Windows** artifact:
  - `FireStarter Bridge.vst3` — the plugin bundle
  - `FireStarter Bridge.exe` — the standalone (link tester)

## Install (on your PC)

Copy **`FireStarter Bridge.vst3`** into:

```
C:\Program Files\Common Files\VST3\
```

Then rescan plugins in Cubase / Maschine / FL Studio and load
**FireStarter Bridge** on any track or group. Open FireStarter —
the DAW tempo at the top follows the host and reads LINKED while
the plugin is loaded. Press play in the DAW, start the Session in
FireStarter: it starts on the host's next bar line.
