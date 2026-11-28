[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Repo,
    [string]$Revision='HEAD',
    [switch]$CheckOnly,
    [string]$PortDir=(Join-Path $PSScriptRoot 'Porting-NVIDIA'),
    [string]$BuildRoot=(Join-Path $env:LOCALAPPDATA 'VIctory Wide\forks')
)
$ErrorActionPreference='Stop'
function Run-Git([string]$Tree,[string[]]$Arguments) {
    & git -C $Tree @Arguments
    if ($LASTEXITCODE) { throw "Git failed ($LASTEXITCODE) in $Tree. Active host selection is unchanged." }
}
function Test-Patch([string[]]$Options) {
    $ErrorActionPreference='Continue'
    & git -C $tree apply --check --whitespace=nowarn @Options $bridge 2>$null
    return ($LASTEXITCODE -eq 0)
}
if ($Repo -match '^https://') {
    $url=[uri]$Repo
    if (!$url.Host -or $url.UserInfo -or $Revision.StartsWith('-')) { throw 'Use an HTTPS clone URL without embedded credentials and a valid Git revision.' }
    $hash=[Security.Cryptography.SHA256]::Create()
    try { $key=[BitConverter]::ToString($hash.ComputeHash([Text.Encoding]::UTF8.GetBytes($url.AbsoluteUri))).Replace('-','') }
    finally { $hash.Dispose() }
    $mirror=Join-Path $BuildRoot ('repositories\'+$key)
    [IO.Directory]::CreateDirectory($mirror) | Out-Null
    $fetchLock=[IO.File]::Open((Join-Path $mirror 'fetch.lock'),'OpenOrCreate','ReadWrite','None')
    try {
        $repoPath=Join-Path $mirror 'repo.git'
        if (!(Test-Path -LiteralPath (Join-Path $repoPath 'HEAD'))) { Run-Git $mirror @('init','--bare',$repoPath) }
        Run-Git $repoPath @('fetch','--depth','1','--no-tags','--',$url.AbsoluteUri,$Revision)
        $commit=(Run-Git $repoPath @('rev-parse','--verify','FETCH_HEAD^{commit}')).Trim()
        # A permanent revision ref makes a shallow clone usable during concurrent switches.
        Run-Git $repoPath @('update-ref',"refs/heads/port-$commit",$commit)
        Run-Git $repoPath @('symbolic-ref','HEAD',"refs/heads/port-$commit")
    } finally { $fetchLock.Dispose() }
} else {
    $repoPath=(Resolve-Path -LiteralPath $Repo).Path
    $commit=(Run-Git $repoPath @('rev-parse','--verify','--end-of-options',"$Revision^{commit}")).Trim()
}
if ($commit -notmatch '^[0-9a-f]{40,64}$') { throw 'Could not identify an exact source revision.' }
$bridge=(Resolve-Path -LiteralPath (Join-Path $PortDir 'victory-wide.patch')).Path
$patchId=(Get-FileHash -LiteralPath $bridge).Hash.Substring(0,12)
$cache=Join-Path $BuildRoot "$commit-$patchId"
$tree=Join-Path $cache 'source'
$build=Join-Path $cache 'target'
$exe=Join-Path $build 'x86_64-pc-windows-msvc\release\victory.exe'
[IO.Directory]::CreateDirectory($cache) | Out-Null
$lock=[IO.File]::Open((Join-Path $cache 'port.lock'),'OpenOrCreate','ReadWrite','None')
try {
    if ((Test-Path -LiteralPath $exe) -and (Test-Path -LiteralPath (Join-Path $cache 'built.ok')) -and !$CheckOnly) {
        Write-Output $exe; return
    }
    if (!(Test-Path -LiteralPath $tree)) {
        $cloneArgs=@('clone','--no-hardlinks','--no-checkout')
        if ($Repo -match '^https://') { $cloneArgs+=@('--branch',"port-$commit") }
        Run-Git $repoPath ($cloneArgs+@('--',$repoPath,$tree))
        Run-Git $tree @('checkout','--detach',$commit)
    }
    if ((Run-Git $tree @('rev-parse','HEAD')).Trim() -ne $commit) { throw "Unexpected revision in $tree" }
    if (Run-Git $tree @('ls-files','-u')) { throw "Resolve the existing port conflicts in $tree, then stage the resolutions and retry." }
    $ready=Join-Path $cache 'bridge.ready'
    if (!(Test-Path -LiteralPath $ready)) {
        if (!(Test-Patch @('--reverse'))) {
            if (Test-Patch @()) {
                Run-Git $tree @('apply','--index','--whitespace=nowarn',$bridge)
            } else {
                $base=Join-Path $PortDir 'base'
                foreach ($blob in Get-ChildItem -LiteralPath $base -File) {
                    $object=(Run-Git $tree @('hash-object','-w','--no-filters','--',$blob.FullName)).Trim()
                    if ($object -ne $blob.Name) { throw "Damaged porting base file $($blob.Name)" }
                }
                # Write the marker before a three-way merge so a human can resolve
                # conflicting files, git add them, and resume in the same copy.
                [IO.File]::WriteAllText($ready,$commit)
                & git -C $tree apply --3way --whitespace=nowarn $bridge
                if ($LASTEXITCODE) {
                    if (!(Run-Git $tree @('ls-files','-u'))) { [IO.File]::Delete($ready) }
                    throw "This revision needs a manual bridge port. See README-Adapter.md. Isolated checkout: $tree"
                }
            }
        }
        [IO.File]::WriteAllText($ready,$commit)
    }
    if ($CheckOnly) { Write-Output "Source check passed in $tree. The engine still needs a build and runtime test."; return }
    Push-Location -LiteralPath $tree
    try {
        $features = if (Test-Path -LiteralPath (Join-Path $tree 'crates/victory-gpu/src/host/menu/shared.rs')) { @('--features','diagnostics') } else { @() }
        & cargo build @features --locked --release -p victory --target x86_64-pc-windows-msvc --target-dir $build -j 3
        if ($LASTEXITCODE) { throw "Build failed. The current host selection is unchanged. Checkout: $tree" }
    } finally { Pop-Location }
    Write-Output $exe
    [IO.File]::WriteAllText((Join-Path $cache 'built.ok'),$commit)
} finally { $lock.Dispose() }

