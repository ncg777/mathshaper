# mathshaper · Product and DSP specification

**Target release** — v1, a JUCE VST3 audio effect for Windows, Linux and macOS. A musician can choose a GateRunner transfer curve, adjust its coefficients, or enter an equation such as `y = sin(k*x+p)` and play audio through it. The DAW recalls the sound, the equation and its controls when the project reopens. The reference is the optional per-track Waveshaper in GateRunner revision `5bdf71d306ae67b40605c2d349069b7aacf56459`. GateRunner applies its legacy Tanh Drive as a separate, subsequent effect. The boundary for this port is the output of the optional Waveshaper, before that extra stage. [GateRunner track signal chain](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/nativeRenderer.ts)

The [implementation plan](README.md) covers milestones, build targets, release packaging and acceptance tests.

## 1. What the musician sees

On first insertion the effect is **off** and passes dry audio. **Enable** engages Sine Fold. At its default gain the curve passes through the origin and reaches ±1 at the two endpoints. Raising Input Drive pushes more of the waveform toward the ends. To hear folding within the input range, increase the curve's `k` above `PI/2`. Drive and `k` are different controls. Drive operates on the incoming audio and the graph shows the transfer function before drive.

| Control | Initial value | Behaviour |
| --- | --- | --- |
| Enable | Off | Engage or bypass the entire effect. Retain every setting when bypassed. |
| Curve | Sine Fold | Search titles and groups case-insensitively. Use the catalogue order below, with Custom last. |
| Formula | Built-in equation, read-only | In Custom, use an editable field with a 512-character counter and inline diagnostics. First custom text is `sin(k*x)` with `k = PI/2`, range 0.1…32, step 0.01. Switching curves recalls the existing custom draft. |
| Coefficients | Per selected curve | Each row provides a labelled slider, typed numeric entry and its current value. Each built-in retains its own values, including when two curves use the same name. |
| Input Drive | 0 dB | −24…+36 dB, UI step 0.1 dB. Wet path only. |
| Mix | 100% | 0…100%, UI step 1%. Linear crossfade against the original dry signal. |
| DC block | On | Engage a 10 Hz high-pass on the shaped signal. Useful for rectifiers, bell curves and custom offsets. |
| Oversampling | 4× | Choose 4× for the live Web Audio behaviour or 1× for the native renderer behaviour. Persist the choice per instance. |

**Preview.** Label both axes, Input horizontally and Output vertically, with −1, 0 and +1 on each. Draw the zero axes, an identity guide and the clipped transfer curve from the same validated table used by the DSP. The preview responds to equation and coefficient changes, even when the effect is off. Drive, Mix, DC block and oversampling leave the graph alone. An invalid curve displays the identity line and the reason for bypass in text. Expose the graph description and error to assistive technology. [GateRunner preview](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/components/WaveshaperPreview.vue)

**Editing.** A syntactically valid custom formula creates one row per free name in order of first appearance. Retain value, minimum, maximum and step for surviving names, remove unused rows and create new names at value 1, range −10…10, step 0.01. A syntax error preserves the previous rows while the musician fixes the text. A domain error can still have valid control rows, so the musician can fix the sound by changing a coefficient. Restore the relevant custom view and text on editor close/reopen and after switching away and back. [GateRunner controls](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/components/WaveshaperControls.vue)

**Ranges and reset.** Each custom row has expandable Minimum, Maximum and Step fields. Require finite bounds within ±1,000,000, minimum < maximum, and 0 < step ≤ span. Canonical stored step is capped at 1,000,000. Keep invalid range edits local to the field with a message. A valid range edit clamps the current value as needed. Reset on a built-in restores its factory coefficient values. Reset on Custom restores −10…10 and 0.01 for the inferred rows, preserving values within the new bounds and clamping the rest. Disable reset for an empty row set or a syntax error. [GateRunner controls](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/components/WaveshaperControls.vue)

**Native layout.** Use a resizable JUCE editor with the Enable switch and curve picker visible at the top, equation and graph together, and the Drive, Mix and DC controls accessible while the coefficient list scrolls. The full 16-row case must fit through scrolling at the minimum window size. Support keyboard search, slider arrow keys, typed numbers, a visible focus indicator and readable text at 100% and 200% scale. Keep typing focus in the equation field while a new curve is validated.

## 2. Built-in catalogue

These 33 entries, their order, factory numbers and stable string IDs are part of the compatibility contract. The step for a continuous parameter is 0.01. Integer controls have step 1 and round to the nearest integer after clamping. Preserve factory values such as `PI/2` exactly in binary64 until the table is built. The UI step controls editing increments and should allow those factory values to survive reset and recall. The four definitions with branches or a recurrence have dedicated evaluators. Their displayed notation describes those built-ins. [GateRunner curve registry](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/waveshaper.ts)

### Sine

| Curve | Stable ID | Equation | Controls, default [min, max] |
| --- | --- | --- | --- |
| Sine Fold | `sine-fold` | `sin(k*x)` | `k` PI/2 [0.1, 32] |
| Sine Phase | `sine-phase` | `sin(k*x+p)` | `k` PI/2 [0.1, 32] · `p` 0 [-PI, PI] |
| Cosine Bend | `cosine-bend` | `cos(k*x+p)` | `k` PI/2 [0.1, 32] · `p` 0 [-PI, PI] |
| Nested Sine | `nested-sine` | `sin(a*sin(b*x))` | `a` 2 [0.1, 16] · `b` 2 [0.1, 16] |
| Sine Phase Modulation | `sine-phase-modulation` | `sin(k*x+d*sin(h*x))` | `k` PI/2 [0.1, 32] · `d` 1 [0, 8] · `h` 3 [0.1, 16] |
| Dual Sine | `dual-sine` | `(sin(a*x)+m*sin(b*x))/(1+abs(m))` | `a` PI/2 [0.1, 32] · `b` PI [0.1, 32] · `m` 0.5 [-1, 1] |
| Odd Harmonic Sine | `odd-harmonic-sine` | `(sin(k*x)+m*sin(3*k*x))/(1+abs(m))` | `k` PI/2 [0.1, 10] · `m` 0.3 [-1, 1] |
| Even Harmonic Sine | `even-harmonic-sine` | `(sin(k*x)+m*sin(2*k*x))/(1+abs(m))` | `k` PI/2 [0.1, 10] · `m` 0.3 [-1, 1] |
| Power Sine | `power-sine` | `sin(k*sign(x)*abs(x)^p)` | `k` PI/2 [0.1, 32] · `p` 2 [0.1, 8] |
| Damped Sine | `damped-sine` | `sin(k*x)*exp(-d*x*x)` | `k` 6 [0.1, 32] · `d` 2 [0, 16] |

### Saturation

| Curve | Stable ID | Equation | Controls, default [min, max] |
| --- | --- | --- | --- |
| Tanh Saturation | `saturation` | `tanh(k*x)` | `k` 2 [0.1, 16] |
| Arctangent | `atan` | `(2/PI)*atan(k*x)` | `k` 2 [0.1, 32] |
| Softsign | `softsign` | `k*x/(1+abs(k*x))` | `k` 2 [0.1, 32] |
| Algebraic | `algebraic` | `k*x/sqrt(1+(k*x)^2)` | `k` 2 [0.1, 32] |
| Exponential | `exponential` | `sign(x)*(1-exp(-k*abs(x)))` | `k` 2 [0.1, 32] |
| Hard Clip | `hard-clip` | `clamp(k*x,-1,1)` | `k` 2 [0.1, 32] |

### Fold and Rectify

| Curve | Stable ID | Equation | Controls, default [min, max] |
| --- | --- | --- | --- |
| Triangle Fold | `triangle-fold` | `(2/PI)*asin(sin(k*x))` | `k` PI/2 [0.1, 32] |
| Saw Wrap | `saw-wrap` | `2*((k*x+1)/2-floor((k*x+1)/2))-1` | `k` 2 [0.1, 16] |
| Reverse Saw Wrap | `reverse-saw-wrap` | `-(2*((k*x+1)/2-floor((k*x+1)/2))-1)` | `k` 2 [0.1, 16] |
| Full Rectifier | `full-rectifier` | `abs(x)` | — |
| Half Rectifier | `half-rectifier` | `max(0,x)` | — |
| Staircase | `staircase` | `round(n*x)/n` | `n` 8 [1, 64] (integer) |

### Polynomial

| Curve | Stable ID | Equation | Controls, default [min, max] |
| --- | --- | --- | --- |
| Signed Power | `signed-power` | `sign(x)*abs(x)^p` | `p` 2 [0.1, 8] |
| Cubic Bend | `cubic-bend` | `x-a*x^3` | `a` 0.5 [-2, 2] |
| Quintic Bend | `quintic-bend` | `x-a*x^3+b*x^5` | `a` 1 [-2, 2] · `b` 0.5 [-2, 2] |
| Asymmetric Power | `asymmetric-power` | `x >= 0 ? x^p : -abs(x)^q` | `p` 2 [0.1, 8] · `q` 1 [0.1, 8] |
| Chebyshev | `chebyshev` | `T_n(x); T_0=1, T_1=x, T_n=2*x*T_(n-1)-T_(n-2)` | `n` 3 [2, 12] (integer) |
| Polynomial Blend | `polynomial-blend` | `x+a*x^2+b*x^3` | `a` 0.25 [-2, 2] · `b` -0.5 [-2, 2] |

### Bell

| Curve | Stable ID | Equation | Controls, default [min, max] |
| --- | --- | --- | --- |
| Gaussian | `gaussian` | `exp(-k*x*x)` | `k` 4 [0.1, 32] |
| Rational Bell | `rational-bell` | `1/(1+k*x*x)` | `k` 4 [0.1, 32] |
| Sinc | `sinc` | `x == 0 ? 1 : sin(k*x)/(k*x)` | `k` PI [0.1, 32] |
| Smooth Bump | `smooth-bump` | `abs(x) < 1 ? exp(1-1/(1-x*x)) : 0` | — |

### Basic

| Curve | Stable ID | Equation | Controls, default [min, max] |
| --- | --- | --- | --- |
| Identity | `identity` | `x` | — |

For Chebyshev, iterate the recurrence from order 2 through the selected order, inclusive. For Asymmetric Power, evaluate only the selected branch. Sinc returns 1 at exactly zero. Smooth Bump returns zero at and outside both endpoints. These rules avoid undefined operations during table construction.

## 3. Custom equation language

The input `x` is one signed sample on the transfer domain [−1, 1]. A formula can be a constant or can omit `x`. Use the strict GateRunner waveshaper profile. Constants are case-sensitive `PI` and `E`. Accept whitespace, decimal and scientific literals (including `.5`, `2.`, `1e-2`), parentheses, comma-separated arguments and an optional leading lowercase `y =`. Require the parser to consume the entire input. [Reference parser and evaluator](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/domain/mathExpression.ts)

| Binding order, strongest first | Rules |
| --- | --- |
| Primary and unary | Number, name, function call, parenthesized expression, prefix `+` or `-`. GateRunner gives unary signs higher precedence than powers, so `-2^2` evaluates to 4. |
| Power | `^`, right associative. `2^3^2` evaluates to 512. |
| Product | `*`, `/`, `%`, left associative. Remainder uses the sign of the dividend, so `-5%3` is −2. Multiplication must be explicit. |
| Sum | `+`, `-`, left associative. |

| Arity | Function names and conventions |
| --- | --- |
| 1 | `sin cos tan asin acos atan tanh sinh cosh sqrt abs sign exp log log10 floor ceil round`. Angles use radians, `log` is natural, and `round` uses JavaScript ties toward positive infinity. Preserve signed zero where relevant to subsequent operations, e.g. `atan2`. |
| 2 | `pow(base, exponent)`, `atan2(y, x)` in that argument order. |
| 1…256 | `min(...)`, `max(...)`, subject also to the total node budget. |
| 3 | `clamp(value, minimum, maximum)`. Reversed bounds are invalid. |

- Accept free names matching `[A-Za-z_][A-Za-z0-9_]{0,31}`, except the reference reserved set and function names. Carry over the complete reference list, including inherited Object/Function names, constants, keywords, environment names and GateRunner-specific symbols. Names are case-sensitive.
- Enforce the reference limits of 512 UTF-16 code units on the original text before trimming, 32 characters per identifier, 16 unique free names, 256 syntax-tree nodes, and depth 32 for both nesting and tree height. The language has arithmetic and the functions above. Reject assignments beyond the optional prefix, comparisons, ternaries, member access, indexing, implicit multiplication and arbitrary calls. A bounded C++ parser and scalar evaluator suffice.
- Evaluate in binary64, checking finiteness at each node. Reject division or remainder by zero, invalid function domains, overflow, unavailable parameters, invalid arity and the reference tangent singularity at `abs(fmod(argument, PI)) == PI/2`. Evaluate in source order and compile without fast-math assumptions that discard non-finite checks.
- Report a diagnostic that identifies syntax, a limit, or a domain failure. Include the text position when available and the input probe for a domain failure. Keep the draft intact. `tanh(gain*x)` creates a gain row. `sqrt(x)` fails on the negative half. `1/(x-1/4096)` fails between stored table entries. An example valid over the whole domain is `sign(x)*sqrt(abs(x))`.

## 4. Signal and timing contract

GateRunner has two reference paths. The Web Audio implementation requests 4× on its waveshaper nodes, including its fixed offline graph. Its scalar native renderer uses a single host-rate lookup. The Help text's statement about oversampling disagrees with the Web Audio implementation and its tests. **mathshaper defaults to 4×** and offers **1×** for the native result. The DAW's offline bounce uses the saved mode. Browser resampling filters are implementation-dependent, so acceptance uses exact transfer behaviour and a spectral comparison for 4×. [Web Audio graph](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/waveshaperEffect.ts) · [Native processor](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/trackDistortion.ts) · [Reference tests](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/__tests__/trackDistortion.test.ts) · [GateRunner Help](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/HELP.md#help-drive)

**Build the table.** For probe indices `j = 0…8192`, evaluate `x = (j - 4096)/4096`. Reject the entire candidate on any invalid intermediate or output, including at odd indices. For even `j`, store `float32(clamp(f(x), -1, 1))` at index `j/2`. The resulting 4,097-entry lookup table (LUT) includes both endpoints and zero at index 2,048. Clipping occurs per entry. The amplitude of a quiet function such as `0.25*x` stays quiet. Validation is defined on this probe grid. [Curve builder](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/waveshaper.ts)

**Evaluate one channel.** Split the input into dry and wet. Apply gain `10^(driveDb/20)` to the wet input. At 4×, upsample the driven signal, run the table lookup at the elevated rate and downsample to the host rate. At 1×, run the same lookup directly. For each lookup, compute `u = (clamp(input, -1, 1) + 1) * 2048`, `i = floor(u)`, then interpolate from `LUT[i]` to `LUT[min(i+1,4096)]` with fraction `u-i`. Overrange input holds the relevant endpoint. A fully wet Identity curve clips an input of 4 to 1 in steady-state 1×. A bypassed instance passes the original 4.

**DC filter and mix.** Run a second-order Butterworth high-pass after shaping at host sample rate, independently per channel. With `w = 2*PI*10/sampleRate`, `c = cos(w)`, `a = sin(w)/(2*sqrt(0.5))`, use `b0 = (1+c)/(2*(1+a))`, `b1 = -2*b0`, `b2 = b0`, `a1 = -2*c/(1+a)`, `a2 = (1-a)/(1+a)`. The recurrence subtracts both feedback terms. Keep filter state in binary64 and reset on preparation or transport reset. Feed the filter during DC bypass so it is warm when enabled. Crossfade filtered and unfiltered wet output on a DC toggle. For wet fraction `m = mixPercent/100`, output `(1-m)*alignedDry + m*wet`. Preserve headroom in the sum. DC block, oversampling filters and the dry signal can all affect the output beyond the table limits. [Filter, levels and interpolation](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/trackDistortion.ts)

**Latency and silence.** Prepare a 4× JUCE linear-phase half-band FIR oversampler with integer latency, measure its host-sample latency `L`, and report `L` to the host. Delay dry and the 1× wet path by the same `L` in both modes, including bypass and invalid-expression output. Keep mode changes latency-stable and crossfade aligned wet paths over 10 ms. Once a bypass or zero-mix transition settles, emit a direct copy of the delayed dry samples, including signed zero. A valid biased shape can generate output from silence, e.g. `0.5` with DC block off. Process silent buffers, report a sustained tail for such settings and allow filter decay for DC-blocked settings. Clear a channel's active DSP histories and emit zero for a non-finite active-path input or result. Isolate the other channel. [JUCE oversampling implementation](https://github.com/juce-framework/JUCE/blob/8.0.6/modules/juce_dsp/processors/juce_Oversampling.h)

**Live changes.** Use 10 ms linear gain ramps for wet drive (linear gain), dry/wet mix and normal enable transitions. A new target during a ramp starts at its current interpolated value. A changed, valid LUT opens a fixed 75 ms window from the first pending valid change. Later valid edits replace the pending table without moving that deadline. At the deadline crossfade old and new shaped outputs over 10 ms, then retire the old table. Preserve both audible tables during a fade and queue only the newest subsequent edit. Reverting to the current curve cancels pending work. Drive, mix, DC, unused values and range edits that leave coefficient values intact require no table rebuild. [Live update implementation](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/waveshaperEffect.ts)

**Failure, recovery and first audio.** As soon as a validation error for the current revision is published, cancel pending transitions and emit aligned dry at the next processing boundary, regardless of Drive, DC or Mix. Silence the wet branch, keep the text and diagnostic, and remain dry until the corrected version is ready to fade in. Ignore late results for superseded revisions. On initialization or session recall, install the saved valid table or its bypass status before the first rendered sample. An offline export of a saved project must start correctly with the editor closed and at any render speed. Derive durations from the sample clock. The audio callback must never wait on a GUI timer or a curve-building thread.

## 5. DAW automation and state

Support one main mono input/output pair or one stereo pair with matched channel counts, planar float32 audio, independent channel histories and one shared immutable LUT per shape per instance. Advertise supported layouts and precision explicitly. Reject incompatible layouts during negotiation. Handle changing sample rates, zero-length callbacks, variable blocks and repeated prepare/release. Multiple instances must recall independent settings.

Expose four fixed host parameters in v1. `bypass` is a boolean and the inverse of the editor's Enable switch. Expose it through `getBypassParameter()` so host bypass and the editor control have one authority. `inputDriveDb`, `mix` and `dcBlock` use the ranges and defaults in §1. Give each a stable JUCE ParameterID and version hint, units, gestures and value-to-text conversion. A block-level host change starts the corresponding ramp at the first available sample. Curve choice, coefficient values/ranges, equation text and oversampling are saved editor controls. This preserves the reference's editable coefficient set while keeping the DAW's automation list fixed. Notify the host when edits to non-automatable state make the session dirty.

**Portable state v1.** Use a versioned root containing `schemaVersion`, `waveshaper` and `oversampling` (1 or 4). Inside `waveshaper`, use GateRunner's field names and numeric units. One representative saved state is shown below. The host parameters are a view of these fields, including the inverse mapping for bypass. Serialize a coherent snapshot of the latest settings even when a curve calculation is pending.

```json
{
  "schemaVersion": 1,
  "waveshaper": {
    "enabled": true,
    "curve": "custom",
    "expression": "sin(amount*x+offset)",
    "customParameters": [
      { "name": "amount", "value": 3, "min": 0.5, "max": 12, "step": 0.25 },
      { "name": "offset", "value": -0.2, "min": -1, "max": 1, "step": 0.05 }
    ],
    "builtinParameters": { "sine-fold": { "k": 4 }, "staircase": { "n": 7 } },
    "inputDriveDb": 9,
    "mix": 65,
    "dcBlock": false
  },
  "oversampling": 4
}
```

Store raw custom text, row metadata and inactive built-in overrides even when bypassed or invalid. Rebuild derived tables and filters on restore. Serialize doubles with round-trip precision. On read, fill absent fields from factory defaults. Fall back to Sine Fold for an unknown curve ID, ignore unknown built-in names and clamp known values. Validate custom identifiers, keep the first valid occurrence, take at most 16, repair invalid min/max pairs to −10…10 and invalid steps to the lesser of 0.01 and the span. Missing custom rows default to the factory `k` row, while an explicit empty list is meaningful. Reconcile rows against a valid custom expression. Treat invalid math as an editable bypassed state. Reject structurally unreadable payloads and unsupported future schema versions atomically, retaining the pre-load instance state. A new instance therefore falls back to dry factory settings. [GateRunner normalization](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/audio/waveshaper.ts) · [Preset round-trip cases](https://github.com/ncg777/gaterunner/blob/5bdf71d306ae67b40605c2d349069b7aacf56459/src/__tests__/waveshaperPreset.test.ts)

## 6. Acceptance examples

| Scenario | Expected result |
| --- | --- |
| First insertion, hot input | After accounting for reported latency, the output matches dry sample for sample. Press Enable to hear Sine Fold. |
| 1× Identity, DC off, drive `20*log10(2)` dB, mix 25% | In the DSP fixture, input 0.25 → 0.3125, input 4 → 3.25, input −4 → −3.25. Use the exact gain for the fixture and the parameter's actual displayed value for host tests. |
| Default Chebyshev, Sinc, Smooth Bump | Chebyshev at 0.5 = −1. Sinc at 0 = 1. Smooth Bump at −1, 0 and 1 gives 0, 1 and 0. |
| Custom `0.5`, mono silence, 1×, fully wet | DC off yields 0.5. With a fresh DC filter on, the first sample is `0.5*b0` and the absolute residual after one second is below 1e-8 at 48 kHz. Allow for `L` in host captures. |
| Type `1/(x-1/4096)` while playing | Show the failed intermediate probe, switch to aligned dry on validation, and prevent any older pending table from becoming audible. Fixing the equation restores wet audio. |
| Change only the range of an existing coefficient, keeping its value | Preview and sound stay the same, while session save records the new range. |
| Save on Custom, switch curves, reload the saved project with the editor closed | Restore the exact custom text, metadata, inactive factory-curve overrides, global settings and oversampling mode. The first bounce uses the saved curve. |

The [test and release gates](README.md#verification-and-release-gates) specify numerical tolerances, host tests and per-platform build evidence.
