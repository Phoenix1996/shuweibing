param(
    [string]$RustTarget='x86_64-pc-windows-msvc',
    [string]$Cargo='cargo'
)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$version=& (Join-Path $PSScriptRoot 'get-version.ps1')
$stage=Join-Path $root "dist\$version"
$exe=Join-Path $stage '鼠卫兵.exe'
if(!(Test-Path -LiteralPath $exe)){throw '请先构建鼠卫兵.exe'}
$info=(Get-Item -LiteralPath $exe).VersionInfo
if($info.ProductVersion -ne $version -or $info.CompanyName -ne 'Phoenix Feng'){throw '版本或作者署名不匹配'}
$report=Join-Path $root ".build\tests-$version\test-results.txt"
if(!(Test-Path -LiteralPath $report)){throw '缺少测试报告，请先运行 test.ps1'}
$result=Get-Content -LiteralPath $report | Where-Object {$_ -match '^RESULT '}
if(!$result -or (Select-String -LiteralPath $report -Pattern '^FAIL ') -or !(Select-String -LiteralPath $report -SimpleMatch 'PASS single executable launches the embedded Rust panel')){throw '内置 Slint 界面的测试未通过，取消发布准备'}
foreach($name in @('README.md','LICENSE','NOTICE.md','CHANGELOG.md','验证记录.md')){
    Copy-Item -LiteralPath (Join-Path $root $name) -Destination $stage -Force
}
$assets=Join-Path $stage 'assets'
New-Item -ItemType Directory $assets -Force | Out-Null
foreach($name in @('mouse-guardian.png','图标说明.md')){
    Copy-Item -LiteralPath (Join-Path $root "assets\$name") -Destination $assets -Force
}
$licenses=Join-Path $stage 'licenses'
New-Item -ItemType Directory $licenses -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'third_party\yyjson\LICENSE') -Destination (Join-Path $licenses 'yyjson-LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'preview/rust-slint/fonts/OFL.txt') -Destination (Join-Path $licenses 'NotoSansSC-OFL.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'preview/rust-slint/README.md') -Destination (Join-Path $stage 'Rust界面说明.md') -Force
& (Join-Path $PSScriptRoot 'package-rust-licenses.ps1') -Destination (Join-Path $licenses 'rust') -Target $RustTarget -Cargo $Cargo
$utf8=[System.Text.UTF8Encoding]::new($false)
$exeHash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant()
if((Get-Item -LiteralPath $exe).Length -gt 20MB){throw '发布文件超过旧版自动更新支持的大小'}
[System.IO.File]::WriteAllText((Join-Path $stage 'SHA256SUMS.txt'),"$exeHash  鼠卫兵.exe`n",$utf8)
$output=Join-Path $root "dist\packages\$version"
New-Item -ItemType Directory $output -Force | Out-Null
$zipName="ShuWeiBing-$version-windows-x64.zip"
$zip=Join-Path $output $zipName
# Explicit allowlist excludes obsolete files, settings and test fixtures from the ZIP.
$inputs=@('鼠卫兵.exe','README.md','Rust界面说明.md','LICENSE','NOTICE.md','CHANGELOG.md','验证记录.md','SHA256SUMS.txt','assets','licenses') | ForEach-Object {Join-Path $stage $_}
Compress-Archive -LiteralPath $inputs -DestinationPath $zip -Force
$zipHash=(Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
Copy-Item -LiteralPath $exe -Destination (Join-Path $output 'ShuWeiBing.exe') -Force
[System.IO.File]::WriteAllText((Join-Path $output 'SHA256SUMS.txt'),"$exeHash  ShuWeiBing.exe`n$zipHash  $zipName`n",$utf8)
$skips=Get-Content -LiteralPath $report | Where-Object {$_ -match '^SKIP '}
$changes=@();$active=$false
foreach($line in (Get-Content (Join-Path $root 'CHANGELOG.md'))){
    if($line -match '^## '){if($active){break};$active=$line -eq "## $version";continue}
    if($active){$changes+=$line}
}
if(!$changes){throw 'CHANGELOG 缺少当前版本更新说明'}
$notes=@("# 鼠卫兵 $version",'', '作者 **Phoenix Feng**','', '## 本版更新','')+$changes+@('', '## 下载','', '- **ShuWeiBing.exe** 下载后直接运行，打开 Rust / Slint 新界面。旧版确认自动更新后也会使用这份程序。', "- **$zipName** 内含同一份程序、说明与许可。两种下载方式均保留现有配置，可用 SHA256SUMS.txt 校验。", "- [对应源代码](https://github.com/Phoenix1996/shuweibing/tree/v$version) 和依赖记录见仓库标签及 Cargo.lock。", '', '## 验证', '', "$result")
if($skips){$notes+=@('','CI 环境跳过项：')+$skips}
$notes+=@('', '自测使用自有窗口和进程，不能替代真实游戏兼容性及账号环境验证。', '', '## 鸣谢', '', '感谢摸鼠小工具激发项目想法，初版页面的功能组织和界面设计参考了摸鼠。主要代码编写、修复与验证由 Codex 协助完成。')
[System.IO.File]::WriteAllText((Join-Path $output 'RELEASE_NOTES.md'),($notes -join "`n")+"`n",$utf8)
Get-ChildItem -LiteralPath $output | Select-Object Name,Length
