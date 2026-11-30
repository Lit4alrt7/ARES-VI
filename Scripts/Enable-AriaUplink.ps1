<#
.SYNOPSIS
    Turns on A.R.I.A.'s optional "uplink": fully free online conversation. Needs your own Anthropic API key.

.DESCRIPTION
    Stores your Anthropic API key in your Windows user environment variable ANTHROPIC_API_KEY,
    which is the only place the game reads it from. The key is never written into the game,
    its saves or its config. Restart the game afterwards.

    Get a key at https://console.anthropic.com (API usage is billed to your account; a chat
    reply costs a fraction of a cent).

    Run:     powershell -ExecutionPolicy Bypass -File Scripts\Enable-AriaUplink.ps1
    Remove:  powershell -ExecutionPolicy Bypass -File Scripts\Enable-AriaUplink.ps1 -Remove
#>
param([switch]$Remove)

if ($Remove) {
    [Environment]::SetEnvironmentVariable('ANTHROPIC_API_KEY', $null, 'User')
    Write-Host 'A.R.I.A. uplink key removed. A.R.I.A. will use its local core from the next game start.'
    return
}

$secure = Read-Host -AsSecureString 'Paste your Anthropic API key (input is hidden)'
$bstr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
try {
    $key = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($bstr).Trim()
} finally {
    [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($bstr)
}

if ([string]::IsNullOrWhiteSpace($key)) {
    Write-Host 'No key entered. Nothing changed.'
    return
}
if (-not $key.StartsWith('sk-ant-')) {
    Write-Host 'That does not look like an Anthropic API key (they start with sk-ant-). Nothing changed.'
    return
}

[Environment]::SetEnvironmentVariable('ANTHROPIC_API_KEY', $key, 'User')
Write-Host 'Done. Restart ARES-VI (and the editor, if it is open). The A.R.I.A. terminal (T) will show LINK: UPLINK CORE.'
