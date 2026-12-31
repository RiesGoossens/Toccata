# Installs, opens a score, updates and uninstalls, the way a user would. For the build machine:
# it uses the real folders of the current user.
param([Parameter(Mandatory)] [string] $Setup, [Parameter(Mandatory)] [string] $Version)
$ErrorActionPreference = "Stop"

$app = "$env:LOCALAPPDATA\Programs\Toccata"
$data = "$env:LOCALAPPDATA\Toccata"
$shortcut = "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Toccata.lnk"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$env:TOCCATA_AUDIO = "null"

function Check([bool] $ok, [string] $what) {
    if (-not $ok) { throw "Failed: $what" }
    Write-Output "ok: $what"
}
# Returns the exit code.
function Run([string] $file, [string[]] $arguments) {
    $process = Start-Process $file -ArgumentList $arguments -PassThru
    $null = $process.Handle
    if (-not $process.WaitForExit(180000)) { $process.Kill(); throw "$file did not finish in time." }
    $process.ExitCode
}
$silent = "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART"

# Qt keeps a cache in the data folder for any copy of Toccata that ran here, which does not matter.
$found = @($app; Get-ChildItem $data -ErrorAction SilentlyContinue | Where-Object Name -ne "cache" | ForEach-Object FullName) | Where-Object { Test-Path $_ }
if ($found) { throw "Toccata is on this computer already, and this test would change it: $($found -join ', ')" }

Check ((Run $Setup $silent) -eq 0) "installs without questions"
Check (Test-Path "$app\Toccata.exe") "is in the user's own programs folder"
Check (Test-Path $shortcut) "is in the Start menu"
Check ((Get-Item "$app\Toccata.exe").VersionInfo.ProductVersion -eq $Version) "the program file says version $Version"
$code = Run "$app\Toccata.exe" "--smoke-test"
Check ($code -in 0, 4) "starts (exit code $code)" # 4: this computer has no printer

# Double-click a score.
$score = "$env:RUNNER_TEMP\my song.toccata"
Copy-Item "$PSScriptRoot\..\tests\data\version1.toccata" $score
Start-Process $score
$open = $null
for ($i = 0; $i -lt 60 -and -not ($open -and $open.MainWindowTitle -like "my song*"); ++$i) {
    Start-Sleep -Milliseconds 500
    $open = Get-Process Toccata -ErrorAction SilentlyContinue
}
Check ($open -and $open.MainWindowTitle -like "my song*") "a double click opens a score: '$($open.MainWindowTitle)'"

Check ((Run $Setup $silent) -ne 0) "does not update while Toccata is open"
Check (-not $open.HasExited) "leaves the open Toccata alone"
$null = $open.CloseMainWindow()
Check ($open.WaitForExit(20000)) "Toccata closes"

# An update over an older version, with work that must stay.
New-Item -ItemType Directory "$data\recovery" -Force | Out-Null
Set-Content "$data\recovery\work.toccata" "unsaved work"
Add-Content "$data\settings.ini" "zoom=125"
$settings = Get-Content "$data\settings.ini" -Raw
Set-Content "$app\old.dll" "from an older version"
Set-Content "$app\qml\old.qml" "from an older version"
Check ((Run $Setup $silent) -eq 0) "installs over the older version"
Check (-not (Test-Path "$app\old.dll") -and -not (Test-Path "$app\qml\old.qml")) "an update removes old program files"
Check ((Test-Path "$app\Toccata.exe") -and (Test-Path "$app\qml\QtQuick")) "an update puts the new ones in place"

# The uninstaller starts a copy of itself and may return before that is done.
Check ((Run "$app\unins000.exe" $silent) -eq 0) "uninstalls"
for ($i = 0; $i -lt 60 -and (Test-Path $app); ++$i) { Start-Sleep -Milliseconds 500 }
Check (-not (Test-Path $app)) "leaves no program files"
Check (-not (Test-Path $shortcut)) "leaves no shortcut"
Check (-not (Test-Path "HKCU:\Software\Classes\Toccata.Score")) "leaves no file type"
Check ((Get-Content "$data\settings.ini" -Raw) -eq $settings) "settings are still there"
Check ((Get-Content "$data\recovery\work.toccata") -eq "unsaved work") "unsaved work is still there"
Check (Test-Path $score) "the score is still there"
