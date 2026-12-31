# w2rLogDecoder Gen2 — パケット構造定義 (JSONC) 仕様書

本書は、`w2rLogDecoder Gen2` が実行時に動的に読み込むパケット構造定義ファイル（`definitions/*.jsonc` / `*.json`）の完全な仕様書です。  
人間による手動作成だけでなく、**AI に GNSS / IMU / INS 受信機の通信仕様書（PDF・マニュアル等）を読み込ませて JSONC を自動生成させる際の参照仕様**としてそのまま利用できるよう構成しています。

---

## 1. ファイル配置と読み込みルール

- **ファイル形式**: JSONC（`nlohmann::json` のコメント許容モードでパースされるため、`//` 行コメントおよび `/* ... */` ブロックコメントを使用可能）
- **対象拡張子**: `.jsonc` または `.json`（サブディレクトリを含め再帰的に読み込み）
- **文字コード**: UTF-8（BOM なし推奨）
- **読み込み優先順位**:
  1. 実行ファイルと同じフォルダ配下の `definitions/`
  2. ユーザーのドキュメントフォルダ配下の `w2rlogdecoder/definitions/`
     - **同名のファイル（相対パス一致）がユーザーフォルダ側に存在する場合、ユーザーフォルダ側のファイルで完全に置き換えられます**。
     - ユーザーフォルダ側にのみ存在する新規ファイルも追加で読み込まれます。

---

## 2. トップレベルスキーマ構造

1 つの JSONC ファイルは以下のトップレベルオブジェクトを持ちます。

```jsonc
{
  "schemaVersion": 1,
  "protocol": "UBX",     // プロトコル識別子（下表参照）
  "rawOffset": 6,        // パケット先頭からペイロード開始までの既定バイトオフセット
  "endian": "little",    // 既定エンディアン: "little" | "big"
  "packets": [
    // パケット定義オブジェクトの配列
  ]
}
```

### 2.1 プロトコル別の `protocol`・`rawOffset`・`classId`・`packetId` 規約

デコーダ（`logDecoder` / `mpx`）は受信したバイナリフレームから `(protocol, classId, packetId)` を抽出し、JSONC の定義と照合します。**通信仕様書に記載のペイロードオフセット基準と `rawOffset` を一致させてください。**

| `protocol` | 対象フォーマット | 既定 `rawOffset` | `classId` の抽出元 | `packetId` の抽出元 | 備考 |
| :--- | :--- | :---: | :--- | :--- | :--- |
| `"UBX"` | u-blox Binary (`B5 62`〜`B7 62`) | `6` | `raw[2]` (Class) | `raw[3]` (ID) | ペイロード先頭＝0 基準（ヘッダ 6B） |
| `"W2R"` | W2R Binary (`'W' '2'`) | `6` | `raw[2]` (Class) | `raw[3]` (ID) | UBX 互換フレーミング |
| `"NOV"` | NovAtel OEM Binary (`AA 44 12/13`) | `0` | `0` | `u16(raw[4..5])` (Message ID) | ヘッダ先頭＝0 基準（Long Header は 28B 後からペイロード、Short Header は 12B 後から） |
| `"SBF"` | Septentrio SBF (`24 40`) | `8` | `(u16(raw[4..5]) >> 13) & 0x7` (Rev) | `u16(raw[4..5]) & 0x1FFF` (Block Number) | ヘッダ 8B 除外、ペイロード先頭＝0 基準 |
| `"UNICORE"` | Unicore Binary (`AA 44 B5`) | `0` | `0` | `u16(raw[4..5])` (Message ID) | ヘッダ先頭＝0 基準（ヘッダ 24B） |
| `"SBP"` | Swift Binary Protocol (`55`) | `6` | `0`（※） | `u16(raw[1..2]) & 0x1FFF` (Msg Type) | ヘッダ 6B 除外。`0x020A`/`0x020E` で INS フラグ立時は `classId = 1` |

> **注意**: `NOV` や `UNICORE` のように仕様書が「ペイロード先頭をオフセット 0」として書かれている場合でも、パケット個別またはファイル全体で `rawOffset` をヘッダ長（例: NovAtel Long Header なら `28`、Unicore なら `24`）に設定すれば、仕様書のオフセットをそのまま記述できます。ただし既存の `nov.jsonc` は `rawOffset: 0` でヘッダ内フィールド（`week`, `ms` 等）も直接読み出しています。

---

## 3. パケット定義オブジェクト (`packets[]`)

```jsonc
{
  "name": "UBX-NAV-PVT",    // パケット表示名（一意な名前を推奨）
  "classId": "0x01",        // 整数または "0x.." 形式の文字列（既定: 0）
  "packetId": "0x07",       // 整数または "0x.." 形式の文字列（既定: 0）
  "rawOffset": 6,           // 省略時はファイルトップレベルの rawOffset を継承
  "endian": "little",       // 省略時はファイルトップレベルの endian を継承
  // 任意: 連番IDパケットのテンプレート展開
  "repeat": {
    "var": "i",             // name 内の "{i}" を 0..count-1 で置換（既定: "i"）
    "count": 16,            // 展開個数
    "idStep": 1             // packetId の増分（既定: 1）
  },
  "fields": [ /* 固定部フィールド定義 */ ],
  "repeatBlocks": [ /* 任意: 可変長繰り返しブロック定義 */ ]
}
```

- `repeat` を指定すると、例えば `"name": "W2R-IMU-RAW{i}"`, `"packetId": "0x10"`, `"repeat": { "var": "i", "count": 16, "idStep": 1 }` は `W2R-IMU-RAW0` (`0x10`) 〜 `W2R-IMU-RAW15` (`0x1F`) の 16 パケット定義へ自動展開されます。

---

## 4. フィールド定義オブジェクト (`fields[]`)

各フィールドは記述順に評価されます。

| プロパティ | 型 | 必須 | 既定値 | 説明 |
| :--- | :--- | :---: | :---: | :--- |
| `name` | string | 必須 | `""` | フィールド名（テーブル列名、および `expr` 内の変数名として使用） |
| `offset` | int | 任意 | `-1` | `rawOffset`（または `repeatBlocks` 内では各レコード先頭）からのバイトオフセット。計算専用フィールドは省略または `-1` |
| `type` | string | 必須 | `""` | バイナリデータ型（下表 4.1 参照） |
| `bitRange` | `[int, int]` | 条件付 | `[0, 0]` | `type == "bits"` のとき必須。`[msb, lsb]`（0 始まり、LSB=0、最大 31） |
| `count` | int | 任意 | `1` | 固定配列要素数。`> 1` の場合、数値型は `name_0`〜`name_{N-1}` に展開。`ascii` の場合は文字列最大バイト長 |
| `a` | number | 任意 | `1.0` | 線形変換の乗数（生値 → 物理単位変換用） |
| `b` | number | 任意 | `0.0` | 線形変換のオフセット |
| `scale` | number | 任意 | `1.0` | 表示単位変換用の追加倍率 |
| `unit` | string | 任意 | `""` | 物理単位（例: `"m"`, `"deg"`, `"rad/s"`） |
| `dispUnit` | string | 任意 | `unit` | テーブルヘッダに表示する単位（`unit` と異なる場合のみ指定） |
| `item` | string | 任意 | `"UNKNOWN"` | セマンティックタグ（時刻同期・地図・プラグイン連携用。第 6 章参照） |
| `timeDomain` | string | 任意 | `item` から自動決定 | クロックドメイン名の明示上書き（例: `"GPS"`, `"LOCAL1"`, `"LOCAL_IMU"`） |
| `format` | string | 任意 | `""` | `printf` 形式の表示フォーマット（例: `"%.7f"`, `"%d"`, `"0x%02X"`, `"%s"`）。**空文字の場合は非表示列** |
| `hidden` | bool | 任意 | `false` | `true` の場合テーブル列に表示しない（`format` が空の場合も自動的に `hidden = true`）。変数テーブルには残るため後続の `expr` や `countField` から参照可能 |
| `endian` | string | 任意 | パケット既定 | フィールド単位のエンディアン上書き（`"little"` または `"big"`） |
| `doNotUse` | number / string / array | 任意 | なし | 無効データ（Do-Not-Use Value）の指定。単一値または配列（10 進数・`"0xFFFF"` 等の 16 進文字列可）。`DoNotUse` 別名も許容（第 4.3 節参照） |
| `expr` | string | 任意 | `""` | デコード後に評価する式文字列（第 7 章参照） |

### 4.1 サポートする `type` 一覧

| `type` | C++ 相当型 | サイズ (bytes) | 備考 |
| :--- | :--- | :---: | :--- |
| `"u8"` | `uint8_t` | 1 | 符号なし 8bit 整数 |
| `"u16"` | `uint16_t` | 2 | 符号なし 16bit 整数 |
| `"u32"` | `uint32_t` | 4 | 符号なし 32bit 整数 |
| `"u64"` | `uint64_t` | 8 | 符号なし 64bit 整数 |
| `"i8"` | `int8_t` | 1 | 符号付き 8bit 整数 |
| `"i16"` | `int16_t` | 2 | 符号付き 16bit 整数 |
| `"i32"` | `int32_t` | 4 | 符号付き 32bit 整数 |
| `"i64"` | `int64_t` | 8 | 符号付き 64bit 整数 |
| `"f32"` | `float` | 4 | IEEE 754 単精度浮動小数点 |
| `"f64"` | `double` | 8 | IEEE 754 倍精度浮動小数点 |
| `"bits"` | ビット抽出 (`uint32_t`) | `(msb / 8) + 1`（3 の場合は 4） | `bitRange: [msb, lsb]` を抽出して `>> lsb` |
| `"ascii"` | 文字列 | `count` | 末尾の `'\0'` は自動トリム。`expr: "ascii(off, len)"` でも抽出可 |

### 4.2 値の計算・評価順序

1. **バイナリ読み出し**（`offset >= 0` の場合）:
   - `rawOffset + offset` から型サイズ分を読み出し（バッファ境界外なら `0.0`）。
   - 数値スカラー型は次の式で変換されます：
     $$\text{val} = (\text{rawValue} \times a + b) \times \text{scale}$$
   - `bits` 型はマスク＆右シフトした整数値がそのまま入ります（`a`, `b`, `scale` は適用されません）。
   - 結果が変数テーブル `vars[name]` に格納されます（`count > 1` の配列は `vars[name_0]`, `vars[name_1]`, ...）。
2. **式評価**（`expr` が指定されている場合）:
   - `expr` を評価し、結果を `vars[name]` へ上書きします。
   - `offset < 0`（計算専用フィールド）かつ `scale != 1.0` の場合のみ、式評価結果に `scale` が乗算されます。
   - **重要**: `fields` は先頭から順に評価されるため、`expr` 内で参照するフィールドは必ず**自分より前に定義**してください。
3. **列出力**（`!hidden && !format.empty()` の場合）:
   - `format` に従って文字列化されます。
   - `format` に `d`, `i`, `u`, `x`, `X` が含まれる場合は整数としてフォーマットされ、それ以外（`f`, `g`, `e` 等）は `double` としてフォーマットされます。`ascii` 型や文字列式の場合は `format: "%s"` を指定してください。

### 4.3 無効データ (`doNotUse`) の仕様

Septentrio SBF の "Do-Not-Use Value"（例: `u16` の `65535`、`u32` の `4294967295`、`f32`/`f64` の `-2e10`）のように、特定のセンチネル値が「データ無効」を意味するフィールドには `"doNotUse"` を指定します。

```jsonc
// 単一値の指定（10進数または16進文字列）
{ "name": "wn",     "offset": 4,  "type": "u16", "item": "GPSWEEK",  "format": "%u",   "doNotUse": 65535 },
{ "name": "tow",    "offset": 0,  "type": "u32", "a": 0.001, "item": "GPSTOW", "format": "%.3f", "doNotUse": "0xFFFFFFFF" },
{ "name": "lat",    "offset": 16, "type": "f64", "scale": 57.29577951308232, "unit": "deg", "item": "LATITUDE", "format": "%.7f", "doNotUse": -2e10 },

// 複数の無効値を配列で指定することも可能
{ "name": "status", "offset": 24, "type": "u16", "format": "%u", "doNotUse": ["0xFFFF", "0xFFFE"] }
```

- **判定タイミング**: バイナリから読み出した**生値（`a`, `b`, `scale` 適用前）**と照合します（`f32`/`f64` 型では単精度誤差を考慮し相対許容誤差 $10^{-6}$ で比較します）。計算専用フィールド（`offset` 省略＋`expr`）に指定した場合は `expr` 評価結果と照合します。
- **一致時の振る舞い（`NaN` 扱い）**:
  - 内部値として `NaN`（`quiet_NaN`）が格納され、後続の `expr` 計算や Diff 差分計算にも自然に伝播します。
  - **テーブル表示（Normal / Diff）**: セルは**空白**になります。
  - **CSV / TSV 出力**: 該当セルは**空白**で出力されます。
  - **2D プロット**: 点・線分の描画および自動レンジ計算から除外され、**`NaN` の前後で線分は接続されません（途切れます）**。
  - **地図軌跡（Map Track）**: 緯度・経度・ECEF・色付けフィールド・フィルタフィールドのいずれかが `NaN` のエポックは除外され、**`NaN` の前後で軌跡ラインは接続されません**。
  - **時刻同期**: 時刻フィールドが `NaN` のエポックは同期フィッティング・時刻付与から除外されます。

---

## 5. 可変長繰り返しブロック (`repeatBlocks[]`)

`UBX-RXM-RAWX` や `NOV-RANGEB` のように「固定ヘッダ部 + `N` 個の繰り返しレコード」を持つ可変長パケットは `repeatBlocks` で定義します。

```jsonc
"repeatBlocks": [
  {
    "name": "meas",          // ブロック名（列名は "meas.<field.name>" になる）
    "offset": 16,            // 先頭レコードの開始オフセット（rawOffset 基準）
    "countField": "numMeas", // 繰り返し回数 N を与えるフィールド名または式
    "stride": 32,            // 1 レコードあたりのバイト長
    "fields": [
      // 各レコード先頭を offset: 0 としたフィールド定義配列
      { "name": "prMes", "offset": 0, "type": "f64", "unit": "m", "format": "%.3f" },
      { "name": "svId",  "offset": 21, "type": "u8", "format": "%u" }
    ]
  }
]
```

- **境界チェック**: パース時に `rawOffset + block.offset + n * block.stride <= packetLength` が常に検証され、実データ長を超える `N` は安全に切り詰められます。
- **テーブル展開**: テーブルでは 1 レコード＝1 行にフラット展開され、`[Time] | [固定部列...] | [recIdx] | [block.field...]` として表示されます（`N == 0` の場合でも固定部のみの 1 行が表示されます）。
- **`countField` の式指定**: 単純なフィールド名だけでなく、`"countField": "(length - 6 - 16 - 2) / 32"` のような式も記述可能です。

---

## 6. セマンティックタグ (`item`) と時刻ドメイン (`timeDomain`)

`item` を設定することで、時刻同期エンジン・地図表示・プラグイン（IMU Temp / IMU Scale）が自動的に対象列を認識します。**必ず記載の標準単位に合わせて `a` / `scale` を設定してください。**

### 6.1 時刻・ステータス系

| `item` | 自動 `timeDomain` | 要求単位 / 意味 |
| :--- | :---: | :--- |
| `"GPSTOW"` | `"GPS"` | GPS Time of Week `[sec]`（ミリ秒フィールドなら `a: 0.001` を設定） |
| `"GPSWEEK"` | — | GPS Week 番号（整数） |
| `"UTC"` | `"UTC"` | UTC 時刻 `[sec]` |
| `"UNIX"` | `"UNIX"` | UNIX 時刻 `[sec]` |
| `"LOCAL1"`〜`"LOCAL4"` | `"LOCAL1"`〜`"LOCAL4"` | 受信機/ロガー内部のローカル時計 `[sec]` |
| `"TIMEOK"` | — | 時刻有効フラグ（`0` = 無効、`!= 0` = 有効。時刻同期フィッティングの選別に使用） |
| `"LEAPSEC"` | — | うるう秒 `[sec]` |
| `"LEAPOK"` | — | うるう秒有効フラグ |
| `"SOLSTATUS"` | — | 解ステータス（標準化値: `0=NONE, 1=SINGLE, 2=PSRDIFF/DGPS, 3=FLOAT, 4=FIX(INT)`） |
| `"NUMSV"` | — | 使用衛星数 |
| `"TEMP"` | — | 温度 `[degC]`（IMU Temp プラグインが参照） |
| `"MASKDURATION"` | — | タイムマスク継続時間 `[sec]` |
| `"TEXT"` | — | テキストメッセージ |

> **時刻同期の自動検出ルール**: 同一パケット内に 2 つ以上の異なる `timeDomain` 列（例: `LOCAL1` と `GPS`）が含まれていると、`timeSyncGraph` が自動的にそのパケットから同期エッジを学習します。カスタム時計ドメインを使いたい場合は `"timeDomain": "LOCAL_INS"` のように明示指定できます。

### 6.2 位置・速度・姿勢・基線系（地図表示・解析用）

| `item` | 要求単位 | 意味 |
| :--- | :---: | :--- |
| `"LATITUDE"`, `"LONGITUDE"` | `deg` | 緯度・経度（地図表示が自動検出。仕様書が `rad` なら `scale` で `180/pi` 変換） |
| `"HAE"`, `"MSL"`, `"GEOID"` | `m` | 楕円体高・標高・ジオイド高 |
| `"ECEFX"`, `"ECEFY"`, `"ECEFZ"` | `m` | ECEF 座標（`LATITUDE`/`LONGITUDE` が無くても地図表示が自動変換） |
| `"ECEFVX"`, `"ECEFVY"`, `"ECEFVZ"` | `m/s` | ECEF 速度 |
| `"VE"`, `"VN"`, `"VU"`, `"VD"`, `"GSPD"` | `m/s` | 局所速度（東・北・上・下・対地速度） |
| `"E_SD"`, `"N_SD"`, `"U_SD"`, `"HACC"`, `"VACC"`, `"ACC3D"` | `m` | 位置精度・標準偏差 |
| `"VE_SD"`, `"VN_SD"`, `"VU_SD"`, `"SACC"` | `m/s` | 速度精度・標準偏差 |
| `"ROLL"`, `"PITCH"`, `"YAW"` | `deg` | 姿勢角（ENU 系ロール・ピッチ・ヨー） |
| `"HEADING"`, `"HEADINGACC"`, `"HDGMOT"`, `"HDGMOTACC"` | `deg` | 方位角・移動方位角および精度 |
| `"BASELINE"`, `"BASELINEACC"` | `m` | 基線長・精度 |
| `"VECN"`, `"VECE"`, `"VECD"`, `"VECNACC"`, `"VECEACC"`, `"VECDACC"` | `m` | 相対位置ベクトル NED および精度 |
| `"COVHH"`, `"COVPP"`, `"COVHP"` | `deg^2` | 姿勢共分散 |
| `"COVLATLAT"`, `"COVLONLON"`, `"COVHGTHGT"` | `m^2` | 位置共分散 |
| `"COVVEVE"`, `"COVVNVN"`, `"COVVUVU"` | `m^2/s^2` | 速度共分散 |

### 6.3 IMU・磁気・GNSS Raw 系（プラグイン連携用）

| `item` | 要求単位 | 意味 |
| :--- | :---: | :--- |
| `"GYROX_D"`, `"GYROY_D"`, `"GYROZ_D"` | `deg/s` | 角速度 3 軸（IMU Temp / IMU Scale プラグイン必須） |
| `"ACCX_G"`, `"ACCY_G"`, `"ACCZ_G"` | `G` | 加速度 3 軸（IMU Temp / IMU Scale プラグイン必須） |
| `"DANGX_R"`, `"DANGY_R"`, `"DANGZ_R"` | `rad` | デルタ角 3 軸 |
| `"DVELX_M"`, `"DVELY_M"`, `"DVELZ_M"` | `m/s` | デルタ速度 3 軸 |
| `"BRX_D"`, `"BRY_D"`, `"BRZ_D"` | `deg/s` | 補正済みボディ角速度 3 軸 |
| `"MAGX"`, `"MAGY"`, `"MAGZ"` | — | 地磁気 3 軸 |
| `"GNSSRAW"`, `"GNSSNAV"` | — | GNSS 生観測・航法データ |

---

## 7. 式評価器 (`expr`) リファレンス

`expr` に記述された式はロード時に AST（抽象構文木）へコンパイルされ、デコード時に高速評価されます。

### 7.1 演算子・リテラル・組み込み変数
- **数値リテラル**: 10 進整数、16 進整数 (`0xFF`)、浮動小数点 (`1e-7`, `3.14`)
- **文字列リテラル**: `"..."` または `'...'`
- **算術演算**: `+`, `-`, `*`, `/`, `%`（0 除算時は `0.0` を返す安全設計）
- **ビット演算**: `&`, `|`, `^`, `~`, `<<`, `>>`
- **比較・論理**: `==`, `!=`, `<`, `<=`, `>`, `>=`, `&&`, `||`, `!`
- **三項演算**: `cond ? trueExpr : falseExpr`
- **C スタイルキャスト**: `(int)`, `(double)`, `(float)`, `(int8_t)`, `(uint8_t)`, `(int16_t)`, `(uint16_t)`, `(int32_t)`, `(uint32_t)`, `(int64_t)`, `(uint64_t)`
- **組み込み変数**:
  - `length`: パケット全体のバイト長（ヘッダ・チェックサム含む `rawLength`）
  - `M_PI`: 円周率 $\pi$

### 7.2 標準組み込み関数
- `sqrt(x)`, `fmod(x, y)`, `pow(x, y)`, `abs(x)`, `fabs(x)`
- `sin(x)`, `cos(x)`, `tan(x)`, `atan2(y, x)`
- `floor(x)`, `ceil(x)`, `round(x)`, `min(a, b)`, `max(a, b)`
- `ascii(offset, len)`: **パケット先頭（`raw[0]` 基準）** から `offset` バイト目以降 `len` バイトを文字列として切り出し（末尾の `'\0'` 自動除去）。例: `"ascii(6, length - 8)"`

### 7.3 プロトコル固有組み込み関数
- `nav_pvt_sol(fixType, flags)` : UBX-NAV-PVT から標準 `SOLSTATUS` (0..4) を算出
- `nav_relposned_sol(flags)` : UBX-NAV-RELPOSNED から標準 `SOLSTATUS` (0..4) を算出
- `nov_sol_status(solStat, posType)` : NovAtel の `solStat` / `posType` から標準 `SOLSTATUS` (0..4) を算出
- `w2r_post_rtk_sol(Q)` : RTKLIB Q 値 (1..4) を標準 `SOLSTATUS` へ変換
- `sbf_sol(mode)` : Septentrio SBF Mode バイトから標準 `SOLSTATUS` を算出
- `sbf_auxant_sol(err, ambType)` : Septentrio AuxAnt から標準 `SOLSTATUS` を算出
- `rtcm30(val)` : RTCM3 30bit ビッグエンディアン符号付き/ビット抽出補助
- `enu_yaw_deg(nedYawDeg)`, `enu_yaw_rad(nedYawRad)` : NED 方位角を ENU ヨー角（$[-180, 180]$ / $[-\pi, \pi]$）へ変換
- `nov_to_enu_roll(rollNov, pitchNov, azNov)` / `nov_to_enu_pitch(...)` / `nov_to_enu_yaw(...)` : NovAtel SPAN 姿勢角を ENU 姿勢角 `[deg]` へ変換
- `rawimusx_dang(imuType, rawGyro)` / `rawimusx_dvel(imuType, rawAcel)` : NovAtel RAWIMUSX スケール変換
- `icm42688_extend20(d16, d4)` : ICM-42688 20bit 符号拡張
- `swap_f32(val)`, `swap_i16(val)` : バイトスワップ
- `tlg_bmpraw_temp(b0, b1)`, `tlg_bmpraw_pres(b2, b3, b4)` : BMP 生データ結合

---

## 8. 実践サンプル

### 例 1: 固定長パケット（`UBX-NAV-PVT` 抜粋）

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

### 例 2: 可変長パケット（`UBX-RXM-RAWX`）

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

### 例 3: 計算用の中間フィールドを非表示にする例（高精度部と結合）

```jsonc
{ "name": "relPosN", "offset": 8, "type": "i32", "a": 0.01, "unit": "m", "hidden": true },
{ "name": "relPosHPN", "offset": 32, "type": "i8", "a": 0.0001, "unit": "m", "hidden": true },
{ "name": "vecN", "type": "f64", "unit": "m", "item": "VECN", "format": "%.4f", "expr": "relPosN + relPosHPN" }
```

---

## 9. AI に通信仕様書から JSONC を生成させる際のチェックリスト

AI に GPS / IMU / INS 仕様書（PDF / 表）を渡して JSONC を生成させる際は、以下を確認・指示してください。

1. **オフセット基準の確認**: 仕様書の `Byte Offset` が「ペイロード先頭基準」か「パケット先頭（ヘッダ込み）基準」かを確認し、`rawOffset` を正しく設定する（UBX/SBP=6、SBF=8、NOV/UNICORE はヘッダ込みなら 0、ペイロード基準なら 28/24）。
2. **型マッピング**: 仕様書の `U1/U2/U4/U8`, `I1/I2/I4/I8`, `R4/R8`, `X1/X2/X4`, `CH[N]` をそれぞれ `u8/u16/u32/u64`, `i8/i16/i32/i64`, `f32/f64`, `u8/u16/u32`（または `bits`）, `ascii` (`count: N`) へ変換する。
3. **スケールと単位**: 仕様書の `Scaling`（例: `1e-7`, `2^-5`, `0.001`）を `a` に設定し、時刻（`GPSTOW` は必ず `[sec]`）、緯度経度（`LATITUDE`/`LONGITUDE` は必ず `[deg]`）、IMU（`deg/s`, `G`, `degC`）の単位を第 6 章の標準単位に揃える。
4. **式と定義順**: `expr` で参照する変数は必ずそれより前の `fields` に定義する。表示不要な中間フィールドは `"hidden": true` にする。
5. **可変長部**: 仕様書に `Start of repeated group (N times)` 等がある場合は必ず `repeatBlocks` を使用し、`offset`・`countField`・`stride` を明記する。
6. **無効値 (`doNotUse`)**: 仕様書に "Do-Not-Use Value" や無効センチネル値（例: SBF の `65535`, `4294967295`, `-2e10` 等）が記載されているフィールドには必ず `"doNotUse"` を設定する（スケール適用前の生値を指定）。
7. **配置テスト**: 生成した `.jsonc` を `<Documents>/w2rlogdecoder/definitions/` に配置し、アプリの `File -> Reload Packet Definitions` で読み込み確認する。
