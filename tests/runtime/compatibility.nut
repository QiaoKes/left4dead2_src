// Run on the isolated local listen server, once per map.
local root = getroottable()
foreach (name in [
    "EmitAmbientSoundOn", "StopAmbientSoundOn", "DebugDrawBoxAngles", "GetMapName",
    "IsModelPrecached", "PrecacheModel", "PrecacheSound", "IsSoundPrecached",
    "ClientPrint", "GetListenServerHost", "ScreenFade", "SetFakeClientConVarValue",
    "ScreenShake", "GetModelIndex", "IsDedicatedServer", "GetSoundDuration",
    "LocalTime", "HasPlayerControlledZombies", "GetDifficulty", "IsMissionFinalMap",
    "ForceVersusStart", "ForceSurvivalStart", "ForceScavengeStart", "QueueSpeak",
    "RushVictim", "FindRescueAreaTrigger", "GetDifficultyString", "GetScavengeItemsGoal",
    "GetScavengeItemsRemaining", "SetScavengeItemsGoal", "SetScavengeItemsRemaining",
    "HasConfigurableDifficultySetting", "NetProps", "ResponseCriteria", "EntityOutputs", "NavMesh"
]) {
    if (!(name in root)) throw "Missing binding " + name
}
local map = GetMapName()
if (map != Director.GetMapName()) throw "Director map mismatch"
local host = GetListenServerHost()
if (host == null || host.GetModelName() == "") throw "Missing local player model"
if (NetProps.GetPropInt(host, "m_iHealth") != host.GetHealth()) throw "Health mismatch"
if (NetProps.GetPropIntArray(host, "m_iHealth", -1) != -1) throw "Negative index accepted"
local criteria = {}
ResponseCriteria.GetTable(host, criteria)
if (criteria.len() == 0) throw "Missing response criteria"
if (EntityOutputs.HasOutput(host, "MissingTestOutput")) throw "Unexpected output"
local area = NavMesh.GetNearestNavArea(host.GetOrigin(), 1000.0, false, false)
if (NavMesh.GetNavAreaCount() <= 0 || area == null || area.GetID() <= 0) throw "Missing nav area"
if (area.GetAdjacentArea(0, -1) != null) throw "Negative nav index accepted"
printl("COMPAT_PASS " + map)
