# 外部（プライベート）デコーダ拡張ガイド

本書は、`w2rLogDecoder Gen2`（OSS コア）に対して、独自プロトコルのストリームデコーダおよびパケット定義（`.jsonc`）を **OSS リポジトリを一切変更せず** ビルド時に追加する手順と実装仕様を説明します。

---

## 1. 推奨リポジトリ構成

非公開（クローズドソース）のデコーダや定義ファイルを管理する場合、**Private リポジトリ側が OSS リポジトリを `git submodule` として参照する構成**を推奨します。

```text
my_private_repo/                     ← 非公開リポジトリ
├── oss/                             ← w2rLogDecoder Gen2 (OSS) を submodule として配置
│   └── src/
├── decoders/
│   ├── myproto.h                    ← 独自ストリームデコーダ実装
│   └── privateDecoders.cpp          ← registerExtraDecoders() 実装
├── definitions/
│   └── myproto.jsonc                ← 独自パケット定義 (JSONC)
├── build_private_mingw.sh           ← Windows (MinGW-w64) ビルドスクリプト
└── build_private_linux.sh           ← Linux ビルドスクリプト
```

この構成により、OSS リポジトリ側には非公開プロトコル名・ヘッダ・定義ファイル・`.gitmodules` の痕跡を一切残さずに運用できます。

---

## 2. 拡張の仕組み（ビルド時差し替えフック）

OSS コアの `src/core/decoders/decoderRegistry.h` では、起動時に 1 度だけ呼ばれる拡張フック関数を宣言しています。

```cpp
// src/core/decoders/decoderRegistry.h
void registerExtraDecoders(decoderRegistry& registry);
```

- **OSS 通常ビルド**: `src/core/decoders/extraDecoders.cpp`（空実装）がコンパイル・リンクされます。
- **拡張ビルド**: `src/Makefile` に以下の変数を渡すことで、`extraDecoders.cpp` を外部ソースへ差し替え、追加のインクルードパスと定義フォルダを統合します。

| Makefile 変数 | 既定値（OSS） | 拡張ビルドでの指定例 |
| :--- | :--- | :--- |
| `EXTRA_DECODER_SRC` | `core/decoders/extraDecoders.cpp` | `/path/to/private/decoders/privateDecoders.cpp` |
| `EXTRA_DECODER_INC` | （空） | `-I/path/to/private/decoders -I/path/to/oss/src/core/decoders` |
| `EXTRA_DEF_DIRS` | （空） | `/path/to/private/definitions`（スペース区切りで複数指定可） |

`Add Log Files` ダイアログの `Enabled Stream Decoders` チェックボックス、`mpx` マルチプレクサ、`logDecoder` のパケット識別処理はすべて `decoderRegistry` から動的に構築されるため、**フック関数で登録するだけで GUI・デコード・プロジェクト保存まで自動連携**されます。

---

## 3. ストリームデコーダクラスの実装要件

独自デコーダクラスは、以下の 5 つのメソッドを実装すれば `streamDecoderAdapter<T>` でそのまま `streamDecoderBase` へ適合できます（または `streamDecoderBase` を直接継承しても構いません）。

```cpp
class myDecoder
{
public:
    // 1 バイトずつ入力するステートマシン
    // 戻り値:
    //   1  : 1 パケットの受信・チェックサム検証が完了
    //   0  : 受信継続中（または同期待ち）
    //  < 0 : フレーム/チェックサムエラー。-ret バイト分ストリームを巻き戻して再探索
    int receive(uint8_t x);

    // 確定した生パケットの先頭ポインタ（receive() == 1 の直後に有効）
    const uint8_t* raw() const;

    // 確定した生パケットの総バイト長（ヘッダ・ペイロード・チェックサム含む）
    uint16_t length() const;

    // 現在受信途中のバイト数（0 なら同期待ち状態）
    int count() const;

    // 内部状態を同期待ちへリセット
    void reset();
};
```

### OSS 側の既存ユーティリティの流用
`EXTRA_DECODER_INC` に `-I<oss>/src/core/decoders` を含めることで、OSS 側の以下をそのまま `#include` できます：
- `crc16.h` / `crc32.h`: CRC-16 / CRC-32 計算
- `ubx.h`: UBX フレーミング（2 バイト同期 + 2 バイト Class/ID + 2 バイト長 + ペイロード + Fletcher-8）の基底クラス。`isFirst()` / `isSecond()` をオーバーライドするだけで UBX 互換の独自同期バイトプロトコルを数行で実装できます。

---

## 4. `decoderDescriptor` のフィールド仕様

`registerExtraDecoders()` 内で `decoderDescriptor` を構築し、`registry.registerDecoder(std::move(d))` を呼び出します。

| フィールド | 型 | 説明 |
| :--- | :--- | :--- |
| `maskBit` | `uint32_t` | デコーダ識別用の 1 ビットマスク。**ビット `0..4` は OSS 組み込み予約済み**（`0:UBX`, `1:NOV`, `2:SBF`, `3:UNICORE`, `4:SBP`）。拡張デコーダには **`(1u << 5)` ～ `(1u << 31)`** を重複しないように割り当ててください。 |
| `id` | `std::string` | 内部識別子（例: `"MYPROTO"`）。既存と同じ `id` または `maskBit` で登録すると上書きされます。 |
| `displayLabel` | `std::string` | `Add Log Files` ダイアログのチェックボックスに表示されるラベル。 |
| `defaultEnabled` | `bool` | 既定の ON/OFF 状態。誤検出リスクがあるプロトコルは `false` を推奨。 |
| `showInDialog` | `bool` | `true` なら `Add Log Files` ダイアログにチェックボックスを表示。`false` かつ `defaultEnabled = true` にすると、UI に表示せず裏で常時有効なデコーダとして動作します。 |
| `exclusiveOnFirstMatch` | `bool` | `true` にすると、このデコーダがファイル内で最初に 1 パケット確定した時点で他のデコーダを停止し、以降はこのデコーダ単独で処理します（独自コンテナ形式向け）。 |
| `factory` | `std::function<std::unique_ptr<streamDecoderBase>()>` | デコーダインスタンスを生成するファクトリ関数。通常は `[](){ return std::make_unique<streamDecoderAdapter<T>>(); }`。 |
| `acceptFileHeader` | `std::function<bool(const uint8_t* head, size_t size)>` | 省略可。設定すると、ファイルデコード開始前にファイル先頭バイト列が渡され、`false` を返した場合はそのファイルに限りこのデコーダが自動 OFF になります。 |
| `extractIdentity` | `std::function<void(const uint8_t* raw, uint16_t len, std::string& proto, int& devId, int& classId, int& pktId)>` | 確定パケットから `(protocol, devId, classId, packetId)` を抽出します。返した `(protocol, classId, packetId)` が JSONC 定義の `"protocol"`, `"classId"`, `"packetId"` と照合されます。 |

---

## 5. 実装サンプル (`privateDecoders.cpp`)

以下は、3 つの代表的なパターン（①通常の独自プロトコル、②ヘッダ判定＋排他モード付きコンテナ、③UBX 互換・ダイアログ非表示プロトコル）を登録する例です。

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

// パターン③: UBX 互換フレーミング (同期バイト 'X','Y')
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
    // ① 通常の独自バイナリプロトコル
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

    // ② 先頭マジックバイト判定 + 排他モード付きコンテナ形式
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

    // ③ UBX 互換プロトコル（ダイアログ非表示で常時有効）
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

## 6. JSONC パケット定義の追加

1. `definitions/` ディレクトリに `<protocol>.jsonc` を作成します。フォーマットの詳細仕様は [packet_definition_jsonc_spec.md](packet_definition_jsonc_spec.md) を参照してください。
2. JSONC 内の `"protocol"`, `"classId"`, `"packetId"` が、`extractIdentity` で返す `outProtocol`, `outClassId`, `outPacketId` と一致するように記述します。
3. 既存の OSS プロトコル（例: `UBX`）に非公開メッセージだけを追加したい場合は、デコーダコードを追加する必要はなく、`definitions/` に別ファイル（例: `ubx_custom.jsonc`）を置くだけで自動的にマージされます。

---

## 7. ビルド手順と運用上の注意点

### ビルドスクリプト例（Windows MSYS2 MinGW-w64）

```bash
#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OSS_SRC="${OSS_SRC:-${SCRIPT_DIR}/oss/src}"

cd "${OSS_SRC}"
# OSS 版と拡張版を切り替える際は、必ず extraDecoders.o を削除してからビルドする
rm -f obj_mingw/core/decoders/extraDecoders.o

make -j4 -C gui
make -j4 all plugins deploy \
    EXTRA_DECODER_SRC="${SCRIPT_DIR}/decoders/privateDecoders.cpp" \
    EXTRA_DECODER_INC="-I${SCRIPT_DIR}/decoders -I${OSS_SRC}/core/decoders" \
    EXTRA_DEF_DIRS="${SCRIPT_DIR}/definitions"
```

### ビルドスクリプト例（Linux）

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

### 運用上の注意点
- **`extraDecoders.o` の削除**: `make` は同じ出力ファイル `obj(_mingw)/core/decoders/extraDecoders.o` を使うため、OSS ビルドと拡張ビルドを切り替える際は事前に `extraDecoders.o` を削除してください。
- **`dist/definitions/` の自動クリーン**: `make deploy` は毎回 `dist/definitions/` を削除してから OSS 定義と `EXTRA_DEF_DIRS` をコピーするため、ビルド切替時に古い定義ファイルが残ることはありません。
- **インストーラ生成**: `make deploy` で `dist/definitions/` に配置された `.jsonc` がそのままインストーラ（NSIS / `.deb`）へ収録されます。OSS 配布用インストーラを作成する際は、必ず `EXTRA_*` を指定しない純粋な OSS ビルドから `make installer` を実行してください。
- **ユーザーローカル定義との併用**: ビルド時に同梱せず、実行時に `<Documents>/w2rlogdecoder/definitions/` へ `.jsonc` ファイルを配置することでも、同名ファイルの上書きや新規パケット定義の追加が可能です（バイナリフレーミングの追加が不要な場合）。
