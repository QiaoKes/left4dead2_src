// Isolated c1m2_streets listen server. Follow the original handle throughout
// the capture so a replacement actor cannot silently pass as the same pose.
::AnimationSubject <- Entities.FindByClassnameNearest("infected", Vector(2440, 5112, 452), 96)
::AnimationSample <- function(frame)
{
    local actor = ::AnimationSubject
    if (actor == null || !actor.IsValid())
    {
        printl("ANIMATION_SUBJECT_MISSING frame=" + frame)
        return
    }
    local origin = actor.GetOrigin()
    printl("ANIMATION_SAMPLE frame=" + frame + " time=" + Time() +
        " entity=" + actor.GetEntityIndex() + " sequence=" + actor.GetSequence() +
        " cycle=" + NetProps.GetPropFloat(actor, "m_flCycle") +
        " origin=" + origin.x + "," + origin.y + "," + origin.z +
        " wound=" + NetProps.GetPropInt(actor, "m_iRequestedWound1") +
        " burning=" + NetProps.GetPropInt(actor, "m_bIsBurning"))
}
::AnimationBurn <- function()
{
    local actor = ::AnimationSubject
    if (actor != null && actor.IsValid())
        DoEntFire("!activator", "Ignite", "", 0.0, actor, actor)
}
