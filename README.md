# mathshaper

**A JUCE VST3 waveshaper for Windows, Linux and macOS.** Choose from 33 GateRunner transfer curves or type an equation and adjust the controls it generates. See [installation and use](INSTALL.md) and the [product and DSP specification](SPECIFICATION.md).

![MathShaper plug-in editor showing a custom formula, its transfer curve, and three coefficient controls](docs/mathshaper.png)

## Build and test

Use CMake 3.22 or newer and a C++20 toolchain. From the repository root, select `windows-release`, `linux-release` or `macos-universal-release` in these commands:

```sh
cmake --preset windows-release
cmake --build --preset windows-release --parallel 2
ctest --preset windows-release --output-on-failure
```

CMake fetches the pinned JUCE revision on first configure. Pass `-DMATHSHAPER_JUCE_DIR=C:/JUCE` to use an existing matching JUCE checkout. Find the bundle at `build/<preset>/mathshaper_artefacts/Release/VST3/mathshaper.vst3`. The core tests run without JUCE when configured with `-DMATHSHAPER_BUILD_PLUGIN=OFF`. The processor test opens the native editor and needs a display or Xvfb on Linux.

The [build workflow](.github/workflows/build.yml) produces installable archives in GitHub Actions. A matching version tag stages the validated archives and checksums in a draft release. Set the CMake version before tagging. Use [the release gates below](#verification-and-release-gates) to record host and OS compatibility before publication.

## Compatibility decisions

| Decision | Reason |
| --- | --- |
| Port the optional track Waveshaper as an audio insert. | Its input and output form a reproducible comparison point. GateRunner's subsequent always-on tanh stage, master clipper, instruments and sequencer belong to the surrounding application. |
| Start disabled on Sine Fold, with 0 dB drive, 100% mix and DC block on. | This reproduces the factory track settings and makes inserting the plug-in safe for an existing mix. |
| Offer 4× oversampling by default and a selectable 1× mode. | The Web Audio graph requests 4×. The native renderer evaluates the same table at 1×. Saving the mode lets the same project render consistently live and offline. |
| Automate host bypass, Input Drive, Mix and DC block. Save curve selection, equation, coefficients and oversampling as instance state. | A custom equation can add or remove up to 16 named controls while the host keeps the same parameter IDs and automation lanes. |
| Ship Windows x64, Linux x86-64 and one universal macOS bundle with arm64 and x86_64 slices. | This yields three downloads and covers both Mac processor families. The initial support targets below are proposals to verify on actual hosts. |

The compatibility baseline is GateRunner commit `5bdf71d306ae67b40605c2d349069b7aacf56459`. Run comparisons at the optional effect boundary. The reference expression, waveshaper, track distortion and preset suites passed **46/46 tests** in the inspected checkout. These are reference results. The plug-in's own test evidence begins in milestone 1. [Reference source tree](https://github.com/ncg777/gaterunner/tree/5bdf71d306ae67b40605c2d349069b7aacf56459/src)

## Source and build design

The build uses JUCE **8.0.6** at `51a8a6d7aeae7326956d747737ccf1575e61e209`. CMake FetchContent acquires the pinned tree for CI and fresh local checkouts. [JUCE revision](https://github.com/juce-framework/JUCE/commit/51a8a6d7aeae7326956d747737ccf1575e61e209) · [JUCE CMake API](https://github.com/juce-framework/JUCE/blob/8.0.6/docs/CMake%20API.md)

| Proposed location | Responsibility |
| --- | --- |
| `CMakeLists.txt`, `CMakePresets.json` | Define the plug-in, DSP library, test executable, release build and matching CTest presets. |
| `src/core/` | Catalogue, settings normalization, parser, evaluator and LUT builder. Keep this layer independent of widgets, audio devices and the host. |
| `src/dsp/` | Prepared per-channel processing, resampling, aligned dry path, DC filter, gain ramps and table transitions. |
| `src/plugin/` | JUCE processor and editor, bus negotiation, fixed parameter layout, state serialization, build-worker ownership and host notifications. |
| `tests/`, `tests/fixtures/` | C++ tests, versioned oracle data, input vectors, state fixtures, provenance and tolerances. |
| `tools/reference/` | Developer-only fixture generator that reads a supplied checkout of the pinned GateRunner source. Normal builds and tests consume committed fixtures. |
| `.github/workflows/`, `tools/ci/` | Matrix builds, validation, archive staging and tagged draft releases. |

Declare `juce_add_plugin(mathshaper ... FORMATS VST3 PRODUCT_NAME "mathshaper")`, with effect category `Fx Distortion` supplied as the two JUCE category strings, matched audio buses, MIDI disabled and `COPY_PLUGIN_AFTER_BUILD FALSE`. Link `juce_audio_processors`, `juce_dsp` and the native GUI modules in the wrapper. Use `JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0` and `JUCE_VST3_CAN_REPLACE_VST2=0`. Set explicit vendor, bundle identifier, four-character manufacturer and product codes before the first public build. Proposed values are `ncg777`, `com.ncg777.mathshaper`, `Ncgx` and `Mshp`. Check the publisher's existing plug-ins for collisions, then record the resulting VST3 class ID in a fixture and keep it stable across platforms and releases. [JUCE plug-in example](https://github.com/juce-framework/JUCE/blob/8.0.6/examples/CMake/AudioPlugin/CMakeLists.txt)

### Ownership and real-time boundaries

1. **The processor owns the sound.** A processor-level settings model hosts the four fixed parameters and the versioned curve settings. Opening or closing the editor attaches or detaches views. Use JUCE parameter attachments for standard controls and explicit transactions for edits to text, ranges, curve choice and state recall.
2. **Prepare outside the callback.** Parse and validate text and build tables off the audio thread. Key each request by revision, active curve ID, effective coefficient values and, for Custom, its text. Keep bounded caches on the build side, initially up to 128 parsed expressions and 32 tables, matching the reference. Include the parameter values' full precision in the key. A cached table is immutable.
3. **Publish complete results.** Use a bounded, preallocated handoff of slot indices and revision numbers. Give the audio side read ownership of active/fading slots and return retired slots for reuse off-thread. Coalesce pending requests if the worker falls behind. A stale build can neither commit a table nor bypass a newer valid curve. Keep diagnostic strings on the control side. Give preview and DSP the same validated revision, with explicit pending status while a transition is waiting.
4. **Render on the sample clock.** Allocate both quality paths, delay lines, transitions and per-channel histories in `prepareToPlay`. Use sample counters across block boundaries for the 75 ms window and 10 ms fades. Keep resamplers ready for a quality change and the DC filter warm on a filter toggle. Process oversized host blocks in prepared chunks. Read atomic scalar targets, use scoped denormal handling and keep parsing, allocations, mutexes, logs, OS timers and last-owner destruction outside `processBlock`.
5. **Restore as one transaction.** Decode, normalize and resolve the saved model and its table together in the state-loading path, with a prepared initial snapshot available before rendering starts. Publish a complete replacement at a block boundary if already playing. Invalidate earlier worker requests. Apply the same revision to editor state and automation values without echoing new gestures. A save during a drag captures a coherent revision. Test immediate offline bounce with the editor unopened.
6. **End an instance cleanly.** On teardown, invalidate revisions, stop and join the worker outside the callback, then release slot storage after readers stop. Exercise editor closure, device reconfiguration and several simultaneous instances during pending edits.

## Implementation milestones

| Milestone | Work, in dependency order | Exit evidence |
| --- | --- | --- |
| 1. A loadable plug-in | Pin JUCE, set the proposed IDs, add CMake presets, a dry-through processor, a minimal native editor and the three-platform CI matrix. Add a host smoke test before building the math engine. | A fresh clone builds `mathshaper_VST3` on each runner. Unpack each archive and load the effect. Verify mono/stereo, product identity and a clean initial dry signal. |
| 2. A numerical reference | Export all 33 catalogue rows, default/min/max tables, representative custom tables, invalid cases and fixed 1× renders from the pinned source. Save inputs, sample rates, endianness, settings, source SHA and generator instructions beside them. | Two runs from the same reference revision regenerate identical fixtures. A contributor can run CTest offline against the committed data. |
| 3. Equations and tables | Implement the strict parser, name reconciliation, dedicated built-in evaluators, normalization and 8,193-probe table builder. Reuse one result for preview and playback. | All catalogue, parser-limit, table, rounding and invalid-expression cases below pass. A midpoint singularity rejects the candidate. |
| 4. Audio processing | Implement the 1× path first, then DC filtering, 4× resampling, fixed latency, dry alignment, ramps, mode and table crossfades, and invalid-state handling. | 1× matches the scalar oracle. Independent channels, partial-wet alignment, 4× alias reduction and update timing pass. Stress rapid edits while processing. |
| 5. Editor, DAW and recall | Add the grouped picker, equation field, transfer graph, numeric entry, generated rows, custom range editing and scoped reset. Wire automation and versioned save/restore. | Complete the user walkthrough and state cases below, including an invalid draft round-trip and first-block offline recall. |
| 6. Release candidate | Build from a version tag, validate extracted bundles, test the oldest claimed OS versions, run the DAW walkthrough, assemble notices and installation notes. | All required matrix and acceptance checks pass for the same commit. The release contains three archives, checksums and the tested host/OS list. |

## GitHub Actions build and delivery

Use a pull-request and `push`-to-`main` build workflow plus a tag-triggered release workflow that reuses the same build jobs. Give matrix jobs independent failure reporting. Build on GitHub-hosted machines from source. Choose explicit image labels and log the actual image, architecture, compiler, SDK, CMake, JUCE and validator revisions. Track image retirement as a toolchain change. [GitHub-hosted runner labels](https://docs.github.com/en/actions/reference/runners/github-hosted-runners)

| Job | Build and candidate runtime target | Artifact and platform check |
| --- | --- | --- |
| Windows | `windows-2022`, Visual Studio 2022 MSVC, generator architecture x64, Release. Aim for Windows 10 22H2 and Windows 11 x64. | `mathshaper-<version>-windows-x64.zip`. Verify PE machine and runtime dependencies, then scan the extracted VST3 bundle with x64 pluginval. Test on client Windows before listing it as supported. |
| Linux | `ubuntu-22.04`, GCC and Ninja, x86-64. Build against the oldest proposed Linux baseline, Ubuntu 22.04/glibc 2.35. | `mathshaper-<version>-linux-x86_64.tar.gz`. Check ELF architecture, GLIBC/GLIBCXX requirements and missing libraries. Run pluginval under Xvfb including an editor open/close. State the tested distributions in release notes. |
| macOS | `macos-15`, Apple Clang/Xcode, `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"` and proposed `CMAKE_OSX_DEPLOYMENT_TARGET=13.0`. | `mathshaper-<version>-macos-universal.zip`. Use `lipo -archs` and verify deployment metadata. Validate the extracted arm64 slice natively. A dependent `macos-15-intel` job downloads the **same archive** and loads the Intel slice. Verify macOS 13 before claiming that minimum. |

**Build job sequence**

1. Check out the requested revision and fetch the pinned JUCE source during configure. The Linux job installs JUCE's development dependencies, Ninja, Xvfb and xauth. The packaging script downloads pluginval v1.0.4 and verifies its SHA-256 before running it. [JUCE Linux dependencies](https://github.com/juce-framework/JUCE/blob/8.0.6/docs/Linux%20Dependencies.md)
2. Provide three release presets named `windows-release`, `linux-release` and `macos-universal-release`. Configure with `cmake --preset <preset>`, build with `cmake --build --preset <preset> --config Release`, and run `ctest --preset <preset> -C Release --output-on-failure`. The build preset includes both `mathshaper_VST3` and the test target. Keep application installation separate from building.
3. Stage the *entire* `mathshaper.vst3` bundle, including JUCE's platform binary, resources and generated VST3 manifest. Archive the bundle plus install instructions and notices. Create the Linux tarball with mode bits intact and the Mac ZIP with a bundle-aware tool such as `ditto`. Upload the archive file so the artifact service cannot strip permissions inside the bundle. [GitHub artifact permission handling](https://github.com/actions/upload-artifact#permission-loss)
4. Unpack into a clean directory and validate that exact bundle with `pluginval --strictness-level 5 <bundle-path>`. Use an architecture-matched validator. Treat a nonzero exit as a failed CI check, retain logs even on failure, and record the archive SHA-256. Run level 10 on tagged candidates in addition to the basic check. [pluginval headless validation](https://github.com/Tracktion/pluginval#running-in-headless-mode)
5. For `vX.Y.Z` tags, the workflow checks the CMake version and stages a draft release after the matrix passes. It uses read-only permissions for build/PR jobs and release-write access only for the draft job. The draft includes the exact tested archive bytes and `SHA256SUMS`. The current packages omit publisher signing and Apple notarization.

**Installation proof.** Copy the extracted bundle to a user VST3 directory and rescan in a host. Document `%LOCALAPPDATA%\Programs\Common\VST3` on Windows (and `%CommonProgramFiles%\VST3` for a system-wide install), `~/.vst3` on Linux and `~/Library/Audio/Plug-ins/VST3` on macOS. Include an uninstall instruction to remove that bundle. GateRunner's source is MIT-licensed. Carry its copyright and license with ported material. Before distributing, record the project's chosen JUCE 8 licensing route and include applicable framework/SDK notices in the packages. [VST3 installation directories](https://steinbergmedia.github.io/vst3_dev_portal/pages/Technical%2BDocumentation/Locations%2BFormat/Plugin%2BLocations.html) · [GateRunner license](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/LICENSE) · [JUCE 8.0.6 license](https://github.com/juce-framework/JUCE/blob/8.0.6/LICENSE.md)

## Verification and release gates

| Area | Procedure and passing condition |
| --- | --- |
| Catalogue and language | Compare IDs, group order, displayed formulas, parameter names, defaults, ranges and steps against the fixture manifest. Exercise every function and arity, reserved names, scientific notation, raw length, tree height, node count, 16/17 names, negative ties, `-2^2`, and invalid intermediates. Compare success/error category, inferred rows and values. |
| LUT parity | Compare all 4,097 stored entries for each of the 33 defaults, all-min and all-max configurations, plus mixed-parameter and custom cases. Require exact endpoints/values for designated algebraic fixtures and maximum absolute error ≤ 2e-6 for transcendental fixtures. Reject any wrong discontinuity bin or invalid midpoint even if the average error is small. |
| Native audio | Use the original scalar processor for expected impulse, constant, ramp, overrange and seeded-noise vectors. Match 1× after alignment for DC on/off, several mixes and drives. Start with ≤ 2e-6 maximum absolute error for normalized float32 vectors. Dry settled paths must match bit-for-bit for finite inputs after latency compensation. Check exact simple examples in the specification. |
| 4× audio and latency | At 48 kHz render a 7.5 kHz sine with Hard Clip at default `k=2`, 0 dB drive, DC off and 100% mix. Compare the 10.5 kHz alias bin over one second after settling. Require at least 12 dB reduction at amplitude 0.75 and 8 dB at amplitude 0.8. An ideally filtered 4× clip at those inputs still produces higher harmonics that fold into the measured bin. Capture a low-frequency sine and the same clip case from a pinned browser graph as a second reference. Target agreement within 1 dB on the low-frequency fundamental and first material harmonics (above −60 dBFS). Log browser version, filter settings, input levels and measured differences. Measure dry impulse position against reported latency in every mode and verify the partially wet signal has aligned transients. |
| Transitions and robustness | Use a fake sample clock with irregular blocks. Edits at 0 and 50 ms must select the latest curve at 75 ms and finish the fade at 85 ms, within one sample once the table is ready. Submit edits during a fade, a stale completion after an error, and a new valid formula after bypass. Test repeated mode switches and zero-mix recovery. Inject non-finite input on one active channel and verify finite recovery and unaffected output on the other. |
| Rates, blocks and real-time load | Exercise mono/stereo at 44.1, 48, 88.2, 96 and 192 kHz with blocks of 0, 1, 17, 64, 511, 1024 and an oversized block. Repartition the same render and compare after alignment. Instrument the callback for allocations and lock acquisition, both with zero allowed after prepare. Log callback time during a 60-second release-build run, eight stereo instances, 48 kHz/128 frames and sustained edits. Qualify on a named machine with zero missed deadlines and record its CPU and host. |
| Recall and automation | Test a saved session on another OS, inactive built-in overrides, previous names after syntax failure, a changed range, metadata-only edits, bypassed parameters, unsupported/corrupt state and two differently configured instances. Reopen the editor during playback. Bounce a just-restored active custom formula immediately and twice offline with varying buffer sizes. Reverse automated Drive, Mix and bypass during a ramp. The project stays reproducible and existing lanes keep their targets. |
| Host and packaging | On every candidate run the matrix validator. In at least one VST3 DAW per OS, scan the installed archive, insert the effect in mono and stereo, automate a control, reopen a saved project and export audio. Include native Apple Silicon and Intel loads. Record host/OS versions with the archive hash. Compare product/class IDs across builds and re-open a project saved with the previous candidate. |

**Musician's walkthrough.** Insert the effect on a sustained tone and confirm the initial dry sound. Enable Sine Fold, raise `k`, and blend it back with Mix. Choose Custom and enter `sin(k*x+p)`. Set `p` to 0.5, edit its range, and toggle DC block. Switch to Staircase, set `n` to 7, then return to Custom and check both values by switching back and forth. Enter `1/x` and listen for dry audio while the graph explains the error. Save and reload the invalid draft. Fix the formula, save an active instance and bounce with the editor closed. This one project exercises sound, editing, failure recovery and recall.

**Release evidence.** Record the exact commits, numerical comparison summary, spectral measurements, validator results for each binary architecture, manual host checks, tested minimum OS versions, signing status and archive hashes. The published compatibility list should describe the systems that passed. A future GateRunner or JUCE update gets a separate fixture or toolchain change with its audible differences reviewed before adopting it.
