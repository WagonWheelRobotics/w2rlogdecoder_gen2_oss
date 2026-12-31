# External (Private) Decoder Extension Guide

This guide explains the procedure and implementation specifications for adding custom protocol stream decoders and packet definitions (`.jsonc`) to `w2rLogDecoder Gen2` (the OSS core) at build time **without modifying the OSS repository**.

---

## 1. Recommended Repository Structure

When managing proprietary (closed-source) decoders and definition files, we recommend a layout where the **private repository references the OSS repository as a `git submodule`**.

```text
my_private_repo/                     ← Private repository
├── oss/                             ← w2rLogDecoder Gen2 (OSS) placed as a submodule
│   └── src/
├── decoders/
│   ├── myproto.h                    ← Custom stream decoder implementation
│   └── privateDecoders.cpp          ← registerExtraDecoders() implementation
├── definitions/
│   └── myproto.jsonc                ← Custom packet definitions (JSONC)
├── build_private_mingw.sh           ← Windows (MinGW-w64) build script
└── build_private_linux.sh           ← Linux build script
```

With this structure, no traces of proprietary protocol names, headers, definition files, or `.gitmodules` are left in the OSS repository.

---

## 2. Extension Mechanism (Build-Time Hook Replacement)

The OSS core's `src/core/decoders/decoderRegistry.h` declares an extension hook function that is called once at startup:

```cpp
// src/core/decoders/decoderRegistry.h
void registerExtraDecoders(decoderRegistry& registry);
```

- **Standard OSS Build**: `src/core/decoders/extraDecoders.cpp` (an empty implementation) is compiled and linked.
- **Extended Build**: Passing the following variables to `src/Makefile` replaces `extraDecoders.cpp` with your external source and integrates additional include paths and definition directories:

| Makefile Variable | Default (OSS) | Example for Extended Build |
| :--- | :--- | :--- |
| `EXTRA_DECODER_SRC` | `core/decoders/extraDecoders.cpp` | `/path/to/private/decoders/privateDecoders.cpp` |
| `EXTRA_DECODER_INC` | *(empty)* | `-I/path/to/private/decoders -I/path/to/oss/src/core/decoders` |
| `EXTRA_DEF_DIRS` | *(empty)* | `/path/to/private/definitions` (space-separated for multiple paths) |

Because the `Enabled Stream Decoders` checkboxes in the `Add Log Files` dialog, the `mpx` multiplexer, and packet identification in `logDecoder` are all dynamically constructed from `decoderRegistry`, **simply registering your decoder in the hook function automatically integrates it with the GUI, decoding pipeline, and project save/load**.

---

## 3. Stream Decoder Class Requirements

A custom decoder class can be adapted directly to `streamDecoderBase` via `streamDecoderAdapter<T>` by implementing the following 5 methods (alternatively, you may inherit from `streamDecoderBase` directly):

```cpp
class myDecoder
{
public:
    // State machine fed 1 byte at a time
    // Return value:
    //   1  : Complete packet received and checksum verified
    //   0  : Reception in progress (or waiting for sync)
    //  < 0 : Framing/checksum error. Rewinds the stream by -ret bytes to re-sync
    int receive(uint8_t x);

    // Pointer to the start of the confirmed raw packet (valid immediately after receive() == 1)
    const uint8_t* raw() const;

    // Total byte length of the confirmed raw packet (including header, payload, and checksum)
    uint16_t length() const;

    // Number of bytes currently buffered (0 means waiting for sync)
    int count() const;

    // Reset internal state to waiting for sync
    void reset();
};
```

### Reusing Existing OSS Utilities
By including `-I<oss>/src/core/decoders` in `EXTRA_DECODER_INC`, you can directly `#include` the following OSS utilities:
- `crc16.h` / `crc32.h`: CRC-16 / CRC-32 calculation.
- `ubx.h`: Base class for UBX framing (2-byte sync + 2-byte Class/ID + 2-byte length + payload + Fletcher-8). By simply overriding `isFirst()` and `isSecond()`, you can implement a UBX-compatible protocol with custom sync bytes in just a few lines.

---

## 4. `decoderDescriptor` Field Specifications

Inside `registerExtraDecoders()`, construct a `decoderDescriptor` and call `registry.registerDecoder(std::move(d))`.

| Field | Type | Description |
| :--- | :--- | :--- |
| `maskBit` | `uint32_t` | Single-bit mask identifying the decoder. **Bits `0..4` are reserved for built-in OSS decoders** (`0:UBX`, `1:NOV`, `2:SBF`, `3:UNICORE`, `4:SBP`). Assign unique bits from **`(1u << 5)` to `(1u << 31)`** for custom decoders. |
| `id` | `std::string` | Internal identifier (e.g., `"MYPROTO"`). Registering with an existing `id` or `maskBit` overwrites the previous entry. |
| `displayLabel` | `std::string` | Label displayed next to the checkbox in the `Add Log Files` dialog. |
| `defaultEnabled` | `bool` | Default ON/OFF state. Setting `false` is recommended for protocols with a high risk of false positives. |
| `showInDialog` | `bool` | If `true`, displays a checkbox in the `Add Log Files` dialog. Setting `false` with `defaultEnabled = true` keeps the decoder always active in the background without showing it in the UI. |
| `exclusiveOnFirstMatch` | `bool` | If `true`, once this decoder confirms its first packet in a file, all other decoders are stopped and only this decoder processes the remainder of the file (useful for custom container formats). |
| `factory` | `std::function<std::unique_ptr<streamDecoderBase>()>` | Factory function that creates a decoder instance. Typically `[](){ return std::make_unique<streamDecoderAdapter<T>>(); }`. |
| `acceptFileHeader` | `std::function<bool(const uint8_t* head, size_t size)>` | Optional. If set, the leading bytes of the file are passed before decoding begins; returning `false` automatically disables this decoder for that file only. |
| `extractIdentity` | `std::function<void(const uint8_t* raw, uint16_t len, std::string& proto, int& devId, int& classId, int& pktId)>` | Extracts `(protocol, devId, classId, packetId)` from a confirmed packet. The returned `(protocol, classId, packetId)` is matched against `"protocol"`, `"classId"`, and `"packetId"` in the JSONC definitions. |

---

## 5. Implementation Example (`privateDecoders.cpp`)

Below is an example registering three common patterns: (1) a standard custom protocol, (2) a container format with magic-byte header validation and exclusive mode, and (3) a UBX-compatible protocol hidden from the dialog.

```cpp
#include "decoders/decoderRegistry.h"

#include <cstring>
#include "decoders/ubx.h"
#include "my_proto.h"
#include "my_container.h"

namespace
{

constexpr uint32_t kMaskMyProto     = (1u << 5);
constexpr uint32_t kMaskMyContainer = (1u << 6);
constexpr uint32_t kMaskMyUbxCompat = (1u << 7);

// Pattern 3: UBX-compatible framing (sync bytes 'X', 'Y')
class myUbxCompatDecoder : public ubx
{
protected:
    bool isFirst(uint8_t x) override
    {
        return x == 'X';
    }

    bool isSecond(uint8_t x) override
    {
        return raw_.at(0) == 'X' && x == 'Y';
    }
};

} // namespace

void registerExtraDecoders(decoderRegistry& registry)
{
    // 1. Standard custom binary protocol
    {
        decoderDescriptor d;
        d.maskBit = kMaskMyProto;
        d.id = "MYPROTO";
        d.displayLabel = "MYPROTO";
        d.defaultEnabled = true;
        d.showInDialog = true;
        d.factory = []()
        {
            return std::make_unique<streamDecoderAdapter<myProto>>();
        };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 6)
            {
                outProtocol = "MYPROTO";
                outDevId = 0;
                outClassId = 0;
                outPacketId = raw[4];
            }
        };
        registry.registerDecoder(std::move(d));
    }

    // 2. Container format with leading magic-byte check + exclusive mode
    {
        decoderDescriptor d;
        d.maskBit = kMaskMyContainer;
        d.id = "MYCNT";
        d.displayLabel = "MYCNT";
        d.defaultEnabled = true;
        d.showInDialog = true;
        d.exclusiveOnFirstMatch = true;
        d.factory = []()
        {
            return std::make_unique<streamDecoderAdapter<myContainer>>();
        };
        d.acceptFileHeader = [](const uint8_t* head, size_t size) -> bool
        {
            static const char kMagic[8] = {'$', 'M', 'Y', 'C', 'N', 'T', '1', '\0'};
            return size >= sizeof(kMagic) && std::memcmp(head, kMagic, sizeof(kMagic)) == 0;
        };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 8)
            {
                outProtocol = "MYCNT";
                outDevId = 0;
                outClassId = 1;
                outPacketId = static_cast<int>(raw[6]) | (static_cast<int>(raw[7]) << 8);
            }
        };
        registry.registerDecoder(std::move(d));
    }

    // 3. UBX-compatible protocol (hidden from dialog, always enabled)
    {
        decoderDescriptor d;
        d.maskBit = kMaskMyUbxCompat;
        d.id = "MYUBX";
        d.displayLabel = "MYUBX";
        d.defaultEnabled = true;
        d.showInDialog = false;
        d.factory = []()
        {
            return std::make_unique<streamDecoderAdapter<myUbxCompatDecoder>>();
        };
        d.extractIdentity = [](const uint8_t* raw, uint16_t length,
                               std::string& outProtocol, int& outDevId, int& outClassId, int& outPacketId)
        {
            if (length >= 4)
            {
                outProtocol = "MYUBX";
                outDevId = 0;
                outClassId = raw[2];
                outPacketId = raw[3];
            }
        };
        registry.registerDecoder(std::move(d));
    }
}
```

---

## 6. Adding JSONC Packet Definitions

1. Create `<protocol>.jsonc` in your `definitions/` directory. Refer to [packet_definition_jsonc_spec.md](packet_definition_jsonc_spec.md) for the detailed format specification.
2. Ensure that `"protocol"`, `"classId"`, and `"packetId"` in the JSONC match `outProtocol`, `outClassId`, and `outPacketId` returned by `extractIdentity`.
3. If you only need to add proprietary messages to an existing OSS protocol (e.g., `UBX`), you do not need to write any C++ decoder code—simply place a separate file (e.g., `ubx_custom.jsonc`) in `definitions/` and it will be merged automatically.

---

## 7. Build Procedure and Operational Notes

### Build Script Example (Windows MSYS2 MinGW-w64)

```bash
#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OSS_SRC="${OSS_SRC:-${SCRIPT_DIR}/oss/src}"

cd "${OSS_SRC}"
# Always delete extraDecoders.o when switching between OSS and extended builds
rm -f obj_mingw/core/decoders/extraDecoders.o

make -j4 -C gui
make -j4 all plugins deploy \
    EXTRA_DECODER_SRC="${SCRIPT_DIR}/decoders/privateDecoders.cpp" \
    EXTRA_DECODER_INC="-I${SCRIPT_DIR}/decoders -I${OSS_SRC}/core/decoders" \
    EXTRA_DEF_DIRS="${SCRIPT_DIR}/definitions"
```

### Build Script Example (Linux)

```bash
#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OSS_SRC="${OSS_SRC:-${SCRIPT_DIR}/oss/src}"

cd "${OSS_SRC}"
rm -f obj/core/decoders/extraDecoders.o

make -j"$(nproc)" -C gui
make -j"$(nproc)" all plugins deploy \
    EXTRA_DECODER_SRC="${SCRIPT_DIR}/decoders/privateDecoders.cpp" \
    EXTRA_DECODER_INC="-I${SCRIPT_DIR}/decoders -I${OSS_SRC}/core/decoders" \
    EXTRA_DEF_DIRS="${SCRIPT_DIR}/definitions"
```

### Operational Notes
- **Deleting `extraDecoders.o`**: Because `make` uses the same output file `obj(_mingw)/core/decoders/extraDecoders.o`, always delete `extraDecoders.o` before switching between a standard OSS build and an extended build.
- **Automatic cleanup of `dist/definitions/`**: `make deploy` deletes `dist/definitions/` every time before copying OSS definitions and `EXTRA_DEF_DIRS`, so stale definition files will never remain when switching builds.
- **Installer generation**: The `.jsonc` files placed in `dist/definitions/` by `make deploy` are bundled directly into the installer (NSIS / `.deb`). When creating an installer for OSS distribution, always run `make installer` from a clean OSS build without `EXTRA_*` variables.
- **Using with user-local definitions**: If no custom binary framing is required, you can also override existing files or add new packet definitions at runtime by placing `.jsonc` files in `<Documents>/w2rlogdecoder/definitions/` instead of bundling them at build time.