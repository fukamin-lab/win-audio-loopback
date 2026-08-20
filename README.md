# Windows Virtual Audio Cable

Windows 11 x64向けの、汎用・独立2系統のOSS Virtual Audio Cableです。

## 提供する経路

| 入力側 | 出力側 | 内部状態 |
|---|---|---|
| `Virtual Cable A Playback` | `Virtual Cable A Recording` | Cable A専用 |
| `Virtual Cable B Playback` | `Virtual Cable B Recording` | Cable B専用 |

Playback endpointへ書かれた48 kHz / 16-bit / stereo PCMを、同じCableのRecording endpointから読み出す設計です。A/Bはbuffer、spin lock、position、generation、counterを共有しません。

## 現在の状態

- Project登録、license、exact upstream pin、27-file SysVAD allowlist import: 完了
- kernel用Cable transport: source実装あり、WDK未導入のため未build
- 実行可能なtransport semantic reference tests: 実装済み
- 同じportable C++ coreを使うnative test: Visual C++ x64でbuild・実行済み
- SysVADの製品patch、INF、4 endpoint、x64 build: 未完了
- driver install、署名、HVCI、実音声: 未確認

現時点の成果物はinstall可能なdriverではありません。mockやsourceだけを実音声成立の証拠にはしません。

## Transport規約

- format: 48,000 Hz / signed 16-bit / 2 channels / 4 bytes per frame
- per-cable capacity: 250 ms = 48,000 bytes
- overflow: 最古の完全frameから破棄し、最新音声を保持
- underrun: 不足分をzero-fill
- reset: bufferをzero-fillし、offset/availableを0へ戻し、generationを更新
- copy protection: bufferを即時消去し、Playback書込みを拒否、Recordingは無音
- lifecycle: active read/writeがない状態だけでinitialize/destroyする
- DISPATCH_LEVELで呼ぶ場合、read/write元のbufferはnonpagedかつresidentでなければならない
- miniport統合では、PnP stop/removeとstream callbackをrundownで排他してからtransportを破棄する

## ローカル検証

Node.js 22または24 LTSとVisual C++ x64 Build Toolsで実行します。

```powershell
npm test
```

このtestはtransport契約、A/B分離、provenance境界に加え、`tests/native/cable_ring_core_test.cpp`をx64 native codeとしてbuild・実行します。native testはkernel wrapperと同じ`shared/CableRingCore.h`を使いますが、WDK buildや実音声の代替ではありません。

Gitのwhitespace検査は製品sourceへ適用します。byte単位で固定するMS-PL本文とSysVAD raw blobだけは整形せず、`.gitattributes`の限定例外とSHA-256検査で保護します。

## Buildと実機検証のgate

予定toolchainはMicrosoft WDK 28000系列です。Enterprise WDKの利用はlicense受諾を伴うため、本人の明示確認前にはdownload・利用しません。driver install、test signing、HVCI設定変更、再起動も別の明示確認後に実施します。

## License

このProjectはMS-PLです。SysVADを取り込む場合のexact provenanceは[third_party/sysvad-provenance.json](third_party/sysvad-provenance.json)と[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)で管理します。
