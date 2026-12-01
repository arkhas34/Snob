# Snob 1.2 Windows smoke tests (Windows PowerShell 5.1+; no Python needed).
# Run from Snob/snob: powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\windows_smoke.ps1 -Exe .\Release\snob.exe
param([string]$Exe = '.\Release\snob.exe')
$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$Root = Join-Path ([IO.Path]::GetTempPath()) ('snob-win-test-' + [Guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($Root) | Out-Null
$NameRules = 'name=\b[_A-Za-z][_0-9A-Za-z]*' + "`n" + 'keyword=\b(int|return|void|char)\b' + "`n"
$Passed = 0
$Success = $false

function Put([string]$Path, [string]$Text) {
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path)) | Out-Null
    [IO.File]::WriteAllText($Path, $Text, $script:Utf8NoBom)
}
function Read([string]$Path) { [IO.File]::ReadAllText($Path) }
function Check([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}
function Run([string]$Source, [string]$Target, [bool]$ExpectSuccess = $true, [bool]$PreserveLines = $false) {
    # Windows PowerShell 5.1 can promote redirected native stderr to an
    # error record; don't mistake an expected nonzero exit for a script error.
    $oldPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        if ($PreserveLines) {
            $result = & $script:Exe $Source $Target '--preserve-lines' 2>&1 | Out-String
        } else {
            $result = & $script:Exe $Source $Target 2>&1 | Out-String
        }
        $exit = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = $oldPreference }
    if (($exit -eq 0) -ne $ExpectSuccess) {
        throw ("Unexpected Snob exit code $exit`n" + $result)
    }
}
function Passed([string]$Description) {
    $script:Passed++
    Write-Host ("PASS {0}: {1}" -f $script:Passed, $Description)
}
function NL([string]$Text) { return $Text.Replace("`r`n", "`n").Replace("`r", "`n") }

try {
    # 1: mapping, inherited configuration, no match, empty input.
    $src = Join-Path $Root 'one\src'; $dst = Join-Path $Root 'one\dst'
    Put (Join-Path $src 'dotc.snob') $NameRules
    Put (Join-Path $src 'first.c') "int alpha = 1;`nint beta = alpha;`n"
    Put (Join-Path $src 'sub\second.c') "int gamma = alpha;`n"
    Put (Join-Path $src 'sub\nothing.c') "12345`n"
    Put (Join-Path $src 'sub\empty.c') ''
    Run $src $dst
    $map = Read (Join-Path $dst 'projmap.snob')
    $m = [regex]::Match($map, '(?m)^(C[0-9A-F]{8}) : alpha\r?$')
    Check $m.Success 'Missing alpha mapping'
    Check ((Read (Join-Path $dst 'first.c')).Contains($m.Groups[1].Value)) 'First alpha reference not renamed'
    Check ((Read (Join-Path $dst 'sub\second.c')).Contains($m.Groups[1].Value)) 'Cross-file alpha reference differs'
    Check ((NL (Read (Join-Path $dst 'sub\nothing.c'))) -eq "12345`n") 'No-match EOF corrupted'
    Check ((NL (Read (Join-Path $dst 'sub\empty.c'))) -eq "`n") 'Empty input normalization changed'
    Passed 'mapping, directory traversal, no-match and empty-file handling'

    # 2: API preservation and C string copy rule.
    $src = Join-Path $Root 'two\src'; $dst = Join-Path $Root 'two\dst'
    Put (Join-Path $src 'dotc.snob') ($NameRules + 'string="(?:\\[\s\S]|[^"\\])*"' + "`n")
    Put (Join-Path $src 'doth.snob') $NameRules
    Put (Join-Path $src 'APIfiles.snob') "api.h`n"
    Put (Join-Path $src 'api.h') "int public_api(int input);`n"
    Put (Join-Path $src 'impl.c') ('int private_name; int public_api(int input) { return private_name; }' + "`n" + 'char* s = "literal alpha";' + "`n")
    Run $src $dst
    $out = Read (Join-Path $dst 'impl.c')
    Check $out.Contains('public_api') 'API identifier renamed'
    Check (-not $out.Contains('private_name')) 'Private identifier not renamed'
    Check $out.Contains('"literal alpha"') 'Literal string changed'
    Passed 'API-name preservation and literal strings'

    # 3: embedded-name substitution inside a quoted string.
    $src = Join-Path $Root 'three\src'; $dst = Join-Path $Root 'three\dst'
    Put (Join-Path $src 'dotc.snob') ($NameRules + 'string="(?:\\[\s\S]|[^"\\])*" name=(?<=\$)[_A-Za-z][_0-9A-Za-z]*' + "`n")
    Put (Join-Path $src 'string.c') ('char* s = "hello $alpha and $beta!";' + "`n")
    Run $src $dst
    $out = Read (Join-Path $dst 'string.c')
    Check ($out.Contains('hello $C') -and $out.Contains('and $C')) 'Embedded-name substitution failed'
    Passed 'embedded-name substitution in strings'

    # 4: missing include and empty-match regex must fail rather than hang/crash.
    $src = Join-Path $Root 'four\src'; $dst = Join-Path $Root 'four\dst'
    Put (Join-Path $src 'dotc.snob') "include=absent.snob`n"
    Put (Join-Path $src 'bad.c') "int trouble;`n"
    Run $src $dst $false
    $src = Join-Path $Root 'five\src'; $dst = Join-Path $Root 'five\dst'
    Put (Join-Path $src 'dotc.snob') "name=a*`n"
    Put (Join-Path $src 'bad.c') "12345`n"
    Run $src $dst $false
    Passed 'missing include and nonadvancing regex error handling'

    # 5: preserve-lines must retain line count while removing comment text.
    $src = Join-Path $Root 'six\src'; $dst = Join-Path $Root 'six\dst'
    Put (Join-Path $src 'dotc.snob') ($NameRules + 'comment=(?s)/\*.*?\*/' + "`n")
    $original = "int alpha; /* first`nsecond */ int beta;`n"
    Put (Join-Path $src 'comments.c') $original
    Run $src $dst $true $true
    $out = NL (Read (Join-Path $dst 'comments.c'))
    Check (-not $out.Contains('second')) 'Comment was retained'
    Check (([regex]::Matches($out, "`n").Count) -eq ([regex]::Matches($original, "`n").Count)) 'Line count changed'
    Passed '--preserve-lines'

    # 6: stress name map. Avoid depending on assignment order.
    $src = Join-Path $Root 'seven\src'; $dst = Join-Path $Root 'seven\dst'
    Put (Join-Path $src 'dotc.snob') $NameRules
    $names = @(0..499 | ForEach-Object { 'symbol_{0:d4}' -f $_ })
    Put (Join-Path $src 'names.c') (($names -join ' ') + "`n" + (($names[499..0]) -join ' ') + "`n")
    Run $src $dst
    $map = Read (Join-Path $dst 'projmap.snob')
    $all = [regex]::Matches($map, '(?m)^(C[0-9A-F]{8}) : symbol_\d{4}\r?$')
    Check ($all.Count -eq 500) ("Expected 500 mapping entries, got " + $all.Count)
    Passed '500 distinct names / 1000 occurrences'

    Write-Host ("ALL {0} Windows test groups passed" -f $Passed)
    $Success = $true
}
finally {
    if ($Success) {
        if (Test-Path -LiteralPath $Root) { Remove-Item -LiteralPath $Root -Recurse -Force }
    } else {
        Write-Warning ("Test fixtures retained for diagnosis: " + $Root)
    }
}
