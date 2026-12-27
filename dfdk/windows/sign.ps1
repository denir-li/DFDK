# Signs dfdd.sys with a certificate of your own, for computers with test
# signing enabled. The certificate is made on the first run and kept in the
# store of the current user. It is not added to the trusted ones.
#
#   powershell -ExecutionPolicy Bypass -File sign.ps1 [dfdd.sys]
#
# 以您自己的憑證簽署 dfdd.sys，供已啟用測試簽章的電腦使用。憑證於第一次執行時
# 產生，並存放在目前使用者的憑證存放區，不會加入受信任的憑證。
#
# This file begins with a byte order mark, which PowerShell 5 needs for UTF-8.
# 此檔案開頭有位元組順序記號（BOM），PowerShell 5 需要它才能識別 UTF-8。

param( [string]$File = (Join-Path $PSScriptRoot 'dfdd.sys') )

$ErrorActionPreference = 'Stop'
$subject = 'CN=DFDK Test Signing'

# Use the certificate of an earlier run, if it is still valid
# 若先前產生的憑證仍然有效，就繼續使用
$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
    Where-Object { ($_.Subject -eq $subject) -and $_.HasPrivateKey -and ($_.NotAfter -gt (Get-Date)) } |
    Select-Object -First 1

if( -not $cert ) {

    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject `
        -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears( 10 )
}

Set-AuthenticodeSignature -FilePath $File -Certificate $cert -HashAlgorithm SHA256 | Out-Null

# The status is not "Valid", as nobody trusts the certificate. Look at who signed.
# 狀態不會是 "Valid"，因為沒有電腦信任此憑證，所以改為檢查簽署者。
$signer = (Get-AuthenticodeSignature -FilePath $File).SignerCertificate
if( -not $signer -or ($signer.Thumbprint -ne $cert.Thumbprint) ) {

    Write-Host "Could not sign $File"
    exit 1
}

Write-Host "Signed $File"
Write-Host "Certificate: $subject, $($cert.Thumbprint)"
exit 0
