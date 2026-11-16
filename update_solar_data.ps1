$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$root = Split-Path -Parent $MyInvocation.MyCommand.Definition
$output = Join-Path $root 'solar_system.csv'
$temporaryOutput = Join-Path $root 'solar_system.csv.tmp'
$today = (Get-Date).ToUniversalTime().ToString('yyyy-MM-dd')
$tomorrow = (Get-Date).ToUniversalTime().AddDays(1).ToString('yyyy-MM-dd')

$bodies = @(
    @{ Name = 'Sun';     Command = '10';  Mass = 1.0;       Radius = 18 },
    @{ Name = 'Mercury'; Command = '199'; Mass = 1.651e-7;  Radius = 5 },
    @{ Name = 'Venus';   Command = '299'; Mass = 2.447e-6;  Radius = 6 },
    @{ Name = 'Earth';   Command = '399'; Mass = 3.003e-6;  Radius = 7 },
    @{ Name = 'Mars';    Command = '499'; Mass = 3.227e-7;  Radius = 6 },
    @{ Name = 'Jupiter'; Command = '599'; Mass = 9.545e-4;  Radius = 12 },
    @{ Name = 'Saturn';  Command = '699'; Mass = 2.857e-4;  Radius = 11 },
    @{ Name = 'Uranus';  Command = '799'; Mass = 4.366e-5;  Radius = 9 },
    @{ Name = 'Neptune'; Command = '899'; Mass = 5.151e-5;  Radius = 9 }
)

function ParseHorizonsVectorRow {
    param(
        [string]$Response,
        [string]$BodyName
    )

    $soeIndex = $Response.IndexOf('$$SOE')
    if ($soeIndex -lt 0) {
        throw "Horizons returned no vector data for $BodyName."
    }

    $eoeIndex = $Response.IndexOf('$$EOE', $soeIndex + 5)
    $payload = if ($eoeIndex -ge 0) {
        $Response.Substring($soeIndex + 5, $eoeIndex - $soeIndex - 5)
    } else {
        $Response.Substring($soeIndex + 5)
    }

    foreach ($line in ($payload -split "`r?`n")) {
        $trimmed = $line.Trim()
        if ([string]::IsNullOrWhiteSpace($trimmed) -or $trimmed.StartsWith('$$')) {
            continue
        }

        $cells = @()
        foreach ($cell in ($trimmed -split ',')) {
            $candidate = $cell.Trim()
            if (-not [string]::IsNullOrWhiteSpace($candidate)) {
                $cells += $candidate
            }
        }

        $numericCells = New-Object System.Collections.Generic.List[double]
        foreach ($cell in $cells) {
            $parsed = 0.0
            if ([double]::TryParse($cell, [System.Globalization.NumberStyles]::Float, [System.Globalization.CultureInfo]::InvariantCulture, [ref]$parsed)) {
                $numericCells.Add($parsed)
            }
        }

        if ($numericCells.Count -ge 7) {
            $values = @($numericCells)
            if ($values.Count -lt 7) {
                continue
            }
            return @($values[1], $values[2], $values[3], $values[4], $values[5], $values[6])
        }
    }

    throw "Unexpected Horizons CSV format for ${BodyName}: $payload"
}

$rows = @('# NASA/JPL Horizons vectors; position = AU, velocity = AU/day, mass = solar masses')
$horizonsEmail = $env:HORIZONS_EMAIL
if ([string]::IsNullOrWhiteSpace($horizonsEmail) -and -not [string]::IsNullOrWhiteSpace($env:HORIZONS_API_KEY)) {
    $horizonsEmail = $env:HORIZONS_API_KEY
}
foreach ($body in $bodies) {
    $parameters = @{
        format = 'text'
        COMMAND = "'$($body.Command)'"
        OBJ_DATA = "'NO'"
        MAKE_EPHEM = "'YES'"
        EPHEM_TYPE = "'VECTORS'"
        CENTER = "'500@10'"
        START_TIME = "'$today'"
        STOP_TIME = "'$tomorrow'"
        STEP_SIZE = "'1 d'"
        OUT_UNITS = "'AU-D'"
        REF_PLANE = "'ECLIPTIC'"
        REF_SYSTEM = "'ICRF'"
        VEC_TABLE = "'2'"
        CSV_FORMAT = "'YES'"
    }
    if (-not [string]::IsNullOrWhiteSpace($horizonsEmail)) {
        $parameters.EMAIL_ADDR = "'$horizonsEmail'"
    }
    $query = ($parameters.GetEnumerator() | ForEach-Object {
        "$([uri]::EscapeDataString($_.Key))=$([uri]::EscapeDataString([string]$_.Value))"
    }) -join '&'
    $uri = "https://ssd.jpl.nasa.gov/api/horizons.api?$query"
    Write-Host "Downloading $($body.Name)..."
    $response = $null
    for ($attempt = 1; $attempt -le 3; $attempt++) {
        try {
            $response = (Invoke-WebRequest -UseBasicParsing -Uri $uri -TimeoutSec 30 -Headers @{ 'User-Agent' = '3D-Gravity-Simulator/1.0' }).Content
            break
        }
        catch {
            if ($attempt -eq 3) {
                Write-Warning "Could not reach NASA/JPL Horizons after 3 attempts: $($_.Exception.Message)"
                if (Test-Path $output) {
                    Write-Warning "Keeping existing solar_system.csv. The simulator can use it offline."
                } else {
                    Write-Warning "No cached data exists; the simulator will use its built-in fallback preset."
                }
                exit 1
            }
            Write-Warning "Request failed (attempt $attempt/3); retrying..."
        }
    }

    $vectorValues = ParseHorizonsVectorRow -Response $response -BodyName $body.Name
    $x, $y, $z, $vx, $vy, $vz = $vectorValues
    $rows += "$x,$y,$z,$vx,$vy,$vz,$($body.Mass),$($body.Radius),0"
}

[IO.File]::WriteAllLines($temporaryOutput, $rows)
Move-Item -Force $temporaryOutput $output
Write-Host "Saved current NASA/JPL data to $output"
