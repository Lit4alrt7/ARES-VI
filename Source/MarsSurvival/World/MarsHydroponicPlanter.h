#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Props/MarsFlora.h"
#include "MarsHydroponicPlanter.generated.h"

UENUM(BlueprintType)
enum class EMarsPlanterStyle : uint8
{
	Pot,        // glazed pot on a saucer; Size.X = rim diameter, Size.Z = height
	Trough,     // wall trough on feet with a drip line; Size = length x depth x height
	RaisedBed   // plank-sided raised bed with corner posts and an irrigation line
};

/**
 * Plants in the living spaces: potted orchids and ferns in quarters and the Med-Bay, flower troughs and
 * raised beds in the Bio-Dome. The container is built in OnConstruction (saved with the map); the plants
 * are grown at BeginPlay by FMarsFloraBuilder (transient, regrown each session).
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsHydroponicPlanter : public AActor
{
	GENERATED_BODY()

public:
	AMarsHydroponicPlanter();
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	EMarsPlanterStyle Style = EMarsPlanterStyle::Pot;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	EMarsFlora Species = EMarsFlora::Orchid;

	/** Troughs and beds alternate Species and SecondSpecies along their length. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	EMarsFlora SecondSpecies = EMarsFlora::Zinnia;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	bool bMixSpecies = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	FVector Size = FVector(34.0f, 34.0f, 30.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	float PlantScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	FLinearColor ContainerColor = FLinearColor(0.86f, 0.84f, 0.8f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planter")
	int32 Seed = 7;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Planter")
	TObjectPtr<USceneComponent> Root;

	/** Soil height above the actor origin. */
	float SoilTop() const;
	/** Spacing between plants of a species in a trough or bed. */
	static float Spacing(EMarsFlora Flora);
};
