#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MarsClaustrophobiaComponent.generated.h"

class AMarsCharacter;

/**
 * Claustrophobic dread in tight spaces: maintenance ducts, wreck crawl trunks, the airlock, the rover cab.
 *
 * Measures the space physically (eight eye-level traces and one up, five times a second; wreck sections report
 * their own crampedness; the cab counts as tight), then turns the squeeze into dread scaled by how frightened, ill
 * and tense the crew member already is. Dread:
 *  - narrows the camera (up to ~10 degrees, more on a panic spike) and closes the post-process tunnel;
 *  - loudens and quickens the breathing, raises the heartbeat and muffles the world (UMarsAudioManager);
 *  - winds panic up the longer the squeeze lasts (never past 0.6 on its own), which feeds the hallucinations.
 * Standing still for a moment steadies the breathing: dread drops and panic eases. A.R.I.A. teaches it once.
 */
UCLASS(ClassGroup = (MarsSurvival), meta = (BlueprintSpawnableComponent))
class MARSSURVIVAL_API UMarsClaustrophobiaComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMarsClaustrophobiaComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 0..1 how tight the space around you physically is. */
	float GetCramped01() const { return Cramped; }
	/** 0..1 claustrophobic dread: the squeeze times how frightened / ill / tense you already are. */
	float GetDread01() const { return Dread; }
	/** Holding still in a tight spot to steady your breathing. */
	bool IsSteadying() const { return bSteadying; }
	/** Degrees the first-person view is narrowed right now. */
	float GetFovNarrowing() const { return FovNarrow; }

private:
	/** 0..1 measured tightness at the crew member's eyes. */
	float Probe(const AMarsCharacter* C) const;

	float Cramped = 0.0f;
	float ProbeTarget = 0.0f;
	float ProbeTimer = 0.0f;
	float Dread = 0.0f;
	float SqueezeTime = 0.0f;
	float StillTime = 0.0f;
	float FovNarrow = 0.0f;
	float HintTime = 0.0f;
	bool bSteadying = false;
};
