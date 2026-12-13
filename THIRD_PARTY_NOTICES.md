# DARKFORGE third-party notices

This delivery uses the open-source license route. DARKFORGE application source is supplied under GNU AGPL version 3 (LICENSE.txt). This is an original local application with no paid services, telemetry, downloaded sound samples, or bundled third-party presets. User-authored/generated project files and rendered music are not placed under the application source license by this project.

JUCE 8.0.12 is pinned to commit 29396c22c93392d6738e021b83196283d6e4d850. JUCE modules are used under AGPLv3, not JUCE's commercial license. The full source archive contains the unmodified framework modules/build tools and their original notices in third_party/JUCE. See JUCE/LICENSE.md and module headers. Official source: https://github.com/juce-framework/JUCE/tree/8.0.12

Windows audio includes WASAPI and the bundled ASIO implementation. ASIO SDK components are used under their GPLv3 alternative (licenses/GPL-3.0.txt), with original Steinberg notices retained. No ASIO logo or endorsement is implied. ASIO availability still depends on a compatible installed hardware driver.

Linked JUCE modules may incorporate: HarfBuzz (Old MIT plus file-specific licenses), SheenBidi (Apache 2.0), libpng/zlib (zlib), jpeglib (Independent JPEG Group), FLAC and Ogg/Vorbis (BSD), and Windows system libraries. Their complete notices remain with the included framework source; selected notices are duplicated in licenses. Although audio_utils brings framework audio processor infrastructure, DARKFORGE does not enable plugin hosting. Third-party platform sources for unused operating systems remain in the module source archive; their presence does not imply those features are built into the Windows application.

The Microsoft C/C++ runtime is linked statically using the installed Visual Studio Build Tools. Build tools themselves are not redistributed. No non-system DLLs should be required by this release; dependency inspection is included in the test report.

Do not remove license notices or distribute this AGPL build as closed-source. A separate JUCE commercial licensing arrangement and dependency review would be needed for a different distribution model. This file records the engineering integration choices, not a legal opinion.

Unused JUCE demo apps and their audio recordings are omitted from this corresponding-source package. No compiled dependency source files were changed. The required modules and extras/Build toolchain are included; optional JUCE_BUILD_EXAMPLES and JUCE_BUILD_EXTRAS targets are not part of this delivery.

