$ErrorActionPreference='Stop'
$svc=New-Object -ComObject Schedule.Service
$svc.Connect()
$folder=$svc.GetFolder('\')
$sid=[Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$name='Light Control Room - Wake - '+$sid
if (!$enable) {
    if ($folder.GetTasks(1) | Where-Object Name -eq $name) { $folder.DeleteTask($name,0) }
    exit 0
}
$d=$svc.NewTask(0)
$d.Principal.UserId=$sid
$d.Principal.LogonType=3
$d.Principal.RunLevel=0
$d.Settings.DisallowStartIfOnBatteries=$false
$d.Settings.StopIfGoingOnBatteries=$false
$d.Settings.ExecutionTimeLimit='PT2M'
$d.Settings.MultipleInstances=2
$t=$d.Triggers.Create(0)
$t.Subscription='<QueryList><Query Id="0" Path="System"><Select Path="System">*[System[Provider[@Name="Microsoft-Windows-Power-Troubleshooter"] and EventID=1]]</Select></Query></QueryList>'
$t.Delay='PT5S'
$a=$d.Actions.Create(0)
$a.Path=(Get-Process -Id $parentId).Path
$a.Arguments='/wake'
$folder.RegisterTaskDefinition($name,$d,6,$sid,$null,3,$null) | Out-Null
