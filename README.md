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
- kernel用Cable transportとSysVAD製品fork: WDKでcompile・link確認済み
- 実行可能なtransport semantic reference tests: 実装済み
- 同じportable C++ coreを使うnative test: Visual C++ x64でbuild・実行済み
- 4 endpoint table、既定device化を禁止するINF、x64 build定義: source実装済み
- WDK 10.0.26100.6584での診断用x64 build: Debug／Releaseともwarning 0
- Spectre対策を有効にした最終x64 build: 必要なMSVC library未導入のため未確認
- driver install、署名、HVCI、実音声: 未確認

現時点の成果物は署名・install・実機loadを行っていません。診断用buildはSpectre対策を一時的に無効化したため、install候補にはしません。mockやbuild成功だけを実音声成立の証拠にはしません。

## Transport規約

- format: 48,000 Hz / signed 16-bit / 2 channels / 4 bytes per frame
- per-cable capacity: 250 ms = 48,000 bytes
- overflow: 最古の完全frameから破棄し、最新音声を保持
- underrun: 不足分をzero-fill
- reset: bufferをzero-fillし、offset/availableを0へ戻し、generationを更新
- copy protection: bufferを即時消去し、Playback書込みを拒否、Recordingは無音
- lifecycle: active read/writeがない状態だけでinitialize/destroyする
- DISPATCH_LEVELで呼ぶ場合、read/write元のbufferはnonpagedかつresidentでなければならない
- miniport統合では、streamがminiportとadapterを参照保持し、timer/DPC停止後に参照を解放する。PnP stop/removeでは先にtransportを利用不能化し、最後のadapter解放時に破棄する

## ローカル検証

Node.js 22または24 LTSとVisual C++ x64 Build Toolsで実行します。

```powershell
npm test
```

このtestはtransport契約、A/B分離、provenance境界に加え、`tests/native/cable_ring_core_test.cpp`をx64 native codeとしてbuild・実行します。native testはkernel wrapperと同じ`shared/CableRingCore.h`を使いますが、WDK buildや実音声の代替ではありません。

Gitのwhitespace検査は新規の製品sourceへ適用します。byte単位で固定するMS-PL本文とSysVAD raw blob、および上流との差分を読みやすく保つSysVAD由来のproduct forkだけは、`.gitattributes`の固定pathで行末空白検査から除外します。新規Cable table、transport、INF、testは例外に含めません。raw snapshotはSHA-256検査でも保護します。

## Buildと実機検証のgate

対象toolchainは、Visual Studio 2022用WDK 10.0.26100.6584です。`packages.config`と`Directory.Build.props`でWDK／SDKの3 packageを同じ版へ固定し、復元したNuGet packageのMicrosoft署名とNuGet.org連署を検証しています。生成物の署名は既定で`Off`です。driver install、test signing、HVCI設定変更、再起動は別の明示確認後に実施します。

`third_party/sysvad`はbyte単位で固定した上流raw snapshotです。`driver/sysvad`はそこから派生した製品forkで、sampleのSaveData、tone generator、APO、sidebandを含めず、4 endpointとCable transportだけへ接続します。製品forkの変更履歴はGit commitで保持し、raw snapshotのhash正本とは混同しません。

現在端末では、Microsoftカタログでhash固定されたWDK用MSBuild統合fileをproject内の無視対象領域へ展開し、OSやVisual Studio本体を変更せず診断用buildを行いました。Debug／Releaseともcompile、link、INF stamping、catalog生成がwarning 0で成功し、生成した`.sys`はAMD64、INFは`InfVerif /u`と`InfVerif /w`、packageは`Inf2Cat /os:10_25H2_X64 /uselocaltime`を通過しました。

ただし現在端末には、公式のVisual Studio WDK Build Tools componentとMSVC v14.44 x64/x86 Spectre-mitigated librariesがありません。診断時だけ`Driver_SpectreMitigation=false`を指定しています。これらを公式に追加し、overrideなしでDebug／Releaseを再buildするまでは、製品用build gateを通過したとは扱いません。

## License

このProjectはMS-PLです。SysVADを取り込む場合のexact provenanceは[third_party/sysvad-provenance.json](third_party/sysvad-provenance.json)と[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)で管理します。
