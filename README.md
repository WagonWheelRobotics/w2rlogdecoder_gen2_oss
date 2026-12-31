# w2rlogdecoder_gen2_oss (`w2rLogDecoder Gen2`)

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)
![Platform](https://img.shields.io/badge/Platform-Windows%20(MinGW--w64)%20%7C%20Linux%20(GCC)-lightgrey.svg)

**[日本語版 README (Japanese)](README_ja.md)**

**w2rLogDecoder Gen2** (executable: `logdecoder2`) is an open-source, cross-platform GUI application for decoding, multi-clock time synchronization, visualization (table / 2D waveform plot / XYZ tile map), and plugin-based post-processing of mixed binary log files from GNSS (GPS), IMU, and INS receivers.

By integrating this repository as a **Git submodule**, you can safely add proprietary (closed-source) stream decoders and packet definitions at build time without modifying a single line of the OSS core.

---

## Background & Motivation

In engineering environments dealing with GNSS, IMU, and INS systems, tools to parse and visualize diverse binary log formats from various receivers and sensors are essential. However, because tools developed on the job belong to the employer's intellectual property, I had to repeatedly rebuild similar visualization and processing code from scratch every time I changed workplaces.

This project was created to solve that problem:

* **Clean-Room Implementation**: Completely redesigned and reimplemented from scratch using generative AI, without reusing or referencing any existing visualization or processing code written for specific companies or organizations.
* **Closed-Source Extension via Submodule**: Keeps the general-purpose core open-source while allowing proprietary protocols and internal extensions to be managed separately in a private repository.
* **MIT License**: Published under the MIT License so that it can be freely used, modified, and reused across personal projects and any future workplace or commercial environment without restriction.

---

## Key Features

* **Cross-Platform C++17 / wxWidgets GUI**
  * Supports Windows (MSYS2 MinGW-w64) and Linux (GCC) with native Makefile-based builds and packaging.
* **Multi-Threaded Dynamic Stream Decoders**
  * Scans and decodes mixed binary logs containing multiple protocols in parallel. Enabled decoders can be toggled per file via the Add Log Files dialog.
* **Rebuild-Free JSONC Packet Structure Definitions**
  * Dynamically loads packet definitions supporting bitfields, fixed arrays, variable-length repeating blocks (`repeatBlocks`), an AST-compiled expression evaluator (`expr`), and invalid-value handling (`doNotUse` → treated as `NaN`/blank).
  * Definitions can be overridden or added via the user local folder (`<Documents>/w2rlogdecoder/definitions/`). The specification is also designed so that AI can automatically generate JSONC definitions directly from receiver interface manuals.
* **Multi-Clock Time Synchronization (`w2r::post_sync` + `timeSyncGraph`)**
  * Uses Eigen3-based robust regression (IRLS + Huber) to automatically construct a directed synchronization graph across multiple clock domains (`GPS`, `UTC`, `UNIX`, `LOCAL1`, etc.) and resolve multi-hop conversions.
* **Zero-External-Library Native Visualization**
  * **Table View**: High-speed virtual `wxGrid` with LRU caching (Normal / Diff / Hex modes, CSV/TSV export).
  * **2D Waveform Plot**: Human-friendly tick/grid steps anchored to data coordinates, independent axis pan & zoom, Min-Max decimation, multi-series overlay, and Auto Time Sync.
  * **XYZ Tile Map**: Supports OpenStreetMap, Google, ESRI, Bing, and GSI Japan tiles (up to zoom level 24 with disk caching) and per-packet track display profiles.
* **Dynamic Post-Processing Plugins**
  * Automatically loads `.dll` / `.so` plugins from `plugins/` at startup. Calibration, comparison, and analysis results are output as `.w2` binary logs and automatically loaded into the project tree.

---

## Supported Protocols

The OSS core includes the following five built-in stream decoders:

| ID | Target Format | Default | Notes |
| :--- | :--- | :---: | :--- |
| `UBX` | u-blox Binary (`B5 62`–`B7 62`) / `W2R` (`'W' '2'`) | ON | Also decodes `.w2` logs output by plugins |
| `NOV` | NovAtel OEM Binary (`AA 44 12/13`) | ON | Supports Long & Short Headers |
| `SBF` | Septentrio SBF (`24 40`) | ON | Supports `doNotUse` sentinel value handling |
| `UNICORE` | Unicore Binary (`AA 44 B5`) | ON | |
| `SBP` | Swift Binary Protocol (`55`) | OFF | Disabled by default to avoid false positives from 1-byte sync |

---

## Built-in Post-Processing Plugins

| Plugin | Description |
| :--- | :--- |
| `imuTemp` | Estimates IMU temperature bias calibration tables |
| `imuScale` | Estimates 6-axis IMU scale, misalignment, and attitude transform (Eigen3 SVD) |
| `imuAllan` | Computes overlapping Allan variance / deviation for 6-axis IMUs |
| `imuCor` | Applies temperature and scale calibration JSON files to IMU data |
| `imuCmp` | Time-synchronized comparison of two 6-axis IMUs (gyro & accelerometer) |
| `hdgCmp` | Angle-wrap-aware comparison of two Yaw / heading solutions |
| `posvelCmp` | ENU comparison of two position & velocity solutions (GNSS / INS) |
| `insCmp` | Comprehensive comparison of two INS solutions (ENU position, velocity, RPY attitude) |
| `insReproj` | Reprojects INS position and velocity using a body-frame lever arm |

---

## Private Extension via Submodule

To add proprietary protocols or internal definitions, we recommend referencing this repository as a `git submodule` from your private repository:

```text
my_private_repo/                     # Private repository
├── oss/                             # This repository (w2rlogdecoder_gen2_oss) as a submodule
│   └── src/
├── decoders/
│   ├── myproto.h                    # Custom stream decoder implementation
│   └── privateDecoders.cpp          # registerExtraDecoders() implementation
├── definitions/
│   └── myproto.jsonc                # Custom packet definitions (JSONC)
├── build_private_mingw.sh           # Windows (MinGW-w64) build script
└── build_private_linux.sh           # Linux (GCC) build script
```

By passing the following variables to `src/Makefile` at build time, the OSS hook function `registerExtraDecoders()` is replaced and automatically integrated with the GUI checkboxes, decoding pipeline, project save/load, and JSONC definitions:

* `EXTRA_DECODER_SRC`: Source file registering custom decoders (e.g., `privateDecoders.cpp`)
* `EXTRA_DECODER_INC`: Include paths for custom headers
* `EXTRA_DEF_DIRS`: Directories containing custom JSONC definitions (space-separated for multiple paths)

*Note: If you only need to add proprietary messages to an existing OSS protocol (e.g., `UBX`), no C++ code is required—simply place an additional file (e.g., `ubx_custom.jsonc`) in `definitions/` and it will be merged automatically. See [doc/custom_decoder_extension_guide.md](doc/custom_decoder_extension_guide.md) for details.*

---

## Build & Installation

### Prerequisites

* **Windows**: MSYS2 MinGW-w64 (`g++`, `make`, C++17)
* **Linux**: GCC (`g++`, `make`, C++17)
* **Dependencies** (can be built from source using the scripts in `lib/`):
  * `wxWidgets 3.2+` (`core`, `base`, `aui`, `net`)
  * `nlohmann/json` (`v3.11.3`, header-only)
  * `Eigen 3` (`3.4.0`, header-only, `-DEIGEN_MPL2_ONLY`)

### 1. Build Dependencies (First Time Only)

```bash
cd lib

# Windows (MSYS2 MinGW-w64)
./build_mingw.sh

# Linux (GCC)
./build_linux.sh
```

### 2. Build Application, Plugins, Tests, and Deploy

```bash
cd ../src
make -j4 -C gui
make -j4 all plugins test deploy
```

### 3. Collect OSS Licenses & Build Installer (Optional)

```bash
make oss
make installer
```

On Windows, this generates an NSIS installer (`src/logdecoder2-installer.exe`).

> **Note**: When switching between a standard OSS build and an extended build using `EXTRA_*`, delete `obj(_mingw)/core/decoders/extraDecoders.o` before rebuilding.

---

## Documentation

For detailed specifications and extension guides, refer to the documents in the `doc/` directory (currently in Japanese):

* [Overall Specification (doc/specification.md)](doc/specification.md)
* [Packet Definition (JSONC) Specification (doc/packet_definition_jsonc_spec.md)](doc/packet_definition_jsonc_spec.md)
* [External (Private) Decoder Extension Guide (doc/custom_decoder_extension_guide.md)](doc/custom_decoder_extension_guide.md)
* [Third-Party Licenses (doc/license/THIRD_PARTY_NOTICES.md)](doc/license/THIRD_PARTY_NOTICES.md)

---

## Clean-Room Implementation Notice

* All source code and documentation in this repository were newly created using generative AI based on publicly available protocol specifications and general technical knowledge, without referencing or reusing any existing source code owned by specific companies or organizations.
* The packet definition files included in this repository (`src/definitions/*.jsonc`) were also generated using generative AI based on publicly available official protocol documentation from each manufacturer.

---

## License

This project is licensed under the [MIT License](LICENSE). You are free to use, modify, and integrate it for personal, commercial, or workplace purposes in accordance with the license terms.

For license information regarding bundled and third-party OSS libraries, please refer to [doc/license/THIRD_PARTY_NOTICES.md](doc/license/THIRD_PARTY_NOTICES.md).