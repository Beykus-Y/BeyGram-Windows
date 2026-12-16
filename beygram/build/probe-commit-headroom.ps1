# Bounded same-VM activation: create one additional fixed-size pagefile so
# the ACTIVE Windows commit limit rises on a disposable GitHub-hosted runner
# before the credentialed compile. Derived from the verified proof in PR #32
# (head 0cbc6827b98cfd1a109ec39ffdfcc7f6fdcfb91d, hosted run 48935544449):
# commit limit 20261367808 -> 54621106176 bytes (exactly +32 GiB), the new
# pagefile active at 32768 MiB, the pre-existing pagefile retained, and
# 51958448128 bytes (~48.39 GiB) of startup headroom. The failed production
# run 48916565257 reached MSVC C1060 with 18 MiB of commit headroom after
# /MP1 and the warm dependency restore had both been verified.
#
# Why this mechanism: Win32_PageFileSetting and the PagingFiles registry
# value are startup settings (Microsoft Learn: Win32_PageFileSetting) and
# do not by themselves raise the runtime limit. This helper therefore never
# writes WMI pagefile settings or the registry. It exercises the same-boot
# mechanism used by SMSS (NtCreatePagingFile, reached through ntdll) on a
# fixed local volume using a dedicated file name, then measures the result
# with GetPerformanceInfo, whose CommitLimit member can change if pagefiles
# have been added.
# NtCreatePagingFile is undocumented; a positive hosted run proves only
# this runner image class at run time.
#
# Boundaries, all fail-closed:
# - Invocation context is verified before anything is created: genuine
#   GitHub-hosted Windows X64 (runner.os/arch/environment passed by the
#   workflow), this repository, and either a push to DEV or a same-repo
#   pull request against DEV. Everything else is denied.
# - Disposable runner only. Creating a pagefile keeps it in use until the
#   machine shuts down; the caller must pass the explicit accept switch.
# - No downloads, no external executables, no registry/WMI writes, no
#   reboot, no persistent settings, no new privileges. The helper only
#   enables SeCreatePagefilePrivilege when the token already holds it
#   (Administrators by default), verifies it, and fails otherwise.
# - Fixed sizing only: minimum == maximum == size == 32 GiB (32768 MiB).
# - Disk guard: the paging volume is calculated from local fixed drives,
#   never hardcoded. Only the verified hosted filesystem codes NTFS and
#   REFS are eligible (hosted evidence: the system volume carries the old
#   NTFS pagefile, and runner-images issue 15315 moved the data volume to
#   ReFS from 2026-11-30; the proof run created its pagefile there). For
#   the paging, workspace, temp and output volumes, the conservative
#   minimum of total-free and caller-available space must keep at least
#   the 10 GiB production reserve after the new pagefile is subtracted
#   once from the paging volume.
# - Proof guards: the new pagefile must be active at exactly 32768 MiB,
#   every pre-existing active pagefile must remain at its exact size, the
#   measured commit-limit delta must cover the request, and live startup
#   headroom (limit minus total) must be at least 45 GiB. A dedicated file
#   name is used so an existing active pagefile on the volume is untouched.
# - Evidence contains only allowlisted codes and numbers (error_code,
#   NTSTATUS name/hex, validated drive-root and filesystem codes, byte
#   counts). Arbitrary exception text, paths, raw environment values and
#   arguments are never emitted; failures map to fixed error codes.
# - Callers invoke this file directly, before any API credential check or
#   injection, from a fresh no-profile noninteractive child process.

[CmdletBinding()]
param(
    [ValidateRange(32, 32)]
    [int]$SizeGiB = 32,

    [string]$OutputPath = '',

    [switch]$DryRun,

    [switch]$IAcceptActivePagefileOnDisposableRunner
)

$ErrorActionPreference = 'Stop'
$script:BeygramSpikeReserveBytes = [long](10GB)
$script:BeygramSpikeMinGiB = 32
$script:BeygramSpikeMaxGiB = 32
$script:BeygramSpikeMinStartupHeadroomBytes = [long](45GB)
$script:BeygramPagefileAllowedFilesystemCodes = @('NTFS', 'REFS')
$script:BeygramActivationRepository = 'Beykus-Y/BeyGram-Windows'

function Test-BeygramSpikeSizeGiB {
    param([int]$SizeGiB)
    return ($SizeGiB -ge $script:BeygramSpikeMinGiB -and $SizeGiB -le $script:BeygramSpikeMaxGiB)
}

function ConvertTo-BeygramFilesystemCode {
    param([AllowEmptyString()][string]$DriveFormat)
    if ([string]::IsNullOrWhiteSpace($DriveFormat)) {
        return $null
    }
    if ($DriveFormat -ieq 'NTFS') {
        return 'NTFS'
    }
    if ($DriveFormat -ieq 'ReFS') {
        return 'REFS'
    }
    return $null
}

function Test-BeygramPagefileActivationContext {
    param(
        [AllowEmptyString()][string]$Repository,
        [AllowEmptyString()][string]$EventName,
        [AllowEmptyString()][string]$RefName,
        [AllowEmptyString()][string]$BaseRef,
        [AllowEmptyString()][string]$HeadRepository,
        [AllowEmptyString()][string]$RunnerOS,
        [AllowEmptyString()][string]$RunnerArch,
        [AllowEmptyString()][string]$RunnerEnvironment,
        [bool]$IsWindowsPlatform,
        [bool]$IsX64Process
    )
    if (-not $IsWindowsPlatform -or -not $IsX64Process) {
        return $false
    }
    if ($RunnerOS -cne 'Windows' -or $RunnerArch -cne 'X64' -or
        $RunnerEnvironment -cne 'github-hosted') {
        return $false
    }
    if ($Repository -cne $script:BeygramActivationRepository) {
        return $false
    }
    if ($EventName -ceq 'push') {
        return ($RefName -ceq 'DEV' -and [string]::IsNullOrEmpty($BaseRef) -and
            [string]::IsNullOrEmpty($HeadRepository))
    }
    if ($EventName -ceq 'workflow_dispatch') {
        return ($RefName -ceq 'DEV' -and [string]::IsNullOrEmpty($BaseRef) -and
            [string]::IsNullOrEmpty($HeadRepository))
    }
    if ($EventName -ceq 'pull_request') {
        return ($BaseRef -ceq 'DEV' -and
            $HeadRepository -ceq $script:BeygramActivationRepository)
    }
    return $false
}

function Get-BeygramActivationErrorCode {
    param([AllowEmptyString()][string]$Stage)
    switch ($Stage) {
        'guard_context' { return 'GUARD_CONTEXT_DENIED' }
        'size' { return 'SIZE_NOT_FIXED_32' }
        'accept_switch' { return 'ACCEPT_SWITCH_MISSING' }
        'active_pagefiles_before' { return 'ACTIVE_PAGEFILES_UNAVAILABLE' }
        'active_pagefiles_after' { return 'ACTIVE_PAGEFILES_UNAVAILABLE' }
        'disk_before' { return 'DISK_SAFETY_FAILED' }
        'disk_after' { return 'DISK_SAFETY_FAILED' }
        'native_init' { return 'NATIVE_INIT_FAILED' }
        'native_counters_before' { return 'NATIVE_COUNTERS_FAILED' }
        'native_counters_after' { return 'NATIVE_COUNTERS_FAILED' }
        'create_pagefile' { return 'CREATE_PAGEFILE_FAILED' }
        default { return 'ACTIVATION_FAILED' }
    }
}

function Test-BeygramOldPagefilesRetained {
    param(
        [object[]]$BeforePagefiles = @(),
        [object[]]$AfterPagefiles = @()
    )
    if (@($BeforePagefiles).Count -eq 0) {
        return $false
    }
    foreach ($before in @($BeforePagefiles)) {
        $rootKey = Get-BeygramPagefileRootKey -Path (
            [string](Get-BeygramSpikeValue -InputObject $before -Name 'Name'))
        $sizeValue = Get-BeygramSpikeValue -InputObject $before -Name 'AllocatedBaseSizeMiB'
        if ($rootKey -cnotmatch '^[A-Z]:$' -or $null -eq $sizeValue -or
            [long]$sizeValue -le 0) {
            return $false
        }
        $found = $false
        foreach ($after in @($AfterPagefiles)) {
            $afterRootKey = Get-BeygramPagefileRootKey -Path (
                [string](Get-BeygramSpikeValue -InputObject $after -Name 'Name'))
            $afterSizeValue = Get-BeygramSpikeValue -InputObject $after -Name 'AllocatedBaseSizeMiB'
            if ($afterRootKey -ceq $rootKey -and $null -ne $afterSizeValue -and
                [long]$afterSizeValue -eq [long]$sizeValue) {
                $found = $true
                break
            }
        }
        if (-not $found) {
            return $false
        }
    }
    return $true
}

function Get-BeygramSpikeValue {
    param(
        $InputObject,
        [Parameter(Mandatory = $true)][string]$Name
    )
    if ($null -eq $InputObject) {
        return $null
    }
    if ($InputObject -is [System.Collections.IDictionary]) {
        if ($InputObject.Contains($Name)) {
            return $InputObject[$Name]
        }
        return $null
    }
    $property = $InputObject.PSObject.Properties[$Name]
    if ($null -eq $property) {
        return $null
    }
    return $property.Value
}

function Get-BeygramPagefileRootKey {
    param([AllowEmptyString()][string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path)) {
        return ''
    }
    $trimmed = $Path.Trim().ToUpperInvariant()
    if ($trimmed -match '^[A-Z]:') {
        return $trimmed.Substring(0, 2)
    }
    $root = [IO.Path]::GetPathRoot($trimmed)
    if ($root) {
        return $root.ToUpperInvariant()
    }
    return $trimmed
}

function Get-BeygramEffectiveVolumeFreeBytes {
    param($Volume)

    try {
        # DriveInfo distinguishes total unallocated bytes on the volume from
        # bytes available to this caller when disk quotas apply. Both matter.
        $total = Get-BeygramSpikeValue -InputObject $Volume -Name 'TotalFreeSpace'
        $available = Get-BeygramSpikeValue -InputObject $Volume -Name 'AvailableFreeSpace'
        if ($null -eq $total -or $null -eq $available) {
            return $null
        }
        $totalBytes = [long]$total
        $availableBytes = [long]$available
        if ($totalBytes -lt 0 -or $availableBytes -lt 0) {
            return $null
        }
        return [math]::Min($totalBytes, $availableBytes)
    } catch {
        return $null
    }
}

function Test-BeygramVolumeSafety {
    param(
        [object[]]$Volumes = @(),
        [Parameter(Mandatory = $true)][long]$RequestedBytes,
        [Parameter(Mandatory = $true)][long]$ReserveBytes,
        [AllowEmptyString()][string]$PagingRootKey
    )
    if ($RequestedBytes -lt 0 -or $ReserveBytes -lt 0) {
        return $false
    }
    if ($PagingRootKey -cnotmatch '^[A-Z]:$') {
        return $false
    }
    if (@($Volumes).Count -eq 0) {
        return $false
    }
    $freeByRoot = @{}
    $pagingSeen = $false
    foreach ($volume in @($Volumes)) {
        $rootKey = [string](Get-BeygramSpikeValue -InputObject $volume -Name 'RootKey')
        if ($rootKey -cnotmatch '^[A-Z]:$') {
            return $false
        }
        $code = [string](Get-BeygramSpikeValue -InputObject $volume -Name 'FilesystemCode')
        if ($code -cne 'NTFS' -and $code -cne 'REFS') {
            return $false
        }
        $freeValue = Get-BeygramSpikeValue -InputObject $volume -Name 'EffectiveFreeBytes'
        if ($null -eq $freeValue -or [long]$freeValue -lt 0) {
            return $false
        }
        if ($rootKey -ceq $PagingRootKey) {
            $pagingSeen = $true
        }
        if ($freeByRoot.ContainsKey($rootKey)) {
            if ([long]$freeValue -lt [long]$freeByRoot[$rootKey]) {
                $freeByRoot[$rootKey] = [long]$freeValue
            }
        } else {
            $freeByRoot[$rootKey] = [long]$freeValue
        }
    }
    if (-not $pagingSeen) {
        return $false
    }
    foreach ($rootKey in @($freeByRoot.Keys)) {
        $projectedBytes = [long]$freeByRoot[$rootKey]
        if ($rootKey -ceq $PagingRootKey) {
            $projectedBytes -= $RequestedBytes
        }
        if ($projectedBytes -lt $ReserveBytes) {
            return $false
        }
    }
    return $true
}

function Get-BeygramSpikeDriveDecision {
    param(
        [object[]]$Drives = @(),
        [Parameter(Mandatory = $true)][long]$RequestedBytes,
        [Parameter(Mandatory = $true)][long]$ReserveBytes,
        [string[]]$ActivePagefiles = @()
    )

    $activeRoots = @{}
    foreach ($pagefile in @($ActivePagefiles)) {
        $key = Get-BeygramPagefileRootKey -Path ([string]$pagefile)
        if ($key) {
            $activeRoots[$key] = $true
        }
    }

    $requiredBytes = $RequestedBytes + $ReserveBytes
    $candidates = @(
        foreach ($drive in @($Drives)) {
            $root = [string](Get-BeygramSpikeValue -InputObject $drive -Name 'Root')
            if (-not $root) {
                $root = [string](Get-BeygramSpikeValue -InputObject $drive -Name 'Name')
            }
            $freeBytes = Get-BeygramEffectiveVolumeFreeBytes -Volume $drive
            if (-not $root -or $null -eq $freeBytes) {
                continue
            }
            $driveTypeValue = Get-BeygramSpikeValue -InputObject $drive -Name 'DriveType'
            if ($null -eq $driveTypeValue -or ([string]$driveTypeValue) -cne 'Fixed') {
                continue
            }
            $filesystemCode = ConvertTo-BeygramFilesystemCode -DriveFormat (
                [string](Get-BeygramSpikeValue -InputObject $drive -Name 'DriveFormat'))
            if ($null -eq $filesystemCode) {
                continue
            }
            $rootKey = Get-BeygramPagefileRootKey -Path $root
            if ($rootKey -cnotmatch '^[A-Z]:$') {
                continue
            }
            if ($freeBytes -ge $requiredBytes -and -not $activeRoots.ContainsKey($rootKey)) {
                [pscustomobject]@{
                    Root             = $root
                    RootKey          = $rootKey
                    FreeBytes        = $freeBytes
                    FilesystemCode   = $filesystemCode
                }
            }
        }
    )
    if ($candidates.Count -eq 0) {
        return $null
    }
    $sorted = @($candidates | Sort-Object -Property @(
        @{ Expression = 'FreeBytes'; Descending = $true },
        @{ Expression = 'Root'; Descending = $false }
    ))
    return $sorted[0]
}

function Test-BeygramCommitLimitIncrease {
    param(
        [Parameter(Mandatory = $true)][long]$BeforeBytes,
        [Parameter(Mandatory = $true)][long]$AfterBytes,
        [Parameter(Mandatory = $true)][long]$RequestedBytes
    )
    # Pagefile sizes round to whole pages/MiB in the counters; allow 64 MiB.
    $toleranceBytes = [long](64MB)
    if ($RequestedBytes -le 0) {
        return $false
    }
    return (($AfterBytes - $BeforeBytes) -ge ($RequestedBytes - $toleranceBytes))
}

function Test-BeygramNewPagefileAllocatedSize {
    param(
        [Parameter(Mandatory = $true)][long]$AllocatedMiB,
        [Parameter(Mandatory = $true)][long]$RequestedBytes
    )
    # The new pagefile must be active at exactly the requested size
    # (32768 MiB for the fixed 32 GiB spike), not merely approximately.
    if ($RequestedBytes -le 0 -or $AllocatedMiB -le 0) {
        return $false
    }
    return (([long]$AllocatedMiB * [long](1MB)) -eq $RequestedBytes)
}

function Test-BeygramStartupHeadroom {
    param(
        [Parameter(Mandatory = $true)][long]$CommitLimitBytes,
        [Parameter(Mandatory = $true)][long]$CommitTotalBytes,
        [Parameter(Mandatory = $true)][long]$MinimumHeadroomBytes
    )
    if ($MinimumHeadroomBytes -le 0) {
        return $false
    }
    return (($CommitLimitBytes - $CommitTotalBytes) -ge $MinimumHeadroomBytes)
}

function Test-BeygramVolumeFreeReserve {
    param(
        [Parameter(Mandatory = $true)][long]$FreeBytes,
        [Parameter(Mandatory = $true)][long]$ReserveBytes
    )
    if ($ReserveBytes -lt 0) {
        return $false
    }
    return ($FreeBytes -ge $ReserveBytes)
}

function ConvertTo-BeygramNtStatusName {
    param([AllowEmptyString()][string]$StatusHex)
    $normalized = ''
    if ($null -ne $StatusHex) {
        $normalized = $StatusHex.Trim().ToUpperInvariant()
    }
    switch ($normalized) {
        '00000000' { return 'STATUS_SUCCESS' }
        'C0000061' { return 'STATUS_PRIVILEGE_NOT_HELD' }
        'C000000D' { return 'STATUS_INVALID_PARAMETER' }
        'C0000005' { return 'STATUS_ACCESS_VIOLATION' }
        'C0000034' { return 'STATUS_OBJECT_NAME_NOT_FOUND' }
        'C0000035' { return 'STATUS_OBJECT_NAME_COLLISION' }
        'C000007F' { return 'STATUS_DISK_FULL' }
        'C000009A' { return 'STATUS_INSUFFICIENT_RESOURCES' }
        default { return 'UNKNOWN_NTSTATUS' }
    }
}

function Initialize-BeygramSpikeNative {
    if ('BeygramCommitSpike.Native' -as [type]) {
        return
    }
    $source = @'
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Security.Principal;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace BeygramCommitSpike
{
    internal sealed class SafeTokenHandle : SafeHandleZeroOrMinusOneIsInvalid
    {
        private SafeTokenHandle() : base(true) { }

        internal SafeTokenHandle(IntPtr handle) : base(true)
        {
            SetHandle(handle);
        }

        [DllImport("kernel32.dll", ExactSpelling = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool CloseHandle(IntPtr handle);

        protected override bool ReleaseHandle()
        {
            return CloseHandle(handle);
        }
    }

    internal static class NativeMethods
    {
        [StructLayout(LayoutKind.Sequential)]
        internal struct Luid
        {
            internal uint LowPart;
            internal uint HighPart;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct LuidAndAttributes
        {
            internal Luid Luid;
            internal uint Attributes;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct TokenPrivilege
        {
            internal uint PrivilegeCount;
            internal LuidAndAttributes Privilege;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct PerformanceInformation
        {
            internal uint Cb;
            internal UIntPtr CommitTotal;
            internal UIntPtr CommitLimit;
            internal UIntPtr CommitPeak;
            internal UIntPtr PhysicalTotal;
            internal UIntPtr PhysicalAvailable;
            internal UIntPtr SystemCache;
            internal UIntPtr KernelTotal;
            internal UIntPtr KernelPaged;
            internal UIntPtr KernelNonpaged;
            internal UIntPtr PageSize;
            internal uint HandleCount;
            internal uint ProcessCount;
            internal uint ThreadCount;
        }

        [StructLayout(LayoutKind.Sequential)]
        internal struct MemoryStatusEx
        {
            internal uint DwLength;
            internal uint DwMemoryLoad;
            internal ulong UllTotalPhys;
            internal ulong UllAvailPhys;
            internal ulong UllTotalPageFile;
            internal ulong UllAvailPageFile;
            internal ulong UllTotalVirtual;
            internal ulong UllAvailVirtual;
            internal ulong UllAvailExtendedVirtual;
        }

        [DllImport("psapi.dll", ExactSpelling = true, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool GetPerformanceInfo(
            ref PerformanceInformation performanceInformation, uint cb);

        [DllImport("kernel32.dll", ExactSpelling = true, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool GlobalMemoryStatusEx(ref MemoryStatusEx buffer);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        internal static extern uint QueryDosDeviceW(
            string lpDeviceName, StringBuilder lpTargetPath, uint ucchMax);

        [DllImport("ntdll.dll", ExactSpelling = true)]
        internal static extern int NtCreatePagingFile(
            IntPtr pageFileName, IntPtr minimumSize, IntPtr maximumSize, uint flags);

        [DllImport("advapi32.dll", ExactSpelling = true, CharSet = CharSet.Unicode, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool LookupPrivilegeValueW(
            string lpSystemName, string lpName, out Luid lpLuid);

        [DllImport("advapi32.dll", ExactSpelling = true, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool OpenProcessToken(
            IntPtr processHandle, uint desiredAccess, out SafeTokenHandle tokenHandle);

        [DllImport("advapi32.dll", ExactSpelling = true, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool AdjustTokenPrivileges(
            SafeTokenHandle tokenHandle, bool disableAllPrivileges,
            ref TokenPrivilege newState, uint bufferLength,
            IntPtr previousState, IntPtr returnLength);

        [DllImport("advapi32.dll", ExactSpelling = true, SetLastError = true)]
        [return: MarshalAs(UnmanagedType.Bool)]
        internal static extern bool GetTokenInformation(
            SafeTokenHandle tokenHandle, int tokenInformationClass,
            [Out] byte[] tokenInformation, uint tokenInformationLength,
            out uint returnLength);
    }

    public static class Native
    {
        private const uint TokenAdjustPrivileges = 0x0020;
        private const uint TokenQuery = 0x0008;
        private const uint SePrivilegeEnabled = 0x00000002;
        // TOKEN_INFORMATION_CLASS starts with TokenUser = 1 and TokenGroups = 2.
        private const int TokenPrivilegesClass = 3;
        private const int ErrorInsufficientBuffer = 122;
        private const int ErrorNotAllAssigned = 1300;
        private const uint TokenPrivilegeCountBytes = sizeof(uint);
        private const uint TokenPrivilegeRecordBytes = 3 * sizeof(uint);
        private const uint MaxTokenPrivilegeBufferBytes = 64 * 1024;

        public static void GetCommitCounters(
            out long commitTotalBytes, out long commitLimitBytes, out long pageSizeBytes)
        {
            NativeMethods.PerformanceInformation info =
                new NativeMethods.PerformanceInformation();
            info.Cb = (uint)Marshal.SizeOf(typeof(NativeMethods.PerformanceInformation));
            if (!NativeMethods.GetPerformanceInfo(
                    ref info, info.Cb))
            {
                throw new Win32Exception(
                    Marshal.GetLastWin32Error(), "GetPerformanceInfo failed");
            }
            ulong pageSize = info.PageSize.ToUInt64();
            if (pageSize == 0)
            {
                throw new InvalidOperationException("GetPerformanceInfo returned a zero page size.");
            }
            commitTotalBytes = checked((long)(info.CommitTotal.ToUInt64() * pageSize));
            commitLimitBytes = checked((long)(info.CommitLimit.ToUInt64() * pageSize));
            pageSizeBytes = checked((long)pageSize);
        }

        public static void GetGlobalCounters(
            out long totalPhysicalBytes, out long availPhysicalBytes,
            out long totalPageFileBytes, out long availPageFileBytes)
        {
            NativeMethods.MemoryStatusEx state = new NativeMethods.MemoryStatusEx();
            state.DwLength = (uint)Marshal.SizeOf(typeof(NativeMethods.MemoryStatusEx));
            if (!NativeMethods.GlobalMemoryStatusEx(ref state))
            {
                throw new Win32Exception(
                    Marshal.GetLastWin32Error(), "GlobalMemoryStatusEx failed");
            }
            totalPhysicalBytes = checked((long)state.UllTotalPhys);
            availPhysicalBytes = checked((long)state.UllAvailPhys);
            totalPageFileBytes = checked((long)state.UllTotalPageFile);
            availPageFileBytes = checked((long)state.UllAvailPageFile);
        }

        public static string FormatNtStatus(int status)
        {
            return ((uint)status).ToString("X8");
        }

        public static int CreatePagingFile(string driveRoot, long sizeBytes)
        {
            return CreateNamedPagingFile(driveRoot, sizeBytes, "pagefile.sys");
        }

        public static int CreateNamedPagingFile(string driveRoot, long sizeBytes, string pageFileName)
        {
            if (IntPtr.Size != 8)
            {
                throw new PlatformNotSupportedException(
                    "This spike supports 64-bit Windows only.");
            }
            if (string.IsNullOrWhiteSpace(driveRoot) || sizeBytes <= 0 ||
                string.IsNullOrWhiteSpace(pageFileName) ||
                pageFileName.Contains("\\") || pageFileName.Contains("/"))
            {
                throw new ArgumentException("Drive root, file name and a positive size are required.");
            }

            EnableCreatePagefilePrivilegeIfHeld();

            string deviceName = driveRoot.Trim().TrimEnd('\\');
            StringBuilder targetPath = new StringBuilder(512);
            uint queried = NativeMethods.QueryDosDeviceW(
                deviceName, targetPath, (uint)targetPath.Capacity);
            if (queried == 0)
            {
                throw new Win32Exception(
                    Marshal.GetLastWin32Error(), "QueryDosDeviceW failed");
            }
            string pageFilePath = targetPath.ToString().TrimEnd('\\') + "\\" + pageFileName;

            IntPtr unicodeStringPtr = Marshal.AllocHGlobal(16);
            IntPtr stringPtr = Marshal.StringToHGlobalUni(pageFilePath);
            IntPtr minimumPtr = Marshal.AllocHGlobal(8);
            IntPtr maximumPtr = Marshal.AllocHGlobal(8);
            try
            {
                for (int i = 0; i < 16; i++)
                {
                    Marshal.WriteByte(unicodeStringPtr, i, 0);
                }
                ushort lengthBytes = checked((ushort)(pageFilePath.Length * 2));
                Marshal.WriteInt16(unicodeStringPtr, 0, (short)lengthBytes);
                Marshal.WriteInt16(unicodeStringPtr, 2, (short)(lengthBytes + 2));
                Marshal.WriteIntPtr(unicodeStringPtr, 8, stringPtr);
                Marshal.WriteInt64(minimumPtr, 0, sizeBytes);
                Marshal.WriteInt64(maximumPtr, 0, sizeBytes);
                return NativeMethods.NtCreatePagingFile(
                    unicodeStringPtr, minimumPtr, maximumPtr, 0);
            }
            finally
            {
                Marshal.FreeHGlobal(maximumPtr);
                Marshal.FreeHGlobal(minimumPtr);
                Marshal.FreeHGlobal(stringPtr);
                Marshal.FreeHGlobal(unicodeStringPtr);
            }
        }

        private static void EnableCreatePagefilePrivilegeIfHeld()
        {
            NativeMethods.Luid luid;
            if (!NativeMethods.LookupPrivilegeValueW(
                    null, "SeCreatePagefilePrivilege", out luid))
            {
                throw new Win32Exception(
                    Marshal.GetLastWin32Error(), "LookupPrivilegeValueW failed");
            }

            using (SafeTokenHandle token = OpenCurrentProcessToken())
            {
                NativeMethods.TokenPrivilege newState = new NativeMethods.TokenPrivilege();
                newState.PrivilegeCount = 1;
                newState.Privilege.Luid = luid;
                newState.Privilege.Attributes = SePrivilegeEnabled;
                // PreviousState/ReturnLength below are NULL (allowed by the
                // API); BufferLength is the size of that NULL buffer: zero.
                uint bufferLength = 0;
                bool adjusted = NativeMethods.AdjustTokenPrivileges(
                    token, false, ref newState, bufferLength, IntPtr.Zero, IntPtr.Zero);
                int error = Marshal.GetLastWin32Error();
                if (!adjusted)
                {
                    throw new InvalidOperationException(
                        "SeCreatePagefilePrivilege could not be enabled (Win32 " + error + ").");
                }
                // The API can return true even if the token lacks this privilege.
                // This is a genuine denial; never attempt another route.
                if (error == ErrorNotAllAssigned)
                {
                    throw new InvalidOperationException(
                        "SeCreatePagefilePrivilege is not assigned to this token (Win32 " + error + "); " +
                        "the spike does not grant privileges.");
                }
                if (!TokenHasEnabledPrivilege(token, luid))
                {
                    throw new InvalidOperationException(
                        "The current token does not report SeCreatePagefilePrivilege enabled; " +
                        "the spike does not grant privileges.");
                }
            }
        }

        private static SafeTokenHandle OpenCurrentProcessToken()
        {
            SafeTokenHandle token;
            IntPtr processHandle = Process.GetCurrentProcess().Handle;
            if (!NativeMethods.OpenProcessToken(
                    processHandle,
                    TokenAdjustPrivileges | TokenQuery,
                    out token))
            {
                throw new Win32Exception(
                    Marshal.GetLastWin32Error(), "OpenProcessToken failed");
            }
            return token;
        }

        public static bool IsExpectedPrivilegeSizingResult(
            bool succeeded, int error, uint requiredLength)
        {
            return !succeeded && error == ErrorInsufficientBuffer &&
                requiredLength >= TokenPrivilegeCountBytes &&
                requiredLength <= MaxTokenPrivilegeBufferBytes;
        }

        private static bool TokenHasEnabledPrivilege(
            SafeTokenHandle token, NativeMethods.Luid wanted)
        {
            uint requiredLength;
            bool sized = NativeMethods.GetTokenInformation(
                token, TokenPrivilegesClass, null, 0, out requiredLength);
            int sizeError = Marshal.GetLastWin32Error();
            if (!IsExpectedPrivilegeSizingResult(sized, sizeError, requiredLength))
            {
                throw new InvalidOperationException(
                    "Unexpected TokenPrivileges sizing result (Win32 " + sizeError + ").");
            }

            byte[] buffer = new byte[requiredLength];
            uint written;
            if (!NativeMethods.GetTokenInformation(
                    token, TokenPrivilegesClass, buffer, requiredLength, out written))
            {
                throw new Win32Exception(
                    Marshal.GetLastWin32Error(), "GetTokenInformation(TokenPrivileges) failed");
            }
            if (written < TokenPrivilegeCountBytes || written > requiredLength)
            {
                return false;
            }

            uint count = BitConverter.ToUInt32(buffer, 0);
            if (count > (written - TokenPrivilegeCountBytes) / TokenPrivilegeRecordBytes)
            {
                return false;
            }
            for (uint i = 0; i < count; i++)
            {
                int offset = checked((int)(TokenPrivilegeCountBytes + i * TokenPrivilegeRecordBytes));
                uint low = BitConverter.ToUInt32(buffer, offset);
                uint high = BitConverter.ToUInt32(buffer, offset + 4);
                uint attributes = BitConverter.ToUInt32(buffer, offset + 8);
                if (low == wanted.LowPart && high == wanted.HighPart &&
                    (attributes & SePrivilegeEnabled) != 0)
                {
                    return true;
                }
            }
            return false;
        }
    }
}
'@
    Add-Type -TypeDefinition $source -ErrorAction Stop
}

function Get-BeygramNativeCounters {
    $commitTotal = [long]0
    $commitLimit = [long]0
    $pageSize = [long]0
    [BeygramCommitSpike.Native]::GetCommitCounters(
        [ref]$commitTotal, [ref]$commitLimit, [ref]$pageSize)
    $totalPhys = [long]0
    $availPhys = [long]0
    $totalPageFile = [long]0
    $availPageFile = [long]0
    [BeygramCommitSpike.Native]::GetGlobalCounters(
        [ref]$totalPhys, [ref]$availPhys, [ref]$totalPageFile, [ref]$availPageFile)
    return [ordered]@{
        commit_total_bytes       = $commitTotal
        commit_limit_bytes       = $commitLimit
        page_size_bytes          = $pageSize
        total_physical_bytes     = $totalPhys
        avail_physical_bytes     = $availPhys
        total_pagefile_bytes     = $totalPageFile
        avail_pagefile_bytes     = $availPageFile
    }
}

function Get-BeygramCimCommitLimitBytes {
    try {
        $memory = Get-CimInstance -ClassName Win32_PerfFormattedData_PerfOS_Memory `
            -Property CommitLimit -ErrorAction Stop
        if ($null -eq $memory -or $null -eq $memory.CommitLimit) {
            return $null
        }
        return [long]$memory.CommitLimit
    } catch {
        return $null
    }
}

function Get-BeygramActivePagefiles {
    $usage = @(Get-CimInstance -ClassName Win32_PageFileUsage `
        -Property Name, AllocatedBaseSize -ErrorAction Stop)
    $result = @(
        foreach ($entry in $usage) {
            [pscustomobject]@{
                Name = [string]$entry.Name
                AllocatedBaseSizeMiB = [long]$entry.AllocatedBaseSize
            }
        }
    )
    return $result
}

function Get-BeygramDriveCandidates {
    $result = @(
        foreach ($drive in [IO.DriveInfo]::GetDrives()) {
            if ($drive.DriveType -eq [IO.DriveType]::Fixed -and $drive.IsReady) {
                $drive
            }
        }
    )
    return $result
}

function Get-BeygramVolumeSnapshotForRootKey {
    param([AllowEmptyString()][string]$RootKey)
    if ($RootKey -cnotmatch '^[A-Z]:$') {
        return $null
    }
    foreach ($drive in [IO.DriveInfo]::GetDrives()) {
        if ($drive.DriveType -ne [IO.DriveType]::Fixed -or -not $drive.IsReady) {
            continue
        }
        $driveRootKey = Get-BeygramPagefileRootKey -Path ([string]$drive.Name)
        if ($driveRootKey -cne $RootKey) {
            continue
        }
        $filesystemCode = ConvertTo-BeygramFilesystemCode -DriveFormat (
            [string]$drive.DriveFormat)
        if ($null -eq $filesystemCode) {
            return $null
        }
        $effectiveFreeBytes = Get-BeygramEffectiveVolumeFreeBytes -Volume $drive
        if ($null -eq $effectiveFreeBytes) {
            return $null
        }
        return [pscustomobject]@{
            RootKey            = $RootKey
            FilesystemCode     = $filesystemCode
            EffectiveFreeBytes = [long]$effectiveFreeBytes
        }
    }
    return $null
}

function Get-BeygramVolumeSnapshotForPath {
    param([AllowEmptyString()][string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path)) {
        return $null
    }
    $fullPath = $Path
    try {
        $fullPath = [IO.Path]::GetFullPath($Path)
    } catch {
        return $null
    }
    $root = [IO.Path]::GetPathRoot($fullPath)
    if (-not $root) {
        return $null
    }
    return Get-BeygramVolumeSnapshotForRootKey -RootKey (
        Get-BeygramPagefileRootKey -Path $root)
}

function Invoke-BeygramCommitHeadroomSpike {
    $startedAt = [DateTime]::UtcNow
    $requestedBytes = [long]$SizeGiB * [long](1GB)
    $summary = [ordered]@{
        schema                    = 2
        result                    = 'not-run'
        error_code                = $null
        dry_run                   = [bool]$DryRun
        size_gib                  = [int]$SizeGiB
        requested_bytes           = $requestedBytes
        reserve_bytes             = $script:BeygramSpikeReserveBytes
        drive_root                = $null
        paging_filesystem_code    = $null
        workspace_root_code       = $null
        workspace_filesystem_code = $null
        temp_root_code            = $null
        temp_filesystem_code      = $null
        output_root_code          = $null
        output_filesystem_code    = $null
        ntstatus_hex              = $null
        ntstatus_name             = $null
        before_commit_limit_bytes = $null
        after_commit_limit_bytes  = $null
        commit_limit_delta_bytes  = $null
        before_commit_total_bytes = $null
        after_commit_total_bytes  = $null
        before_cim_commit_limit_bytes = $null
        after_cim_commit_limit_bytes  = $null
        before_pagefile_total_bytes   = $null
        after_pagefile_total_bytes    = $null
        before_pagefile_count     = $null
        after_pagefile_count      = $null
        new_pagefile_allocated_mib = $null
        minimum_startup_headroom_bytes = $script:BeygramSpikeMinStartupHeadroomBytes
        startup_headroom_bytes    = $null
        selected_volume_free_before_bytes = $null
        selected_volume_free_after_bytes  = $null
        selected_volume_free_delta_bytes  = $null
        workspace_volume_free_before_bytes = $null
        workspace_volume_free_after_bytes  = $null
        temp_volume_free_before_bytes = $null
        temp_volume_free_after_bytes  = $null
        output_volume_free_before_bytes = $null
        output_volume_free_after_bytes  = $null
        elapsed_seconds           = $null
    }
    $exitCode = 0
    $failureStage = 'init'
    try {
        $failureStage = 'size'
        if (-not (Test-BeygramSpikeSizeGiB -SizeGiB $SizeGiB)) {
            $summary.error_code = 'SIZE_NOT_FIXED_32'
            throw 'fixed size only'
        }
        $failureStage = 'guard_context'
        $runningOnWindows = ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT)
        $isX64Process = ([Environment]::Is64BitProcess -and
            ([System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture -eq
            [System.Runtime.InteropServices.Architecture]::X64))
        $contextOk = Test-BeygramPagefileActivationContext `
            -Repository ([string]$env:BEYGRAM_PAGEFILE_REPOSITORY) `
            -EventName ([string]$env:BEYGRAM_PAGEFILE_EVENT_NAME) `
            -RefName ([string]$env:BEYGRAM_PAGEFILE_REF_NAME) `
            -BaseRef ([string]$env:BEYGRAM_PAGEFILE_BASE_REF) `
            -HeadRepository ([string]$env:BEYGRAM_PAGEFILE_HEAD_REPO) `
            -RunnerOS ([string]$env:BEYGRAM_PAGEFILE_RUNNER_OS) `
            -RunnerArch ([string]$env:BEYGRAM_PAGEFILE_RUNNER_ARCH) `
            -RunnerEnvironment ([string]$env:BEYGRAM_PAGEFILE_RUNNER_ENV) `
            -IsWindowsPlatform ([bool]$runningOnWindows) `
            -IsX64Process ([bool]$isX64Process)
        if (-not $contextOk) {
            $summary.error_code = 'GUARD_CONTEXT_DENIED'
            throw 'guard context denied'
        }
        $failureStage = 'accept_switch'
        if (-not $DryRun -and -not $IAcceptActivePagefileOnDisposableRunner) {
            $summary.error_code = 'ACCEPT_SWITCH_MISSING'
            throw 'accept switch missing'
        }

        $failureStage = 'active_pagefiles_before'
        $beforePagefiles = @(Get-BeygramActivePagefiles)
        $summary.before_pagefile_count = [int]$beforePagefiles.Count
        $failureStage = 'disk_before'
        $workspaceSnapshot = Get-BeygramVolumeSnapshotForPath -Path ([string]$env:GITHUB_WORKSPACE)
        $tempSnapshot = Get-BeygramVolumeSnapshotForPath -Path ([string]$env:RUNNER_TEMP)
        if ($OutputPath) {
            $outputSnapshot = Get-BeygramVolumeSnapshotForPath -Path $OutputPath
        } else {
            $outputSnapshot = $tempSnapshot
        }
        if ($null -eq $workspaceSnapshot -or $null -eq $tempSnapshot -or
            $null -eq $outputSnapshot) {
            $summary.error_code = 'DISK_VOLUME_UNAVAILABLE'
            throw 'fixed local volume unavailable'
        }
        $summary.workspace_root_code = [string]$workspaceSnapshot.RootKey
        $summary.workspace_filesystem_code = [string]$workspaceSnapshot.FilesystemCode
        $summary.workspace_volume_free_before_bytes = [long]$workspaceSnapshot.EffectiveFreeBytes
        $summary.temp_root_code = [string]$tempSnapshot.RootKey
        $summary.temp_filesystem_code = [string]$tempSnapshot.FilesystemCode
        $summary.temp_volume_free_before_bytes = [long]$tempSnapshot.EffectiveFreeBytes
        $summary.output_root_code = [string]$outputSnapshot.RootKey
        $summary.output_filesystem_code = [string]$outputSnapshot.FilesystemCode
        $summary.output_volume_free_before_bytes = [long]$outputSnapshot.EffectiveFreeBytes

        $decision = Get-BeygramSpikeDriveDecision `
            -Drives @(Get-BeygramDriveCandidates) `
            -RequestedBytes $requestedBytes `
            -ReserveBytes $script:BeygramSpikeReserveBytes `
            -ActivePagefiles @($beforePagefiles | ForEach-Object { $_.Name })
        if ($null -eq $decision) {
            $decision = Get-BeygramSpikeDriveDecision `
                -Drives @(Get-BeygramDriveCandidates) `
                -RequestedBytes $requestedBytes `
                -ReserveBytes $script:BeygramSpikeReserveBytes `
                -ActivePagefiles @()
        }
        if ($null -eq $decision) {
            $summary.error_code = 'DISK_SAFETY_FAILED'
            throw 'no eligible fixed volume'
        }
        if (([string]$decision.RootKey) -cnotmatch '^[A-Z]:$') {
            $summary.error_code = 'DISK_VOLUME_UNAVAILABLE'
            throw 'paging volume unavailable'
        }
        $summary.drive_root = [string]$decision.RootKey
        $summary.paging_filesystem_code = [string]$decision.FilesystemCode
        $pagingSnapshot = Get-BeygramVolumeSnapshotForRootKey -RootKey ([string]$decision.RootKey)
        if ($null -eq $pagingSnapshot) {
            $summary.error_code = 'DISK_VOLUME_UNAVAILABLE'
            throw 'paging volume unavailable'
        }
        $summary.selected_volume_free_before_bytes = [long]$pagingSnapshot.EffectiveFreeBytes
        $safetyBefore = Test-BeygramVolumeSafety `
            -Volumes @($pagingSnapshot, $workspaceSnapshot, $tempSnapshot, $outputSnapshot) `
            -RequestedBytes $requestedBytes `
            -ReserveBytes ([long]$script:BeygramSpikeReserveBytes) `
            -PagingRootKey ([string]$decision.RootKey)
        if (-not $safetyBefore) {
            $summary.error_code = 'DISK_SAFETY_FAILED'
            throw 'disk safety failed'
        }
        $selectedVolumeFreeBefore = [long]$pagingSnapshot.EffectiveFreeBytes

        $failureStage = 'native_init'
        Initialize-BeygramSpikeNative
        $failureStage = 'native_counters_before'
        $before = Get-BeygramNativeCounters
        $summary.before_commit_limit_bytes = [long]$before.commit_limit_bytes
        $summary.before_commit_total_bytes = [long]$before.commit_total_bytes
        $summary.before_pagefile_total_bytes = [long]$before.total_pagefile_bytes
        $summary.before_cim_commit_limit_bytes = Get-BeygramCimCommitLimitBytes

        if (-not $DryRun) {
        $failureStage = 'create_pagefile'
        $status = [BeygramCommitSpike.Native]::CreateNamedPagingFile(
            [string]$decision.Root, $requestedBytes, 'beygram-paging.sys')
        $statusHex = [BeygramCommitSpike.Native]::FormatNtStatus([int]$status)
        $summary.ntstatus_hex = $statusHex
        $summary.ntstatus_name = ConvertTo-BeygramNtStatusName -StatusHex $statusHex
        if ([int]$status -ne 0) {
            $summary.error_code = 'CREATE_PAGEFILE_FAILED'
            throw 'create pagefile failed'
        }

        $after = $null
        $afterPagefiles = @()
        $created = $null
        for ($attempt = 0; $attempt -lt 12; $attempt++) {
            $failureStage = 'native_counters_after'
            $after = Get-BeygramNativeCounters
            $failureStage = 'active_pagefiles_after'
            $afterPagefiles = @(Get-BeygramActivePagefiles)
            $requestedMiB = [long]($requestedBytes / [long](1MB))
            $oldOnRootCount = @($beforePagefiles | Where-Object {
                (Get-BeygramPagefileRootKey -Path ([string]$_.Name)) -ceq [string]$summary.drive_root -and
                [long]$_.AllocatedBaseSizeMiB -eq $requestedMiB
            }).Count
            $newOnRoot = @($afterPagefiles | Where-Object {
                (Get-BeygramPagefileRootKey -Path ([string]$_.Name)) -ceq [string]$summary.drive_root -and
                [long]$_.AllocatedBaseSizeMiB -eq $requestedMiB
            })
            $created = $null
            if ($newOnRoot.Count -gt $oldOnRootCount) {
                $created = $newOnRoot | Select-Object -First 1
            }
            $deltaOk = Test-BeygramCommitLimitIncrease `
                -BeforeBytes ([long]$summary.before_commit_limit_bytes) `
                -AfterBytes ([long]$after.commit_limit_bytes) `
                -RequestedBytes $requestedBytes
            $createdOk = ($null -ne $created -and
                (Test-BeygramNewPagefileAllocatedSize `
                    -AllocatedMiB ([long]$created.AllocatedBaseSizeMiB) `
                    -RequestedBytes $requestedBytes))
            $retainedOk = Test-BeygramOldPagefilesRetained `
                -BeforePagefiles @($beforePagefiles) -AfterPagefiles @($afterPagefiles)
            if ($deltaOk -and $createdOk -and $retainedOk) {
                break
            }
            if ($attempt -lt 11) {
                Start-Sleep -Seconds 5
            }
        }
        $failureStage = 'native_counters_after'
        $summary.after_commit_limit_bytes = [long]$after.commit_limit_bytes
        $summary.after_commit_total_bytes = [long]$after.commit_total_bytes
        $summary.after_pagefile_total_bytes = [long]$after.total_pagefile_bytes
        $summary.commit_limit_delta_bytes =
            [long]$summary.after_commit_limit_bytes - [long]$summary.before_commit_limit_bytes
        $summary.after_cim_commit_limit_bytes = Get-BeygramCimCommitLimitBytes

        $failureStage = 'active_pagefiles_after'
        $summary.after_pagefile_count = [int]$afterPagefiles.Count
        if ($null -ne $created) {
            $summary.new_pagefile_allocated_mib = [long]$created.AllocatedBaseSizeMiB
        }

        if (-not (Test-BeygramCommitLimitIncrease `
                -BeforeBytes ([long]$summary.before_commit_limit_bytes) `
                -AfterBytes ([long]$summary.after_commit_limit_bytes) `
                -RequestedBytes $requestedBytes)) {
            $summary.error_code = 'COMMIT_LIMIT_NOT_INCREASED'
            throw 'commit limit not increased'
        }
        if ($null -eq $summary.new_pagefile_allocated_mib -or
            -not (Test-BeygramNewPagefileAllocatedSize `
                -AllocatedMiB ([long]$summary.new_pagefile_allocated_mib) `
                -RequestedBytes $requestedBytes)) {
            $summary.error_code = 'NEW_PAGEFILE_NOT_EXACT'
            throw 'new pagefile not exact'
        }
        if (-not (Test-BeygramOldPagefilesRetained `
                -BeforePagefiles @($beforePagefiles) -AfterPagefiles @($afterPagefiles))) {
            $summary.error_code = 'OLD_PAGEFILE_NOT_RETAINED'
            throw 'old pagefile not retained'
        }

        $summary.startup_headroom_bytes =
            [long]$summary.after_commit_limit_bytes - [long]$summary.after_commit_total_bytes
        if (-not (Test-BeygramStartupHeadroom `
                -CommitLimitBytes ([long]$summary.after_commit_limit_bytes) `
                -CommitTotalBytes ([long]$summary.after_commit_total_bytes) `
                -MinimumHeadroomBytes ([long]$script:BeygramSpikeMinStartupHeadroomBytes))) {
            $summary.error_code = 'STARTUP_HEADROOM_INSUFFICIENT'
            throw 'startup headroom insufficient'
        }

        $failureStage = 'disk_after'
        $pagingSnapshotAfter = Get-BeygramVolumeSnapshotForRootKey `
            -RootKey ([string]$decision.RootKey)
        $workspaceSnapshotAfter = Get-BeygramVolumeSnapshotForPath -Path ([string]$env:GITHUB_WORKSPACE)
        $tempSnapshotAfter = Get-BeygramVolumeSnapshotForPath -Path ([string]$env:RUNNER_TEMP)
        if ($OutputPath) {
            $outputSnapshotAfter = Get-BeygramVolumeSnapshotForPath -Path $OutputPath
        } else {
            $outputSnapshotAfter = $tempSnapshotAfter
        }
        if ($null -eq $pagingSnapshotAfter -or $null -eq $workspaceSnapshotAfter -or
            $null -eq $tempSnapshotAfter -or $null -eq $outputSnapshotAfter) {
            $summary.error_code = 'DISK_VOLUME_UNAVAILABLE'
            throw 'volume unavailable after'
        }
        $summary.selected_volume_free_after_bytes = [long]$pagingSnapshotAfter.EffectiveFreeBytes
        $summary.selected_volume_free_delta_bytes =
            [long]$selectedVolumeFreeBefore - [long]$pagingSnapshotAfter.EffectiveFreeBytes
        $summary.workspace_volume_free_after_bytes = [long]$workspaceSnapshotAfter.EffectiveFreeBytes
        $summary.temp_volume_free_after_bytes = [long]$tempSnapshotAfter.EffectiveFreeBytes
        $summary.output_volume_free_after_bytes = [long]$outputSnapshotAfter.EffectiveFreeBytes
        $safetyAfter = Test-BeygramVolumeSafety `
            -Volumes @($pagingSnapshotAfter, $workspaceSnapshotAfter, $tempSnapshotAfter, $outputSnapshotAfter) `
            -RequestedBytes 0 `
            -ReserveBytes ([long]$script:BeygramSpikeReserveBytes) `
            -PagingRootKey ([string]$decision.RootKey)
        if (-not $safetyAfter) {
            $summary.error_code = 'DISK_SAFETY_FAILED'
            throw 'disk safety failed after'
        }

        $summary.result = 'activated'
        } else {
            $summary.result = 'dry-run'
        }
    } catch {
        $exitCode = 1
        $summary.result = 'failed'
        if (-not $summary.error_code) {
            $summary.error_code = Get-BeygramActivationErrorCode -Stage $failureStage
        }
    }
    $summary.elapsed_seconds =
        [math]::Round(([DateTime]::UtcNow - $startedAt).TotalSeconds, 1)
    $json = $summary | ConvertTo-Json -Compress
    Write-Host "COMMIT_HEADROOM_ACTIVATION $json"
    if ($OutputPath) {
        try {
            $directory = Split-Path -Parent $OutputPath
            if ($directory -and -not [IO.Directory]::Exists($directory)) {
                [void][IO.Directory]::CreateDirectory($directory)
            }
            [IO.File]::WriteAllText(
                $OutputPath, $json + [Environment]::NewLine,
                [Text.UTF8Encoding]::new($false))
        } catch {
            $summary.result = 'failed'
            $summary.error_code = 'OUTPUT_WRITE_FAILED'
            $exitCode = 1
            $json = $summary | ConvertTo-Json -Compress
            Write-Host "COMMIT_HEADROOM_ACTIVATION $json"
            try {
                [IO.File]::WriteAllText(
                    $OutputPath, $json + [Environment]::NewLine,
                    [Text.UTF8Encoding]::new($false))
            } catch {
                $exitCode = 1
            }
        }
    }
    return $exitCode
}

# Dot-sourcing loads only the pure/Windows helper functions for tests; the
# activation runs only when this file is executed directly.
if ($MyInvocation.InvocationName -ne '.') {
    $spikeExitCode = Invoke-BeygramCommitHeadroomSpike
    if ($null -eq $spikeExitCode) {
        $spikeExitCode = 1
    }
    exit ([int]$spikeExitCode)
}
