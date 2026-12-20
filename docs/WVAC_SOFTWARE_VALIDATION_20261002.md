# WVAC software作業結果 — 2026-10-02 JST

判定: **SOURCE CANDIDATE / C# VALIDATION BLOCKED / FIRST SOUND NOT_PROVEN**。
実機の合格、Gate S0/S1の新しい合格、production readinessを宣言しない。

## 基準と差分

- private canonical repository: `fukamin-lab/windows-virtual-audio-cable`。
- 開始時`main`、local/remote HEAD: `7cca3da6f685c7d3b577334082ca160f8e70a78e`。
- 作業branch: `codex/wvac-first-sound-pass-invariants`。本記録時のHEADも開始時と同じ。commit/pushなし。
- 開始時の既存差分は`AGENTS.md`のv2案内更新だけ。変更せず、Git blob
  `a4c4edf6880b7160a65af4506a28a3f89e193ce3`を保持。
- driver、shared core、導入package、本人確認gateは変更していない。
  `FirstSoundOwnerApprovalProductionV1.IsReady=false`、`L0ProductionComposition.IsEnabled=false`を維持。
- source候補は`FirstSoundProcessPort.cs`、対応selftests、2つのNode test、native runner、V4の短い追記。

## 実装の改善前後

旧consumerはelapsedの有限・非負とframes非負だけを確認していた。既存PASS fixtureも全stepが1秒／1frameで、
producerの10秒／300秒、48 kHzの処理済みframe数と一致していなかった。これはsourceで確認した欠陥であり、
C#による修正前の実行再現はTempアクセス拒否のため未実行である。

候補はPASSに次を要求する。

| step | 必要な証拠 |
| --- | --- |
| role_bind、open_shared_* | frames=0 |
| short_* | frames=480,000、両clock>=10秒、差<=1秒 |
| five_minute_simultaneous | frames=14,400,000、両clock>=300秒、差<=1秒 |
| stop_residual | 直前の合格した5分stepとframes一致。自身のclockに300秒は要求しない |

simultaneousのframe数は各active Cableの最低値で、合計値ではない。
全stepでnumeric JSON typeを確認し、null／文字列／boolean等は固定EvidenceGateFailedへ閉じる。
FAILの0／partial frameと短いclockは保持する。前段のPASSは最終結果がFAILでも検証する。

selftestはproducer-shapedなfixtureへ修正し、44拒否、12境界PASS、15型拒否、16partial FAILの87入力を追加した。
独立reviewで挙がった追加検証余地を受け、負数、`1e400`、NaN/Infinity、Int64範囲外、fractional framesを
raw wireへ注入する19入力も追加した。**計106入力は未実行であり、PASS件数へ加算しない。**
C#実行後に候補を確定する。

参照transportには独立FIFO oracleとのA/B state比較を追加した。7 capacity、40 seed、各300操作で、
overflow、underrun、reset、copy protectionを含む280シナリオ／84,000操作を検査する。
別の3ケースは48 kHz、16-bit、stereoの10秒分（480,000 frame）の既知PCMをA単独、B単独、同時に分割供給し、
byte完全一致、非送信Cableの無音、drop 0、reset後無音を検査する。実時間10秒やWASAPI通音の試験ではない。

native runnerは長い継承PATHのままvcvarsを呼んでcmdの入力上限に達していた。
子process用PATHをWindowsのtool directoryへ限定し、finallyで元へ戻す候補を追加した。
変更後はcompiler起動まで進んだが、D8018（linkerへ渡す応答fileを作れない）で停止し、native 3件の合格は未証明。
Temp制約との関連は推定であり、D8018出力だけでは拒否された具体的pathを確認できていない。
[Microsoftのcmd入力上限の説明](https://learn.microsoft.com/en-us/troubleshoot/windows-client/shell-experience/command-line-string-limitation)を参照。

## 実際に実行した検証

環境は非管理者のsandbox account、Node `22.14.0`、.NET SDK `10.0.401`。

| command／確認 | 結果 |
| --- | --- |
| `node --test tests/wvac-first-sound-contract.test.mjs`（変更前） | 8 PASS |
| 同command（変更後） | 9 PASS。追加1件はproducer/consumerの定数整合性を検査するstatic contract |
| `node --test tests/cable-bank.test.mjs tests/wvac-first-sound-contract.test.mjs` | 22 PASS、FAIL/SKIP 0 |
| `npm run test:core`（参照test追加前） | 184件、179 PASS、5 FAIL、SKIP 0 |
| `node --test tests/*.test.mjs`（最終差分、ログ保存run） | 189件、184 PASS、5 FAIL、SKIP 0。exit 1 |
| `npm run test:native`（変更前） | cmd入力長／構文error、最初のcompiler起動前に停止 |
| 同command（変更後） | compiler起動、D8018で停止。native 3件のPASSなし |
| PowerShell `Parser.ParseFile`でnative runnerを確認 | parse error 0 |
| `dotnet build tests/live/Wvac.ProofOperator/Wvac.ProofOperator.csproj --configuration Release --no-restore` | MSB1025、MSBuild TempへのUnauthorizedAccessException。C# compile未完了 |
| 証明書自動生成／telemetry抑止を付けた同buildの`require_escalated` | 自動承認審査による実行前拒否 |
| `git diff --check` | PASS |

coreの5 FAILは次の既存fixtureで、すべてOS Tempの`mkdtemp`がEPERMだった。

- artifact bindingのexact set／drift／extra検査。
- checkout改行と独立したGit-object policy。
- alias／mode／LFS pointer拒否。
- external canonical provenance recordのatomic publish。
- Windows PowerShellからbounded runnerへのJSON stdin。

Tempを別pathへ向けたり、権限を変えたり、FAILをSKIPへ変えたりしていない。
必要なfull core／native／C#合格が揃っていないため、差分全体を検証済みと扱わない。

## 独立reviewと保存物

同executorの別エージェントによるread-only reviewを実施し、producerとの契約、PASS/FAILの境界、
異常数値の拒否構造、stop-residual、native runnerのPATH復元を確認した。確定した欠陥・回帰findingはなし。
追加19入力も再review済みで、修正必須findingはなし。C# compileや数値変換の実行成功は静的reviewで代替しない。
別エージェントは対象Node 22件のPASSとPowerShell parse error 0も独立に確認した。

- consumer review対象blob: `3104ca43f228226a272032fb8e296528dc6e8a6a`。
- 最終selftest review対象blob: `48d7c58bc253e364c9b8fa731209d0f32f7c549f`。
- 最終ログ保存run: 2026-10-01 17:38 UTC（2026-10-02 02:38 JST）。
- 保存先: `out/software-validation/20261002/`。
- `wvac-software-candidate.patch`はこの報告書を含む7 pathだけを対象とし、本人の`AGENTS.md`差分を除く。
  Gitの開始SHAから取り出したファイルでforward apply check、現在差分でreverse apply checkを行う。
- Nodeログではlocal絶対pathを置換する。秘密、証明書・鍵、raw endpoint ID、生成binary、signed packageを同梱しない。
- blocked buildの記録は既実行結果の要約であり、raw logや新たな再実行結果と偽らない。

## 安全境界と残件

初回.NET buildのwelcome出力にHTTPS開発証明書のインストール表示があった。
続くread-only確認では、そのsandbox accountのCurrentUser storeにHTTPS開発証明書は0件、
直近作成も0件だった。welcome出力だけで作成成功と断定しない。削除やstore変更は実行していない。
今後の.NET起動はprocess環境で`DOTNET_GENERATE_ASPNET_CERTIFICATE=false`、
`DOTNET_CLI_TELEMETRY_OPTOUT=1`、`DOTNET_SKIP_FIRST_TIME_EXPERIENCE=1`を明示する。

driver/device/certificateの明示操作、service/registry/BCD/TESTSIGNING/Secure Boot/BitLocker/HVCI変更、
audio routing／default変更、reboot、公開、push、merge、ChappyJoin操作は実行していない。
現在の実機baseline、残留鍵の解決、実PCM、5分、rollbackは新たに証明していない。

自動承認審査は、build自体は許可範囲だがsandbox拒否後の別権限実行が
「管理者や新規権限が要れば止める」という本人指示と競合すると判断した。
審査を迂回せず、通常ユーザー環境でのsource-only build／selftest実行について本人の判断を待つ。

次はlocal差分と既存AGENTSを確認し、承認された実行環境で対象C# Release build/selftest、
`npm run test:core`、`npm run test:native`、必要なC#/S2 suiteを閉じる。source変更時は独立reviewも更新する。
source-only試験の承認は実driver導入、本人確認gateの解除、署名probeや実機First Soundの承認に拡張しない。
その後、V4の未完の本人承認方式／実connectionをOwnerの方式選択に従って扱う。
実機試験はfresh artifactとsecurity/audio baseline、回復可能性、現在のrecovery access確認を含む別のexact scope後だけ行う。
