# Recovering main after the history cleanup

Main's history was force-rewritten while graphics captures and logs were removed.
The last original published tip was `753652f541411c6ae7432ff96233c23acc268318`.
Its rewritten equivalent is `a1fa612138ad8b848fd1f2c56c80e766ae7be9b2`, followed
by cleanup commit `e307551e18278a6777e9ccd53d36e5e2c5890603`.
Their game source is identical outside `docs/images/graphics/`; the cleanup
also adds that directory to `.gitignore`.

Old clones therefore have different commit ancestry even when they contain the
same game changes. A normal merge can produce hundreds of duplicate additions
and conflicts. Reattaching the original history would retain roughly 3.4 GB of
removed blobs. This repair keeps the cleaned upstream history.

## One-time recovery for existing developers

Run **repair-main.bat** from the game folder while checked out on **main**.
It also handles an interrupted `git pull` merge. No game rebuild is needed for
the Git repair itself.

If the conflicted clone cannot pull the new script, open PowerShell in its game
folder and retrieve only the script after this PR has been merged:

```powershell
git fetch origin main
if ($LASTEXITCODE -ne 0) { throw 'Fetch failed' }
$repairScript = Join-Path $env:TEMP 'breach-repair-main.ps1'
$repairSource = git show origin/main:repair-main.ps1
if ($LASTEXITCODE -ne 0) { throw 'Recovery script is not on main yet' }
$repairSource | Set-Content -LiteralPath $repairScript -Encoding UTF8
powershell.exe -NoProfile -ExecutionPolicy Bypass -File $repairScript -Repository (Get-Location).Path
```

Before moving local main, the script:

1. Fetches the current upstream main and checks the active branch/operation.
2. Saves the old commit in `refs/breach-recovery/<stamp>/head`.
3. Copies changed files, the original index, merge metadata and a binary patch
   into the Git directory's `recovery/<stamp>/` folder. File hashes are verified.
   Changed staged blobs and incoming merge parents get private recovery refs so
   Git garbage collection cannot remove them.
4. Aborts the interrupted merge. Remaining staged, unstaged and untracked work
   is saved in a stash and a separate private recovery ref.
5. Checks out upstream main with ignored-file overwrite protection, then points
   local main at that verified checkout and restores its upstream tracking.

Saved work is **not automatically reapplied onto main**; that would recreate
conflicts. No remote branch is rewritten, and no `reset --hard` or `git clean`
is used. Feature branches, detached checkouts, rebases and cherry-picks are
refused. If Git cannot abort a merge or safely check out a file, recovery stops
with the backup location. Existing custom hooks are preserved.

After successful recovery, the normal command works again:

```powershell
git pull origin main
```

The script sets repository-local `pull.ff=only` and disables rebasing for main.
Future divergence stops with an error instead of starting another large merge.
Every affected clone must run the recovery once; a PR cannot change another
developer's local refs, index, saved edits or Git configuration.

## Recovering saved personal work

Open the printed `recovery.json` file. It records `backupRef`, optional `workRef`,
the old and new commits, and file hashes. To resume work separately from main:

```powershell
git switch -c recovered-work refs/breach-recovery/<stamp>/head
git stash apply --index refs/breach-recovery/<stamp>/work
```

Only run the second command when `workRef` is present. Pre-existing stashes are
left alone. Manual conflict resolutions are also in `worktree/`, the saved
index, `index-stages.z`, and `indexRef`; do not replace the repaired main's index
with the saved conflicted index. Cherry-pick or reimplement the personal changes
onto a new feature branch from current main, then submit a PR.

Private recovery refs do not get included by ordinary `git push --all`. Keep
backups local; pushing a mirror or the old history would bring the captures back.

## Preventing another rewrite

When the default hook location is available, recovery installs a local
`pre-push` guard that rejects non-fast-forward updates and deletion of main.
Normal main pushes and feature-branch rebases remain available. A custom
`core.hooksPath` or pre-existing hook is preserved with a notice.

Local hooks can be bypassed with `--no-verify` and do not protect unconfigured
clones. Repository-wide prevention requires the owner to enable a rule for main
that blocks force pushes and deletion. The current account has push access but
no administrator access; the rulesets API also reports that the private
repository's current plan does not support that feature. Those server settings
cannot be changed by merging this PR.

CI runs the recovery integration tests and reports a forced push to main when
GitHub includes one in the push event. That alert detects a rewrite after the
event; it is not a substitute for server-side protection.

## Validation

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/test-main-recovery.ps1
```

Tests use disposable local bare repositories and real clones. They cover a
rewritten main, an actual conflicted pull, local commits, existing stashes,
staged versus unstaged edits, binary files and Unicode filenames, conflict index
recovery after garbage collection, ignored-file collisions, idempotence, custom
hooks, multiple Git installations, failed fetches, and actual accepted/rejected pushes. No game assets or
shared remote branches are modified by the tests.

Validation on Windows PowerShell 5.1: **33 checks passed**. The repair was also
run on the original affected checkout with 137 unresolved merge paths. Its old
commits, index and working files were preserved, main became clean at the
upstream commit, and an ordinary `git pull origin main` completed successfully.

Windows tool discovery also selects the first executable on PATH. This fixes
the build's compiler/cache lookup on PCs and CI runners with multiple toolchains,
where PowerShell previously combined several paths into an invalid command.
