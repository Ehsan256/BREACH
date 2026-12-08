$ErrorActionPreference='Stop'
Set-StrictMode -Version 2
$utf8=New-Object Text.UTF8Encoding($false)
$root=Join-Path ([IO.Path]::GetTempPath()) ('breach recovery tests '+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($root)
$repair=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../repair-main.ps1'))
$git=(Get-Command git -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$shell=(Get-Command powershell.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$results=New-Object 'Collections.Generic.List[object]'
function Quote([string]$s) { '"'+(($s -replace '(\\*)"','$1$1\"') -replace '(\\+)$','$1$1')+'"' }
function Run([string]$exe,[string[]]$arguments,[switch]$AllowFailure) {
    $si=New-Object Diagnostics.ProcessStartInfo
    $si.FileName=$exe;$si.Arguments=(($arguments|ForEach-Object {Quote $_}) -join ' ')
    $si.UseShellExecute=$false;$si.CreateNoWindow=$true
    $si.RedirectStandardOutput=$true;$si.RedirectStandardError=$true
    $si.StandardOutputEncoding=$utf8;$si.StandardErrorEncoding=$utf8
    $si.EnvironmentVariables['GIT_TERMINAL_PROMPT']='0'
    $p=New-Object Diagnostics.Process;$p.StartInfo=$si
    try {
        [void]$p.Start();$o=$p.StandardOutput.ReadToEndAsync();$e=$p.StandardError.ReadToEndAsync();$p.WaitForExit()
        $r=[pscustomobject]@{Code=$p.ExitCode;Text=$o.Result;Error=$e.Result}
        if($r.Code -and !$AllowFailure){throw "$exe failed: $($r.Error) $($r.Text)"}
        return $r
    } finally {$p.Dispose()}
}
function G([string]$repo,[string[]]$arguments,[switch]$AllowFailure) {Run $git (@('-C',$repo)+$arguments) -AllowFailure:$AllowFailure}
function T([string]$repo,[string[]]$arguments) {(G $repo $arguments).Text.Trim()}
function Put([string]$repo,[string]$path,[string]$content) {
    $file=Join-Path $repo $path;[void][IO.Directory]::CreateDirectory((Split-Path -Parent $file));[IO.File]::WriteAllText($file,$content,$utf8)
}
function Commit([string]$repo,[string]$message) {[void](G $repo @('add','--all'));[void](G $repo @('commit','-m',$message))}
function Clone([string]$name) {
    $path=Join-Path $root $name;[void](Run $git @('clone',$remote,$path))
    [void](G $path @('config','user.name','Recovery Test'));[void](G $path @('config','user.email','recovery@example.invalid'))
    [void](G $path @('config','core.autocrlf','false'));[void](G $path @('config','pull.rebase','false'))
    return $path
}
function Repair([string]$path,[switch]$AllowFailure) {Run $shell @('-NoProfile','-ExecutionPolicy','Bypass','-File',$repair,'-Repository',$path) -AllowFailure:$AllowFailure}
function Meta([string]$path) {
    $directory=Get-ChildItem -LiteralPath (Join-Path $path '.git/recovery') -Directory | Sort-Object LastWriteTimeUtc | Select-Object -Last 1
    [pscustomobject]@{Directory=$directory.FullName;Data=([IO.File]::ReadAllText((Join-Path $directory.FullName 'recovery.json'))|ConvertFrom-Json)}
}
function Check([string]$name,[bool]$ok) {
    $results.Add([pscustomobject]@{Name=$name;Passed=$ok})
    Write-Host (('{0} {1}' -f $(if($ok){'PASS'}else{'FAIL'}),$name))
}
try {
    $remote=Join-Path $root 'disposable origin.git'
    [void](Run $git @('init','--bare','--initial-branch=main',$remote))
    $seed=Clone 'seed'
    Put $seed 'game.txt' 'base';Put $seed 'doors.txt' 'base';Put $seed 'staged.txt' 'baseline'
    Put $seed '.gitignore' "*.local`n"
    Commit $seed 'Shared base';$base=T $seed @('rev-parse','HEAD')
    [void](G $seed @('push','origin','main'))
    Put $seed 'game.txt' 'old published game';Put $seed 'doors.txt' 'old doors'
    [IO.File]::WriteAllBytes((Join-Path $seed 'capture.bin'),[byte[]](0..255))
    Commit $seed 'Old published main';$old=T $seed @('rev-parse','HEAD')
    [void](G $seed @('push','origin','main'))
    $clean=Clone 'old clean';$work=Clone 'old local work';$merge=Clone 'old interrupted merge'
    $ignored=Clone 'old ignored collision';$feature=Clone 'feature branch';$offline=Clone 'offline clone'

    Put $seed 'game.txt' 'current game';Put $seed 'doors.txt' 'current doors'
    Put $seed 'new-feature.txt' 'mind controller and five flares';Put $seed 'keep.local' 'tracked upstream'
    [void](G $seed @('rm','capture.bin'));[void](G $seed @('add','-f','keep.local'))
    Commit $seed 'Modern source tree'
    $tree=T $seed @('rev-parse','HEAD^{tree}')
    $modern=T $seed @('commit-tree',$tree,'-p',$base,'-m','Rewritten main fixture')
    # Force-push only into the disposable local bare fixture created above.
    if((T $seed @('remote','get-url','origin')) -ne $remote){throw 'Unsafe test remote'}
    [void](G $seed @('push','--force','origin',"${modern}:refs/heads/main"))

    [void](Repair $clean)
    $m=Meta $clean
    Check 'clean legacy clone reaches current main' ((T $clean @('rev-parse','HEAD')) -eq $modern -and !(T $clean @('status','--porcelain')))
    Check 'old published commits remain available in a private recovery ref' ((T $clean @('rev-parse',$m.Data.backupRef)) -eq $old)
    Check 'obsolete captures stay out of the current tree' (!(Test-Path -LiteralPath (Join-Path $clean 'capture.bin')) -and (T $clean @('show',"$($m.Data.backupRef):game.txt")) -eq 'old published game')
    Check 'normal pull works after recovery' ((G $clean @('pull','origin','main')).Code -eq 0)
    Check 'main tracks origin and pulls fast-forward only' ((T $clean @('config','pull.ff')) -eq 'only' -and (T $clean @('config','branch.main.merge')) -eq 'refs/heads/main')
    Check 'recovery refs are not ordinary push-all branches' (!(T $clean @('for-each-ref','--format=%(refname)','refs/heads/backup')))

    Put $work 'personal.txt' 'unpublished commit';Commit $work 'Personal work';$personal=T $work @('rev-parse','HEAD')
    Put $work 'older stash.txt' 'keep the existing stash';[void](G $work @('stash','push','--include-untracked','-m','Pre-existing stash'))
    $olderStash=T $work @('rev-parse','refs/stash')
    Put $work 'staged.txt' 'staged version';[void](G $work @('add','staged.txt'));$indexBlob=T $work @('rev-parse',':staged.txt')
    Put $work 'staged.txt' 'unstaged version'
    $unicode='untracked '+[char]0x2603+' note.bin';$bytes=[byte[]](0..255)
    [IO.File]::WriteAllBytes((Join-Path $work $unicode),$bytes)
    [void](Repair $work);$w=Meta $work
    Check 'unpublished commits are retained' ((T $work @('rev-parse',$w.Data.backupRef)) -eq $personal)
    Check 'uncommitted work has a durable stash ref' ($w.Data.workRef -and (T $work @('rev-parse',$w.Data.workRef)) -eq $w.Data.stash)
    Check 'pre-existing stashes are not removed' ((T $work @('stash','list','--format=%H')).Contains($olderStash))
    Check 'index blobs survive independently of the index file' ((T $work @('show',"$($w.Data.indexRef):$indexBlob")) -eq 'staged version')
    $restored=Join-Path $root 'restored personal work'
    [void](G $work @('worktree','add','--detach',$restored,$w.Data.backupRef))
    [void](G $restored @('stash','apply','--index',$w.Data.workRef))
    Check 'staged and unstaged versions restore separately' ((T $restored @('show',':staged.txt')) -eq 'staged version' -and [IO.File]::ReadAllText((Join-Path $restored 'staged.txt')) -eq 'unstaged version')
    Check 'untracked binary and Unicode filename restore byte-for-byte' ([Convert]::ToBase64String([IO.File]::ReadAllBytes((Join-Path $restored $unicode))) -eq [Convert]::ToBase64String($bytes))
    Check 'repaired main stays clean while recovered work is separate' (!(T $work @('status','--porcelain')) -and (T $restored @('rev-parse','HEAD')) -eq $personal)

    [void](G $merge @('config','pull.ff','true'))
    $conflict=G $merge @('pull','--no-rebase','origin','main') -AllowFailure
    Check 'fixture reproduces a real conflicted git pull' ($conflict.Code -ne 0 -and (Test-Path -LiteralPath (Join-Path $merge '.git/MERGE_HEAD')))
    Put $merge 'game.txt' 'hand-staged conflict resolution';[void](G $merge @('add','game.txt'))
    $manualBlob=T $merge @('rev-parse',':game.txt')
    Put $merge 'doors.txt' 'unsaved conflict editor content'
    $indexHash=(Get-FileHash -LiteralPath (Join-Path $merge '.git/index')).Hash
    [void](Repair $merge);$a=Meta $merge
    Check 'pending merge is cleared and main is current' (!(Test-Path -LiteralPath (Join-Path $merge '.git/MERGE_HEAD')) -and (T $merge @('rev-parse','HEAD')) -eq $modern)
    Check 'manual conflict-editor changes are backed up' ([IO.File]::ReadAllText((Join-Path $a.Directory 'worktree/doors.txt')) -eq 'unsaved conflict editor content')
    Check 'original conflict index is copied byte-for-byte' ((Get-FileHash -LiteralPath (Join-Path $a.Directory 'index')).Hash -eq $indexHash)
    [void](G $merge @('gc','--prune=now'))
    Check 'hand-staged conflict content survives Git garbage collection' ((T $merge @('show',"$($a.Data.indexRef):$manualBlob")) -eq 'hand-staged conflict resolution')
    Check 'recovered conflicted clone can pull normally' ((G $merge @('pull','origin','main')).Code -eq 0)

    Put $ignored 'keep.local' 'private ignored file'
    $blocked=Repair $ignored -AllowFailure
    Check 'ignored-file collision stops recovery instead of overwriting' ($blocked.Code -ne 0 -and [IO.File]::ReadAllText((Join-Path $ignored 'keep.local')) -eq 'private ignored file' -and (T $ignored @('rev-parse','HEAD')) -eq $old)
    [void](G $feature @('switch','-c','feature/personal'));Put $feature 'personal.txt' 'do not touch'
    $blocked=Repair $feature -AllowFailure
    Check 'feature branch and its local work are untouched' ($blocked.Code -ne 0 -and (T $feature @('branch','--show-current')) -eq 'feature/personal' -and [IO.File]::ReadAllText((Join-Path $feature 'personal.txt')) -eq 'do not touch')
    [void](G $feature @('switch','--detach',$old));$blocked=Repair $feature -AllowFailure
    Check 'detached checkout is refused' ($blocked.Code -ne 0 -and (T $feature @('rev-parse','HEAD')) -eq $old)
    Put $offline 'notes.txt' 'keep if fetch fails';[void](G $offline @('remote','set-url','origin',(Join-Path $root 'missing-origin.git')))
    $blocked=Repair $offline -AllowFailure
    Check 'failed fetch leaves local work and main unchanged' ($blocked.Code -ne 0 -and (T $offline @('rev-parse','HEAD')) -eq $old -and [IO.File]::ReadAllText((Join-Path $offline 'notes.txt')) -eq 'keep if fetch fails')

    $custom=Clone 'custom hooks';Put $custom '.git/hooks/pre-push' "#!/bin/sh`necho custom`nexit 0`n"
    $hookHash=(Get-FileHash -LiteralPath (Join-Path $custom '.git/hooks/pre-push')).Hash
    [void](Repair $custom)
    Check 'existing custom pre-push hook is preserved' ((Get-FileHash -LiteralPath (Join-Path $custom '.git/hooks/pre-push')).Hash -eq $hookHash)
    $customPath=Clone 'custom hook path';[void](G $customPath @('config','core.hooksPath','.custom-hooks'))
    [void](Repair $customPath)
    Check 'custom hooksPath is preserved' ((T $customPath @('config','core.hooksPath')) -eq '.custom-hooks' -and !(Test-Path -LiteralPath (Join-Path $customPath '.git/hooks/pre-push')))

    $current=Clone 'current protected clone';Put $current 'staged.txt' 'keep current edits'
    [void](Repair $current);[void](Repair $current)
    Check 'already-current repair is idempotent and keeps edits' ((T $current @('rev-parse','HEAD')) -eq $modern -and [IO.File]::ReadAllText((Join-Path $current 'staged.txt')) -eq 'keep current edits' -and !(Test-Path -LiteralPath (Join-Path $current '.git/recovery')))
    # Windows runners often have more than one Git installation on PATH.
    # The secondary executable must not be concatenated with the first path.
    $secondGit=Join-Path $root 'second Git installation'
    [void][IO.Directory]::CreateDirectory($secondGit)
    Copy-Item -LiteralPath $git -Destination (Join-Path $secondGit 'git.exe')
    $originalPath=$env:PATH
    try {
        $env:PATH=(Split-Path -Parent $git)+[IO.Path]::PathSeparator+$secondGit+[IO.Path]::PathSeparator+$originalPath
        $gitCandidates=@(Get-Command git -CommandType Application)
        $multipleGit=Repair $current -AllowFailure
        Check 'multiple Git installations use the first PATH match' ($gitCandidates.Count -gt 1 -and $multipleGit.Code -eq 0)
    } finally { $env:PATH=$originalPath }
    $hook=[IO.File]::ReadAllBytes((Join-Path $current '.git/hooks/pre-push'))
    Check 'installed hook has a valid BOM-free LF shell header' ($hook[0] -eq 35 -and $hook[1] -eq 33 -and !($hook -contains 13))
    $force=G $current @('push','--force','origin',"${old}:refs/heads/main") -AllowFailure
    Check 'real force-push of main is blocked by the installed hook' ($force.Code -ne 0 -and $force.Error.Contains('BREACH: refusing to rewrite main history') -and (T $remote @('rev-parse','refs/heads/main')) -eq $modern)
    $delete=G $current @('push','origin',':refs/heads/main') -AllowFailure
    Check 'real main deletion is blocked by the installed hook' ($delete.Code -ne 0 -and $delete.Error.Contains('BREACH: refusing to delete main') -and (T $remote @('rev-parse','refs/heads/main')) -eq $modern)
    [void](G $current @('push','origin',"${old}:refs/heads/topic"))
    Check 'feature-branch force updates remain available' ((G $current @('push','--force','origin',"${base}:refs/heads/topic")).Code -eq 0)
    [void](G $current @('restore','staged.txt'));Put $current 'next.txt' 'normal later update';Commit $current 'Normal follow-up'
    Check 'normal fast-forward main push is allowed' ((G $current @('push','origin','main')).Code -eq 0)
    Check 'later normal git pull works without rerunning recovery' ((G $clean @('pull','origin','main')).Code -eq 0 -and [IO.File]::ReadAllText((Join-Path $clean 'next.txt')) -eq 'normal later update')
} catch {
    Check ('Unexpected failure: '+$_.Exception.Message) $false
}
$passed=@($results | Where-Object Passed).Count
$failed=@($results | Where-Object {!$_.Passed}).Count
[IO.File]::WriteAllText((Join-Path $root 'results.json'),($results | ConvertTo-Json -Depth 4),$utf8)
Write-Host "Recovery tests: $passed passed, $failed failed. Fixtures: $root"
if($failed){exit 1}
