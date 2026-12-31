# w2rLogDecoder Gen2 — Packet Structure Definition (JSONC) Specification

This document is the complete specification for the packet structure definition files (`definitions/*.jsonc` / `*.json`) dynamically loaded by `w2rLogDecoder Gen2` at runtime.  
It is structured not only for manual authoring, but also so that it can be used directly as a **reference specification when having AI read GNSS / IMU / INS receiver interface manuals (PDFs, tables, etc.) to automatically generate JSONC definitions**.

---

## 1. File Placement and Loading Rules

- **File Format**: JSONC (parsed with `nlohmann::json` in comment-tolerant mode, so `//` line comments and `/* ... */` block comments are supported)
- **Target Extensions**: `.jsonc` or `.json` (loaded recursively including subdirectories)
- **Character Encoding**: UTF-8 (without BOM recommended)
- **Loading Priority**:
  1. `definitions/` under the same directory as the executable
  2. `w2rlogdecoder/definitions/` under the user's Documents folder
     - **If a file with the same name (matching relative path) exists in the user folder, it completely replaces the bundled file**.
     - New files that exist only in the user folder are also loaded additionally.

---

## 2. Top-Level Schema Structure

A single JSONC file has the following top-level object:

```jsonc
{
  "schemaVersion": 1,
  "protocol": "UBX",     // Protocol identifier (see table below)
  "rawOffset": 6,        // Default byte offset from packet start to payload start
  "endian": "little",    // Default endianness: "little" | "big"
  "packets": [
    // Array of packet definition objects
  ]
}
```

### 2.1 `protocol`, `rawOffset`, `classId`, and `packetId` Conventions by Protocol

The decoder (`logDecoder` / `mpx`) extracts `(protocol, classId, packetId)` from each received binary frame and matches it against the JSONC definitions. **Make sure `rawOffset` matches the payload offset reference used in the interface specification.**

| `protocol` | Target Format | Default `rawOffset` | `classId` Source | `packetId` Source | Notes |
| :--- | :--- | :---: | :--- | :--- | :--- |
| `"UBX"` | u-blox Binary (`B5 62`–`B7 62`) | `6` | `raw[2]` (Class) | `raw[3]` (ID) | Payload start = 0 (6-byte header) |
| `"W2R"` | W2R Binary (`'W' '2'`) | `6` | `raw[2]` (Class) | `raw[3]` (ID) | UBX-compatible framing |
| `"NOV"` | NovAtel OEM Binary (`AA 44 12/13`) | `0` | `0` | `u16(raw[4..5])` (Message ID) | Header start = 0 (Payload starts at 28B for Long Header, 12B for Short Header) |
| `"SBF"` | Septentrio SBF (`24 40`) | `8` | `(u16(raw[4..5]) >> 13) & 0x7` (Rev) | `u16(raw[4..5]) & 0x1FFF` (Block Number) | Excludes 8-byte header; payload start = 0 |
| `"UNICORE"` | Unicore Binary (`AA 44 B5`) | `0` | `0` | `u16(raw[4..5])` (Message ID) | Header start = 0 (24-byte header) |
| `"SBP"` | Swift Binary Protocol (`55`) | `6` | `0` (*) | `u16(raw[1..2]) & 0x1FFF` (Msg Type) | Excludes 6-byte header. For `0x020A`/`0x020E` with INS flag set, `classId = 1` |

> **Note**: Even for protocols like `NOV` or `UNICORE` where the manual writes offsets relative to the payload start (offset 0), you can set `rawOffset` to the header length (e.g., `28` for NovAtel Long Header, `24` for Unicore) per packet or at the file level to use the manual's offsets directly. However, the existing `nov.jsonc` uses `rawOffset: 0` so it can also read header fields (such as `week` and `ms`) directly.

---

## 3. Packet Definition Object (`packets[]`)

```jsonc
{
  "name": "UBX-NAV-PVT",    // Display name of the packet (unique name recommended)
  "classId": "0x01",        // Integer or "0x.." hex string (default: 0)
  "packetId": "0x07",       // Integer or "0x.." hex string (default: 0)
  "rawOffset": 6,           // Inherits top-level rawOffset if omitted
  "endian": "little",       // Inherits top-level endian if omitted
  // Optional: Template expansion for sequential ID packets
  "repeat": {
    "var": "i",             // Replaces "{i}" in name with 0..count-1 (default: "i")
    "count": 16,            // Number of expanded packets
    "idStep": 1             // Increment for packetId (default: 1)
  },
  "fields": [ /* Fixed-section field definitions */ ],
  "repeatBlocks": [ /* Optional: Variable-length repeating block definitions */ ]
}
```

- When `repeat` is specified, for example `"name": "W2R-IMU-RAW{i}"`, `"packetId": "0x10"`, `"repeat": { "var": "i", "count": 16, "idStep": 1 }`, it automatically expands into 16 packet definitions from `W2R-IMU-RAW0` (`0x10`) to `W2R-IMU-RAW15` (`0x1F`).

---

## 4. Field Definition Object (`fields[]`)

Fields are evaluated in the order they are listed.

| Property | Type | Required | Default | Description |
| :--- | :--- | :---: | :---: | :--- |
| `name` | string | Yes | `""` | Field name (used as the table column name and as a variable name inside `expr`) |
| `offset` | int | No | `-1` | Byte offset from `rawOffset` (or from the start of each record inside `repeatBlocks`). Omit or set to `-1` for computed-only fields |
| `type` | string | Yes | `""` | Binary data type (see Table 4.1 below) |
| `bitRange` | `[int, int]` | Conditional | `[0, 0]` | Required when `type == "bits"`. `[msb, lsb]` (0-indexed, LSB=0, max 31) |
| `count` | int | No | `1` | Fixed array element count. If `> 1`, numeric types expand to `name_0`..`name_{N-1}`. For `ascii`, specifies the maximum string byte length |
| `a` | number | No | `1.0` | Linear conversion multiplier (raw value $\to$ physical unit) |
| `b` | number | No | `0.0` | Linear conversion offset |
| `scale` | number | No | `1.0` | Additional multiplier for display unit conversion |
| `unit` | string | No | `""` | Physical unit (e.g., `"m"`, `"deg"`, `"rad/s"`) |
| `dispUnit` | string | No | `unit` | Unit displayed in the table header (specify only if different from `unit`) |
| `item` | string | No | `"UNKNOWN"` | Semantic tag (for time sync, map view, and plugins; see Section 6) |
| `timeDomain` | string | No | Auto from `item` | Explicit override for the clock domain name (e.g., `"GPS"`, `"LOCAL1"`, `"LOCAL_IMU"`) |
| `format` | string | No | `""` | `printf`-style display format (e.g., `"%.7f"`, `"%d"`, `"0x%02X"`, `"%s"`). **Hidden column if empty** |
| `hidden` | bool | No | `false` | If `true`, hidden from the table (also automatically `true` if `format` is empty). Still stored in the variable table so subsequent `expr` or `countField` can reference it |
| `endian` | string | No | Packet default | Per-field endianness override (`"little"` or `"big"`) |
| `doNotUse` | number / string / array | No | None | Sentinel value(s) indicating invalid data ("Do-Not-Use Value"). Single value or array (decimal or hex string like `"0xFFFF"`). Alias `DoNotUse` is also accepted (see Section 4.3) |
| `expr` | string | No | `""` | Expression string evaluated after decoding (see Section 7) |

### 4.1 Supported `type` Values

| `type` | Equivalent C++ Type | Size (bytes) | Notes |
| :--- | :--- | :---: | :--- |
| `"u8"` | `uint8_t` | 1 | Unsigned 8-bit integer |
| `"u16"` | `uint16_t` | 2 | Unsigned 16-bit integer |
| `"u32"` | `uint32_t` | 4 | Unsigned 32-bit integer |
| `"u64"` | `uint64_t` | 8 | Unsigned 64-bit integer |
| `"i8"` | `int8_t` | 1 | Signed 8-bit integer |
| `"i16"` | `int16_t` | 2 | Signed 16-bit integer |
| `"i32"` | `int32_t` | 4 | Signed 32-bit integer |
| `"i64"` | `int64_t` | 8 | Signed 64-bit integer |
| `"f32"` | `float` | 4 | IEEE 754 single-precision floating point |
| `"f64"` | `double` | 8 | IEEE 754 double-precision floating point |
| `"bits"` | Bit extraction (`uint32_t`) | `(msb / 8) + 1` (4 if 3) | Extracts `bitRange: [msb, lsb]` and shifts right by `lsb` |
| `"ascii"` | String | `count` | Trailing `'\0'` is automatically trimmed. Can also be extracted via `expr: "ascii(off, len)"` |

### 4.2 Value Calculation and Evaluation Order

1. **Binary Read** (when `offset >= 0`):
   - Reads the type size starting at `rawOffset + offset` (returns `0.0` if out of buffer bounds).
   - Numeric scalar types are converted using:
     $$\text{val} = (\text{rawValue} \times a + b) \times \text{scale}$$
   - `bits` types store the masked and right-shifted integer value as-is (`a`, `b`, and `scale` are not applied).
   - The result is stored in the variable table `vars[name]` (arrays with `count > 1` are stored as `vars[name_0]`, `vars[name_1]`, ...).
2. **Expression Evaluation** (when `expr` is specified):
   - Evaluates `expr` and overwrites `vars[name]` with the result.
   - Only when `offset < 0` (computed-only field) and `scale != 1.0`, the expression result is multiplied by `scale`.
   - **Important**: Because `fields` are evaluated sequentially from top to bottom, any field referenced inside `expr` **must be defined before** the current field.
3. **Column Output** (when `!hidden && !format.empty()`):
   - Formatted into a string according to `format`.
   - If `format` contains `d`, `i`, `u`, `x`, or `X`, it is formatted as an integer; otherwise (`f`, `g`, `e`, etc.) it is formatted as a `double`. Use `format: "%s"` for `ascii` types or string expressions.

### 4.3 Invalid Data (`doNotUse`) Specification

For fields where a specific sentinel value indicates invalid data—such as Septentrio SBF's "Do-Not-Use Value" (e.g., `65535` for `u16`, `4294967295` for `u32`, `-2e10` for `f32`/`f64`)—specify `"doNotUse"`.

```jsonc
// Single value (decimal or hex string)
{ "name": "wn",     "offset": 4,  "type": "u16", "item": "GPSWEEK",  "format": "%u",   "doNotUse": 65535 },
{ "name": "tow",    "offset": 0,  "type": "u32", "a": 0.001, "item": "GPSTOW", "format": "%.3f", "doNotUse": "0xFFFFFFFF" },
{ "name": "lat",    "offset": 16, "type": "f64", "scale": 57.29577951308232, "unit": "deg", "item": "LATITUDE", "format": "%.7f", "doNotUse": -2e10 },

// Multiple invalid values can be specified as an array
{ "name": "status", "offset": 24, "type": "u16", "format": "%u", "doNotUse": ["0xFFFF", "0xFFFE"] }
```

- **Comparison Timing**: Matched against the **raw value read from binary (before applying `a`, `b`, `scale`)** (for `f32`/`f64`, compared with a relative tolerance of $10^{-6}$ to account for single-precision rounding). If specified on a computed-only field (`offset` omitted + `expr`), it is matched against the `expr` evaluation result.
- **Behavior on Match (Treated as `NaN`)**:
  - Stored internally as `NaN` (`quiet_NaN`), which naturally propagates to subsequent `expr` evaluations and Diff mode calculations.
  - **Table View (Normal / Diff)**: The cell is displayed as **blank**.
  - **CSV / TSV Export**: The cell is exported as **blank**.
  - **2D Plot**: Excluded from point/line rendering and auto-range calculation; **line segments are broken (not connected) across `NaN` values**.
  - **Map Track**: Epochs where latitude, longitude, ECEF, color-mapping field, or filter field is `NaN` are excluded, and **track lines are broken across `NaN` values**.
  - **Time Sync**: Epochs where the time field is `NaN` are excluded from synchronization fitting and timestamp assignment.

---

## 5. Variable-Length Repeating Blocks (`repeatBlocks[]`)

Variable-length packets consisting of a "fixed header section + $N$ repeating records" (such as `UBX-RXM-RAWX` or `NOV-RANGEB`) are defined using `repeatBlocks`.

```jsonc
"repeatBlocks": [
  {
    "name": "meas",          // Block name (column names become "meas.<field.name>")
    "offset": 16,            // Start offset of the first record (relative to rawOffset)
    "countField": "numMeas", // Field name or expression giving the repeat count N
    "stride": 32,            // Byte length per record
    "fields": [
      // Field definitions with offset: 0 at the start of each record
      { "name": "prMes", "offset": 0, "type": "f64", "unit": "m", "format": "%.3f" },
      { "name": "svId",  "offset": 21, "type": "u8", "format": "%u" }
    ]
  }
]
```

- **Bounds Checking**: During parsing, `rawOffset + block.offset + n * block.stride <= packetLength` is always verified; any `N` exceeding the actual packet length is safely truncated.
- **Table Flattening**: In the table view, each record is flattened into one row: `[Time] | [Fixed columns...] | [recIdx] | [block.field...]` (even when `N == 0`, one row with the fixed columns is displayed).
- **Expressions in `countField`**: In addition to a simple field name, expressions such as `"countField": "(length - 6 - 16 - 2) / 32"` are supported.

---

## 6. Semantic Tags (`item`) and Time Domains (`timeDomain`)

Setting `item` allows the time synchronization engine, map view, and plugins (e.g., IMU Temp / IMU Scale) to automatically recognize target columns. **Always configure `a` / `scale` to match the required standard units listed below.**

### 6.1 Time and Status

| `item` | Auto `timeDomain` | Required Unit / Meaning |
| :--- | :---: | :--- |
| `"GPSTOW"` | `"GPS"` | GPS Time of Week `[sec]` (set `a: 0.001` for millisecond fields) |
| `"GPSWEEK"` | — | GPS Week number (integer) |
| `"UTC"` | `"UTC"` | UTC time `[sec]` |
| `"UNIX"` | `"UNIX"` | UNIX time `[sec]` |
| `"LOCAL1"`–`"LOCAL4"` | `"LOCAL1"`–`"LOCAL4"` | Receiver/logger internal local clock `[sec]` |
| `"TIMEOK"` | — | Time validity flag (`0` = invalid, `!= 0` = valid; used to filter time-sync fitting) |
| `"LEAPSEC"` | — | Leap seconds `[sec]` |
| `"LEAPOK"` | — | Leap second validity flag |
| `"SOLSTATUS"` | — | Solution status (standardized: `0=NONE, 1=SINGLE, 2=PSRDIFF/DGPS, 3=FLOAT, 4=FIX(INT)`) |
| `"NUMSV"` | — | Number of satellites used |
| `"TEMP"` | — | Temperature `[degC]` (referenced by IMU Temp plugin) |
| `"MASKDURATION"` | — | Time mask duration `[sec]` |
| `"TEXT"` | — | Text message |

> **Automatic Time-Sync Detection Rule**: If a single packet contains two or more columns with different `timeDomain` values (e.g., `LOCAL1` and `GPS`), `timeSyncGraph` automatically learns a synchronization edge from that packet. For custom clock domains, you can explicitly specify `"timeDomain": "LOCAL_INS"`.

### 6.2 Position, Velocity, Attitude, and Baseline (Map View & Analysis)

| `item` | Required Unit | Meaning |
| :--- | :---: | :--- |
| `"LATITUDE"`, `"LONGITUDE"` | `deg` | Latitude / Longitude (auto-detected by Map View; if the manual uses `rad`, convert with `scale` = $180/\pi$) |
| `"HAE"`, `"MSL"`, `"GEOID"` | `m` | Height Above Ellipsoid, Mean Sea Level, Geoid separation |
| `"ECEFX"`, `"ECEFY"`, `"ECEFZ"` | `m` | ECEF coordinates (auto-converted by Map View even if `LATITUDE`/`LONGITUDE` are absent) |
| `"ECEFVX"`, `"ECEFVY"`, `"ECEFVZ"` | `m/s` | ECEF velocity |
| `"VE"`, `"VN"`, `"VU"`, `"VD"`, `"GSPD"` | `m/s` | Local velocity (East, North, Up, Down, Ground speed) |
| `"E_SD"`, `"N_SD"`, `"U_SD"`, `"HACC"`, `"VACC"`, `"ACC3D"` | `m` | Position accuracy / standard deviation |
| `"VE_SD"`, `"VN_SD"`, `"VU_SD"`, `"SACC"` | `m/s` | Velocity accuracy / standard deviation |
| `"ROLL"`, `"PITCH"`, `"YAW"` | `deg` | Attitude angles (ENU Roll, Pitch, Yaw) |
| `"HEADING"`, `"HEADINGACC"`, `"HDGMOT"`, `"HDGMOTACC"` | `deg` | Heading, heading of motion, and accuracy |
| `"BASELINE"`, `"BASELINEACC"` | `m` | Baseline length and accuracy |
| `"VECN"`, `"VECE"`, `"VECD"`, `"VECNACC"`, `"VECEACC"`, `"VECDACC"` | `m` | Relative position vector (NED) and accuracy |
| `"COVHH"`, `"COVPP"`, `"COVHP"` | `deg^2` | Attitude covariance |
| `"COVLATLAT"`, `"COVLONLON"`, `"COVHGTHGT"` | `m^2` | Position covariance |
| `"COVVEVE"`, `"COVVNVN"`, `"COVVUVU"` | `m^2/s^2` | Velocity covariance |

### 6.3 IMU, Magnetometer, and GNSS Raw (Plugin Integration)

| `item` | Required Unit | Meaning |
| :--- | :---: | :--- |
| `"GYROX_D"`, `"GYROY_D"`, `"GYROZ_D"` | `deg/s` | 3-axis angular rate (required by IMU Temp / IMU Scale plugins) |
| `"ACCX_G"`, `"ACCY_G"`, `"ACCZ_G"` | `G` | 3-axis acceleration (required by IMU Temp / IMU Scale plugins) |
| `"DANGX_R"`, `"DANGY_R"`, `"DANGZ_R"` | `rad` | 3-axis delta angle |
| `"DVELX_M"`, `"DVELY_M"`, `"DVELZ_M"` | `m/s` | 3-axis delta velocity |
| `"BRX_D"`, `"BRY_D"`, `"BRZ_D"` | `deg/s` | Corrected 3-axis body angular rate |
| `"MAGX"`, `"MAGY"`, `"MAGZ"` | — | 3-axis magnetometer |
| `"GNSSRAW"`, `"GNSSNAV"` | — | GNSS raw observation / navigation data |

---

## 7. Expression Evaluator (`expr`) Reference

Expressions written in `expr` are compiled into an AST (Abstract Syntax Tree) at load time for fast evaluation during decoding.

### 7.1 Operators, Literals, and Built-in Variables
- **Numeric Literals**: Decimal integers, hex integers (`0xFF`), floating-point numbers (`1e-7`, `3.14`)
- **String Literals**: `"..."` or `'...'`
- **Arithmetic**: `+`, `-`, `*`, `/`, `%` (safely returns `0.0` on division by zero)
- **Bitwise**: `&`, `|`, `^`, `~`, `<<`, `>>`
- **Comparison & Logical**: `==`, `!=`, `<`, `<=`, `>`, `>=`, `&&`, `||`, `!`
- **Ternary**: `cond ? trueExpr : falseExpr`
- **C-Style Casts**: `(int)`, `(double)`, `(float)`, `(int8_t)`, `(uint8_t)`, `(int16_t)`, `(uint16_t)`, `(int32_t)`, `(uint32_t)`, `(int64_t)`, `(uint64_t)`
- **Built-in Variables**:
  - `length`: Total packet byte length (`rawLength`, including header and checksum)
  - `M_PI`: Mathematical constant $\pi$

### 7.2 Standard Built-in Functions
- `sqrt(x)`, `fmod(x, y)`, `pow(x, y)`, `abs(x)`, `fabs(x)`
- `sin(x)`, `cos(x)`, `tan(x)`, `atan2(y, x)`
- `floor(x)`, `ceil(x)`, `round(x)`, `min(a, b)`, `max(a, b)`
- `ascii(offset, len)`: Extracts `len` bytes as a string starting at `offset` **from the packet start (`raw[0]`)** (trailing `'\0'` automatically stripped). Example: `"ascii(6, length - 8)"`

### 7.3 Protocol-Specific Built-in Functions
- `nav_pvt_sol(fixType, flags)` : Computes standard `SOLSTATUS` (0..4) from UBX-NAV-PVT
- `nav_relposned_sol(flags)` : Computes standard `SOLSTATUS` (0..4) from UBX-NAV-RELPOSNED
- `nov_sol_status(solStat, posType)` : Computes standard `SOLSTATUS` (0..4) from NovAtel `solStat` / `posType`
- `w2r_post_rtk_sol(Q)` : Converts RTKLIB Q value (1..4) to standard `SOLSTATUS`
- `sbf_sol(mode)` : Computes standard `SOLSTATUS` from Septentrio SBF Mode byte
- `sbf_auxant_sol(err, ambType)` : Computes standard `SOLSTATUS` from Septentrio AuxAnt
- `rtcm30(val)` : Helper for RTCM3 30-bit big-endian signed/bit extraction
- `enu_yaw_deg(nedYawDeg)`, `enu_yaw_rad(nedYawRad)` : Converts NED heading to ENU yaw ($[-180, 180]$ / $[-\pi, \pi]$)
- `nov_to_enu_roll(rollNov, pitchNov, azNov)` / `nov_to_enu_pitch(...)` / `nov_to_enu_yaw(...)` : Converts NovAtel SPAN attitude to ENU attitude `[deg]`
- `rawimusx_dang(imuType, rawGyro)` / `rawimusx_dvel(imuType, rawAcel)` : NovAtel RAWIMUSX scale conversion
- `icm42688_extend20(d16, d4)` : ICM-42688 20-bit sign extension
- `swap_f32(val)`, `swap_i16(val)` : Byte swap
- `tlg_bmpraw_temp(b0, b1)`, `tlg_bmpraw_pres(b2, b3, b4)` : BMP raw data assembly

---

## 8. Practical Examples

### Example 1: Fixed-Length Packet (`UBX-NAV-PVT` Excerpt)

```jsonc
{
  "schemaVersion": 1,
  "protocol": "UBX",
  "rawOffset": 6,
  "endian": "little",
  "packets": [
    {
      "name": "UBX-NAV-PVT",
      "classId": "0x01",
      "packetId": "0x07",
      "fields": [
        { "name": "iTOW", "offset": 0, "type": "u32", "a": 0.001, "unit": "sec", "item": "GPSTOW", "format": "%.3f" },
        { "name": "validTime", "offset": 11, "type": "bits", "bitRange": [1, 1], "item": "TIMEOK", "format": "%d" },
        { "name": "fixType", "offset": 20, "type": "u8", "format": "%u" },
        { "name": "flags", "offset": 21, "type": "u8", "format": "0x%02X" },
        { "name": "sol", "type": "i32", "item": "SOLSTATUS", "format": "%d", "expr": "nav_pvt_sol(fixType, flags)" },
        { "name": "numSV", "offset": 23, "type": "u8", "item": "NUMSV", "format": "%u" },
        { "name": "lon", "offset": 24, "type": "i32", "a": 1e-7, "unit": "deg", "item": "LONGITUDE", "format": "%.7f" },
        { "name": "lat", "offset": 28, "type": "i32", "a": 1e-7, "unit": "deg", "item": "LATITUDE", "format": "%.7f" },
        { "name": "height", "offset": 32, "type": "i32", "a": 0.001, "unit": "m", "item": "HAE", "format": "%.3f" },
        { "name": "hMSL", "offset": 36, "type": "i32", "a": 0.001, "unit": "m", "item": "MSL", "format": "%.3f" }
      ]
    }
  ]
}
```

### Example 2: Variable-Length Packet (`UBX-RXM-RAWX`)

```jsonc
{
  "schemaVersion": 1,
  "protocol": "UBX",
  "rawOffset": 6,
  "endian": "little",
  "packets": [
    {
      "name": "UBX-RXM-RAWX",
      "classId": "0x02",
      "packetId": "0x15",
      "fields": [
        { "name": "rcvTow", "offset": 0, "type": "f64", "unit": "sec", "item": "GPSTOW", "format": "%.3f" },
        { "name": "week", "offset": 8, "type": "u16", "item": "GPSWEEK", "format": "%u" },
        { "name": "leapS", "offset": 10, "type": "i8", "unit": "sec", "item": "LEAPSEC", "format": "%d" },
        { "name": "numMeas", "offset": 11, "type": "u8", "format": "%u" }
      ],
      "repeatBlocks": [
        {
          "name": "meas",
          "offset": 16,
          "countField": "numMeas",
          "stride": 32,
          "fields": [
            { "name": "prMes", "offset": 0, "type": "f64", "unit": "m", "format": "%.3f" },
            { "name": "cpMes", "offset": 8, "type": "f64", "unit": "cycles", "format": "%.3f" },
            { "name": "doMes", "offset": 16, "type": "f32", "unit": "Hz", "format": "%.3f" },
            { "name": "gnssId", "offset": 20, "type": "u8", "format": "%u" },
            { "name": "svId", "offset": 21, "type": "u8", "format": "%u" },
            { "name": "cno", "offset": 26, "type": "u8", "unit": "dBHz", "format": "%u" }
          ]
        }
      ]
    }
  ]
}
```

### Example 3: Hiding Intermediate Fields for Computation (Combining High-Precision Parts)

```jsonc
{ "name": "relPosN", "offset": 8, "type": "i32", "a": 0.01, "unit": "m", "hidden": true },
{ "name": "relPosHPN", "offset": 32, "type": "i8", "a": 0.0001, "unit": "m", "hidden": true },
{ "name": "vecN", "type": "f64", "unit": "m", "item": "VECN", "format": "%.4f", "expr": "relPosN + relPosHPN" }
```

---

## 9. Checklist for Generating JSONC from Manuals Using AI

When providing a GPS / IMU / INS interface manual (PDF / tables) to an AI to generate JSONC, verify and instruct the following:

1. **Verify Offset Reference**: Check whether the manual's `Byte Offset` is relative to the payload start or the packet start (including header), and set `rawOffset` accordingly (`UBX`/`SBP`=6, `SBF`=8, `NOV`/`UNICORE`=0 if header-inclusive or 28/24 if payload-relative).
2. **Type Mapping**: Map manual types `U1/U2/U4/U8`, `I1/I2/I4/I8`, `R4/R8`, `X1/X2/X4`, `CH[N]` to `u8/u16/u32/u64`, `i8/i16/i32/i64`, `f32/f64`, `u8/u16/u32` (or `bits`), and `ascii` (`count: N`), respectively.
3. **Scaling and Units**: Set the manual's `Scaling` (e.g., `1e-7`, `2^-5`, `0.001`) to `a`, and ensure time (`GPSTOW` must be `[sec]`), lat/lon (`LATITUDE`/`LONGITUDE` must be `[deg]`), and IMU (`deg/s`, `G`, `degC`) match the standard units in Section 6.
4. **Expressions and Definition Order**: Any variable referenced in `expr` must be defined in an earlier entry in `fields`. Set `"hidden": true` on intermediate fields that do not need to be displayed.
5. **Variable-Length Sections**: When the manual specifies `Start of repeated group (N times)` or similar, always use `repeatBlocks` with explicit `offset`, `countField`, and `stride`.
6. **Invalid Values (`doNotUse`)**: For any field where the manual specifies a "Do-Not-Use Value" or invalid sentinel (e.g., SBF's `65535`, `4294967295`, `-2e10`), always set `"doNotUse"` using the raw value before scaling.
7. **Placement Test**: Place the generated `.jsonc` in `<Documents>/w2rlogdecoder/definitions/` and verify loading via `File -> Reload Packet Definitions` in the application.