$ErrorActionPreference = 'Stop'
$node = 'D:\Apps\AntigravityComputerUse\cacf65d80f\cu-node.exe'
$cu   = 'D:\Apps\AntigravityComputerUse\cacf65d80f\cu.mjs'

function Invoke-CU {
    param([string[]]$ArgList)
    $raw = & $node $cu @ArgList 2>&1 | Out-String
    try { return ($raw | ConvertFrom-Json) }
    catch { return [pscustomobject]@{ ok = $false; raw = $raw } }
}

# Renew session cleanly
$null = Invoke-CU @('end', '--task', 'd40d2abfa8911734b9e3c5f95bd2f790581c7d1d889ab28befa53e70a8c4333d')
$ready = Invoke-CU @('ready')
if (-not $ready.ok) {
    Write-Output ("Ready failed: " + ($ready | ConvertTo-Json -Compress))
    exit 1
}
$token = $ready.task_token

$skills = @(
    'C:\Users\ADMIN\.gemini\config\skills\ui-ux-pro-max\SKILL.md',
    'C:\Users\ADMIN\.gemini\config\skills\composio\SKILL.md',
    'C:\Users\ADMIN\.gemini\config\skills\firecrawl-build\SKILL.md',
    'C:\Users\ADMIN\.gemini\config\skills\spec-driven-development\SKILL.md',
    'C:\Users\ADMIN\.gemini\config\skills\test-driven-development\SKILL.md',
    'C:\Users\ADMIN\.gemini\config\skills\debugging-and-error-recovery\SKILL.md',
    'C:\Users\ADMIN\.gemini\config\skills\code-review-and-quality\SKILL.md',
    'C:\Users\ADMIN\.gemini\config\skills\security-and-hardening\SKILL.md'
)

$uploaded = @()
$failed   = @()

try {
    $apps = Invoke-CU @('--task', $token, 'apps')
    $gemWin = $apps.windows | Where-Object { $_.process -eq 'Gemini' } | Select-Object -First 1
    if (-not $gemWin) { throw 'Gemini window not found.' }
    $hwnd = [string]$gemWin.hwnd

    $null = Invoke-CU @('--task', $token, 'focus', '--hwnd', $hwnd, '--reason', 'Focus Gemini window for batch skill upload')
    Start-Sleep -Milliseconds 500

    foreach ($skillPath in $skills) {
        $skillName = Split-Path (Split-Path $skillPath -Parent) -Leaf
        Write-Output ">>> Uploading: $skillName"

        # Check if Upload skill dialog ("Upload skill" / Button "files") is already open
        $snap = Invoke-CU @('--task', $token, 'snapshot', '--hwnd', $hwnd, '--query', 'Upload skill', '--reason', 'Check if Upload skill dialog is open')
        $dialogOpen = ($snap.ok -and $snap.tree -match 'Upload skill')

        if (-not $dialogOpen) {
            # Click Create button on Skills page
            $snapCreate = Invoke-CU @('--task', $token, 'snapshot', '--hwnd', $hwnd, '--query', 'Create', '--reason', 'Find Create button')
            if (-not ($snapCreate.ok -and $snapCreate.tree -match 'Button "Create"')) {
                Write-Output "  [Skip] Create button not visible for $skillName"
                $failed += $skillName
                continue
            }
            $c1 = Invoke-CU @('--task', $token, 'click', '--hwnd', $hwnd, '--observation-id', $snapCreate.observation_id, '--name', 'Create', '--role', 'Button', '--risk', 'routine', '--reason', 'Open Create menu')
            Start-Sleep -Milliseconds 400
            $snapUp = Invoke-CU @('--task', $token, 'snapshot', '--hwnd', $hwnd, '--query', 'Upload', '--reason', 'Find Upload menu item')
            $c2 = Invoke-CU @('--task', $token, 'click', '--hwnd', $hwnd, '--observation-id', $snapUp.observation_id, '--name', 'Upload', '--role', 'MenuItem', '--risk', 'routine', '--reason', 'Click Upload menu item')
            Start-Sleep -Milliseconds 500
        }

        $snapFiles = Invoke-CU @('--task', $token, 'snapshot', '--hwnd', $hwnd, '--query', 'files', '--reason', 'Find files button in Upload skill dialog')
        if (-not $snapFiles.ok) {
            Write-Output "  [Fail] Could not find files button for $skillName"
            $failed += $skillName
            continue
        }

        $r = Invoke-CU @(
            '--task', $token, 'run', '--hwnd', $hwnd, '--observation-id', $snapFiles.observation_id,
            '--reason', "Upload $skillName SKILL.md",
            '--step', 'click', '--name', 'files', '--role', 'Button', '--risk', 'routine',
            '--step', 'file_dialog', '--path', $skillPath, '--action', 'open', '--entry-method', 'clipboard', '--settle-ms', '800',
            '--step', 'click', '--name', 'Continue', '--role', 'Button', '--risk', 'routine',
            '--step', 'wait', '--until', 'Save skill', '--timeout-ms', '10000',
            '--step', 'click', '--name', 'Save skill', '--role', 'Button', '--risk', 'routine',
            '--step', 'wait', '--until', 'Installed (', '--timeout-ms', '15000'
        )

        if ($r.ok -and $r.matched) {
            Write-Output "  [OK] Uploaded $skillName"
            $uploaded += $skillName
        } else {
            Write-Output ("  [Warn] $skillName result: " + ($r.error.message))
            $failed += $skillName
            # Try to recover back to Skills list if stuck on editor/dialog
            $snapCancel = Invoke-CU @('--task', $token, 'snapshot', '--hwnd', $hwnd, '--query', 'Cancel', '--reason', 'Check Cancel button')
            if ($snapCancel.ok -and $snapCancel.tree -match 'Button "Cancel"') {
                $null = Invoke-CU @('--task', $token, 'click', '--hwnd', $hwnd, '--observation-id', $snapCancel.observation_id, '--name', 'Cancel', '--role', 'Button', '--risk', 'routine', '--reason', 'Close dialog')
            }
        }
        Start-Sleep -Milliseconds 600
    }

    $finalSnap = Invoke-CU @('--task', $token, 'snapshot', '--hwnd', $hwnd, '--query', 'Installed (', '--reason', 'Verify final installed count')
    Write-Output "=== SUMMARY ==="
    Write-Output ("Uploaded (" + $uploaded.Count + "): " + ($uploaded -join ', '))
    Write-Output ("Failed (" + $failed.Count + "): " + ($failed -join ', '))
    Write-Output ("Final tree: " + $finalSnap.tree)
} finally {
    $null = Invoke-CU @('end', '--task', $token)
}
