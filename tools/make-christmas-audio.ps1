$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$out=Join-Path $root 'assets/christmas/audio'
$raw=Join-Path $root 'build_christmas_audio_source'
$null=New-Item -ItemType Directory -Path $out,$raw -Force
Add-Type -AssemblyName System.Speech
$speaker=New-Object System.Speech.Synthesis.SpeechSynthesizer
try {
    $lines=@(
        @('laugh','Microsoft David Desktop','Yo! Ho! Ho! Ho! Run, little cookies!',-2),
        @('taunt','Microsoft David Desktop','I can smell the gingerbread!',-1),
        @('snowhit','Microsoft David Desktop','Who put snow in my beard?',0),
        @('intro','Microsoft David Desktop','The sleigh has no brakes. Merry Christmas!',-1),
        @('crunch','Microsoft David Desktop','Crunch time!',-1),
        @('home','Microsoft Zira Desktop','You made it! Come in. The cocoa is warm.',0)
    )
    foreach($line in $lines){
        $speaker.SelectVoice($line[1]);$speaker.Rate=[int]$line[3];$speaker.Volume=90
        $speaker.SetOutputToWaveFile((Join-Path $raw ($line[0]+'.wav')))
        $speaker.Speak($line[2]);$speaker.SetOutputToNull()
    }
} finally {$speaker.Dispose()}
& python (Join-Path $PSScriptRoot 'make-christmas-audio.py') $raw $out
if($LASTEXITCODE -ne 0){throw 'Christmas audio processing failed'}
