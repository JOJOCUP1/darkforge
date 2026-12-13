# darkforge

## გახსნა Windows-ზე

GitHub-ზე აირჩიე **Code → Download ZIP**. არქივი მთლიანად ამოიღე საქაღალდეში და იქიდან გახსენი პროექტი.

ორჯერ დააწკაპუნე OPEN.cmd-ზე. თანდართული პროგრამა აწყობილია Windows x64-ისთვის.

**დამატებით**  
Windows-ზე საჭიროა CMake და Visual Studio-ს C++ კომპონენტები.

## შემოწმება

Windows-ის Release ვერსია აიწყო CMake-ით.

---

## თავდაპირველი ინსტრუქცია

# DARKFORGE 0.1 — Windows instrument preview

DARKFORGE is a native C++20/JUCE techno instrument. This delivery is a working first implementation of the requested system, not a finished professional DAW. It uses original synthesis and local deterministic procedural composition. It has no network runtime dependency, subscription, AI claims, imported recordings, or protected presets.

## Start

Download the Windows portable ZIP from [GitHub Releases](https://github.com/JOJOCUP1/DARKFORGE/releases), extract it into a writable folder and run **DARKFORGE.exe**. Click **PLAY**. If needed, select your output in **AUDIO / MIDI**. The original Hybrid / F Phrygian demo is loaded by default. Start with a low physical listening level.

Choose a style, key, scale and seed; adjust the composition controls; click **GENERATE**. Edit any resulting note or sound, build an energy curve, enable **FOLLOW ARRANGEMENT**, perform with scenes/macros, and use **EXPORT WAV**. All generation runs on your computer.

Read [the user guide](docs/USER_GUIDE.md), [feature report](docs/FEATURE_REPORT.md), and [test report](docs/TEST_RESULTS.md). Source architecture and project format are documented alongside them.

![DARKFORGE native interface](docs/verification/DARKFORGE-interface.png)

## Repository and downloads

- The Windows portable release contains DARKFORGE.exe, darkforge_cli.exe, darkforge_tests.exe and original rendered WAV examples.
- examples/: original editable demo projects; their WAV masters and stems are included in the portable release.
- Source/, Tests/, CMakeLists.txt, scripts/: the primary application source and reproducible build entrypoint.
- docs/: user guide, feature limits, continuation plan, architecture, tests and persistence.
- licenses/ and LICENSE.txt: dependency notices and open-source terms.

This repository and the complete source ZIP include the pinned JUCE modules and build tools (unused demo apps and their sample recordings are omitted) in third_party/JUCE. No Git submodule initialization is needed. The application source is licensed under AGPLv3; see THIRD_PARTY_NOTICES.md. The application's source license does not claim ownership of the user's generated music.

## Build

Use Visual Studio C++ Build Tools (2019 16.11 or later), Windows SDK, CMake 3.22+, Ninja and PowerShell. From this repository's root or the full source package:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build.ps1 -Jobs 4
```

This selects a supported Microsoft x64 toolchain, builds Release with a static C++ runtime, and runs CTest. JUCE 8.0.12 is pinned to commit 29396c22c93392d6738e021b83196283d6e4d850. No download is required if the full source package has been extracted. MinGW is not supported by this JUCE release.

```powershell
.\darkforge_cli.exe --demo .\MyDemo.darkforge Hybrid 303909
.\darkforge_cli.exe --render .\MyMaster.wav 16 .\MyDemo.darkforge
.\darkforge_cli.exe --render .\MasterOnly.wav 8 .\MyDemo.darkforge --master-only
.\darkforge_tests.exe .\test-results
```

The CLI renderer writes a 24-bit / 48 kHz master, six stems, and the associated project. The GUI offers all supported rates and formats. For a full arrangement, enable arrangement mode in the project and choose enough export bars to cover it.



