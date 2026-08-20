<!-- FUKAMIN_CONTEXT_ANCHOR: 1 -->
## Fukamin context anchor (v1)

このProjectを直接workspaceとして開始した場合も、このProjectの内容に依存する最初の読取り・書込み・tool実行前に次を行う。

1. real parentを上へ辿り、reparse pointを経由せず最初の`FUKAMIN_WORKSPACE.json`を読む。
2. 見つからない場合だけ、Git worktreeなら`git rev-parse --path-format=absolute --git-common-dir`のreal parentから同じmarkerを探す。それでも見つからない場合だけ、`C:\dev\fukamin\FUKAMIN_WORKSPACE.json`をlegacy-exception候補として読む。
3. workspaceIdが`e28ba04a-3bfb-4c34-a74a-940458fb65d4`と一致し、rootの`PROJECT_ID.json`のprojectIdが`company\registry\workspace-project-locations.v1.json`の一意な`entityKind=project` entryと一致することを確認する。
4. 通常ProjectはcurrentRelativeRootと実rootが一致することを確認する。legacy fallbackは、そのentryが`move_exception`かつmarkerのlegacySourceRoot、legacySourceExceptions、currentAbsolutePathと実rootがすべて一致する場合だけ許可する。
5. workspace rootの`AGENTS.md`、`company\governance\AGENTS.md`、entryのowningUnitに対応する`<unit>\AGENTS.md`、その後このProject固有entrypointと正本を読む。Git worktreeではcanonical rootとobserved rootのgit common dirもreal pathで一致させる。

marker、identity、location、owning unit、common dirのいずれかが欠落・競合・不一致なら、このProjectに依存する作業を始める前に停止する。既存のProject固有規則はこのanchorにより置換されない。
<!-- /FUKAMIN_CONTEXT_ANCHOR -->

# Project entrypoint

PROJECT_SEED.mdをProject正本として読み、上位のworkspace／company／owning-unit規則と現在の本人指示に従う。このProjectはHOUGAへrouteする。HOUGAの実行・検証契約を読む。 無関係なdirty／untracked資産を変更しない。
