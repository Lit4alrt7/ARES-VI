#include "World/MarsBulkheadDoor.h"

#include "Audio/MarsAudioManager.h"
#include "Base/MarsBaseModule.h"
#include "Equipment/MarsImpactFX.h"
#include "Items/MarsInventoryComponent.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "World/MarsSolarStormManager.h"
#include "World/MarsStationSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

AMarsBulkheadDoor::AMarsBulkheadDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AMarsBulkheadDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Build();
}

void AMarsBulkheadDoor::Build()
{
	using S = EMarsPropShape;
	StatusLights.Reset();
	USceneComponent* Root = GetRootComponent();
	const float W = DoorSize.X, H = DoorSize.Y;
	const FLinearColor Gun(0.22f, 0.23f, 0.25f);
	const FLinearColor Dark(0.06f, 0.06f, 0.07f);
	const FLinearColor Steel(0.45f, 0.46f, 0.48f);
	const FLinearColor Yellow(0.92f, 0.74f, 0.1f);
	const FRotator R0 = FRotator::ZeroRotator;

	// Frame (the door plane is local YZ; X is the passage axis).
	AMarsPropBuilder::AddPart(Root, S::Box, FVector(0, -W * 0.5f - 8.0f, H * 0.5f), FVector(26.0f, 16.0f, H + 16.0f), R0, Gun, 0.0f, true);
	AMarsPropBuilder::AddPart(Root, S::Box, FVector(0, W * 0.5f + 8.0f, H * 0.5f), FVector(26.0f, 16.0f, H + 16.0f), R0, Gun, 0.0f, true);
	AMarsPropBuilder::AddPart(Root, S::Box, FVector(0, 0, H + 8.0f), FVector(26.0f, W + 32.0f, 16.0f), R0, Gun, 0.0f, true);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		// Hazard chevrons on the jambs + status light strips.
		AMarsPropBuilder::AddPart(Root, S::Box, FVector(Side * 13.5f, -W * 0.5f - 8.0f, H * 0.5f), FVector(1.0f, 12.0f, H), R0, AMarsPropBuilder::ScaleRGB(Yellow, 0.7f), 0.3f);
		AMarsPropBuilder::AddPart(Root, S::Box, FVector(Side * 13.5f, W * 0.5f + 8.0f, H * 0.5f), FVector(1.0f, 12.0f, H), R0, AMarsPropBuilder::ScaleRGB(Yellow, 0.7f), 0.3f);
		if (UStaticMeshComponent* L = AMarsPropBuilder::AddPart(Root, S::Box, FVector(Side * 13.8f, 0, H + 8.0f), FVector(1.0f, W * 0.6f, 4.0f), R0, Accent, 6.0f))
		{
			StatusLights.Add(L);
		}
		// Circuit panel beside the door (the repair point).
		AMarsPropBuilder::AddPart(Root, S::Box, FVector(Side * 15.0f, W * 0.5f + 30.0f, 120.0f), FVector(4.0f, 24.0f, 34.0f), R0, Dark, 0.0f);
		if (UStaticMeshComponent* L = AMarsPropBuilder::AddPart(Root, S::Box, FVector(Side * 17.2f, W * 0.5f + 30.0f, 128.0f), FVector(0.6f, 14.0f, 6.0f), R0, Accent, 5.0f))
		{
			StatusLights.Add(L);
		}
	}

	// Two leaves meeting in the middle, each on a pivot that slides sideways.
	LeafL = AMarsPropBuilder::AddPivot(Root, FVector::ZeroVector, R0, TEXT("LeafL"));
	LeafR = AMarsPropBuilder::AddPivot(Root, FVector::ZeroVector, R0, TEXT("LeafR"));
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		USceneComponent* Leaf = Side < 0 ? LeafL.Get() : LeafR.Get();
		if (!Leaf)
		{
			continue;
		}
		const float Y = Side * W * 0.25f;
		AMarsPropBuilder::AddPart(Leaf, S::Box, FVector(0, Y, H * 0.5f), FVector(10.0f, W * 0.5f, H), R0, Gun * 1.1f, 0.0f, true);
		for (int32 Face = -1; Face <= 1; Face += 2)
		{
			AMarsPropBuilder::AddPart(Leaf, S::Box, FVector(Face * 5.4f, Y, H * 0.62f), FVector(1.0f, W * 0.36f, H * 0.42f), R0, AMarsPropBuilder::ScaleRGB(Gun, 0.8f));    // recessed panel
			AMarsPropBuilder::AddPart(Leaf, S::Box, FVector(Face * 5.6f, Y, H * 0.75f), FVector(0.6f, W * 0.2f, 18.0f), R0, FLinearColor(0.2f, 0.45f, 0.55f, 0.5f), 0.4f); // port
			for (int32 k = 0; k < 4; ++k)
			{
				AMarsPropBuilder::AddPart(Leaf, S::Box, FVector(Face * 5.5f, Y, 12.0f + k * 9.0f), FVector(0.6f, W * 0.46f, 4.0f), FRotator(0, 0, 0), k % 2 ? Yellow * 0.8f : Dark); // kick stripes
			}
			AMarsPropBuilder::AddPart(Leaf, S::Box, FVector(Face * 5.6f, Side * 4.0f, H * 0.45f), FVector(1.0f, 4.0f, 40.0f), R0, Steel);   // handle groove
		}
	}
	SetStatusColor(Accent, 6.0f);
}

void AMarsBulkheadDoor::SetStatusColor(const FLinearColor& Color, float Emissive)
{
	for (UStaticMeshComponent* L : StatusLights)
	{
		if (UMaterialInstanceDynamic* MID = L ? Cast<UMaterialInstanceDynamic>(L->GetMaterial(0)) : nullptr)
		{
			MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Emissive);
		}
	}
}

void AMarsBulkheadDoor::Jam()
{
	if (!bJammed)
	{
		bJammed = true;
		RepairProgress = 0.0f;
		SetStatusColor(FLinearColor(1.0f, 0.08f, 0.05f), 8.0f);
	}
}

void AMarsBulkheadDoor::GhostOpen()
{
	if (!bJammed)
	{
		GhostTime = 3.5f;
	}
}

void AMarsBulkheadDoor::UpdateFaults(float DeltaTime)
{
	FaultTimer -= DeltaTime;
	if (FaultTimer > 0.0f || bJammed)
	{
		return;
	}
	FaultTimer = FMath::FRandRange(20.0f, 35.0f);
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();
	if (Env && Env->GetSolNumber() <= 1)
	{
		return; // the station is intact on Sol 1
	}
	const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>();
	const float Power = Station && Compartment ? Station->GetModulePowerAvailability(Compartment) : 1.0f;
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	float Chance = 0.0f;
	Chance += Power < 0.4f ? 0.3f : 0.0f;
	Chance += Storm && Storm->AreElectronicsFailing() ? 0.12f : 0.0f;
	Chance += Compartment && Compartment->HullIntegrity < 0.5f ? 0.1f : 0.0f;
	if (FMath::FRand() < Chance)
	{
		Jam();
	}
}

void AMarsBulkheadDoor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateFaults(DeltaTime);

	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	AMarsCharacter* Player = Cast<AMarsCharacter>(const_cast<APawn*>(Pawn));
	const float Dist = Pawn ? FVector::Dist2D(Pawn->GetActorLocation(), GetActorLocation()) : 1e9f;
	GhostTime = FMath::Max(GhostTime - DeltaTime, 0.0f);
	const bool bWantOpen = !bJammed && (Dist < 230.0f || GhostTime > 0.0f);

	if (bWantOpen != bWasOpening)
	{
		bWasOpening = bWantOpen;
		if (Player && Player->GetAudioManager() && Dist < 2500.0f)
		{
			Player->GetAudioManager()->PlayDoorSlide(GetActorLocation());
		}
		// A ghost-opened door slams: fast close, thump, a jolt through the deck.
		CloseSpeedBoost = (!bWantOpen && GhostTime <= 0.0f && Dist > 300.0f) ? 3.0f : 1.0f;
	}
	const float Before = Open01;
	Open01 = FMath::FInterpConstantTo(Open01, bWantOpen ? 1.0f : 0.0f, DeltaTime, (bWantOpen ? 1.6f : 1.3f) * (bWantOpen ? 1.0f : CloseSpeedBoost));
	if (Before > 0.0f && Open01 <= 0.0f && CloseSpeedBoost > 1.5f)
	{
		CloseSpeedBoost = 1.0f;
		if (Player)
		{
			if (UMarsAudioManager* Audio = Player->GetAudioManager())
			{
				Audio->PlayDoorSlam(GetActorLocation());
			}
			if (Dist < 1500.0f)
			{
				Player->AddCameraShake(0.6f * (1.0f - Dist / 1500.0f) + 0.15f);
			}
		}
	}
	const float Slide = DoorSize.X * 0.5f * FMath::SmoothStep(0.0f, 1.0f, Open01);
	if (LeafL) { LeafL->SetRelativeLocation(FVector(0, -Slide, 0)); }
	if (LeafR) { LeafR->SetRelativeLocation(FVector(0, Slide, 0)); }

	// Jammed: sparks and steam from the controller, red strobe.
	if (bJammed)
	{
		SparkTimer -= DeltaTime;
		if (SparkTimer <= 0.0f && Dist < 3000.0f)
		{
			SparkTimer = FMath::FRandRange(0.4f, 1.4f);
			const FVector Panel = GetActorTransform().TransformPosition(FVector(17.0f, DoorSize.X * 0.5f + 30.0f, 120.0f));
			AMarsImpactFX::Spawn(GetWorld(), Panel, GetActorForwardVector(), EMarsImpactType::Metal);
		}
		SetStatusColor(FLinearColor(1.0f, 0.08f, 0.05f), FMath::Frac(GetWorld()->GetTimeSeconds() * 2.0f) < 0.5f ? 9.0f : 1.0f);
	}
}

void AMarsBulkheadDoor::Interact_Implementation(AMarsCharacter* C)
{
	RepairProgress = 0.0f;
	if (C && bJammed)
	{
		C->ShowNotification(FText::FromString(TEXT("DOOR JAMMED / POWER FAULT - HOLD E AT THE CIRCUIT PANEL TO REWIRE")), 3.0f);
	}
}

void AMarsBulkheadDoor::InteractHold_Implementation(AMarsCharacter* C, float DeltaSeconds)
{
	if (!C || !bJammed)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHold > 0.25)
	{
		RepairProgress = 0.0f;
	}
	LastHold = Now;
	const bool bTool = C->GetInventory() && (C->GetInventory()->HasItem(EMarsItemType::WeldSealantGun) || C->GetInventory()->HasItem(EMarsItemType::TorqueWrench));
	const float Needed = bTool ? 3.0f : 9.0f; // no tools: crank the leaves apart by hand
	RepairProgress += DeltaSeconds;
	if (FMath::Fmod(RepairProgress, 0.5f) < DeltaSeconds && C->GetAudioManager())
	{
		C->GetAudioManager()->PlayRatchet();
	}
	if (RepairProgress >= Needed)
	{
		bJammed = false;
		RepairProgress = 0.0f;
		FaultTimer = 60.0f;
		SetStatusColor(Accent, 6.0f);
		C->ShowNotification(FText::FromString(bTool ? TEXT("CIRCUIT REWIRED - DOOR RESTORED") : TEXT("DOOR CRANKED OPEN BY HAND - CONTROLLER STILL FRAGILE")), 3.0f);
	}
}

FText AMarsBulkheadDoor::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	if (!bJammed)
	{
		return FText::GetEmpty();
	}
	const bool bTool = C && C->GetInventory() && (C->GetInventory()->HasItem(EMarsItemType::WeldSealantGun) || C->GetInventory()->HasItem(EMarsItemType::TorqueWrench));
	return FText::FromString(bTool ? FString::Printf(TEXT("JAMMED / POWER FAULT   [Hold E] Rewire circuit panel  %.0f%%"), RepairProgress / 3.0f * 100.0f)
		: FString::Printf(TEXT("JAMMED   [Hold E] Crank open by hand (no tools)  %.0f%%"), RepairProgress / 9.0f * 100.0f));
}
