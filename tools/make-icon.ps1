# Draws the icons as PNG images from 16 to 256 px: a rounded square with a white check mark.
#   res\app.ico   green: the exe and window, and the tray icon once every habit is done today
#   res\todo.ico  grey: the tray icon while something is left to do today
# Rerun after changing the design, then rebuild.
#   powershell -ExecutionPolicy Bypass -File tools\make-icon.ps1
# ASCII-only on purpose: PowerShell 5.1 reads a BOM-less .ps1 as the ANSI codepage.
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$sizes = 16, 20, 24, 32, 40, 48, 64, 256

function Write-Icon($file, $top, $bottom, $markAlpha) {
    $pngs = New-Object 'System.Collections.Generic.List[byte[]]'
    foreach ($s in $sizes) {
        $bmp = New-Object System.Drawing.Bitmap $s, $s, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality

        # Rounded square filling the image, corner radius ~23%.
        $w = [single]$s
        $r = $w * 0.23
        $d = 2 * $r
        $path = New-Object System.Drawing.Drawing2D.GraphicsPath
        $path.AddArc(0, 0, $d, $d, 180, 90)
        $path.AddArc($w - $d, 0, $d, $d, 270, 90)
        $path.AddArc($w - $d, $w - $d, $d, $d, 0, 90)
        $path.AddArc(0, $w - $d, $d, $d, 90, 90)
        $path.CloseFigure()
        $rect = New-Object System.Drawing.RectangleF 0, 0, $w, $w
        $fill = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect, $top, $bottom, ([single]60)
        $g.FillPath($fill, $path)

        # The check mark.
        $mark = [System.Drawing.Color]::FromArgb($markAlpha, 255, 255, 255)
        $pen = New-Object System.Drawing.Pen $mark, ([single][math]::Max(2.0, $w * 0.12))
        $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
        $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
        $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
        $pts = [System.Drawing.PointF[]]@(
            (New-Object System.Drawing.PointF ($w * 0.27), ($w * 0.52)),
            (New-Object System.Drawing.PointF ($w * 0.43), ($w * 0.68)),
            (New-Object System.Drawing.PointF ($w * 0.74), ($w * 0.35)))
        $g.DrawLines($pen, $pts)

        $g.Dispose()
        $ms = New-Object System.IO.MemoryStream
        $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
        $pngs.Add($ms.ToArray())
    }

    # ICO: header, one 16-byte entry per image, then the PNG data.
    $out = New-Object System.IO.MemoryStream
    $bw = New-Object System.IO.BinaryWriter $out
    $bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i = 0; $i -lt $sizes.Count; $i++) {
        $px = [byte]($sizes[$i] % 256)   # 256 is written as 0
        $bw.Write($px); $bw.Write($px); $bw.Write([byte]0); $bw.Write([byte]0)
        $bw.Write([uint16]1); $bw.Write([uint16]32)
        $bw.Write([uint32]$pngs[$i].Length); $bw.Write([uint32]$offset)
        $offset += $pngs[$i].Length
    }
    foreach ($p in $pngs) { $bw.Write($p) }
    $bw.Flush()
    $ico = Join-Path $root "res\$file"
    [System.IO.File]::WriteAllBytes($ico, $out.ToArray())
    Write-Host "Wrote $ico ($([math]::Round($out.Length / 1KB)) KB)"
}

New-Item -ItemType Directory -Force -Path (Join-Path $root "res") | Out-Null
$c = [System.Drawing.Color]
Write-Icon "app.ico" $c::FromArgb(255, 0x56, 0xd3, 0x64) $c::FromArgb(255, 0x1a, 0x8f, 0x3a) 255
Write-Icon "todo.ico" $c::FromArgb(255, 0x7d, 0x86, 0x90) $c::FromArgb(255, 0x4a, 0x51, 0x5a) 235
