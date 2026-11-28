Add-Type -AssemblyName System.Windows.Forms
$dialog = New-Object System.Windows.Forms.OpenFileDialog
$dialog.Title = "Pick your copy of Rabbids Go Home"
$dialog.Filter = "Wii disc images (*.rvz;*.iso;*.wbfs)|*.rvz;*.iso;*.wbfs|All files (*.*)|*.*"
if ($dialog.ShowDialog() -eq "OK") { $dialog.FileName }
