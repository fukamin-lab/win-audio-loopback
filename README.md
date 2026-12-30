# Windows Virtual Audio Cable

Windows 11 x64 向けの仮想オーディオケーブルです。A と B は独立しており、送信アプリの再生先と受信アプリの録音元を同じ行から選びます。

| 経路 | 送信アプリの出力 | 受信アプリの入力 |
|---|---|---|
| A | Virtual Cable A Playback | Virtual Cable A Recording |
| B | Virtual Cable B Playback | Virtual Cable B Recording |

48 kHz、16 bit、ステレオ PCM。Windows の既定デバイスは変更しません。双方向に使う場合は往路と復路に別々のケーブルを選びます。

録音 A/B は初期値も上限も 0 dB です。ケーブルごとに −96 dB まで 1.5 dB 刻みで下げられ、ミュートも使えます。旧版の設定を戻すときは dB 値を使い、正の値は 0 dB にしてください。旧版の 0 dB に相当する約 54% は、新しい目盛りでは減衰します。旧版で増幅していた場合は受信音量が下がります。

**開発段階です。** 通常の PC 用に署名した配布物はありません。無料の GitHub ホスト環境で短時間の疎通を検証しています。この版での遅延、長時間の安定性は未確認です。

## 開発と検証

Windows x64、Visual Studio 2022 の C++ ビルドツール、NuGet CLI、.NET 10 SDK、Node.js 22 または 24 を使用します。開発者用 PowerShell で次を実行します。

```powershell
nuget restore packages.config -PackagesDirectory packages -NonInteractive
msbuild driver\VirtualAudioCable.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64
npm test
```

出力先は `driver/out/package/Release/Package/` です。ローカル試験は JS、native、LiveAudio の合成信号テストで、ドライバの導入や録音は行いません。実音声経路の判定条件は [PROJECT_SEED.md](PROJECT_SEED.md) にあります。

[MS-PL](LICENSE) · [第三者の著作物と出所](THIRD_PARTY_NOTICES.md)
