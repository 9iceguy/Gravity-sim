$root = Split-Path -Parent $MyInvocation.MyCommand.Definition
Write-Host "Building gravity simulator..."

$gpp = "g++"
$args = @(
    "-g",
    "-std=c++17",
    ("-I" + (Join-Path $root 'include')),
    ("-I" + (Join-Path $root 'include\GLFWx64\include')),
    (Join-Path $root 'src\test.cpp'),
    (Join-Path $root 'src\glad.c'),
    ("-L" + (Join-Path $root 'include\GLFWx64\lib-mingw-w64')),
    "-lglfw3dll",
    "-lopengl32",
    "-o",
    (Join-Path $root 'cutable.exe')
)

& $gpp @args
if($LASTEXITCODE -ne 0){
    Write-Error "Build failed. Close cutable.exe or src\test.exe if either is running, then try again."
    exit $LASTEXITCODE
}

# secondary build into src\test.exe
$args2 = @($args[0..($args.Length-1)])
$args2[$args2.Length-1] = (Join-Path $root 'src\test.exe')
& $gpp @args2
if($LASTEXITCODE -ne 0){
    Write-Error "Secondary build failed. Close src\test.exe if it is running, then try again."
    exit $LASTEXITCODE
}

# copy runtime dll
$dll = Join-Path $root 'include\GLFWx64\lib-mingw-w64\glfw3.dll'
if(Test-Path $dll){
    foreach($destination in @($root, (Join-Path $root 'src'))){
        try {
            Copy-Item -Force $dll -Destination $destination -ErrorAction Stop
        }
        catch {
            Write-Warning "Could not copy glfw3.dll to $destination. Close cutable.exe or src\test.exe and run the build again."
        }
    }
}

Write-Host "Build succeeded. Executables: cutable.exe, src\test.exe"
