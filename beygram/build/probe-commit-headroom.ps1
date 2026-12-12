# Secret-free spike: prove whether an additional fixed-size pagefile raises
# the ACTIVE Windows commit limit on a disposable GitHub windows runner.
#
# Why this exists: the DEV build reached MSVC C1060 when the OS commit limit
# was exhausted (35546/35564 MiB committed). Win32_PageFileSetting and the
# PagingFiles registry value are startup settings (Microsoft Learn:
# Win32_PageFileSetting) and do not by themselves raise the runtime limit.
# This probe therefore never writes WMI pagefile settings or the registry.
# It exercises the same-boot mechanism used by SMSS (NtCreatePagingFile,
# reached through ntdll) on an UNUSED volume, then measures the result with
# GetPerformanceInfo, whose CommitLimit member "can change if ... pagefiles
# have grown, shrunk, or been added".
#
# Boundaries, all fail-closed:
# - Disposable runner only. Creating a pagefile keeps it in use until the
#   machine shuts down; the caller must pass the explicit accept switch.
# - No downloads, no external executables, no registry/WMI writes, no reboot,
#   no new privileges. The probe only enables SeCreatePagefilePrivilege when
#   the token already holds it (Administrators by default), and verifies it.
# - Fixed sizing only: minimum == maximum == size == 32 GiB (32768 MiB).
#   The earlier +16 GiB run (48934704630) proved the mechanism exactly but
#   reached only ~34.9 GiB of commit limit at startup, which is not a useful
#   margin over the exhausted 35564 MiB production limit.
# - Disk guard: the selected volume must keep at least 10 GiB free afterwards
#   (the same 10 GiB floor the production pipeline requires before restoring
#   native dependencies), measured with the volume's total free space before
#   and after creation.
# - Startup headroom guard: live commit headroom (limit minus total) after
#   creation must be at least 45 GiB. With the observed ~18.9 GiB baseline
#   limit plus 32 GiB, the expected limit is ~50.9 GiB; the observed startup
#   commit total in run 48934704630 was ~2.5 GiB, so 45 GiB leaves more than
#   twice that startup usage as allowance without being flaky.
# - Extension mode is deliberately not attempted: a volume that already has
#   an active pagefile.sys is never selected.
# This file is a proof only. It must not be called from the credentialed
# production build until a hosted run proves the limit actually rises and a
# follow-up review separately decides on activation.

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

function Test-BeygramSpikeSizeGiB {
    param([int]$SizeGiB)
    return ($SizeGiB -ge $script:BeygramSpikeMinGiB -and $SizeGiB -le $script:BeygramSpikeMaxGiB)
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
            $rootKey = Get-BeygramPagefileRootKey -Path $root
            if ($freeBytes -ge $requiredBytes -and -not $activeRoots.ContainsKey($rootKey)) {
                [pscustomobject]@{ Root = $root; FreeBytes = $freeBytes }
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
            if (IntPtr.Size != 8)
            {
                throw new PlatformNotSupportedException(
                    "This spike supports 64-bit Windows only.");
            }
            if (string.IsNullOrWhiteSpace(driveRoot) || sizeBytes <= 0)
            {
                throw new ArgumentException("Drive root and a positive size are required.");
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
            string pageFilePath = targetPath.ToString().TrimEnd('\\') + "\\pagefile.sys";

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

function Get-BeygramSelectedVolumeFreeBytes {
    param([Parameter(Mandatory = $true)][string]$Root)
    $rootKey = Get-BeygramPagefileRootKey -Path $Root
    foreach ($drive in [IO.DriveInfo]::GetDrives()) {
        if ($drive.DriveType -eq [IO.DriveType]::Fixed -and $drive.IsReady -and
            (Get-BeygramPagefileRootKey -Path ([string]$drive.Name)) -ceq $rootKey) {
            return (Get-BeygramEffectiveVolumeFreeBytes -Volume $drive)
        }
    }
    return $null
}

function ConvertTo-BeygramSafeErrorMessage {
    param([string]$Message)
    $safe = [string]$Message
    foreach ($value in @($env:GITHUB_WORKSPACE, $env:RUNNER_TEMP, $PSScriptRoot)) {
        if ($value) {
            $safe = $safe.Replace([string]$value, '[local]')
        }
    }
    if ($safe.Length -gt 300) {
        $safe = $safe.Substring(0, 300)
    }
    return $safe
}

function Invoke-BeygramCommitHeadroomSpike {
    $startedAt = [DateTime]::UtcNow
    $requestedBytes = [long]$SizeGiB * [long](1GB)
    $summary = [ordered]@{
        schema                    = 1
        result                    = 'not-run'
        dry_run                   = [bool]$DryRun
        size_gib                  = [int]$SizeGiB
        requested_bytes           = $requestedBytes
        reserve_bytes             = $script:BeygramSpikeReserveBytes
        drive_root                = $null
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
        elapsed_seconds           = $null
        error                     = $null
    }
    $exitCode = 0
    try {
        if (-not (Test-BeygramSpikeSizeGiB -SizeGiB $SizeGiB)) {
            throw "Requested size $SizeGiB GiB is outside the fixed 32 GiB spike size."
        }
        $runningOnWindows = ([Environment]::OSVersion.Platform -eq [PlatformID]::Win32NT)
        if (-not $runningOnWindows) {
            if ($DryRun) {
                $summary.result = 'dry-run'
                return 0
            }
            throw 'This spike supports Windows only.'
        }
        if (-not $DryRun -and -not $IAcceptActivePagefileOnDisposableRunner) {
            throw 'Refusing to create an active pagefile without -IAcceptActivePagefileOnDisposableRunner on a disposable runner.'
        }

        $beforePagefiles = @(Get-BeygramActivePagefiles)
        $summary.before_pagefile_count = [int]$beforePagefiles.Count
        $decision = Get-BeygramSpikeDriveDecision `
            -Drives @(Get-BeygramDriveCandidates) `
            -RequestedBytes $requestedBytes `
            -ReserveBytes $script:BeygramSpikeReserveBytes `
            -ActivePagefiles @($beforePagefiles | ForEach-Object { $_.Name })
        if ($null -eq $decision) {
            throw 'No eligible unused volume with enough free disk (requested size plus 10 GiB reserve). Extension mode is not attempted.'
        }
        $summary.drive_root = Get-BeygramPagefileRootKey -Path ([string]$decision.Root)
        $selectedVolumeFreeBefore = Get-BeygramSelectedVolumeFreeBytes `
            -Root ([string]$decision.Root)
        if ($null -eq $selectedVolumeFreeBefore -or
            [long]$selectedVolumeFreeBefore -lt ($requestedBytes + $script:BeygramSpikeReserveBytes)) {
            throw 'Selected volume free space fell below the requested size plus the 10 GiB reserve before creation.'
        }
        $summary.selected_volume_free_before_bytes = [long]$selectedVolumeFreeBefore

        Initialize-BeygramSpikeNative
        $before = Get-BeygramNativeCounters
        $summary.before_commit_limit_bytes = [long]$before.commit_limit_bytes
        $summary.before_commit_total_bytes = [long]$before.commit_total_bytes
        $summary.before_pagefile_total_bytes = [long]$before.total_pagefile_bytes
        $summary.before_cim_commit_limit_bytes = Get-BeygramCimCommitLimitBytes

        if ($DryRun) {
            $summary.result = 'dry-run'
            return 0
        }

        $status = [BeygramCommitSpike.Native]::CreatePagingFile(
            [string]$decision.Root, $requestedBytes)
        $statusHex = [BeygramCommitSpike.Native]::FormatNtStatus([int]$status)
        $summary.ntstatus_hex = $statusHex
        $summary.ntstatus_name = ConvertTo-BeygramNtStatusName -StatusHex $statusHex
        if ([int]$status -ne 0) {
            throw "NtCreatePagingFile failed with $statusHex ($($summary.ntstatus_name))."
        }

        $after = $null
        for ($attempt = 0; $attempt -lt 12; $attempt++) {
            $after = Get-BeygramNativeCounters
            if (Test-BeygramCommitLimitIncrease `
                    -BeforeBytes ([long]$summary.before_commit_limit_bytes) `
                    -AfterBytes ([long]$after.commit_limit_bytes) `
                    -RequestedBytes $requestedBytes) {
                break
            }
            if ($attempt -lt 11) {
                Start-Sleep -Seconds 5
            }
        }
        $summary.after_commit_limit_bytes = [long]$after.commit_limit_bytes
        $summary.after_commit_total_bytes = [long]$after.commit_total_bytes
        $summary.after_pagefile_total_bytes = [long]$after.total_pagefile_bytes
        $summary.commit_limit_delta_bytes =
            [long]$summary.after_commit_limit_bytes - [long]$summary.before_commit_limit_bytes
        $summary.after_cim_commit_limit_bytes = Get-BeygramCimCommitLimitBytes

        $afterPagefiles = @(Get-BeygramActivePagefiles)
        $summary.after_pagefile_count = [int]$afterPagefiles.Count
        $created = @($afterPagefiles | Where-Object {
            (Get-BeygramPagefileRootKey -Path ([string]$_.Name)) -ceq [string]$summary.drive_root -and
            ([string]$_.Name).ToUpperInvariant().EndsWith('\PAGEFILE.SYS')
        }) | Select-Object -First 1
        if ($null -ne $created) {
            $summary.new_pagefile_allocated_mib = [long]$created.AllocatedBaseSizeMiB
        }

        if (-not (Test-BeygramCommitLimitIncrease `
                -BeforeBytes ([long]$summary.before_commit_limit_bytes) `
                -AfterBytes ([long]$summary.after_commit_limit_bytes) `
                -RequestedBytes $requestedBytes)) {
            throw "Active commit limit did not increase by the requested size (delta $($summary.commit_limit_delta_bytes) bytes)."
        }
        if ($null -eq $summary.new_pagefile_allocated_mib -or
            -not (Test-BeygramNewPagefileAllocatedSize `
                -AllocatedMiB ([long]$summary.new_pagefile_allocated_mib) `
                -RequestedBytes $requestedBytes)) {
            throw 'The new pagefile is not visible at exactly the requested allocated size in Win32_PageFileUsage.'
        }

        $summary.startup_headroom_bytes =
            [long]$summary.after_commit_limit_bytes - [long]$summary.after_commit_total_bytes
        if (-not (Test-BeygramStartupHeadroom `
                -CommitLimitBytes ([long]$summary.after_commit_limit_bytes) `
                -CommitTotalBytes ([long]$summary.after_commit_total_bytes) `
                -MinimumHeadroomBytes ([long]$script:BeygramSpikeMinStartupHeadroomBytes))) {
            throw "Startup live commit headroom $($summary.startup_headroom_bytes) bytes is below the 45 GiB minimum."
        }

        $selectedVolumeFreeAfter = Get-BeygramSelectedVolumeFreeBytes `
            -Root ([string]$decision.Root)
        if ($null -eq $selectedVolumeFreeAfter) {
            throw 'Selected volume free space could not be measured after creation.'
        }
        $summary.selected_volume_free_after_bytes = [long]$selectedVolumeFreeAfter
        $summary.selected_volume_free_delta_bytes =
            [long]$summary.selected_volume_free_before_bytes - [long]$selectedVolumeFreeAfter
        if (-not (Test-BeygramVolumeFreeReserve `
                -FreeBytes ([long]$selectedVolumeFreeAfter) `
                -ReserveBytes ([long]$script:BeygramSpikeReserveBytes))) {
            throw 'Selected volume free space fell below the 10 GiB reserve after creation.'
        }

        $summary.result = 'proved'
        return 0
    } catch {
        $exitCode = 1
        $summary.result = 'failed'
        $summary.error = ConvertTo-BeygramSafeErrorMessage -Message $_.Exception.Message
        return $exitCode
    } finally {
        $summary.elapsed_seconds =
            [math]::Round(([DateTime]::UtcNow - $startedAt).TotalSeconds, 1)
        $json = $summary | ConvertTo-Json -Compress
        Write-Host "COMMIT_HEADROOM_SPIKE $json"
        if ($OutputPath) {
            $directory = Split-Path -Parent $OutputPath
            if ($directory -and -not [IO.Directory]::Exists($directory)) {
                [void][IO.Directory]::CreateDirectory($directory)
            }
            [IO.File]::WriteAllText(
                $OutputPath, $json + [Environment]::NewLine,
                [Text.UTF8Encoding]::new($false))
        }
    }
}

# Dot-sourcing loads only the pure/Windows helper functions for tests; the
# spike runs only when this file is executed directly.
if ($MyInvocation.InvocationName -ne '.') {
    $spikeExitCode = Invoke-BeygramCommitHeadroomSpike
    if ($null -eq $spikeExitCode) {
        $spikeExitCode = 1
    }
    exit ([int]$spikeExitCode)
}
