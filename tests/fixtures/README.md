# GateRunner reference data

Revision `5bdf71d306ae67b40605c2d349069b7aacf56459`. Both files use little-endian IEEE binary32. The lookup file contains all 33 built-ins in catalogue order, with 4,097 entries each at factory, all-minimum and all-maximum settings. The render file contains 4,096 inputs followed by 4,096 outputs at 48 kHz. Its test case uses `sin(3*x)+0.15`, 7 dB drive, 37% wet and the DC blocker.

From a GateRunner checkout with its dependencies installed, run `node --import tsx /path/to/mathshaper/tools/reference/generate.mjs . /path/to/mathshaper/tests/fixtures`.
