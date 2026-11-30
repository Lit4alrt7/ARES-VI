#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MarsHullBreach.generated.h"

class AMarsBaseModule;
class UStaticMeshComponent;
class UPointLightComponent;

/**
 * A physical puncture in a pressure module (every round that reaches the hull makes one - including the
 * ones fired at hallucinations). Torn petals, a frost halo, air and dust streaming out through it, a
 * piercing whistle and a red leak strobe. The module's leak model bleeds pressure / O2 until the breach
 * is sealed: aim the weld/sealant gun at it and hold fire.
 */
UCLASS()
class MARSSURVIVAL_API AMarsHullBreach : public AActor
{
	GENERATED_BODY()

public:
	AMarsHullBreach();

	/** Spawn a breach on Module's wall at Location; Normal points into the cabin. */
	static AMarsHullBreach* SpawnAt(UWorld* World, AMarsBaseModule* Module, const FVector& Location, const FVector& Normal);

	/** Nearest open breach within Radius of Point (null if none). */
	static AMarsHullBreach* FindNear(UWorld* World, const FVector& Point, float Radius);

	virtual void Tick(float DeltaTime) override;

	/** Sealant work; returns true when this call finished the seal. */
	bool AddSealProgress(float Seconds, float NeededSeconds);
	void Seal();
	bool IsSealed() const { return bSealed; }
	float GetSealProgress01(float NeededSeconds) const { return FMath::Clamp(SealProgress / FMath::Max(NeededSeconds, 0.01f), 0.0f, 1.0f); }
	AMarsBaseModule* GetModule() const { return Module.Get(); }

private:
	void Build();

	TWeakObjectPtr<AMarsBaseModule> Module;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Motes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> OpenParts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> PatchParts;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Strobe;

	TArray<float> MotePhase;
	float Time = 0.0f;
	float WhistleTimer = 0.0f;
	float SealProgress = 0.0f;
	bool bSealed = false;
};
