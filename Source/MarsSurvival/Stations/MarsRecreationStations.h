#pragma once

#include "CoreMinimal.h"
#include "Stations/MarsStations.h"
#include "MarsRecreationStations.generated.h"

/**
 * Crew downtime (the "Sol routine"). Long-duration crews are scheduled for exercise, gardening and
 * recreation every day - they are what keeps people sane. Each one reports a Routine_* event to the
 * narrative director (the Sol 1 free-time checklist) and takes the edge off stress.
 */

/** Stand-up rec cabinet: REGOLITH RUN (rover arcade game) and the personal mail archive from Earth. */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsRecConsole : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsRecConsole();
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** Persistent high score (GameUserSettings.ini). */
	static int32 GetHighScore();
	static void SubmitScore(int32 Score);

protected:
	virtual FString GetScreenText() const override;
};

/** Treadmill + resistive bar. Hold E through a 45-minute workout (once per Sol): stress down, a little tired. */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsExerciseRig : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsExerciseRig();
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** The treadmill task was completed: log the session. */
	void FinishWorkout(AMarsCharacter* C);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Workout")
	float HoldSeconds = 9.0f;

protected:
	virtual FString GetScreenText() const override;
	virtual int32 GetScreenStatus() const override;

private:
	bool DoneToday() const;
	float Progress = 0.0f;
	double LastHold = 0.0;
	int32 LastSol = -1;
};

/** Hydroponic rack you can tend: hold E to check the nutrient film, prune and harvest fresh greens (once per Sol). */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsHydroponicsBay : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsHydroponicsBay();
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** The watering task was completed: harvest. */
	void FinishHarvest(AMarsCharacter* C);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hydroponics")
	float HoldSeconds = 5.0f;

protected:
	virtual FString GetScreenText() const override;
	virtual int32 GetScreenStatus() const override;

private:
	bool DoneToday() const;
	float Progress = 0.0f;
	double LastHold = 0.0;
	int32 LastSol = -1;
};
