# Kiln

A multiband saturator VST3 for personal use in Sonar (BandLab). Up to 6 bands, 15 saturation styles, per-band drive, dynamics, feedback and tone, two LFOs, two envelope followers and an 8-slot modulation matrix, with a live spectrum display.

This zip contains source code. Sonar needs a Windows build, so use one of the two routes below.

## Route 1: GitHub builds it for you (nothing to install)

1. Create a free GitHub account if you do not have one, then create a new **private** repository.
2. Upload the contents of this folder to it (on the repository page: Add file, Upload files, drag everything in, including the hidden `.github` folder). If the `.github` folder will not upload through the browser, use GitHub Desktop instead, which handles hidden folders.
3. Open the **Actions** tab. A run called "Build Kiln (Windows VST3)" starts by itself and takes about 15 minutes. If it does not start, choose the workflow on the left and press **Run workflow**.
4. When the run turns green, open it and download **Kiln-VST3-Windows** from the Artifacts section at the bottom. Unzip it.
5. Right-click `install_vst3.bat` and choose **Run as administrator**.
6. Open Sonar and rescan plugins (Preferences, VST Settings, Scan). Kiln appears under effects.

## Route 2: build on your own PC

1. Install Visual Studio 2022 Community with the "Desktop development with C++" workload, and Git for Windows.
2. Double-click `build_windows.bat`. The first run downloads JUCE and takes 10 to 15 minutes.
3. Right-click `dist\install_vst3.bat` and choose **Run as administrator**, then rescan plugins in Sonar.

The plugin is installed to `C:\Program Files\Common Files\VST3\Kiln.vst3`.

## Using Kiln

- **Display**: double-click empty space to split a band, drag a divider to move it, double-click a divider to remove it. Drag up or down inside a band to change its drive. Right-click a band for split, remove, reset, solo, mute and bypass.
- **Band panel**: pick a style, then Drive, Dynamics (negative compresses, positive expands the level that feeds the saturator), Feedback with its own frequency, Low and High tone, Mix and Level. The small picture is the live transfer curve.
- **Modulation**: right-click any knob and choose "Modulate with...". A teal ring shows the modulation moving. The matrix underneath lets you pick source, target and amount directly. LFOs can lock to Sonar's tempo with Sync.
- **Global**: Input, Mix and Output, oversampling (Off, 2x, 4x, 8x), Auto Gain, 11 factory presets. The window can be resized.
- **Latency**: oversampling adds delay. Kiln reports it to Sonar so tracks stay aligned.

## What has and has not been tested

Tested on Linux: all styles at every oversampling setting stay stable at extreme settings, all presets run at 44.1, 48 and 96 kHz and in mono, clean multiband splitting is flat to within a tiny fraction of a dB, state save and restore, band add and remove, modulation, and the pluginval validator at strictness level 8.

Not tested: running inside Sonar on Windows. If the GitHub build shows a red error, or something looks or sounds wrong in Sonar, send the error text or a description to Claude.

## Developer notes

- JUCE 8.0.6 is downloaded automatically by CMake. Pass `-DKILN_JUCE_DIR=path` to use an existing checkout.
- `-DKILN_BUILD_TESTS=ON` builds `KilnTest` (headless DSP tests) and `KilnShot` (renders the editor to PNG).
- JUCE is licensed under AGPLv3 or a commercial licence. This project is intended for personal use only, not for distribution or resale.
