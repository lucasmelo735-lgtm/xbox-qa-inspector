param([int]$Port=49003,[string]$XboxIP='')
$ErrorActionPreference='Stop'
$dir=Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'UPStation-QA-Logs'
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$path=Join-Path $dir ('QA_'+(Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'.csv')
$w=[IO.StreamWriter]::new($path,$false,[Text.UTF8Encoding]::new($true))
$w.AutoFlush=$true
$w.WriteLine('pc_utc,xbox_ip,xbox_utc,session,stage,sequence,event')
function Csv([string]$s){if($s -match '^[=+@-]'){$s="'"+$s};return '"'+$s.Replace('"','""')+'"'}
$udp=$null
try{
$udp=[Net.Sockets.UdpClient]::new($Port);$udp.Client.ReceiveTimeout=500
$peer=[Net.IPEndPoint]::new([Net.IPAddress]::Any,0)
$states=@{};$printed=[DateTime]::MinValue
Write-Host "UPStation QA Monitor - UDP $Port - $path" -ForegroundColor Green
Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue | Where-Object {$_.IPAddress -notlike '127.*'} | Select-Object InterfaceAlias,IPAddress | Format-Table -AutoSize
while($true){
try{$bytes=$udp.Receive([ref]$peer)}catch [Net.Sockets.SocketException]{if($_.Exception.SocketErrorCode -ne [Net.Sockets.SocketError]::TimedOut){throw};$bytes=$null}
$now=[DateTime]::UtcNow
if($bytes -and $bytes.Length -le 1200 -and (!$XboxIP -or $peer.Address.ToString() -eq $XboxIP)){
$msg=[Text.Encoding]::UTF8.GetString($bytes).Trim()
if($msg -match '^(\S+) session=(\S+) stage=(\S+) seq=(\d+) (.*)$'){
$stamp=$Matches[1];$session=$Matches[2];$stage=$Matches[3];$seq=[long]$Matches[4];$event=$Matches[5];$key=$peer.Address.ToString()+'|'+$session
if(!$states.ContainsKey($key)){$states[$key]=@{Last=0;Seen=$now;Ended=$false;Warned=$false}}
$s=$states[$key];if($s.Last -and $seq -gt $s.Last+1){Write-Host "Lacuna UDP: $($s.Last) -> $seq" -ForegroundColor Yellow};if($seq -gt $s.Last){$s.Last=$seq};$s.Seen=$now;$s.Warned=$false;if($event -like 'SESSION END*'){$s.Ended=$true}
$w.WriteLine(((@($now.ToString('o'),$peer.Address.ToString(),$stamp,$session,$stage,[string]$seq,$event)|ForEach-Object {Csv $_}) -join ','))
if($event -match '^(SESSION|STAGE)' -or ($now-$printed).TotalMilliseconds -ge 250){Write-Host "[$stage] #$seq $event";$printed=$now}
}}
foreach($key in @($states.Keys)){$s=$states[$key];if(!$s.Ended -and !$s.Warned -and ($now-$s.Seen).TotalSeconds -gt 15){Write-Host "Sem eventos por 15s: $key (rede, operacao longa ou interrupcao)" -ForegroundColor Yellow;$s.Warned=$true}}
}
}finally{if($udp){$udp.Dispose()};$w.Dispose();Write-Host "CSV: $path"}
