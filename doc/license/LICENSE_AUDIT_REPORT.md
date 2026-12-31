# w2rLogDecoder Gen2 (`logdecoder2` v2.0.0) サードパーティライセンス監査レポート

- **対象製品**: `w2rLogDecoder Gen2` (`logdecoder2`) Version 2.0.0 (`Wagon Wheel Robotics`)
- **監査対象**: `src/Makefile`、`src/gui/Makefile`、`src/plugins/Makefile`、`src/win_installer/installer.nsi`、`src/win_installer/collect_oss_licenses.sh`、`src/dist/` 配下の実バイナリ（`logdecoder2.exe`、プラグイン DLL、依存 DLL、パケット定義ファイル `definitions/*.jsonc`）、および `lib/mingw/` ヘッダ・ライブラリ群

---

## 1. 監査サマリー（重要所見）

1. **GPL 混入リスク（ライブラリ DLL / ヘッダオンリーライブラリ）**:
   - 本製品（`logdecoder2.exe` および標準プラグイン `plugins/plugin_*.dll` 全 9 種）は、GPL 必須コンポーネントを一切使用・同梱していません。
   - **Eigen (`3.4.0`)**: `src/Makefile`、`src/gui/Makefile`、`src/plugins/Makefile` のすべてに **`-DEIGEN_MPL2_ONLY`** を指定し、MPL-2.0 ライセンス対象コード（`<Eigen/Core>`, `<Eigen/Dense>`）のみを使用しています。非 MPL-2.0（LGPL 等）コードの混入はありません。
   - **MSYS2 / MinGW-w64 同梱 DLL**: `wxbase32u_net_gcc_custom.dll` が `libcurl-4.dll` へ動的リンクしているため、間接依存として `libiconv-2.dll`, `libintl-8.dll`, `libidn2-0.dll`, `libunistring-5.dll`（いずれも LGPL ライブラリ DLL のみ）が同梱されます。GPL の CLI ツール（`idn2.exe`, `iconv.exe`, `curl.exe` 等）や `libgomp` / `libquadmath` / `libssp` は一切未同梱です。
   - **画像デコード**: 地図タイル（JPEG 等）のデコードには Windows 標準 OS API である **GDI+ (`gdiplus.dll`, `ole32.dll`)** を使用しており、追加の OSS 画像ライブラリ（libjpeg 等）は不要です（`wxWidgets` ビルドも `wxUSE_LIBJPEG=0`, `wxUSE_LIBTIFF=0`）。
2. **インストーラへのライセンス文書同梱（対応済み）**:
   - `src/win_installer/collect_oss_licenses.sh`（`make oss`）により、全依存 OSS のライセンス本文を `release_oss/licenses/` へ収集します。
   - `src/win_installer/installer.nsi` により、`THIRD_PARTY_NOTICES.md` および `licenses/` フォルダ一式を `$INSTDIR` 配下へインストールし、アンインストール時に削除するよう構成済みです。
3. **オンライン地図タイル（実行時取得・未同梱）**:
   - OpenStreetMap / Google Maps / ESRI World Imagery / Bing Maps / 国土地理院（GSI）地理院タイルは、ユーザーが地図ウィンドウを開いた際にネットワーク経由で取得する仕組みであり、タイルデータ自体はインストーラに同梱されません。なお、国土地理院タイル等の出力結果を公開・再配布する際は各提供元の利用規約（出典明記等）に従う必要があります。

---

## 2. 配布物・依存関係の網羅的棚卸し

### 2.1 Windows インストーラ同梱ファイル（`src/win_installer/installer.nsi` ベース）

#### A. 実行ファイル・プラグインバイナリ

| ファイル名 | 種別 | バージョン | ライセンス / 権利帰属 | PE 直接依存 DLL（Windows システム DLL 除く） | 根拠パス |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `logdecoder2.exe` | 自社本体 GUI | 2.0.0 | Wagon Wheel Robotics（自社） | `wxbase32u_gcc_custom.dll`, `wxbase32u_net_gcc_custom.dll`, `wxmsw32u_core_gcc_custom.dll`, `wxmsw32u_aui_gcc_custom.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/Makefile`, `src/dist/logdecoder2.exe` |
| `plugins/plugin_imu_temp.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_imu_temp.dll` |
| `plugins/plugin_imu_scale.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_imu_scale.dll` |
| `plugins/plugin_imu_cmp.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_imu_cmp.dll` |
| `plugins/plugin_hdg_cmp.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_hdg_cmp.dll` |
| `plugins/plugin_ins_cmp.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_ins_cmp.dll` |
| `plugins/plugin_posvel_cmp.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_posvel_cmp.dll` |
| `plugins/plugin_imu_allan.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_imu_allan.dll` |
| `plugins/plugin_imu_cor.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_imu_cor.dll` |
| `plugins/plugin_ins_reproj.dll` | 自社プラグイン | 2.0.0 | Wagon Wheel Robotics（自社） | `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll` | `src/plugins/Makefile`, `src/dist/plugins/plugin_ins_reproj.dll` |

#### B. 同梱 DLL（`src/dist/*.dll` 全 23 ファイル）

| ファイル名 | ライブラリ名 | バージョン（裏取り値） | ライセンス（適用選択明記） | 主な依存元 |
| :--- | :--- | :--- | :--- | :--- |
| `wxbase32u_gcc_custom.dll` | wxWidgets (base) | `3.2.10` | wxWindows Library Licence, Version 3.1（※内蔵: `zlib` 1.2.13.1 [zlib], `PCRE2` 10.37 [BSD-3-Clause]） | `logdecoder2.exe` |
| `wxbase32u_net_gcc_custom.dll` | wxWidgets (net) | `3.2.10` | wxWindows Library Licence, Version 3.1 | `logdecoder2.exe` |
| `wxmsw32u_core_gcc_custom.dll` | wxWidgets (core) | `3.2.10` | wxWindows Library Licence, Version 3.1（※内蔵: `libpng` 1.6.37 [libpng License]） | `logdecoder2.exe` |
| `wxmsw32u_aui_gcc_custom.dll` | wxWidgets (aui) | `3.2.10` | wxWindows Library Licence, Version 3.1 | `logdecoder2.exe` |
| `libcurl-4.dll` | libcurl | MSYS2 同梱版 (`8.x`) | curl License (MIT-like) | `wxbase32u_net_gcc_custom.dll` |
| `libcrypto-3-x64.dll` | OpenSSL | MSYS2 同梱版 (`3.x`) | Apache-2.0 | `libcurl-4.dll`, `libssh2-1.dll`, `libngtcp2_crypto_ossl-0.dll` |
| `libssl-3-x64.dll` | OpenSSL | MSYS2 同梱版 (`3.x`) | Apache-2.0 | `libcurl-4.dll`, `libngtcp2_crypto_ossl-0.dll` |
| `libssh2-1.dll` | libssh2 | MSYS2 同梱版 (`1.11.x`) | BSD-3-Clause | `libcurl-4.dll` |
| `libnghttp2-14.dll` | nghttp2 | MSYS2 同梱版 | MIT | `libcurl-4.dll` |
| `libnghttp3-9.dll` | nghttp3 | MSYS2 同梱版 | MIT | `libcurl-4.dll` |
| `libngtcp2-16.dll` | ngtcp2 | MSYS2 同梱版 | MIT | `libcurl-4.dll` |
| `libngtcp2_crypto_ossl-0.dll` | ngtcp2 (crypto_ossl) | MSYS2 同梱版 | MIT | `libcurl-4.dll` |
| `libpsl-5.dll` | libpsl | MSYS2 同梱版 | MIT（本体） / MPL-2.0（内蔵 Public Suffix List `public_suffix_list.dat`） | `libcurl-4.dll` |
| `libidn2-0.dll` | libidn2 | MSYS2 同梱版 | LGPL-3.0-or-later（`LGPL-3.0-or-later / GPL-2.0-or-later` より選択） | `libcurl-4.dll`, `libpsl-5.dll` |
| `libunistring-5.dll` | libunistring | MSYS2 同梱版 | LGPL-3.0-or-later（`LGPL-3.0-or-later / GPL-2.0-or-later` より選択） | `libidn2-0.dll`, `libpsl-5.dll` |
| `libiconv-2.dll` | GNU libiconv | MSYS2 同梱版 | LGPL-2.1-or-later | `libidn2-0.dll`, `libunistring-5.dll`, `libintl-8.dll` |
| `libintl-8.dll` | GNU gettext (libintl) | MSYS2 同梱版 | LGPL-2.1-or-later | `libidn2-0.dll` |
| `libz-1.dll` | zlib | MSYS2 同梱版 | zlib License | `libcurl-4.dll` |
| `libzstd.dll` | zstd | MSYS2 同梱版 | BSD-3-Clause（`BSD-3-Clause / GPL-2.0-only` より選択） | `libcurl-4.dll` |
| `libbrotlicommon.dll` | Brotli | MSYS2 同梱版 | MIT | `libbrotlidec.dll` |
| `libbrotlidec.dll` | Brotli | MSYS2 同梱版 | MIT | `libcurl-4.dll` |
| `libstdc++-6.dll` | GCC ランタイム (libstdc++) | MSYS2 MinGW-w64 GCC | GPL-3.0-or-later with GCC Runtime Library Exception (v3.1) | `logdecoder2.exe`, `plugins/*.dll`, `wx*.dll` |
| `libgcc_s_seh-1.dll` | GCC ランタイム (libgcc) | MSYS2 MinGW-w64 GCC | GPL-3.0-or-later with GCC Runtime Library Exception (v3.1) | 同上 |
| `libwinpthread-1.dll` | MinGW-w64 winpthreads | MSYS2 MinGW-w64 | MIT（一部 BSD-3-Clause） | `logdecoder2.exe`, `plugins/*.dll`, `libstdc++-6.dll` |

> **補足（MinGW-w64 CRT）**: 実行ファイルおよび DLL へ静的リンクされる MinGW-w64 ランタイム（CRT / ヘッダ等）には Zope Public License (ZPL) 2.1（および一部 Public Domain）が適用されます。

#### C. ヘッダオンリー C++ ライブラリ

| ライブラリ | バージョン（裏取り値） | ライセンス | リンク形態 | 根拠パス |
| :--- | :--- | :--- | :--- | :--- |
| **Eigen** (Eigen3) | `3.4.0` | MPL-2.0（`-DEIGEN_MPL2_ONLY` 適用済み） | ヘッダオンリー | `lib/mingw/include/eigen3/Eigen/src/Core/util/Macros.h` |
| **nlohmann/json** | `3.11.3` | MIT | ヘッダオンリー | `lib/mingw/include/nlohmann/json.hpp` |

#### D. 同梱パケット構造定義ファイル (`definitions/*.jsonc`)

- **同梱対象**: `ubx.jsonc`, `custom.jsonc`, `nov.jsonc`, `sbf.jsonc`, `sbp.jsonc`, `unicore.jsonc`, `w2r.jsonc`, `rtcm3.jsonc`（すべて自社作成定義）

---

## 3. ライセンス義務と対応状況チェックリスト

| ライセンス種別 | 対象コンポーネント | 主な義務 | 対応状況 |
| :--- | :--- | :--- | :--- |
| **MIT / BSD / zlib / curl / libpng / ZPL-2.1** | `nlohmann/json`, `libcurl`, `libssh2`, `nghttp2/3`, `ngtcp2`, `libpsl`(本体), `zlib`, `zstd`, `Brotli`, `winpthreads`, `MinGW-w64 CRT`, `wxWidgets`内蔵(`libpng`/`zlib`/`PCRE2`) | 著作権表示およびライセンス本文の同梱 | **対応済み**: `THIRD_PARTY_NOTICES.md`＋`licenses/` フォルダをインストーラに同梱 |
| **Apache-2.0** | `OpenSSL` (`libcrypto-3-x64.dll`, `libssl-3-x64.dll`) | ライセンス本文同梱・`NOTICE` 保持・改変時明記（未改変 DLL 使用） | **対応済み**: `licenses/msys2/openssl/` にライセンス本文同梱 |
| **MPL-2.0** | `Eigen` (`3.4.0`), `libpsl` 内蔵 Public Suffix List | ソースコード入手先通知・ライセンス本文同梱（未改変利用） | **対応済み**: `THIRD_PARTY_NOTICES.md` に入手先 URL 記載、`licenses/MPL-2.0.txt` 同梱 |
| **wxWindows Library Licence v3.1** | `wxWidgets` (`3.2.10`) | 独自バイナリ配布許可。ライセンス本文同梱 | **対応済み**: `licenses/wxWidgets_licence.txt` および `licenses/LGPL-2.0.txt` 同梱 |
| **LGPL-2.1-or-later / LGPL-3.0-or-later** | `libiconv-2.dll`, `libintl-8.dll`, `libidn2-0.dll`, `libunistring-5.dll` | 動的リンク維持（ユーザーによる DLL 差し替え可能）、ライセンス本文（LGPL-3.0 は GPL-3.0 本文含む）同梱、対応ソース入手先案内 | **対応済み**: 動的リンク維持、`licenses/msys2/` に全本文同梱、`THIRD_PARTY_NOTICES.md` に対応ソース案内を記載 |
| **GPL-3.0-or-later + GCC Runtime Library Exception v3.1** | `libstdc++-6.dll`, `libgcc_s_seh-1.dll` | 自社アプリは非 GPL 化。DLL 同梱に伴い GPL-3.0 本文・例外条文・対応ソース案内が必要 | **対応済み**: `licenses/msys2/libstdc++/`・`libgcc/` に `COPYING3` / `COPYING.RUNTIME` 同梱、`THIRD_PARTY_NOTICES.md` に対応ソース案内を記載 |

---

## 4. Linux 版ビルドとの差異

Linux 版（Ubuntu / Debian 等）では、`wxWidgets`, `libcurl`, `libstdc++`, `libgcc_s`, `glibc` 等の共有ライブラリをシステムパッケージへ動的リンクするため、Windows 版で同梱している MSYS2 / MinGW-w64 由来 DLL 群の同梱は不要です。ヘッダオンリーの `Eigen` (MPL-2.0) および `nlohmann/json` (MIT) のライセンス表示のみが必須となります。
