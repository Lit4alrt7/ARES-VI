#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "MarsDirector.generated.h"

class AMarsBaseModule;
class AMarsCharacter;

/**
 * Base escalation: the station must never become a safe, solved place.
 *
 * Once you know the two decks, the director learns where you settle (time spent per room, how long it has been
 * quiet) and turns that comfort against you, more often and harder as the campaign goes on:
 *  - power rerouting: the grid sheds a room you rely on - it stutters, drops to dim amber emergency light, and
 *    A.R.I.A. explains it... until later Sols, when she says it was not her;
 *  - light stutters ahead of you, with nobody else on board;
 *  - sounds in your safe room: knocking inside the wall, scraping behind the bulkhead, footsteps on the deck above;
 *  - equipment shifts: a pickup you passed is somewhere else in its room when you come back;
 *  - a hatch you use every day jams, so the routine route is gone and you take the long way round.
 * Quiet early Sols stay quiet (light anomalies only from Sol 2; nothing during suit training or sleep).
 *
 * GetTension01() is the base's contribution to the hallucination director's threat: comfort and fresh shocks push
 * the creature closer once the story has escalated, so a room you trust is where it comes for you.
 */
UCLASS()
class MARSSURVIVAL_API UMarsDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	enum class EDisturb : uint8 { PowerReroute, LightStutter, SafeRoomSounds, EquipmentShift, HatchJam, Count };

	/** One thing the base did: what, where (spoken room name), the detail, and when. */
	struct FRecord
	{
		EDisturb Kind = EDisturb::PowerReroute;
		FString Room;      // "the Med-Bay"
		FString Detail;    // "footsteps above" / the thing that moved
		bool bUnexplained = false;
		double Time = 0.0;
	};

	static UMarsDirector* Get(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UMarsDirector, STATGROUP_Tickables); }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/** 0..1 pressure from the base itself (comfort turned against you, fresh disturbances), gated by the campaign. */
	float GetTension01() const { return Tension; }
	/** 0..1 how settled the crew member is: quiet time indoors, more so in their favourite room. */
	float GetComfort01() const { return Comfort; }
	/** The room the crew member spends the most time in (null until they have settled somewhere). */
	AMarsBaseModule* GetComfortModule() const;
	/** What the last disturbance was and where ("" if none yet), for A.R.I.A. and the logs. */
	const FString& GetLastDisturbance() const { return LastDisturbance; }
	double GetLastDisturbanceTime() const { return LastDisturbanceTime; }
	/** The last few disturbances, newest first. */
	const TArray<FRecord>& GetHistory() const { return History; }
	/** Seconds until the next disturbance is due (it drains faster the more settled you are). */
	float GetTimeToNext() const { return NextTimer; }

	/** Dev / tests: run one disturbance now (Kind < 0: the director's own pick). True if it happened. */
	bool DevDisturb(int32 Kind);
	FString DescribeState() const;

	static const TCHAR* KindName(EDisturb Kind);

private:
	AMarsCharacter* FindCrew() const;
	float CampaignEscalation() const;
	bool IsQuietTime(const AMarsCharacter* C) const;
	void UpdateComfort(AMarsCharacter* C, float Step);
	void ScheduleNext(float Escalation);
	bool Disturb(AMarsCharacter* C, EDisturb Kind, float Escalation);
	bool PickAndDisturb(AMarsCharacter* C, float Escalation);

	bool DoPowerReroute(AMarsCharacter* C, float Escalation);
	bool DoLightStutter(AMarsCharacter* C);
	bool DoSafeRoomSounds(AMarsCharacter* C);
	bool DoEquipmentShift(AMarsCharacter* C);
	bool DoHatchJam(AMarsCharacter* C, float Escalation);

	void Say(const FString& Line) const;
	bool CanSee(const AMarsCharacter* C, const FVector& Where) const;

	TMap<TWeakObjectPtr<AMarsBaseModule>, float> Dwell;
	TArray<uint8> Recent;
	FString LastDisturbance;
	double LastDisturbanceTime = -1000.0;
	TArray<FRecord> History;
	FRecord Pending; // filled in by the Do* call that just ran
	float Comfort = 0.0f;
	float Shock = 0.0f;
	float Tension = 0.0f;
	float NextTimer = 240.0f;
	float SampleTimer = 0.0f;
	bool bScheduled = false;
};
