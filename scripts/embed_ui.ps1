param(
    [string]$UiDir = "$PSScriptRoot\..\ui",
    [string]$OutHeader = "$PSScriptRoot\..\src\ui_bundle.hpp"
)

$html = [System.IO.File]::ReadAllText("$UiDir\index.html", [System.Text.Encoding]::UTF8)
$css  = [System.IO.File]::ReadAllText("$UiDir\styles.css", [System.Text.Encoding]::UTF8)
$js   = [System.IO.File]::ReadAllText("$UiDir\app.js", [System.Text.Encoding]::UTF8)

$html = $html.Replace('<link rel="stylesheet" href="styles.css" />', "<style>`n$css`n</style>")
$html = $html.Replace('<script src="app.js"></script>', "<script>`n$js`n</script>")

$bytes = [System.Text.Encoding]::UTF8.GetBytes($html)
$sb = New-Object System.Text.StringBuilder
$null = $sb.AppendLine("#pragma once")
$null = $sb.AppendLine("#include <cstddef>")
$null = $sb.AppendLine("#include <string>")
$null = $sb.AppendLine("namespace tarn {")
$null = $sb.AppendLine("inline const unsigned char kUiHtmlBytes[] = {")

for ($i = 0; $i -lt $bytes.Length; $i += 20) {
    $end = [Math]::Min($i + 20, $bytes.Length)
    $chunk = for ($j = $i; $j -lt $end; $j++) { $bytes[$j].ToString() }
    $null = $sb.AppendLine("  " + ($chunk -join ",") + ",")
}
$null = $sb.AppendLine("  0")
$null = $sb.AppendLine("};")
$null = $sb.AppendLine("inline std::string get_embedded_ui_html() { return std::string(reinterpret_cast<const char*>(kUiHtmlBytes), $($bytes.Length)); }")
$null = $sb.AppendLine("} // namespace tarn")

[System.IO.File]::WriteAllText($OutHeader, $sb.ToString(), [System.Text.Encoding]::UTF8)
Write-Output ("Generated $OutHeader (" + $bytes.Length + " bytes embedded)")
