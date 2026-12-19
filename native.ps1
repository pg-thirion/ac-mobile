param([string[]]$Abis = @('arm64-v8a'), [switch]$V12Bots)
$ErrorActionPreference='Continue'
Set-Location $PSScriptRoot
$sdk = "$env:LOCALAPPDATA\Android\Sdk"
$ndk = "$sdk\ndk\28.2.13676358"
$bin = "$sdk\cmake\3.22.1\bin"
foreach ($abi in $Abis) {
    $out = "build/$abi"
    $bots = 'OFF'
    if ($V12Bots) { $out = "build/v12-bots/$abi"; $bots = 'ON' }
    New-Item -ItemType Directory -Force $out | Out-Null
    & "$bin\cmake.exe" -Wno-dev -S . -B $out -G Ninja "-DCMAKE_MAKE_PROGRAM=$bin\ninja.exe" "-DCMAKE_TOOLCHAIN_FILE=$ndk\build\cmake\android.toolchain.cmake" "-DANDROID_ABI=$abi" "-DAC_V12_BOTS=$bots" -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_shared -DCMAKE_BUILD_TYPE=Release *> "$out/config.log"
    if ($LASTEXITCODE) { Get-Content "$out/config.log" -Tail 30; throw "Configure failed for $abi" }
    & "$bin\ninja.exe" -C $out -j 6 -k 8 main *> "$out/native.log"
    if ($LASTEXITCODE) { Select-String -Path "$out/native.log" -Pattern 'error:|FAILED:|undefined reference' | Select-Object -First 24; throw "Build failed for $abi" }
    Get-ChildItem "$out/libs" -Filter *.so | Format-Table Name,Length
}
