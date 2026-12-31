#Requires -Version 7.0
# Checks that the release exes run on the pinned VC++ runtime. Every function an exe or DLL imports from a runtime DLL,
# delay loaded imports included, must be exported by that DLL in the bundled redistributable. A newer toolset can import
# functions that only a newer runtime exports, and the loader then refuses to start the game.
# The game must also start on Windows 7, so no file may import a system function that Windows 7 lacks.
param(
   [string]$BuildDir = "",
   [string[]]$Files = @(),
   [string]$RedistDir = "",
   [string]$MaxRuntime = "14.44.35211",
   [string]$Toolset = "14.44",
   [string]$VsPath = ""
)

$ErrorActionPreference = "Stop"
. "$PSScriptRoot\ReleaseCommon.ps1"

if (-not $RedistDir)
{
   $RedistDir = $DefaultRedistDir
}
if (-not (Test-Path -LiteralPath $RedistDir -PathType Container))
{
   throw "The redistributable folder $RedistDir does not exist. Pass -RedistDir."
}

# The release exes and the DLLs beside them, from the build folder of each game.
$targets = [Collections.Generic.List[string]]::new()
foreach ($file in $Files)
{
   $targets.Add([IO.Path]::GetFullPath($file))
}
if ($BuildDir)
{
   foreach ($game in $ReleaseGames.Keys)
   {
      $dir = Join-Path $BuildDir $ReleaseGames[$game].BuildSubdir
      if (Test-Path -LiteralPath $dir -PathType Container)
      {
         Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Extension -in ".exe", ".dll" } | ForEach-Object { $targets.Add($_.FullName) }
      }
   }
}
if ($targets.Count -eq 0)
{
   throw "Nothing to check. Pass -BuildDir or -Files."
}

$dumpbin = Get-Dumpbin $VsPath $Toolset

# The exported names of each runtime DLL, keyed by the lowercase file name.
$exports = @{}
foreach ($dll in Get-ChildItem -LiteralPath $RedistDir -Filter *.dll)
{
   $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
   foreach ($line in & $dumpbin /nologo /exports $dll.FullName)
   {
      # ordinal hint RVA name, or ordinal hint name for a forwarded export
      if ($line -match "^\s+\d+\s+[0-9A-F]+\s+(?:[0-9A-F]{8}\s+)?(\S+)")
      {
         $names.Add($Matches[1]) | Out-Null
      }
   }
   if ($LASTEXITCODE -ne 0 -or $names.Count -eq 0)
   {
      throw "dumpbin /exports $($dll.Name) listed no exports."
   }
   $exports[$dll.Name.ToLowerInvariant()] = $names
}

# System functions that Windows 8 or later added, which a static library can import without the game code using them.
$windows8Only = [Collections.Generic.HashSet[string]]::new([string[]]@(
   "WaitOnAddress", "WakeByAddressSingle", "WakeByAddressAll", "GetSystemTimePreciseAsFileTime", "SetThreadDescription",
   "GetThreadDescription", "CreateFile2", "CopyFile2", "GetOverlappedResultEx", "PrefetchVirtualMemory", "DiscardVirtualMemory",
   "OfferVirtualMemory", "ReclaimVirtualMemory", "VirtualAlloc2", "MapViewOfFile3", "GetProcessMitigationPolicy",
   "SetProcessMitigationPolicy", "GetFirmwareType", "IsWow64Process2", "GetSystemCpuSetInformation", "SetThreadSelectedCpuSets",
   "SetThreadInformation", "GetThreadInformation", "SetProcessInformation", "GetProcessInformation", "GetCurrentPackageId",
   "GetCurrentPackageFullName", "InitializeSynchronizationBarrier", "EnterSynchronizationBarrier", "SetThreadpoolTimerEx",
   "SetThreadpoolWaitEx", "GetDpiForWindow", "GetDpiForSystem", "SetProcessDpiAwarenessContext", "SetThreadDpiAwarenessContext",
   "GetSystemMetricsForDpi", "AdjustWindowRectExForDpi", "EnableNonClientDpiScaling", "GetPointerInfo", "GetPointerType",
   "EnableMouseInPointer", "CreateDXGIFactory2", "ProcessPrng", "BCryptHash"), [StringComparer]::Ordinal)
# Windows 7 has none of the api-ms-win-core and similar API set DLLs that import libraries such as synchronization.lib name.
# The api-ms-win-crt sets come with the VC++ redistributable.
function Test-NeedsWindows8([string]$module, [string]$name)
{
   return ($module.StartsWith("api-ms-win-") -and -not $module.StartsWith("api-ms-win-crt-")) -or $windows8Only.Contains($name)
}

$failures = [Collections.Generic.List[string]]::new()
foreach ($target in $targets)
{
   $lines = & $dumpbin /nologo /imports $target
   if ($LASTEXITCODE -ne 0)
   {
      throw "dumpbin /imports $target failed."
   }

   # $module is the DLL whose imports follow, $dll the same DLL only when it is a runtime DLL.
   $module = $null
   $dll = $null
   $checked = 0
   foreach ($line in $lines)
   {
      if ($line -match "^    (\S+\.dll)$")
      {
         $module = $Matches[1].ToLowerInvariant()
         $dll = if ($exports.ContainsKey($module)) { $module } else { $null }
         continue
      }
      # A section heading such as Summary ends the list of the current DLL.
      if ($line -match "^  \S")
      {
         $module = $null
         $dll = $null
         continue
      }
      if ($null -eq $module -or $line -match "Characteristics$")
      {
         continue
      }
      if ($line -match "^\s+Ordinal\s+(\d+)$")
      {
         if ($null -ne $dll)
         {
            $failures.Add("$(Split-Path -Leaf $target) imports ordinal $($Matches[1]) of $dll, which cannot be checked by name.")
         }
         continue
      }
      # hint name for a plain import, address hint name for a delay loaded one
      if ($line -match "^\s+(?:[0-9A-F]{8}\s+)?[0-9A-F]+\s+(\S+)$")
      {
         $name = $Matches[1]
         if (Test-NeedsWindows8 $module $name)
         {
            $failures.Add("$(Split-Path -Leaf $target) imports $name from $module, which Windows 7 does not have.")
         }
         if ($null -eq $dll)
         {
            continue
         }
         $checked += 1
         if (-not $exports[$dll].Contains($name))
         {
            $failures.Add("$(Split-Path -Leaf $target) imports $name from $dll, which the runtime in $RedistDir does not export.")
         }
      }
   }
   Write-Host "Checked $checked runtime imports of $(Split-Path -Leaf $target)."
}

if ($failures.Count -gt 0)
{
   $failures | ForEach-Object { Write-Host $_ }
   throw "$($failures.Count) import check failure(s)."
}
Write-Host "All runtime imports are exported by $RedistDir and no file needs Windows 8 or later."
