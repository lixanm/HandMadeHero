# Generate an x64 Debug index for clangd, clang-tidy and Sourcetrail.
# Visual Studio and MSBuild never read the generated file.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$projectDir = Join-Path $root 'HandMade'
$props = [xml][IO.File]::ReadAllText((Join-Path $projectDir 'HandMade.Common.props'))
$debug = $props.Project.ItemDefinitionGroup | Where-Object {
    $_.GetAttribute('Condition') -like "*'Debug'*"
}
if (!$debug.ClCompile.PreprocessorDefinitions) { throw 'Missing Debug defines in HandMade.Common.props' }
$options = @('clang++', '--target=x86_64-pc-windows-msvc', '-std=c++14', '-fsyntax-only', '-fms-extensions')
foreach ($define in $debug.ClCompile.PreprocessorDefinitions.Split(';')) {
    if ($define -and !$define.StartsWith('%(')) { $options += "-D$define" }
}
$entries = foreach ($file in (Get-ChildItem -LiteralPath $projectDir -Filter '*.vcxproj' -File | Sort-Object Name)) {
    $project = [xml][IO.File]::ReadAllText($file.FullName)
    $flags = $options
    if ($project.Project.PropertyGroup.CharacterSet -contains 'MultiByte') { $flags += '-D_MBCS' }
    foreach ($unit in $project.SelectNodes("//*[local-name()='ClCompile' and @Include]")) {
        $relative = 'HandMade/' + $unit.GetAttribute('Include').Replace('\', '/')
        if (!(Test-Path -LiteralPath (Join-Path $root $relative) -PathType Leaf)) {
            throw "Source listed in $($file.Name) does not exist: $relative"
        }
        [ordered]@{
            directory = $root.Replace('\', '/')
            command = ($flags -join ' ') + ' "' + $relative + '"'
            file = $relative
        }
    }
}
if (!$entries) { throw 'No C++ sources found in Visual Studio projects' }
$path = Join-Path $root 'compile_commands.json'
$json = ConvertTo-Json -InputObject @($entries) -Depth 3
[IO.File]::WriteAllText($path, $json + [Environment]::NewLine, [Text.UTF8Encoding]::new($false))
Write-Output "[index] $(@($entries).Count) compilation units -> $path"
