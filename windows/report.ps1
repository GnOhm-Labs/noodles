# SETUP > Report a problem: one zip on the desktop with what went wrong, the running script's
# settings, the logs and the versions. Nothing is sent from here: the person attaches the zip to
# the form on GitHub (opened for them, filled in) or hands it to whoever helps.
# -What gives the words without the window and -NoOpen opens nothing (for testing).
param(
    [string]$NornsHome,
    [string]$Version = 'unknown',
    [string]$What,
    [string]$OutDir = [Environment]::GetFolderPath('Desktop'),
    [switch]$IncludeCode,
    [switch]$NoOpen
)
$ErrorActionPreference = 'Stop'
$repo = 'https://github.com/GnOhm-Labs/noodles'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing, System.IO.Compression, System.IO.Compression.FileSystem
[System.Windows.Forms.Application]::EnableVisualStyles()

# folders, the user's name and network addresses are no use in a report that may be public
function Hide-Private($text) {
    if (-not $text) { return '' }
    foreach ($p in @($env:USERPROFILE, $env:USERPROFILE.Replace('\', '/'), ('/' + $env:USERPROFILE.Substring(0, 1).ToLower() + $env:USERPROFILE.Substring(2).Replace('\', '/')))) {
        $text = [regex]::Replace($text, [regex]::Escape($p), '%USERPROFILE%', 'IgnoreCase')
    }
    if ($env:USERNAME.Length -ge 3) { $text = [regex]::Replace($text, "(?<![A-Za-z0-9])$([regex]::Escape($env:USERNAME))(?![A-Za-z0-9])", '<user>', 'IgnoreCase') }
    $text = [regex]::Replace($text, '\b(?!127\.0\.0\.1\b)(?:\d{1,3}\.){3}\d{1,3}\b', '<address>')
    return $text
}

# the end of a log is where it went wrong; a running Noodles still has it open
function Read-Tail($path, $most) {
    if (-not (Test-Path $path)) { return $null }
    $f = New-Object IO.FileStream($path, 'Open', 'Read', 'ReadWrite')
    try {
        if ($f.Length -gt $most) { [void]$f.Seek(-$most, 'End') }
        return (New-Object IO.StreamReader($f)).ReadToEnd()
    } finally { $f.Close() }
}

$dark = [System.Drawing.Color]::FromArgb(28, 28, 30)
$panel = [System.Drawing.Color]::FromArgb(44, 44, 46)
$light = [System.Drawing.Color]::FromArgb(230, 230, 230)

function Show-Ask {
    $form = New-Object System.Windows.Forms.Form
    $form.Text = 'Report a problem - Noodles'
    $form.ClientSize = New-Object System.Drawing.Size(520, 396)
    $form.StartPosition = 'CenterScreen'; $form.FormBorderStyle = 'FixedDialog'
    $form.MaximizeBox = $false; $form.MinimizeBox = $false; $form.TopMost = $true
    $form.BackColor = $dark; $form.ForeColor = $light
    $form.Font = New-Object System.Drawing.Font('Segoe UI', 10)
    function Put($c, $x, $y, $w, $h) { $c.SetBounds($x, $y, $w, $h); $form.Controls.Add($c); return $c }

    $l = Put (New-Object System.Windows.Forms.Label) 14 12 492 22
    $l.Text = 'What went wrong? What did you do, and what did you expect?'
    $box = Put (New-Object System.Windows.Forms.TextBox) 14 36 492 150
    $box.Multiline = $true; $box.ScrollBars = 'Vertical'; $box.AcceptsReturn = $true
    $box.BackColor = $panel; $box.ForeColor = $light; $box.BorderStyle = 'FixedSingle'
    $code = Put (New-Object System.Windows.Forms.CheckBox) 14 196 492 24
    $code.Text = "Include the running script's code (if it is yours to share)"
    $web = Put (New-Object System.Windows.Forms.CheckBox) 14 222 492 24
    $web.Text = 'Open the report page on GitHub afterwards (needs a free account)'; $web.Checked = $true
    $i = Put (New-Object System.Windows.Forms.Label) 14 256 492 80
    $i.Text = "The report holds your words, the script's name and settings, the latest logs, and your Noodles, Windows and soundcard versions. " +
        'It is saved on your desktop and nothing is sent by itself. A report attached on GitHub can be read by anyone.'
    $ok = Put (New-Object System.Windows.Forms.Button) 292 348 104 32
    $ok.Text = 'Save report'; $ok.DialogResult = 'OK'
    $no = Put (New-Object System.Windows.Forms.Button) 402 348 104 32
    $no.Text = 'Cancel'; $no.DialogResult = 'Cancel'
    foreach ($b in $ok, $no) { $b.FlatStyle = 'Flat'; $b.BackColor = $panel }
    $form.CancelButton = $no
    $form.Add_Shown({ $form.Activate(); $box.Focus() })
    if ($form.ShowDialog() -ne 'OK') { return $null }
    return @{ What = $box.Text; Code = $code.Checked; Web = $web.Checked }
}

try {
    $web = -not $NoOpen
    if (-not $PSBoundParameters.ContainsKey('What')) {
        $asked = Show-Ask
        if (-not $asked) { return }
        $What = $asked.What; $IncludeCode = [bool]$asked.Code; $web = $asked.Web -and -not $NoOpen
    }

    $os = (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion')
    $build = [int]$os.CurrentBuildNumber
    $windows = "Windows $(if ($build -ge 22000) { 11 } else { 10 }) (build $build)"
    # written by Noodles when the menu item was picked (lua/core/menu.lua)
    $facts = Read-Tail "$NornsHome\dust\data\noodles_report.txt" 200000
    $script = [regex]::Match("$facts", '(?m)^script: ([^\r\n]*)').Groups[1].Value
    $folder = [regex]::Match("$facts", '(?m)^folder: ([^\r\n]*)').Groups[1].Value
    # the launcher's file beside Noodles.exe: soundcard, rate, buffer
    $card = Read-Tail (Join-Path (Split-Path $NornsHome) 'noodles-device.txt') 4000

    $files = [ordered]@{}
    $files['report.txt'] = @"
Noodles $Version
$windows

What went wrong:
$What

$facts
--- soundcard settings
$card
"@
    foreach ($log in 'norns.log', 'norns.err.log', 'sclang.log', 'sclang.err.log', 'launcher.log', 'jackd.log', 'jackd.err.log', 'daw-bridge.err.log') {
        $t = Read-Tail "$NornsHome\$log" 300000
        if ($t) { $files[$log] = $t }
    }
    if ($IncludeCode -and $folder) {
        $code = "$NornsHome\dust\code\$folder"
        if ($folder -notmatch '\.\.' -and (Test-Path $code)) {
            $root = (Resolve-Path $code).Path
            Get-ChildItem $root -Recurse -File -Include *.lua, *.sc | Where-Object { $_.Length -lt 500000 } | Select-Object -First 60 |
                ForEach-Object { $files["code/$($_.FullName.Substring($root.Length + 1).Replace('\', '/'))"] = [IO.File]::ReadAllText($_.FullName) }
        }
    }

    $name = 'Noodles-report-{0:yyyy-MM-dd-HHmm}.zip' -f (Get-Date)
    $path = Join-Path $OutDir $name
    $stream = [IO.File]::Open($path, 'Create')
    $zip = New-Object IO.Compression.ZipArchive($stream, 'Create')
    try {
        foreach ($key in $files.Keys) {
            $w = New-Object IO.StreamWriter($zip.CreateEntry($key).Open())
            $w.Write((Hide-Private $files[$key])); $w.Close()
        }
    } finally { $zip.Dispose(); $stream.Close() }
    Write-Output $path

    if (-not $NoOpen) { Start-Process explorer.exe "/select,`"$path`"" }
    if ($web) {
        # the form's fields (.github/ISSUE_TEMPLATE/bug_report.yml); kept short, it travels in the address
        $words = Hide-Private $What
        if ($words.Length -gt 1500) { $words = $words.Substring(0, 1500) }
        $fields = [ordered]@{ template = 'bug_report.yml'; version = "ver.$Version"; where = 'The Noodles program'; what = $words
            script = (Hide-Private $script); setup = $windows; logs = "Drag $name from your desktop into this box." }
        $query = ($fields.Keys | ForEach-Object { "$_=$([uri]::EscapeDataString("$($fields[$_])"))" }) -join '&'
        Start-Process "$repo/issues/new?$query"
    }
} catch {
    if ($NoOpen) { throw }
    [void][System.Windows.Forms.MessageBox]::Show("The report could not be made: $($_.Exception.Message)", 'Report a problem')
}
