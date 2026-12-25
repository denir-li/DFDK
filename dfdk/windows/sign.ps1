# Signs dfdd.sys with a certificate of your own, for computers with test
# signing enabled. The certificate is made on the first run and kept in the
# store of the current user. It is not added to the trusted ones.
#
#   powershell -ExecutionPolicy Bypass -File sign.ps1 [dfdd.sys]

param( [string]$File = (Join-Path $PSScriptRoot 'dfdd.sys') )

$ErrorActionPreference = 'Stop'
$subject = 'CN=DFDK Test Signing'

$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
    Where-Object { ($_.Subject -eq $subject) -and $_.HasPrivateKey -and ($_.NotAfter -gt (Get-Date)) } |
    Select-Object -First 1

if( -not $cert ) {

    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject `
        -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears( 10 )
}

Set-AuthenticodeSignature -FilePath $File -Certificate $cert -HashAlgorithm SHA256 | Out-Null

# The status is not "Valid", as nobody trusts the certificate. Look at who signed.
$signer = (Get-AuthenticodeSignature -FilePath $File).SignerCertificate
if( -not $signer -or ($signer.Thumbprint -ne $cert.Thumbprint) ) {

    Write-Host "Could not sign $File"
    exit 1
}

Write-Host "Signed $File"
Write-Host "Certificate: $subject, $($cert.Thumbprint)"
exit 0
