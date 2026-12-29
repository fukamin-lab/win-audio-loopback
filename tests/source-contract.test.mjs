import fs from 'node:fs';
import path from 'node:path';
import assert from "node:assert/strict";
import { readFile, readdir } from "node:fs/promises";
import test from "node:test";

test("kernel transport owns two distinct CableRing members", async () => {
  const header = await readFile(
    new URL("../driver/transport/VirtualCableTransport.h", import.meta.url),
    "utf8",
  );
  assert.match(header, /CableRing m_cableA;/);
  assert.match(header, /CableRing m_cableB;/);
  assert.doesNotMatch(header, /static\s+CableRing/);
  assert.match(header, /kCapacityBytes/);
  assert.match(header, /KSPIN_LOCK m_lock/);
  assert.match(header, /SetBlockReason/);
  assert.match(header, /NoRenderStream/);
  assert.match(header, /ContentProtection/);
  assert.match(header, /LoopbackProtection/);
  assert.match(header, /AdapterUnavailable/);
  assert.match(header, /CableRing\* Get/);
  assert.match(header, /shared\/CableRingCore\.h/);
  assert.match(header, /core::CableRingCore m_core/);
});

async function listFiles(directoryUrl) {
  const entries = await readdir(directoryUrl, { withFileTypes: true });
  const files = [];
  for (const entry of entries) {
    const child = new URL(`${entry.name}${entry.isDirectory() ? "/" : ""}`, directoryUrl);
    if (entry.isDirectory()) {
      files.push(...(await listFiles(child)));
    } else {
      files.push(child);
    }
  }
  return files;
}

test("product SysVAD fork removes sample audio generation and capture sinks", async () => {
  const files = await listFiles(new URL("../driver/sysvad/", import.meta.url));
  assert.ok(files.length >= 30);
  const forbidden =
    /savedata|tonegenerator|donotcreatedatafiles|disabletonegenerator|hostcapturetone|loopbackcapturetone/i;
  for (const file of files) {
    const source = await readFile(file, "utf8");
    assert.doesNotMatch(source, forbidden, file.pathname);
    assert.doesNotMatch(source, /ChappyJoin|Meeting\s*Copilot|Zoom|ChatGPT/i, file.pathname);
  }
});

test("DriverEntry has no dependency on removed registry settings", async () => {
  const adapter = await readFile(
    new URL("../driver/sysvad/adapter.cpp", import.meta.url),
    "utf8",
  );
  assert.doesNotMatch(
    adapter,
    /IoOpenDriverRegistryKey|DriverRegKeyParameters|GetRegistrySettings|g_RegistryPath/,
  );
  assert.match(adapter, /WdfDriverCreate\([\s\S]*PcInitializeAdapterDriver\(/);
});

test("four endpoint pairs bind explicitly to two independent cables", async () => {
  const miniPairs = await readFile(
    new URL("../driver/sysvad/minipairs.h", import.meta.url),
    "utf8",
  );
  const expected = [
    ["CableAPlayback", "eCableAPlaybackDevice", "CableId::A", "CableEndpointPlayback"],
    ["CableARecording", "eCableARecordingDevice", "CableId::A", "CableEndpointRecording"],
    ["CableBPlayback", "eCableBPlaybackDevice", "CableId::B", "CableEndpointPlayback"],
    ["CableBRecording", "eCableBRecordingDevice", "CableId::B", "CableEndpointRecording"],
  ];
  for (const [prefix, deviceType, cableId, role] of expected) {
    assert.match(miniPairs, new RegExp(`\\b${prefix}\\b`));
    assert.match(miniPairs, new RegExp(`\\b${deviceType}\\b`));
    assert.match(miniPairs, new RegExp(cableId));
    assert.match(miniPairs, new RegExp(`\\b${role}\\b`));
    assert.match(miniPairs, new RegExp(`L"Topology${prefix}"`));
    assert.match(miniPairs, new RegExp(`L"Wave${prefix}"`));
  }
  assert.match(miniPairs, /g_RenderEndpoints[\s\S]*CableAPlaybackMiniports[\s\S]*CableBPlaybackMiniports/);
  assert.match(miniPairs, /g_CaptureEndpoints[\s\S]*CableARecordingMiniports[\s\S]*CableBRecordingMiniports/);
  assert.match(miniPairs, /FILE_LONG_ALIGNMENT/);
  assert.match(miniPairs, /g_MaxMiniports\s+\(\(g_cRenderEndpoints \+ g_cCaptureEndpoints\) \* 2\)/);
});

test("endpoint tables expose only 48 kHz 16-bit stereo WaveRT pins", async () => {
  const waveTable = await readFile(
    new URL("../driver/sysvad/cablewavetable.h", import.meta.url),
    "utf8",
  );
  assert.match(waveTable, /WVAC_CHANNELS\s+2/);
  assert.match(waveTable, /WVAC_BITS_PER_SAMPLE\s+16/);
  assert.match(waveTable, /WVAC_SAMPLE_RATE\s+48000/);
  assert.match(waveTable, /WVAC_BLOCK_ALIGN\s+4/);
  assert.match(waveTable, /WVAC_AVERAGE_BYTES\s+192000/);
  assert.match(waveTable, /STATIC_AUDIO_SIGNALPROCESSINGMODE_DEFAULT/);
  assert.match(waveTable, /STATIC_AUDIO_SIGNALPROCESSINGMODE_RAW/);
  assert.match(waveTable, /STATIC_AUDIO_SIGNALPROCESSINGMODE_COMMUNICATIONS/);
  assert.doesNotMatch(waveTable, /OffloadRenderPin|RenderLoopbackPin|KeywordCapturePin/);
});

test("driver project is x64-only and builds the closed product source set", async () => {
  const project = await readFile(
    new URL("../driver/VirtualAudioCable.vcxproj", import.meta.url),
    "utf8",
  );
  const solution = await readFile(
    new URL("../driver/VirtualAudioCable.sln", import.meta.url),
    "utf8",
  );
  const packageProject = await readFile(
    new URL("../driver/Package/Package.vcxproj", import.meta.url),
    "utf8",
  );
  const expectedSources = [
    "sysvad\\adapter.cpp",
    "sysvad\\basetopo.cpp",
    "sysvad\\common.cpp",
    "sysvad\\hw.cpp",
    "sysvad\\kshelper.cpp",
    "sysvad\\EndpointsCommon\\AudioModuleHelper.cpp",
    "sysvad\\EndpointsCommon\\MiniportAudioEngineNode.cpp",
    "sysvad\\EndpointsCommon\\MiniportStreamAudioEngineNode.cpp",
    "sysvad\\EndpointsCommon\\mintopo.cpp",
    "sysvad\\EndpointsCommon\\minwavert.cpp",
    "sysvad\\EndpointsCommon\\minwavertstream.cpp",
    "sysvad\\EndpointsCommon\\NewDelete.cpp",
    "transport\\VirtualCableTransport.cpp",
  ];
  const compiled = [...project.matchAll(/<ClCompile Include="([^"]+\.cpp)"/g)].map(
    (match) => match[1],
  );
  assert.deepEqual(compiled, expectedSources);
  assert.match(project, /<LanguageStandard>stdcpp17<\/LanguageStandard>/);
  assert.match(project, /portcls\.lib/);
  assert.match(project, /stdunk\.lib/);
  assert.match(project, /libcntpr\.lib/);
  assert.match(project, /<SignMode>Off<\/SignMode>/);
  assert.match(project, /\/Brepro \/PDBALTPATH:%_PDB%/);
  assert.match(packageProject, /<SignMode>Off<\/SignMode>/);
  assert.doesNotMatch(
    project,
    /ARM64|<Platform>Win32<\/Platform>|third_party|savedata|tonegenerator/i,
  );
  assert.equal(
    (solution.match(/Project\("\{8BC9CEB8-8B4A-11D0-8D11-00A0C91BC942\}"\)/g) ?? [])
      .length,
    2,
  );
  assert.doesNotMatch(solution, /BC8A1FFA-BEE3-4634-8014-F334798102B3/i);
});

test("WDK NuGet inputs are exact and generated tool state stays untracked", async () => {
  const packages = await readFile(new URL("../packages.config", import.meta.url), "utf8");
  const directoryProps = await readFile(
    new URL("../Directory.Build.props", import.meta.url),
    "utf8",
  );
  const gitignore = await readFile(new URL("../.gitignore", import.meta.url), "utf8");
  const expectedPackages = [
    "Microsoft.Windows.SDK.CPP",
    "Microsoft.Windows.SDK.CPP.x64",
    "Microsoft.Windows.WDK.x64",
  ];
  const actualPackages = [...packages.matchAll(/<package id="([^"]+)" version="([^"]+)"/g)]
    .map((match) => ({ id: match[1], version: match[2] }));
  assert.deepEqual(
    actualPackages,
    expectedPackages.map((id) => ({ id, version: "10.0.26100.6584" })),
  );
  assert.match(directoryProps, /<PinnedWdkVersion>10\.0\.26100\.6584<\/PinnedWdkVersion>/);
  const requiredProps = ["PinnedWdkProps", "PinnedSdkX64Props", "PinnedSdkProps"];
  for (const property of requiredProps) {
    assert.match(directoryProps, new RegExp(`<${property}>[^<]+<\\/${property}>`));
    assert.match(directoryProps, new RegExp(`<Error Condition="!Exists\\('\\$\\(${property}\\)'\\)"`));
    assert.match(directoryProps, new RegExp(`Project="\\$\\(${property}\\)"`));
  }
  assert.match(
    directoryProps,
    /<Target Name="RequirePinnedWdkNuGetPackages" BeforeTargets="PrepareForBuild" Condition="'\$\(Platform\)' == 'x64'">/,
  );
  for (const id of expectedPackages) {
    assert.match(directoryProps, new RegExp(`packages\\\\${id.replaceAll(".", "\\.")}\\.\\$\\(PinnedWdkVersion\\)`));
  }
  assert.match(gitignore, /^packages\/$/m);
  assert.match(gitignore, /^\.tools\/$/m);
});

test("INF publishes four endpoints and prevents them becoming defaults", async () => {
  const inf = await readFile(
    new URL("../driver/Package/VirtualAudioCable.inx", import.meta.url),
    "utf8",
  );
  const topology = await readFile(
    new URL("../driver/sysvad/cabletoptable.h", import.meta.url),
    "utf8",
  );
  const endpoints = [
    ["CableAPlayback", "Virtual Cable A Playback", "9A24C625-D5C9-4D10-83F4-E2DE3D551A92"],
    ["CableARecording", "Virtual Cable A Recording", "1C29D82B-B067-43FF-ABFB-21F5F3C82EBC"],
    ["CableBPlayback", "Virtual Cable B Playback", "7624F483-F403-4CD4-AE56-BEFA5A93DB62"],
    ["CableBRecording", "Virtual Cable B Recording", "9086BBBA-6548-4F17-8330-C823FFF00A16"],
  ];
  for (const [prefix, name, guid] of endpoints) {
    assert.match(inf, new RegExp(name));
    assert.match(inf, new RegExp(`KSNAME_Wave${prefix}`));
    assert.match(inf, new RegExp(`KSNAME_Topology${prefix}`));
    assert.match(inf, new RegExp(guid, "i"));
    assert.match(topology, new RegExp(guid, "i"));
  }
  const playbackTopology = topology.match(
    /#define DECLARE_CABLE_PLAYBACK_TOPOLOGY[\s\S]+?(?=#define DECLARE_CABLE_RECORDING_TOPOLOGY)/,
  )?.[0];
  const recordingTopology = topology.match(
    /#define DECLARE_CABLE_RECORDING_TOPOLOGY[\s\S]+$/,
  )?.[0];
  assert.ok(playbackTopology);
  assert.ok(recordingTopology);
  assert.match(
    playbackTopology,
    /KSPIN_DATAFLOW_OUT,[\s\\]+KSPIN_COMMUNICATION_NONE,[\s\\]+&KSNODETYPE_LINE_CONNECTOR,[\s\\]+&EndpointName,/,
  );
  assert.doesNotMatch(playbackTopology, /KSNODETYPE_SPEAKER/);
  assert.match(
    recordingTopology,
    /KSPIN_DATAFLOW_IN,[\s\\]+KSPIN_COMMUNICATION_NONE,[\s\\]+&KSNODETYPE_MICROPHONE,[\s\\]+&EndpointName,/,
  );
  assert.equal((inf.match(/^AddInterface\s*=/gmu) ?? []).length, 20);
  assert.equal((inf.match(/%KSCATEGORY_RENDER%/g) ?? []).length, 2);
  assert.equal((inf.match(/%KSCATEGORY_CAPTURE%/g) ?? []).length, 2);
  assert.equal(
    (
      inf.match(
        /PKEY_AudioDevice_NeverSetAsDefaultEndpoint%,0x00010001,0x00000307/g,
      ) ?? []
    ).length,
    4,
  );
  assert.equal(
    (inf.match(/PKEY_AudioEndpoint_Association%,,%KSNODETYPE_ANY%/g) ?? []).length,
    4,
  );
  assert.match(
    inf,
    /PKEY_AudioDevice_NeverSetAsDefaultEndpoint\s*=\s*"\{F3E80BEF-1723-4FF2-BCC4-7F83DC5E46D4\},3"/i,
  );
  assert.match(inf, /HKR,,AssociatedFilters,,"wdmaud,swmidi,redbook"/);
  assert.match(inf, /HKR,Drivers,SubClasses,,"wave,midi,mixer"/);
  assert.doesNotMatch(inf, /(?:AssociatedFilters|SubClasses),0x00010000/i);
  assert.match(inf, /NT\$ARCH\$\.10\.0\.\.\.22000/);
  assert.doesNotMatch(
    inf,
    /PKEY_AudioDevice_Default|PKEY_AudioEndpoint_Default|FX\\|APO|Security\s*,|ChappyJoin|Meeting\s*Copilot|Zoom|ChatGPT/i,
  );
});

test("both WaveRT allocation paths fail closed when DMA mapping fails", async () => {
  const stream = await readFile(
    new URL(
      "../driver/sysvad/EndpointsCommon/minwavertstream.cpp",
      import.meta.url,
    ),
    "utf8",
  );
  assert.equal((stream.match(/MapAllocatedPages\(pBufferMdl, MmCached\)/g) ?? []).length, 2);
  assert.equal((stream.match(/FreePagesFromMdl\(pBufferMdl\)/g) ?? []).length, 2);
  assert.equal((stream.match(/return STATUS_INSUFFICIENT_RESOURCES;/g) ?? []).length >= 2, true);
});

test("kernel transport is generic and contains no product coupling", async () => {
  const files = [
    new URL("../driver/transport/VirtualCableTransport.h", import.meta.url),
    new URL("../driver/transport/VirtualCableTransport.cpp", import.meta.url),
  ];
  for (const file of files) {
    const source = await readFile(file, "utf8");
    assert.doesNotMatch(source, /ChappyJoin|Meeting\s*Copilot/i);
    assert.doesNotMatch(source, /Zoom|ChatGPT/i);
    assert.doesNotMatch(source, /ExAllocatePoolWithTag\s*\(/);
  }
});

test("operating rules preserve autonomous read-only work and the owner boundary", async () => {
  const [projectRules, projectSeed] = await Promise.all([
    readFile(new URL("../AGENTS.md", import.meta.url), "utf8"),
    readFile(new URL("../PROJECT_SEED.md", import.meta.url), "utf8"),
  ]);

  assert.match(projectRules, /管理者権限が必要でもOwner承認不要/u);
  assert.match(projectRules, /read-back、build\/test\/review成功、commit、push、進捗報告は停止条件ではない/u);
  assert.match(projectRules, /exact public canonical repository `fukamin-lab\/win-audio-loopback` の `work\/first-sound`/u);
  assert.match(projectRules, /force push、history rewrite、repository\/branch削除、Public化/u);
  assert.match(projectRules, /driver install\/uninstall、device作成\/削除/u);
  assert.match(projectRules, /exact scope承認後はroutine stepごとに再確認せず/u);

  assert.match(projectSeed, /Secure Boot、BitLocker、BCD\/TESTSIGNING、HVCI\/KMCI、WVAC残存物、既定audio baseline/u);
  assert.match(projectSeed, /監査済みの公開先/u);
  assert.match(projectSeed, /remote HEADとCIをread-back/u);
  assert.match(projectSeed, /新規external remote、secret登録、証明書取得、課金GitHub設定は含めない/u);
  assert.match(projectSeed, /ChappyJoinとは別Project・別repository・別license/u);
  assert.doesNotMatch(projectSeed, /Meeting\s*Copilot/iu);
});

test("kernel wrapper and native test share the portable C++ core", async () => {
  const core = await readFile(
    new URL("../shared/CableRingCore.h", import.meta.url),
    "utf8",
  );
  const nativeTest = await readFile(
    new URL("./native/cable_ring_core_test.cpp", import.meta.url),
    "utf8",
  );
  const wrapperTest = await readFile(
    new URL("./native/virtual_cable_transport_test.cpp", import.meta.url),
    "utf8",
  );
  const nativeRunner = await readFile(
    new URL("./run-native-test.ps1", import.meta.url),
    "utf8",
  );
  assert.match(core, /class CableRingCore final/);
  assert.match(core, /ProtectedDropBytes/);
  assert.doesNotMatch(core, /ntddk|windows\.h|std::vector|std::mutex/i);
  assert.match(nativeTest, /shared\/CableRingCore\.h/);
  assert.match(nativeTest, /CableRingCore cableA/);
  assert.match(nativeTest, /CableRingCore cableB/);
  assert.match(wrapperTest, /driver\/transport\/VirtualCableTransport\.h/);
  assert.match(wrapperTest, /VirtualCableTransport transport/);
  assert.match(nativeRunner, /driver\\transport\\VirtualCableTransport\.cpp/);
  assert.match(nativeRunner, /tests\\native\\kernel_shim/);
});

test("WaveRT portable helpers remain wired into the production stream", async () => {
  const stream = await readFile(
    new URL("../driver/sysvad/EndpointsCommon/minwavertstream.cpp", import.meta.url),
    "utf8",
  );
  const nativeTest = await readFile(
    new URL("./native/wavert_transport_core_test.cpp", import.meta.url),
    "utf8",
  );
  assert.match(stream, /shared\/WaveRtTransportCore\.h/);
  assert.match(stream, /wvac::wavert::ComputeFrameAdvance\(/);
  assert.match(stream, /wvac::wavert::ComputeDmaSegments\(/);
  assert.match(stream, /wvac::wavert::ShouldResetCableOnRun\(/);
  assert.match(stream, /wvac::wavert::ShouldResetCableOnStop\(/);
  assert.match(nativeTest, /shared\/WaveRtTransportCore\.h/);
  assert.match(nativeTest, /ComputeFrameAdvance\(/);
  assert.match(nativeTest, /ComputeDmaSegments\(/);
  assert.match(nativeTest, /IsValidWritePosition\(/);
});

test("WaveRT rejects non-frame-aligned write and EOS positions", async () => {
  const streamNode = await readFile(
    new URL(
      "../driver/sysvad/EndpointsCommon/MiniportStreamAudioEngineNode.cpp",
      import.meta.url,
    ),
    "utf8",
  );
  assert.match(
    streamNode,
    /wvac::wavert::IsValidWritePosition\([\s\S]*?_ulCurrentWritePosition,[\s\S]*?m_ulDmaBufferSize,[\s\S]*?wvac::kFrameBytes/u,
  );
});

// LiveAudio playback, capture and analysis contracts.
const root = path.resolve(import.meta.dirname, '..');
const project = path.join(root, 'tests', 'live', 'Wvac.LiveAudio');
const csproj = fs.readFileSync(path.join(project, 'Wvac.LiveAudio.csproj'), 'utf8');
const lock = JSON.parse(fs.readFileSync(path.join(project, 'packages.lock.json'), 'utf8'));
const source = fs.readdirSync(project)
  .filter(file => file.endsWith('.cs'))
  .sort()
  .map(file => fs.readFileSync(path.join(project, file), 'utf8'))
  .join('\n');
const programSource = fs.readFileSync(path.join(project, 'Program.cs'), 'utf8');
const runnerSource = fs.readFileSync(path.join(project, 'LiveAudioRunner.cs'), 'utf8');
const endpointSource = fs.readFileSync(path.join(project, 'EndpointSet.cs'), 'utf8');
const streamingSource = fs.readFileSync(path.join(project, 'StreamingSignalAnalysis.cs'), 'utf8');
const signalSource = fs.readFileSync(path.join(project, 'SignalAnalysis.cs'), 'utf8');
test('live harness pins net10 x64 and direct NAudio packages', () => {
  assert.match(csproj, /net10\.0-windows10\.0\.26100\.0/);
  assert.match(csproj, /RuntimeIdentifier>win-x64/);
  assert.match(csproj, /PlatformTarget>x64/);
  assert.match(csproj, /RestorePackagesWithLockFile>true/);
  assert.match(csproj, /RestoreLockedMode>true/);
  assert.match(csproj, /NAudio\.Wasapi" Version="\[2\.3\.0\]"/);
  assert.match(csproj, /NAudio\.Core" Version="\[2\.3\.0\]"/);
  assert.doesNotMatch(csproj, /PackageReference Include="NAudio"/);
  const target = lock.dependencies['net10.0-windows10.0.26100'];
  assert.deepEqual(Object.keys(target).sort(), ['NAudio.Core', 'NAudio.Wasapi']);
  assert.equal(target['NAudio.Core'].resolved, '2.3.0');
  assert.equal(target['NAudio.Wasapi'].resolved, '2.3.0');
  assert.equal(target['NAudio.Core'].type, 'Direct');
  assert.equal(target['NAudio.Wasapi'].type, 'Direct');
});

test('live harness has exact endpoint and format contracts', () => {
  for (const name of ['Virtual Cable A Playback', 'Virtual Cable A Recording', 'Virtual Cable B Playback', 'Virtual Cable B Recording']) assert.match(source, new RegExp(name));
  assert.match(source, /DeviceState\.Active/);
  assert.match(source, /DeviceState\.All/);
  assert.match(source, /PKEY_Device_DeviceDesc/);
  assert.match(source, /EndpointVisibilitySummary/);
  assert.match(source, /EndpointFlowVisibility/);
  assert.match(source, /EndpointRoleVisibility/);
  assert.match(source, /classification = Classify\(\)/);
  assert.match(source, /ExactFriendlyNameOnlyCount/);
  assert.match(source, /CompositeFriendlyNameOnlyCount/);
  assert.match(source, /friendlyNameExact = StringComparer\.Ordinal\.Equals/);
  assert.match(source, /friendlyNameComposite = !friendlyNameExact && friendlyName\?\.Contains/);
  assert.match(source, /"exact_friendly_name"/);
  assert.match(source, /"composite_friendly_name"/);
  for (const role of ['cable_a_playback', 'cable_a_recording', 'cable_b_playback', 'cable_b_recording']) assert.match(source, new RegExp(`${role} = Roles`));
  assert.match(source, /WVAC Topology Cable A Playback/);
  assert.match(source, /visibility = visibility\.PublicDetails/);
  assert.match(source, /enumerated_endpoints = new/);
  assert.match(source, /render = EnumeratedFlows\[DataFlow\.Render\]\.PublicDetails/);
  assert.match(source, /capture = EnumeratedFlows\[DataFlow\.Capture\]\.PublicDetails/);
  assert.match(
    source,
    /flowVisibility\[flow\]\.Observe\(state\);[\s\S]+?var match = MatchRole[\s\S]+?if \(match is not \{ \} matched\)/,
  );
  assert.match(source, /\(string Name, DataFlow Flow\)/);
  assert.match(source, /DataFlow\.Render/);
  assert.match(source, /DataFlow\.Capture/);
  assert.match(source, /SampleRate = 48_000/);
  assert.match(source, /BitsPerSample = 16/);
  assert.match(source, /Channels = 2/);
  assert.match(source, /--mode/);
  assert.match(source, /--case/);
  assert.match(source, /WasapiOut/);
  assert.match(source, /WasapiCapture/);
  assert.match(source, /AudioClientShareMode\.Exclusive/);
  assert.match(source, /AudioClientShareMode\.Shared/);
});

test('live harness is fail-closed around defaults and private data', () => {
  assert.match(source, /DefaultEndpointSnapshot\.Take/);
  assert.match(source, /defaults_unchanged/);
  assert.match(source, /DefaultEndpointChanged,\s*"defaults_changed"/);
  assert.doesNotMatch(source, /WasapiLoopbackCapture/);
  assert.doesNotMatch(source, /SetDefaultEndpoint|IPolicyConfig/);
  assert.doesNotMatch(source,
    /File\.Write|FileStream|WaveFileWriter|HttpClient|TcpClient|UdpClient|Socket/);
  assert.doesNotMatch(source, /Console\.WriteLine\([^)]*(?:ID|FriendlyName)/);
});

test('default endpoint read errors fail closed', () => {
  assert.match(
    runnerSource,
    /defaultsUnchanged = TryReadDefaultsUnchanged\(defaults\);[\s\S]*"defaults_readback_failure"[\s\S]*lastProcessedFrames, lastSystemMonotonicElapsedSeconds,[\s\S]*lastUnbiasedElapsedSeconds, lastStopResidualPassed/u,
  );
});

test('capture analysis cancellation is cooperative', () => {
  assert.match(
    runnerSource,
    /delegate void PcmBlockProcessor\(ReadOnlySpan<byte> pcm,\s*CancellationToken cancellationToken\)/u,
  );
  assert.match(runnerSource, /CancellationTokenSource _processorCancellation/u);
  assert.match(
    runnerSource,
    /_processor\(block\.Buffer\.AsSpan\(0, block\.Count\),\s*_processorCancellation\.Token\)/u,
  );
  assert.match(runnerSource, /CancelProcessing\(\)/u);
  assert.match(
    streamingSource,
    /Process\(ReadOnlySpan<byte> pcm, CancellationToken cancellationToken\)/u,
  );
  assert.match(streamingSource, /RunAnalysisCancellation\(\)/u);
  assert.match(streamingSource, /streaming_pipeline_analysis_cancellation_drained/u);
  assert.match(
    streamingSource,
    /RunAnalysisCancellation\(\)[\s\S]*?analysis\.Process\(pcm, cancellationToken\)[\s\S]*?OperationCanceledException/u,
  );});

test('live harness keeps pure selftest bounded', () => {
  assert.match(source, /new byte\[checked\(frames \* EndpointSet\.BytesPerFrame\)\]/);
  assert.match(source, /SelfTests\.Run/);
  assert.match(source, /endpoint_flow_visibility = endpointFlowVisibilityPass/);
  assert.match(source, /endpointFlowVisibility\.DisabledCount == 2/);
  assert.match(source, /correlation/i);
  assert.match(source, /drop_detected/);
  assert.match(source, /insert_detected/);
});

test('live harness has fixed streaming acceptance thresholds through thirty minutes', () => {
  assert.match(programSource, /MaximumSeconds = 1_800/);
  assert.match(programSource, /parsed is >= 3 && parsed <= maximumSeconds/);
  assert.match(source, /Correlation >= 0\.999/);
  assert.match(source, /MinimumWindowCorrelation >= 0\.999/);
  assert.match(source, /MinimumWindowSnrDb >= 60/);
  assert.match(source, /Gain is >= 0\.995 and <= 1\.005/);
  assert.match(source, /SnrDb >= 60/);
  assert.match(streamingSource, /MaximumOppositeFrobeniusNorm = 0\.0001/);
  assert.match(streamingSource, /upper <= MaximumOppositeFrobeniusNorm/);
  assert.match(streamingSource, /OppositeLeakBlockFrames = EndpointSet\.SampleRate \/ 10/);
  assert.match(streamingSource, /for \(var block = 0; block < blockCount; block\+\+\)/);
  assert.match(streamingSource, /QuadratureToneLeastSquares\.Fit/);
  assert.match(streamingSource, /residualMaximum <= AssumedMaximumResidual/);
  assert.match(streamingSource, /MaximumSourceCoefficientRelativeBias/);
  assert.match(streamingSource, /CertifyAllCircularPhases/);
  assert.match(streamingSource, /for \(var cableIndex = 0; cableIndex < 2; cableIndex\+\+\)/);
  assert.match(streamingSource, /for \(var phase = 0; phase < frames; phase\+\+\)/);
  assert.match(streamingSource, /maximumLoss\[0\] <= MaximumSourceCoefficientRelativeBias/);
  assert.match(streamingSource, /maximumLoss\[1\] <= MaximumSourceCoefficientRelativeBias/);
  assert.match(streamingSource, /result\.OppositeBlockCount == 100/);
  assert.match(streamingSource, /\{ ValidBlockCount: 100, ModelValid: true \}/);
  assert.match(streamingSource, /residual\.MaximumResidualRms > residual\.AssumedResidualRms/);
  assert.match(streamingSource, /Opposite isolation requires the quadrature-tone profile/);
  assert.doesNotMatch(streamingSource, /spatial profile/);
  assert.match(streamingSource, /SearchRadiusFrames = 4/);
  assert.doesNotMatch(streamingSource, /PriorityQueue|OppositeCoarse|OppositeCandidate|MaximumOppositeLag/);
  assert.match(streamingSource, /DefaultWindowFrames = EndpointSet\.SampleRate \* 10/);
  assert.match(streamingSource, /metrics\.MaximumWindowLagDriftFrames > \(exclusive \? 1 : 2\)/);
  assert.match(streamingSource, /return lag == 0 && exact/);
  assert.match(source, /MeasureGuardSilence/);
  assert.match(source, /TailWindowFrames = EndpointSet\.SampleRate \/ 10/);
  assert.match(source, /MaximumFeedbackDelayFrames = EndpointSet\.SampleRate \/ 4/);
  assert.match(runnerSource, /tailA is \{ \} aTail && PassesTailDynamics\(aTail\)/);
  assert.match(runnerSource, /tailB is \{ \} bTail && PassesTailDynamics\(bTail\)/);
  assert.match(source, /TailGrowthThresholdDb = 6/);
  assert.match(source, /TailSlopeThresholdDbPerSecond = 6/);
  assert.match(source, /TailNondecreasingThreshold = 0\.75/);
  assert.match(source, /AmplificationDetected/);
  assert.match(source, /MaximumSelfCorrelation/);
  assert.match(source, /leading_peak = metrics\.Value\.LeadingPeak/);
  assert.match(source, /trailing_peak = metrics\.Value\.TrailingPeak/);
  assert.match(source, /tail_discontinuity_detected/);
  assert.match(source, /tail_clean_pass/);
  assert.match(source, /tail_one_lsb_pass/);
  assert.match(source, /tail_self_residual_detected/);
  assert.match(source, /tail_self_amplification_detected/);
  assert.match(source, /tail_decay_not_misclassified/);
  assert.match(source, /tail_unrelated_noise_not_misclassified/);
  assert.match(source, /tail_jitter_not_misclassified/);
  assert.match(source, /tail_single_channel_self_correlation_detected/);
  assert.match(source, /tail_insufficient_fails_closed/);
  assert.match(source, /payload_amplification_detected/);
  assert.match(signalSource, /BlockFrames = EndpointSet\.SampleRate \/ 10/);
  assert.match(signalSource, /CableABin = 97/);
  assert.match(signalSource, /CableBBin = 211/);
  assert.match(signalSource, /Amplitude = 24_000/);
  assert.match(signalSource, /0439E4856216D524A1D2365994AE38B7304B506098E9ED5DBB784FF0A22F23E2/);
  assert.match(runnerSource, /simultaneous \? SignalProfile\.QuadratureTone/);
  assert.match(runnerSource, /"real_static_2x2_common_delay_bounded_int16_v1"/);
  assert.match(runnerSource, /"nonlinear_frequency_conversion_and_fir_out_of_scope"/);
});

test('verify uses procedural playback and a bounded zeroized streaming capture engine', () => {
  assert.match(signalSource, /public static void Fill\(int cable, long startFrame, Span<byte> destination\)/);
  assert.match(runnerSource, /DeterministicSignal\.Fill\(_cable, payloadByteOffset \/ EndpointSet\.BytesPerFrame/);
  assert.doesNotMatch(runnerSource, /readonly byte\[\] _payload|MemoryStream|CopyCapturedBytes/);
  assert.match(runnerSource, /Channel\.CreateBounded<CapturedBlock>/);
  assert.match(runnerSource, /QueueItemCapacity = 1_024/);
  assert.match(runnerSource, /MaximumQueuedPcmBytes = 4 \* 1024 \* 1024/);
  assert.match(runnerSource, /MaximumQueueMetadataBytes = QueueItemCapacity \* 128L \+ 64 \* 1024/);
  assert.match(runnerSource, /MaximumConfiguredCaseRetainedPcmBytes/);
  assert.match(runnerSource, /MaximumConfiguredCaseRetainedBytes/);
  assert.match(runnerSource, /MaximumConfiguredCaseRetainedPcmBytes <= RetainedPcmLimitBytes/);
  assert.match(runnerSource, /count % EndpointSet\.BytesPerFrame != 0/);
  assert.match(runnerSource, /_queue\.Writer\.TryWrite/);
  assert.match(runnerSource, /CaptureSequenceGuard/);
  assert.match(runnerSource, /class PooledCapturePipeline/);
  assert.match(runnerSource, /interface IPcmBufferPool/);
  assert.match(runnerSource, /OutstandingBytes/);
  assert.match(runnerSource, /OutstandingItems/);
  assert.match(runnerSource, /Volatile\.Read\(ref _stopStarted\) == 0/);
  assert.match(runnerSource, /_pipeline\.CompleteAsync\(cancellationToken\)[\s\S]*?\.WaitAsync\(TimeSpan\.FromSeconds\(5\), cancellationToken\)/);
  assert.match(runnerSource, /catch \(TimeoutException\)[\s\S]*?MarkFailed\(\);[\s\S]*?throw;/);
  assert.match(runnerSource, /CryptographicOperations\.ZeroMemory\(block\.Buffer\)/);
  assert.match(runnerSource, /ArrayPool<byte>\.Shared\.Return\(buffer, clearArray: true\)/);
  assert.match(streamingSource, /RetainedPcmLimitBytes = 32L \* 1024 \* 1024/);
  assert.match(streamingSource, /_processedFrames == _expectedFrames/);
  assert.match(streamingSource, /_nextWindow == expectedWindowCount/);
  assert.match(streamingSource, /CryptographicOperations\.ZeroMemory\(_windowCapture/);
  assert.doesNotMatch(runnerSource, /File\.Write|FileStream|WaveFileWriter|Console\.Write/);
});

test('case results include real monotonic duration and privacy-safe scalar evidence', () => {
  for (const field of [
    'test_case', 'mode', 'requested_seconds', 'streaming',
    'system_monotonic_clock', 'unbiased_clock',
    'system_monotonic_elapsed_seconds', 'unbiased_elapsed_seconds',
    'expected_frames', 'processed_frames', 'window_count', 'expected_window_count',
    'duration_requirement_met', 'sleep_gap_detected',
    'bounded_peak_retained_pcm_bytes', 'retained_pcm_limit_bytes',
    'configured_case_retained_pcm_upper_bound_bytes',
    'configured_queue_metadata_upper_bound_bytes',
    'configured_case_retained_upper_bound_bytes',
    'playback_complete',
    'cable_a_playback_payload_frames_supplied',
    'cable_b_playback_payload_frames_supplied',
    'cable_a_capture_processed_frames',
    'cable_b_capture_processed_frames',
    'signal_profile', 'isolation_model', 'isolation_model_exclusions',
    'opposite_coefficient_semantics',
    'tone_sample_rate_hz', 'tone_block_frames', 'tone_cable_a_bin',
    'tone_cable_b_bin', 'tone_amplitude', 'tone_lookup_sha256',
    'tone_lookup_hash_valid', 'tone_gain_1_005_headroom_valid',
    'tone_design_valid', 'tone_gram_condition_number',
    'tone_maximum_design_coherence',
    'tone_assumed_conversion_error_per_sample',
    'tone_source_coefficient_relative_bias_upper_bound',
    'tone_assumed_maximum_residual',
    'tone_assumed_residual_rms',
    'tone_residual_projection_maximum_amplification',
    'expected_opposite_block_count',
    'cable_a_opposite_blocks_evaluated',
    'cable_b_opposite_blocks_evaluated',
    'cable_a_tone_valid_blocks', 'cable_b_tone_valid_blocks',
    'cable_a_tone_model_valid', 'cable_b_tone_model_valid',
    'cable_a_tone_conversion_vector_upper_bound',
    'cable_b_tone_conversion_vector_upper_bound',
    'cable_a_tone_maximum_observed_frobenius_norm',
    'cable_b_tone_maximum_observed_frobenius_norm',
    'cable_a_tone_maximum_upper_frobenius_norm',
    'cable_b_tone_maximum_upper_frobenius_norm',
    'cable_a_tone_maximum_observed_residual',
    'cable_b_tone_maximum_observed_residual',
    'cable_a_tone_maximum_residual_rms',
    'cable_b_tone_maximum_residual_rms',
    'cable_a_tone_clipping_detected', 'cable_b_tone_clipping_detected',
    'cable_a_tone_block_length_mismatch', 'cable_b_tone_block_length_mismatch',
    'cable_a_tone_nonfinite_detected', 'cable_b_tone_nonfinite_detected',
  ]) assert.match(runnerSource, new RegExp(field));
  assert.match(runnerSource, /playbackFramesA == expectedFrames/);
  assert.match(runnerSource, /playbackFramesB == expectedFrames/);
  assert.match(runnerSource, /Stopwatch\.GetTimestamp\(\)/);
  assert.match(runnerSource, /QueryUnbiasedInterruptTime/);
  assert.match(streamingSource, /double\.IsFinite\(systemMonotonicElapsedSeconds\)/);
  assert.match(streamingSource, /systemMonotonicElapsedSeconds >= requestedSeconds/);
  assert.match(streamingSource, /unbiasedElapsedSeconds >= requestedSeconds/);
  assert.match(streamingSource, /Math\.Abs\(systemMonotonicElapsedSeconds - unbiasedElapsedSeconds\)/);
  assert.doesNotMatch(runnerSource, /run[_ ]?id|Guid\.NewGuid|UtcNow|DateTime/);
});

test('all default endpoint gates are strict and only exact endpoint-not-found is nullable', () => {
  assert.doesNotMatch(programSource, /DefaultEndpointSnapshot\.Take\(\)/);
  assert.doesNotMatch(programSource, /\.IsUnchanged\(\)/);
  assert.match(programSource, /DefaultEndpointSnapshot\.TakeStrict\(\)/g);
  assert.match(programSource, /\.IsUnchangedStrict\(\)/g);
  assert.match(runnerSource, /defaults\.IsUnchangedStrict\(\)/);
  assert.match(endpointSource, /catch \(COMException ex\) when \(ex\.HResult == EndpointNotFoundHResult\)/);
  assert.doesNotMatch(endpointSource, /!strict \|\| ex\.HResult/);
});

test('fast selftests cover streaming failure modes without claiming real proof', () => {
  for (const field of [
    'streaming_chunk_split', 'streaming_alignment_plus_two',
    'streaming_late_window_corruption_detected', 'streaming_missing_window_detected',
    'streaming_tone_clean', 'streaming_tone_bounded_conversion_noise',
    'streaming_tone_all_4800_phase_bias_certificate',
    'streaming_tone_e11_e12_e21_e22_detected',
    'streaming_tone_common_lag_frobenius_invariant',
    'streaming_tone_threshold_below_pass', 'streaming_tone_threshold_above_fail',
    'streaming_tone_conversion_ucb_crossing_fail',
    'streaming_tone_clipping_fails', 'streaming_tone_partial_block_fails',
    'streaming_tone_drop_jitter_fails',
    'streaming_tone_residual_only_model_invalid',
    'streaming_tone_clean_production_100_blocks_both',
    'streaming_tone_production_100_blocks_both',
    'streaming_tone_matrix_0005_exploit_detected',
    'streaming_tone_residual_bound_checked',
    'streaming_tone_nonlinear_frequency_conversion_out_of_scope',
    'streaming_tail_amplification_detected',
    'streaming_transient_leak_detected',
    'streaming_inactive_early_completion_detected',
    'streaming_sequence_gap_detected',
    'streaming_queue_overflow_detected', 'streaming_early_elapsed_detected',
    'streaming_pipeline_item_overflow_drained',
    'streaming_pipeline_byte_overflow_drained',
    'streaming_pipeline_writer_completion_race_drained',
    'streaming_pipeline_analysis_throw_drained',
    'streaming_pipeline_completion_first_rejected_zeroized',
    'streaming_pipeline_production_constants_drained',
    'streaming_pipeline_sequence_exact_once',
    'streaming_pipeline_buffers_zeroized',
    'streaming_retained_bound',
    'streaming_legacy_parity', 'streaming_legacy_batch_metric_parity',
    'streaming_procedural_provider_chunk_split',
    'streaming_virtual_evidence_not_real_proof',
  ]) assert.match(streamingSource, new RegExp(field));
});
