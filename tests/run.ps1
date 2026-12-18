$ErrorActionPreference = 'Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
    New-Item -ItemType Directory -Force -Path tests/build | Out-Null
    $common = @('-std=c11','-Os','-Wall','-Wextra','-Werror','-Wno-unused-parameter',
                '-DFDB_USING_NATIVE_ASSERT','-Isrc/core','-Isrc/settings','-Isrc/signals','-Isrc/collections','-Isrc/sensors','-Isrc/journals','-Ilibs/flashdb/inc','-Ilibs/fal/inc')
    $sources = (Get-ChildItem -Path src/core,src/settings,src/signals,libs/flashdb/src,libs/fal/src -Filter '*.c').FullName
    foreach ($name in 'BADGE','TOKEN','LOGGER','SIGNALS') {
        $profile = if ($name -eq 'BADGE') { @('-Itests','tests/badge.c') }
                   elseif ($name -eq 'SIGNALS') { @('-Itests','tests/signals.c') }
                   else { @('-Itests','tests/settings.c') }
        $exe = Join-Path $PWD "tests/build/test_$name.exe"
        & gcc @common "-D$name" @profile @sources tests/flash.c -o $exe
        if ($LASTEXITCODE) { throw "Build failed for $name" }
        & $exe
        if ($LASTEXITCODE) { throw "Tests failed for $name" }
    }
    foreach ($name in 'MULTI','KV_ONLY','OVERLAP') {
        $exe = Join-Path $PWD "tests/build/test_$name.exe"
        & gcc @common "-D$name" '-Itests/multi' @sources tests/multi/main.c -o $exe
        if ($LASTEXITCODE) { throw "Build failed for $name" }
        & $exe
        if ($LASTEXITCODE) { throw "Tests failed for $name" }
    }
    $storage = (Get-ChildItem -Path src/core,libs/flashdb/src,libs/fal/src -Filter '*.c').FullName
    foreach ($name in 'COLLECTIONS_ONLY','SENSORS_ONLY','RECORDS') {
        $modules = @()
        if ($name -ne 'SENSORS_ONLY') { $modules += 'src/collections/fuse_collections.c' }
        if ($name -ne 'COLLECTIONS_ONLY') { $modules += 'src/sensors/fuse_sensors.c' }
        $exe = Join-Path $PWD "tests/build/test_$name.exe"
        & gcc @common "-D$name" -Itests/records @storage @modules tests/records/main.c -o $exe
        if ($LASTEXITCODE) { throw "Build failed for $name" }
        if ($name -eq 'RECORDS') {
            & $exe tests/build/records.bin
            if ($LASTEXITCODE) { throw 'Flash image creation failed' }
            & $exe tests/build/records.bin restart
        } else {
            & $exe
        }
        if ($LASTEXITCODE) { throw "Tests failed for $name" }
    }

    foreach ($name in 'JOURNALS_ONLY','JOURNALS_KV') {
        $exe = Join-Path $PWD "tests/build/test_$name.exe"
        $image = "tests/build/$name.bin"
        & gcc @common "-D$name" -Itests/journals @storage src/journals/fuse_journals.c tests/journals/main.c -o $exe
        if ($LASTEXITCODE) { throw "Build failed for $name" }
        & $exe $image
        if ($LASTEXITCODE) { throw "Tests failed for $name" }
        & $exe $image restart
        if ($LASTEXITCODE) { throw "Restart failed for $name" }
    }

    $raw = (Get-ChildItem -Path src/core,libs/fal/src -Filter '*.c').FullName
    & gcc @common -DRAW_ONLY -Itests/custom @raw tests/custom/main.c -o tests/build/test_RAW_ONLY.exe
    if ($LASTEXITCODE) { throw 'RAW build failed' }
    & ./tests/build/test_RAW_ONLY.exe
    if ($LASTEXITCODE) { throw 'RAW tests failed' }
    & gcc @common -Itests/custom -Iexamples/custom @storage src/journals/fuse_journals.c examples/custom/custom.c tests/custom/main.c -o tests/build/test_CUSTOM.exe
    if ($LASTEXITCODE) { throw 'Custom build failed' }
    & ./tests/build/test_CUSTOM.exe
    if ($LASTEXITCODE) { throw 'Custom tests failed' }

    # Compile each persistent module with the sample ports and no sibling modules.
    $ports = @('examples/fuse_port/fuse_log.c', 'examples/fuse_port/fuse_fal_nor.c', 'examples/fuse_port/fuse_fal_eeprom.c')
    foreach ($name in 'settings','collections','sensors','journals','custom') {
        $paths = @("examples/$name")
        if ($name -ne 'custom') { $paths += "src/$name" }
        $app = (Get-ChildItem -Path $paths -Filter '*.c').FullName
        & gcc @common -Iexamples/fuse_port "-Iexamples/$name" -r @storage @ports @app -o "tests/build/$name.o"
        if ($LASTEXITCODE) { throw "Example build failed for $name" }
    }
    $signals = (Get-ChildItem -Path examples/signals -Filter '*.c').FullName
    & gcc @common -Iexamples/fuse_port -Iexamples/signals src/signals/fuse_signals.c examples/fuse_port/fuse_log.c @signals -o tests/build/signals.exe
    if ($LASTEXITCODE) { throw 'Example build failed for signals' }
    & ./tests/build/signals.exe
    if ($LASTEXITCODE) { throw 'Example failed for signals' }
} finally {
    Pop-Location
}
