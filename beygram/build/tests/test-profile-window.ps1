# Run the production P/Invoke and exact PowerShell argument expression on Win32.
$ErrorActionPreference = 'Stop'
if (-not $IsWindows) { throw 'Profile-window runtime test requires Windows.' }
$tokens = $null
$errors = $null
$source = Join-Path $PSScriptRoot '..\verify-windows-profiles.ps1'
$ast = [Management.Automation.Language.Parser]::ParseFile($source, [ref]$tokens, [ref]$errors)
if ($errors.Count) { throw 'Production fixture parse failed.' }

# Do not run client/profile logic. Compile only its actual P/Invoke declaration
# and execute the call from Assert-FixtureWindow with real HWNDs.
$native = @($ast.FindAll({
    param($node)
    ($node -is [Management.Automation.Language.CommandAst]) -and
        ($node.GetCommandName() -ceq 'Add-Type')
}, $false))
$check = @($ast.FindAll({
    param($node)
    ($node -is [Management.Automation.Language.FunctionDefinitionAst]) -and
        ($node.Name -ceq 'Assert-FixtureWindow')
}, $false))
if ($native.Count -ne 1 -or $check.Count -ne 1) { throw 'Unexpected production fixture structure.' }
$call = @($check[0].Body.FindAll({
    param($node)
    $node -is [Management.Automation.Language.InvokeMemberExpressionAst] -and
        $node.Static -and $node.Member.Value -ceq 'SendMessageTimeout' -and
        $node.Expression -is [Management.Automation.Language.TypeExpressionAst] -and
        $node.Expression.TypeName.FullName -ceq 'BeyGramProfileWindow'
}, $true))
if ($call.Count -ne 1) { throw 'Expected one production SendMessageTimeout invocation.' }
& ([scriptblock]::Create($native[0].Extent.Text))
$send = [scriptblock]::Create($call[0].Extent.Text)

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class BeyGramProfileTestWindow {
    [DllImport("user32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    private static extern IntPtr CreateWindowExW(uint exStyle, string cls, string name,
        uint style, int x, int y, int width, int height, IntPtr parent, IntPtr menu,
        IntPtr instance, IntPtr parameter);
    [DllImport("user32.dll")]
    public static extern bool DestroyWindow(IntPtr hwnd);
    public static IntPtr Open() {
        return CreateWindowExW(0, "STATIC", "", 0, 0, 0, 1, 1,
            IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
    }
}
'@

[IntPtr]$window = [BeyGramProfileTestWindow]::Open()
if ($window -eq [IntPtr]::Zero) { throw 'Could not create the disposable Win32 window.' }
[UIntPtr]$reply = [UIntPtr]::Zero
try {
    if ((& $send) -eq [IntPtr]::Zero) { throw 'Production WM_NULL did not reach a live window.' }
} finally {
    if (-not [BeyGramProfileTestWindow]::DestroyWindow($window)) {
        throw 'Could not destroy the disposable Win32 window.'
    }
}
if ((& $send) -ne [IntPtr]::Zero) { throw 'Production WM_NULL accepted a destroyed handle.' }
Write-Output 'BEYGRAM_PROFILE_WINDOW_NATIVE_CALL_PASSED'
