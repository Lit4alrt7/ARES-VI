#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Items/MarsItemTypes.h"
#include "RoverTaskSite.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
class AMarsTrackedRover;

UENUM(BlueprintType)
enum class ERoverTask : uint8
{
	Calibrate,     // drive the rover through the gate (no tool)
	DeploySensor,  // hold R: lower a seismic package off the rear rack
	Drill,         // hold R: drill arm extracts a core into the chilled sample store
	Salvage        // hold R: claw recovers components from wreckage
};

/**
 * A marked job site out on the surface for the RV-1 rover: survey gate, seismic station, drill target or
 * salvage wreck. Stakes, a hazard pad and a beacon light; turns green once done. Completing it reports
 * StoryEvent to the narrative director and (drill / salvage) puts YieldItem into the rover's cargo.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API ARoverTaskSite : public AActor
{
	GENERATED_BODY()

public:
	ARoverTaskSite();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaTime) override;

	/** Seconds of tool work (hold R). */
	float GetToolSeconds() const;
	FString GetVerb() const;
	void Complete(AMarsTrackedRover* Rover);
	bool IsCompleted() const { return bCompleted; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	FString SiteLabel = TEXT("SITE");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	ERoverTask Task = ERoverTask::Drill;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	FName StoryEvent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	EMarsItemType YieldItem = EMarsItemType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	int32 YieldCount = 1;

	/** Bio-agent exposure for the driver when the core comes up (biologically active ground). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	float BioExposure = 0.0f;

	/** A.R.I.A. line on completion (optional). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site", meta = (MultiLine = true))
	FString CompletionLine;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Site")
	bool bCompleted = false;

private:
	void Build();
	void SetStatus(bool bDone);

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Beacon;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> StatusParts;

	float Time = 0.0f;
	float SyncTimer = 0.0f;
};
