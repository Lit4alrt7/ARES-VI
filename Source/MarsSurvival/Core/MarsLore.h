#pragma once

#include "CoreMinimal.h"

class UWorld;

/** One page of the post-campaign epilogue. */
struct FMarsEpiloguePage
{
	FString Heading;
	FString Body;
};

/**
 * ARES-VI background: Dr. David Miller's personnel file, A.R.I.A.'s own record and the epilogue that
 * plays after the Sol 12 transmission. Shared by the briefing, the pause menu, A.R.I.A.'s dialogue
 * (offline and online) and the end sequence, so every surface tells the same story.
 */
namespace MarsLore
{
	/** Short personnel card for the intro briefing. */
	MARSSURVIVAL_API FString BriefingPersonnelCard();

	/**
	 * Full personnel file (pause menu). The Directorate's own annotations stay redacted until the
	 * player has read the decrypted file on Sol 10.
	 */
	MARSSURVIVAL_API FString PersonnelFile(bool bTruthRevealed);

	/** A.R.I.A.'s service record, as it would describe itself. */
	MARSSURVIVAL_API FString AriaRecord();

	/** Background facts A.R.I.A. may use in conversation (no story spoilers). */
	MARSSURVIVAL_API FString ConversationBackground();

	/** Epilogue pages, shaped by what the player did (RTG choice, serum, logs, rounds fired, A.R.I.A.'s humour). */
	MARSSURVIVAL_API TArray<FMarsEpiloguePage> BuildEpilogue(const UWorld* World);
}
