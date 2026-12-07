[CmdletBinding()]
param(
    [string]$Repository = (Get-Location).Path,
    [ValidatePattern('^[A-Za-z0-9_.-]+$')][string]$Remote = 'origin'
)

# Recover a main checkout after rewritten upstream history. Never force-push,
# reset --hard, delete local work, or replace an existing custom hook.
Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'
$backup = $null
$utf8 = New-Object Text.UTF8Encoding($false)
$git = (Get-Command git -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$repo = (Resolve-Path -LiteralPath $Repository -ErrorAction Stop).Path

function Quote-Argument([string]$Value) {
    '"' + (($Value -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"'
}
function Invoke-Git([string[]]$Arguments, [switch]$AllowFailure, [string]$InputText) {
    $start = New-Object Diagnostics.ProcessStartInfo
    $start.FileName = $git
    $start.Arguments = ((@('-C', $repo) + $Arguments | ForEach-Object { Quote-Argument $_ }) -join ' ')
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.RedirectStandardInput = $true
    $start.StandardOutputEncoding = $utf8
    $start.StandardErrorEncoding = $utf8
    $start.EnvironmentVariables['GIT_TERMINAL_PROMPT'] = '0'
    $start.EnvironmentVariables['GCM_INTERACTIVE'] = 'never'
    $process = New-Object Diagnostics.Process
    $process.StartInfo = $start
    try {
        [void]$process.Start()
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        if ($InputText) { $process.StandardInput.Write($InputText) }
        $process.StandardInput.Close()
        $process.WaitForExit()
        $result = [pscustomobject]@{ Code=$process.ExitCode; Text=$stdout.Result; Error=$stderr.Result }
        if ($result.Code -ne 0 -and !$AllowFailure) {
            throw ('git {0} failed ({1}): {2}' -f $Arguments[0], $result.Code, $result.Error.Trim())
        }
        return $result
    } finally { $process.Dispose() }
}
function Git-Text([string[]]$Arguments) { (Invoke-Git $Arguments).Text.Trim() }
function Git-Path([string]$Name) {
    $path = Git-Text @('rev-parse','--git-path',$Name)
    if (![IO.Path]::IsPathRooted($path)) { $path = Join-Path $repo $path }
    [IO.Path]::GetFullPath($path)
}
function Status-Text { (Invoke-Git @('status','--porcelain=v1','-z','--untracked-files=all')).Text }
function Save-Manifest { [IO.File]::WriteAllText((Join-Path $backup 'recovery.json'), ($manifest | ConvertTo-Json -Depth 6), $utf8) }
function Set-PullSafety {
    [void](Invoke-Git @('branch','--set-upstream-to',"$Remote/main",'main'))
    [void](Invoke-Git @('config','--local','pull.ff','only'))
    [void](Invoke-Git @('config','--local','branch.main.rebase','false'))
    [void](Invoke-Git @('config','--local','fetch.showForcedUpdates','true'))

    $customPath = Invoke-Git @('config','--get','core.hooksPath') -AllowFailure
    if ($customPath.Code -eq 0) {
        Write-Warning 'Custom core.hooksPath preserved. Add the main force-push guard to your existing hooks separately.'
        return
    }
    $hook = Join-Path $common 'hooks/pre-push'
    $marker = '# BREACH main-history-guard v1'
    if ((Test-Path -LiteralPath $hook) -and !([IO.File]::ReadAllText($hook).Contains($marker))) {
        Write-Warning 'Existing pre-push hook preserved. It has not been replaced.'
        return
    }
    $guard = @'
#!/bin/sh
# BREACH main-history-guard v1
# Protect main only. Feature-branch rebases remain available.
while read -r local_ref local_sha remote_ref remote_sha
do
    [ "$remote_ref" = "refs/heads/main" ] || continue
    case "$local_sha" in
        *[!0]*) ;;
        *) echo "BREACH: refusing to delete main." >&2; exit 1 ;;
    esac
    case "$remote_sha" in
        *[!0]*)
            if ! git merge-base --is-ancestor "$remote_sha" "$local_sha" 2>/dev/null; then
                echo "BREACH: refusing to rewrite main history. Fetch main and use a feature-branch pull request." >&2
                exit 1
            fi ;;
    esac
done
exit 0
'@
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $hook))
    [IO.File]::WriteAllText($hook, ($guard.Replace("`r`n","`n") + "`n"), $utf8)
    Write-Host 'Installed the local main force-push/deletion guard.'
}

try {
    $repo = [IO.Path]::GetFullPath((Git-Text @('rev-parse','--show-toplevel')))
    $branch = Invoke-Git @('symbolic-ref','--quiet','--short','HEAD') -AllowFailure
    if ($branch.Code -ne 0 -or $branch.Text.Trim() -ne 'main') {
        throw 'Run this command on main. Feature branches and detached checkouts are left untouched.'
    }
    foreach ($operation in @('rebase-merge','rebase-apply','CHERRY_PICK_HEAD','REVERT_HEAD','BISECT_LOG')) {
        if (Test-Path -LiteralPath (Git-Path $operation)) {
            throw "Finish or abort the existing $operation operation first. No recovery changes were made."
        }
    }
    $common = Git-Text @('rev-parse','--git-common-dir')
    if (![IO.Path]::IsPathRooted($common)) { $common = Join-Path $repo $common }
    $common = [IO.Path]::GetFullPath($common)
    $remoteRef = "refs/remotes/$Remote/main"
    Write-Host "Fetching $Remote/main for $repo"
    [void](Invoke-Git @('fetch','--no-tags',$Remote,"+refs/heads/main:$remoteRef"))
    $target = Git-Text @('rev-parse',"$remoteRef^{commit}")
    $head = Git-Text @('rev-parse','HEAD')
    $merging = Test-Path -LiteralPath (Git-Path 'MERGE_HEAD')
    if ($head -eq $target -and !$merging) {
        Set-PullSafety
        Write-Host 'main is already current. Existing local edits were left in place.'
        exit 0
    }

    $stamp = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [guid]::NewGuid().ToString('N').Substring(0,8)
    $savedRef = "refs/breach-recovery/$stamp/head"
    $backup = Join-Path $common "recovery/$stamp"
    [void][IO.Directory]::CreateDirectory((Join-Path $backup 'worktree'))
    [void](Invoke-Git @('update-ref',$savedRef,$head))
    $status = Status-Text
    $manifest = [ordered]@{
        repository=$repo; remote=$Remote; originalHead=$head; target=$target
        backupRef=$savedRef; workRef=$null; indexRef=$null; stash=$null; mergeHeads=@()
        mergeInProgress=$merging; completed=$false; files=@()
    }
    Save-Manifest
    [IO.File]::WriteAllText((Join-Path $backup 'status.z'), $status, $utf8)
    $indexStages = (Invoke-Git @('ls-files','--stage','-z')).Text
    [IO.File]::WriteAllText((Join-Path $backup 'index-stages.z'), $indexStages, $utf8)
    foreach ($name in @('index','MERGE_HEAD','MERGE_MSG','MERGE_MODE','ORIG_HEAD','MERGE_AUTOSTASH','AUTO_MERGE')) {
        $source = Git-Path $name
        if (Test-Path -LiteralPath $source -PathType Leaf) { Copy-Item -LiteralPath $source -Destination (Join-Path $backup $name) }
    }
    $autostash = Invoke-Git @('rev-parse','--verify','--quiet','MERGE_AUTOSTASH') -AllowFailure
    if ($autostash.Code -eq 0) { [void](Invoke-Git @('update-ref',"refs/breach-recovery/$stamp/autostash",$autostash.Text.Trim())) }
    if ($merging) {
        $manifest.mergeHeads = @([IO.File]::ReadAllLines((Git-Path 'MERGE_HEAD')))
        for ($i=0; $i -lt $manifest.mergeHeads.Count; ++$i) {
            [void](Invoke-Git @('update-ref',"refs/breach-recovery/$stamp/merge-parent-$i",$manifest.mergeHeads[$i]))
        }
    }
    $autoMerge = Invoke-Git @('rev-parse','--verify','--quiet','AUTO_MERGE') -AllowFailure
    if ($autoMerge.Code -eq 0) { [void](Invoke-Git @('update-ref',"refs/breach-recovery/$stamp/auto-merge",$autoMerge.Text.Trim())) }

    # Porcelain -z preserves spaces, Unicode and rename source/destination names.
    $paths = New-Object 'Collections.Generic.HashSet[string]'
    $entries = $status.Split([char]0)
    for ($i=0; $i -lt $entries.Length; ++$i) {
        if (!$entries[$i]) { continue }
        $record = $entries[$i]
        if ($record.Length -lt 4) { throw 'Invalid Git status record; refusing to alter the checkout.' }
        [void]$paths.Add($record.Substring(3))
        if ($record.Substring(0,2) -match '[RC]') { ++$i; [void]$paths.Add($entries[$i]) }
    }
    $prefix = $repo.TrimEnd('\','/') + [IO.Path]::DirectorySeparatorChar
    $files = @()
    foreach ($path in $paths) {
        $source = [IO.Path]::GetFullPath((Join-Path $repo $path))
        if (!$source.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) { throw "Unsafe repository path: $path" }
        if (!(Test-Path -LiteralPath $source -PathType Leaf)) { continue }
        if ((Get-Item -LiteralPath $source -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Back up the changed symbolic link manually before recovery: $path"
        }
        $destination = Join-Path (Join-Path $backup 'worktree') $path
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $destination))
        Copy-Item -LiteralPath $source -Destination $destination
        $hash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
        if ($hash -ne (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash) { throw "Backup verification failed: $path" }
        $files += [pscustomobject]@{path=$path;sha256=$hash}
    }
    $manifest.files = $files
    # An index file alone cannot keep hand-staged blobs alive after Git GC.
    # Retain changed index objects in a small recovery tree, including all
    # conflict stages. Private refs are not included by git push --all.
    $objects = New-Object 'Collections.Generic.HashSet[string]'
    foreach ($entry in $indexStages.Split([char]0)) {
        if (!$entry) { continue }
        $tab = $entry.IndexOf([char]9)
        if ($tab -lt 0 -or !$paths.Contains($entry.Substring($tab+1))) { continue }
        $fields = $entry.Substring(0,$tab).Split(' ')
        if ($fields[0] -ne '160000') { [void]$objects.Add($fields[1]) }
    }
    if ($objects.Count) {
        $treeInput = (($objects | Sort-Object | ForEach-Object { "100644 blob $_`t$_" }) -join "`n") + "`n"
        $tree = (Invoke-Git @('mktree') -InputText $treeInput).Text.Trim()
        $manifest.indexRef = "refs/breach-recovery/$stamp/index"
        [void](Invoke-Git @('update-ref',$manifest.indexRef,$tree))
    }
    [void](Invoke-Git @('diff','--binary',"--output=$(Join-Path $backup 'worktree.patch')",'HEAD'))
    Save-Manifest
    if ((Status-Text) -cne $status) { throw 'The working tree changed during backup. Retry after other edits finish.' }
    if ((Invoke-Git @('ls-files','--stage','-z')).Text -cne $indexStages) { throw 'The staged content changed during backup. Recovery stopped.' }
    foreach ($file in $files) {
        if ($file.sha256 -ne (Get-FileHash -LiteralPath (Join-Path $repo $file.path) -Algorithm SHA256).Hash) {
            throw "File changed during backup: $($file.path). Recovery stopped."
        }
    }
    Write-Host "Backup verified: $backup"
    Write-Host "Original commits: $savedRef"
    if ($merging) { [void](Invoke-Git @('merge','--abort')) }
    if (Status-Text) {
        $beforeStash = Invoke-Git @('rev-parse','--verify','--quiet','refs/stash') -AllowFailure
        [void](Invoke-Git @('stash','push','--include-untracked','--message',"BREACH main recovery $stamp"))
        $manifest.stash = Git-Text @('rev-parse','refs/stash')
        if ($manifest.stash -eq $beforeStash.Text.Trim()) { throw 'Git did not create a new stash. Recovery stopped before moving main.' }
        $manifest.workRef = "refs/breach-recovery/$stamp/work"
        [void](Invoke-Git @('update-ref',$manifest.workRef,$manifest.stash))
        Save-Manifest
        Write-Host "Uncommitted work saved in stash and $($manifest.workRef)"
    }
    if (Status-Text) { throw 'The checkout is not clean after saving work; main has not been moved.' }

    # A normal checkout protects ignored/untracked collisions. Only after it
    # succeeds do we move the local main ref; the old ref remains backed up.
    [void](Invoke-Git @('switch','--no-overwrite-ignore','--detach',$target))
    [void](Invoke-Git @('branch','--force','main',$target))
    [void](Invoke-Git @('switch','--no-overwrite-ignore','main'))
    Set-PullSafety
    $manifest.completed = $true
    Save-Manifest
    Write-Host 'Recovered main. Normal git pull origin main now uses fast-forward-only updates.'
    Write-Host "Local commits and saved edits remain available through $savedRef and $backup"
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    if ($backup) { [Console]::Error.WriteLine("Recovery records and saved files: $backup") }
    exit 1
}
