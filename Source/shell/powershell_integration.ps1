# empty terminal shell integration for PowerShell - do not edit

if (Test-Path $PROFILE) { . $PROFILE }

$_em_orig_prompt = $function:prompt

function prompt {
    $lastSuccess = $?
    $exitCode = if (-not $lastSuccess) { if ($null -ne $global:LASTEXITCODE -and $global:LASTEXITCODE -ne 0) { $global:LASTEXITCODE } else { 1 } } else { 0 }
    $Host.UI.Write("$([char]27)]133;D;$exitCode`a")
    $directory = $PWD.ProviderPath -replace '\\','/'
    $oscDirectory = if ($directory.StartsWith('//')) { $directory.Substring(2) } else { "/$directory" }
    $Host.UI.Write("$([char]27)]7;file://$(_em_encode $oscDirectory)`a")
    $Host.UI.Write("$([char]27)]133;A`a")
    $p = & $_em_orig_prompt
    "$p$([char]27)]133;B$([char]7)"
}

if (Get-Module PSReadLine -ErrorAction SilentlyContinue) {
    Set-PSReadLineKeyHandler -Key Enter -ScriptBlock {
        $line = $null
        $cursor = $null
        [Microsoft.PowerShell.PSConsoleReadLine]::GetBufferState([ref]$line, [ref]$cursor)
        $Host.UI.Write("$([char]27)]133;C;cmdline_url=$(_em_encode $line)`a")
        [Microsoft.PowerShell.PSConsoleReadLine]::AcceptLine()
    }
}

function _em_encode {
    param($Text)
    [regex]::Replace($Text, '[%;#?\x00-\x1F\x7F]', { param($match) '%{0:X2}' -f [int][char]$match.Value })
}

function em {
    param($Subcommand, $Argument, $Options)
    switch ($Subcommand) {
        'command' { $Host.UI.Write("$([char]27)]1337;em;command;name=$(_em_encode $Argument)`a") }
        'preview' {
            $path = if ($Argument) { $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Argument) } else { '' }
            $width = if ($env:FZF_PREVIEW_COLUMNS) { $env:FZF_PREVIEW_COLUMNS } else { '100%' }
            $height = if ($env:FZF_PREVIEW_LINES) { $env:FZF_PREVIEW_LINES } else { '100%' }
            $arguments = if ($Options) { ";$Options" } else { '' }
            $Host.UI.Write("$([char]27)]1337;em;preview;inline=1;width=$width;height=$height$arguments;path=$(_em_encode $path)`a")
        }
        'finder' {
            $request = (@($Argument, $Options) + $args | Where-Object { $_ } | ForEach-Object {
                $key, $value = $_ -split '=', 2
                if ($key -eq 'dir') { $value = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($value) }
                ";$key=$(_em_encode $value)"
            }) -join ''
            $Host.UI.Write("$([char]27)]1337;em;finder$request`a")
            $reply = ''
            do { $char = [Console]::ReadKey($true).KeyChar; $reply += $char } while ($char -ne [char]7)
            if ($reply -match 'status=(\d+);key=([^:]*):([^\a]*)') {
                if ((@($Argument, $Options) + $args) -match '^expect=') { [Console]::Out.WriteLine([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($Matches[2]))) }
                [Console]::Out.Write([Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($Matches[3])))
                $global:LASTEXITCODE = [int]$Matches[1]
            } else { [Console]::Error.WriteLine("em: finder reply has no status"); $global:LASTEXITCODE = 1 }
        }
        default { [Console]::Error.WriteLine("em: unknown command '$Subcommand'; use command, preview or finder"); $global:LASTEXITCODE = 1 }
    }
}
