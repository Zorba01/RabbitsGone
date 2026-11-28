# RabbidsGone launcher: opens when RabbidsGone.exe is started by a double-click.
# Pick your own disc image, let it build the game, change settings, press Play.
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$Exe = Join-Path $Root 'RabbidsGone.exe'
$Games = Join-Path $Root 'games'
$SettingsFile = Join-Path $Root 'launcher-settings.json'
$LogFile = Join-Path $env:TEMP 'RabbidsGone-launcher.log'
$Msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { 'C:\msys64' }
$Packages = 'clang lld ninja glfw sdl3 vulkan-headers vulkan-loader shaderc'.Split(' ') | ForEach-Object { "mingw-w64-clang-x86_64-$_" }

# ---- settings -------------------------------------------------------------
$Defaults = [ordered]@{
    scale = '5/2'; fullscreen = $false; vsync = 'on'; aspect = '16:9'
    shaderCache = $true; volume = 100; attachment = 'nunchuk'; lastFolder = ''
}
function Load-Settings {
    $s = [ordered]@{} + $Defaults
    if (Test-Path $SettingsFile) {
        try {
            $j = Get-Content $SettingsFile -Raw | ConvertFrom-Json
            foreach ($k in @($s.Keys)) { if ($null -ne $j.$k) { $s[$k] = $j.$k } }
        } catch {}
    }
    $s
}
function Save-Settings($s) { ($s | ConvertTo-Json) | Set-Content -Path $SettingsFile -Encoding UTF8 }
$Settings = Load-Settings

# ---- toolchain --------------------------------------------------------------
function Refresh-Path {
    $m = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $u = [Environment]::GetEnvironmentVariable('Path', 'User')
    $env:Path = "$m;$u"
}
function Find-Python {
    Refresh-Path
    foreach ($c in @('python', 'py')) {
        $cmd = Get-Command $c -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $cmd -or $cmd.Source -like '*WindowsApps*') { continue }
        $out = & $cmd.Source --version 2>&1
        if ("$out" -match 'Python 3\.(\d+)' -and [int]$Matches[1] -ge 9) { return $cmd.Source }
    }
    $null
}
function Msys-Ready { Test-Path (Join-Path $Msys 'clang64\bin\clang.exe') }
function Msys-Complete {
    (Msys-Ready) -and (Test-Path (Join-Path $Msys 'clang64\bin\ninja.exe')) -and
    (Test-Path (Join-Path $Msys 'clang64\bin\SDL3.dll')) -and (Test-Path (Join-Path $Msys 'clang64\bin\glfw3.dll'))
}

# ---- form -------------------------------------------------------------------
$form = New-Object Windows.Forms.Form
$form.Text = 'RabbidsGone'
$form.Size = New-Object Drawing.Size(760, 600)
$form.StartPosition = 'CenterScreen'
$form.AllowDrop = $true
$form.Font = New-Object Drawing.Font('Segoe UI', 9)

$tabs = New-Object Windows.Forms.TabControl
$tabs.Dock = 'Fill'
$form.Controls.Add($tabs)
$tabPlay = New-Object Windows.Forms.TabPage 'Play'
$tabSettings = New-Object Windows.Forms.TabPage 'Settings'
$tabs.TabPages.AddRange(@($tabPlay, $tabSettings))

function New-Label($text, $x, $y, $w = 300) {
    $l = New-Object Windows.Forms.Label
    $l.Text = $text; $l.Location = New-Object Drawing.Point($x, $y); $l.Size = New-Object Drawing.Size($w, 20)
    $l
}

# Play tab
$tabPlay.Controls.Add((New-Label 'Your games' 12 10))
$list = New-Object Windows.Forms.ListBox
$list.Location = New-Object Drawing.Point(12, 32); $list.Size = New-Object Drawing.Size(560, 70)
$tabPlay.Controls.Add($list)
$btnPlay = New-Object Windows.Forms.Button
$btnPlay.Text = 'Play'; $btnPlay.Location = New-Object Drawing.Point(584, 32); $btnPlay.Size = New-Object Drawing.Size(130, 70)
$btnPlay.Font = New-Object Drawing.Font('Segoe UI', 14, [Drawing.FontStyle]::Bold)
$tabPlay.Controls.Add($btnPlay)

$tabPlay.Controls.Add((New-Label 'Add a game: pick your own disc image (ISO, RVZ, WBFS, WIA, CISO, GCZ), or drop it on this window' 12 116 700))
$pathBox = New-Object Windows.Forms.TextBox
$pathBox.Location = New-Object Drawing.Point(12, 140); $pathBox.Size = New-Object Drawing.Size(560, 24)
$tabPlay.Controls.Add($pathBox)
$btnBrowse = New-Object Windows.Forms.Button
$btnBrowse.Text = 'Browse...'; $btnBrowse.Location = New-Object Drawing.Point(584, 138); $btnBrowse.Size = New-Object Drawing.Size(130, 28)
$tabPlay.Controls.Add($btnBrowse)
$btnInstall = New-Object Windows.Forms.Button
$btnInstall.Text = 'Add this game'; $btnInstall.Location = New-Object Drawing.Point(12, 172); $btnInstall.Size = New-Object Drawing.Size(180, 30)
$tabPlay.Controls.Add($btnInstall)
$status = New-Label 'Ready.' 204 178 510
$tabPlay.Controls.Add($status)
$bar = New-Object Windows.Forms.ProgressBar
$bar.Location = New-Object Drawing.Point(12, 210); $bar.Size = New-Object Drawing.Size(702, 20)
$tabPlay.Controls.Add($bar)
$log = New-Object Windows.Forms.TextBox
$log.Multiline = $true; $log.ReadOnly = $true; $log.ScrollBars = 'Vertical'; $log.Font = New-Object Drawing.Font('Consolas', 8.5)
$log.Location = New-Object Drawing.Point(12, 238); $log.Size = New-Object Drawing.Size(702, 280)
$tabPlay.Controls.Add($log)

# Settings tab
function New-Combo($label, $y, $items, $value) {
    $tabSettings.Controls.Add((New-Label $label 12 ($y + 3) 220))
    $c = New-Object Windows.Forms.ComboBox
    $c.DropDownStyle = 'DropDownList'; $c.Location = New-Object Drawing.Point(240, $y); $c.Size = New-Object Drawing.Size(220, 24)
    [void]$c.Items.AddRange($items)
    $i = $c.Items.IndexOf("$value"); $c.SelectedIndex = [Math]::Max($i, 0)
    $tabSettings.Controls.Add($c); $c
}
$cbScale = New-Combo 'Internal resolution (x the Wii''s)' 14 @('1', '3/2', '2', '5/2', '3', '4') $Settings.scale
$cbAspect = New-Combo 'Aspect ratio' 48 @('16:9', '4:3') $Settings.aspect
$cbVsync = New-Combo 'Vertical sync' 82 @('on', 'off', 'mailbox') $Settings.vsync
$cbAttach = New-Combo 'Wii Remote attachment' 116 @('nunchuk', 'classic', 'none') $Settings.attachment
$chkFull = New-Object Windows.Forms.CheckBox
$chkFull.Text = 'Start fullscreen (F11 or Alt+Enter switches while playing)'; $chkFull.Checked = [bool]$Settings.fullscreen
$chkFull.Location = New-Object Drawing.Point(12, 152); $chkFull.Size = New-Object Drawing.Size(500, 24)
$chkShader = New-Object Windows.Forms.CheckBox
$chkShader.Text = 'Keep a shader cache (fewer hitches after the first run)'; $chkShader.Checked = [bool]$Settings.shaderCache
$chkShader.Location = New-Object Drawing.Point(12, 180); $chkShader.Size = New-Object Drawing.Size(500, 24)
$tabSettings.Controls.AddRange(@($chkFull, $chkShader))
$tabSettings.Controls.Add((New-Label 'Volume (%)' 12 217 220))
$tbVol = New-Object Windows.Forms.TrackBar
$tbVol.Minimum = 0; $tbVol.Maximum = 200; $tbVol.TickFrequency = 25; $tbVol.Value = [Math]::Min(200, [Math]::Max(0, [int]$Settings.volume))
$tbVol.Location = New-Object Drawing.Point(236, 208); $tbVol.Size = New-Object Drawing.Size(230, 40)
$lblVol = New-Label "$($tbVol.Value)" 472 217 50
$tbVol.Add_ValueChanged({ $lblVol.Text = "$($tbVol.Value)" })
$tabSettings.Controls.AddRange(@($tbVol, $lblVol))

$btnCtl = New-Object Windows.Forms.Button
$btnCtl.Text = 'Edit controllers (controllers.ini)'; $btnCtl.Location = New-Object Drawing.Point(12, 258); $btnCtl.Size = New-Object Drawing.Size(250, 30)
$tabSettings.Controls.Add($btnCtl)
$tabSettings.Controls.Add((New-Label 'Keyboard, mouse and controllers are set in that file; every setting is explained inside it.' 270 265 440))
$grp = New-Object Windows.Forms.GroupBox
$grp.Text = 'Enhancements and mods (coming later)'; $grp.Enabled = $false
$grp.Location = New-Object Drawing.Point(12, 305); $grp.Size = New-Object Drawing.Size(702, 90)
$grp.Controls.Add((New-Label 'Texture packs, higher frame rates and other mods will appear here.' 12 30 600))
$tabSettings.Controls.Add($grp)
$btnSave = New-Object Windows.Forms.Button
$btnSave.Text = 'Save settings'; $btnSave.Location = New-Object Drawing.Point(12, 410); $btnSave.Size = New-Object Drawing.Size(180, 30)
$tabSettings.Controls.Add($btnSave)
$saved = New-Label '' 204 417 400
$tabSettings.Controls.Add($saved)

function Collect-Settings {
    $Settings.scale = $cbScale.SelectedItem; $Settings.aspect = $cbAspect.SelectedItem
    $Settings.vsync = $cbVsync.SelectedItem; $Settings.attachment = $cbAttach.SelectedItem
    $Settings.fullscreen = $chkFull.Checked; $Settings.shaderCache = $chkShader.Checked
    $Settings.volume = $tbVol.Value
    Save-Settings $Settings
}

# ---- installed games ----------------------------------------------------------
function Refresh-Games {
    $list.Items.Clear()
    if (Test-Path $Games) {
        Get-ChildItem $Games -Filter '*.wrd' | ForEach-Object { [void]$list.Items.Add($_.BaseName) }
    }
    if ($list.Items.Count) { $list.SelectedIndex = 0 }
    $btnPlay.Enabled = $list.Items.Count -gt 0
}

function Play-Game {
    if (-not $list.SelectedItem) { return }
    Collect-Settings
    $e = $env:WII_RECOMP_SCALE
    $env:WII_RECOMP_SCALE = $Settings.scale
    $env:WII_RECOMP_ASPECT = $Settings.aspect
    $env:WII_RECOMP_VOLUME = "$($Settings.volume)"
    if ($Settings.fullscreen) { $env:WII_RECOMP_FULLSCREEN = '1' } else { Remove-Item Env:WII_RECOMP_FULLSCREEN -ErrorAction SilentlyContinue }
    if (-not $Settings.shaderCache) { $env:WII_RECOMP_NO_SHADER_CACHE = '1' } else { Remove-Item Env:WII_RECOMP_NO_SHADER_CACHE -ErrorAction SilentlyContinue }
    switch ($Settings.vsync) {
        'on' { Remove-Item Env:WII_RECOMP_PRESENT -ErrorAction SilentlyContinue }
        'off' { $env:WII_RECOMP_PRESENT = 'immediate' }
        'mailbox' { $env:WII_RECOMP_PRESENT = 'mailbox' }
    }
    if ($Settings.attachment -ne 'none') { $env:WII_RECOMP_ATTACHMENT = $Settings.attachment } else { $env:WII_RECOMP_ATTACHMENT = 'none' }
    Start-Process -FilePath $Exe -ArgumentList ('"' + (Join-Path $Games ($list.SelectedItem + '.wrd')) + '"') -WorkingDirectory $Root
    $form.Close()
}

# ---- pipeline ----------------------------------------------------------------
$script:steps = New-Object System.Collections.Queue
$script:proc = $null
$script:logPos = 0
$script:busy = $false
$script:partial = ''

function Add-Log($text) { $log.AppendText($text) }

function Add-Step($name, $command) { $script:steps.Enqueue(@{ name = $name; command = $command }) }

function Start-Next-Step {
    if ($script:steps.Count -eq 0) { Finish-Pipeline $true; return }
    $s = $script:steps.Dequeue()
    if ($s.command -eq '__ADD_GAME__') {
        $py = Find-Python
        if (-not $py -or -not (Msys-Complete)) {
            Add-Log "`r`nThe tools are still missing after the install. Close and reopen the launcher, then try again.`r`n"
            $script:steps.Clear(); Finish-Pipeline $false; return
        }
        $s.command = "`"$py`" -u `"$Root\recomp\tools\add_game.py`" `"$($script:pendingImage)`""
    }
    $status.Text = $s.name
    Add-Log "`r`n== $($s.name)`r`n"
    $script:proc = Start-Process -FilePath $env:ComSpec -ArgumentList "/c `"$($s.command) >> `"$LogFile`" 2>&1`"" `
        -WindowStyle Hidden -WorkingDirectory $Root -PassThru
}

function Finish-Pipeline($ok) {
    $script:busy = $false
    $script:proc = $null
    $btnInstall.Enabled = $true; $btnBrowse.Enabled = $true
    Refresh-Games
    if ($ok) { $status.Text = 'Done. Press Play.'; $bar.Value = 100 } else { $status.Text = 'Something went wrong; see the log.' }
}

$timer = New-Object Windows.Forms.Timer
$timer.Interval = 500
$timer.Add_Tick({
    if (-not $script:busy -or -not (Test-Path $LogFile)) { return }
    try {
        $fs = [IO.File]::Open($LogFile, 'Open', 'Read', 'ReadWrite')
        [void]$fs.Seek($script:logPos, 'Begin')
        $text = (New-Object IO.StreamReader($fs)).ReadToEnd()
        $script:logPos = $fs.Position
        $fs.Close()
    } catch { return }
    if ($text) {
        # Ninja redraws its progress lines; keep only the line ends that matter.
        $clean = $text -replace "`r(?!`n)", "`n" -replace "`r`n", "`n"
        foreach ($line in ($clean -split "`n")) {
            if ($line -match '^\[(\d+)/(\d+)\]') {
                $bar.Value = [Math]::Min(99, [int](100 * [int]$Matches[1] / [int]$Matches[2]))
                $status.Text = "Building: $($Matches[1]) of $($Matches[2]) files"
                continue
            }
            if ($line.Trim()) { Add-Log ($line + "`r`n") }
        }
    }
    if ($script:proc -and $script:proc.HasExited) {
        $code = $script:proc.ExitCode
        if ($code -ne 0 -and $script:currentOptional -ne $true) {
            Add-Log "`r`nStep failed (exit code $code).`r`n"
            $script:steps.Clear()
            Finish-Pipeline $false
        } else {
            Start-Next-Step
        }
    }
})
$timer.Start()

function Begin-Install($image) {
    if ($script:busy) { return }
    if (-not (Test-Path $image)) { [void][Windows.Forms.MessageBox]::Show("Can't find $image", 'RabbidsGone'); return }
    $ext = [IO.Path]::GetExtension($image).ToLower()
    if (@('.iso', '.rvz', '.wbfs', '.wia', '.ciso', '.gcz') -notcontains $ext) {
        [void][Windows.Forms.MessageBox]::Show('That is not a Wii disc image (ISO, RVZ, WBFS, WIA, CISO or GCZ).', 'RabbidsGone'); return
    }
    $script:busy = $true; $script:logPos = 0
    $btnInstall.Enabled = $false; $btnBrowse.Enabled = $false
    $bar.Value = 0; $log.Clear()
    if (Test-Path $LogFile) { Remove-Item $LogFile -Force -ErrorAction SilentlyContinue }
    $script:steps.Clear()

    $py = Find-Python
    $winget = Get-Command winget -ErrorAction SilentlyContinue
    if (-not $py -or -not (Msys-Ready)) {
        if (-not $winget) {
            [void][Windows.Forms.MessageBox]::Show("RabbidsGone needs Python 3 and MSYS2. Install them from python.org and msys2.org (see README.txt), then try again.", 'RabbidsGone')
            Finish-Pipeline $false; return
        }
        $ask = [Windows.Forms.MessageBox]::Show("Building the game needs some free tools that are not installed yet" +
            ($(if (-not $py) { ' (Python 3)' } else { '' })) + ($(if (-not (Msys-Ready)) { ' (MSYS2 compiler)' } else { '' })) +
            ".`r`n`r`nInstall them now with winget? This downloads a few hundred MB. Windows may ask for permission.", 'RabbidsGone', 'YesNo')
        if ($ask -ne 'Yes') { Finish-Pipeline $false; return }
        if (-not $py) { Add-Step 'Installing Python' 'winget install -e --id Python.Python.3.12 --accept-source-agreements --accept-package-agreements --silent' }
        if (-not (Msys-Ready)) { Add-Step 'Installing MSYS2' 'winget install -e --id MSYS2.MSYS2 --accept-source-agreements --accept-package-agreements --silent' }
    }
    if (-not (Msys-Complete)) {
        $pk = $Packages -join ' '
        Add-Step 'Installing the compiler and libraries (a few minutes)' "`"$Msys\usr\bin\bash.exe`" -lc `"pacman -S --noconfirm --needed $pk`""
    }
    $script:pendingImage = $image
    $script:stepsPrepared = $true
    # The add_game step is added once Python is known, which may be right after an install.
    Add-Step 'Converting and building the game' '__ADD_GAME__'
    Start-Next-Step
}

# Wire up the controls and start.
$btnBrowse.Add_Click({
    $d = New-Object Windows.Forms.OpenFileDialog
    $d.Title = 'Pick your own Wii disc image'
    $d.Filter = 'Wii disc images|*.iso;*.rvz;*.wbfs;*.wia;*.ciso;*.gcz|All files|*.*'
    if ($Settings.lastFolder -and (Test-Path $Settings.lastFolder)) { $d.InitialDirectory = $Settings.lastFolder }
    if ($d.ShowDialog() -eq 'OK') {
        $pathBox.Text = $d.FileName
        $Settings.lastFolder = Split-Path $d.FileName; Save-Settings $Settings
    }
})
$btnInstall.Add_Click({ Begin-Install $pathBox.Text.Trim('"', ' ') })
$btnPlay.Add_Click({ Play-Game })
$list.Add_DoubleClick({ Play-Game })
$btnSave.Add_Click({ Collect-Settings; $saved.Text = 'Saved.' })
$btnCtl.Add_Click({
    $ini = Join-Path $Root 'controllers.ini'
    if (-not (Test-Path $ini)) {
        [void][Windows.Forms.MessageBox]::Show('controllers.ini is written the first time the game starts. Play once, then come back here.', 'RabbidsGone'); return
    }
    Start-Process notepad.exe $ini
})
$form.Add_DragEnter({ if ($_.Data.GetDataPresent([Windows.Forms.DataFormats]::FileDrop)) { $_.Effect = 'Copy' } })
$form.Add_DragDrop({
    $f = $_.Data.GetData([Windows.Forms.DataFormats]::FileDrop)
    if ($f) { $pathBox.Text = $f[0]; $tabs.SelectedTab = $tabPlay }
})
$form.Add_FormClosing({ $timer.Stop() })

Refresh-Games
if (-not $list.Items.Count) { $status.Text = 'No game yet: pick your disc image and press "Add this game".' }
$ai = [array]::IndexOf($args, '-Install')
if ($ai -ge 0 -and $args.Count -gt $ai + 1) {
    $pathBox.Text = $args[$ai + 1]
    $form.Add_Shown({ Begin-Install $pathBox.Text })
}
if ($args -contains '-SelfTest') { $form.Add_Shown({ $form.Close() }) }
[void]$form.ShowDialog()
