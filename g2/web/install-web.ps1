# NACO G2 web installer for Windows: serves this package folder on http://localhost:8724 (this computer only) and opens the
# installer page. Built into Windows PowerShell; nothing to install. Use Chrome or Edge. Close this window when done.
$ErrorActionPreference = 'Stop'
$Here = (Resolve-Path (Split-Path -Parent $MyInvocation.MyCommand.Path)).Path
$Port = if ($env:PORT) { [int]$env:PORT } else { 8724 }
$Url = "http://localhost:$Port/"
$Types = @{ '.html'='text/html; charset=utf-8'; '.js'='text/javascript; charset=utf-8'; '.css'='text/css'; '.png'='image/png';
            '.jpg'='image/jpeg'; '.svg'='image/svg+xml'; '.txt'='text/plain; charset=utf-8'; '.md'='text/plain; charset=utf-8' }
$L = New-Object System.Net.HttpListener
$L.Prefixes.Add($Url)
try { $L.Start() } catch { Write-Host "Could not listen on $Url ($($_.Exception.Message)). Is the installer already open? Close it, or set PORT=8725."; exit 1 }
Write-Host "NACO G2 installer: ${Url}install.html   (close this window to stop)"
Start-Process "${Url}install.html"
while ($L.IsListening) {
    $c = $L.GetContext(); $r = $c.Response
    try {
        $rel = [Uri]::UnescapeDataString($c.Request.Url.AbsolutePath.TrimStart('/')); if ($rel -eq '') { $rel = 'install.html' }
        $path = [IO.Path]::GetFullPath((Join-Path $Here ($rel -replace '/', '\')))
        if (-not $path.StartsWith($Here + '\') -or -not (Test-Path -LiteralPath $path -PathType Leaf)) { $r.StatusCode = 404 }
        else {
            $ext = [IO.Path]::GetExtension($path).ToLower()
            $r.ContentType = if ($Types.ContainsKey($ext)) { $Types[$ext] } else { 'application/octet-stream' }
            $r.AddHeader('Cache-Control', 'no-store')
            $bytes = [IO.File]::ReadAllBytes($path); $r.ContentLength64 = $bytes.Length; $r.OutputStream.Write($bytes, 0, $bytes.Length)
        }
    } catch { $r.StatusCode = 500 } finally { $r.Close() }
}
