param(
    [Parameter(Mandatory=$true)][string]$Destination,
    [Parameter(Mandatory=$true)][string]$Target,
    [string]$Cargo='cargo'
)
$ErrorActionPreference='Stop'
$project=Join-Path $PSScriptRoot '../preview/rust-slint'
$metadata=& $Cargo metadata --locked --format-version 1 --filter-platform $Target --manifest-path (Join-Path $project 'Cargo.toml')
if($LASTEXITCODE){throw '无法读取 Rust 依赖和许可信息'}
$dependencies=($metadata -join "`n" | ConvertFrom-Json).packages | Where-Object source | Sort-Object name,version
$index=foreach($dependency in $dependencies){
    $name="$($dependency.name)-$($dependency.version)"
    $folder=Split-Path $dependency.manifest_path -Parent
    $files=Get-ChildItem -LiteralPath $folder | Where-Object {$_.Name -match '^(LICENSE|LICENCE|COPYING|COPYRIGHT|NOTICE|UNLICENSE)([._-]|S|$)'}
    if($files){
        $crate=New-Item -ItemType Directory (Join-Path $Destination $name) -Force
        foreach($file in $files){Copy-Item -LiteralPath $file.FullName -Destination $crate.FullName -Recurse -Force}
    }
    if($dependency.license_file){
        $file=[IO.Path]::GetFullPath($dependency.license_file,$folder)
        $crate=New-Item -ItemType Directory (Join-Path $Destination $name) -Force
        Copy-Item -LiteralPath $file -Destination $crate.FullName -Force
    }
    "$name | $($dependency.license) | https://crates.io/crates/$($dependency.name)/$($dependency.version)"
}
if(!(Test-Path -LiteralPath (Join-Path $Destination 'slint-1.16.1/LICENSES/GPL-3.0-only.txt'))){throw '缺少 Slint GPL 许可文本'}
$index | Set-Content -LiteralPath (Join-Path $Destination 'INDEX.txt') -Encoding utf8
