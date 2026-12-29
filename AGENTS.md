<!-- FUKAMIN_CONTEXT_ANCHOR: 2 -->
Fukamin共通規則は `C:/dev/fukamin/AGENTS.md` の案内に従い、governance・所属部署・このProjectの順で読む。worktreeはGit common dirから元checkoutを確認する。
開始条件は `C:/dev/fukamin/registry/PROJECT_START_POLICY.md` に従う。登録・ID・Seed・この案内の一致を必須にせず、既存データ・秘密・退役/凍結・権限境界とProject固有規則を保全する。
<!-- /FUKAMIN_CONTEXT_ANCHOR -->

# Project entrypoint

PROJECT_SEED.mdをProject正本として読み、上位のworkspace／company／owning-unit規則と現在の本人指示に従う。共通手順はGitHub `fukamin-lab/agent-skills` の `START_HERE.md` を入口とし、許可された読取経路でmainをcommitへ一度固定して方針・目録・必要なスキルと参照を同じcommitから読む。Project固有の正本・制約を優先し、取得不能なら依存する危険操作だけを止める。 無関係なdirty／untracked資産を変更しない。

# Autonomous operating boundary

- 現在のacceptance gateへ向け、Owner承認不要なread-only調査、source／test／diagnostic／documentation編集、build、review、反証、修正、local commit、許可済みpush、CI確認、次blocker解析を自律継続する。read-back、build/test/review成功、commit、push、進捗報告は停止条件ではない。
- repository、Git/GitHub、Windows、endpoint、driver、service、registry、certificate store、BCD、Secure Boot、BitLocker、HVCI/KMCI、Core Audio、既定audioの確認は、exact commandがread-onlyと事前確認できる限り、管理者権限が必要でもOwner承認不要とする。raw endpoint ID、machine固有値、secret-bearing logは不要に出力・保存しない。
- 通常commitと通常pushは、exact public canonical repository `fukamin-lab/win-audio-loopback` の `work/first-sound` だけを許可する。旧履歴はpushしない。push前にrepository/branch、staged/unstaged diff、secret、certificate/private key、machine固有情報、raw log、generated binary、signed package、unrelated file、test、worktreeを監査し、push後にremote HEADとCIをread-backする。
- force push、history rewrite、repository/branch削除、Public化、release/tag/package/Pages公開、third-party共有、移管、新規external remote、secret登録、課金GitHub設定は許可外とする。
- driver install/uninstall、device作成/削除、certificate/private key作成またはstore変更、registry/service書込み、BCD/TESTSIGNING/`nointegritychecks`、BitLocker、Secure Boot、HVCI、Windows security policy、既定または通常audio device、reboot/shutdown、その他OS/security状態変更は、exact scopeをまとめたOwner承認後だけ行う。承認要求には現在地、理由、exact操作、変更/不変状態、risk、rollback、推奨、代替、承認後の自律継続範囲を含める。
- exact scope承認後はroutine stepごとに再確認せず完了まで継続する。scope拡大、想定外security状態、rollback不能、通常device影響、新しい再install仮説、未説明riskが判明した場合だけ停止する。
