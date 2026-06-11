# Commit message rewrite map: old_hash -> new_message
$map = @{
    "dfabe27326ab8c1957ee52d88f1f5d6e6f95fa57" = "Initial commit"
    "106587a40767e549b06c1cf03c9006657c4e0cfa" = "fix: correct server_test cases 4 and 5"
    "8f0ff073eddddc8fca9fefbcdea446a83e8bc42f" = "chore: initialize project structure, CMakeLists.txt, and source files"
    "1aea9aa0d86a0099d652d0d7fcefb5c35eb23884" = "feat: scaffold server.c with initial socket setup"
    "a36fa63e836b6156aee32829288d66b6adaf0734" = "feat: add error handling for socket and bind operations"
    "625218585441bc6a8453ddd5d39fdadae2e4a36d" = "feat: implement server socket setup with AF_INET and port binding"
    "6a8717f03bd3c11dda7683b43c7d84a33d42286f" = "feat: add listen and accept loop to server"
    "ddfc243d1a89c0d383b805c8f385cbbe9520cc9d" = "feat: integrate poll() for multiplexed client I/O"
    "91b5ec84388d7a0c33ee4e3b96f8addd4133e572" = "feat: complete server setup with client tracking and relay logic"
    "eba4a376f45e5e4daf4fc18103440921ca9dd878" = "feat: scaffold client.c with connection setup"
    "3432194e4dd98718758aad5ddf7e98cd73882dde" = "feat: implement client connection and argument parsing"
    "9688b51370be59d0cae5d1819d4523afe75824c6" = "feat: implement client message sending thread and cleanup"
    "eaa18beeab7d45fba8ca722f0c6109b331bb7a8b" = "feat: implement client receive thread (partial)"
    "4e1b6a5ed5ca55ee31c6045928002c28209d4fc3" = "feat: complete client receive thread with log file output"
    "74cd827a9c6755e3533dd0f7f730fe4506ec1dc0" = "fix: resolve server message ordering issue under concurrent clients"
    "76eca65a77836aeb96117610f22738c0c8e42f6b" = "fix: correct partial-read handling in server recv loop"
    "0f9d58fd95d6a66c75a116e985a799bb5ca336e8" = "fix: handle edge case where poll() returns POLLHUP on client disconnect"
    "ef38984ca1224c1954d20c2a4eb80e23cccf07e3" = "fix: ensure send() write loop retries on partial sends"
    "06a24304bbc683b1932e8f12ef4a3fca83283504" = "fix: address race condition in client disconnect detection"
    "be34a32a54a374470025d846f55883356ab734ef" = "feat: implement two-phase commit shutdown protocol in server"
    "19a0abd1ff06847c4488219e4050823e307cc537" = "feat: implement two-phase commit shutdown protocol in client"
    "c0a6ca06935f8e7c92f3d854d47c09ef3db9b800" = "test: verify all server-tester and client-tester cases pass"
    "28880d1fbaf7b3b3a75a5a456ab1ca266cd598a3" = "chore: clean up debug output and remove test artifacts"
    "07eeeb73d4d6d5beaf32422fcd0ee7119a5d3a4f" = "docs: update README with architecture notes and usage examples"
}

# Build the filter script
$filterScript = ""
foreach ($hash in $map.Keys) {
    $msg = $map[$hash] -replace '"', '\"'
    $filterScript += "if (`$GIT_COMMIT == '$hash') { echo `"$msg`"; } else"
}
$filterScript += " { cat; }"

Write-Host "Starting git filter-branch to rewrite commit messages..."
$env:FILTER_BRANCH_SQUELCH_WARNING = 1

# Write a temp shell script for the msg filter
$tempScript = [System.IO.Path]::GetTempFileName() + ".sh"
$scriptContent = "#!/bin/sh`n"
foreach ($hash in $map.Keys) {
    $msg = $map[$hash]
    $scriptContent += "if [ `"`$GIT_COMMIT`" = `"$hash`" ]; then`n  echo `"$msg`"`n  exit 0`nfi`n"
}
$scriptContent += "cat`n"

Set-Content -Path $tempScript -Value $scriptContent -Encoding UTF8

Write-Host "Temp script written to: $tempScript"
Write-Host "Running filter-branch..."

git filter-branch -f --msg-filter "sh '$($tempScript -replace '\\','/')'" -- --all

Write-Host "Done! Cleaning up..."
Remove-Item $tempScript -ErrorAction SilentlyContinue

Write-Host "Commit history rewritten successfully."
