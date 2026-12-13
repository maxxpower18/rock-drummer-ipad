# Rock Drummer (iPad AUv3 & Windows VST3)

A MIDI drummer plugin in the spirit of Logic Pro's Drummer. It makes no sound on its own:
it plays your drum kit (Drum Machine Designer, Drum Kit Designer, REM.DAW Drum Pad/Sampler, EZdrummer, SSD, etc.).

- **16 Parts** (Intro, Verse, Pre-Chorus, Chorus...), each with its own style, drummer, pattern and settings
- **Clips choose the Part**: one long note per clip (`C-2` through `D#-1`). No clip = no drums
- **Styles**: Straight Rock, Grunge, Pop-Punk, Alt Rock, Rock Ballad, and Black Metal
- **Variations**: step through numbered variations of any pattern (kick placement, ghost notes, open hats, accents)
- **Groove knobs**: complexity, humanize, dynamics, hi-hat/cymbal choice, half/normal/double-time, snare or cross-stick
- **Fills**: every 2/4/8 bars or only at the end of the Part, start beat, intensity, complexity, crash after fills, or trigger with a `C0` note
- **Kit pieces per Part**: switch kick, snare, hats, cymbals and toms on or off
- **Ending hit**: crash + kick when the last clip ends
- **Drag Part to MIDI**: hold & drag a Part onto a track in Logic Pro for iPad / REM.DAW (or tap to export via Files)
- **Kick & snare sequencer**: draw your own kick/snare; the drummer plays the rest around it
- **Kit Map & Presets**: remap each drum note, test drums with play buttons, set velocity range, and save/load/import/export `.rdkit` presets

## Install on iPad (Sideloading, No Mac Required)

1. Open the latest successful run on this repository's **Actions** tab and download **Rock-Drummer-iPad-AUv3** (`Rock-Drummer-iPad-AUv3.ipa`).
2. On your iPad, enable **Settings > Privacy & Security > Developer Mode** (if not already enabled).
3. Install the `.ipa` from your Windows 11 PC using **Sideloadly**, **AltStore (AltServer)**, or **SideStore** with your free Apple ID.
   - **Important:** When prompted about App Extensions, always choose **Keep App Extensions** (the AUv3 plugin *is* an app extension).
4. Trust your Apple ID developer profile under **Settings > General > VPN & Device Management**.
5. **Open the standalone Rock Drummer app once** on your iPad so iPadOS registers the AUv3 MIDI FX extension.
6. Refresh every 7 days (automatic over Wi-Fi with AltStore, or directly on-device with SideStore).

## Using in Logic Pro for iPad & REM.DAW

- **Logic Pro for iPad:** Create a Software Instrument track with your drum kit, then add **Rock Drummer** in the **MIDI FX** slot before the drum instrument. Draw long Part notes (`C-2` = Part 1 ... `D#-1` = Part 16, `C0` = Fill) in regions on that track, or toggle **Audition** to preview while transport is playing.
- **REM.DAW:** Add **Rock Drummer** as an AUv3 MIDI FX on your drum track (or route MIDI from Rock Drummer to your drum kit track).
- **Drag Part to MIDI:** Hold and drag **Drag Part to MIDI** onto a track to drop an editable `.mid` clip, or single-tap it to export via the iPadOS Files app.
- **Kit Map Presets:** Save/load presets directly inside the Kit Map panel, or use **Export...** / **Import...** to back up or share `.rdkit` files between iPad apps and Windows.
