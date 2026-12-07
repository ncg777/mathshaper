# Install mathshaper

Extract the archive for your operating system. Copy the entire `mathshaper.vst3` bundle to one of these directories, then rescan VST3 plug-ins in your DAW.

| Platform | VST3 directory |
| --- | --- |
| Windows x64 | `%LOCALAPPDATA%\Programs\Common\VST3` or the system directory `%CommonProgramFiles%\VST3` |
| Linux x86-64 | `~/.vst3` |
| macOS Apple Silicon or Intel | `~/Library/Audio/Plug-ins/VST3` |

On Windows the build uses the x64 Microsoft Visual C++ runtime. On Linux the archive uses the system runtime and X11. The macOS archive includes both CPU architectures. CI packages have no publisher signature or Apple notarization, so macOS or your host may restrict loading them.

Insert **mathshaper** as an audio effect and click **Enable**. Choose a factory curve or choose **Custom** and enter an equation such as `sin(k*x+p)`. Each free name gets a control underneath Coefficients. See the [equation and signal specification](https://github.com/ncg777/mathshaper/blob/main/SPECIFICATION.md) for the supported syntax.

To uninstall, close the DAW, remove that bundle and rescan.
