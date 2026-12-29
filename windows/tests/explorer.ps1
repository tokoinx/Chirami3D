# Opens a folder in Explorer with large icons and the preview pane, and selects a file.
param([string]$File)
$File = (Resolve-Path $File).Path
$settings = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Modules\GlobalSettings'
[void](New-Item "$settings\DetailsContainer", "$settings\Sizer" -Force)
Set-ItemProperty "$settings\DetailsContainer" DetailsContainer ([byte[]](2, 0, 0, 0, 1, 0, 0, 0)) -Type Binary
Set-ItemProperty "$settings\Sizer" DetailsContainerSizer ([byte[]](0x58, 2, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0xd0, 2, 0, 0)) -Type Binary
$shell = New-Object -ComObject Shell.Application
foreach ($window in @($shell.Windows())) { $window.Quit() }
$shell.Open((Split-Path $File))
for ($i = 0; $i -lt 60 -and -not @($shell.Windows()).Count; $i++) { Start-Sleep -Milliseconds 500 }
Start-Sleep 3
$window = @($shell.Windows())[0]
$window.Document.CurrentViewMode = 1
$window.Document.IconSize = 96
$window.Document.SelectItem($window.Document.Folder.ParseName((Split-Path $File -Leaf)), 1 + 4 + 8 + 16)
"selected $($window.Document.SelectedItems().Count)"
