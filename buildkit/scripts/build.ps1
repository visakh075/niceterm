param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$Args
)
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$RootDir = (Get-Item "$ScriptDir\..\..").FullName
python "$ScriptDir\qtbuild.py" --root "$RootDir" @Args
