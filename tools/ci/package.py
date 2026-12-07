"""Stage or validate a complete VST3 bundle from the GitHub Actions matrix."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[2]
VALIDATORS = {
    "Windows": ("c08e61ce3b96db41636f8ec7e76f4c7e2c13ebdac7fa1b5a1f52b4f32ec715ab", "pluginval.exe"),
    "Linux": ("c01c49d8063965c4c2dea8324468336768f5c9139e0b1caebde14c2400b55352", "pluginval"),
    "macOS": ("3c4c533bda0c5059eea3ddaea752d757ee2025041f0f47e6bcb0e87f6082b29f",
              "pluginval.app/Contents/MacOS/pluginval"),
}


def run(*command):
    subprocess.run(command, check=True)


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def stage(source, version, platform, output, juce):
    output.mkdir(parents=True, exist_ok=True)
    stage_dir = output / "staged"
    stage_dir.mkdir()
    for src, destination in (
        (ROOT / "INSTALL.md", "INSTALL.md"),
        (ROOT / "LICENSE-GATERUNNER", "LICENSE-GATERUNNER"),
        (juce / "LICENSE.md", "LICENSE-JUCE.md"),
        (juce / "modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt", "LICENSE-VST3.txt"),
    ):
        shutil.copy2(src, stage_dir / destination)
    target = stage_dir / "mathshaper.vst3"
    shutil.copytree(source, target, symlinks=True)
    if not (target / "Contents/Resources/moduleinfo.json").is_file():
        raise SystemExit("VST3 manifest is missing")
    if platform == "macOS":
        archive = output / f"mathshaper-{version}-macos-universal.zip"
        run("ditto", "-c", "-k", "--sequesterRsrc", str(stage_dir), str(archive))
    elif platform == "Linux":
        archive = output / f"mathshaper-{version}-linux-x86_64.tar.gz"
        run("tar", "-czf", str(archive), "-C", str(stage_dir), ".")
    else:
        archive = output / f"mathshaper-{version}-windows-x64.zip"
        shutil.make_archive(str(archive.with_suffix("")), "zip", stage_dir)
    print(digest(archive), archive.name)
    return archive


def validate(archive, platform, level, work):
    work.mkdir(parents=True, exist_ok=True)
    expanded = work / "expanded"
    expanded.mkdir()
    if platform == "macOS":
        run("ditto", "-x", "-k", str(archive), str(expanded))
    elif platform == "Linux":
        run("tar", "-xzf", str(archive), "-C", str(expanded))
    else:
        with zipfile.ZipFile(archive) as package:
            package.extractall(expanded)
    bundle = expanded / "mathshaper.vst3"
    if not (bundle / "Contents/Resources/moduleinfo.json").is_file():
        raise SystemExit("Expanded VST3 manifest is missing")

    if platform == "macOS":
        binary = bundle / "Contents/MacOS/mathshaper"
        architectures = subprocess.check_output(["lipo", "-archs", binary], text=True).split()
        if set(architectures) != {"arm64", "x86_64"}:
            raise SystemExit(f"Unexpected Mach-O architectures {architectures}")
        run("vtool", "-show-build", str(binary))
    elif platform == "Linux":
        binary = bundle / "Contents/x86_64-linux/mathshaper.so"
        run("file", str(binary))
        run("readelf", "--version-info", str(binary))
        dependencies = subprocess.check_output(["ldd", binary], text=True)
        print(dependencies)
        if "not found" in dependencies:
            raise SystemExit("Missing Linux runtime dependencies")

    checksum, executable = VALIDATORS[platform]
    validator_zip = work / "pluginval.zip"
    url = f"https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_{platform}.zip"
    with urllib.request.urlopen(url, timeout=60) as remote, validator_zip.open("wb") as destination:
        shutil.copyfileobj(remote, destination)
    if digest(validator_zip) != checksum:
        raise SystemExit("Unexpected pluginval archive checksum")
    validator_dir = work / "validator"
    if platform == "macOS":
        run("ditto", "-x", "-k", str(validator_zip), str(validator_dir))
    else:
        with zipfile.ZipFile(validator_zip) as package:
            package.extractall(validator_dir)
    validator = validator_dir / executable
    if platform != "Windows":
        validator.chmod(0o755)
    prefix = ["xvfb-run", "-a"] if platform == "Linux" else []
    with (work / "pluginval.log").open("w", encoding="utf-8") as log:
        process = subprocess.Popen(
            [*prefix, str(validator), "--strictness-level", str(level), str(bundle)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf-8", errors="replace",
        )
        for line in process.stdout:
            sys.stdout.write(line)
            log.write(line)
        if process.wait() != 0:
            raise SystemExit("pluginval failed")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("platform", choices=VALIDATORS)
    parser.add_argument("--version")
    parser.add_argument("--bundle", type=Path)
    parser.add_argument("--juce", type=Path)
    parser.add_argument("--archive", type=Path)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--level", type=int, default=5)
    args = parser.parse_args()
    work = args.work.resolve()
    archive = args.archive
    if archive is None:
        if not (args.version and args.bundle and args.juce):
            parser.error("Provide a version, bundle and JUCE checkout when staging")
        archive = stage(args.bundle, args.version, args.platform, work / "packages", args.juce)
    validate(archive.resolve(), args.platform, args.level, work / "validation")


if __name__ == "__main__":
    main()
