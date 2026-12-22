ScriptName SFootRestrictorQuest Extends Quest

;=================================================
; initialization
;=================================================
Event OnInit()
	RegisterForModEvent("HookAnimationStart", "OnAnimationStart")
	RegisterForModEvent("HookAnimationEnd", "OnAnimationEnd")
	ConsoleUtil.PrintMessage("SFootRestrictor init finish")
EndEvent

;=================================================
; SexLab Event callback
;=================================================

Event OnAnimationStart(int aiThreadID, bool abHasPlayer)
	SexLabFramework sexlab = SexLabUtil.GetAPI()
	if !sexlab
		return
	endif

	SexLabThread thread = sexlab.GetThread(aiThreadID)
	if !thread
		return
	endif

	Actor[] actors = thread.GetPositions()
	if !actors || actors.Length == 0
		return
	endif

	SendSceneActorsToCPP(aiThreadID, actors)
EndEvent

Event OnAnimationEnd(int aiThreadID, bool abHasPlayer)
	SendModEvent("sfr_scene_end", "Thread=" + aiThreadID, 0.0)
EndEvent

Event OnUnload()
	UnregisterForModEvent("HookAnimationStart")
	UnregisterForModEvent("HookAnimationEnd")
EndEvent

;=================================================
; Core bridging logic
;=================================================

Function SendSceneActorsToCPP(int threadID, Actor[] act)
	if !act || act.Length == 0
		return
	endif

	string payload = "Thread=" + threadID
	payload += "|Count=" + act.Length
	payload += "|Actors="

	int i = 0
	while i < act.Length
		if act[i] == Game.GetPlayer()
			payload += "P:"
		else
			payload += "N:"
		endif

		payload += act[i].GetFormID()

		if i < act.Length - 1
			payload += ","
		endif

		i += 1
	endwhile

	SendModEvent("sfr_scene_start", payload, 0.0)
EndFunction
