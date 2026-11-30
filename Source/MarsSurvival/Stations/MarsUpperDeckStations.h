#pragma once

#include "CoreMinimal.h"
#include "Stations/MarsStations.h"
#include "MarsUpperDeckStations.generated.h"

/**
 * Observation Deck scanner (Floor 2, behind the armoured panoramic viewport).
 *  - E cycles the scanner: WEATHER (storm phase, wind-borne dust, visibility, temperature, sun) -> HORIZON (the
 *    nearest unmarked expedition site: bearing and range) -> ALERTS (dust front, solar weather, sensor health).
 *  - Hold E on HORIZON to mark that site: a beacon goes up on your compass for the next rover run.
 * A.R.I.A. talks about what the scope sees every time you use it. The roof weather mast feeds it: if the mast is
 * damaged the weather page reads SENSOR OFFLINE until someone fixes it outside.
 */
UCLASS()
class MARSSURVIVAL_API AMarsObservationDeck : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsObservationDeck();

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

protected:
	virtual FString GetScreenText() const override;
	virtual int32 GetScreenStatus() const override;

private:
	FString WeatherPage() const;
	FString HorizonPage() const;
	FString AlertsPage() const;
	FString CommentFor(int32 Page) const;
	class ARoverTaskSite* NextSite() const;

	int32 Page = 0;
	float MarkProgress = 0.0f;
	double LastHold = 0.0;
	TSet<FName> Marked;
};

/**
 * A.R.I.A.'s core (Floor 2): the processor column she lives in, and her comms console.
 *  - E: talk to her face to face (the A.R.I.A. terminal).
 *  - Hold E: calibrate the deep-space receiver and intercept whatever is on the band - Earth chatter, Directorate
 *    traffic, old Ares-III fragments - which she reads to you. Needs the roof relay panel working; a solar storm
 *    blacks the band out until it passes.
 */
UCLASS()
class MARSSURVIVAL_API AMarsAriaCore : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsAriaCore();

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual void InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

protected:
	virtual FString GetScreenText() const override;
	virtual int32 GetScreenStatus() const override;

private:
	bool IsBandOpen(FString* OutWhy) const;

	float Calibration = 0.0f;
	double LastHold = 0.0;
	int32 Intercepts = 0;
	int32 LastInterceptSol = -1;
};

/**
 * Upper Bio-Dome oxygen garden: flower beds and crop troughs under the glass roof. Water them (the watering task,
 * with the can from its hook) once a Sol: the beds put out extra oxygen across the station, scrub some CO2 and take
 * the edge off your stress. The panel shows the garden's oxygen output.
 */
UCLASS()
class MARSSURVIVAL_API AMarsOxygenGarden : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsOxygenGarden();

	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

protected:
	virtual FString GetScreenText() const override;
	virtual int32 GetScreenStatus() const override;

private:
	void Tended(AMarsCharacter* C);
	bool DoneToday() const;
	int32 LastSol = -1;
};

/**
 * Personal log terminal in the crew lounge: the previous tenant's entries (Ares-III clues). E reads the next one;
 * A.R.I.A. reacts to each the first time. The lounge light gets unreliable when the infection takes hold.
 */
UCLASS()
class MARSSURVIVAL_API AMarsCrewLogTerminal : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsCrewLogTerminal();

	virtual void Tick(float DeltaTime) override;
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

protected:
	virtual FString GetScreenText() const override;

private:
	int32 Entry = -1;
	TSet<int32> Read;
	float FlickerTimer = 20.0f;
};
