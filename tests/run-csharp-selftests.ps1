$ErrorActionPreference = 'Stop'
$env:DOTNET_GENERATE_ASPNET_CERTIFICATE = 'false'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$project = Join-Path $PSScriptRoot 'live/Wvac.LiveAudio'
& dotnet build $project -c Release --nologo
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$result = & dotnet run --project $project -c Release --no-build -- selftest
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$report = $result | ConvertFrom-Json
if ($report.status -ne 'selftest_pass' -or $report.details.s1 -ne $true) {
    throw 'LiveAudio self-test failed.'
}
Write-Output 'LiveAudio self-test passed (including S1).'
