<#
.SYNOPSIS
    One-time setup of a computer: installs Veyon from the update folder and keeps it updated automatically.

.DESCRIPTION
    Copies Sync-Veyon.ps1 to C:\ProgramData\VeyonUpdate, stores the settings and registers the
    scheduled task "Veyon Auto Update", which runs as SYSTEM at startup and every 30 minutes.
    Then runs it once right away, so Veyon, the plugin and the configuration are installed now.

    Afterwards, new versions are rolled out by just putting the files into the update folder.

.EXAMPLE
    .\Install-VeyonAutoUpdate.ps1 -Source \\GV-PC\VeyonUpdate -Location "Phong 1"

.EXAMPLE
    # workgroup without domain: a local account on GV-PC with read access to the share
    .\Install-VeyonAutoUpdate.ps1 -Source \\GV-PC\VeyonUpdate -ShareUser GV-PC\veyonupdate -SharePassword "..."

.EXAMPLE
    # student computer with Shadow Defender: the password is asked for and stored encrypted
    .\Install-VeyonAutoUpdate.ps1 -Source \\GV-PC\VeyonUpdate -ShadowDefenderPassword ask

.EXAMPLE
    # teacher computer: also installs Veyon Master
    .\Install-VeyonAutoUpdate.ps1 -Source \\GV-PC\VeyonUpdate -Role Teacher
#>
param(
	[Parameter(Mandatory = $true)][string]$Source,
	[ValidateSet("Student", "Teacher")][string]$Role = "Student",
	[string]$Location = "",
	[string]$ShareUser = "",
	[string]$SharePassword = "",
	# Shadow Defender password, for freezing/unfreezing through ShadowDefender.txt in the update folder;
	# pass "ask" to be prompted for it
	[string]$ShadowDefenderPassword = "",
	[int]$IntervalMinutes = 30
)

$ErrorActionPreference = "Stop"

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator))
{
	throw "Please run this script as administrator."
}

$DataDir = Join-Path $env:ProgramData "VeyonUpdate"
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null

# only administrators and SYSTEM may change the script which runs as SYSTEM
& icacls.exe $DataDir /inheritance:r /grant:r "*S-1-5-18:(OI)(CI)F" "*S-1-5-32-544:(OI)(CI)F" | Out-Null

Copy-Item -Force (Join-Path $PSScriptRoot "Sync-Veyon.ps1") (Join-Path $DataDir "Sync-Veyon.ps1")

$settings = [ordered]@{
	Source = $Source
	Role = $Role
	Location = $Location
}

if ($ShareUser)
{
	if (-not $SharePassword)
	{
		$secure = Read-Host -AsSecureString "Password for $ShareUser"
		$SharePassword = [Runtime.InteropServices.Marshal]::PtrToStringAuto(
			[Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure))
	}
	Add-Type -AssemblyName System.Security
	# LocalMachine scope: readable by SYSTEM on this computer only
	$protected = [Security.Cryptography.ProtectedData]::Protect(
		[Text.Encoding]::UTF8.GetBytes($SharePassword), $null, [Security.Cryptography.DataProtectionScope]::LocalMachine)
	$settings.ShareUser = $ShareUser
	$settings.SharePassword = [Convert]::ToBase64String($protected)
}

if ($ShadowDefenderPassword)
{
	if ($ShadowDefenderPassword -eq "ask")
	{
		$secure = Read-Host -AsSecureString "Shadow Defender password (leave empty if not used)"
		$ShadowDefenderPassword = [Runtime.InteropServices.Marshal]::PtrToStringAuto(
			[Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure))
	}
	if ($ShadowDefenderPassword)
	{
		Add-Type -AssemblyName System.Security
		$protected = [Security.Cryptography.ProtectedData]::Protect(
			[Text.Encoding]::UTF8.GetBytes($ShadowDefenderPassword), $null, [Security.Cryptography.DataProtectionScope]::LocalMachine)
		$settings.ShadowDefenderPassword = [Convert]::ToBase64String($protected)
	}
}

$settings | ConvertTo-Json | Set-Content -Path (Join-Path $DataDir "settings.json") -Encoding UTF8

$taskName = "Veyon Auto Update"
$action = New-ScheduledTaskAction -Execute "powershell.exe" `
	-Argument "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$DataDir\Sync-Veyon.ps1`""
$startup = New-ScheduledTaskTrigger -AtStartup
$startup.Delay = "PT1M"
$periodic = New-ScheduledTaskTrigger -Once -At (Get-Date).AddMinutes(5) `
	-RepetitionInterval (New-TimeSpan -Minutes $IntervalMinutes)
$taskSettings = New-ScheduledTaskSettingsSet -StartWhenAvailable -MultipleInstances IgnoreNew `
	-ExecutionTimeLimit (New-TimeSpan -Minutes 30)
$taskPrincipal = New-ScheduledTaskPrincipal -UserId "SYSTEM" -LogonType ServiceAccount -RunLevel Highest

Register-ScheduledTask -TaskName $taskName -Action $action -Trigger @($startup, $periodic) `
	-Settings $taskSettings -Principal $taskPrincipal -Force | Out-Null

Write-Output "Scheduled task '$taskName' registered. Running first update now..."
Start-ScheduledTask -TaskName $taskName

# wait for the first run (installing Veyon takes a minute)
$deadline = (Get-Date).AddMinutes(10)
Start-Sleep -Seconds 3
while ((Get-ScheduledTask -TaskName $taskName).State -eq "Running" -and (Get-Date) -lt $deadline)
{
	Start-Sleep -Seconds 3
}

$log = Join-Path $DataDir "sync.log"
if (Test-Path $log)
{
	Get-Content $log -Tail 15
}
Write-Output "Done. Log file: $log"
