<#
  Which ctest entries a change needs, for "build.bat <config> test changed".

  Prints one word: "all", or "skip-rmg" when nothing the map generator's slow entries test has
  changed since this branch left main (committed, uncommitted or untracked). The rmg label holds the
  generator's slow tests and the money sweep, 400 of ctest's 865 s on 2026-12-11; every other entry
  runs either way, about a minute side by side.

  The generator counts as changed when a file named RandomMap* or the map writer it calls changed, when
  the test harness or the build did, or when a changed line of test_gameengine.cpp names the generator
  or one of its modes. Outside a git checkout, or with no main to compare with, the answer is "all".
#>
param([string]$Root = (Join-Path $PSScriptRoot '..\..\..'))

$generatorPaths = 'RandomMap|MapReaderWriter|Tests/test_main\.cpp|Tests/test_harness\.h|CMakeLists\.txt|build\.bat|Tools/changed-tests\.ps1'
$generatorLines = 'RMG|RandomMap|Aod|Koth|Lane|theRMGParse'

function Get-GitLines([string[]]$arguments)
{
	$output = & git -C $Root @arguments 2>$null
	if ($LASTEXITCODE -ne 0) { return $null }
	return @($output)
}

$base = @(Get-GitLines @('merge-base', 'HEAD', 'main'))
if ($base.Count -eq 0 -or [string]::IsNullOrEmpty($base[0]))
{
	'all'
	exit 0
}
$base = [string]$base[0]

$changed = @(Get-GitLines @('diff', '--name-only', $base)) + @(Get-GitLines @('ls-files', '--others', '--exclude-standard'))
$generatorFiles = @($changed | Where-Object { $_ -match $generatorPaths })
if ($generatorFiles.Count -gt 0)
{
	[Console]::Error.WriteLine("[changed-tests] generator or build changed: $($generatorFiles -join ', ')")
	'all'
	exit 0
}

$testLines = @(Get-GitLines @('diff', '-U0', $base, '--', 'GeneralsMD/Code/Tests/test_gameengine.cpp') |
	Where-Object { $_ -match '^[+-][^+-]' -and $_ -match $generatorLines })
if ($testLines.Count -gt 0)
{
	[Console]::Error.WriteLine("[changed-tests] test_gameengine.cpp changed a generator test")
	'all'
	exit 0
}

[Console]::Error.WriteLine("[changed-tests] the map generator is unchanged since main: its slow entries are left out")
'skip-rmg'
