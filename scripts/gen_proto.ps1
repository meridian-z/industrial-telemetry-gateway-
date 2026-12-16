<#
.SYNOPSIS
    Regenerates C++ (and optionally Go) Protobuf/gRPC stubs using vcpkg's
    matched protoc + grpc_cpp_plugin to prevent Protobuf runtime version mismatch.
.EXAMPLE
    .\scripts\gen_proto.ps1
    .\scripts\gen_proto.ps1 -WithGo
#>
param(
    [switch]$WithGo,
    [string]$Triplet = "x64-windows"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$protoDir = Join-Path $repoRoot "proto"
$cppOutDir = Join-Path $repoRoot "host_qt\generated"
$goOutDir = Join-Path $repoRoot "gateway\internal\protocol\telemetryv1"

$vcpkgRoot = if ($env:VCPKG_ROOT) { $env:VCPKG_ROOT } else { "D:\vcpkg" }
$protoc = Join-Path $vcpkgRoot "installed\$Triplet\tools\protobuf\protoc.exe"
$grpcCppPlugin = Join-Path $vcpkgRoot "installed\$Triplet\tools\grpc\grpc_cpp_plugin.exe"

if (-not (Test-Path $protoc)) {
    throw "vcpkg protoc.exe not found at: $protoc (avoid mixing WinGet protoc with vcpkg libprotobuf)"
}
if (-not (Test-Path $grpcCppPlugin)) {
    throw "vcpkg grpc_cpp_plugin.exe not found at: $grpcCppPlugin"
}

Write-Host "[gen_proto] Using vcpkg protoc:" (& $protoc --version)

New-Item -ItemType Directory -Path $cppOutDir -Force | Out-Null

& $protoc `
    -I $protoDir `
    --cpp_out=$cppOutDir `
    --grpc_out=$cppOutDir `
    --plugin="protoc-gen-grpc=$grpcCppPlugin" `
    v1/telemetry.proto

if ($LASTEXITCODE -ne 0) {
    throw "C++ proto generation failed with exit code $LASTEXITCODE"
}
Write-Host "[gen_proto] Generated C++ stubs in $cppOutDir\v1"

if ($WithGo) {
    New-Item -ItemType Directory -Path $goOutDir -Force | Out-Null
    & $protoc `
        -I (Join-Path $protoDir "v1") `
        --go_out=$goOutDir `
        --go_opt=paths=source_relative `
        --go-grpc_out=$goOutDir `
        --go-grpc_opt=paths=source_relative `
        telemetry.proto

    if ($LASTEXITCODE -ne 0) {
        throw "Go proto generation failed with exit code $LASTEXITCODE"
    }
    Write-Host "[gen_proto] Generated Go stubs in $goOutDir"
}
