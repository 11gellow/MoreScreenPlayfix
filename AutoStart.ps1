param(
    [ValidateSet('Menu','Status','Standard','Admin','Off','Check')]
    [string]$Mode='Menu',
    [string]$ExpectedSid=''
)
$ErrorActionPreference='Stop'
$identity=[Security.Principal.WindowsIdentity]::GetCurrent()
$sid=$identity.User.Value
if($ExpectedSid -and $ExpectedSid -ne $sid){throw '请使用当前登录账户授权，不要切换到其他账户。'}
$elevated=([Security.Principal.WindowsPrincipal]$identity).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$name="MoreScreenPlayfix-$sid"
$source=Join-Path $PSScriptRoot 'MoreScreenPlayfix.exe'
$link=Join-Path ([Environment]::GetFolderPath('Startup')) 'MoreScreenPlayfix.lnk'
$folder=Join-Path ([Environment]::GetFolderPath('ProgramFiles')) $name
$installed=Join-Path $folder 'MoreScreenPlayfix.exe'
$service=New-Object -ComObject Schedule.Service
$service.Connect()
$root=$service.GetFolder('\')

function Get-LoginTask {
    try {return $root.GetTask($name)}
    catch {
        if($_.Exception.HResult -ne -2147024894){throw}
    }
}
function New-LoginDefinition {
    $def=$service.NewTask(0)
    $def.RegistrationInfo.Description='MoreScreenPlayfix 2.6.3 | 登录后启动主屏保护和副屏补偿'
    $def.Principal.UserId=$sid
    $def.Principal.LogonType=3
    $def.Principal.RunLevel=1
    $def.Settings.DisallowStartIfOnBatteries=$false
    $def.Settings.StopIfGoingOnBatteries=$false
    $def.Settings.ExecutionTimeLimit='PT0S'
    $def.Settings.MultipleInstances=2
    $trigger=$def.Triggers.Create(9)
    $trigger.UserId=$sid
    $trigger.Delay='PT10S'
    $action=$def.Actions.Create(0)
    $action.Path=$installed
    $action.Arguments='--login'
    $action.WorkingDirectory=$folder
    return $def
}
function Write-LoginLink([string]$Path){
    $shell=New-Object -ComObject WScript.Shell
    $shortcut=$shell.CreateShortcut($Path)
    $shortcut.TargetPath=$source
    $shortcut.WorkingDirectory=$PSScriptRoot
    $shortcut.Arguments='--login'
    $shortcut.Description='MoreScreenPlayfix 2.6.3'
    $shortcut.Save()
}
function Show-LoginState {
    $task=Get-LoginTask
    $plain=Test-Path -LiteralPath $link
    if($task){
        if($task.Enabled -and (Test-Path -LiteralPath $installed)){
            Write-Host '管理员自启动已启用，登录约 10 秒后运行。'
        }else{Write-Host '管理员任务已禁用或文件缺失，请重新启用。'}
    }
    if($plain){
        $item=(New-Object -ComObject WScript.Shell).CreateShortcut($link)
        if(Test-Path -LiteralPath $item.TargetPath){Write-Host "普通自启动已配置，程序位于 $($item.TargetPath)"}
        else{Write-Host '普通自启动的文件已移动，请重新启用。'}
    }
    if(!$plain -and !$task){Write-Host '当前账户未配置自启动。'}
}
if($Mode -eq 'Check'){
    $def=New-LoginDefinition
    if($def.Actions.Item(1).Path -ne $installed -or $def.Actions.Item(1).Arguments -ne '--login' -or
       $def.Triggers.Item(1).Delay -ne 'PT10S' -or $def.Principal.RunLevel -ne 1){throw '任务参数错误'}
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ("MSP-"+[guid]::NewGuid()+".lnk")
    try {
        Write-LoginLink $tmp
        $check=(New-Object -ComObject WScript.Shell).CreateShortcut($tmp)
        if($check.TargetPath -ne $source -or $check.Arguments -ne '--login'){throw '快捷方式参数错误'}
    } finally {if(Test-Path -LiteralPath $tmp){Remove-Item -LiteralPath $tmp}}
    Write-Host 'PASS: shortcut and task definition (no registration)'
    return
}
if($Mode -eq 'Menu' -or $Mode -eq 'Status'){
    Write-Host 'MoreScreenPlayfix 2.6.3  |  登录自启动'
    Show-LoginState
    if($Mode -eq 'Status'){return}
    Write-Host '1  启用普通模式（保留解压文件夹）'
    Write-Host '2  启用管理员模式（需要授权，将程序复制到 Program Files）'
    Write-Host '3  关闭自启动（不退出当前实例）'
    Write-Host '0  退出'
    switch(Read-Host '请输入数字'){
        '1' {$Mode='Standard'}
        '2' {$Mode='Admin'}
        '3' {$Mode='Off'}
        default {return}
    }
}
if($Mode -ne 'Off' -and !(Test-Path -LiteralPath $source -PathType Leaf)){throw '缺少 MoreScreenPlayfix.exe，请完整解压或重新构建。'}
$task=Get-LoginTask
if(!$elevated -and ($Mode -eq 'Admin' -or $task -or (Test-Path -LiteralPath $installed))){
    $argsList=@('-NoProfile','-ExecutionPolicy','RemoteSigned','-File',('"'+$PSCommandPath+'"'),'-Mode',$Mode,'-ExpectedSid',$sid)
    $child=Start-Process -FilePath "$PSHOME\powershell.exe" -Verb RunAs -ArgumentList $argsList -WindowStyle Hidden -PassThru -Wait
    if($child.ExitCode){throw '设置失败。请检查管理员权限、账户和运行中的旧版程序。'}
    Show-LoginState
    return
}
if($task -and ($task.Definition.Actions.Count -ne 1 -or $task.Definition.Actions.Item(1).Path -ne $installed)){
    throw '发现其他同名任务，未更改。'
}
if($Mode -eq 'Admin'){
    if(!(Test-Path -LiteralPath $folder)){New-Item -ItemType Directory -Path $folder | Out-Null}
    foreach($path in $folder,$installed){
        if((Test-Path -LiteralPath $path) -and ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw '安装路径不能是链接。'}
    }
    if(!(Test-Path -LiteralPath $installed) -or (Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $installed).Hash){
        Copy-Item -LiteralPath $source -Destination $installed -Force
    }
    $null=$root.RegisterTaskDefinition($name,(New-LoginDefinition),6,$sid,$null,3)
    if(Test-Path -LiteralPath $link){Remove-Item -LiteralPath $link}
}else{
    if($Mode -eq 'Standard'){Write-LoginLink $link}
    if($task){$root.DeleteTask($name,0)}
    if($Mode -eq 'Off' -and (Test-Path -LiteralPath $link)){Remove-Item -LiteralPath $link}
    if(Test-Path -LiteralPath $installed){
        try {Remove-Item -LiteralPath $installed}
        catch {Write-Warning '管理员副本可能仍在使用。停止程序后可再次选择关闭来清理。'}
    }
}
Show-LoginState
