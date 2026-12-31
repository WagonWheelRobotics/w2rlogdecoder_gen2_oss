# w2rLogDecoder Gen2 (`logdecoder2`) — 仕様書

本書は、GPS / IMU / INS 等の複数バイナリフォーマットが混在したログファイルを読み込み、デコード・時刻同期・テーブル/波形/地図可視化・プラグイン後処理を行うクロスプラットフォーム GUI アプリケーション **w2rLogDecoder Gen2**（実行ファイル名: `logdecoder2`）の仕様書です。

---

## 1. 概要と主な特徴

1. **クロスプラットフォーム GUI（wxWidgets 3.2+ / C++17）**
   - Windows（MinGW-w64）および Linux（GCC）に対応し、Makefile ベースでビルド・パッケージ化できます。
   - 基底レイアウトは wxFormBuilder（`.fbp`）で管理し、ロジック・独自ウィジェットは派生クラス（`src/views/`）に分離しています。
2. **動的ストリームデコーダ（`decoderRegistry` + `mpx`）**
   - 複数プロトコルが混在するバイナリログをマルチスレッドで高速にスキャン・デコードします。
   - 組み込みデコーダとして `UBX`（`W2R` 含む）、`NOV`（NovAtel）、`SBF`（Septentrio）、`UNICORE`、`SBP`（SwiftNav、既定 OFF）を搭載し、ログ追加ダイアログでファイル単位に ON/OFF 選択できます。
   - ビルド時拡張フック（`registerExtraDecoders`）により、OSS コアを変更せずに外部デコーダを追加できます（詳細は [custom_decoder_extension_guide.md](custom_decoder_extension_guide.md)）。
3. **JSONC パケット構造定義（動的読み込み・可変長・無効値対応）**
   - パケット構造定義を再ビルド不要な JSONC 形式で動的に読み込みます（詳細は [packet_definition_jsonc_spec.md](packet_definition_jsonc_spec.md)）。
   - 可変長繰り返しブロック（`repeatBlocks`）、式評価器（AST コンパイル）、`doNotUse`（無効値 → `NaN` / 空白扱い）に対応しています。
   - ユーザーローカルストレージ（`<Documents>/w2rlogdecoder/definitions/`）に同名ファイルを配置することで、同梱定義を個別に上書きできます。
4. **多時計時刻同期（`w2r::post_sync` + `timeSyncGraph`）**
   - 名前付きクロックドメイン（`GPS`, `UTC`, `UNIX`, `LOCAL1`, `LOCAL2` 等）間の有向グラフを自動構築し、多段変換（例: `LOCAL2 -> LOCAL1 -> GPS`）と GUI 上書きに対応します。
5. **外部ライブラリ不要の独自可視化（テーブル / 2D 波形プロット / XYZ タイル地図）**
   - 仮想 `wxGrid` テーブル（Normal / Diff / Hex）、グリッド・目盛を備えた 2D プロット、複数プロバイダ対応の XYZ タイルマップをネイティブ実装しています。
6. **動的プラグインによる後処理（9 種類の標準プラグイン）**
   - `wxDynamicLibrary` で動的ロードする C ABI プラグイン機構を備え、校正・比較・解析・再投影タスクの結果を `.w2` バイナリパケットとして出力し、自動的にプロジェクトツリーへ追加します。

---

## 2. ビルド環境とディレクトリ構成

### 2.1 対応環境と依存ライブラリ
- **OS / コンパイラ**: Windows（MSYS2 MinGW-w64 `g++`） / Linux（`g++`）
- **言語規格**: C++17（`-std=c++17`）
- **ビルドシステム**: Makefile（`src/Makefile`, `src/gui/Makefile`, `src/plugins/Makefile`）
- **依存ライブラリ（`lib/build_mingw.sh` または `lib/build_linux.sh` でソースビルド可能）**:
  - `wxWidgets 3.2+`（`core`, `base`, `aui`, `net`、`wx-config` 経由でリンク）
  - `nlohmann/json`（ヘッダオンリー、`v3.11.3`）
  - `Eigen 3`（ヘッダオンリー、`3.4.0`、`-DEIGEN_MPL2_ONLY`）
  - Windows 環境の地図タイル画像デコードには標準の GDI+（`-lgdiplus -lole32`）を使用

### 2.2 ディレクトリ構成
```text
w2rlogdecoder_gen2/
├── doc/
│   ├── specification.md                  # 本仕様書
│   ├── packet_definition_jsonc_spec.md   # パケット定義 JSONC 仕様書
│   ├── custom_decoder_extension_guide.md # 外部デコーダ拡張ガイド
│   └── license/                          # OSS ライセンス調査・THIRD_PARTY_NOTICES.md
├── lib/
│   ├── build_mingw.sh / build_linux.sh   # 依存ライブラリ一括ビルドスクリプト
│   ├── eigen/ / json/ / wx/              # 個別ライブラリビルドスクリプト
│   ├── mingw/                            # MinGW ビルド済みライブラリ (Git 管理外)
│   └── linux/                            # Linux ビルド済みライブラリ (Git 管理外)
└── src/
    ├── Makefile                          # 全体ビルド (all, plugins, test, deploy, oss, installer)
    ├── main.cpp                          # エントリポイント
    ├── core/                             # GUI 非依存コア層
    │   ├── decoders/                     # decoderRegistry, extraDecoders, mpx, ubx, nov, sbf, unicore, sbp, crc16, crc32
    │   ├── schema/                       # itemTypes, expressionEvaluator, packetSchema
    │   ├── time/                         # w2r_post_sync, timeSyncGraph, timeMask
    │   ├── mappedFile.*                  # クロスプラットフォーム mmap ラッパ
    │   ├── packetRepository.*            # パケットインデックス・ストリーム管理
    │   ├── logDecoder.*                  # 並列ストリームデコーダ
    │   ├── projectManager.*              # プロジェクト JSON 保存/復元
    │   ├── pluginManager.*               # 動的プラグインローダ
    │   └── userStorage.*                 # <Documents>/w2rlogdecoder/ 管理
    ├── gui/                              # wxFormBuilder 管理領域
    │   ├── Makefile                      # libgui.a / libgui_mingw.a
    │   ├── logdecoder.fbp                # wxFormBuilder プロジェクト
    │   └── generated/                    # 自動生成基底クラス (logdecoderGuiBase.*)
    ├── views/                            # 派生 GUI 実装・独自ウィジェット
    │   ├── mainFrame.*                   # wxAuiManager ベースメインウィンドウ
    │   ├── mdiWorkspacePanel.*           # MDI 子ウィンドウ・外部切り離し管理
    │   ├── addLogDialog.*                # ログファイル選択・動的デコーダチェックボックス
    │   ├── projectTreePanel.*            # 2 列階層ツリー (Name / Count)
    │   ├── packetGridPanel.*             # 仮想 wxGrid (Normal / Diff / Hex)
    │   ├── plotPanel.*                   # 独自 2D 波形プロット & timeSyncBroker
    │   ├── mapPanel.*                    # 独自 XYZ タイル地図 + 軌跡レイヤー
    │   ├── mapTrackDialog.*              # 軌跡スタイル・フィルタ・プロファイル保存 UI
    │   ├── timeSyncDialog.*              # 時刻同期グラフ設定 UI
    │   └── postProcessDialog.*           # プラグイン実行・スロット割当 UI
    ├── plugin_api/                       # ホスト・プラグイン共有 C ABI (pluginApi.h)
    ├── plugins/                          # ポストプロセスプラグイン群 (9 種 + common/w2PacketWriter.h)
    ├── definitions/                      # 実行時読み込み用 JSONC パケット定義
    ├── tests/                            # 単体テスト (test_core.cpp)
    └── win_installer/                    # Windows NSIS インストーラ・OSS ライセンス収集スクリプト
```

---

## 3. ストリームデコーダ仕様

### 3.1 組み込みプロトコルと `decoderRegistry`
- 各ストリームデコーダは `streamDecoderBase` インタフェース（`receive(uint8_t)`, `raw()`, `length()`, `count()`, `reset()`）を実装し、`decoderRegistry` へ `decoderDescriptor` として登録します。
- OSS 組み込みデコーダ：
  - `UBX`（bit 0、既定 ON、`0xB5..0xB7 0x62` および `W2` バイナリパケットに対応）
  - `NOV`（bit 1、既定 ON、NovAtel OEM バイナリ）
  - `SBF`（bit 2、既定 ON、Septentrio SBF）
  - `UNICORE`（bit 3、既定 ON、Unicore バイナリ）
  - `SBP`（bit 4、既定 OFF、Swift Binary Protocol — 1 バイト同期 `0x55` による誤検出抑制のため既定 OFF）
- パケットストリームキー形式は `<PROTO>/<devId>/<PACKET_NAME>`（未定義パケットは `<PROTO>/<devId>/0x<CLASS>-0x<ID>`）です。

### 3.2 ログ追加ダイアログ（`addLogDialog`）
- 複数ファイルの選択に加え、`decoderRegistry` に登録されている表示対象デコーダから動的にチェックボックスを生成します。
- 選択されたデコーダマスク（`uint32_t`）はファイル単位で保持され、プロジェクト JSON に保存/復元されます。

---

## 4. パケット構造定義とユーザーストレージ

### 4.1 読み込み優先順位とユーザーローカルストレージ
- アプリケーションは `<Documents>/w2rlogdecoder/` に以下のユーザーローカル領域を作成・利用します：
  - `<Documents>/w2rlogdecoder/definitions/`: ユーザー定義 JSONC（実行ファイル配下の `definitions/` を読み込み後、同名ファイルがあればユーザー側で上書き、新規ファイルは追加）
  - `<Documents>/w2rlogdecoder/tile_cache/`: 地図タイルディスクキャッシュ
  - `<Documents>/w2rlogdecoder/map_track_profiles.json`: パケット名別の地図軌跡表示プロファイル
- メニューの `Reload Packet Definitions` で再読み込み時、既存ログストリームのスキーマ参照および開いているテーブルを安全に再バインドします。

### 4.2 JSONC スキーマ機能
- `nlohmann::json` のコメント許容パーサで `*.json` / `*.jsonc` を読み込みます。
- 固定フィールド、ビットフィールド（`bits`）、固定配列（`count`）、連番テンプレート展開（`repeat`）、可変長繰り返しブロック（`repeatBlocks`、境界チェック付き）、計算式フィールド（`expr`）、無効値指定（`doNotUse` / `DoNotUse`）に対応します。
- `doNotUse` に一致した値は内部的に `NaN` として扱い、テーブル表示・CSV/TSV 出力では空白、プロット・地図軌跡では描画除外（前後を接続しない）とします。
- 詳細は [packet_definition_jsonc_spec.md](packet_definition_jsonc_spec.md) を参照してください。

---

## 5. 時刻同期仕様（`w2r::post_sync` + `timeSyncGraph`）

- 変換モデルには `w2r::post_sync`（Eigen3 による IRLS + Huber ロバスト回帰、残差/ドリフト率フィルタ、インライア区分線形補間、GPS 週ロールオーバー対応）を採用しています。
- 同一パケットに複数のクロックドメインが存在する場合、自動的に双方向の同期エッジを生成し、`timeSyncGraph` 上の最短経路探索（BFS）により多段変換（例: `LOCAL2 -> LOCAL1 -> GPS`）を解決します。
- `Time Sync Settings` ダイアログ（`timeSyncDialog`）からターゲットドメインの変更、エッジの有効/無効化、手動オフセット適用、再計算を行えます。

---

## 6. GUI・可視化仕様

### 6.1 メインウィンドウ・MDI ワークスペース
- 左ペインにプロジェクトツリー（`projectTreePanel`）、中央に MDI ワークスペース（`mdiWorkspacePanel`）を配置します。
- テーブル・プロット・地図は既定で MDI 子ウィンドウとして開き、カスケード/左右・上下タイル整列、外部独立ウィンドウへの切り離し（Detach）および再ドッキング（Dock All）に対応しています。
- `Help -> About...` ダイアログでアプリバージョン、ビルド日時、ユーザーストレージパス、主要サードパーティライブラリバージョンを表示します。

### 6.2 プロジェクトツリー（`projectTreePanel`）
- `wxTreeListCtrl` による 2 列表示（`Name` / `Count`）。
- 親ノードのダブルクリックで展開・折りたたみを切り替えられます。
- ログファイルノードの右クリックメニューから `Show File Folder`（OS のファイルマネージャで格納フォルダを開く）および `Remove Log File`（関連テーブルを閉じて安全にアンロード）を実行できます。

### 6.3 テーブル表示（`packetGridPanel`）
- 仮想 `wxGrid` + 256 行 LRU キャッシュにより大容量ログを高速表示します。
- **Normal / Diff / Hex** の 3 モード切替に対応：
  - セル水平揃え（左/中央/右）の切替に対応（既定は Normal/Diff が右揃え、Hex が中央揃え）。
  - Hex モードでは `Offset`・`Time`・`Len` に続き、2 文字幅に最適化した 16 進バイト列を表示します。
- X 軸に選択中の列（未選択時は既定の時刻列）を薄い青背景で強調表示します。
- 複数列同時選択からの一括 Y 軸プロット、Diff モード時の差分値プロット、TSV コピー、CSV エクスポートに対応しています。

### 6.4 2D 波形プロット（`plotPanel`）
- `wxAutoBufferedPaintDC` + `wxGraphicsContext` による独自描画。
- **グリッド・目盛**:
  - 表示幅から `1, 2, 2.5, 5, 10 × 10^n` のキリの良いステップ幅を自動選択し、グリッドと目盛をデータ座標へ固定します。
  - パン操作時は数値ラベルが変わらずグリッドと波形が一体で移動し、ズーム時も常にキリの良い数値が選ばれます。
- **マウス操作**:
  - プロットエリア内ドラッグ：X/Y 同時パン、X 軸ラベル上ドラッグ：X 軸のみパン、Y 軸ラベル上ドラッグ：Y 軸のみパン。
  - プロットエリア内ホイール：マウスカーソル位置を中心に X/Y ズーム、X 軸ラベル上ホイール：カーソル X 位置を中心に X のみズーム、Y 軸ラベル上ホイール：カーソル Y 位置を中心に Y のみズーム。
- **高速・正確な描画**:
  - 疎データ時はサブピクセル境界補間＋Liang-Barsky 2D クリッピングで画面外へ伸びる線分も欠損なく描画、密データ時は Min-Max デシメーションで高速描画します。
  - `NaN` 値（`doNotUse` 等）で線分を正しく分断します。
- **複数系列重ね合わせ & 時刻同期**:
  - 共通クロックドメインを持つ別テーブル・別ログの列を同一プロットへ追加可能。
  - `timeSyncBroker` による常時時刻同期（Auto Time Sync）、タイムマスク半透明重畳、画像クリップボードコピーに対応しています。

### 6.5 XYZ タイル地図表示（`mapPanel` / `mapTrackDialog`）
- Web メルカトル XYZ タイルを非同期取得し、メモリ LRU ＋ `<Documents>/w2rlogdecoder/tile_cache/` へキャッシュします。
- ズームレベル 24 までのオーバズーム拡大に対応し、OpenStreetMap、Google（Satellite / Hybrid / Road / Terrain）、ESRI（World Imagery / Street / Topo）、Bing（Aerial / Hybrid / Road）、国土地理院（標準 / 淡色 / 写真）の無料タイルプロバイダを選択できます。
- `Add Track to MapView` ダイアログで表示スタイル（Line / Points / Line+Points）、カラーマップまたは RGBA 指定の Solid Color、値フィルタ、間引き（Decimation）、タイムマスク強調を設定でき、パケット名ごとにプロファイル保存・自動復元されます。

---

## 7. プラグインシステムと標準ポストプロセスプラグイン

### 7.1 プラグイン機構と UI
- `plugins/` ディレクトリ配下の `.dll` / `.so` を起動時に自動ロードします（C ABI: `logdecoderPluginApiVersion`, `createLogdecoderPlugin`, `destroyLogdecoderPlugin`）。
- `Post-Processing Plugins` ダイアログ（`postProcessDialog`）の `Input Packet Mapping` 表では、各スロットの `Assigned Packet Stream` 列にインラインコンボボックスを配置し、該当スロットの必須 `itemType` を満たすストリームと解除選択肢 `"(None)"` のみを提示します。下部には `Clear Optional` ボタンを配置しています。
- 比較系プラグイン（時間範囲・オフセット）、`insReproj`（レバーアーム XYZ）、`imuCor`（校正 JSON 選択）では実行前に対話型パラメータ設定ダイアログを表示します。
- 出力された `.w2` バイナリログは `hostContext::addOutputFile()` 経由で自動的にデコードされ、プロジェクトツリーへ追加されます。

### 7.2 標準搭載プラグイン一覧（9 種）
| プラグイン名 | 概要 | 主な出力 |
| :--- | :--- | :--- |
| `imuTemp` | IMU 温度バイアス校正テーブル推定 | 温度校正 JSON、確認プロット |
| `imuScale` | IMU 6 軸スケール・ミスアライメント・姿勢変換推定（Eigen3 SVD） | スケール校正 JSON、検証用 `.w2` |
| `imuCmp` | 2 つの 6 軸 IMU（角速度・加速度）の時刻同期比較 | `_imucmp.w2`（`RATECMP/ERR`, `ACELCMP/ERR`, `NOTES/LOG`） |
| `hdgCmp` | 2 つの Yaw/方位角の角度ラップ考慮比較 | `_hdgcmp.w2`（`RPYCMP`, `RPYERR`, `NOTES/LOG`） |
| `insCmp` | 2 つの INS 解（位置 ENU・速度・姿勢 RPY）の総合比較 | `_inscmp.w2`（`POSCMP/ERR`, `VELCMP/ERR`, `RPYCMP/ERR`, `NOTES/LOG`） |
| `posvelCmp` | 2 つの位置・速度解（GNSS/INS）の ENU 比較 | `_posvelcmp.w2`（`POSCMP/ERR`, `VELCMP/ERR`, `NOTES/LOG`） |
| `imuAllan` | 6 軸 IMU のオーバーラップ Allan 分散・標準偏差算出 | `_avar.json`、`_avar.w2`（`NOTES/LOG`）、両対数プロット |
| `imuCor` | 温度校正 JSON / スケール校正 JSON による IMU 補正適用 | `_cor.w2`（`CORIMUR0`, `NOTES/LOG`） |
| `insReproj` | ボディ座標系レバーアームによる INS 位置・速度の再投影 | `_proj.w2`（`INS-PVAT`, `NOTES/LOG`） |

---

## 8. ビルド・テスト・パッケージ生成

### 8.1 ビルドコマンド
```bash
# 1. 依存ライブラリを初回のみソースビルド (MSYS2 MinGW64 または Linux)
cd lib
./build_mingw.sh   # Linux の場合は ./build_linux.sh

# 2. 本体・プラグイン・単体テスト・配布フォルダ生成
cd ../src
make -j4 -C gui
make -j4 all plugins test deploy

# 3. OSS ライセンス収集・インストーラ生成
make oss
make installer
```

### 8.2 パッケージ出力
- **Windows**: `make installer` により NSIS インストーラ `src/logdecoder2-installer.exe` を生成します（実行ファイル、プラグイン `.dll`、パケット定義 `.jsonc`、`THIRD_PARTY_NOTICES.md` および `licenses/` を同梱）。
- **ライセンス文書**: [doc/license/LICENSE_AUDIT_REPORT.md](license/LICENSE_AUDIT_REPORT.md) および [doc/license/THIRD_PARTY_NOTICES.md](license/THIRD_PARTY_NOTICES.md) にサードパーティ OSS ライセンス情報を管理しています。
