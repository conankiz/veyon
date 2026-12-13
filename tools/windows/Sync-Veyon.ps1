<#
.SYNOPSIS
    Keeps Veyon on this computer in sync with a shared update folder.

.DESCRIPTION
    Run by the scheduled task "Veyon Auto Update" (as SYSTEM, at startup and periodically).
    The update folder may contain:

      veyon-<version>-win64-setup.exe   Veyon installer; installed silently if newer than the installed version
      *.dll                             plugins (networkdiscovery.dll, demo.dll); copied into the plugins folder when they differ
      veyon-config.json                 exported configuration; imported when it changed
      <name>_public_key.pem             public key of the teacher computer; imported on student computers
      Sync-Veyon.ps1                    newer version of this script; replaces the installed copy and runs right away
      ShadowDefender.txt                "exit" or "enter" (optionally followed by drive letters, default C):
                                        Shadow Defender mode wanted on student computers, see Sync-ShadowDefender

    Only what changed is applied, and the Veyon Service is restarted once if needed.
    Everything is logged to C:\ProgramData\VeyonUpdate\sync.log.
#>
param(
	[string]$Source,
	[string]$Role
)

$ErrorActionPreference = "Stop"

$DataDir = Join-Path $env:ProgramData "VeyonUpdate"
$SettingsFile = Join-Path $DataDir "settings.json"
$StateFile = Join-Path $DataDir "state.json"
$LogFile = Join-Path $DataDir "sync.log"

New-Item -ItemType Directory -Force -Path $DataDir | Out-Null

# runs a native program, ignoring its error output: with $ErrorActionPreference = "Stop", Windows PowerShell
# turns redirected stderr lines into terminating errors
function Invoke-Quiet
{
	$previous = $ErrorActionPreference
	$ErrorActionPreference = "Continue"
	try
	{
		$program, $arguments = $args
		& $program @arguments 2>&1 | Out-Null
		return $LASTEXITCODE
	}
	finally
	{
		$ErrorActionPreference = $previous
	}
}

function Write-Log([string]$Message)
{
	$line = "{0:yyyy-MM-dd HH:mm:ss}  {1}" -f (Get-Date), $Message
	Add-Content -Path $LogFile -Value $line -Encoding UTF8
	Write-Output $line
}

# log unexpected errors instead of failing silently in the scheduled task
trap
{
	Write-Log "ERROR: $($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))"
	exit 1
}

# keep the log small
if ((Test-Path $LogFile) -and (Get-Item $LogFile).Length -gt 1MB)
{
	Move-Item -Force $LogFile "$LogFile.old"
}

$settings = @{}
if (Test-Path $SettingsFile)
{
	$json = Get-Content $SettingsFile -Raw | ConvertFrom-Json
	$json.PSObject.Properties | ForEach-Object { $settings[$_.Name] = $_.Value }
}
if ($Source) { $settings.Source = $Source }
if ($Role) { $settings.Role = $Role }

if (-not $settings.Source)
{
	Write-Log "ERROR: no update folder configured"
	exit 1
}

$state = @{}
if (Test-Path $StateFile)
{
	$json = Get-Content $StateFile -Raw | ConvertFrom-Json
	$json.PSObject.Properties | ForEach-Object { $state[$_.Name] = $_.Value }
}

function Save-State
{
	$state | ConvertTo-Json | Set-Content -Path $StateFile -Encoding UTF8
}

# connect to the share with stored credentials (needed in workgroups, where SYSTEM has no network identity)
$mappedShare = $null
if ($settings.ShareUser -and $settings.SharePassword -and $settings.Source.StartsWith("\\"))
{
	try
	{
		Add-Type -AssemblyName System.Security
		$protected = [Convert]::FromBase64String($settings.SharePassword)
		$plain = [Text.Encoding]::UTF8.GetString(
			[Security.Cryptography.ProtectedData]::Unprotect($protected, $null, [Security.Cryptography.DataProtectionScope]::LocalMachine))
		$shareRoot = ($settings.Source -split '\\' | Where-Object { $_ } | Select-Object -First 2) -join '\'
		$mappedShare = "\\$shareRoot"
		Invoke-Quiet net.exe use $mappedShare /user:$($settings.ShareUser) $plain /persistent:no | Out-Null
	}
	catch
	{
		Write-Log "WARNING: could not connect to share: $($_.Exception.Message)"
	}
}

try
{
	if (-not (Test-Path $settings.Source))
	{
		Write-Log "update folder $($settings.Source) not reachable, trying again later"
		exit 0
	}


	# a new version of this script in the update folder replaces the installed copy and is run right after this run
	$selfUpdated = $false
	$newScript = Join-Path $settings.Source "Sync-Veyon.ps1"
	$thisScript = Join-Path $DataDir "Sync-Veyon.ps1"
	if ((Test-Path $newScript) -and $PSCommandPath -eq $thisScript -and
		(Get-FileHash -Algorithm SHA256 $newScript).Hash -ne (Get-FileHash -Algorithm SHA256 $thisScript).Hash)
	{
		Copy-Item -Force $newScript "$thisScript.new"
		Move-Item -Force "$thisScript.new" $thisScript
		Write-Log "Sync-Veyon.ps1 updated, running the new version"
		$selfUpdated = $true
		exit 0  # runs the finally block below, which starts the new version
	}

	# --- Shadow Defender (freeze software) ------------------------------------------------------------------
	# ShadowDefender.txt in the update folder names the wanted mode: "exit" (unfrozen, e.g. to install software)
	# or "enter" (frozen). The current mode is read with "CmdTool /list", so the command is only carried out
	# when the computer is not yet in the wanted mode. Leaving shadow mode needs a reboot; to never end up in a
	# reboot loop, the attempts are counted in a file which is committed through shadow mode.

	$ShadowStateFile = Join-Path $DataDir "shadow-defender.json"

	function Get-ShadowDefenderPassword
	{
		if (-not $settings.ShadowDefenderPassword) { return $null }
		Add-Type -AssemblyName System.Security
		$protected = [Convert]::FromBase64String($settings.ShadowDefenderPassword)
		return [Text.Encoding]::UTF8.GetString(
			[Security.Cryptography.ProtectedData]::Unprotect($protected, $null, [Security.Cryptography.DataProtectionScope]::LocalMachine))
	}

	function Invoke-ShadowDefender([string]$CmdTool, [string[]]$Arguments)
	{
		# CmdTool is a GUI program: wait for it explicitly and capture its output through a file
		$outFile = Join-Path $DataDir "cmdtool.out"
		Remove-Item -Force $outFile -ErrorAction SilentlyContinue
		$quoted = $Arguments | ForEach-Object { if ($_ -match '\s') { "`"$_`"" } else { $_ } }
		$process = Start-Process -FilePath $CmdTool -ArgumentList $quoted -PassThru -NoNewWindow `
			-RedirectStandardOutput $outFile
		$null = $process.Handle  # keeps the exit code available
		if (-not $process.WaitForExit(120000))
		{
			$process.Kill()
			throw "Shadow Defender CmdTool did not finish"
		}
		$output = if (Test-Path $outFile) { Get-Content $outFile -Raw } else { "" }
		Remove-Item -Force $outFile -ErrorAction SilentlyContinue
		return [pscustomobject]@{ ExitCode = $process.ExitCode; Output = "$output" }
	}

	function Get-ShadowRequest
	{
		$file = Join-Path $settings.Source "ShadowDefender.txt"
		if ($settings.Role -eq "Teacher" -or -not (Test-Path $file)) { return $null }
		$line = Get-Content $file | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith("#") } |
			Select-Object -First 1
		if (-not $line) { return $null }
		$words = @($line.ToLower() -split "[\s,;]+" | Where-Object { $_ })
		$action = $words[0]
		if ($action -notin @("exit", "enter"))
		{
			Write-Log "WARNING: ShadowDefender.txt: unknown command '$($words[0])' (use exit or enter)" | Out-Host
			return $null
		}
		$drives = @($words | Select-Object -Skip 1 | ForEach-Object { $_.TrimEnd(':').ToUpper() } |
			Where-Object { $_ -match '^[A-Z]$' })
		if ($drives.Count -eq 0) { $drives = @("C") }

		$cmdTool = Join-Path ${env:ProgramFiles} "Shadow Defender\CmdTool.exe"
		if ($settings.ShadowDefenderCmdTool) { $cmdTool = $settings.ShadowDefenderCmdTool }
		if (-not (Test-Path $cmdTool))
		{
			Write-Log "WARNING: ShadowDefender.txt found but Shadow Defender is not installed ($cmdTool)" | Out-Host
			return $null
		}
		$password = Get-ShadowDefenderPassword
		if (-not $password)
		{
			Write-Log "WARNING: ShadowDefender.txt found but no Shadow Defender password configured (Install-VeyonAutoUpdate.ps1 -ShadowDefenderPassword)" | Out-Host
			return $null
		}

		$list = Invoke-ShadowDefender $cmdTool @("/pwd:$password", "/list")
		$frozen = @([regex]::Matches($list.Output, '(?im)^\s*([A-Z]):\s*is in shadow mode') |
			ForEach-Object { $_.Groups[1].Value.ToUpper() })

		if ($action -eq "exit") { $pending = @($drives | Where-Object { $_ -in $frozen }) }
		else { $pending = @($drives | Where-Object { $_ -notin $frozen }) }

		return [pscustomobject]@{
			Action = $action
			Drives = $drives
			Pending = $pending
			Key = "$action $($drives -join ',') $((Get-Item $file).LastWriteTimeUtc.Ticks)"
			CmdTool = $cmdTool
			Password = $password
		}
	}

	# leaves shadow mode (reboots the computer) if requested; called before anything else is updated, because
	# changes made in shadow mode would be lost
	function Exit-ShadowMode($Request)
	{
		if (-not $Request -or $Request.Action -ne "exit" -or $Request.Pending.Count -eq 0) { return }

		$shadowState = @{ Key = ""; Attempts = 0 }
		if (Test-Path $ShadowStateFile)
		{
			$json = Get-Content $ShadowStateFile -Raw | ConvertFrom-Json
			$shadowState.Key = "$($json.Key)"
			$shadowState.Attempts = [int]$json.Attempts
		}
		if ($shadowState.Key -ne $Request.Key)
		{
			$shadowState = @{ Key = $Request.Key; Attempts = 0 }
		}
		if ($shadowState.Attempts -ge 2)
		{
			Write-Log "WARNING: still in shadow mode after $($shadowState.Attempts) attempts to leave it, giving up (save ShadowDefender.txt again to retry)"
			return
		}

		$shadowState.Attempts++
		$shadowState | ConvertTo-Json | Set-Content -Path $ShadowStateFile -Encoding UTF8
		# write the attempt counter through to the real disk, so it survives the reboot
		$commit = Invoke-ShadowDefender $Request.CmdTool @("/pwd:$($Request.Password)", "/commit:$ShadowStateFile")
		if ($commit.ExitCode -ne 0)
		{
			# without the counter, only allow one attempt per uptime window, so a failing exit can't loop quickly
			$uptime = (Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime
			if ($uptime.TotalMinutes -lt 20)
			{
				Write-Log "WARNING: could not commit $ShadowStateFile ($($commit.ExitCode)), leaving shadow mode after 20 minutes uptime"
				return
			}
		}

		Write-Log "Shadow Defender: leaving shadow mode on $($Request.Pending -join ', ') (attempt $($shadowState.Attempts)), rebooting"
		$drives = ($Request.Pending | ForEach-Object { "$($_):" }) -join ""
		$result = Invoke-ShadowDefender $Request.CmdTool @("/pwd:$($Request.Password)", "/exit:$drives", "/reboot")
		Write-Log "ERROR: Shadow Defender did not reboot ($($result.ExitCode)) $($result.Output.Trim())"
	}

	# enters shadow mode if requested; called after all updates, so they are kept
	function Enter-ShadowMode($Request)
	{
		if (-not $Request -or $Request.Action -ne "enter" -or $Request.Pending.Count -eq 0) { return }
		$drives = ($Request.Pending | ForEach-Object { "$($_):" }) -join ""
		$result = Invoke-ShadowDefender $Request.CmdTool @("/pwd:$($Request.Password)", "/enter:$drives")
		if ($result.ExitCode -eq 0)
		{
			Write-Log "Shadow Defender: entered shadow mode on $($Request.Pending -join ', ')"
			Remove-Item -Force $ShadowStateFile -ErrorAction SilentlyContinue
		}
		else
		{
			Write-Log "ERROR: Shadow Defender could not enter shadow mode ($($result.ExitCode)) $($result.Output.Trim())"
		}
	}

	$shadowRequest = $null
	try
	{
		$shadowRequest = Get-ShadowRequest
		Exit-ShadowMode $shadowRequest
	}
	catch
	{
		Write-Log "ERROR: Shadow Defender: $($_.Exception.Message)"
	}

	function Get-VeyonDir
	{
		$appPath = Get-ItemProperty -Path "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\veyon-master.exe" -ErrorAction SilentlyContinue
		if ($appPath -and $appPath.'(default)') { return Split-Path $appPath.'(default)' }
		$uninstall = Get-ItemProperty -Path "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Veyon" -ErrorAction SilentlyContinue
		if ($uninstall -and $uninstall.UninstallString) { return Split-Path ($uninstall.UninstallString.Trim('"')) }
		$default = Join-Path $env:ProgramFiles "Veyon"
		if (Test-Path (Join-Path $default "veyon-service.exe")) { return $default }
		return $null
	}

	function Get-InstalledVersion([string]$VeyonDir)
	{
		if (-not $VeyonDir) { return ConvertTo-Version "0" }
		$core = Join-Path $VeyonDir "veyon-core.dll"
		if (-not (Test-Path $core)) { return ConvertTo-Version "0" }
		return ConvertTo-Version ((Get-Item $core).VersionInfo.ProductVersion -replace '[^0-9.].*$', '')
	}

	# "4.11.7" and "4.11.7.0" must compare equal ([version] treats a missing part as lower than 0)
	function ConvertTo-Version([string]$Text)
	{
		$parts = @($Text -split '\.' | Where-Object { $_ -ne "" } | ForEach-Object { [int]$_ })
		while ($parts.Count -lt 4) { $parts += 0 }
		return [version]::new($parts[0], $parts[1], $parts[2], $parts[3])
	}

	function Get-FileHashString([string]$Path)
	{
		return (Get-FileHash -Algorithm SHA256 -Path $Path).Hash
	}

	$veyonDir = Get-VeyonDir
	$installedVersion = Get-InstalledVersion $veyonDir
	$restartService = $false

	# 1. Veyon itself
	$installer = Get-ChildItem -Path $settings.Source -Filter "veyon-*-win64-setup.exe" -ErrorAction SilentlyContinue |
		ForEach-Object {
			if ($_.Name -match '^veyon-(\d+\.\d+\.\d+(\.\d+)?)-win64-setup\.exe$') {
				[pscustomobject]@{ File = $_; Version = ConvertTo-Version $Matches[1] }
			}
		} | Sort-Object Version -Descending | Select-Object -First 1

	if ($installer -and $installer.Version -gt $installedVersion)
	{
		Write-Log "installing Veyon $($installer.Version) (installed: $installedVersion)"
		$localInstaller = Join-Path $env:TEMP $installer.File.Name
		Copy-Item -Force $installer.File.FullName $localInstaller

		$arguments = @("/S")
		if ($settings.Role -ne "Teacher") { $arguments += "/NoMaster" }
		$process = Start-Process -FilePath $localInstaller -ArgumentList $arguments -Wait -PassThru
		Remove-Item -Force $localInstaller -ErrorAction SilentlyContinue

		if ($process.ExitCode -ne 0)
		{
			Write-Log "ERROR: installer failed with exit code $($process.ExitCode)"
			exit 1
		}

		$veyonDir = Get-VeyonDir
		$installedVersion = Get-InstalledVersion $veyonDir
		Write-Log "Veyon $installedVersion installed"

		# the installer resets the plugin folder and starts the service again: re-apply everything
		$state.Remove("ConfigHash")
		$restartService = $true
	}

	if (-not $veyonDir)
	{
		Write-Log "Veyon is not installed and no installer found in update folder"
		exit 0
	}

	$wcli = Join-Path $veyonDir "veyon-wcli.exe"

	# 2. plugins: every DLL in the update folder replaces the plugin of the same name
	#    (networkdiscovery.dll, demo.dll with window sharing, ...)
	foreach ($plugin in Get-ChildItem -Path $settings.Source -Filter "*.dll" -ErrorAction SilentlyContinue)
	{
		$installedPlugin = Join-Path $veyonDir "plugins\$($plugin.Name)"
		# left over from an update while the old file was in use
		Remove-Item -Force "$installedPlugin.old" -ErrorAction SilentlyContinue
		$sourceHash = Get-FileHashString $plugin.FullName
		$installedHash = if (Test-Path $installedPlugin) { Get-FileHashString $installedPlugin } else { "" }

		if ($sourceHash -ne $installedHash)
		{
			Write-Log "updating $($plugin.Name)"
			# a loaded DLL (e.g. by a running Veyon Master) can't be overwritten but can be renamed,
			# so the service keeps running and loads the new file when it is restarted below
			$oldPlugin = "$installedPlugin.old"
			Remove-Item -Force $oldPlugin -ErrorAction SilentlyContinue
			if (Test-Path $installedPlugin)
			{
				Move-Item -Force $installedPlugin $oldPlugin
			}
			Copy-Item -Force $plugin.FullName $installedPlugin
			$restartService = $true
		}
	}

	# 3. configuration
	$config = Join-Path $settings.Source "veyon-config.json"
	if (Test-Path $config)
	{
		$configHash = Get-FileHashString $config
		if ($state.ConfigHash -ne $configHash)
		{
			Write-Log "importing veyon-config.json"
			$localConfig = Join-Path $DataDir "veyon-config.json"
			Copy-Item -Force $config $localConfig
			$exitCode = Invoke-Quiet $wcli config import $localConfig
			if ($exitCode -ne 0)
			{
				Write-Log "ERROR: configuration import failed ($exitCode)"
			}
			else
			{
				# per-computer settings which must survive a shared configuration
				if ($settings.Location)
				{
					Invoke-Quiet $wcli config set NetworkDiscovery/Location $settings.Location | Out-Null
				}
				$state.ConfigHash = $configHash
				$restartService = $true
			}
		}
	}

	# 4. public keys of the teacher computer(s) for key file authentication, exported as <name>_public_key.pem
	if ($settings.Role -ne "Teacher")
	{
		foreach ($keyFile in Get-ChildItem -Path $settings.Source -Filter "*_public_key.pem" -ErrorAction SilentlyContinue)
		{
			$keyName = $keyFile.Name -replace '_public_key\.pem$', ''
			$keyHash = Get-FileHashString $keyFile.FullName
			$stateKey = "PublicKey_$keyName"
			if ($state[$stateKey] -ne $keyHash)
			{
				Write-Log "importing public key $keyName"
				$localKey = Join-Path $DataDir $keyFile.Name
				Copy-Item -Force $keyFile.FullName $localKey
				# an existing key with this name must be removed first
				Invoke-Quiet $wcli authkeys delete "$keyName/public" | Out-Null
				$exitCode = Invoke-Quiet $wcli authkeys import "$keyName/public" $localKey
				if ($exitCode -ne 0)
				{
					Write-Log "ERROR: importing public key $keyName failed ($LASTEXITCODE)"
				}
				else
				{
					$state[$stateKey] = $keyHash
					$restartService = $true
				}
			}
		}
	}

	if ($restartService)
	{
		Invoke-Quiet $wcli service stop | Out-Null
		Start-Sleep -Seconds 2
		Invoke-Quiet $wcli service start | Out-Null
		Write-Log "Veyon Service restarted"
	}

	Save-State

	try
	{
		Enter-ShadowMode $shadowRequest
	}
	catch
	{
		Write-Log "ERROR: Shadow Defender: $($_.Exception.Message)"
	}
}
catch
{
	Write-Log "ERROR: $($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))"
	$failed = $true
}
finally
{
	# the Veyon Service must always run, whatever happened above (also repairs a service stopped by older versions)
	$service = Get-Service -Name VeyonService -ErrorAction SilentlyContinue
	if ($service -and $service.Status -ne "Running")
	{
		Write-Log "Veyon Service was $($service.Status), starting it"
		Start-Service -Name VeyonService -ErrorAction SilentlyContinue
	}

	if ($mappedShare)
	{
		Invoke-Quiet net.exe use $mappedShare /delete /y | Out-Null
	}

	if ($selfUpdated)
	{
		& powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $thisScript
	}
}

if ($failed)
{
	exit 1
}
