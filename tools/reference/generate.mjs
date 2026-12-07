import { execFileSync } from 'node:child_process';
import { mkdirSync, writeFileSync } from 'node:fs';
import { resolve, join } from 'node:path';
import { pathToFileURL } from 'node:url';

const reference = resolve(process.argv[2]);
const output = resolve(process.argv[3]);
const revision = '5bdf71d306ae67b40605c2d349069b7aacf56459';
const git = (...args) => execFileSync('git', ['-C', reference, ...args], { encoding: 'utf8' }).trim();
const inputs = ['src/audio/waveshaper.ts', 'src/audio/trackDistortion.ts', 'src/domain/mathExpression.ts'];
if (git('rev-parse', 'HEAD') !== revision || git('status', '--porcelain', '--', ...inputs))
  throw new Error('Use the unchanged reference revision ' + revision);

const [curves, dsp] = await Promise.all(inputs.slice(0, 2).map(
  (file) => import(pathToFileURL(join(reference, file)).href)
));
const { WAVESHAPER_BUILTINS, DEFAULT_WAVESHAPER_SETTINGS, resolveWaveshaperCurve } = curves;

mkdirSync(output, { recursive: true });
const buffers = [];
const append = (samples) => {
  const bytes = Buffer.alloc(4 * samples.length);
  samples.forEach((sample, i) => bytes.writeFloatLE(sample, 4 * i));
  buffers.push(bytes);
};
for (const entry of WAVESHAPER_BUILTINS) {
  for (const mode of ['value', 'min', 'max']) {
    const values = Object.fromEntries(entry.parameters.map((row) => [row.name, row[mode]]));
    const resolved = resolveWaveshaperCurve({
      ...DEFAULT_WAVESHAPER_SETTINGS,
      curve: entry.id,
      builtinParameters: { [entry.id]: values },
    });
    if (resolved.error) throw new Error(resolved.error);
    append(resolved.curve);
  }
}
writeFileSync(join(output, 'lookup-le.f32'), Buffer.concat(buffers));
buffers.length = 0;

const RATE = 48000;
const LENGTH = 4096;
const settings = {
  ...DEFAULT_WAVESHAPER_SETTINGS, enabled: true, curve: 'custom',
  expression: 'sin(3*x)+0.15', inputDriveDb: 7, mix: 37, dcBlock: true,
};
let seed = 7031;
const input = Float32Array.from({ length: LENGTH }, (_, i) => {
  seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
  return i % 71 === 0 ? 4 : i % 37 === 0 ? -4 : seed / 4294967296 - 0.5;
});
append(input);
append(Array.from(input, dsp.createWaveshaperProcessor(settings, RATE)));
writeFileSync(join(output, 'render-le.f32'), Buffer.concat(buffers));
