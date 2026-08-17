# 运行全部测试（宿主单元测试 + 连真实服务器的集成测试）
param(
    [switch]$SkipIntegration
)
$ErrorActionPreference = "Stop"
$tests = $PSScriptRoot

Write-Host "== 单元测试（宿主，无需硬件/网络） =="
cmd /c "$tests\unit\build.bat"
if ($LASTEXITCODE -ne 0) { Write-Error "unit build failed"; exit 1 }
& "$tests\unit\build\unit_tests.exe"
if ($LASTEXITCODE -ne 0) { Write-Error "unit tests failed"; exit 1 }

if ($SkipIntegration) {
    Write-Host "集成测试已跳过"
    exit 0
}

$cfg = Join-Path (Split-Path $tests -Parent) "tmp\server_info.cfg"
if (-not (Test-Path $cfg)) {
    Write-Error "缺少 $cfg（或传入 -SkipIntegration）"
}

Write-Host "== 集成测试（需真实 Subsonic 服务器，配置见 tmp/server_info.cfg） =="
python "$tests\integration\protocol_test.py"
if ($LASTEXITCODE -ne 0) { Write-Error "protocol_test failed"; exit 1 }
python "$tests\integration\api_test.py"
if ($LASTEXITCODE -ne 0) { Write-Error "api_test failed"; exit 1 }

Write-Host "全部测试通过"