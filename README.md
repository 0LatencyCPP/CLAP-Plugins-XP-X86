# CLAP-Plugins-XP-X86
A lightweight, zero-bloat C++03 template &amp; starter framework for building native Windows XP / Win32 CLAP synthesizers and DSP plugins in Visual Studio 2010 Pro.


# XP-CLAP-Synth-Kit (Visual Studio 2010 Pro)

A lightweight, zero-bloat C++ starter kit and template repository for rapidly building **native Windows XP / Win32 `.clap` synthesizers and DSP instruments** in **Visual Studio 2010 Pro (`v100` platform toolset)**.

Most official CLAP examples rely on C++17/C++20, modern CMake, and DirectX 12 / VSTGUI frameworks that break on older toolchains and require Windows 7/10+ runtime APIs. This repository strips away all modern framework overhead—leaving a clean, single-file C++03 architecture built directly on top of the MIT-licensed `clap.h` C ABI.

---

## Why Use This Starter Kit?

- **Zero Modern Toolchain Friction:** Compiles natively in Visual Studio 2010 Pro (`v100` toolset) with zero CMake or C++17 dependencies.
- **True Windows XP & Win32 Compatibility:** Outputs pure Win32 `.clap` binaries with zero Windows 7/10+ kernel imports—runs natively in XP-compatible CLAP hosts (like REAPER) or inside legacy DAWs (like Ableton Live 9) via a VST2-to-CLAP bridge.
- **Rapid Synth Prototyping:** Fork or duplicate the template file, drop your own oscillator, filter, or experimental DSP math into the sample loop, add parameters, and press **F7** to compile a working `.clap` synth in seconds.
- **Automatic Host UI:** Exposes clean `CLAP_EXT_PARAMS` metadata so host DAWs and wrapper bridges automatically generate sliders and automation lanes without requiring external GUI libraries.
- **100% MIT Licensed:** Free for open-source, commercial, or experimental builds.

---

## Included Starter Templates

- **`templates/MinimalClapSynth.cpp`** — Barebones polyphonic CLAP synth skeleton with MIDI/CLAP note handling and parameter boilerplate ready for custom DSP.
- **`examples/ClapSawDemoXP.cpp`** — Full 32-voice polyphonic, 7-voice stereo unison sawtooth + Cytomic Simper SVF multimode filter synth (backported from Surge Synth Team's `clap-saw-demo`).

---

## Quick Start: Creating a New CLAP Synth

1. **Prerequisites:** Download the pure C headers from [free-audio/clap](https://github.com) (e.g., `C:\clap-main\include`).
2. **Open Project:** Open `ClapSawDemo.sln` in **Visual Studio 2010 Pro**.
3. **Configure Paths:** Ensure `C:\clap-main\include` is listed under **Project Properties -> C/C++ -> General -> Additional Include Directories** and **Target Extension** is set to `.clap`.
4. **Customize & Build:** Edit the voice `step()` DSP math and parameter table, press **F7**, and load the compiled `.clap` binary into your DAW or CLAP bridge.

---

## License

MIT License — built on the [CLAP Audio Plugin API](https://github.com).
