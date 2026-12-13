$ErrorActionPreference = "Stop"
$root = "C:\Users\Administrator"
$base = "ftp://10.213.58.116"

$wc = New-Object System.Net.WebClient
$wc.Credentials = New-Object System.Net.NetworkCredential("anonymous", "anonymous@example.com")

function Upload-Flattened([string]$folder, [string]$prefix) {
    if (-not (Test-Path -LiteralPath $folder)) {
        Write-Host ("SKIP missing " + $folder)
        return
    }
    $basePath = (Resolve-Path -LiteralPath $folder).Path
    Get-ChildItem -LiteralPath $folder -Recurse | Where-Object { -not $_.PSIsContainer } | ForEach-Object {
        $rel = $_.FullName.Substring($basePath.Length)
        while ($rel.StartsWith("\")) { $rel = $rel.Substring(1) }
        $flat = $rel -replace "\\", "_" -replace "/", "_"
        $uri = $base + "/" + $prefix + $flat
        Write-Host ("UP " + $uri)
        $wc.UploadFile($uri, $_.FullName)
    }
}

Upload-Flattened (Join-Path $root "outws") "outws_"
Upload-Flattened (Join-Path $root "outds") "outds_"
Upload-Flattened (Join-Path $root "outall") "outall_"
Upload-Flattened (Join-Path $root "outmt") "outmt_"
Write-Host "UPLOAD DONE"
