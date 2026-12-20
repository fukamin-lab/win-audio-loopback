# WVAC実機確認 — ふかみんへの依頼（準備待ち）

2026-10-02作成。本人がこのCodexタスクで判断・結果を返せるようにした依頼書。
**今は実機試験を始める段階ではない。** この文書の作成やチェック欄への回答は、driver導入、証明書・鍵操作、設定変更、production gate有効化、権限昇格、ビルド再試行の実行承認にしない。

## 現在の状態

- 対象はprivate `fukamin-lab/windows-virtual-audio-cable`。作業場所は`C:\dev\fukamin\development\windows-virtual-audio-cable`。
- branchは`codex/wvac-first-sound-pass-invariants`。local HEADとlive remote `main`は`7cca3da6f685c7d3b577334082ca160f8e70a78e`。既存worktreeはdirtyで、本人の`AGENTS.md`変更とソフト検証候補を保護している。
- [ソフト検証記録](WVAC_SOFTWARE_VALIDATION_20261002.md)の候補7 pathは未コミット。対象Nodeは22/22 PASS、全体は189件中184 PASS・5件Temp EPERM。C#追加106入力は未実行、Release buildはTempアクセス拒否、nativeもD8018で未完了。独立reviewで確定した重大findingはないが、実行検証の代わりにはならない。
- `First Sound NOT_PROVEN`。`FirstSoundOwnerApprovalProductionV1.IsReady=false`、`L0ProductionComposition.IsEnabled=false`。本人承認方式と実connectionへの接続も未完成。
- 既存資料では残存試験鍵1個の回収が未実行。[既存の回収依頼・停止条件](WVAC_SIGNER_RESIDUAL_RECOVERY.md)を参照し、ここに削除手順を複製しない。今回、実機のsecurity/audio baselineや残留の現在値は確認していない。

## 今本人に必要な判断

1. **通常ユーザー環境で、Codexにソース限定のbuild/selftestを進めさせるか。** 親タスクの質問は未回答。推奨はソフト検証を先に閉じること。本人に手動buildをお願いする趣旨ではない。対象はC# Release build/selftest、core、native、必要なC#/S2 suite。証明書自動生成を抑止し、driver・実audio・security設定を操作しない。管理者・新規権限が必要になったら停止する。別権限retryは過去の自動承認審査で実行前拒否されており、Temp変更や別経路で迂回しない。
2. **First Soundの本人確認をどう扱うか。** 現行仕様の第一候補は本人立会いの限定試験。ただし、従来の機械的な本人確認・改変防止を運用上の確認へ置き換える保護差がある。Codexが操作内容、本人負担、復旧手順と保護差を具体化してから、立会い方式／従来保護を維持する方式／保留を選ぶ。選択だけで既存A1/L0を有効にしない。
3. **残存試験鍵の回収は別のexact scopeで判断する。** 削除は取り消せないため、既存回収依頼の対象・照合・riskを確認してから扱う。新規署名probeやTPM操作は再開しない。

本人の操作が必要になるのは、実機・security変更の承認、現在のBitLocker回復手段へのアクセス確認、採用方式に応じたWindows確認画面への対応、復元後の普段の音の確認がCodexのソフト試験だけでは成立しないため。

## ソフト検証が済んだ後にお願いする実機確認

**開始前にCodexが揃えるもの**

- [ ] 必要なcore/native/C#/S2検証、source修正時の独立review、current-source WDK x64 Releaseとpackage検査を完了する。既存の旧binary/PASSで代用しない。
- [ ] 本人が選んだ承認方式、安全な実connection、再起動を跨ぐ記録・中断・復旧手順を実装・検証する。候補を監査済みprivate checkpointに固定し、対象source/artifactを明示する。
- [ ] 残留問題とpending rebootを解決・確認し、直前のsecurity/audio baselineを安定した2標本で確認する。Secure Boot、BitLocker、configured/runtime TESTSIGNING、HVCI/KMCI、既定6 audio roleと通常endpointの音量/muteを含める。本人はその時点で使えるBitLocker回復手段にアクセスできることだけを確認し、回復キー自体はチャットへ貼らない。
- [ ] 対象package、最大1 install、必要な証明書/security/再起動/対象WVAC音量操作、通音、rollback、完全復元をまとめたexact scopeを提示し、本人の別承認を得る。通常・既定audioを変えない。全前提が揃うまで実行用packetや実行コマンドを渡さない。

**準備完了と別承認の後、本人が立ち会うチェックリスト**

対象は`Virtual Cable A Playback → A Recording`と`Virtual Cable B Playback → B Recording`の4 role。表示名だけで選ばず、Codexがpackage帰属・flow・Active状態・強いrole属性で一意に確認する。48 kHz/16-bit/stereoのA/Bで異なる固定試験PCMを使い、対応するRecordingの測定結果を期待する。普段のスピーカーへの追加routingや、耳で聴くだけの合格判定は求めない。

| 順番 | 確認内容と期待結果 | 本人の記入 |
| --- | --- | --- |
| 1 | 4 roleが一意。A shared open/close、B shared open/closeを各1回。曖昧なら音声を開かず停止 | 未実行 |
| 2 | A単独10秒。A Recordingに試験PCMが届き、Bは無音 | 未実行 |
| 3 | B単独10秒。B Recordingに試験PCMが届き、Aは無音 | 未実行 |
| 4 | A/B同時10秒。各対応PCMが届き、混線・self-loop・feedback・継続増幅がない | 未実行 |
| 5 | 同じA/B同時を実時間5分。途切れや異常なく完走 | 未実行 |
| 6 | 停止後のbounded captureで残音がない | 未実行 |
| 7 | 同じ実行taskが対象限定rollbackとsecurity/audio復元を完了。既定6 role、通常音量/mute、inventoryがbaselineと一致し、本人が普段の再生・録音を確認 | 未実行 |

Codexの証拠確認は、10秒各stepが480,000 frame、5分が14,400,000 frame（同時は各active Cableの最低値で、合計ではない）、両clockがそれぞれ10秒/300秒以上・差1秒以内。停止残音stepは直前5分stepとframe数一致を要求し、自身のclockに300秒は要求しない。失敗時のpartial値は失敗のまま保存する。

最初のFAIL、混線・ハウリング、普段の音への影響、想定外のWindows画面が出たら、本人は中断を伝え、画面はキャンセルする。残り試験、自動retry、再installは行わず、同じtaskが承認済み範囲で停止・記録・復元する。復旧できなければ結果不明と残件を保持し、本人へ報告する。5分通音だけで完成とはせず、復元まで揃って初めて`FUNCTIONAL_ALPHA_PASS`を判定する。通常運用・公開配布・Zoom等への接続は別gate。

## 確認結果の記入欄

この欄をこのCodexタスクの返信に貼って再開できる。未実行は未実行のまま残す。

```text
通常ユーザーのソース限定build/selftest: 承認 / 保留 / 条件（            ）
First Sound本人確認方式: 立会い候補の具体案を確認 / 従来保護を維持 / 保留
残存試験鍵の回収: 既存依頼のexact scopeを確認 / 保留
立会い可能な日時・タイムゾーン:

【以下は準備完了・別承認・実行後に記入】
実施日時 / Codexが示すsource・artifact識別:
現在のBitLocker回復手段へのアクセス: 確認済み / 未確認（キー本体不要）
4 role・shared open / A10秒 / B10秒 / 同時10秒 / 同時5分 / 停止残音:
各項目 = PASS / FAIL / 未実行。自分が観測していないものは未確認
最初の異常step・画面・症状（秘密、raw endpoint ID、生音声は貼らない）:
中断の有無 / 再試行していないこと:
rollback・security/audio復元のCodex結果:
普段の再生 / 録音: 正常 / 異常 / 未確認
総合: 未実行 / NOT_PROVEN / FAIL / Codexが全条件確認したFUNCTIONAL_ALPHA_PASS
```

実行正本: [リレー計画V4](../RELAY_IMPLEMENTATION_PLAN.md) §§4–7、[Gate S2 runbook](WVAC_FIRST_SOUND_GATE_S2_RUNBOOK.md)。この依頼書は承認packetや実行権限の代わりにはならない。
