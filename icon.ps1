$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$sizes = @(16,24,32,48,64,128,256)
$images = [System.Collections.Generic.List[byte[]]]::new()
foreach ($n in $sizes) {
    $b = [Drawing.Bitmap]::new($n,$n)
    $g = [Drawing.Graphics]::FromImage($b)
    $g.SmoothingMode = 'AntiAlias'
    $g.ScaleTransform(($n/64.0),($n/64.0))
    $p = [Drawing.Drawing2D.GraphicsPath]::new()
    $p.AddArc(1,1,30,30,180,90)
    $p.AddArc(33,1,30,30,270,90)
    $p.AddArc(33,33,30,30,0,90)
    $p.AddArc(1,33,30,30,90,90)
    $p.CloseFigure()
    $fill=[Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Rectangle]::new(0,0,64,64),[Drawing.Color]::FromArgb(136,255,228),[Drawing.Color]::FromArgb(29,209,177),60)
    $g.FillPath($fill,$p)
    $dark=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(10,30,36))
    $pen=[Drawing.Pen]::new($dark,5)
    $pen.StartCap='Round'
    $pen.EndCap='Round'
    $g.DrawArc($pen,10,12,44,44,209,122)
    $g.DrawArc($pen,19,21,26,26,217,106)
    $g.FillEllipse($dark,27,29,10,10)
    $g.FillPolygon($dark, [Drawing.Point[]]@([Drawing.Point]::new(28,41),[Drawing.Point]::new(36,41),[Drawing.Point]::new(42,54),[Drawing.Point]::new(22,54)))
    $stream=[IO.MemoryStream]::new()
    $b.Save($stream,[Drawing.Imaging.ImageFormat]::Png)
    $images.Add($stream.ToArray())
    foreach ($item in @($stream,$pen,$dark,$p,$fill,$g,$b)) { $item.Dispose() }
}
$out=[IO.BinaryWriter]::new([IO.File]::Create((Join-Path $PSScriptRoot 'BSControl.ico')))
$out.Write([uint16]0)
$out.Write([uint16]1)
$out.Write([uint16]$sizes.Count)
$offset=6+16*$sizes.Count
for($i=0;$i -lt $sizes.Count;$i++){
    $out.Write([byte]($sizes[$i]%256))
    $out.Write([byte]($sizes[$i]%256))
    $out.Write([uint16]0)
    $out.Write([uint16]1)
    $out.Write([uint16]32)
    $out.Write([uint32]$images[$i].Length)
    $out.Write([uint32]$offset)
    $offset+=$images[$i].Length
}
foreach($img in $images) { $out.Write($img) }
$out.Close()
