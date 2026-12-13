// Only called by the disposable installation test on a local listen server.
function VerifyInstalledEMS(writeData)
{
    local path = "MyMod/settings.txt"
    local value = "local-settings-v1"
    if (FileToString("fixture.txt") != "Inert installation fixture: left4dead2/ems/fixture.txt")
        throw "Cannot read pre-existing EMS data"
    local exact = FileToString("exact.txt")
    if (exact == null || exact.len() != 16384 || exact.slice(16383) != "Z")
        throw "Truncated 16 KiB EMS data"
    if (FileToString("oversize.txt") != null)
        throw "Oversized EMS file accepted"
    if (writeData && !StringToFile(path, value))
        throw "Cannot write nested EMS data"
    if (FileToString(path) != value)
        throw "Unexpected nested EMS data"
    printl(writeData ? "EMS_WRITE_PASS" : "EMS_RESTART_PASS")
}
