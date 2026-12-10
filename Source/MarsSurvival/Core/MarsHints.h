#pragma once

#include "CoreMinimal.h"

/**
 * One-time contextual tutorials. The first time a situation happens (a round through the hull, a vent hatch jams,
 * something waits in the shaft...), A.R.I.A. explains how to handle it, ahead of her routine chatter, and the HUD
 * shows a short "what to do" line. Each situation is explained once per player profile (kept in the user
 * settings), never again. -NoHintSave on the command line keeps them for the session only (test runs).
 */
namespace MarsHints
{
	/**
	 * Gives the hint for this situation if it has not been given before. True if it was given now.
	 * bSpeak false shows only the HUD line: for callers that have just had A.R.I.A. say something more specific.
	 */
	MARSSURVIVAL_API bool Trigger(const UObject* WorldContext, FName Situation, bool bSpeak = true);

	MARSSURVIVAL_API bool HasSeen(FName Situation);

	/** Forget every hint (the MarsResetHints console command). */
	MARSSURVIVAL_API void ResetAll();
}
