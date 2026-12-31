# w2rlogdecoder_gen2_oss (`w2rLogDecoder Gen2`)

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](https://opensource.org/licenses/MIT)
![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)
![Platform](https://img.shields.io/badge/Platform-Windows%20(MinGW--w64)%20%7C%20Linux%20(GCC)-lightgrey.svg)

GNSS（GPS）・IMU・INS 等の複数バイナリフォーマットが混在したログファイルを読み込み、デコード・多時計時刻同期・可視化（テーブル / 2D 波形プロット / XYZ タイル地図）・プラグイン後処理を行うクロスプラットフォーム GUI アプリケーション **w2rLogDecoder Gen2**（実行ファイル名: `logdecoder2`）のオープンソース基盤です。

本リポジトリを **Git サブモジュール** として組み込むことで、OSS コアのソースコードを一切変更せずに、非公開（クローズド）な独自プロトコルのストリームデコーダやパケット定義をビルド時に安全に追加・拡張できる設計になっています。

---

## 背景と目的 (Background & Motivation)

GNSS / IMU / INS を扱う現場では、受信機やセンサーごとに異なるバイナリログを解析・可視化するツールが不可欠です。しかし、業務中に開発したツールは所属組織の知的財産となるため、環境や職場が変わるたびに同様の可視化・処理コードを一から作り直す必要がありました。

本プロジェクトは、この課題を解決するために立ち上げられました。

- **クリーンルーム実装**: 過去に特定の企業・組織で制作した可視化・処理コードは一切流用せず、生成 AI を活用してゼロから再設計・再実装しています。
- **サブモジュールによるクローズド拡張**: 公開可能な汎用コアを OSS として維持しつつ、業務上の非公開フォーマットや社内システム向け拡張をプライベートリポジトリ側で分離管理できます。
- **MIT ライセンスでの公開**: 個人開発だけでなく、将来的にどの職場・プロジェクトに所属しても制約なく業務利用・改変・再利用できる基盤を目指しています。

---

## 主な特徴 (Key Features)

- **クロスプラットフォーム C++17 / wxWidgets GUI**
  - Windows（MSYS2 MinGW-w64）および Linux（GCC）に対応し、Makefile ベースでネイティブビルド・パッケージ化できます。
- **マルチスレッド対応の動的ストリームデコーダ**
  - 複数プロトコルが混在するバイナリログを並列スキャン・デコードします。ログ追加ダイアログからファイル単位で有効デコーダを切り替えられます。
- **再ビルド不要の JSONC パケット構造定義**
  - ビットフィールド、固定配列、可変長繰り返しブロック（`repeatBlocks`）、AST コンパイル式評価器（`expr`）、無効値処理（`doNotUse` → `NaN`/空白扱い）に対応しています。
  - ユーザーローカルフォルダ（`<Documents>/w2rlogdecoder/definitions/`）での定義上書き・追加が可能で、通信仕様書を AI に読み込ませて定義ファイルを自動生成する用途も想定しています。
- **多時計時刻同期 (`w2r::post_sync` + `timeSyncGraph`)**
  - Eigen3 ベースのロバスト回帰（IRLS + Huber）により、複数クロックドメイン（`GPS`, `UTC`, `UNIX`, `LOCAL1` 等）間の同期グラフを自動構築し、多段変換に対応します。
- **外部ライブラリ不要の独自可視化**
  - **テーブル表示**: 仮想 `wxGrid` + LRU キャッシュによる高速表示（Normal / Diff / Hex モード、CSV/TSV 出力）。
  - **2D 波形プロット**: キリの良い目盛・グリッド固定、軸別パン＆ズーム、Min-Max デシメーション、複数系列重ね合わせ、Auto Time Sync に対応。
  - **XYZ タイル地図**: OpenStreetMap / Google / ESRI / Bing / 国土地理院などのタイル表示（最大ズーム 24、ディスクキャッシュ）、軌跡プロファイル保存に対応。
- **動的プラグインによる後処理**
  - `plugins/` 配下の `.dll` / `.so` を起動時に自動ロードし、校正・比較・解析結果を `.w2` バイナリログとして出力・自動読み込みします。

---

## 対応プロトコル (Supported Protocols)

OSS コアには以下の 5 つのストリームデコーダが組み込まれています。

| ID | 対象フォーマット | 既定状態 | 備考 |
| :--- | :--- | :---: | :--- |
| `UBX` | u-blox Binary (`B5 62`〜`B7 62`) / `W2R` (`'W' '2'`) | ON | プラグイン出力 `.w2` のデコードにも対応 |
| `NOV` | NovAtel OEM Binary (`AA 44 12/13`) | ON | Long / Short Header 対応 |
| `SBF` | Septentrio SBF (`24 40`) | ON | `doNotUse` 無効値処理に対応 |
| `UNICORE` | Unicore Binary (`AA 44 B5`) | ON | |
| `SBP` | Swift Binary Protocol (`55`) | OFF | 1 バイト同期による誤検出抑制のため既定 OFF |

---

## 標準ポストプロセスプラグイン (Built-in Plugins)

| プラグイン | 概要 |
| :--- | :--- |
| `imuTemp` | IMU 温度バイアス校正テーブル推定 |
| `imuScale` | IMU 6 軸スケール・ミスアライメント・姿勢変換推定（Eigen3 SVD） |
| `imuAllan` | 6 軸 IMU のオーバーラップ Allan 分散・標準偏差算出 |
| `imuCor` | 温度校正 / スケール校正 JSON による IMU 補正適用 |
| `imuCmp` | 2 つの 6 軸 IMU（角速度・加速度）の時刻同期比較 |
| `hdgCmp` | 2 つの Yaw / 方位角の角度ラップ考慮比較 |
| `posvelCmp` | 2 つの位置・速度解（GNSS / INS）の ENU 比較 |
| `insCmp` | 2 つの INS 解（位置 ENU・速度・姿勢 RPY）の総合比較 |
| `insReproj` | ボディ座標系レバーアームによる INS 位置・速度の再投影 |

---

## サブモジュールによるクローズド拡張 (Private Extension via Submodule)

非公開プロトコルや社内向け定義を追加する場合は、プライベートリポジトリ側から本リポジトリを `git submodule` として参照する構成を推奨しています。

```text
my_private_repo/                     # 非公開リポジトリ
├── oss/                             # 本リポジトリ (w2rlogdecoder_gen2_oss) を submodule として配置
│   └── src/
├── decoders/
│   ├── myproto.h                    # 独自ストリームデコーダ実装
│   └── privateDecoders.cpp          # registerExtraDecoders() 実装
├── definitions/
│   └── myproto.jsonc                # 独自パケット定義 (JSONC)
├── build_private_mingw.sh           # Windows (MinGW-w64) ビルドスクリプト
└── build_private_linux.sh           # Linux (GCC) ビルドスクリプト
```

ビルド時に `src/Makefile` へ以下の変数を渡すことで、OSS 側のフック関数 `registerExtraDecoders()` を差し替え、GUI のチェックボックス・デコード・プロジェクト保存・JSONC 定義まで自動で統合されます。

- `EXTRA_DECODER_SRC`: 独自デコーダ登録ソース（例: `privateDecoders.cpp`）
- `EXTRA_DECODER_INC`: 独自ヘッダ等のインクルードパス
- `EXTRA_DEF_DIRS`: 独自 JSONC 定義フォルダ（スペース区切りで複数指定可）

※ 既存 OSS プロトコル（例: `UBX`）に非公開メッセージのみを追加する場合は、C++ コードを追加せず `definitions/` に別ファイル（例: `ubx_custom.jsonc`）を置くだけで自動マージされます。詳細は [doc/custom_decoder_extension_guide.md](doc/custom_decoder_extension_guide.md) を参照してください。

---

## ビルド方法 (Build & Installation)

### 前提環境 (Prerequisites)

- **Windows**: MSYS2 MinGW-w64 (`g++`, `make`, C++17 対応)
- **Linux**: GCC (`g++`, `make`, C++17 対応)
- **主な依存ライブラリ**（`lib/` 配下のスクリプトでソースから一括ビルド可能）:
  - `wxWidgets 3.2+` (`core`, `base`, `aui`, `net`)
  - `nlohmann/json` (`v3.11.3`, ヘッダオンリー)
  - `Eigen 3` (`3.4.0`, ヘッダオンリー, `-DEIGEN_MPL2_ONLY`)

### 1. 依存ライブラリのビルド（初回のみ）

```bash
cd lib

# Windows (MSYS2 MinGW-w64)
./build_mingw.sh

# Linux (GCC)
./build_linux.sh
```

### 2. 本体・プラグイン・テストのビルドとデプロイ

```bash
cd ../src
make -j4 -C gui
make -j4 all plugins test deploy
```

### 3. OSS ライセンス収集とインストーラ生成（任意）

```bash
make oss
make installer
```

Windows 環境では NSIS インストーラ（`src/logdecoder2-installer.exe`）が生成されます。

> **注意**: 通常 OSS ビルドと `EXTRA_*` を指定した拡張ビルドを切り替える際は、ビルド前に `obj(_mingw)/core/decoders/extraDecoders.o` を削除してください。

---

## ドキュメント (Documentation)

詳細な仕様や拡張手順は `doc/` フォルダ配下のドキュメントを参照してください。

- [全体仕様書 (doc/specification_ja.md)](doc/specification_ja.md)
- [パケット構造定義 (JSONC) 仕様書 (doc/packet_definition_jsonc_spec_ja.md)](doc/packet_definition_jsonc_spec_ja.md)
- [外部（プライベート）デコーダ拡張ガイド (doc/custom_decoder_extension_guide_ja.md)](doc/custom_decoder_extension_guide_ja.md)
- [サードパーティライセンス一覧 (doc/license/THIRD_PARTY_NOTICES.md)](doc/license/THIRD_PARTY_NOTICES.md)

---

## 開発経緯と知的財産について (Clean-Room Implementation Notice)

- 本リポジトリに含まれるすべてのソースコードおよびドキュメントは、特定の企業・団体が権利を有する既存のソースコードを一切参照・流用することなく、公開されたプロトコル仕様および一般的な技術知識に基づき、生成 AI を用いて新たに作成されたものです。
- リポジトリに含まれるパケット定義ファイル（`src/definitions/*.jsonc`）についても、各メーカーから公開されている公式プロトコルドキュメントをもとに生成 AI を用いて作成されています。

---

## ライセンス (License)

本プロジェクトは [MIT License](LICENSE) の下で公開されています。個人・商用・業務を問わず、ライセンス条項に従う限り自由に利用・改変・組み込みが可能です。

同梱・利用しているサードパーティ OSS のライセンス情報については、[doc/license/THIRD_PARTY_NOTICES.md](doc/license/THIRD_PARTY_NOTICES.md) を参照してください。