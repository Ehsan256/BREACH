param(
    [Parameter(Mandatory=$true)][string]$Captures,
    [string]$OutDir
)
# Compact contact sheets for spotting bad camera poses before inspecting full-size captures.
$ErrorActionPreference='Stop'
if(!$OutDir){$OutDir=Join-Path $PSScriptRoot '..\build\graphics-review'}
Add-Type -AssemblyName System.Drawing
$root=(Resolve-Path -LiteralPath $Captures).Path
$rows=Get-Content -LiteralPath (Join-Path $root 'captures.json') -Raw | ConvertFrom-Json
$null=New-Item -ItemType Directory -Path $OutDir -Force
$font=New-Object System.Drawing.Font('Consolas',12)
try {
    foreach($tier in @('VeryLow','Low','Medium','High','Ultra')){
        $shots=@($rows | Where-Object Tier -eq $tier)
        if(!$shots.Count){continue}
        $sheet=New-Object System.Drawing.Bitmap(1280,([int][math]::Ceiling($shots.Count/4.0)*204))
        $graphics=[System.Drawing.Graphics]::FromImage($sheet)
        try {
            $graphics.Clear([System.Drawing.Color]::FromArgb(20,23,25))
            for($i=0;$i -lt $shots.Count;$i++){
                $shot=$shots[$i]
                $file=if([IO.Path]::IsPathRooted($shot.Screenshot)){$shot.Screenshot}else{Join-Path $root $shot.Screenshot}
                $bitmap=[System.Drawing.Image]::FromFile($file)
                $x=($i%4)*320;$y=[int][math]::Floor($i/4.0)*204
                try {$graphics.DrawImage($bitmap,$x,$y,320,180)} finally {$bitmap.Dispose()}
                $graphics.DrawString("$($shot.Pose) / $tier",$font,[System.Drawing.Brushes]::White,$x,($y+181))
            }
            $destination=Join-Path $OutDir "contact-$($tier.ToLowerInvariant()).png"
            $sheet.Save($destination,[System.Drawing.Imaging.ImageFormat]::Png)
            Write-Output $destination
        } finally {$graphics.Dispose();$sheet.Dispose()}
    }
} finally {$font.Dispose()}
