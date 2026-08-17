# 宿主单元测试构建脚本（Windows + MSVC）
# 用法: pwsh -File tests/unit/build.ps1   （需已安装 VS2022 BuildTools）
$ErrorActionPreference = "Stop"

$scriptDir = $PSScriptRoot
$repo = Split-Path (Split-Path $scriptDir -Parent) -Parent   # tests/unit -> tests -> repo
$out = Join-Path $scriptDir "build"
$objDir = Join-Path $out "obj"
New-Item -ItemType Directory -Force -Path $out, $objDir | Out-Null

$vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if (-not (Test-Path $vcvars)) {
    Write-Error "vcvars64.bat not found at $vcvars"
}

$src = @(
    "tests/unit/test_main.c",
    "tests/unit/test_auth.c",
    "tests/unit/test_url.c",
    "tests/unit/test_json.c",
    "tests/unit/test_error.c",
    "tests/unit/shims/esp_random.c",
    "tests/unit/mbedtls/md5.c",
    "tests/unit/cjson/cJSON.c",
    "components/subsonic_client/subsonic_auth.c",
    "components/subsonic_client/subsonic_json.c",
    "components/subsonic_client/subsonic_url.c"
) | ForEach-Object { Join-Path $repo $_ }

$incs = @(
    "tests/unit/shims",
    "tests/unit",
    "tests/unit/cjson",
    "components/subsonic_client/include"
) | ForEach-Object { Join-Path $repo $_ }

$srcArg = $src -join " "
$incArgs = ($incs | ForEach-Object { "/I`"$_`"" }) -join " "

$cmd = "cd /d `"$scriptDir`" && `"$vcvars`" >nul 2>&1 && cl /nologo /TC /W3 $srcArg $incArgs /Fo`"$objDir\`" /Fe`"$out\unit_tests.exe`""
Write-Host "Building..."
cmd /c $cmd
if ($LASTEXITCODE -ne 0) {
    Write-Error "build failed"
}
Write-Host "Built: $out\unit_tests.exe"