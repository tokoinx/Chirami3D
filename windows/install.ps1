# Installs Chirami3D for the current Windows user. No administrator rights are needed.
#
#   irm https://raw.githubusercontent.com/tokoinx/Chirami3D/main/windows/install.ps1 | iex
#
# From a file, the menu can be skipped:
#   powershell -ExecutionPolicy Bypass -File install.ps1 all|preview|icons|uninstall [-Zip path]
#
# This file must stay plain ASCII: Windows PowerShell misreads anything else.
param([string]$Choice = '', [string]$Zip = '')

function Install-Chirami3D([string]$Choice, [string]$Zip, [string]$Here) {
    $ErrorActionPreference = 'Stop'
    $ProgressPreference = 'SilentlyContinue' # the progress bar makes downloads many times slower
    [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12

    $home3D = Join-Path $env:LOCALAPPDATA 'Programs\Chirami3D'
    $raw = 'https://raw.githubusercontent.com/tokoinx/Chirami3D/main/windows'
    $downloads = 'https://github.com/tokoinx/Chirami3D/releases/latest/download'
    $thumbnail = '{4C1D5C0B-0F0E-4F63-9C52-6D2B6C3A7E11}'
    $preview = '{4C1D5C0B-0F0E-4F63-9C52-6D2B6C3A7E12}'
    $thumbnailSlot = '{e357fccd-a995-4576-b01f-234630154e96}'
    $previewSlot = '{8895b1c6-b41f-4c1c-a562-0d564250836f}'
    $previewList = 'Software\Microsoft\Windows\CurrentVersion\PreviewHandlers'

    # Text: English here, Japanese in ja.json
    $text = @{
        title = 'Chirami3D: look inside 3D files in Explorer'
        installed = 'Installed version: {0}'
        menu1 = 'Install everything (recommended)'
        menu2 = 'Preview pane only'
        menu3 = '3D icons in Explorer only'
        menu4 = 'Uninstall'
        menu5 = 'Quit'
        choose = 'Choose a number [1]'
        again = 'Please enter a number from 1 to 5.'
        old = 'Windows 10 (version 1809) or later, 64-bit, is required.'
        download = '1/2 Downloading...'
        register = '2/2 Registering with Windows...'
        done = 'Done.'
        hintPreview = '- Preview: select a .glb file in Explorer and press Alt+P to open the preview pane.'
        hintIcons = '- 3D icons appear as Explorer redraws each folder. If old icons remain, reopen the folder or restart Explorer.'
        runtime = 'The preview also needs the free Microsoft Edge WebView2 Runtime: https://developer.microsoft.com/microsoft-edge/webview2/'
        removed = 'Removed.'
        leftover = 'Some files are still in use. They can be deleted after signing out: {0}'
    }
    if ((Get-UICulture).TwoLetterISOLanguageName -eq 'ja') {
        try {
            if ($Here) { $json = [IO.File]::ReadAllText((Join-Path $Here 'ja.json'), [Text.Encoding]::UTF8) }
            else {
                $client = New-Object Net.WebClient
                $client.Encoding = [Text.Encoding]::UTF8
                $json = $client.DownloadString("$raw/ja.json")
            }
            $japanese = ConvertFrom-Json $json
            foreach ($key in @($text.Keys)) { if ($japanese.$key) { $text[$key] = $japanese.$key } }
        } catch { } # English is fine
    }

    $user = [Microsoft.Win32.RegistryKey]::OpenBaseKey('CurrentUser', 'Registry64')
    function Get-Value([string]$path, [string]$name) {
        $key = $user.OpenSubKey($path)
        if ($key) { try { return $key.GetValue($name) } finally { $key.Close() } }
    }
    function Set-Value([string]$path, [string]$name, $value) {
        $key = $user.CreateSubKey($path)
        try { $key.SetValue($name, $value) } finally { $key.Close() }
    }
    function Remove-Tree([string]$path) { $user.DeleteSubKeyTree($path, $false) }
    function Update-Explorer {
        if (-not ('Chirami3D.Shell' -as [type])) {
            Add-Type -Namespace Chirami3D -Name Shell -MemberDefinition '[DllImport("shell32.dll")] public static extern void SHChangeNotify(int id, uint flags, IntPtr a, IntPtr b);'
        }
        [Chirami3D.Shell]::SHChangeNotify(0x08000000, 0, [IntPtr]::Zero, [IntPtr]::Zero)
    }

    # Takes over a slot, remembering what another app had put there
    function Set-Handler([string]$extension, [string]$slot, [string]$class) {
        $path = "Software\Classes\$extension\ShellEx\$slot"
        $before = Get-Value $path ''
        if ($before -and $before -ne $class) { Set-Value 'Software\Chirami3D\Before' "$extension|$slot" $before }
        Set-Value $path '' $class
    }
    function Clear-Handlers {
        foreach ($entry in @(@('.glb', '.gltf', '.fbx') | ForEach-Object { , @($_, $thumbnailSlot, $thumbnail) }) + @(@('.glb', '.gltf', '.fbx') | ForEach-Object { , @($_, $previewSlot, $preview) })) {
            $path = "Software\Classes\$($entry[0])\ShellEx\$($entry[1])"
            if ((Get-Value $path '') -ne $entry[2]) { continue } # someone else's now
            $before = Get-Value 'Software\Chirami3D\Before' "$($entry[0])|$($entry[1])"
            if ($before) { Set-Value $path '' $before } else { Remove-Tree $path }
        }
        foreach ($class in $thumbnail, $preview) { Remove-Tree "Software\Classes\CLSID\$class" }
        $list = $user.OpenSubKey($previewList, $true)
        if ($list) { $list.DeleteValue($preview, $false); $list.Close() }
        Remove-Tree 'Software\Chirami3D'
    }
    # Closes the helper processes that hold the DLL; Windows starts them again when needed
    function Remove-Files([string]$except) {
        if (-not (Test-Path -LiteralPath $home3D)) { return $true }
        foreach ($process in @(Get-Process prevhost, dllhost -ErrorAction SilentlyContinue)) {
            try { if ($process.Modules | Where-Object { $_.ModuleName -eq 'Chirami3D.dll' }) { $process.Kill(); [void]$process.WaitForExit(3000) } } catch { }
        }
        foreach ($folder in @(Get-ChildItem -LiteralPath $home3D -Force | Where-Object { $_.FullName -ne $except })) {
            Remove-Item -LiteralPath $folder.FullName -Recurse -Force -ErrorAction SilentlyContinue
        }
        if (-not (Get-ChildItem -LiteralPath $home3D -Force)) { Remove-Item -LiteralPath $home3D -Force -ErrorAction SilentlyContinue; return $true }
        return $false
    }

    if (-not [Environment]::Is64BitOperatingSystem -or [Environment]::OSVersion.Version.Build -lt 17763) { Write-Host $text.old; return $false }

    if (-not $Choice) {
        Write-Host ''
        Write-Host $text.title
        $version = Get-Value 'Software\Chirami3D' 'Version'
        if ($version) { Write-Host ($text.installed -f $version) }
        Write-Host ''
        foreach ($number in 1..5) { Write-Host "  [$number] $($text["menu$number"])" }
        Write-Host ''
        while (-not $Choice) {
            switch ((Read-Host $text.choose).Trim()) {
                { $_ -in '', '1' } { $Choice = 'all' }
                '2' { $Choice = 'preview' }
                '3' { $Choice = 'icons' }
                '4' { $Choice = 'uninstall' }
                { $_ -in '5', 'q' } { return $true }
                default { Write-Host $text.again }
            }
        }
    }
    if ($Choice -notin 'all', 'preview', 'icons', 'uninstall') { Write-Host 'all | preview | icons | uninstall'; return $false }

    if ($Choice -eq 'uninstall') {
        Clear-Handlers
        Update-Explorer
        $clean = Remove-Files ''
        Remove-Item -LiteralPath (Join-Path $env:USERPROFILE 'AppData\LocalLow\Chirami3D') -Recurse -Force -ErrorAction SilentlyContinue
        Write-Host $text.removed
        if (-not $clean) { Write-Host ($text.leftover -f $home3D) }
        return $true
    }

    # The machine's real processor, even when PowerShell itself is emulated
    $machine = (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Environment').PROCESSOR_ARCHITECTURE
    $platform = if ($machine -eq 'ARM64') { 'arm64' } else { 'x64' }

    # A new folder each time, because Windows may still be using the previous one
    $folder = Join-Path $home3D ([Guid]::NewGuid().ToString('N').Substring(0, 8))
    [void](New-Item -ItemType Directory -Path $folder -Force)
    try {
        Write-Host $text.download
        $package = Join-Path $folder 'package.zip'
        if ($Zip) { Copy-Item -LiteralPath $Zip -Destination $package }
        else { Invoke-WebRequest -UseBasicParsing "$downloads/Chirami3D-windows-$platform.zip" -OutFile $package }
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($package, $folder)
        Remove-Item -LiteralPath $package
        $dll = Join-Path $folder 'Chirami3D.dll'
        if (-not (Test-Path -LiteralPath $dll)) { throw 'Chirami3D.dll' }
    } catch {
        Remove-Item -LiteralPath $folder -Recurse -Force -ErrorAction SilentlyContinue
        throw
    }

    Write-Host $text.register
    Clear-Handlers
    if ($Choice -ne 'preview') {
        Set-Value "Software\Classes\CLSID\$thumbnail" '' 'Chirami3D icons'
        Set-Value "Software\Classes\CLSID\$thumbnail\InprocServer32" '' $dll
        Set-Value "Software\Classes\CLSID\$thumbnail\InprocServer32" 'ThreadingModel' 'Both'
        foreach ($extension in '.glb', '.gltf', '.fbx') { Set-Handler $extension $thumbnailSlot $thumbnail }
    }
    if ($Choice -ne 'icons') {
        Set-Value "Software\Classes\CLSID\$preview" '' 'Chirami3D preview'
        Set-Value "Software\Classes\CLSID\$preview" 'AppID' '{6d2b5079-2f0b-48dd-ab7f-97cec514d30b}' # Windows' own preview host
        Set-Value "Software\Classes\CLSID\$preview\InprocServer32" '' $dll
        Set-Value "Software\Classes\CLSID\$preview\InprocServer32" 'ThreadingModel' 'Apartment'
        Set-Value $previewList $preview 'Chirami3D preview'
        foreach ($extension in '.glb', '.gltf', '.fbx') { Set-Handler $extension $previewSlot $preview }
    }
    $version = (Get-Item -LiteralPath $dll).VersionInfo.ProductVersion
    Set-Value 'Software\Chirami3D' 'Version' $version
    Set-Value 'Software\Chirami3D' 'Folder' $folder
    Update-Explorer
    [void](Remove-Files $folder)

    Write-Host ''
    Write-Host $text.done
    if ($Choice -ne 'icons') {
        Write-Host $text.hintPreview
        $client = 'Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}'
        $runtime = "HKLM:\SOFTWARE\WOW6432Node\$client", "HKLM:\SOFTWARE\$client", "HKCU:\Software\$client" |
            Where-Object { (Get-ItemProperty $_ -ErrorAction SilentlyContinue).pv -gt '0.0.0.0' }
        if (-not $runtime) { Write-Host $text.runtime }
    }
    if ($Choice -ne 'preview') { Write-Host $text.hintIcons }
    return $true
}

$result = $false
try { $result = Install-Chirami3D $Choice $Zip $PSScriptRoot } catch { Write-Host "Something went wrong: $($_.Exception.Message)" }
if ($PSCommandPath) { exit [int](-not $result) } # only as a file; otherwise this would close the window
