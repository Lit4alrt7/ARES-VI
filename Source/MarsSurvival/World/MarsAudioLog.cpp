#include "World/MarsAudioLog.h"

#include "Core/MarsNarrativeDirector.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

AMarsAudioLog::AMarsAudioLog()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("Collision"));
	Collision->SetBoxExtent(FVector(40.0f, 40.0f, 60.0f));
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SetRootComponent(Collision);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Collision);
	Glow->SetRelativeLocation(FVector(0, 0, 40.0f));
	Glow->SetIntensityUnits(ELightUnits::Lumens);
	Glow->SetIntensity(250.0f);
	Glow->SetAttenuationRadius(300.0f);
	Glow->SetLightColor(FLinearColor(1.0f, 0.35f, 0.1f));
	Glow->SetCastShadows(false);
}

void AMarsAudioLog::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using S = EMarsPropShape;
	USceneComponent* R = GetRootComponent();
	const FLinearColor CaseOrange(0.95f, 0.42f, 0.08f);
	const FLinearColor Dark(0.07f, 0.07f, 0.08f);
	// Crash-hardened recorder on a short stake: orange shell, black end caps, reflective band, status LED.
	AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0, 0, -30), FVector(6, 6, 60), FRotator::ZeroRotator, FLinearColor(0.42f, 0.43f, 0.45f));
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0, 0, 20), FVector(46, 30, 34), FRotator(0, 0, 0), CaseOrange);
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0, 0, 20), FVector(48, 31, 6), FRotator::ZeroRotator, FLinearColor(0.85f, 0.85f, 0.8f), 0.4f);
	AMarsPropBuilder::AddPart(R, S::Box, FVector(-24, 0, 20), FVector(4, 32, 36), FRotator::ZeroRotator, Dark);
	AMarsPropBuilder::AddPart(R, S::Box, FVector(24, 0, 20), FVector(4, 32, 36), FRotator::ZeroRotator, Dark);
	AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0, 0, 50), FVector(2, 2, 26), FRotator::ZeroRotator, Dark);       // whip antenna
	Led = AMarsPropBuilder::AddPart(R, S::Sphere, FVector(16, 16, 38), FVector(5, 5, 5), FRotator::ZeroRotator, FLinearColor(1.0f, 0.2f, 0.05f), 12.0f);
}

void AMarsAudioLog::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Time += DeltaTime;
	const bool bOn = bPlayed ? FMath::Frac(Time * 0.5f) < 0.1f : FMath::Frac(Time * 1.4f) < 0.35f;
	if (UMaterialInstanceDynamic* MID = Led ? Cast<UMaterialInstanceDynamic>(Led->GetMaterial(0)) : nullptr)
	{
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), (bPlayed ? FLinearColor(0.2f, 1.0f, 0.3f) : FLinearColor(1.0f, 0.2f, 0.05f)) * (bOn ? 14.0f : 0.5f));
	}
	Glow->SetIntensity(bOn ? 300.0f : 40.0f);
	Glow->SetLightColor(bPlayed ? FLinearColor(0.2f, 1.0f, 0.3f) : FLinearColor(1.0f, 0.35f, 0.1f));
}

void AMarsAudioLog::Interact_Implementation(AMarsCharacter* C)
{
	UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	if (!Story || !C)
	{
		return;
	}
	Story->PlayAudioLog(Title, Speaker, Lines, VoicePitchHz, LogEvent);
	bPlayed = true;
}

FText AMarsAudioLog::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	return FText::FromString(FString::Printf(TEXT("[E] Play audio log - %s%s"), *Title, bPlayed ? TEXT(" (replay)") : TEXT("")));
}
