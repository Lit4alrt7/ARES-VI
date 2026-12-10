#include "Props/MarsPropBuilder.h"

#if defined(_MSC_VER)
#pragma warning(disable : 4883) // BuildProp is one big data-driven switch; optimiser size limit is irrelevant here
#endif
#include "Math/RandomStream.h"

#include "Base/BioDomeModule.h"
#include "Props/MarsFlora.h"
#include "Player/PlayerBiometricsComponent.h"
#include "World/MarsStationSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

FLinearColor AMarsPropBuilder::BuildTint = FLinearColor(1.0f, 0.62f, 0.1f);
FVector AMarsPropBuilder::BuildExtent = FVector(400.0f, 100.0f, 250.0f);

namespace PropPalette
{
	const FLinearColor Hull(0.55f, 0.56f, 0.58f);
	const FLinearColor White(0.82f, 0.83f, 0.85f);
	const FLinearColor Dark(0.07f, 0.075f, 0.08f);
	const FLinearColor Polymer(0.11f, 0.12f, 0.11f);
	const FLinearColor Titanium(0.58f, 0.6f, 0.63f);
	const FLinearColor Steel(0.42f, 0.43f, 0.45f);
	const FLinearColor Orange(0.9f, 0.38f, 0.08f);
	const FLinearColor Yellow(0.92f, 0.74f, 0.1f);
	const FLinearColor Red(0.95f, 0.08f, 0.05f);
	const FLinearColor Green(0.2f, 1.0f, 0.35f);
	const FLinearColor Cyan(0.1f, 0.8f, 1.0f);
	const FLinearColor Amber(1.0f, 0.62f, 0.1f);
	const FLinearColor Blue(0.12f, 0.3f, 0.9f);
	const FLinearColor Purple(0.6f, 0.2f, 0.9f);
	const FLinearColor Gold(0.85f, 0.6f, 0.15f);
	const FLinearColor Olive(0.32f, 0.36f, 0.18f);
	const FLinearColor Regolith(0.62f, 0.3f, 0.15f);
	const FLinearColor ScreenGreen(0.05f, 0.35f, 0.15f);
}

namespace
{
	UStaticMesh* ShapeMesh(EMarsPropShape Shape)
	{
		static const TCHAR* Paths[] =
		{
			TEXT("/Engine/BasicShapes/Cube.Cube"),
			TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
			TEXT("/Engine/BasicShapes/Sphere.Sphere"),
			TEXT("/Engine/BasicShapes/Cone.Cone")
		};
		// Chamfered drop-in replacements built by the setup script (UMarsEditorScriptLibrary::BuildBevelShapes):
		// same size, pivot and UV layout, but every edge is bevelled so it catches a highlight like a machined
		// or moulded part instead of reading as a raw primitive. Engine shapes until those assets exist.
		static const TCHAR* Bevelled[] =
		{
			TEXT("/Game/MarsSurvival/Meshes/SM_BevelCube.SM_BevelCube"),
			TEXT("/Game/MarsSurvival/Meshes/SM_BevelCylinder.SM_BevelCylinder"),
			nullptr,
			nullptr
		};
		static TWeakObjectPtr<UStaticMesh> Found[UE_ARRAY_COUNT(Bevelled)];
		static bool bMissing[UE_ARRAY_COUNT(Bevelled)] = {};
		const int32 Index = FMath::Clamp(static_cast<int32>(Shape), 0, static_cast<int32>(UE_ARRAY_COUNT(Paths)) - 1);
		if (Bevelled[Index])
		{
			if (UStaticMesh* Cached = Found[Index].Get())
			{
				return Cached;
			}
			if (!bMissing[Index] || GIsEditor)
			{
				if (UStaticMesh* Bevel = LoadObject<UStaticMesh>(nullptr, Bevelled[Index], nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					Found[Index] = Bevel;
					return Bevel;
				}
				bMissing[Index] = true;
			}
		}
		return LoadObject<UStaticMesh>(nullptr, Paths[Index]);
	}

	UMaterialInterface* PropMaterial()
	{
		static TSoftObjectPtr<UMaterialInterface> Material(FSoftObjectPath(TEXT("/Game/MarsSurvival/Materials/M_PS1_Surface.M_PS1_Surface")));
		return Material.LoadSynchronous();
	}

	// Cylinder axis is Z: rotate pitch 90 so it runs along X.
	const FRotator AlongX(90.0f, 0.0f, 0.0f);
	const FRotator AlongY(0.0f, 0.0f, 90.0f);
}

AMarsPropBuilder::AMarsPropBuilder()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.04f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AMarsPropBuilder::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildTint = Tint;
	BuildExtent = Extent;
	BuildProp(GetRootComponent(), Kind, Scale, bCollision);
	BuildTint = FLinearColor(1.0f, 0.62f, 0.1f);
	BuildExtent = FVector(400.0f, 100.0f, 250.0f);
	if (bCollision && IsFloorFurniture(Kind))
	{
		AddContactShadow(GetRootComponent());
	}

	SpinParts.Reset();
	GlowParts.Reset();
	GlowBase.Reset();
	GlowMode.Reset();
	BreatheParts.Reset();
	BreatheBase.Reset();

	TArray<USceneComponent*> All;
	GetComponents<USceneComponent>(All);
	for (USceneComponent* C : All)
	{
		if (C->ComponentHasTag(TEXT("Spin")))
		{
			SpinParts.Add(C);
		}
		UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(C);
		if (!Mesh)
		{
			continue;
		}
		const bool bPulse = Mesh->ComponentHasTag(TEXT("Pulse"));
		const bool bBlink = Mesh->ComponentHasTag(TEXT("Blink"));
		if (bPulse || bBlink)
		{
			FLinearColor Base = FLinearColor::White;
			if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
			{
				MID->GetVectorParameterValue(FMaterialParameterInfo(TEXT("EmissiveColor")), Base);
			}
			GlowParts.Add(Mesh);
			GlowBase.Add(Base);
			GlowMode.Add(bBlink ? 1 : 0);
		}
		if (Mesh->ComponentHasTag(TEXT("Breathe")))
		{
			BreatheParts.Add(Mesh);
			BreatheBase.Add(Mesh->GetRelativeScale3D());
		}
	}
	SetActorTickEnabled(SpinParts.Num() + GlowParts.Num() + BreatheParts.Num() > 0);
}

USceneComponent* AMarsPropBuilder::AddPivot(USceneComponent* Parent, const FVector& Location, const FRotator& Rotation, FName Tag)
{
	AActor* Owner = Parent ? Parent->GetOwner() : nullptr;
	if (!Owner)
	{
		return nullptr;
	}
	USceneComponent* Pivot = NewObject<USceneComponent>(Owner, NAME_None, RF_Transactional);
	Pivot->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	Pivot->SetupAttachment(Parent);
	Pivot->SetRelativeLocationAndRotation(Location, Rotation);
	if (Tag != NAME_None)
	{
		Pivot->ComponentTags.Add(Tag);
	}
	Pivot->RegisterComponent();
	return Pivot;
}

void AMarsPropBuilder::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AnimTime += DeltaTime;

	for (USceneComponent* Spin : SpinParts)
	{
		if (Spin)
		{
			Spin->AddLocalRotation(FRotator(0.0f, 35.0f * DeltaTime, 0.0f));
		}
	}

	// Xenoflora react to radiation (dose rate at the player) and to darkness (Bio-Dome grow lights off).
	float RadFactor = 0.0f;
	float DarkFactor = 1.0f;
	if (const APawn* Player = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr)
	{
		if (const UPlayerBiometricsComponent* Bio = Player->FindComponentByClass<UPlayerBiometricsComponent>())
		{
			RadFactor = FMath::Clamp(Bio->CurrentDoseRateMsvPerHour / 0.4f, 0.0f, 1.0f);
		}
	}
	if (const UMarsStationSubsystem* Station = GetWorld()->GetSubsystem<UMarsStationSubsystem>())
	{
		if (const ABioDomeModule* Dome = Cast<ABioDomeModule>(Station->FindModuleByType(EMarsModuleType::AeroponicBioDome)))
		{
			DarkFactor = Dome->bGrowLightsOnline ? 1.0f : 1.8f;
		}
	}

	for (int32 i = 0; i < GlowParts.Num(); ++i)
	{
		UStaticMeshComponent* Part = GlowParts[i];
		UMaterialInstanceDynamic* MID = Part ? Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)) : nullptr;
		if (!MID)
		{
			continue;
		}
		float Factor;
		if (GlowMode[i] == 1)
		{
			// Server LEDs: pseudo-random data blinking.
			Factor = FMath::Frac(FMath::Sin((AnimTime * 7.0f + i * 1.37f)) * 43758.5f) > 0.45f ? 1.0f : 0.1f;
		}
		else
		{
			const float Wave = 0.55f + 0.45f * FMath::Sin(AnimTime * (1.3f + 2.5f * RadFactor) + i * 0.9f);
			Factor = Wave * (1.0f + 2.5f * RadFactor) * DarkFactor;
		}
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), GlowBase[i] * Factor);
	}

	for (int32 i = 0; i < BreatheParts.Num(); ++i)
	{
		if (BreatheParts[i])
		{
			BreatheParts[i]->SetRelativeScale3D(BreatheBase[i] * (1.0f + 0.07f * FMath::Sin(AnimTime * 0.9f + i)));
		}
	}
}

UStaticMeshComponent* AMarsPropBuilder::AddPart(USceneComponent* Parent, EMarsPropShape Shape, const FVector& Location, const FVector& Size,
	const FRotator& Rotation, const FLinearColor& Color, float Emissive, bool bCollision, FName Tag)
{
	AActor* Owner = Parent ? Parent->GetOwner() : nullptr;
	if (!Owner)
	{
		return nullptr;
	}

	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transactional);
	Part->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	Part->SetStaticMesh(ShapeMesh(Shape));
	Part->SetupAttachment(Parent);
	Part->SetRelativeLocationAndRotation(Location, Rotation);
	Part->SetRelativeScale3D(Size / 100.0f);
	Part->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	Part->SetCollisionProfileName(bCollision ? TEXT("BlockAll") : TEXT("NoCollision"));
	Part->SetCastShadow(bCollision);
	Part->SetCanEverAffectNavigation(bCollision);
	if (Tag != NAME_None)
	{
		Part->ComponentTags.Add(Tag);
	}

	// Alpha < 1 = translucent glass (frosted partitions, terrariums, spore pods).
	static TSoftObjectPtr<UMaterialInterface> GlassMaterial(FSoftObjectPath(TEXT("/Game/MarsSurvival/Materials/M_Glass.M_Glass")));
	UMaterialInterface* Glass = Color.A < 0.99f ? GlassMaterial.LoadSynchronous() : nullptr;
	if (Glass)
	{
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Glass, Part);
		MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(Color.R, Color.G, Color.B, 1.0f));
		MID->SetScalarParameterValue(TEXT("Opacity"), Color.A);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(Color.R, Color.G, Color.B, 1.0f) * Emissive);
		Part->SetMaterial(0, MID);
		Part->SetCastShadow(false);
	}
	else if (UMaterialInterface* Base = PropMaterial())
	{
		// Outer = the part, so the instance serialises with it.
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Part);
		MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Emissive);
		MID->SetScalarParameterValue(TEXT("PatternType"), 0.0f);
		MID->SetScalarParameterValue(TEXT("JitterAmount"), 0.0025f);
		ApplyAutoSurface(MID, Color, Emissive);
		Part->SetMaterial(0, MID);
	}

	Part->RegisterComponent();
	return Part;
}

UStaticMesh* AMarsPropBuilder::GetShapeMesh(EMarsPropShape Shape)
{
	return ShapeMesh(Shape);
}

bool AMarsPropBuilder::IsFloorFurniture(EMarsPropKind Kind)
{
	switch (Kind)
	{
	case EMarsPropKind::Terminal:
	case EMarsPropKind::PhotobioreactorRack:
	case EMarsPropKind::RtgCore:
	case EMarsPropKind::ScannerBed:
	case EMarsPropKind::Spectrometer:
	case EMarsPropKind::Microscope:
	case EMarsPropKind::ContainmentBox:
	case EMarsPropKind::SuitRack:
	case EMarsPropKind::WaterDispenser:
	case EMarsPropKind::FoodLocker:
	case EMarsPropKind::O2RefillRack:
	case EMarsPropKind::ScrubberUnit:
	case EMarsPropKind::ServerRack:
	case EMarsPropKind::Terrarium:
	case EMarsPropKind::WallLocker:
	case EMarsPropKind::MedCabinet:
	case EMarsPropKind::CargoRack:
	case EMarsPropKind::Bunk:
	case EMarsPropKind::HydroponicRack:
	case EMarsPropKind::SuitMannequin:
	case EMarsPropKind::CctvBank:
	case EMarsPropKind::RecConsole:
	case EMarsPropKind::ExerciseRig:
		return true;
	default:
		return false;
	}
}

void AMarsPropBuilder::AddContactShadow(USceneComponent* Parent, float MinHeight)
{
	AActor* Owner = Parent ? Parent->GetOwner() : nullptr;
	if (!Owner)
	{
		return;
	}
	const FBox Bounds = Owner->CalculateComponentsBoundingBoxInLocalSpace(true);
	if (!Bounds.IsValid)
	{
		return;
	}
	const FVector Size = Bounds.GetSize();
	if (Bounds.Min.Z < -6.0f || Bounds.Min.Z > 8.0f || Size.Z < MinHeight || Size.X < 20.0f || Size.Y < 20.0f || Size.X * Size.Y > 60000.0f)
	{
		return;
	}
	const FVector C = Bounds.GetCenter();
	AddPart(Parent, EMarsPropShape::Box, FVector(C.X, C.Y, 0.3f), FVector(Size.X + 6.0f, Size.Y + 6.0f, 0.3f), FRotator::ZeroRotator, FLinearColor(0.0f, 0.0f, 0.0f, 0.3f), 0.0f, false, TEXT("NoDetail"));
	AddPart(Parent, EMarsPropShape::Box, FVector(C.X, C.Y, 0.2f), FVector(Size.X + 28.0f, Size.Y + 28.0f, 0.3f), FRotator::ZeroRotator, FLinearColor(0.0f, 0.0f, 0.0f, 0.12f), 0.0f, false, TEXT("NoDetail"));
}

void AMarsPropBuilder::BeginPlay()
{
	Super::BeginPlay();
	GrowFlora(GetRootComponent(), Kind, Scale);
}

void AMarsPropBuilder::GrowFlora(USceneComponent* Parent, EMarsPropKind Kind, float S)
{
	if (!Parent || Kind != EMarsPropKind::HydroponicRack)
	{
		return;
	}
	const AActor* Owner = Parent->GetOwner();
	const FVector Loc = Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
	FMarsFloraBuilder Flora(Parent, static_cast<int32>(GetTypeHash(Loc) & 0x7fffffff));
	// Three tiers on the rafts: lettuce (and a little wheat) at the bottom, basil and dwarf tomatoes in the
	// middle, flowers on top - zinnias, marigolds and nasturtiums, edible and good for morale.
	const float L = 180.0f;
	for (int32 t = 0; t < 3; ++t)
	{
		const float Z = 30.0f + t * 60.0f + 5.5f;
		for (int32 i = 0; i < 6; ++i)
		{
			for (int32 j = 0; j < 2; ++j)
			{
				const FVector Base = FVector(-L * 0.5f + 18.0f + i * 29.0f, -14.0f + j * 28.0f, Z) * S;
				const EMarsFlora Crop = FMarsFloraBuilder::CropForTier(t, i * 2 + j);
				Flora.AddNetCup(Base, S);
				Flora.AddPlant(Crop, Base + FVector(0, 0, 1.2f * S), S * (Crop == EMarsFlora::Wheat ? 0.8f : 1.0f));
			}
		}
	}
	Flora.Commit();
}

UMaterialInterface* AMarsPropBuilder::GetSurfaceMaterial()
{
	return PropMaterial();
}

void AMarsPropBuilder::ApplyAutoSurface(UMaterialInstanceDynamic* MID, const FLinearColor& C, float Emissive)
{
	if (!MID || Emissive > 0.12f)
	{
		return; // lights, screens and LEDs keep their flat emissive look (a viewmodel's faint self-light does not count)
	}
	const float Max = FMath::Max3(C.R, C.G, C.B);
	const float Min = FMath::Min3(C.R, C.G, C.B);
	const float Lum = 0.2126f * C.R + 0.7152f * C.G + 0.0722f * C.B;
	const float Sat = Max > 0.001f ? (Max - Min) / Max : 0.0f;
	// No reflection captures in this renderer, so "metal" is sold with specular and grain, not high Metallic.
	if (Lum < 0.075f)
	{
		MID->SetScalarParameterValue(TEXT("PatternType"), 5.0f);    // rubber, gaskets, polymer
		MID->SetScalarParameterValue(TEXT("Roughness"), 0.93f);
		MID->SetScalarParameterValue(TEXT("Specular"), 0.12f);
	}
	else if (Sat < 0.14f && Lum < 0.55f)
	{
		MID->SetScalarParameterValue(TEXT("PatternType"), 4.0f);    // machined / brushed metal
		MID->SetScalarParameterValue(TEXT("Roughness"), 0.4f);
		MID->SetScalarParameterValue(TEXT("Metallic"), 0.15f);
		MID->SetScalarParameterValue(TEXT("Specular"), 0.55f);
	}
	else
	{
		MID->SetScalarParameterValue(TEXT("PatternType"), 3.0f);    // worn painted metal
		MID->SetScalarParameterValue(TEXT("Roughness"), 0.66f);
		MID->SetScalarParameterValue(TEXT("Specular"), 0.32f);
	}
}

void AMarsPropBuilder::AddHardSurfaceDetail(USceneComponent* Parent)
{
	AActor* Owner = Parent ? Parent->GetOwner() : nullptr;
	UMaterialInterface* Base = PropMaterial();
	UStaticMesh* Cube = ShapeMesh(EMarsPropShape::Box);
	UStaticMesh* Cylinder = ShapeMesh(EMarsPropShape::Cylinder);
	if (!Owner || !Base || !Cube || !Cylinder)
	{
		return;
	}

	constexpr int32 MaxBolts = 420;
	constexpr int32 MaxLines = 260;
	TArray<FTransform> Bolts;
	TArray<FTransform> Lines;
	for (USceneComponent* Child : Parent->GetAttachChildren())
	{
		const UStaticMeshComponent* Part = Cast<UStaticMeshComponent>(Child);
		if (!Part || Part->GetStaticMesh() != Cube || Part->ComponentHasTag(TEXT("NoDetail")))
		{
			continue;
		}
		const UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
		if (!MID || MID->Parent != Base)
		{
			continue; // glass and special materials
		}
		FLinearColor Glow = FLinearColor::Black;
		MID->GetVectorParameterValue(FMaterialParameterInfo(TEXT("EmissiveColor")), Glow);
		if (FMath::Max3(Glow.R, Glow.G, Glow.B) > 0.02f)
		{
			continue;
		}
		const FVector Size = Part->GetRelativeScale3D() * 100.0f;
		if (Size.GetMax() < 30.0f || Size.GetMin() < 1.5f)
		{
			continue;
		}
		const FTransform PartXf(Part->GetRelativeRotation(), Part->GetRelativeLocation());

		// Bolts: corners of every face (except the underside) whose two sides are >= 30 cm, plus every ~70 cm along long edges.
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			for (int32 Sign = -1; Sign <= 1; Sign += 2)
			{
				if (Axis == 2 && Sign < 0)
				{
					continue;
				}
				const int32 A = (Axis + 1) % 3;
				const int32 B = (Axis + 2) % 3;
				if (Size[A] < 30.0f || Size[B] < 30.0f)
				{
					continue;
				}
				const float HA = Size[A] * 0.5f - FMath::Min(6.0f, Size[A] * 0.15f);
				const float HB = Size[B] * 0.5f - FMath::Min(6.0f, Size[B] * 0.15f);
				FVector Normal = FVector::ZeroVector;
				Normal[Axis] = static_cast<float>(Sign);
				const FQuat BoltRot = FRotationMatrix::MakeFromZ(PartXf.GetRotation().RotateVector(Normal)).ToQuat();
				auto AddBolt = [&](float U, float V)
				{
					if (Bolts.Num() >= MaxBolts)
					{
						return;
					}
					FVector P = FVector::ZeroVector;
					P[Axis] = Sign * (Size[Axis] * 0.5f + 0.3f);
					P[A] = U;
					P[B] = V;
					Bolts.Add(FTransform(BoltRot, PartXf.TransformPosition(P), FVector(0.03f, 0.03f, 0.012f)));
				};
				for (int32 SA = -1; SA <= 1; SA += 2)
				{
					for (int32 SB = -1; SB <= 1; SB += 2)
					{
						AddBolt(SA * HA, SB * HB);
					}
				}
				const int32 NA = FMath::FloorToInt(Size[A] / 70.0f);
				for (int32 k = 1; k < NA; ++k)
				{
					const float U = -HA + 2.0f * HA * k / NA;
					AddBolt(U, -HB);
					AddBolt(U, HB);
				}
				const int32 NB = FMath::FloorToInt(Size[B] / 70.0f);
				for (int32 k = 1; k < NB; ++k)
				{
					const float V = -HB + 2.0f * HB * k / NB;
					AddBolt(-HA, V);
					AddBolt(HA, V);
				}
			}
		}

		// Gasket / chamfer lines on the edges of solid boxes (thin plates stay clean).
		if (Size.GetMin() >= 10.0f)
		{
			for (int32 E = 0; E < 3; ++E)
			{
				if (Size[E] < 30.0f)
				{
					continue;
				}
				const int32 O1 = (E + 1) % 3;
				const int32 O2 = (E + 2) % 3;
				for (int32 S1 = -1; S1 <= 1; S1 += 2)
				{
					for (int32 S2 = -1; S2 <= 1; S2 += 2)
					{
						if (Lines.Num() >= MaxLines)
						{
							break;
						}
						FVector P = FVector::ZeroVector;
						P[O1] = S1 * Size[O1] * 0.5f;
						P[O2] = S2 * Size[O2] * 0.5f;
						FVector Scale(0.011f, 0.011f, 0.011f);
						Scale[E] = Size[E] * 0.985f / 100.0f;
						Lines.Add(FTransform(PartXf.GetRotation(), PartXf.TransformPosition(P), Scale));
					}
				}
			}
		}
	}

	auto MakeLayer = [&](UStaticMesh* Mesh, const TArray<FTransform>& Instances, const FLinearColor& Color, float Roughness, float Specular)
	{
		if (Instances.Num() == 0)
		{
			return;
		}
		UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(Owner, NAME_None, RF_Transactional);
		ISM->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		ISM->SetStaticMesh(Mesh);
		ISM->SetupAttachment(Parent);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetCollisionProfileName(TEXT("NoCollision"));
		ISM->SetCastShadow(false);
		ISM->SetCanEverAffectNavigation(false);
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, ISM);
		MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
		MID->SetScalarParameterValue(TEXT("PatternType"), 0.0f);
		MID->SetScalarParameterValue(TEXT("JitterAmount"), 0.0025f);
		MID->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		MID->SetScalarParameterValue(TEXT("Specular"), Specular);
		ISM->SetMaterial(0, MID);
		ISM->ComponentTags.Add(TEXT("NoDetail"));
		ISM->RegisterComponent();
		ISM->AddInstances(Instances, false);
	};
	MakeLayer(Cylinder, Bolts, FLinearColor(0.2f, 0.205f, 0.215f), 0.35f, 0.6f);    // socket-head bolts
	MakeLayer(Cube, Lines, FLinearColor(0.028f, 0.028f, 0.032f), 0.9f, 0.1f);       // gaskets / chamfer shadow
}

EMarsPropKind AMarsPropBuilder::GetPropForItem(EMarsItemType ItemType)
{
	switch (ItemType)
	{
	case EMarsItemType::Glock18:                return EMarsPropKind::GlockModel;
	case EMarsItemType::WeldSealantGun:         return EMarsPropKind::WeldGun;
	case EMarsItemType::TorqueWrench:           return EMarsPropKind::TorqueWrench;
	case EMarsItemType::RadiationDosimeter:     return EMarsPropKind::Dosimeter;
	case EMarsItemType::Ammo9mm:                return EMarsPropKind::AmmoBox;
	case EMarsItemType::SealantCartridge:       return EMarsPropKind::SealantCartridge;
	case EMarsItemType::O2Canister:             return EMarsPropKind::O2Canister;
	case EMarsItemType::MethyleneBlueCartridge: return EMarsPropKind::SyringeMethyleneBlue;
	case EMarsItemType::IodinePills:            return EMarsPropKind::KIBlister;
	case EMarsItemType::RegolithSample:         return EMarsPropKind::SampleContainer;
	case EMarsItemType::RockSample:             return EMarsPropKind::RockSample;
	case EMarsItemType::QuantumTransistor:      return EMarsPropKind::QuantumTransistor;
	case EMarsItemType::SpareParts:             return EMarsPropKind::SpareParts;
	case EMarsItemType::SurfaceBeacon:          return EMarsPropKind::BeaconKit;
	case EMarsItemType::WaterPouch:             return EMarsPropKind::WaterPouch;
	case EMarsItemType::FoodRation:             return EMarsPropKind::FoodRation;
	case EMarsItemType::ChlorellaPaste:         return EMarsPropKind::ChlorellaTube;
	case EMarsItemType::NeuroAntitoxin:         return EMarsPropKind::SyringeAntitoxin;
	case EMarsItemType::Amifostine:             return EMarsPropKind::AutoInjectorAmifostine;
	case EMarsItemType::BioAgentCulture:        return EMarsPropKind::BioCulture;
	case EMarsItemType::IceCoreSample:
	case EMarsItemType::DeepCoreSample:         return EMarsPropKind::SampleContainer;
	case EMarsItemType::AntiParasiticSerum:     return EMarsPropKind::SyringeAntitoxin;
	default:                                    return EMarsPropKind::Crate;
	}
}

TArray<UStaticMeshComponent*> AMarsPropBuilder::BuildProp(USceneComponent* Parent, EMarsPropKind Kind, float S, bool bCol, float SelfIllumination)
{
	TArray<UStaticMeshComponent*> Parts = BuildPropParts(Parent, Kind, S, bCol, SelfIllumination);
	// World props get bolts and gaskets; hand-held viewmodels / inspection models (self-lit) stay clean.
	if (SelfIllumination <= 0.0f && S >= 0.5f && Parts.Num() > 0)
	{
		AddHardSurfaceDetail(Parent);
	}
	return Parts;
}

TArray<UStaticMeshComponent*> AMarsPropBuilder::BuildPropParts(USceneComponent* Parent, EMarsPropKind Kind, float S, bool bCol, float SelfIllumination)
{
	using namespace PropPalette;
	TArray<UStaticMeshComponent*> Parts;
	if (!Parent || Kind == EMarsPropKind::None)
	{
		return Parts;
	}

	auto P = [&](EMarsPropShape Shape, FVector Loc, FVector Size, FRotator Rot, FLinearColor Color, float Emissive = 0.0f, FName Tag = NAME_None)
	{
		// Viewmodels get a little self-illumination so they read in dark modules (PS1 games did the same).
		if (UStaticMeshComponent* Part = AddPart(Parent, Shape, Loc * S, Size * S, Rot, Color, FMath::Max(Emissive, SelfIllumination), bCol, Tag))
		{
			Parts.Add(Part);
		}
	};
	constexpr EMarsPropShape Box = EMarsPropShape::Box;
	constexpr EMarsPropShape Cyl = EMarsPropShape::Cylinder;
	constexpr EMarsPropShape Sph = EMarsPropShape::Sphere;
	constexpr EMarsPropShape Cone = EMarsPropShape::Cone;
	const FRotator R0 = FRotator::ZeroRotator;

	switch (Kind)
	{
	// ------------------------------------------------------------------ hand-held
	case EMarsPropKind::GlockModel:
	{
		// 2087 NASA-modified Glock-18C: chamfered titanium slide with lightening cuts and comp ports, polymer
		// frame with stippled grip panels, extended 33-round magazine, enclosed holo sight, laser module.
		// Restrained finish: nitride-black slide over a dark polymer frame; colour is reserved for the few things
		// that are coloured on a real duty pistol (brass barrel hood, orange index marks, tritium dots).
		const FLinearColor Brass(0.78f, 0.6f, 0.28f);
		const FLinearColor Gunmetal(0.22f, 0.23f, 0.25f);
		const FLinearColor Tritium(0.3f, 1.0f, 0.45f);
		const FLinearColor Nitride(0.17f, 0.175f, 0.185f);
		const FLinearColor TritiumStrip(0.12f, 0.45f, 0.4f);
		// --- Frame
		P(Box, FVector(2.0f, 0, 0.3f), FVector(17, 3.0f, 2.4f), R0, Polymer);
		P(Box, FVector(8.6f, 0, -1.3f), FVector(5.2f, 2.6f, 1.3f), R0, Polymer);                    // dust cover
		for (int32 i = 0; i < 3; ++i)
		{
			P(Box, FVector(7.4f + i * 1.3f, 0, -2.0f), FVector(0.5f, 2.7f, 0.3f), R0, Dark);           // accessory rail slots
		}
		P(Box, FVector(0.8f, 0, -3.9f), FVector(5.8f, 0.9f, 0.6f), R0, Polymer);                    // trigger guard
		P(Box, FVector(3.6f, 0, -2.9f), FVector(0.6f, 0.9f, 2.2f), FRotator(-8, 0, 0), Polymer);
		P(Box, FVector(0.5f, 0, -2.5f), FVector(0.55f, 0.55f, 2.0f), FRotator(-12, 0, 0), Gunmetal); // trigger
		P(Box, FVector(0.65f, 0, -2.4f), FVector(0.2f, 0.3f, 1.2f), FRotator(-12, 0, 0), Orange);    // trigger safety
		P(Box, FVector(-4.6f, 0, -6.0f), FVector(3.6f, 3.0f, 10.5f), FRotator(-18, 0, 0), Polymer);  // grip
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(Box, FVector(-4.7f, Side * 1.55f, -6.2f), FVector(2.6f, 0.12f, 7.6f), FRotator(-18, 0, 0), Dark);     // stippling panel
			P(Box, FVector(2.6f, Side * 1.56f, 0.5f), FVector(9.5f, 0.12f, 0.25f), R0, TritiumStrip, 0.6f);          // tritium index strip (faint)
			P(Box, FVector(-1.2f, Side * 1.52f, -0.6f), FVector(0.7f, 0.15f, 0.7f), R0, Gunmetal);                   // mag release / pins
			P(Box, FVector(5.0f, Side * 1.52f, -0.2f), FVector(0.5f, 0.15f, 0.5f), R0, Gunmetal);
		}
		P(Box, FVector(-6.9f, 0, 0.6f), FVector(2.6f, 2.6f, 1.0f), FRotator(12, 0, 0), Polymer);    // beavertail
		P(Box, FVector(-1.6f, 1.6f, 1.1f), FVector(1.1f, 0.4f, 0.6f), R0, Orange);                  // fire selector (orange = auto)
		// --- Extended magazine
		P(Box, FVector(-7.4f, 0, -13.4f), FVector(3.0f, 2.5f, 6.2f), FRotator(-18, 0, 0), Gunmetal);
		P(Box, FVector(-8.4f, 0, -16.6f), FVector(3.7f, 2.9f, 1.2f), FRotator(-18, 0, 0), Orange);   // baseplate
		P(Box, FVector(-7.3f, 1.27f, -13.2f), FVector(0.4f, 0.1f, 4.4f), FRotator(-18, 0, 0), TritiumStrip, 0.5f); // witness window
		// --- Slide (tagged: recoils)
		P(Box, FVector(2.5f, 0, 2.7f), FVector(19, 2.7f, 2.3f), R0, Nitride, 0.0f, TEXT("Slide"));
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(Box, FVector(2.5f, Side * 1.05f, 3.85f), FVector(19, 0.9f, 0.9f), FRotator(0, 0, 45), Nitride, 0.0f, TEXT("Slide")); // top chamfer
			for (int32 i = 0; i < 5; ++i)
			{
				P(Box, FVector(-5.8f + i * 0.75f, Side * 1.37f, 2.6f), FVector(0.3f, 0.1f, 1.9f), R0, Dark, 0.0f, TEXT("Slide")); // rear serrations
			}
			for (int32 i = 0; i < 3; ++i)
			{
				P(Box, FVector(9.6f + i * 0.75f, Side * 1.37f, 2.6f), FVector(0.3f, 0.1f, 1.9f), R0, Dark, 0.0f, TEXT("Slide")); // front serrations
			}
			P(Box, FVector(-3.0f, Side * 1.37f, 2.0f), FVector(4.0f, 0.1f, 0.18f), R0, Orange, 0.0f, TEXT("Slide"));   // painted index line
		}
		for (int32 i = 0; i < 3; ++i)
		{
			P(Box, FVector(5.4f + i * 1.6f, 0, 3.9f), FVector(1.0f, 1.2f, 0.25f), R0, Dark, 0.0f, TEXT("Slide"));  // lightening cuts
		}
		P(Box, FVector(1.2f, 1.36f, 3.0f), FVector(3.6f, 0.12f, 1.2f), R0, Dark, 0.0f, TEXT("Slide"));    // ejection port
		P(Box, FVector(1.2f, 0, 3.55f), FVector(3.4f, 1.3f, 0.5f), R0, Brass, 0.0f, TEXT("Slide"));       // barrel hood
		P(Box, FVector(12.8f, 0, 2.7f), FVector(2.4f, 2.7f, 2.3f), R0, Gunmetal, 0.0f, TEXT("Slide"));    // compensator
		P(Box, FVector(12.4f, 0, 3.9f), FVector(0.5f, 1.0f, 0.2f), R0, Orange, 0.9f, TEXT("Slide"));      // comp ports (residual heat)
		P(Box, FVector(13.3f, 0, 3.9f), FVector(0.5f, 1.0f, 0.2f), R0, Orange, 0.9f, TEXT("Slide"));
		P(Cyl, FVector(14.05f, 0, 2.4f), FVector(1.1f, 1.1f, 0.4f), AlongX, Dark, 0.0f, TEXT("Slide"));   // crown
		P(Cyl, FVector(11.0f, 0, 1.15f), FVector(0.6f, 0.6f, 1.6f), AlongX, Steel);                       // guide rod
		// --- Sights
		P(Box, FVector(-6.3f, 0, 4.2f), FVector(0.8f, 2.2f, 0.9f), R0, Dark, 0.0f, TEXT("Slide"));
		P(Sph, FVector(-5.85f, 0.6f, 4.35f), FVector(0.25f, 0.25f, 0.25f), R0, Tritium, 4.0f, TEXT("Slide"));
		P(Sph, FVector(-5.85f, -0.6f, 4.35f), FVector(0.25f, 0.25f, 0.25f), R0, Tritium, 4.0f, TEXT("Slide"));
		P(Box, FVector(11.0f, 0, 4.15f), FVector(0.6f, 0.5f, 0.9f), R0, Dark, 0.0f, TEXT("Slide"));
		P(Sph, FVector(10.75f, 0, 4.35f), FVector(0.25f, 0.25f, 0.25f), R0, Tritium, 4.0f, TEXT("Slide"));
		// Enclosed holo reflex sight on the frame-mounted bridge.
		P(Box, FVector(-1.0f, 0, 4.25f), FVector(4.6f, 2.3f, 0.6f), R0, Gunmetal, 0.0f, TEXT("Slide"));
		P(Box, FVector(0.6f, 1.0f, 5.6f), FVector(0.7f, 0.3f, 2.4f), R0, Dark, 0.0f, TEXT("Slide"));
		P(Box, FVector(0.6f, -1.0f, 5.6f), FVector(0.7f, 0.3f, 2.4f), R0, Dark, 0.0f, TEXT("Slide"));
		P(Box, FVector(0.6f, 0, 6.9f), FVector(0.7f, 2.3f, 0.3f), R0, Dark, 0.0f, TEXT("Slide"));
		P(Box, FVector(0.65f, 0, 5.6f), FVector(0.08f, 1.7f, 2.2f), R0, FLinearColor(0.1f, 0.8f, 1.0f, 0.35f), 0.6f, TEXT("Slide")); // glass
		P(Sph, FVector(0.7f, 0, 5.7f), FVector(0.22f, 0.22f, 0.22f), R0, Amber, 6.0f, TEXT("Slide"));     // reticle
		P(Box, FVector(-2.6f, 1.2f, 4.35f), FVector(1.2f, 0.1f, 0.4f), R0, Green, 1.5f, TEXT("Slide"));    // sight battery LED
		// --- Laser / light module with its armoured cable
		P(Box, FVector(8.2f, 0, -1.7f), FVector(4.4f, 2.4f, 1.8f), R0, Dark);
		P(Box, FVector(8.2f, 0, -0.75f), FVector(4.0f, 1.6f, 0.3f), R0, Gunmetal);
		P(Cyl, FVector(10.45f, 0.45f, -1.7f), FVector(0.7f, 0.7f, 0.3f), AlongX, Red, 3.0f);
		P(Cyl, FVector(10.45f, -0.5f, -1.7f), FVector(0.9f, 0.9f, 0.3f), AlongX, FLinearColor::White, 0.8f);
		P(Box, FVector(3.0f, 1.45f, -2.3f), FVector(8.0f, 0.35f, 0.35f), FRotator(4, 0, 0), Orange);    // cable
		// --- Rear ammo display (the TextRender counter sits in front of it)
		P(Box, FVector(-7.25f, 0, 2.6f), FVector(0.3f, 2.0f, 1.3f), R0, ScreenGreen, 0.6f);
		break;
	}

	case EMarsPropKind::TorqueWrench:
		P(Cyl, FVector(0, 0, 0), FVector(2.5f, 2.5f, 32), AlongX, Steel);
		P(Cyl, FVector(-10, 0, 0), FVector(3.3f, 3.3f, 12), AlongX, Orange);
		P(Box, FVector(17, 0, 0), FVector(6, 5, 3), R0, Titanium);
		P(Cyl, FVector(18, 0, 0), FVector(4, 4, 3.6f), R0, Dark);
		P(Box, FVector(2, 0, 1.4f), FVector(4, 1.6f, 0.4f), R0, Green, 2.0f);
		break;

	case EMarsPropKind::WeldGun:
		P(Box, FVector(0, 0, 0), FVector(20, 6, 9), R0, Hull);
		P(Box, FVector(-4, 0, -8), FVector(5, 5, 10), FRotator(15, 0, 0), Dark);
		P(Cyl, FVector(14, 0, 1), FVector(2.5f, 2.5f, 10), AlongX, Steel);
		P(Cyl, FVector(2, 0, 7), FVector(5, 5, 10), R0, Yellow);
		P(Sph, FVector(19.5f, 0, 1), FVector(1.6f, 1.6f, 1.6f), R0, Cyan, 10.0f);
		P(Box, FVector(-3, 3.1f, 1), FVector(6, 0.2f, 3), R0, Amber, 2.0f);
		break;

	case EMarsPropKind::Dosimeter:
		P(Box, FVector(0, 0, 0), FVector(3, 7, 12), R0, Yellow);
		P(Box, FVector(1.6f, 0, 2), FVector(0.3f, 5, 4), R0, ScreenGreen, 1.2f);
		P(Box, FVector(1.8f, 0.6f, 2), FVector(0.2f, 0.3f, 3.2f), FRotator(0, 0, 25), FLinearColor::White, 4.0f, TEXT("Needle"));
		P(Sph, FVector(1.6f, 2.6f, 5), FVector(1, 1, 1), R0, Red, 8.0f, TEXT("Led"));
		P(Cyl, FVector(0, 2.6f, 9), FVector(0.6f, 0.6f, 6), R0, Dark);
		P(Box, FVector(1.6f, -1.5f, -3.5f), FVector(0.4f, 2, 2), R0, Dark);
		break;

	case EMarsPropKind::QuantumTransistor:
		P(Box, FVector(0, 0, 0), FVector(8, 8, 1.5f), R0, Gold, 0.3f);
		P(Box, FVector(0, 0, 1.3f), FVector(6, 6, 1.2f), R0, White);
		for (int32 i = -1; i <= 1; ++i)
		{
			P(Cyl, FVector(0, i * 2.0f, 3.8f), FVector(1.5f, 1.5f, 4), R0, Cyan, 6.0f);
		}
		break;

	case EMarsPropKind::SyringeMethyleneBlue:
	case EMarsPropKind::SyringeAntitoxin:
	{
		const FLinearColor Liquid = Kind == EMarsPropKind::SyringeMethyleneBlue ? Cyan : Amber;
		P(Cyl, FVector(0, 0, 0), FVector(1.6f, 1.6f, 9), AlongX, Liquid, 1.5f);
		P(Cyl, FVector(-6.5f, 0, 0), FVector(1, 1, 4), AlongX, White);
		P(Box, FVector(-4.6f, 0, 0), FVector(0.4f, 3.5f, 1.2f), R0, White);
		P(Cyl, FVector(6, 0, 0), FVector(0.25f, 0.25f, 3), AlongX, Steel);
		P(Cyl, FVector(5, 0, 0), FVector(0.9f, 0.9f, 1.2f), AlongX, Orange);
		break;
	}

	case EMarsPropKind::AutoInjectorAmifostine:
		P(Cyl, FVector(0, 0, 0), FVector(2.2f, 2.2f, 14), AlongX, Purple, 0.6f);
		P(Cyl, FVector(7.5f, 0, 0), FVector(2, 2, 1.5f), AlongX, Orange, 1.5f);
		P(Box, FVector(0, 1.15f, 0), FVector(6, 0.1f, 1.2f), R0, White);
		break;

	case EMarsPropKind::KIBlister:
		P(Box, FVector(0, 0, 0), FVector(8, 5, 0.4f), R0, Titanium);
		for (int32 x = -1; x <= 1; ++x)
		{
			for (int32 y = 0; y <= 1; ++y)
			{
				P(Sph, FVector(x * 2.4f, -1.2f + y * 2.4f, 0.4f), FVector(1.2f, 1.2f, 0.8f), R0, White, 0.4f);
			}
		}
		break;

	case EMarsPropKind::O2Canister:
		P(Cyl, FVector(0, 0, 0), FVector(10, 10, 36), R0, White);
		P(Cyl, FVector(0, 0, 8), FVector(10.4f, 10.4f, 4), R0, Green, 0.8f);
		P(Cyl, FVector(0, 0, 20), FVector(4, 4, 5), R0, Steel);
		P(Box, FVector(0, 0, 24), FVector(8, 1.2f, 1.2f), R0, Dark);
		break;

	case EMarsPropKind::SampleContainer:
		P(Cyl, FVector(0, 0, 0), FVector(6, 6, 10), R0, FLinearColor(0.7f, 0.75f, 0.8f), 0.1f);
		P(Cyl, FVector(0, 0, -1), FVector(5, 5, 6), R0, Regolith);
		P(Cyl, FVector(0, 0, 5.8f), FVector(6.4f, 6.4f, 1.6f), R0, Red);
		break;

	case EMarsPropKind::RockSample:
		P(Box, FVector(0, 0, 0), FVector(10, 8, 7), FRotator(12, 30, 8), FLinearColor(0.35f, 0.17f, 0.11f));
		P(Box, FVector(3, -2, 2), FVector(6, 5, 5), FRotator(-20, 70, 15), FLinearColor(0.28f, 0.14f, 0.1f));
		break;

	case EMarsPropKind::BioCulture:
		P(Cyl, FVector(0, 0, 0), FVector(9, 9, 1.5f), R0, FLinearColor(0.7f, 0.8f, 0.8f), 0.1f);
		P(Cyl, FVector(0, 0, 0.3f), FVector(8, 8, 0.8f), R0, Green, 2.5f);
		P(Box, FVector(0, 4.6f, 0), FVector(3, 0.2f, 1.2f), R0, Orange, 1.0f);
		break;

	case EMarsPropKind::WaterPouch:
		P(Box, FVector(0, 0, 0), FVector(4, 10, 14), R0, FLinearColor(0.4f, 0.65f, 0.95f), 0.3f);
		P(Cyl, FVector(0, 3, 9), FVector(0.8f, 0.8f, 5), R0, White);
		break;

	case EMarsPropKind::FoodRation:
		P(Box, FVector(0, 0, 0), FVector(14, 7, 4), R0, Olive);
		P(Box, FVector(0, 0, 2.05f), FVector(10, 5, 0.1f), R0, White);
		break;

	case EMarsPropKind::ChlorellaTube:
		P(Cyl, FVector(0, 0, 0), FVector(3, 3, 12), AlongX, FLinearColor(0.1f, 0.5f, 0.15f), 0.5f);
		P(Cyl, FVector(6.5f, 0, 0), FVector(1.5f, 1.5f, 1.5f), AlongX, White);
		break;

	case EMarsPropKind::SpareParts:
		P(Box, FVector(0, 0, 0), FVector(20, 15, 10), R0, Hull);
		P(Box, FVector(2, 0, 5.5f), FVector(10, 8, 1), R0, FLinearColor(0.1f, 0.5f, 0.2f));
		P(Cyl, FVector(-5, 3, 6), FVector(3, 3, 2), R0, Gold);
		break;

	case EMarsPropKind::BeaconKit:
		P(Cyl, FVector(0, 0, 0), FVector(6, 6, 30), R0, Orange);
		P(Sph, FVector(0, 0, 17), FVector(5, 5, 5), R0, Amber, 6.0f);
		break;

	case EMarsPropKind::AmmoBox:
		P(Box, FVector(0, 0, 0), FVector(6, 3, 8), R0, FLinearColor(0.75f, 0.55f, 0.2f));
		P(Box, FVector(0, 0, 4.2f), FVector(5, 2.5f, 0.5f), R0, Dark);
		break;

	case EMarsPropKind::SealantCartridge:
		P(Cyl, FVector(0, 0, 0), FVector(5, 5, 18), R0, Yellow);
		P(Cone, FVector(0, 0, 11), FVector(3, 3, 4), R0, White);
		break;

	// ------------------------------------------------------------------ furniture
	case EMarsPropKind::Terminal:
	{
		// Standing operator console: framed cabinet on a recessed plinth, louvred intake, sloped keyboard deck with
		// a rubber palm rest, and a hooded monitor on a neck. The screen plane is unchanged (stations print their
		// text at about (18, 0, 131) on it).
		const FLinearColor TermTrim(Hull.R * 0.74f, Hull.G * 0.74f, Hull.B * 0.76f);
		const FLinearColor TermDoor(FMath::Min(Hull.R * 1.08f, 1.0f), FMath::Min(Hull.G * 1.08f, 1.0f), FMath::Min(Hull.B * 1.08f, 1.0f));
		const FLinearColor TermBezel(0.11f, 0.115f, 0.125f);
		const FLinearColor TermKey(0.3f, 0.31f, 0.33f);
		const FLinearColor TermKnob(0.22f, 0.23f, 0.25f);
		const FRotator TermTilt(18, 0, 0);
		const FRotator TermDeck(-6, 0, 0);
		// Cabinet: kick plinth set back, body, full-height side cheeks that frame it, a slightly proud door.
		P(Box, FVector(-2, 0, 4), FVector(34, 54, 8), R0, Dark);
		P(Box, FVector(0, 0, 52), FVector(40, 58, 88), R0, Hull);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(1, Side * 30.5f, 50), FVector(44, 3, 100), R0, TermTrim);
		}
		P(Box, FVector(20.6f, 0, 54), FVector(1.2f, 50, 66), R0, TermDoor);
		P(Cyl, FVector(22.4f, 19.0f, 62), FVector(1.3f, 1.3f, 12), R0, Steel);                     // door pull
		for (const float Z : { 56.5f, 67.5f })
		{
			P(Box, FVector(21.6f, 19.0f, Z), FVector(1.6f, 1.6f, 1.2f), R0, Steel);                  // pull standoffs
		}
		P(Box, FVector(21.3f, -12, 80), FVector(0.3f, 16, 5.5f), R0, FLinearColor(0.84f, 0.84f, 0.8f)); // data plate
		P(Box, FVector(21.5f, -13, 80.8f), FVector(0.1f, 11, 0.8f), R0, Dark);
		P(Box, FVector(21.5f, -15, 78.9f), FVector(0.1f, 7, 0.6f), R0, Dark);
		// Louvred cooling intake under the door.
		P(Box, FVector(20.9f, 0, 26), FVector(0.6f, 38, 17), R0, Dark);
		for (int32 i = 0; i < 5; ++i)
		{
			P(Box, FVector(21.4f, 0, 19.5f + i * 3.3f), FVector(0.9f, 36, 1.3f), FRotator(-35, 0, 0), TermTrim);
		}
		// Status LEDs along the top of the door: two green, one amber, one dark.
		const FLinearColor LedCol[4] = { Green, Green, Amber, Dark };
		for (int32 i = 0; i < 4; ++i)
		{
			P(Box, FVector(20.2f, 14.0f + i * 2.6f, 89.5f), FVector(0.4f, 1.4f, 0.8f), R0, LedCol[i], i < 3 ? 1.6f : 0.0f);   // on the cabinet face
		}
		// Sloped keyboard deck with a rubber palm rest, keys and a rotary encoder.
		P(Box, FVector(23, 0, 98), FVector(32, 60, 4), TermDeck, Dark);
		P(Cyl, FVector(38.5f, 0, 96.4f), FVector(4.2f, 4.2f, 58), AlongY, FLinearColor(0.045f, 0.045f, 0.05f));
		P(Box, FVector(25, -5, 100.6f), FVector(15, 38, 1.2f), TermDeck, Polymer);
		for (int32 Row = 0; Row < 3; ++Row)
		{
			for (int32 Col = 0; Col < 9; ++Col)
			{
				const float X = 20.5f + Row * 4.4f;
				const bool bStop = Row == 2 && Col == 8;
				P(Box, FVector(X, -21.0f + Col * 4.0f, 101.9f - (X - 25.0f) * 0.105f), FVector(3.3f, 3.3f, 1.0f), TermDeck, bStop ? Red : TermKey);
			}
		}
		P(Cyl, FVector(26, 20, 101.6f), FVector(4.6f, 4.6f, 2.4f), TermDeck, TermKnob);
		P(Box, FVector(27.6f, 20, 102.9f), FVector(1.4f, 0.5f, 0.3f), TermDeck, Orange);               // knob index mark
		// Monitor: neck, shell, bezel frame, sun hood; the glass is a little dimmer than it was.
		P(Box, FVector(4, 0, 104), FVector(10, 18, 16), R0, TermTrim);
		P(Box, FVector(10, 0, 128), FVector(6, 66, 44), TermTilt, Dark);
		P(Box, FVector(13.5f, 0, 129), FVector(1, 58, 36), TermTilt, ScreenGreen, 0.32f);
		const FVector ScrC(13.5f, 0.0f, 129.0f);
		const FVector ScrN(FMath::Cos(FMath::DegreesToRadians(18.0f)), 0.0f, FMath::Sin(FMath::DegreesToRadians(18.0f)));
		const FVector ScrU(-ScrN.Z, 0.0f, ScrN.X);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, ScrC + ScrU * (Side * 19.5f) + ScrN * 0.25f, FVector(1.5f, 64, 3), TermTilt, TermBezel);    // bezel top / bottom
			P(Box, ScrC + FVector(0, Side * 30.5f, 0) + ScrN * 0.25f, FVector(1.5f, 3, 38), TermTilt, TermBezel); // bezel sides
			P(Box, ScrC + FVector(0, Side * 33.2f, 0) + ScrU * 11.0f + ScrN * 3.5f, FVector(8, 1.4f, 22), TermTilt, Dark); // hood cheeks
		}
		P(Box, ScrC + ScrU * 22.0f + ScrN * 4.5f, FVector(11, 67.8f, 1.4f), TermTilt, Dark);           // sun hood
		P(Box, ScrC - ScrU * 18.6f + ScrN * 1.1f + FVector(0, 24, 0), FVector(0.3f, 4, 0.9f), TermTilt, Green, 1.2f); // power LED
		// Back: service panel and a cable gland.
		P(Box, FVector(-20.6f, 0, 50), FVector(1.2f, 46, 64), R0, TermTrim);
		P(Cyl, FVector(-21.5f, -12, 14), FVector(5, 5, 4), AlongX, Dark);
		break;
	}

	case EMarsPropKind::PhotobioreactorRack:
		P(Box, FVector(0, 0, 5), FVector(60, 280, 10), R0, Steel);
		P(Box, FVector(0, 0, 235), FVector(60, 280, 10), R0, Steel);
		for (int32 i = 0; i < 6; ++i)
		{
			const float Y = -110.0f + i * 44.0f;
			P(Cyl, FVector(0, Y, 120), FVector(24, 24, 220), R0, FLinearColor(0.15f, 0.85f, 0.25f), 2.2f);
			P(Cyl, FVector(0, Y, 120), FVector(26, 26, 6), R0, Steel);
		}
		P(Cyl, FVector(-20, 0, 228), FVector(6, 6, 280), AlongY, White);
		break;

	case EMarsPropKind::RtgCore:
		P(Box, FVector(0, 0, 4), FVector(130, 130, 8), R0, Dark);
		P(Cyl, FVector(0, 0, 70), FVector(72, 72, 120), R0, FLinearColor(0.35f, 0.12f, 0.05f), 0.6f);
		for (int32 i = 0; i < 8; ++i)
		{
			const float A = i * 45.0f;
			const FVector Offset(FMath::Cos(FMath::DegreesToRadians(A)) * 46.0f, FMath::Sin(FMath::DegreesToRadians(A)) * 46.0f, 70.0f);
			P(Box, Offset, FVector(30, 4, 110), FRotator(0, A, 0), Steel);
		}
		P(Cyl, FVector(0, 0, 134), FVector(60, 60, 8), R0, Yellow);
		P(Cyl, FVector(0, 0, 10), FVector(90, 90, 6), R0, Yellow);
		break;

	case EMarsPropKind::Dish:
		P(Cyl, FVector(0, 0, 125), FVector(16, 16, 250), R0, Hull);
		P(Cyl, FVector(30, 0, 270), FVector(240, 240, 18), FRotator(-45, 0, 0), White);
		P(Cone, FVector(80, 0, 320), FVector(20, 20, 40), FRotator(-45, 0, 0), Dark);
		P(Sph, FVector(95, 0, 335), FVector(8, 8, 8), R0, Red, 10.0f);
		break;

	case EMarsPropKind::ScannerBed:
		P(Box, FVector(0, 0, 30), FVector(200, 80, 60), R0, White);
		P(Box, FVector(0, 0, 65), FVector(190, 70, 10), R0, FLinearColor(0.1f, 0.18f, 0.3f));
		P(Box, FVector(0, -50, 92), FVector(14, 12, 184), R0, Hull);                                             // arch legs, on the floor
		P(Box, FVector(0, 50, 92), FVector(14, 12, 184), R0, Hull);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(0, Side * 50.0f, 2), FVector(30, 20, 4), R0, Dark);                                     // leg feet
		}
		P(Box, FVector(0, 0, 184), FVector(22, 112, 12), R0, Hull);
		P(Box, FVector(0, 0, 176), FVector(4, 100, 3), R0, Cyan, 8.0f, TEXT("ScanBar"));
		P(Box, FVector(-90, 0, 90), FVector(12, 60, 40), R0, Dark);
		break;

	case EMarsPropKind::Spectrometer:
		P(Box, FVector(0, 0, 40), FVector(80, 120, 80), R0, White);
		P(Box, FVector(0, 0, 105), FVector(70, 90, 50), R0, Hull);
		P(Box, FVector(36, 0, 110), FVector(2, 50, 28), R0, Purple, 2.5f);
		P(Cyl, FVector(48, -35, 90), FVector(18, 18, 24), AlongX, Dark);
		P(Box, FVector(41, 40, 60), FVector(2, 24, 16), R0, ScreenGreen, 1.0f);
		break;

	case EMarsPropKind::Microscope:
	{
		// Lab bench cabinet (drawers, handles, plinth) carrying a research microscope: heavy base, curved arm, focus
		// knobs, mechanical stage with slide clips, a four-objective turret, binocular head with eyepieces, and the
		// lamp under the condenser.
		const FLinearColor MiBody(0.86f, 0.86f, 0.84f);
		const FLinearColor MiTrim(0.2f, 0.21f, 0.23f);
		auto Seg = [&](const FVector& A, const FVector& B, float D, const FLinearColor& C)
		{
			const FVector Dir = B - A;
			P(Cyl, (A + B) * 0.5f, FVector(D, D, Dir.Size()), FRotationMatrix::MakeFromZ(Dir).Rotator(), C);
		};
		P(Box, FVector(-1.0f, 0, 4), FVector(72, 62, 8), R0, Dark);                                              // plinth
		P(Box, FVector(0, 0, 42), FVector(80, 70, 68), R0, Hull);
		P(Box, FVector(0, 0, 77), FVector(84, 74, 3), R0, MiTrim);                                               // worktop
		for (int32 d = 0; d < 3; ++d)
		{
			const float Z = 20.0f + d * 20.0f;
			P(Box, FVector(40.6f, 0, Z), FVector(1.2f, 64, 18), R0, ScaleRGB(Hull, 1.07f));
			P(Box, FVector(41.8f, 0, Z + 4.0f), FVector(1.4f, 18, 1.6f), R0, Steel);
		}
		// Microscope base, arm, stage, turret, head.
		P(Box, FVector(0, 0, 80.5f), FVector(30, 22, 4), R0, MiBody);
		P(Box, FVector(-8, 0, 84), FVector(14, 18, 4), R0, MiBody);
		Seg(FVector(-10, 0, 85), FVector(-12, 0, 106), 9.0f, MiBody);
		Seg(FVector(-12, 0, 106), FVector(-6, 0, 122), 8.0f, MiBody);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Cyl, FVector(-10, Side * 6.5f, 96), FVector(6, 6, 2.5f), AlongY, MiTrim);                          // coarse focus
			P(Cyl, FVector(-10, Side * 8.2f, 96), FVector(3.6f, 3.6f, 1.6f), AlongY, MiTrim);                   // fine focus
		}
		P(Box, FVector(2, 0, 100), FVector(18, 16, 2.2f), R0, MiTrim);                                          // stage
		P(Box, FVector(4, 0, 101.3f), FVector(8, 3, 0.3f), R0, FLinearColor(0.75f, 0.85f, 0.9f, 0.5f));         // slide
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(0, Side * 4.0f, 101.6f), FVector(6, 0.8f, 0.6f), FRotator(0, Side * 15.0f, 0), Steel); // clips
		}
		P(Cyl, FVector(2, 0, 96), FVector(5, 5, 4), R0, MiTrim);                                                // condenser
		P(Cyl, FVector(2, 0, 83.5f), FVector(5, 5, 1.2f), R0, FLinearColor(1.0f, 0.95f, 0.85f), 2.0f);           // lamp
		P(Cyl, FVector(1, 0, 113), FVector(9, 9, 3), R0, MiBody);                                               // turret
		for (int32 o = 0; o < 4; ++o)
		{
			const float A = FMath::DegreesToRadians(o * 90.0f + 20.0f);
			Seg(FVector(1 + FMath::Cos(A) * 2.6f, FMath::Sin(A) * 2.6f, 111.5f), FVector(1 + FMath::Cos(A) * 3.6f, FMath::Sin(A) * 3.6f, 104.5f), 2.2f - o * 0.2f, o == 0 ? Steel : MiTrim);
		}
		P(Box, FVector(-3, 0, 121), FVector(16, 12, 9), R0, MiBody);                                            // head
		for (const float Side : { -1.0f, 1.0f })
		{
			Seg(FVector(-6, Side * 3.2f, 125), FVector(-12, Side * 3.6f, 133), 3.2f, MiTrim);                     // eyepieces
			P(Cyl, FVector(-12.4f, Side * 3.6f, 133.6f), FVector(3.8f, 3.8f, 1.2f), FRotator(-37, 0, 0), Dark);
		}
		// Slide box and a sample tray beside it.
		P(Box, FVector(18, 22, 81.5f), FVector(12, 9, 6), R0, FLinearColor(0.15f, 0.25f, 0.45f));
		P(Box, FVector(-20, -24, 80), FVector(16, 12, 1.5f), R0, Steel);
		break;
	}

	case EMarsPropKind::ContainmentBox:
		P(Box, FVector(0, 0, 40), FVector(110, 80, 80), R0, Hull);
		P(Box, FVector(0, 0, 112), FVector(90, 64, 64), R0, FLinearColor(0.05f, 0.3f, 0.1f), 0.8f);
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(Box, FVector(x * 46.0f, y * 33.0f, 112), FVector(5, 5, 68), R0, Yellow);
			}
		}
		P(Cyl, FVector(46, -16, 108), FVector(20, 20, 4), AlongX, Dark);
		P(Cyl, FVector(46, 16, 108), FVector(20, 20, 4), AlongX, Dark);
		P(Box, FVector(55.5f, 0, 70), FVector(1, 24, 10), R0, Red, 3.0f);                                     // warning plate, on the base
		break;

	case EMarsPropKind::SuitRack:
		P(Box, FVector(-30, -60, 110), FVector(10, 10, 220), R0, Steel);
		P(Box, FVector(-30, 60, 110), FVector(10, 10, 220), R0, Steel);
		P(Box, FVector(-30, 0, 215), FVector(10, 130, 10), R0, Steel);
		// MCP suit: skin-tight torso, limbs with blue tension bands, gas helmet with gold visor, PLSS pack.
		P(Cyl, FVector(0, 0, 140), FVector(38, 30, 60), R0, White);
		P(Sph, FVector(0, 0, 190), FVector(32, 32, 32), R0, White);
		P(Box, FVector(13, 0, 190), FVector(8, 22, 14), R0, Gold, 0.5f);
		P(Box, FVector(-24, 0, 148), FVector(14, 36, 50), R0, Hull);
		P(Box, FVector(-27, 0, 191.5f), FVector(3, 4, 37), R0, Steel);                                             // hanger: PLSS to the top bar
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(Cyl, FVector(0, Side * 11.0f, 75), FVector(14, 14, 72), R0, White);
			P(Cyl, FVector(0, Side * 11.0f, 85), FVector(14.5f, 14.5f, 4), R0, Blue, 0.6f);
			P(Cyl, FVector(0, Side * 20.0f, 140), FVector(10, 10, 58), R0, White);                                   // arms against the torso
			P(Cyl, FVector(0, Side * 20.0f, 140), FVector(10.5f, 10.5f, 4), R0, Blue, 0.6f);
		}
		break;

	case EMarsPropKind::WaterDispenser:
		P(Box, FVector(0, 0, 70), FVector(50, 50, 140), R0, White);
		P(Box, FVector(26, 0, 95), FVector(2, 30, 20), R0, Blue, 2.0f);
		P(Box, FVector(30, 0, 70), FVector(10, 8, 6), R0, Steel);
		P(Cyl, FVector(0, 0, 162), FVector(40, 40, 44), R0, FLinearColor(0.3f, 0.55f, 0.95f), 0.8f);
		break;

	case EMarsPropKind::FoodLocker:
		P(Box, FVector(0, 0, 90), FVector(60, 120, 180), R0, Olive);
		P(Box, FVector(31, 0, 90), FVector(1, 2, 170), R0, Dark);
		P(Box, FVector(31, 0, 120), FVector(1, 110, 2), R0, Dark);
		P(Box, FVector(31, 0, 60), FVector(1, 110, 2), R0, Dark);
		P(Box, FVector(31, 30, 150), FVector(1, 30, 12), R0, Amber, 1.5f);
		break;

	case EMarsPropKind::O2RefillRack:
	{
		// Three oxygen cylinders in a strapped rack: domed shoulders, neck collars, valve heads with hand-wheels,
		// pigtail hoses to a manifold, a regulator with a real gauge, green O2 identification bands (paint, not
		// light), a kick plate and wall brackets.
		const FLinearColor OxBody(0.86f, 0.86f, 0.84f);
		const FLinearColor OxBand(0.18f, 0.5f, 0.26f);
		const FLinearColor OxBrass(0.72f, 0.56f, 0.24f);
		P(Box, FVector(-4, 0, 3), FVector(42, 130, 6), R0, Dark);                                                    // base plate
		P(Box, FVector(-18, 0, 90), FVector(4, 132, 170), R0, Steel);                                              // backboard
		for (int32 i = -1; i <= 1; ++i)
		{
			const float Y = i * 40.0f;
			P(Cyl, FVector(0, Y, 9), FVector(30, 30, 6), R0, Dark);                                                // foot ring
			P(Cyl, FVector(0, Y, 82), FVector(30, 30, 144), R0, OxBody);                                           // body
			P(Sph, FVector(0, Y, 154), FVector(30, 30, 20), R0, OxBody);                                           // domed shoulder
			P(Cyl, FVector(0, Y, 120), FVector(30.6f, 30.6f, 6), R0, OxBand);                                       // O2 band (paint)
			P(Box, FVector(15.4f, Y, 92), FVector(0.3f, 12, 6), R0, FLinearColor(0.9f, 0.9f, 0.88f));               // data label
			P(Box, FVector(15.6f, Y, 92.6f), FVector(0.1f, 9, 0.8f), R0, Dark);
			P(Cyl, FVector(0, Y, 166), FVector(9, 9, 6), R0, Steel);                                                // neck collar
			P(Box, FVector(0, Y, 173), FVector(7, 6, 8), R0, OxBrass);                                              // valve body
			P(Cyl, FVector(0, Y, 177.8f), FVector(10, 10, 1.6f), R0, Dark);                                         // hand-wheel, on the valve
			P(Box, FVector(0, Y, 178.4f), FVector(9, 1.2f, 0.8f), R0, Dark);
			P(Cyl, FVector(5.5f, Y, 173), FVector(3, 3, 6), AlongX, OxBrass);                                       // outlet
			for (const float Z : { 60.0f, 132.0f })
			{
				P(Box, FVector(-2, Y, Z), FVector(34, 32, 3), R0, ScaleRGB(Dark, 1.6f));                             // strap
				P(Box, FVector(15.5f, Y, Z), FVector(2, 6, 4), R0, Steel);                                          // buckle
			}
		}
		// Manifold, pigtails, regulator and gauge.
		P(Cyl, FVector(8, 0, 192), FVector(5, 5, 104), AlongY, Steel);
		for (int32 i = -1; i <= 1; ++i)
		{
			const FVector A(8.5f, i * 40.0f, 173.0f), B(8.0f, i * 40.0f, 190.0f);
			P(Cyl, (A + B) * 0.5f, FVector(2.2f, 2.2f, (B - A).Size()), R0, Dark);
		}
		P(Box, FVector(12, 0, 192), FVector(8, 12, 10), R0, OxBrass);                                                // regulator
		P(Cyl, FVector(16.5f, 0, 192), FVector(11, 11, 2.5f), AlongX, Steel);                                       // gauge bezel
		P(Cyl, FVector(17.8f, 0, 192), FVector(9, 9, 0.4f), AlongX, FLinearColor(0.92f, 0.92f, 0.9f));              // dial
		P(Box, FVector(18.2f, 0, 193.5f), FVector(0.3f, 0.6f, 3.6f), FRotator(0, 0, 35), Red);                      // needle
		P(Cyl, FVector(12, 0, 186), FVector(2.4f, 2.4f, 12), R0, Dark);                                             // fill hose drop
		break;
	}

	case EMarsPropKind::Crate:
		P(Box, FVector(0, 0, 30), FVector(80, 80, 60), R0, FLinearColor(0.35f, 0.36f, 0.33f));
		P(Box, FVector(0, 0, 61), FVector(82, 20, 2), R0, Yellow);
		break;

	case EMarsPropKind::AirlockValve:
		// Riser pipe from the floor, a stem out to the hand-wheel and a gauge on its own stub (the pipe used to stop
		// 30 cm above the deck and the wheel and gauge hovered in front of it).
		P(Cyl, FVector(0, 0, 100), FVector(12, 12, 200), R0, Steel);
		P(Cyl, FVector(0, 0, 3), FVector(20, 20, 6), R0, Dark);                                                  // floor flange
		P(Cyl, FVector(6, 0, 120), FVector(6, 6, 10), AlongX, Steel);                                           // wheel stem
		P(Cyl, FVector(12, 0, 120), FVector(42, 42, 5), AlongX, Red);
		P(Box, FVector(14, 0, 120), FVector(2, 40, 4), R0, Red);
		P(Box, FVector(14, 0, 120), FVector(2, 4, 40), R0, Red);
		P(Cyl, FVector(5, 0, 165), FVector(3, 3, 8), AlongX, Steel);                                            // gauge stub
		P(Cyl, FVector(10, 0, 165), FVector(20, 20, 3), AlongX, White);
		P(Box, FVector(12, 0, 168), FVector(0.5f, 1.5f, 8), FRotator(0, 0, -40), Red, 3.0f);
		break;

	case EMarsPropKind::ScrubberUnit:
		P(Box, FVector(0, 0, 75), FVector(70, 100, 150), R0, Hull);
		for (int32 i = 0; i < 5; ++i)
		{
			P(Box, FVector(36, 0, 40.0f + i * 18.0f), FVector(1, 80, 4), R0, Dark);
		}
		P(Box, FVector(36, 0, 135), FVector(1, 40, 12), R0, Cyan, 2.0f);
		P(Cyl, FVector(0, 0, 160), FVector(30, 30, 20), R0, Steel);
		break;

	// ------------------------------------------------------------------ environmental detail
	case EMarsPropKind::PipeRun:
	{
		// Three coolant lines with insulation and colour bands along +X, held off the wall (local Y = -20, where the
		// station puts the wall) by bolted brackets: a wall plate, an arm over the lines and a clamp round each line.
		// (The old brackets touched neither the wall nor the pipes - the whole run hung in the air.)
		struct FLine { float Y, Z, D; FLinearColor C; };
		const FLine Lines[3] = { { 0.0f, 0.0f, 11.0f, White }, { 15.0f, 2.0f, 8.0f, Steel }, { 27.0f, -2.0f, 6.0f, FLinearColor(0.2f, 0.35f, 0.75f) } };
		for (const FLine& Ln : Lines)
		{
			P(Cyl, FVector(200, Ln.Y, Ln.Z), FVector(Ln.D, Ln.D, 400), AlongX, Ln.C);
		}
		for (int32 i = 0; i < 4; ++i)
		{
			const float Bx = 50.0f + i * 100.0f;
			P(Box, FVector(Bx, -19.0f, 4.0f), FVector(8, 2, 22), R0, Dark);                                // wall plate
			P(Box, FVector(Bx, 7.0f, 9.0f), FVector(5, 54, 4), R0, Dark);                                  // arm
			for (const FLine& Ln : Lines)
			{
				const float RingTop = Ln.Z + (Ln.D + 1.6f) * 0.5f;
				P(Cyl, FVector(Bx, Ln.Y, Ln.Z), FVector(Ln.D + 1.6f, Ln.D + 1.6f, 3), AlongX, Steel);        // clamp
				P(Box, FVector(Bx, Ln.Y, (RingTop + 7.0f) * 0.5f), FVector(2, 2, 7.0f - RingTop + 1.0f), R0, Steel);   // clamp hanger
			}
			P(Cyl, FVector(30 + i * 100, 0, 0), FVector(11.6f, 11.6f, 3), AlongX, i % 2 ? Green : Yellow, 0.4f);
		}
		P(Box, FVector(260, 15, -6.5f), FVector(6, 6, 10), R0, Red, 0.6f);                                  // valve tag, on the line
		break;
	}

	case EMarsPropKind::CableTray:
		P(Box, FVector(200, 0, 0), FVector(400, 32, 3), R0, Dark);
		P(Box, FVector(200, -16, 4), FVector(400, 2, 8), R0, Steel);
		P(Box, FVector(200, 16, 4), FVector(400, 2, 8), R0, Steel);
		{
			const FLinearColor CableColors[4] = { Orange, Blue, Dark, Yellow };
			for (int32 i = 0; i < 4; ++i)
			{
				P(Cyl, FVector(200, -10 + i * 6.5f, 4), FVector(3.5f, 3.5f, 400), AlongX, CableColors[i]);
			}
		}
		for (int32 i = 0; i < 3; ++i)
		{
			P(Box, FVector(70 + i * 130, 0, 20), FVector(3, 3, 40), R0, Steel);
		}
		break;

	case EMarsPropKind::ValveWheel:
	{
		P(Cyl, FVector(0, 0, 130), FVector(12, 12, 260), R0, Steel);
		P(Cyl, FVector(14, 0, 130), FVector(16, 16, 28), AlongX, Hull);
		// Hand-wheel on a spinning pivot (axis = pivot Z, pointing out of the wall).
		USceneComponent* Wheel = AddPivot(Parent, FVector(30, 0, 130) * S, FRotator(90.0f, 0.0f, 0.0f), TEXT("Spin"));
		if (Wheel)
		{
			for (int32 i = 0; i < 12; ++i)
			{
				const float A = i * 30.0f;
				const FVector RimPos(FMath::Cos(FMath::DegreesToRadians(A)) * 22.0f, FMath::Sin(FMath::DegreesToRadians(A)) * 22.0f, 0.0f);
				if (UStaticMeshComponent* Rim = AddPart(Wheel, Box, RimPos * S, FVector(12, 4, 4) * S, FRotator(0, A + 90.0f, 0), Red, 0.0f, bCol)) { Parts.Add(Rim); }
			}
			for (int32 i = 0; i < 3; ++i)
			{
				if (UStaticMeshComponent* Spoke = AddPart(Wheel, Box, FVector::ZeroVector, FVector(44, 3, 3) * S, FRotator(0, i * 60.0f, 0), Red, 0.0f, bCol)) { Parts.Add(Spoke); }
			}
			if (UStaticMeshComponent* Hub = AddPart(Wheel, Cyl, FVector::ZeroVector, FVector(8, 8, 6) * S, R0, Steel, 0.0f, bCol)) { Parts.Add(Hub); }
		}
		P(Cyl, FVector(5, 0, 180), FVector(3, 3, 8), AlongX, Steel);                                            // gauge stub (the gauge used to float beside the pipe)
		P(Cyl, FVector(10, 0, 180), FVector(18, 18, 3), AlongX, White);
		P(Box, FVector(12, 0, 183), FVector(0.5f, 1.2f, 7), FRotator(0, 0, -30), Red, 3.0f);
		break;
	}

	case EMarsPropKind::ServerRack:
		P(Box, FVector(0, 0, 100), FVector(60, 80, 200), R0, Dark);
		P(Box, FVector(31, 0, 100), FVector(1, 76, 196), R0, FLinearColor(0.12f, 0.13f, 0.15f));
		for (int32 Row = 0; Row < 9; ++Row)
		{
			const float Z = 25.0f + Row * 19.0f;
			P(Box, FVector(32, 0, Z), FVector(1, 70, 1.5f), R0, Steel);
			for (int32 Col = 0; Col < 4; ++Col)
			{
				const FLinearColor Led = (Row + Col) % 3 == 0 ? Amber : Green;
				P(Box, FVector(32.5f, -26 + Col * 5.0f, Z + 6), FVector(0.8f, 2.0f, 1.5f), R0, Led, 8.0f, TEXT("Blink"));
			}
			P(Box, FVector(32.5f, 15, Z + 6), FVector(0.5f, 30, 6), R0, FLinearColor(0.05f, 0.05f, 0.06f));
		}
		P(Box, FVector(32, 0, 196), FVector(1, 60, 5), R0, Cyan, 2.0f);
		break;

	case EMarsPropKind::StructuralRib:
		// Flush wall pilaster (no floor footing - those read as stray blocks on the floor).
		P(Box, FVector(0, 0, 150), FVector(8, 18, 300), R0, FLinearColor(0.22f, 0.23f, 0.25f));
		P(Box, FVector(4.2f, 0, 150), FVector(1, 8, 300), R0, Dark);
		for (int32 i = 0; i < 5; ++i)
		{
			P(Cyl, FVector(4.6f, 0, 30 + i * 60), FVector(2.5f, 2.5f, 1.0f), AlongX, Steel);
		}
		break;

	case EMarsPropKind::GlassPartition:
		P(Box, FVector(0, -100, 115), FVector(8, 8, 230), R0, Steel);
		P(Box, FVector(0, 100, 115), FVector(8, 8, 230), R0, Steel);
		P(Box, FVector(0, 0, 4), FVector(10, 208, 8), R0, Dark);
		P(Box, FVector(0, 0, 226), FVector(10, 208, 8), R0, Steel);
		P(Box, FVector(0, 0, 115), FVector(3, 192, 214), R0, FLinearColor(0.75f, 0.85f, 0.95f, 0.35f), 0.05f);
		P(Box, FVector(0, 0, 120), FVector(5, 200, 4), R0, Steel);
		P(Box, FVector(1.75f, 60, 160), FVector(0.5f, 50, 10), R0, Amber, 1.5f);                              // on the glass
		break;

	case EMarsPropKind::BioFlora:
	{
		// Alien stalk cluster: segmented curving stems topped by bioluminescent bulbs (cyan/magenta).
		P(Sph, FVector(0, 0, 6), FVector(70, 60, 24), R0, FLinearColor(0.08f, 0.1f, 0.12f));
		for (int32 i = 0; i < 6; ++i)
		{
			const float A = i * 60.0f + 17.0f;
			const FVector Dir(FMath::Cos(FMath::DegreesToRadians(A)), FMath::Sin(FMath::DegreesToRadians(A)), 0.0f);
			const float H = 60.0f + (i * 23 % 50);
			FVector Pos = Dir * 10.0f + FVector(0, 0, 10);
			for (int32 Seg = 0; Seg < 3; ++Seg)
			{
				const float Lean = 10.0f + Seg * 12.0f;
				const FRotator Rot = FRotationMatrix::MakeFromZ(FVector(Dir.X * Lean / 40.0f, Dir.Y * Lean / 40.0f, 1.0f)).Rotator();
				P(Cyl, Pos + Rot.RotateVector(FVector(0, 0, H / 6.0f)), FVector(4.0f - Seg, 4.0f - Seg, H / 3.0f), Rot, FLinearColor(0.05f, 0.25f, 0.28f), 0.2f, TEXT("Pulse"));
				Pos += Rot.RotateVector(FVector(0, 0, H / 3.0f));
			}
			const FLinearColor Glow = i % 2 ? FLinearColor(0.1f, 0.9f, 1.0f) : FLinearColor(0.9f, 0.2f, 1.0f);
			P(Sph, Pos, FVector(13, 13, 16), R0, Glow, 3.5f, TEXT("Pulse"));
			P(Sph, Pos + FVector(0, 0, 10), FVector(5, 5, 5), R0, FLinearColor::White, 6.0f, TEXT("Pulse"));
		}
		break;
	}

	case EMarsPropKind::SporePods:
		for (int32 i = 0; i < 7; ++i)
		{
			const float A = i * 51.4f;
			const float R = 18.0f + (i % 3) * 14.0f;
			const FVector Base(FMath::Cos(FMath::DegreesToRadians(A)) * R, FMath::Sin(FMath::DegreesToRadians(A)) * R, 0.0f);
			const float H = 20.0f + (i * 13 % 35);
			P(Cyl, Base + FVector(0, 0, H * 0.5f), FVector(2.5f, 2.5f, H), R0, FLinearColor(0.15f, 0.12f, 0.08f));
			P(Sph, Base + FVector(0, 0, H + 10), FVector(22, 22, 26), R0, FLinearColor(0.6f, 0.85f, 0.4f, 0.45f), 0.3f, TEXT("Breathe"));
			P(Sph, Base + FVector(0, 0, H + 10), FVector(9, 9, 11), R0, FLinearColor(1.0f, 0.7f, 0.2f), 4.0f, TEXT("Pulse"));
		}
		break;

	case EMarsPropKind::Mycelium:
		// Branching fungal network creeping across the deck.
		for (int32 i = 0; i < 18; ++i)
		{
			const float A = i * 137.5f;
			const float Len = 40.0f + (i * 29 % 80);
			const float R = 20.0f + (i * 17 % 90);
			const FVector Start(FMath::Cos(FMath::DegreesToRadians(A)) * R * 0.4f, FMath::Sin(FMath::DegreesToRadians(A)) * R * 0.4f, 1.5f);
			const FRotator Rot(0.0f, A + 20.0f, 0.0f);
			P(Box, Start + Rot.RotateVector(FVector(Len * 0.5f, 0, 0)), FVector(Len, 2.0f, 1.5f), Rot, FLinearColor(0.2f, 0.8f, 0.9f), 1.8f, TEXT("Pulse"));
			P(Sph, Start + Rot.RotateVector(FVector(Len, 0, 0)), FVector(6, 6, 4), R0, FLinearColor(0.4f, 1.0f, 0.9f), 3.0f, TEXT("Pulse"));
		}
		P(Sph, FVector(0, 0, 3), FVector(30, 30, 8), R0, FLinearColor(0.15f, 0.5f, 0.55f), 1.0f, TEXT("Pulse"));
		break;

	case EMarsPropKind::Terrarium:
	{
		// Sealed specimen terrarium: a lab cabinet with vented doors, a glass enclosure in a bevelled steel frame,
		// layered substrate (gravel, soil, moss mounds, a rock), and a few xeno specimens grown from curved stalks
		// with softly pulsing bulbs under a dimmable grow bar. Misting nozzle and a humidity probe on the lid.
		const FLinearColor TeCabinet(0.48f, 0.49f, 0.51f);
		const FLinearColor TeSoil(0.2f, 0.11f, 0.06f);
		const FLinearColor TeGravel(0.34f, 0.3f, 0.26f);
		const FLinearColor TeMoss(0.12f, 0.26f, 0.12f);
		const FLinearColor TeStalk(0.07f, 0.24f, 0.26f);
		auto Stalk = [&](const FVector& A, const FVector& B, float D)
		{
			const FVector Dir = B - A;
			P(Cyl, (A + B) * 0.5f, FVector(D, D, Dir.Size()), FRotationMatrix::MakeFromZ(Dir).Rotator(), TeStalk);
		};
		// Cabinet with two doors, handles, vent slots and a kick plinth.
		P(Box, FVector(-1.0f, 0, 4), FVector(112, 62, 8), R0, Dark);
		P(Box, FVector(0, 0, 44), FVector(120, 70, 72), R0, TeCabinet);
		for (const float Dy : { -17.0f, 17.0f })
		{
			P(Box, FVector(35.6f, Dy, 44), FVector(1.2f, 32, 62), R0, ScaleRGB(TeCabinet, 1.08f));
			P(Box, FVector(36.8f, Dy + (Dy < 0 ? 12.0f : -12.0f), 50), FVector(1.6f, 1.6f, 16), R0, Steel);
			for (int32 v = 0; v < 4; ++v)
			{
				P(Box, FVector(36.4f, Dy, 22.0f + v * 3.0f), FVector(0.4f, 20, 1.2f), R0, Dark);
			}
		}
		// Glass enclosure: base tray, frame (corner posts, top and bottom rails), glass panes, lid.
		P(Box, FVector(0, 0, 82), FVector(118, 68, 4), R0, Steel);
		P(Box, FVector(0, 0, 122), FVector(112, 62, 76), R0, FLinearColor(0.72f, 0.88f, 0.85f, 0.22f), 0.03f);
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(Box, FVector(x * 57.0f, y * 32.0f, 122), FVector(3.5f, 3.5f, 80), R0, Steel);
			}
			P(Box, FVector(x * 57.0f, 0, 161), FVector(3.5f, 66, 3.5f), R0, Steel);
		}
		for (int32 y = -1; y <= 1; y += 2)
		{
			P(Box, FVector(0, y * 32.0f, 161), FVector(116, 3.5f, 3.5f), R0, Steel);
			P(Box, FVector(0, y * 32.0f, 86), FVector(116, 3.5f, 3.5f), R0, Steel);
		}
		P(Box, FVector(0, 0, 165), FVector(120, 70, 3), R0, TeCabinet);                                               // lid
		P(Box, FVector(0, 0, 162), FVector(96, 5, 2.2f), R0, Dark);                                                   // grow bar housing
		P(Box, FVector(0, 0, 160.6f), FVector(90, 3, 0.6f), R0, FLinearColor(0.85f, 0.45f, 1.0f), 1.6f);           // grow bar (dim)
		P(Cyl, FVector(-40, 18, 159), FVector(3, 3, 6), R0, Steel);                                                   // misting nozzle
		P(Cyl, FVector(42, -20, 150), FVector(1.2f, 1.2f, 24), R0, Steel);                                            // humidity probe
		// Substrate: gravel, soil, moss mounds, a rock.
		P(Box, FVector(0, 0, 85), FVector(108, 58, 3), R0, TeGravel);
		P(Box, FVector(0, 0, 88), FVector(106, 56, 3.5f), R0, TeSoil);
		for (int32 m = 0; m < 5; ++m)
		{
			P(Sph, FVector(-42.0f + m * 21.0f, (m % 2 ? 14.0f : -12.0f), 90), FVector(18, 14, 5), R0, m % 2 ? TeMoss : ScaleRGB(TeMoss, 0.8f));
		}
		P(Sph, FVector(24, 10, 92), FVector(16, 12, 9), FRotator(0, 25, 10), FLinearColor(0.4f, 0.24f, 0.16f));     // rock
		// Specimens: curved stalks (three segments each, leaning) with bulbs and a couple of side buds.
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector Root(-36.0f + i * 22.0f, (i % 2 ? 11.0f : -9.0f), 90.0f);
			const float Lean = (i % 2 ? 1.0f : -1.0f) * (4.0f + i);
			const FVector K1 = Root + FVector(Lean * 0.4f, 0, 11.0f);
			const FVector K2 = K1 + FVector(Lean * 0.8f, Lean * 0.3f, 10.0f);
			const FVector Tip = K2 + FVector(Lean * 0.5f, Lean * 0.4f, 8.0f + i * 2.0f);
			Stalk(Root, K1, 2.4f);
			Stalk(K1, K2, 2.0f);
			Stalk(K2, Tip, 1.6f);
			P(Sph, Tip + FVector(0, 0, 3.5f), FVector(7.5f, 7.5f, 9.0f), R0, i % 2 ? FLinearColor(0.1f, 0.85f, 0.95f) : FLinearColor(0.85f, 0.25f, 0.95f), 1.8f, TEXT("Pulse"));
			P(Sph, K2 + FVector(Lean * 0.4f, 2.5f, 1.0f), FVector(2.6f, 2.6f, 3.2f), R0, ScaleRGB(TeStalk, 1.8f));
			P(Sph, Root + FVector(0, 0, 1.0f), FVector(6, 6, 2.5f), R0, ScaleRGB(TeMoss, 0.7f));
		}
		break;
	}

	case EMarsPropKind::Shuttle:
		// Supply / extraction shuttle (~18 m), engines on tag "Thrust".
		P(Cyl, FVector(0, 0, 0), FVector(320, 280, 1500), AlongX, White);
		P(Cone, FVector(900, 0, 0), FVector(320, 280, 320), FRotator(-90.0f, 0.0f, 0.0f), White);
		P(Box, FVector(820, 0, 70), FVector(120, 160, 40), FRotator(10, 0, 0), Cyan, 1.5f);
		P(Box, FVector(-150, 0, -40), FVector(700, 1400, 30), R0, Hull);
		P(Box, FVector(-600, 0, 220), FVector(300, 20, 380), FRotator(0, 0, 0), Hull);
		P(Box, FVector(100, 0, 150), FVector(600, 120, 20), R0, Orange);
		for (int32 i = -1; i <= 1; ++i)
		{
			P(Cone, FVector(-815, i * 100.0f, 0), FVector(120, 120, 140), FRotator(90.0f, 0.0f, 0.0f), Dark);           // bells on the tail
			P(Sph, FVector(-885, i * 100.0f, 0), FVector(80, 80, 80), R0, FLinearColor(1.0f, 0.55f, 0.15f), 0.0f, TEXT("Thrust"));
		}
		for (int32 i = -1; i <= 1; i += 2)
		{
			P(Box, FVector(-200, i * 600.0f, -60), FVector(120, 20, 20), R0, Red, 6.0f, TEXT("Blink"));
		}
		// Hard-surface detail: armour panel bands, cockpit glazing, radiators, RCS quads.
		for (int32 i = 0; i < 6; ++i)
		{
			P(Cyl, FVector(-650.0f + i * 230.0f, 0, 0), FVector(330, 290, 18), AlongX, i % 2 ? Hull : Steel);
		}
		P(Box, FVector(760, 0, 95), FVector(160, 200, 30), FRotator(14, 0, 0), FLinearColor(0.15f, 0.45f, 0.6f, 0.5f), 1.0f);
		for (int32 i = -1; i <= 1; i += 2)
		{
			P(Box, FVector(-250, i * 95.0f, 150), FVector(500, 6, 90), FRotator(0, 0, i * 25.0f), FLinearColor(0.85f, 0.85f, 0.8f));   // radiators, rooted on the hull
			P(Box, FVector(600, i * 150.0f, 40), FVector(30, 30, 30), R0, Dark);                                                       // RCS quads
			P(Box, FVector(-500, i * 150.0f, 40), FVector(30, 30, 30), R0, Dark);
			P(Box, FVector(100, i * 162.0f, -20), FVector(900, 4, 10), R0, Cyan, 3.0f);                                                // trim
		}
		// Belly VTOL lift engines + landing legs (the departure lifts on these before transitioning).
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				const FVector Pod(x * 420.0f, y * 230.0f, -130.0f);
				P(Box, FVector(x * 420.0f, y * 120.0f, -100.0f), FVector(60, 240, 24), R0, Hull);                        // pylon into the hull
				P(Cyl, Pod, FVector(150, 150, 80), R0, Dark);
				P(Cyl, Pod - FVector(0, 0, 45.0f), FVector(120, 120, 12), R0, FLinearColor(1.0f, 0.55f, 0.15f), 0.0f, TEXT("Thrust"));
				P(Cyl, Pod + FVector(x * 60.0f, y * 60.0f, -60.0f), FVector(20, 20, 140), FRotator(x * 15.0f, 0, -y * 15.0f), Steel);    // strut
				P(Cyl, Pod + FVector(x * 80.0f, y * 80.0f, -128.0f), FVector(70, 70, 10), R0, Dark);                                    // foot
			}
		}
		break;

	// ------------------------------------------------------------------ storage furniture
	case EMarsPropKind::WallLocker:
	case EMarsPropKind::MedCabinet:
	{
		const bool bMed = Kind == EMarsPropKind::MedCabinet;
		const float D = bMed ? 40.0f : 50.0f, Wd = 90.0f, Ht = bMed ? 170.0f : 200.0f;
		const FLinearColor Body = bMed ? FLinearColor(0.86f, 0.88f, 0.9f) : FLinearColor(0.28f, 0.32f, 0.36f);
		const FLinearColor Accent = bMed ? FLinearColor(0.1f, 0.85f, 1.0f) : BuildTint;
		P(Box, FVector(-D * 0.5f + 2.0f, 0, Ht * 0.5f), FVector(4, Wd, Ht), R0, Dark);                       // back
		P(Box, FVector(0, -Wd * 0.5f + 2.0f, Ht * 0.5f), FVector(D, 4, Ht), R0, Body);                        // sides
		P(Box, FVector(0, Wd * 0.5f - 2.0f, Ht * 0.5f), FVector(D, 4, Ht), R0, Body);
		P(Box, FVector(0, 0, Ht - 2.0f), FVector(D, Wd, 4), R0, Body);                                        // top / bottom
		P(Box, FVector(0, 0, 6.0f), FVector(D, Wd, 12), R0, Dark);
		P(Box, FVector(D * 0.5f - 1.0f, 0, Ht + 3.0f), FVector(3, Wd, 4), R0, Accent, 4.0f);                  // light bar
		// Shelves with neatly stowed kit.
		const int32 Shelves = bMed ? 3 : 4;
		for (int32 s = 0; s < Shelves; ++s)
		{
			const float Z = 22.0f + s * (Ht - 40.0f) / Shelves;
			P(Box, FVector(0, 0, Z), FVector(D - 6, Wd - 8, 2), R0, Steel);
			for (int32 k = 0; k < 3; ++k)
			{
				const FLinearColor Item = bMed ? (k == 1 ? Red : FLinearColor::White) : (k == 0 ? Orange : k == 1 ? Olive : Blue);
				P(Box, FVector(-4.0f, -26.0f + k * 26.0f, Z + 9.0f), FVector(D - 18, 20, 16), R0, ScaleRGB(Item, 0.85f));
			}
		}
		// Doors on pivots (DoorL / DoorR), opened by AMarsStorageLocker.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			USceneComponent* Hinge = AddPivot(Parent, FVector(D * 0.5f, Side * (Wd * 0.5f), 0.0f) * S, R0, Side < 0 ? TEXT("DoorL") : TEXT("DoorR"));
			if (!Hinge) { continue; }
			auto DP = [&](EMarsPropShape Sh, FVector L, FVector Sz, FLinearColor C, float E = 0.0f)
			{
				if (UStaticMeshComponent* Part = AddPart(Hinge, Sh, L * S, Sz * S, R0, C, FMath::Max(E, SelfIllumination), false)) { Parts.Add(Part); }
			};
			const float Y = -Side * Wd * 0.25f;
			DP(Box, FVector(1.0f, Y, Ht * 0.5f), FVector(2.5f, Wd * 0.5f - 1.0f, Ht - 6.0f), Body);
			DP(Box, FVector(2.6f, Y, Ht * 0.5f), FVector(0.6f, Wd * 0.5f - 10.0f, Ht - 20.0f), ScaleRGB(Body, 0.85f));  // inset panel
			for (int32 v = 0; v < 5; ++v)
			{
				DP(Box, FVector(3.0f, Y, Ht * 0.72f + v * 5.0f), FVector(0.6f, Wd * 0.3f, 1.4f), Dark);           // vent slats
			}
			DP(Box, FVector(3.5f, -Side * 4.0f, Ht * 0.5f), FVector(2.0f, 2.0f, 22.0f), Steel);                  // handle
			DP(Box, FVector(3.0f, Y, Ht * 0.3f), FVector(0.5f, Wd * 0.4f, 3.0f), Accent, 3.0f);                 // ID stripe
			if (bMed)
			{
				DP(Box, FVector(3.2f, Y, Ht * 0.55f), FVector(0.5f, 14.0f, 4.0f), Red, 2.0f);
				DP(Box, FVector(3.2f, Y, Ht * 0.55f), FVector(0.5f, 4.0f, 14.0f), Red, 2.0f);
			}
		}
		break;
	}

	case EMarsPropKind::CargoRack:
	{
		// Magnetised cargo rack: open frame, clamped crates, blue magnet strips.
		const float D = 70.0f, Wd = 140.0f, Ht = 190.0f;
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(Box, FVector(x * (D * 0.5f - 3.0f), y * (Wd * 0.5f - 3.0f), Ht * 0.5f), FVector(6, 6, Ht), R0, ScaleRGB(Yellow, 0.8f));
			}
		}
		for (int32 s = 0; s < 3; ++s)
		{
			const float Z = 10.0f + s * 62.0f;
			P(Box, FVector(0, 0, Z), FVector(D, Wd, 4), R0, Steel);
			P(Box, FVector(D * 0.5f - 1.0f, 0, Z + 3.0f), FVector(2, Wd - 10, 2), R0, BuildTint, 5.0f);         // mag-lock strip
			for (int32 k = 0; k < 2; ++k)
			{
				const float Y = -32.0f + k * 64.0f;
				P(Box, FVector(-2.0f, Y, Z + 24.0f), FVector(52, 56, 42), R0, k == 0 ? Olive : ScaleRGB(Hull, 0.8f));
				P(Box, FVector(-2.0f, Y, Z + 24.0f), FVector(54, 6, 44), R0, Orange);                               // strap
				P(Box, FVector(25.0f, Y, Z + 32.0f), FVector(1, 20, 8), R0, FLinearColor::White, 0.5f);            // label
			}
		}
		P(Box, FVector(0, 0, Ht), FVector(D, Wd, 4), R0, ScaleRGB(Yellow, 0.8f));
		break;
	}

	case EMarsPropKind::Bunk:
	{
		// Double crew bunk along +X with privacy curtain and reading lights.
		const float L = 210.0f, Wd = 100.0f;
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(Box, FVector(x * (L * 0.5f - 3.0f), y * (Wd * 0.5f - 3.0f), 90.0f), FVector(6, 6, 180), R0, Steel);
			}
		}
		for (int32 b = 0; b < 2; ++b)
		{
			const float Z = 35.0f + b * 95.0f;
			P(Box, FVector(0, 0, Z), FVector(L, Wd, 6), R0, ScaleRGB(Hull, 0.7f));
			P(Box, FVector(0, 0, Z + 9.0f), FVector(L - 10, Wd - 10, 12), R0, FLinearColor(0.2f, 0.27f, 0.38f));     // mattress
			P(Box, FVector(-L * 0.5f + 25.0f, 0, Z + 19.0f), FVector(30, Wd - 30, 8), R0, FLinearColor(0.8f, 0.8f, 0.78f)); // pillow
			P(Box, FVector(L * 0.15f, 0, Z + 16.0f), FVector(L * 0.5f, Wd - 12, 3), R0, FLinearColor(0.45f, 0.18f, 0.12f)); // blanket
			// Reading light: a small housing with a warm lens, not a glowing bar.
			P(Box, FVector(-L * 0.5f + 9.0f, -Wd * 0.5f + 9.0f, Z + 45.0f), FVector(7, 11, 4), R0, Dark);
			P(Box, FVector(-L * 0.5f + 9.0f, -Wd * 0.5f + 9.0f, Z + 42.8f), FVector(5, 8, 0.6f), R0, FLinearColor(1.0f, 0.85f, 0.6f), 2.0f);
			// Folded blanket edge and a pillow seam so the bedding reads as cloth.
			P(Box, FVector(L * 0.4f, 0, Z + 18.5f), FVector(10, Wd - 12, 2.5f), R0, ScaleRGB(FLinearColor(0.45f, 0.18f, 0.12f), 0.8f));
			P(Box, FVector(-L * 0.5f + 25.0f, 0, Z + 23.2f), FVector(30.5f, 1.0f, 0.6f), R0, FLinearColor(0.68f, 0.68f, 0.66f));
		}
		// Guard rail on the top bunk and a ladder at the foot.
		P(Box, FVector(0, Wd * 0.5f - 3.0f, 130.0f + 26.0f), FVector(L * 0.55f, 3, 3), R0, Steel);
		for (const float Gx : { -L * 0.27f, L * 0.27f })
		{
			P(Box, FVector(Gx, Wd * 0.5f - 3.0f, 130.0f + 15.0f), FVector(3, 3, 22), R0, Steel);
		}
		for (const float Ly : { Wd * 0.5f - 22.0f, Wd * 0.5f - 52.0f })
		{
			P(Box, FVector(L * 0.5f + 2.0f, Ly - Wd * 0.5f + 20.0f, 85.0f), FVector(3, 3, 170), R0, Steel);
		}
		for (int32 Rung = 0; Rung < 5; ++Rung)
		{
			P(Cyl, FVector(L * 0.5f + 2.0f, -15.0f, 25.0f + Rung * 30.0f), FVector(2.4f, 2.4f, 30.0f), AlongY, Steel);
		}
		// Privacy curtain: opaque pleated fabric on a ceiling rail, half drawn.
		const FLinearColor Curtain(0.3f, 0.35f, 0.42f);
		P(Cyl, FVector(0, Wd * 0.5f + 4.0f, 178.0f), FVector(2.2f, 2.2f, L), AlongX, Steel);
		for (int32 Pleat = 0; Pleat < 10; ++Pleat)
		{
			const float Px = -L * 0.5f + 6.0f + Pleat * 9.0f;
			P(Box, FVector(Px, Wd * 0.5f + 4.0f + (Pleat % 2 ? 1.6f : -1.6f), 118.0f), FVector(9.6f, 1.2f, 116.0f),
				FRotator(0, Pleat % 2 ? 18.0f : -18.0f, 0), Pleat % 2 ? Curtain : ScaleRGB(Curtain, 0.82f));
			P(Box, FVector(Px, Wd * 0.5f + 4.0f, 176.0f), FVector(1.6f, 1.6f, 3.0f), R0, Dark);                     // carrier
		}
		P(Box, FVector(0, -Wd * 0.5f + 1.0f, 160.0f), FVector(L - 4.0f, 2.0f, 30.0f), R0, Dark);                // personal shelf, post to post
		break;
	}

	// ------------------------------------------------------------------ sector dressing (use BuildTint / BuildExtent)
	case EMarsPropKind::SectorTrim:
		P(Box, FVector(0, 0, 0), FVector(BuildExtent.X, 4, 10), R0, Dark);
		P(Box, FVector(0, 2.5f, 0), FVector(BuildExtent.X - 4.0f, 1.5f, 3.0f), R0, BuildTint, 8.0f);
		for (float X = -BuildExtent.X * 0.5f + 40.0f; X < BuildExtent.X * 0.5f; X += 120.0f)
		{
			P(Box, FVector(X, 2.0f, 0), FVector(4, 3, 12), R0, Steel);
		}
		break;

	case EMarsPropKind::HazardStripe:
	{
		const float Len = BuildExtent.X, Ht = BuildExtent.Z;
		P(Box, FVector(0, 0, 0), FVector(Len, 1.0f, Ht), R0, FLinearColor(0.05f, 0.05f, 0.05f));
		for (float X = -Len * 0.5f + 10.0f; X < Len * 0.5f - 5.0f; X += 28.0f)
		{
			P(Box, FVector(X, 0.8f, 0), FVector(12.0f, 0.6f, Ht * 0.92f), FRotator(35.0f, 0, 0), Yellow, 0.4f);
		}
		P(Box, FVector(0, 1.0f, Ht * 0.5f), FVector(Len, 1.2f, 3.0f), R0, Dark);
		P(Box, FVector(0, 1.0f, -Ht * 0.5f), FVector(Len, 1.2f, 3.0f), R0, Dark);
		break;
	}

	case EMarsPropKind::HoloScreen:
	{
		const float Wd = BuildExtent.Y, Ht = BuildExtent.Z;
		const FLinearColor Glass(BuildTint.R, BuildTint.G, BuildTint.B, 0.3f);
		P(Box, FVector(-4.0f, 0, -Ht * 0.5f - 6.0f), FVector(8, 30, 6), R0, Dark);                                // projector
		P(Box, FVector(-2.0f, 0, -Ht * 0.5f - 2.0f), FVector(2, 20, 2), R0, BuildTint, 10.0f);
		P(Box, FVector(0, 0, 0), FVector(0.6f, Wd, Ht), R0, Glass, 1.2f);                                          // holo pane
		P(Box, FVector(0.4f, 0, Ht * 0.42f), FVector(0.4f, Wd * 0.9f, 3.0f), R0, BuildTint, 6.0f);                // header bar
		for (int32 i = 0; i < 4; ++i)
		{
			P(Box, FVector(0.4f, -Wd * 0.3f + (i % 2) * Wd * 0.15f, Ht * 0.25f - i * Ht * 0.15f), FVector(0.4f, Wd * (0.3f + 0.12f * i), 2.0f), R0, BuildTint, 5.0f, TEXT("Blink"));
		}
		P(Box, FVector(0.4f, Wd * 0.3f, -Ht * 0.15f), FVector(0.4f, Wd * 0.2f, Ht * 0.35f), R0, FLinearColor(BuildTint.R, BuildTint.G, BuildTint.B, 0.5f), 3.0f, TEXT("Pulse"));
		// Corner brackets.
		for (int32 y = -1; y <= 1; y += 2)
		{
			for (int32 z = -1; z <= 1; z += 2)
			{
				P(Box, FVector(0.3f, y * Wd * 0.5f, z * Ht * 0.5f), FVector(0.5f, 8.0f, 2.0f), R0, BuildTint, 8.0f);
				P(Box, FVector(0.3f, y * Wd * 0.5f, z * Ht * 0.5f), FVector(0.5f, 2.0f, 8.0f), R0, BuildTint, 8.0f);
			}
		}
		break;
	}

	case EMarsPropKind::SteamVent:
		P(Box, FVector(0, 0, 4), FVector(6, 50, 46), R0, Dark);                                                 // tall enough to carry the warning label
		for (int32 i = 0; i < 6; ++i)
		{
			P(Box, FVector(3.5f, 0, -14.0f + i * 5.6f), FVector(1.5f, 46, 2.0f), FRotator(0, 0, 0), Steel);
		}
		P(Cyl, FVector(-6.0f, 0, 26.0f), FVector(10, 10, 30), R0, Steel);
		for (int32 i = 0; i < 4; ++i)
		{
			P(Sph, FVector(14.0f + i * 10.0f, FMath::Sin(i * 1.7f) * 6.0f, 6.0f + i * 14.0f), FVector(18 + i * 8.0f, 18 + i * 8.0f, 14 + i * 6.0f), R0,
				FLinearColor(0.9f, 0.92f, 0.95f, 0.16f - i * 0.03f), 0.3f, TEXT("Breathe"));
		}
		P(Box, FVector(3.5f, 0, 22.0f), FVector(1.0f, 20, 3), R0, Orange, 2.0f);
		break;

	case EMarsPropKind::CableBundle:
	{
		// Four sagging data / power cables along +X (catenary), with clamps.
		const float Len = BuildExtent.X;
		const FLinearColor Cols[4] = { Dark, Orange, FLinearColor(0.1f, 0.2f, 0.6f), BuildTint };
		for (int32 c = 0; c < 4; ++c)
		{
			const float Y = -9.0f + c * 6.0f;
			const float Sag = 22.0f + c * 6.0f;
			const int32 Segs = 10;
			for (int32 s = 0; s < Segs; ++s)
			{
				const float T0 = static_cast<float>(s) / Segs, T1 = static_cast<float>(s + 1) / Segs;
				const FVector A(-Len * 0.5f + Len * T0, Y, -Sag * 4.0f * T0 * (1.0f - T0));
				const FVector B(-Len * 0.5f + Len * T1, Y, -Sag * 4.0f * T1 * (1.0f - T1));
				const FVector Mid = (A + B) * 0.5f;
				const FRotator Rot = FRotationMatrix::MakeFromZ((B - A).GetSafeNormal()).Rotator();
				P(Cyl, Mid, FVector(3.0f, 3.0f, (B - A).Size() + 1.0f), Rot, Cols[c], c == 3 ? 2.0f : 0.0f);
			}
		}
		P(Box, FVector(-Len * 0.5f, 0, 2), FVector(8, 30, 8), R0, Steel);
		P(Box, FVector(Len * 0.5f, 0, 2), FVector(8, 30, 8), R0, Steel);
		break;
	}

	case EMarsPropKind::WallPanels:
	{
		// Modular wall cladding across BuildExtent.X x BuildExtent.Z, a lit trim line at hip height.
		const float Len = BuildExtent.X, Ht = BuildExtent.Z;
		int32 Idx = 0;
		for (float X = -Len * 0.5f + 60.0f; X <= Len * 0.5f - 60.0f; X += 120.0f, ++Idx)
		{
			const FLinearColor Gun(0.24f, 0.25f, 0.27f);
			const FLinearColor Shade = Idx % 3 == 0 ? Gun : Idx % 3 == 1 ? ScaleRGB(Gun, 1.12f) : ScaleRGB(Gun, 0.88f);
			P(Box, FVector(X, 0, Ht * 0.55f), FVector(112, 3, Ht * 0.8f), R0, Shade);
			P(Box, FVector(X, 1.8f, Ht * 0.55f), FVector(96, 1, Ht * 0.6f), R0, ScaleRGB(Shade, 0.9f));
			if (Idx % 4 == 1)
			{
				for (int32 v = 0; v < 6; ++v)
				{
					P(Box, FVector(X, 2.5f, Ht * 0.75f + v * 5.0f), FVector(70, 1, 2), R0, Dark);
				}
			}
			if (Idx % 5 == 2)
			{
				P(Box, FVector(X + 30.0f, 2.5f, Ht * 0.6f), FVector(18, 1.2f, 12), R0, ScreenGreen, 1.5f);   // gauge
				P(Sph, FVector(X + 30.0f, 3.0f, Ht * 0.6f - 10.0f), FVector(2.5f, 2.5f, 2.5f), R0, Red, 8.0f, TEXT("Blink"));
			}
		}
		P(Box, FVector(0, 2.0f, Ht * 0.32f), FVector(Len - 20.0f, 1.5f, 2.5f), R0, BuildTint, 6.0f);
		P(Box, FVector(0, 1.0f, 6.0f), FVector(Len, 4.0f, 12.0f), R0, Dark);                                       // kick plate
		break;
	}

	case EMarsPropKind::Grime:
	{
		// Dirt, oil and regolith tracked in from EVA: translucent smears near the floor.
		const FLinearColor Dirt(0.12f, 0.07f, 0.04f, 0.35f);
		const FLinearColor Dust(0.45f, 0.22f, 0.11f, 0.3f);
		P(Box, FVector(0, 0, 0.6f), FVector(BuildExtent.X, 60, 0.6f), R0, Dust);
		P(Box, FVector(-BuildExtent.X * 0.2f, 10, 0.8f), FVector(BuildExtent.X * 0.3f, 30, 0.6f), FRotator(0, 12, 0), Dirt);
		P(Box, FVector(BuildExtent.X * 0.3f, -15, 0.9f), FVector(40, 25, 0.6f), FRotator(0, -30, 0), Dirt);
		P(Box, FVector(BuildExtent.X * 0.1f, 32.0f, 25.0f), FVector(30, 0.6f, 50), FRotator(0, 0, 0), Dirt);          // wall streak
		break;
	}

	// ------------------------------------------------------------------ vehicles
	// ------------------------------------------------------------------ surface POIs
	case EMarsPropKind::VehicleBay:
	{
		// RV-1 vehicle bay: sintered-regolith slab, hazard border, parking box with chevrons, a charging
		// pylon with a hanging umbilical, wheel chocks, two light masts.
		const FLinearColor Slab(0.2f, 0.19f, 0.18f);
		P(Box, FVector(0, 0, 6), FVector(1500, 1000, 12), R0, Slab);
		for (int32 s = -1; s <= 1; s += 2)
		{
			P(Box, FVector(0, s * 480.0f, 13), FVector(1460, 30, 2), R0, ScaleRGB(Yellow, 0.8f));
			P(Box, FVector(s * 730.0f, 0, 13), FVector(30, 990, 2), R0, ScaleRGB(Yellow, 0.8f));
			P(Box, FVector(0, s * 230.0f, 13), FVector(900, 12, 2), R0, ScaleRGB(FLinearColor::White, 0.8f));   // parking box
		}
		for (int32 c = 0; c < 4; ++c)
		{
			P(Box, FVector(-300.0f + c * 180.0f, 0, 14), FVector(80, 16, 2), FRotator(0, 35, 0), ScaleRGB(Yellow, 0.8f));    // chevrons
			P(Box, FVector(-300.0f + c * 180.0f, 30, 14), FVector(80, 16, 2), FRotator(0, -35, 0), ScaleRGB(Yellow, 0.8f));
		}
		// Charging pylon at the head of the box.
		P(Box, FVector(-560, -330, 110), FVector(60, 60, 220), R0, FLinearColor(0.55f, 0.56f, 0.6f));
		P(Box, FVector(-528, -330, 170), FVector(4, 40, 30), R0, ScreenGreen, 2.5f);
		P(Box, FVector(-560, -330, 225), FVector(70, 70, 10), R0, Yellow);                                       // cap, on the pylon
		P(Cyl, FVector(-480, -300, 120), FVector(8, 8, 180), FRotator(40, 30, 0), Dark);                         // umbilical
		P(Sph, FVector(-560, -330, 236), FVector(14, 14, 14), R0, Green, 10.0f, TEXT("Blink"));
		for (int32 s = -1; s <= 1; s += 2)
		{
			P(Box, FVector(420, s * 160.0f, 18), FVector(40, 60, 24), FRotator(0, 0, 0), Yellow);               // chocks
			P(Cyl, FVector(600, s * 430.0f, 300), FVector(10, 10, 600), R0, FLinearColor(0.7f, 0.7f, 0.72f)); // light masts
			P(Box, FVector(590, s * 430.0f, 600), FVector(40, 70, 24), FRotator(-20, 0, 0), FLinearColor(1.0f, 0.95f, 0.85f), 8.0f);
		}
		break;
	}

	case EMarsPropKind::RelaySatellite:
	{
		// Crashed relay R-3: gold-foil bus nose-down in its own impact scar, one array snapped off.
		P(Cyl, FVector(0, 0, -20), FVector(2600, 2600, 30), R0, FLinearColor(0.12f, 0.07f, 0.05f));                  // scorch scar
		P(Box, FVector(0, 0, 160), FVector(360, 260, 260), FRotator(18, 25, 12), Gold);
		P(Box, FVector(0, 0, 160), FVector(370, 140, 140), FRotator(18, 25, 12), Dark);                              // radiator belt
		P(Box, FVector(-60, 380, 120), FVector(140, 600, 8), FRotator(5, 25, -28), FLinearColor(0.08f, 0.12f, 0.35f)); // solar wing
		for (int32 i = 0; i < 6; ++i)
		{
			P(Box, FVector(-60, 160 + i * 80.0f, 128), FVector(142, 3, 9), FRotator(5, 25, -28), Steel);
		}
		P(Box, FVector(520, -350, 15), FVector(130, 520, 8), FRotator(2, 70, 6), FLinearColor(0.08f, 0.12f, 0.35f));  // snapped wing
		P(Sph, FVector(180, -120, 330), FVector(260, 260, 70), FRotator(30, 25, 0), FLinearColor(0.85f, 0.85f, 0.82f)); // dish
		P(Cyl, FVector(150, -100, 280), FVector(10, 10, 140), FRotator(30, 25, 0), Steel);
		P(Cyl, FVector(-200, 100, 300), FVector(8, 8, 260), FRotator(-20, 25, 15), Steel);                          // boom
		P(Sph, FVector(-200, 100, 300) + FRotator(-20, 25, 15).RotateVector(FVector(0, 0, 134)), FVector(18, 18, 18), R0, Red, 12.0f, TEXT("Blink"));   // black-box beacon, on the boom tip
		for (int32 i = 0; i < 9; ++i)
		{
			const float A = i * 0.7f;
			P(Box, FVector(FMath::Cos(A) * (400 + i * 60.0f), FMath::Sin(A) * (400 + i * 60.0f), 10), FVector(40 + i * 6.0f, 30, 20), FRotator(i * 13.0f, i * 40.0f, i * 7.0f), i % 2 ? Gold : Hull);
		}
		break;
	}

	case EMarsPropKind::IceDrillRig:
	{
		// Deep ice-core drill: lattice derrick, drill string, tanks, generator, core racks, flood lights.
		const float H = 1500.0f;
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(Box, FVector(x * 160.0f, y * 160.0f, H * 0.5f), FVector(18, 18, H), FRotator(-x * 3.0f, 0, y * 3.0f), ScaleRGB(Orange, 0.85f));
			}
		}
		for (float Z = 150.0f; Z < H; Z += 220.0f)
		{
			const float In = 160.0f - Z * 0.02f;
			P(Box, FVector(0, In, Z), FVector(In * 2.0f, 10, 10), R0, ScaleRGB(Orange, 0.7f));
			P(Box, FVector(0, -In, Z), FVector(In * 2.0f, 10, 10), R0, ScaleRGB(Orange, 0.7f));
			P(Box, FVector(In, 0, Z), FVector(10, In * 2.0f, 10), R0, ScaleRGB(Orange, 0.7f));
			P(Box, FVector(-In, 0, Z), FVector(10, In * 2.0f, 10), R0, ScaleRGB(Orange, 0.7f));
			P(Box, FVector(0, In, Z + 110.0f), FVector(In * 2.3f, 6, 6), FRotator(45, 0, 0), Steel);
		}
		P(Box, FVector(0, 0, H), FVector(240, 240, 60), R0, Hull);                                                  // crown block
		P(Sph, FVector(0, 0, H + 42.0f), FVector(26, 26, 26), R0, Red, 12.0f, TEXT("Blink"));                     // on the crown block
		P(Cyl, FVector(0, 0, H * 0.45f), FVector(30, 30, H * 0.9f), R0, Steel);                                     // drill string
		P(Box, FVector(0, 0, 60), FVector(420, 420, 40), R0, Dark);                                                 // drill floor
		P(Cyl, FVector(0, 0, 10), FVector(120, 120, 30), R0, FLinearColor(0.3f, 0.75f, 0.95f), 3.0f);              // borehole glow (brine)
		for (int32 t = 0; t < 3; ++t)
		{
			P(Cyl, FVector(-520.0f, -200.0f + t * 200.0f, 170.0f), FVector(170, 170, 340), R0, White);              // tanks, on the ground
			P(Cyl, FVector(-520.0f, -200.0f + t * 200.0f, 200.0f), FVector(174, 174, 14), R0, Orange);
		}
		P(Box, FVector(500, -250, 110), FVector(260, 180, 220), R0, Olive);                                          // generator
		P(Box, FVector(500, -250, 230), FVector(200, 140, 20), R0, Dark);
		for (int32 r = 0; r < 5; ++r)
		{
			P(Cyl, FVector(450.0f + r * 30.0f, 260.0f, 120.0f), FVector(14, 14, 220), FRotator(0, 0, 8), FLinearColor(0.6f, 0.9f, 1.0f, 0.55f), 1.5f); // ice cores
		}
		P(Box, FVector(510, 260, 15), FVector(220, 80, 30), R0, Steel);
		for (int32 L = 0; L < 2; ++L)
		{
			P(Box, FVector(L ? 200.0f : -200.0f, 200.0f, H * 0.7f), FVector(30, 50, 30), R0, FLinearColor::White, 14.0f); // floodlights
		}
		break;
	}

	case EMarsPropKind::AbandonedOutpost:
	{
		// ARES-III: half-buried hab can, collapsed antenna, dust-drowned solar field.
		P(Cyl, FVector(0, 0, 120), FVector(420, 420, 900), FRotator(90, 0, 0), FLinearColor(0.7f, 0.68f, 0.64f));
		for (int32 i = 0; i < 5; ++i)
		{
			P(Cyl, FVector(-360.0f + i * 180.0f, 0, 120), FVector(428, 428, 12), FRotator(90, 0, 0), ScaleRGB(Hull, 0.5f));
		}
		P(Box, FVector(470, 0, 120), FVector(40, 180, 220), R0, Dark);                                              // airlock door
		P(Box, FVector(492, 0, 150), FVector(4, 120, 8), R0, Orange, 1.0f);
		P(Box, FVector(0, 0, -40), FVector(1200, 700, 160), FRotator(0, 0, 3), Regolith);                           // dune burying it
		P(Box, FVector(-200, 260, 60), FVector(500, 300, 120), FRotator(8, 20, -10), ScaleRGB(Regolith, 1.1f));
		P(Cyl, FVector(-300, -380, 215), FVector(14, 14, 700), FRotator(55, 0, 20), Steel);                         // fallen mast, its foot in the dune
		P(Sph, FVector(-520, -560, 60), FVector(200, 200, 50), FRotator(70, 0, 30), FLinearColor(0.75f, 0.75f, 0.72f));
		for (int32 i = 0; i < 6; ++i)
		{
			P(Box, FVector(700.0f + (i % 3) * 260.0f, -400.0f + (i / 3) * 300.0f, 60.0f), FVector(220, 160, 6), FRotator(25, 0, (i % 2) ? 8.0f : -6.0f), FLinearColor(0.08f, 0.12f, 0.3f));
			P(Box, FVector(700.0f + (i % 3) * 260.0f, -400.0f + (i / 3) * 300.0f, 30.0f), FVector(8, 8, 60), R0, Steel);
		}
		P(Box, FVector(300, 211, 120), FVector(120, 4, 40), R0, ScaleRGB(Red, 0.6f));                                        // faded ID band, on the hull side
		break;
	}

	case EMarsPropKind::BasaltColumns:
	{
		FRandomStream Rng(static_cast<int32>(BuildExtent.X * 7.0f + BuildExtent.Y));
		const int32 N = 9 + Rng.RandRange(0, 6);
		for (int32 i = 0; i < N; ++i)
		{
			const float A = Rng.FRandRange(0.0f, 2.0f * PI);
			const float R = Rng.FRandRange(0.0f, 420.0f);
			const float Ht = Rng.FRandRange(250.0f, 1300.0f) * (1.0f - R / 900.0f);
			const float Dm = Rng.FRandRange(90.0f, 170.0f);
			const FLinearColor Rock = FLinearColor(0.14f, 0.12f, 0.12f) * Rng.FRandRange(0.8f, 1.2f);
			const FVector Pos(FMath::Cos(A) * R, FMath::Sin(A) * R, Ht * 0.5f - 40.0f);
			P(Cyl, Pos, FVector(Dm, Dm, Ht), FRotator(Rng.FRandRange(-6.0f, 6.0f), 0, Rng.FRandRange(-6.0f, 6.0f)), Rock);
			P(Cyl, Pos + FVector(0, 0, Ht * 0.5f), FVector(Dm * 0.9f, Dm * 0.9f, 10.0f), R0, ScaleRGB(Regolith, 0.8f));      // dust cap
		}
		break;
	}

	case EMarsPropKind::SurveyBeaconMast:
		P(Cyl, FVector(0, 0, 300), FVector(14, 14, 600), R0, Steel);
		P(Box, FVector(0, 0, 20), FVector(120, 120, 40), R0, Dark);
		P(Box, FVector(20, 0, 200), FVector(10, 140, 90), FRotator(-30, 0, 0), FLinearColor(0.08f, 0.12f, 0.35f));    // solar panel, on the mast
		P(Box, FVector(0, 8, 420), FVector(40, 2, 60), R0, Orange, 1.5f);                                            // ID plate
		P(Sph, FVector(0, 0, 610), FVector(24, 24, 24), R0, BuildTint, 14.0f, TEXT("Blink"));
		break;

	case EMarsPropKind::NavArrow:
	{
		// Wall-mounted, faces +Y. Backing plate + glowing chevron arrow + colour bar.
		const float Dir = BuildExtent.X < 0.0f ? -1.0f : 1.0f;
		const float Len = 70.0f;
		P(Box, FVector(0, 0, 0), FVector(Len + 16.0f, 1.5f, 22.0f), R0, FLinearColor(0.03f, 0.03f, 0.035f));
		P(Box, FVector(-Dir * 6.0f, 1.2f, 0), FVector(Len - 22.0f, 1.0f, 5.0f), R0, BuildTint, 9.0f);
		P(Box, FVector(Dir * (Len * 0.5f - 12.0f), 1.3f, 4.6f), FVector(18.0f, 1.0f, 5.0f), FRotator(0, 0, 0) + FRotator(-Dir * 40.0f, 0, 0), BuildTint, 9.0f);
		P(Box, FVector(Dir * (Len * 0.5f - 12.0f), 1.3f, -4.6f), FVector(18.0f, 1.0f, 5.0f), FRotator(Dir * 40.0f, 0, 0), BuildTint, 9.0f);
		P(Box, FVector(0, 1.0f, -10.0f), FVector(Len + 16.0f, 1.0f, 1.5f), R0, ScaleRGB(BuildTint, 0.6f), 3.0f);
		break;
	}

	case EMarsPropKind::Asteroid:
	{
		// Lumpy carbonaceous rock (deterministic per position): overlapping squashed spheres.
		FRandomStream Rng(static_cast<int32>(BuildExtent.X * 13.0f + BuildExtent.Y * 7.0f) + 11);
		const int32 N = 6 + Rng.RandRange(0, 4);
		for (int32 i = 0; i < N; ++i)
		{
			const FVector Off = FMath::VRand() * Rng.FRandRange(0.0f, 900.0f);
			const float R = Rng.FRandRange(900.0f, 1700.0f);
			const FLinearColor Rock = FLinearColor(0.22f, 0.19f, 0.17f) * Rng.FRandRange(0.7f, 1.2f);
			P(Sph, Off, FVector(R, R * Rng.FRandRange(0.6f, 1.0f), R * Rng.FRandRange(0.6f, 1.0f)), FRotator(Rng.FRandRange(0.0f, 360.0f), Rng.FRandRange(0.0f, 360.0f), 0), Rock);
		}
		for (int32 i = 0; i < 5; ++i)
		{
			P(Cyl, FMath::VRand() * 1100.0f, FVector(300, 300, 80), FRotator(Rng.FRandRange(0.0f, 180.0f), 0, Rng.FRandRange(0.0f, 180.0f)), FLinearColor(0.1f, 0.09f, 0.08f)); // craters
		}
		break;
	}

	case EMarsPropKind::ScienceBuoy:
		P(Cyl, FVector(0, 0, 0), FVector(180, 180, 260), R0, FLinearColor(0.8f, 0.8f, 0.78f));
		P(Cyl, FVector(0, 0, 140), FVector(200, 200, 20), R0, Gold);
		P(Box, FVector(0, 345, 0), FVector(120, 520, 6), R0, FLinearColor(0.08f, 0.12f, 0.35f));                    // solar wings, on the body
		P(Box, FVector(0, -345, 0), FVector(120, 520, 6), R0, FLinearColor(0.08f, 0.12f, 0.35f));
		P(Cyl, FVector(0, 0, 300), FVector(8, 8, 300), R0, Steel);
		P(Sph, FVector(0, 0, 460), FVector(40, 40, 40), R0, Cyan, 14.0f, TEXT("Blink"));
		P(Box, FVector(92, 0, 20), FVector(4, 80, 60), R0, Orange, 1.5f);
		break;

	case EMarsPropKind::DerelictStation:
	{
		// Supply tug "Kestrel": twin pressure modules on a truss, torn solar wings, docking ring.
		const FLinearColor Hullc(0.62f, 0.62f, 0.6f);
		P(Cyl, FVector(0, 0, 0), FVector(600, 600, 2400), FRotator(90, 0, 0), Hullc);
		P(Cyl, FVector(-1700, 0, 0), FVector(500, 500, 1200), FRotator(90, 0, 0), ScaleRGB(Hullc, 0.8f));
		for (int32 i = 0; i < 6; ++i)
		{
			P(Cyl, FVector(-1100.0f + i * 400.0f, 0, 0), FVector(620, 620, 40), FRotator(90, 0, 0), Steel);
		}
		P(Box, FVector(-500, 0, 0), FVector(3200, 120, 120), R0, Steel);                                           // truss
		P(Box, FVector(-400, 1050, 0), FVector(500, 2000, 10), FRotator(0, 0, 8), FLinearColor(0.08f, 0.12f, 0.35f));   // intact wing, on the truss
		P(Box, FVector(-400, -1250, 200), FVector(500, 1500, 10), FRotator(0, 15, -25), FLinearColor(0.08f, 0.12f, 0.35f)); // torn wing
		P(Cyl, FVector(1235, 0, 0), FVector(420, 420, 80), FRotator(90, 0, 0), Dark);                              // docking ring, on the hull
		P(Cyl, FVector(1280, 0, 0), FVector(360, 360, 20), FRotator(90, 0, 0), Yellow, 2.0f);
		P(Sph, FVector(0, 0, 316), FVector(40, 40, 40), R0, Red, 12.0f, TEXT("Blink"));
		P(Box, FVector(300, 305, 0), FVector(800, 6, 80), R0, Orange, 1.0f);                                     // ID band
		P(Box, FVector(-2300, 0, 0), FVector(400, 300, 300), R0, Dark);                                          // reactor
		break;
	}

	case EMarsPropKind::DebrisContainer:
		P(Box, FVector(0, 0, 0), FVector(220, 160, 160), R0, FLinearColor(0.85f, 0.85f, 0.85f));
		P(Box, FVector(0, 0, 0), FVector(230, 30, 170), R0, Red, 2.0f);
		P(Box, FVector(0, 0, 0), FVector(230, 170, 30), R0, Red, 2.0f);
		P(Sph, FVector(0, 0, 93), FVector(24, 24, 24), R0, Green, 12.0f, TEXT("Blink"));                      // beacon, on the lid
		break;

	case EMarsPropKind::StarField:
	{
		// Shell of point stars around the orbital zone (radius = Extent.X).
		FRandomStream Rng(424242);
		const float R = BuildExtent.X;
		for (int32 i = 0; i < 260; ++i)
		{
			const FVector Dir = FVector(Rng.FRandRange(-1.0f, 1.0f), Rng.FRandRange(-1.0f, 1.0f), Rng.FRandRange(-0.6f, 1.0f)).GetSafeNormal();
			const float Size = Rng.FRandRange(500.0f, 1600.0f) * (Rng.FRand() < 0.08f ? 2.5f : 1.0f);
			const FLinearColor Tint = Rng.FRand() < 0.2f ? FLinearColor(1.0f, 0.8f, 0.6f) : FLinearColor(0.8f, 0.88f, 1.0f);
			P(Sph, Dir * R, FVector(Size), R0, Tint, Rng.FRandRange(20.0f, 60.0f));
		}
		break;
	}

	case EMarsPropKind::CeilingChamfer:
	{
		// Origin on the wall/ceiling corner line; the panel slopes down and into the room (+Y).
		const float Len = BuildExtent.X;
		const float Sz = BuildExtent.Y;           // leg length of the 45-degree chamfer
		const FLinearColor Gun(0.24f, 0.25f, 0.27f);
		const FVector Mid(0.0f, Sz * 0.5f, -Sz * 0.5f);
		const FRotator Slope(0.0f, 0.0f, 45.0f);
		P(Box, Mid, FVector(Len, Sz * 1.414f, 4.0f), Slope, Gun);
		// Recessed sub-panels with dark seams and bolt heads (reference: chunky gunmetal plating).
		for (float X = -Len * 0.5f + 70.0f; X < Len * 0.5f - 40.0f; X += 140.0f)
		{
			P(Box, Mid + FVector(X, -1.5f, -1.5f), FVector(120.0f, Sz * 1.1f, 1.0f), Slope, ScaleRGB(Gun, 0.75f));
			P(Box, Mid + FVector(X + 64.0f, -2.0f, -2.0f), FVector(6.0f, Sz * 1.3f, 1.5f), Slope, Dark);
		}
		// Sector light strip along the lower edge of the chamfer.
		P(Box, FVector(0.0f, Sz - 2.0f, -Sz + 1.0f), FVector(Len - 10.0f, 3.0f, 2.5f), R0, BuildTint, 7.0f);
		break;
	}

	case EMarsPropKind::CeilingLight:
	{
		// Octagonal recessed fixture (origin on the ceiling, hangs down).
		P(Cyl, FVector(0, 0, -2.0f), FVector(70.0f, 70.0f, 4.0f), R0, FLinearColor(0.18f, 0.18f, 0.2f));
		for (int32 i = 0; i < 8; ++i)
		{
			const float A = i * PI / 4.0f;
			P(Box, FVector(FMath::Cos(A) * 30.0f, FMath::Sin(A) * 30.0f, -4.5f), FVector(26.0f, 5.0f, 3.0f), FRotator(0, FMath::RadiansToDegrees(A) + 90.0f, 0), Dark);
		}
		P(Cyl, FVector(0, 0, -5.0f), FVector(50.0f, 50.0f, 2.0f), R0, FLinearColor(1.0f, 0.97f, 0.9f), 9.0f);
		break;
	}

	case EMarsPropKind::FloorRunner:
	{
		const float Len = BuildExtent.X, Wd = BuildExtent.Y;
		const FLinearColor Plate(0.2f, 0.21f, 0.22f);
		P(Box, FVector(0, 0, 0.8f), FVector(Len, Wd, 1.6f), R0, Plate);
		// Diamond-plate texture: rows of small raised lozenges.
		for (float X = -Len * 0.5f + 20.0f; X < Len * 0.5f; X += 40.0f)
		{
			for (float Y = -Wd * 0.5f + 24.0f; Y < Wd * 0.5f - 20.0f; Y += 32.0f)
			{
				P(Box, FVector(X, Y, 1.7f), FVector(15.0f, 4.0f, 0.4f), FRotator(0, ((FMath::RoundToInt(X / 40.0f) + FMath::RoundToInt(Y / 32.0f)) % 2) ? 45.0f : -45.0f, 0), ScaleRGB(Plate, 1.12f));
			}
		}
		// Grated edges.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(Box, FVector(0, Side * (Wd * 0.5f + 9.0f), 0.6f), FVector(Len, 18.0f, 1.2f), R0, Dark);
			for (float X = -Len * 0.5f + 8.0f; X < Len * 0.5f; X += 16.0f)
			{
				P(Box, FVector(X, Side * (Wd * 0.5f + 9.0f), 1.3f), FVector(3.0f, 16.0f, 0.6f), R0, ScaleRGB(Plate, 0.9f));
			}
			P(Box, FVector(0, Side * (Wd * 0.5f + 19.0f), 1.0f), FVector(Len, 1.5f, 1.0f), R0, ScaleRGB(Yellow, 0.6f), 0.5f);
		}
		break;
	}

	case EMarsPropKind::CircuitBox:
		// Faces +Y (mounted on a wall). Reference: grey box with a 3x4 LED matrix and a label plate.
		P(Box, FVector(0, 4.0f, 0), FVector(30.0f, 8.0f, 42.0f), R0, FLinearColor(0.3f, 0.31f, 0.33f));
		P(Box, FVector(0, 8.2f, 0), FVector(26.0f, 0.6f, 38.0f), R0, Dark);
		for (int32 r = 0; r < 4; ++r)
		{
			for (int32 c = 0; c < 3; ++c)
			{
				const bool bAlt = (r + c) % 3 == 0;
				P(Box, FVector(-7.0f + c * 7.0f, 8.8f, 10.0f - r * 7.0f), FVector(4.0f, 0.6f, 4.0f), R0, bAlt ? FLinearColor(0.2f, 0.4f, 1.0f) : BuildTint, 6.0f, (r + c) % 4 == 0 ? FName(TEXT("Blink")) : FName());
			}
		}
		P(Box, FVector(0, 8.8f, -16.0f), FVector(20.0f, 0.6f, 4.0f), R0, Yellow, 0.4f);
		P(Cyl, FVector(0, 4.0f, -26.0f), FVector(4.0f, 4.0f, 12.0f), R0, Dark);                // conduit down
		break;

	case EMarsPropKind::PaddedPanels:
	{
		// Faces +Y. Rounded white quilted panels (med-bay reference) on a steel frame.
		const float Len = BuildExtent.X, Ht = BuildExtent.Z;
		const FLinearColor Pad(0.86f, 0.87f, 0.88f);
		P(Box, FVector(0, 1.0f, Ht * 0.5f + 20.0f), FVector(Len, 2.0f, Ht), R0, FLinearColor(0.5f, 0.52f, 0.55f));
		for (float X = -Len * 0.5f + 55.0f; X <= Len * 0.5f - 55.0f; X += 110.0f)
		{
			for (int32 Row = 0; Row < 2; ++Row)
			{
				const float Z = 20.0f + Ht * (0.27f + 0.5f * Row);
				P(Box, FVector(X, 5.0f, Z), FVector(100.0f, 7.0f, Ht * 0.44f), R0, Pad);
				P(Sph, FVector(X, 7.5f, Z), FVector(96.0f, 4.0f, Ht * 0.40f), R0, Pad * 1.02f);   // soft bulge
			}
		}
		P(Box, FVector(0, 4.0f, 10.0f), FVector(Len, 6.0f, 20.0f), R0, FLinearColor(0.35f, 0.36f, 0.38f));    // kick plate
		P(Box, FVector(0, 6.0f, Ht * 0.52f + 20.0f), FVector(Len, 1.0f, 3.0f), R0, BuildTint, 4.0f);           // light line
		break;
	}

	case EMarsPropKind::HydroponicRack:
	{
		// Faces +X. Three trays of leafy crops under violet UV bars, water lines, frame.
		const float L = 180.0f, Wd = 70.0f;
		for (int32 x = -1; x <= 1; x += 2)
		{
			for (int32 y = -1; y <= 1; y += 2)
			{
				P(Box, FVector(x * (L * 0.5f - 3.0f), y * (Wd * 0.5f - 3.0f), 100.0f), FVector(5.0f, 5.0f, 200.0f), R0, Steel);
			}
		}
		for (int32 t = 0; t < 3; ++t)
		{
			const float Z = 30.0f + t * 60.0f;
			P(Box, FVector(0, 0, Z), FVector(L, Wd, 8.0f), R0, FLinearColor(0.85f, 0.86f, 0.88f));       // tray
			P(Box, FVector(0, 0, Z + 4.5f), FVector(L - 10.0f, Wd - 10.0f, 1.0f), R0, FLinearColor(0.05f, 0.08f, 0.12f)); // nutrient film
			P(Box, FVector(0, 0, Z + 5.2f), FVector(L - 14.0f, Wd - 14.0f, 0.6f), R0, FLinearColor(0.88f, 0.88f, 0.86f)); // raft board (the crops are grown at BeginPlay)
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				P(Box, FVector(0, Side * (Wd * 0.5f - 1.0f), Z + 7.5f), FVector(L, 2.0f, 5.0f), R0, FLinearColor(0.78f, 0.79f, 0.8f));   // tray lip
			}
			P(Box, FVector(0, 0, Z + 46.0f), FVector(L - 12.0f, 6.0f, 2.0f), R0, FLinearColor(0.6f, 0.25f, 1.0f), 9.0f);  // UV bar
			// Hung from the tray above (or the top frame) on two drop rods - it used to hover on nothing.
			const float Above = t < 2 ? Z + 56.0f : 200.0f;
			for (const float Hx : { -L * 0.3f, L * 0.3f })
			{
				P(Box, FVector(Hx, 0, (Z + 47.0f + Above) * 0.5f), FVector(2.0f, 2.0f, Above - Z - 47.0f + 0.5f), R0, Steel);
			}
			P(Cyl, FVector(0, Wd * 0.5f - 4.0f, Z + 10.0f), FVector(3.0f, 3.0f, L), FRotator(90.0f, 0, 0), FLinearColor(0.2f, 0.45f, 0.9f)); // water line
		}
		P(Box, FVector(0, 0, 203.0f), FVector(L, Wd, 6.0f), R0, Steel);                                           // top frame, on the posts
		P(Box, FVector(L * 0.5f + 0.5f, 0, 198.0f), FVector(1.0f, 30.0f, 10.0f), R0, ScreenGreen, 2.0f);         // tray monitor, on the frame
		break;
	}

	case EMarsPropKind::NavSignPanel:
		// Faces +Y. Dark board with a tinted frame.
		P(Box, FVector(0, 1.0f, 0), FVector(BuildExtent.X, 2.0f, BuildExtent.Z), R0, FLinearColor(0.02f, 0.02f, 0.025f));
		P(Box, FVector(0, 2.2f, BuildExtent.Z * 0.5f - 1.0f), FVector(BuildExtent.X, 0.6f, 2.0f), R0, BuildTint, 5.0f);
		P(Box, FVector(0, 2.2f, -BuildExtent.Z * 0.5f + 1.0f), FVector(BuildExtent.X, 0.6f, 2.0f), R0, BuildTint, 5.0f);
		break;

	case EMarsPropKind::NavChevronUp:
		// Faces +Y. "^" made of two glowing bars.
		P(Box, FVector(-3.2f, 2.6f, 0), FVector(2.2f, 0.6f, 9.0f), FRotator(-35.0f, 0, 0), BuildTint, 9.0f);
		P(Box, FVector(3.2f, 2.6f, 0), FVector(2.2f, 0.6f, 9.0f), FRotator(35.0f, 0, 0), BuildTint, 9.0f);
		break;

	case EMarsPropKind::SuitMannequin:
	{
		// MCP EVA suit on a display stand, facing +X, in a relaxed stance: hard upper torso over soft fabric limbs,
		// bearing rings and rubber bellows at every joint, elbows a little bent, gloved hands, ribbed boots, a PLSS
		// backpack with its umbilicals to the chest unit, and a bubble helmet with a gold sun visor and worklights.
		// Colour comes from fabric, hardware and patches; the only light is the helmet lamps and a dim chest readout.
		const FLinearColor SmFabric(0.78f, 0.77f, 0.73f);
		const FLinearColor SmShade(0.63f, 0.62f, 0.59f);
		const FLinearColor SmShell(0.85f, 0.85f, 0.83f);
		const FLinearColor SmRing(0.5f, 0.52f, 0.55f);
		const FLinearColor SmRubber(0.06f, 0.06f, 0.065f);
		const FLinearColor SmBlue(0.12f, 0.24f, 0.5f);
		const FLinearColor SmRed(0.55f, 0.12f, 0.1f);
		const FLinearColor SmVisor(0.36f, 0.24f, 0.06f);
		const FLinearColor SmUnit(0.33f, 0.34f, 0.36f);
		const FVector SmUp(0.0f, 0.0f, 1.0f);
		auto Limb = [&](const FVector& A, const FVector& B, float D, const FLinearColor& C)
		{
			const FVector Dir = B - A;
			P(Cyl, (A + B) * 0.5f, FVector(D, D, Dir.Size()), FRotationMatrix::MakeFromZ(Dir).Rotator(), C);
		};
		auto Ring = [&](const FVector& At, const FVector& Axis, float D, float T, const FLinearColor& C)
		{
			P(Cyl, At, FVector(D, D, T), FRotationMatrix::MakeFromZ(Axis).Rotator(), C);
		};

		// Display stand: weighted disc on three levelling feet, a post up the back into the PLSS hard point.
		P(Cyl, FVector(0, 0, 2.0f), FVector(72.0f, 72.0f, 3.0f), R0, Dark);
		P(Cyl, FVector(0, 0, 3.8f), FVector(60.0f, 60.0f, 0.8f), R0, SmUnit);
		for (int32 f = 0; f < 3; ++f)
		{
			const float A = FMath::DegreesToRadians(30.0f + f * 120.0f);
			P(Cyl, FVector(FMath::Cos(A) * 30.0f, FMath::Sin(A) * 30.0f, 0.4f), FVector(7.0f, 7.0f, 0.8f), R0, SmRubber);
		}
		Limb(FVector(-27.0f, 0, 4.0f), FVector(-27.0f, 0, 126.0f), 5.0f, Steel);
		P(Box, FVector(-23.0f, 0, 128.0f), FVector(10.0f, 9.0f, 7.0f), R0, Steel);

		// Legs: ribbed boots, ankle bearings, tapered lower legs, knee bellows and pads, thighs, hip bearings.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const float Y = Side * 11.0f;
			P(Box, FVector(3.0f, Y, 1.6f), FVector(31.0f, 13.5f, 3.2f), R0, SmRubber);                               // sole
			for (int32 k = 0; k < 5; ++k)
			{
				P(Box, FVector(-9.0f + k * 5.5f, Y, 0.4f), FVector(1.6f, 13.6f, 0.9f), R0, ScaleRGB(SmRubber, 1.6f));  // tread
			}
			P(Box, FVector(0.5f, Y, 8.0f), FVector(24.0f, 12.5f, 10.0f), R0, SmShade);                               // boot upper
			P(Sph, FVector(12.5f, Y, 6.5f), FVector(12.0f, 12.5f, 8.5f), R0, SmShade);                               // toe cap
			P(Box, FVector(-10.0f, Y, 7.5f), FVector(5.0f, 12.0f, 11.0f), R0, SmShade);                              // heel counter
			P(Box, FVector(8.0f, Y, 12.4f), FVector(9.0f, 5.5f, 0.6f), FRotator(-22.0f, 0, 0), SmBlue);               // lacing panel
			Ring(FVector(0, Y, 16.0f), SmUp, 12.8f, 2.6f, SmRing);                                                    // ankle bearing
			Limb(FVector(0, Y, 17.0f), FVector(0.6f, Y, 34.0f), 12.6f, SmFabric);
			Limb(FVector(0.6f, Y, 34.0f), FVector(1.2f, Y, 50.0f), 14.0f, SmFabric);
			for (int32 r = 0; r < 4; ++r)
			{
				Ring(FVector(1.4f, Y, 51.0f + r * 2.2f), SmUp, r % 2 ? 14.8f : 16.2f, 1.8f, SmRubber);                // knee bellows
			}
			P(Sph, FVector(8.4f, Y, 55.0f), FVector(7.0f, 11.0f, 10.0f), R0, SmShade);                               // knee pad
			Limb(FVector(1.2f, Y, 59.0f), FVector(0, Y * 1.05f, 90.0f), 17.0f, SmFabric);                             // thigh
			P(Box, FVector(8.3f, Y, 74.0f), FVector(0.3f, 0.7f, 24.0f), R0, SmShade);                                // restraint seam
			Ring(FVector(0, Y * 1.05f, 92.0f), SmUp, 19.0f, 3.0f, SmRing);                                            // hip bearing
		}

		// Lower torso (brief), waist bearing, hard upper torso, chest display & control module, umbilicals.
		P(Cyl, FVector(0, 0, 99.0f), FVector(24.0f, 40.0f, 14.0f), R0, SmFabric);
		P(Cyl, FVector(0, 0, 107.0f), FVector(27.0f, 39.0f, 3.0f), R0, SmRing);
		P(Sph, FVector(0, 0, 129.0f), FVector(32.0f, 44.0f, 46.0f), R0, SmShell);
		P(Box, FVector(10.5f, 0, 131.0f), FVector(8.0f, 30.0f, 24.0f), R0, SmShell);
		P(Box, FVector(16.5f, 0, 127.0f), FVector(9.0f, 22.0f, 12.0f), R0, SmUnit);                                  // DCM
		for (int32 k = -1; k <= 1; ++k)
		{
			P(Cyl, FVector(21.6f, k * 6.0f, 125.0f), FVector(2.6f, 2.6f, 1.6f), AlongX, Dark);                         // DCM knobs
		}
		P(Box, FVector(21.3f, 3.0f, 130.5f), FVector(0.4f, 9.0f, 3.6f), R0, ScreenGreen, 0.5f);                       // dim readout
		P(Cyl, FVector(16.0f, 15.0f, 118.0f), FVector(3.2f, 3.2f, 2.4f), AlongX, SmRed);                            // purge valve
		Limb(FVector(15.0f, -10.0f, 123.0f), FVector(10.0f, -17.0f, 109.0f), 3.0f, SmBlue);                         // umbilicals
		Limb(FVector(15.0f, 10.0f, 123.0f), FVector(10.0f, 17.0f, 109.0f), 3.0f, SmRed);
		P(Box, FVector(14.7f, -9.0f, 139.0f), FVector(0.4f, 11.0f, 2.6f), R0, FLinearColor(0.9f, 0.9f, 0.87f));      // name tag, on the chest plate
		P(Box, FVector(14.9f, -9.5f, 139.2f), FVector(0.1f, 7.5f, 0.7f), R0, Dark);

		// PLSS backpack: rounded top, cooling vents, antenna stub.
		P(Box, FVector(-26.0f, 0, 133.0f), FVector(20.0f, 40.0f, 44.0f), R0, SmShell);
		P(Cyl, FVector(-26.0f, 0, 155.0f), FVector(20.0f, 20.0f, 40.0f), AlongY, SmShell);
		for (int32 v = 0; v < 4; ++v)
		{
			P(Box, FVector(-36.2f, 0, 128.0f + v * 4.5f), FVector(0.5f, 26.0f, 1.8f), R0, Dark);
		}
		Limb(FVector(-30.0f, 14.0f, 162.0f), FVector(-31.0f, 15.0f, 175.0f), 1.2f, SmRubber);

		// Arms: shoulder bearings and caps, upper arms, elbow bellows, forearms bent a little forward, wrist
		// bearings with the blue disconnect band, gauntlets and gloves with fingers.
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FVector Shoulder(0.0f, Side * 24.0f, 150.0f);
			const FVector Elbow(3.0f, Side * 28.5f, 122.0f);
			const FVector Wrist(12.0f, Side * 27.0f, 99.0f);
			const FVector UpperDir = (Elbow - Shoulder).GetSafeNormal();
			const FVector ForeDir = (Wrist - Elbow).GetSafeNormal();
			P(Sph, Shoulder + FVector(0, Side * 1.0f, 1.5f), FVector(17.0f, 17.0f, 17.0f), R0, SmFabric);
			Ring(Shoulder + UpperDir * 3.0f, UpperDir, 15.5f, 3.0f, SmRing);
			Limb(Shoulder + UpperDir * 4.0f, Elbow - UpperDir * 3.0f, 13.0f, SmFabric);
			for (int32 r = 0; r < 3; ++r)
			{
				Ring(Elbow + ForeDir * (r * 2.3f - 2.3f), (UpperDir + ForeDir).GetSafeNormal(), r % 2 ? 11.8f : 13.4f, 1.9f, SmRubber);
			}
			Limb(Elbow + ForeDir * 3.0f, Wrist - ForeDir * 1.5f, 12.0f, SmFabric);
			Ring(Wrist - ForeDir * 2.5f, ForeDir, 12.8f, 2.0f, SmBlue);
			Ring(Wrist, ForeDir, 12.4f, 2.6f, SmRing);
			Ring(Wrist + ForeDir * 2.5f, ForeDir, 13.4f, 3.6f, SmShade);                                              // gauntlet
			const FVector Palm = Wrist + ForeDir * 9.0f;
			P(Sph, Palm, FVector(9.0f, 6.5f, 11.0f), FRotationMatrix::MakeFromZ(ForeDir).Rotator(), SmShade);
			for (int32 Finger = 0; Finger < 4; ++Finger)
			{
				const FVector Base = Palm + ForeDir * 4.5f + FVector(-2.0f + Finger * 1.6f, 0.0f, 0.0f);
				Limb(Base, Base + ForeDir * 6.0f + FVector(1.5f, -Side * 0.6f, 0.0f), 2.1f, SmShade);
			}
			Limb(Palm + FVector(3.0f, -Side * 2.5f, 1.0f), Palm + FVector(6.5f, -Side * 3.5f, -2.5f), 2.3f, SmShade);  // thumb
		}
		// Patches: mission patch on the left shoulder, flag on the right.
		P(Cyl, FVector(3.0f, 31.5f, 138.0f), FVector(6.5f, 6.5f, 0.4f), FRotator(0, 0, 90), SmBlue);
		P(Cyl, FVector(3.0f, 31.7f, 138.0f), FVector(4.6f, 4.6f, 0.2f), FRotator(0, 0, 90), SmRed);
		P(Box, FVector(3.0f, -31.4f, 138.0f), FVector(6.5f, 0.3f, 4.0f), R0, FLinearColor(0.88f, 0.87f, 0.84f));
		P(Box, FVector(1.4f, -31.6f, 139.2f), FVector(3.0f, 0.2f, 1.6f), R0, SmBlue);
		P(Box, FVector(3.0f, -31.6f, 137.0f), FVector(6.4f, 0.2f, 0.7f), R0, SmRed);

		// Helmet: neck ring and seal, hard shell, gold sun visor, worklight pods, camera.
		P(Cyl, FVector(0, 0, 159.0f), FVector(30.0f, 30.0f, 4.0f), R0, SmRing);
		P(Cyl, FVector(0, 0, 161.8f), FVector(27.0f, 27.0f, 1.8f), R0, SmRubber);
		P(Sph, FVector(0, 0, 177.0f), FVector(31.0f, 31.0f, 33.0f), R0, SmShell);
		P(Sph, FVector(5.5f, 0, 175.5f), FVector(24.0f, 27.0f, 22.0f), R0, SmVisor);
		P(Box, FVector(1.0f, 0, 192.5f), FVector(16.0f, 6.0f, 2.4f), R0, SmUnit);                                    // visor track
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(Box, FVector(2.0f, Side * 16.5f, 185.0f), FVector(8.0f, 3.2f, 4.2f), R0, SmUnit);
			P(Cyl, FVector(6.2f, Side * 16.5f, 185.0f), FVector(2.6f, 2.6f, 0.6f), AlongX, FLinearColor(1.0f, 0.94f, 0.82f), 2.5f);
		}
		P(Box, FVector(-2.0f, 0, 194.0f), FVector(5.0f, 4.0f, 3.0f), R0, Dark);                                      // helmet camera
		break;
	}

	case EMarsPropKind::GeodesicDome:
	{
		// Triangulated greenhouse dome: tinted glass facets in a steel frame, a lit grow tower inside.
		const float R = BuildExtent.X;
		const FLinearColor Frame(0.3f, 0.31f, 0.33f);
		const FLinearColor Glass(0.35f, 0.75f, 0.65f, 0.28f);
		P(Cyl, FVector(0, 0, 10.0f), FVector(R * 2.08f, R * 2.08f, 20.0f), R0, Frame);                                  // base ring
		const int32 Rings = 5;
		for (int32 r = 0; r < Rings; ++r)
		{
			const float E0 = r * (HALF_PI / Rings), E1 = (r + 1) * (HALF_PI / Rings);
			const float Ec = 0.5f * (E0 + E1);
			const int32 Seg = FMath::Max(16 - r * 3, 5);
			for (int32 k = 0; k < Seg; ++k)
			{
				const float A = (k + (r % 2) * 0.5f) * 2.0f * PI / Seg;
				const FVector N(FMath::Cos(Ec) * FMath::Cos(A), FMath::Cos(Ec) * FMath::Sin(A), FMath::Sin(Ec));
				const FRotator Rot = FRotationMatrix::MakeFromX(N).Rotator();
				const float Wd = 2.0f * PI * R * FMath::Cos(Ec) / Seg;
				const float Ht = R * (E1 - E0);
				P(Box, N * R + FVector(0, 0, 20.0f), FVector(2.0f, Wd * 0.9f, Ht * 0.9f), Rot, Glass, 0.6f);
				// Frame struts: lower edge + one diagonal per facet.
				const FVector Low(FMath::Cos(E0) * FMath::Cos(A), FMath::Cos(E0) * FMath::Sin(A), FMath::Sin(E0));
				P(Box, Low * R + FVector(0, 0, 20.0f), FVector(5.0f, Wd, 5.0f), FRotationMatrix::MakeFromX(Low).Rotator(), Frame);
				P(Box, N * (R + 1.0f) + FVector(0, 0, 20.0f), FVector(4.0f, 4.0f, FMath::Sqrt(Wd * Wd + Ht * Ht) * 0.95f), Rot + FRotator(0, 0, 45.0f), Frame);
			}
		}
		P(Sph, FVector(0, 0, R + 15.0f), FVector(R * 0.22f, R * 0.22f, R * 0.12f), R0, Frame);                          // crown hub
		P(Sph, FVector(0, 0, R + 22.0f), FVector(16, 16, 16), R0, Red, 10.0f, TEXT("Blink"));
		// Grow tower inside.
		P(Cyl, FVector(0, 0, R * 0.45f), FVector(30, 30, R * 0.9f), R0, Steel);
		for (int32 t = 0; t < 4; ++t)
		{
			P(Cyl, FVector(0, 0, 60.0f + t * R * 0.18f), FVector(R * (0.9f - t * 0.15f), R * (0.9f - t * 0.15f), 10.0f), R0, FLinearColor(0.15f, 0.5f, 0.2f), 0.6f);
			P(Cyl, FVector(0, 0, 80.0f + t * R * 0.18f), FVector(R * 0.3f, R * 0.3f, 4.0f), R0, FLinearColor(0.6f, 0.25f, 1.0f), 6.0f);
		}
		break;
	}

	case EMarsPropKind::Buttress:
	{
		// Faces +X (away from the wall). Slanted armour plate from ground to wall top, foot block, bolts.
		const float H = BuildExtent.Z;
		const float D = H * 0.42f;
		const float Len = FMath::Sqrt(D * D + H * H);
		const float Angle = FMath::RadiansToDegrees(FMath::Atan2(D, H));
		P(Box, FVector(D * 0.5f, 0, H * 0.5f), FVector(16.0f, 46.0f, Len), FRotator(Angle, 0, 0), FLinearColor(0.28f, 0.29f, 0.31f));
		P(Box, FVector(D * 0.5f + 7.0f, 0, H * 0.5f), FVector(4.0f, 30.0f, Len * 0.92f), FRotator(Angle, 0, 0), FLinearColor(0.2f, 0.21f, 0.22f));
		P(Box, FVector(D - 10.0f, 0, 15.0f), FVector(40.0f, 60.0f, 30.0f), R0, FLinearColor(0.18f, 0.18f, 0.2f));
		P(Box, FVector(6.0f, 0, H * 0.5f), FVector(12.0f, 30.0f, H), R0, FLinearColor(0.25f, 0.26f, 0.28f));            // wall rib
		for (int32 b = 0; b < 4; ++b)
		{
			const float Z = H * (0.15f + 0.22f * b);
			P(Cyl, FVector(D * (1.0f - Z / H) * 1.0f + 9.0f, 14.0f, Z), FVector(5, 5, 3), FRotator(90.0f - Angle, 0, 0), Steel);
			P(Cyl, FVector(D * (1.0f - Z / H) * 1.0f + 9.0f, -14.0f, Z), FVector(5, 5, 3), FRotator(90.0f - Angle, 0, 0), Steel);
		}
		P(Box, FVector(D - 8.0f, 0, 32.0f), FVector(2.0f, 50.0f, 6.0f), R0, Yellow, 0.4f);
		break;
	}

	case EMarsPropKind::SolarArrayWing:
	{
		P(Cyl, FVector(0, 0, 90), FVector(14, 14, 180), R0, Steel);
		P(Box, FVector(0, 0, 8), FVector(60, 60, 16), R0, Dark);
		const FRotator Tilt(-28.0f, 0, 0);
		P(Box, FVector(0, 0, 185), FVector(260, 640, 6), Tilt, FLinearColor(0.06f, 0.09f, 0.25f));
		for (int32 i = -4; i <= 4; ++i)
		{
			P(Box, FVector(0, i * 70.0f, 188), FVector(262, 3, 2), Tilt, Steel);
		}
		for (int32 j = -1; j <= 1; ++j)
		{
			P(Box, FVector(j * 85.0f, 0, 188), FVector(3, 642, 2), Tilt, Steel);
		}
		P(Box, FVector(0, 0, 150), FVector(30, 30, 40), FRotator(0, 0, 0), Dark);                                       // tracker motor
		break;
	}

	case EMarsPropKind::ExtScrubber:
		P(Box, FVector(0, 0, 50), FVector(220, 140, 100), R0, FLinearColor(0.32f, 0.33f, 0.35f));
		for (int32 i = -1; i <= 1; i += 2)
		{
			P(Cyl, FVector(i * 55.0f, 0, 102), FVector(80, 80, 6), R0, Dark);
			if (USceneComponent* Fan = AddPivot(Parent, FVector(i * 55.0f, 0, 106) * S, R0, TEXT("Spin")))
			{
				for (int32 b = 0; b < 3; ++b)
				{
					if (UStaticMeshComponent* Blade = AddPart(Fan, Box, FVector::ZeroVector, FVector(70, 10, 2) * S, FRotator(0, b * 60.0f, 10.0f), Steel, SelfIllumination, false))
					{
						Parts.Add(Blade);
					}
				}
			}
		}
		for (int32 v = 0; v < 6; ++v)
		{
			P(Box, FVector(-90.0f + v * 36.0f, 71.0f, 50), FVector(24, 2, 70), R0, Dark);
		}
		P(Cyl, FVector(-120, 0, 40), FVector(18, 18, 120), FRotator(90, 0, 0), Steel);
		P(Box, FVector(0, -71.0f, 80), FVector(60, 2, 14), R0, Orange, 1.0f);
		break;

	case EMarsPropKind::FloodlightMast:
		P(Box, FVector(0, 0, 10), FVector(80, 80, 20), R0, Dark);
		P(Cyl, FVector(0, 0, 400), FVector(16, 16, 800), R0, Steel);
		P(Box, FVector(0, 0, 800), FVector(30, 140, 10), R0, Dark);
		for (int32 i = -1; i <= 1; i += 2)
		{
			P(Box, FVector(10, i * 50.0f, 790), FVector(30, 40, 28), FRotator(-20, 0, 0), Dark);
			P(Box, FVector(25, i * 50.0f, 785), FVector(2, 34, 22), FRotator(-20, 0, 0), FLinearColor(1.0f, 0.93f, 0.8f), 30.0f);
		}
		P(Sph, FVector(0, 0, 809), FVector(10, 10, 10), R0, Red, 10.0f, TEXT("Blink"));                        // on the crossbar
		break;

	case EMarsPropKind::DockingCollar:
	{
		// Faces +X: thick pressure collar around a hatch with accordion seal ribs, bolt ring, hazard band.
		const float W = BuildExtent.X, H = BuildExtent.Z;
		const FLinearColor Col(0.3f, 0.31f, 0.33f);
		P(Box, FVector(20, -W * 0.5f - 25.0f, H * 0.5f), FVector(40, 50, H + 100), R0, Col);
		P(Box, FVector(20, W * 0.5f + 25.0f, H * 0.5f), FVector(40, 50, H + 100), R0, Col);
		P(Box, FVector(20, 0, H + 25.0f), FVector(40, W + 100, 50), R0, Col);
		for (int32 k = 0; k < 4; ++k)
		{
			// Accordion seal: folds touching each other, alternately proud and recessed (they used to float apart).
			const float Fold = (k % 2) ? 4.0f : 0.0f;
			P(Box, FVector(42.0f + k * 4.0f, -W * 0.5f - 10.0f - Fold * 0.5f, H * 0.5f), FVector(4.2f, 20 + Fold, H + 30 + Fold), R0, Dark);
			P(Box, FVector(42.0f + k * 4.0f, W * 0.5f + 10.0f + Fold * 0.5f, H * 0.5f), FVector(4.2f, 20 + Fold, H + 30 + Fold), R0, Dark);
			P(Box, FVector(42.0f + k * 4.0f, 0, H + 10.0f + Fold * 0.5f), FVector(4.2f, W + 40 + Fold * 2.0f, 20 + Fold), R0, Dark);
		}
		for (int32 b = 0; b < 8; ++b)
		{
			P(Cyl, FVector(41, -W * 0.5f - 25.0f, 20.0f + b * (H / 8.0f)), FVector(6, 6, 3), FRotator(90, 0, 0), Steel);
			P(Cyl, FVector(41, W * 0.5f + 25.0f, 20.0f + b * (H / 8.0f)), FVector(6, 6, 3), FRotator(90, 0, 0), Steel);
		}
		P(Box, FVector(41, 0, H + 40.0f), FVector(2, W + 80, 10), R0, Yellow, 0.6f);
		P(Sph, FVector(45, -W * 0.5f - 25.0f, H + 50.0f), FVector(12, 12, 12), R0, Amber, 10.0f, TEXT("Blink"));
		P(Sph, FVector(45, W * 0.5f + 25.0f, H + 50.0f), FVector(12, 12, 12), R0, Amber, 10.0f, TEXT("Blink"));
		break;
	}

	case EMarsPropKind::CctvBank:
	{
		// Faces +X. Desk console with a 2x2 monitor wall (screens tagged Screen0..3 for the live feeds).
		P(Box, FVector(0, 0, 40), FVector(60, 200, 80), R0, FLinearColor(0.2f, 0.21f, 0.23f));
		P(Box, FVector(12, 0, 82), FVector(40, 196, 4), FRotator(-8, 0, 0), Dark);
		for (int32 k = 0; k < 10; ++k)
		{
			P(Box, FVector(14, -80.0f + k * 18.0f, 85), FVector(6, 10, 1.5f), FRotator(-8, 0, 0), k % 3 ? FLinearColor(0.2f, 0.6f, 0.3f) : Amber, 3.0f, k % 4 == 0 ? FName(TEXT("Blink")) : FName());
		}
		P(Box, FVector(-20, 0, 157), FVector(10, 200, 154), R0, Dark);                                                  // monitor frame wall, standing on the desk
		int32 Idx = 0;
		for (int32 row = 0; row < 2; ++row)
		{
			for (int32 col = 0; col < 2; ++col)
			{
				const FVector C(-13.0f, -48.0f + col * 96.0f, 192.0f - row * 64.0f);
				P(Box, C, FVector(6, 92, 58), FRotator(-6, 0, 0), FLinearColor(0.1f, 0.1f, 0.11f));
				P(Box, C + FVector(3.5f, 0, 0), FVector(1, 84, 50), FRotator(-6, 0, 0), FLinearColor(0.05f, 0.25f, 0.12f), 1.0f, FName(*FString::Printf(TEXT("Screen%d"), Idx++)));
			}
		}
		P(Box, FVector(-12, 0, 236), FVector(8, 190, 6), R0, FLinearColor(0.4f, 0.9f, 0.6f), 5.0f);
		break;
	}

	case EMarsPropKind::SecurityCamera:
		P(Box, FVector(-8, 0, 0), FVector(10, 10, 10), R0, Dark);                                                       // mount
		P(Box, FVector(6, 0, 0), FVector(22, 11, 11), R0, FLinearColor(0.75f, 0.76f, 0.78f));
		P(Cyl, FVector(18, 0, 0), FVector(8, 8, 3), AlongX, Dark);
		P(Sph, FVector(19.5f, 0, 0), FVector(4, 4, 2), R0, FLinearColor(0.1f, 0.2f, 0.4f), 2.0f);
		P(Sph, FVector(8, 0, 7), FVector(2.5f, 2.5f, 2.5f), R0, Red, 12.0f, TEXT("Blink"));
		break;

	case EMarsPropKind::RecConsole:
	{
		// Faces +X. Stand-up rec cabinet bolted to the wall: angled CRT bezel, control deck with a stick and
		// buttons, cyan marquee strip, side art panels in the sector colour, coin-less service hatch.
		const FLinearColor Body(0.13f, 0.14f, 0.16f);
		P(Box, FVector(-6, 0, 85), FVector(52, 66, 170), R0, Body);                                       // cabinet
		P(Box, FVector(-6, 34, 95), FVector(56, 2, 150), R0, FLinearColor(0.12f, 0.35f, 0.75f), 1.5f);   // side art L
		P(Box, FVector(-6, -34, 95), FVector(56, 2, 150), R0, FLinearColor(0.12f, 0.35f, 0.75f), 1.5f);  // side art R
		P(Box, FVector(20, 0, 128), FVector(6, 58, 48), FRotator(-14, 0, 0), Dark);                       // bezel
		P(Box, FVector(23.5f, 0, 129), FVector(1, 48, 38), FRotator(-14, 0, 0), FLinearColor(0.05f, 0.3f, 0.35f), 2.5f, TEXT("ArcadeScreen"));
		P(Box, FVector(26, 0, 92), FVector(30, 62, 6), FRotator(10, 0, 0), FLinearColor(0.2f, 0.21f, 0.23f)); // control deck
		P(Cyl, FVector(30, -14, 99), FVector(2, 2, 10), R0, Steel);                                       // stick
		P(Sph, FVector(30, -14, 105), FVector(5, 5, 5), R0, Red, 2.0f);
		for (int32 b = 0; b < 3; ++b)
		{
			P(Cyl, FVector(28 + (b % 2) * 5.0f, 6.0f + b * 9.0f, 97), FVector(4, 4, 2), R0, b == 1 ? Yellow : Cyan, 4.0f, b == 0 ? FName(TEXT("Blink")) : FName());
		}
		P(Box, FVector(14, 0, 166), FVector(22, 64, 14), R0, FLinearColor(0.2f, 0.85f, 1.0f), 6.0f);     // marquee
		P(Box, FVector(20, 0, 40), FVector(2, 40, 50), R0, FLinearColor(0.1f, 0.11f, 0.12f));             // service hatch
		P(Box, FVector(21, 12, 40), FVector(1, 6, 3), R0, Steel);
		break;
	}

	case EMarsPropKind::ExerciseRig:
	{
		// Runs along X (the runner faces +X). Treadmill on an isolation frame with side rails, end rollers and a
		// motor hood; a harness frame overhead: the runner wears a padded waist belt and shoulder straps clipped to
		// bungee lines that run over pulleys to tension cylinders (you run strapped down in 0.38 g). Up front, a
		// handrail and a console on a stalk; at the back, the resistive squat bar on its vacuum cylinders.
		const FLinearColor ExFrame(0.3f, 0.31f, 0.33f);
		const FLinearColor ExDeck(0.16f, 0.17f, 0.19f);
		const FLinearColor ExBelt(0.05f, 0.05f, 0.06f);
		const FLinearColor ExStrap(0.14f, 0.2f, 0.34f);
		const FLinearColor ExCord(0.9f, 0.72f, 0.12f);
		auto Bar = [&](const FVector& A, const FVector& B, float D, const FLinearColor& C)
		{
			const FVector Dir = B - A;
			P(Cyl, (A + B) * 0.5f, FVector(D, D, Dir.Size()), FRotationMatrix::MakeFromZ(Dir).Rotator(), C);
		};
		// Isolation frame and deck.
		P(Box, FVector(0, 0, 4), FVector(196, 86, 8), R0, Dark);
		P(Box, FVector(0, 0, 11), FVector(186, 78, 6), R0, ExDeck);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(-4, Side * 35.0f, 17), FVector(172, 10, 4), R0, ExFrame);                                  // side platforms
			for (int32 g = 0; g < 8; ++g)
			{
				P(Box, FVector(-80.0f + g * 22.0f, Side * 35.0f, 19.1f), FVector(14, 7, 0.4f), R0, ScaleRGB(ExFrame, 0.7f)); // grip strips
			}
		}
		P(Box, FVector(-6, 0, 16.5f), FVector(160, 58, 1.6f), R0, ExBelt);                                         // belt
		for (int32 s = 0; s < 12; ++s)
		{
			P(Box, FVector(-80.0f + s * 13.5f, 0, 17.4f), FVector(1.0f, 56, 0.3f), R0, ScaleRGB(ExBelt, 2.2f));        // belt slats
		}
		for (const float Rx : { -86.0f, 74.0f })
		{
			P(Cyl, FVector(Rx, 0, 14.5f), FVector(7, 7, 60), AlongY, Steel);                                        // rollers
		}
		P(Box, FVector(86, 0, 18), FVector(22, 74, 12), R0, ExDeck);                                                 // motor hood
		P(Box, FVector(97.2f, 0, 18), FVector(0.4f, 50, 6), R0, Dark);                                              // hood vent
		// Harness frame: four posts on base plates, top rails and cross members, pulleys.
		for (const float Side : { -1.0f, 1.0f })
		{
			for (const float Px : { -78.0f, 66.0f })
			{
				P(Box, FVector(Px, Side * 46.0f, 2), FVector(16, 14, 4), R0, Dark);                                  // base plate
				Bar(FVector(Px, Side * 46.0f, 4), FVector(Px, Side * 46.0f, 196), 6.0f, ExFrame);                     // post
			}
			Bar(FVector(-78, Side * 46.0f, 194), FVector(66, Side * 46.0f, 194), 5.0f, ExFrame);                      // top rail
			P(Cyl, FVector(-14, Side * 40.0f, 188), FVector(7, 7, 3), AlongY, Steel);                               // pulley
		}
		for (const float Px : { -78.0f, 66.0f })
		{
			Bar(FVector(Px, -46, 194), FVector(Px, 46, 194), 5.0f, ExFrame);                                         // cross members
		}
		// Harness: padded waist belt (a ring of segments), shoulder straps, bungee cords over the pulleys to the
		// tension cylinders on the rear posts.
		const FVector Waist(-14.0f, 0.0f, 100.0f);
		for (int32 k = 0; k < 10; ++k)
		{
			const float A0 = 2.0f * PI * k / 10.0f, A1 = 2.0f * PI * (k + 1) / 10.0f;
			Bar(Waist + FVector(FMath::Cos(A0) * 15.0f, FMath::Sin(A0) * 19.0f, 0), Waist + FVector(FMath::Cos(A1) * 15.0f, FMath::Sin(A1) * 19.0f, 0), 7.0f, ExStrap);
		}
		for (const float Side : { -1.0f, 1.0f })
		{
			Bar(Waist + FVector(-6, Side * 13.0f, 3), Waist + FVector(-4, Side * 11.0f, 52), 4.0f, ExStrap);         // shoulder straps
			P(Box, Waist + FVector(-4.5f, Side * 11.5f, 54), FVector(6, 4, 3), R0, Steel);                          // clip
			Bar(Waist + FVector(-4, Side * 11.0f, 55), FVector(-14, Side * 40.0f, 186), 1.6f, ExCord);              // bungee up to the pulley
			Bar(FVector(-14, Side * 40.0f, 190), FVector(-70, Side * 44.0f, 190), 1.6f, ExCord);                   // along the rail
			Bar(FVector(-70, Side * 44.0f, 188), FVector(-70, Side * 44.0f, 150), 1.6f, ExCord);                   // down to the cylinder
			Bar(FVector(-72, Side * 44.0f, 150), FVector(-72, Side * 44.0f, 110), 7.0f, FLinearColor(0.82f, 0.82f, 0.8f)); // tension cylinder
			Bar(FVector(-72, Side * 44.0f, 110), FVector(-72, Side * 44.0f, 98), 1.8f, Steel);                      // rod
		}
		// Front handrail and console on a stalk.
		Bar(FVector(72, -34, 18), FVector(72, -34, 104), 3.6f, ExFrame);
		Bar(FVector(72, 34, 18), FVector(72, 34, 104), 3.6f, ExFrame);
		Bar(FVector(72, -34, 104), FVector(72, 34, 104), 3.6f, Dark);
		Bar(FVector(86, 0, 24), FVector(86, 0, 116), 5.0f, ExFrame);
		P(Box, FVector(84, 0, 124), FVector(6, 38, 26), FRotator(-24, 0, 0), Dark);
		P(Box, FVector(81.2f, 0, 125), FVector(0.6f, 32, 18), FRotator(-24, 0, 0), ScreenGreen, 0.7f);
		for (int32 k = 0; k < 4; ++k)
		{
			P(Box, FVector(83.0f, -12.0f + k * 8.0f, 111.0f), FVector(2, 5, 2), FRotator(-24, 0, 0), k == 3 ? Red : ScaleRGB(Steel, 0.8f)); // buttons
		}
		// Resistive squat bar on its vacuum cylinders at the rear.
		for (const float Side : { -1.0f, 1.0f })
		{
			Bar(FVector(-94, Side * 30.0f, 8), FVector(-94, Side * 30.0f, 64), 13.0f, FLinearColor(0.82f, 0.82f, 0.8f));
			Bar(FVector(-94, Side * 30.0f, 64), FVector(-94, Side * 30.0f, 108), 3.0f, Steel);
		}
		Bar(FVector(-94, -42, 110), FVector(-94, 42, 110), 4.0f, Titanium);
		for (const float Side : { -1.0f, 1.0f })
		{
			Bar(FVector(-94, Side * 20.0f, 110), FVector(-94, Side * 26.0f, 110), 5.0f, Dark);                     // grips
		}
		break;
	}

	case EMarsPropKind::VentShaftFrame:
	{
		// One bay of a maintenance shaft: a ribbed steel frame hugging the walls and ceiling with corner gussets,
		// floor grating over a dark cable trench, a run of conduit along one wall, and (Tint.R > 0.5) a caged lamp.
		const float Len = FMath::Max(BuildExtent.X, 40.0f), Wd = BuildExtent.Y, Ht = BuildExtent.Z;
		const FLinearColor ShRib(0.3f, 0.31f, 0.33f);
		const FLinearColor ShGrate(0.2f, 0.205f, 0.215f);
		const float X0 = -Len * 0.5f + 3.0f;
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(X0, Side * (Wd * 0.5f - 3.0f), Ht * 0.5f), FVector(6, 6, Ht), R0, ShRib);                 // wall rib
			P(Box, FVector(X0, Side * (Wd * 0.5f - 10.0f), Ht - 10.0f), FVector(5, 14, 3), FRotator(0, 0, Side * 45.0f), ShRib); // gusset
			P(Box, FVector(0, Side * (Wd * 0.5f - 11.0f), 1.6f), FVector(Len, 3, 3.2f), R0, ShGrate);               // grating rails
		}
		P(Box, FVector(X0, 0, Ht - 3.0f), FVector(6, Wd, 6), R0, ShRib);                                             // ceiling rib
		P(Box, FVector(0, 0, 0.3f), FVector(Len, Wd - 24.0f, 0.6f), R0, Dark);                                       // trench
		for (float Gx = -Len * 0.5f + 4.0f; Gx < Len * 0.5f - 2.0f; Gx += 8.0f)
		{
			P(Box, FVector(Gx, 0, 2.6f), FVector(2.0f, Wd - 24.0f, 1.2f), R0, ShGrate);                              // grating slats
		}
		P(Cyl, FVector(0, -(Wd * 0.5f - 8.0f), Ht * 0.62f), FVector(3.2f, 3.2f, Len), AlongX, Dark);                  // conduit
		P(Cyl, FVector(0, -(Wd * 0.5f - 8.0f), Ht * 0.62f - 6.0f), FVector(2.0f, 2.0f, Len), AlongX, ScaleRGB(Orange, 0.7f));
		P(Box, FVector(X0 + 4.0f, -(Wd * 0.5f - 6.0f), Ht * 0.62f - 3.0f), FVector(3, 4, 12), R0, Steel);            // conduit clamp
		if (BuildTint.R > 0.5f)
		{
			P(Box, FVector(0, 0, Ht - 2.0f), FVector(16, 7, 4), R0, Dark);                                           // lamp housing, flush on the ceiling
			P(Box, FVector(0, 0, Ht - 4.6f), FVector(12, 4.5f, 1.4f), R0, FLinearColor(1.0f, 0.86f, 0.62f), 2.5f);   // lens
			for (const float Cx : { -5.0f, 0.0f, 5.0f })
			{
				P(Box, FVector(Cx, 0, Ht - 6.2f), FVector(0.6f, 7.0f, 0.6f), R0, Steel);                             // cage bars
			}
		}
		break;
	}

	case EMarsPropKind::Staircase:
	{
		// Open-riser industrial stair: grated treads with yellow nosings on steel stringers, posts and handrails on
		// both sides. You walk on an invisible ramp laid along the nosings (smooth, no snagging on treads); the
		// treads themselves are visual. The handrails collide so nobody steps off the side.
		const float Run = FMath::Max(BuildExtent.X, 100.0f), Wd = FMath::Max(BuildExtent.Y, 80.0f), Rise = FMath::Max(BuildExtent.Z, 50.0f);
		const int32 Steps = FMath::Max(FMath::RoundToInt(Rise / 18.0f), 2);
		const float StepH = Rise / Steps, StepD = Run / Steps;
		const float Slope = FMath::RadiansToDegrees(FMath::Atan2(Rise, Run));
		const float SlopeLen = FMath::Sqrt(Run * Run + Rise * Rise);
		const FRotator AlongSlope = FRotationMatrix::MakeFromZ(FVector(Run, 0.0f, Rise)).Rotator();
		const FLinearColor StTread(0.24f, 0.245f, 0.26f), StStringer(0.3f, 0.31f, 0.33f), StRail(0.86f, 0.68f, 0.12f);
		auto Q = [&](EMarsPropShape Shape, FVector Loc, FVector Size, FRotator Rot, FLinearColor Color, bool bCollide)
		{
			if (UStaticMeshComponent* Part = AddPart(Parent, Shape, Loc * S, Size * S, Rot, Color, SelfIllumination, bCollide && bCol))
			{
				Parts.Add(Part);
				return Part;
			}
			return static_cast<UStaticMeshComponent*>(nullptr);
		};
		for (int32 i = 0; i < Steps; ++i)
		{
			const float X = StepD * (i + 0.5f), Z = StepH * (i + 1);
			Q(Box, FVector(X, 0, Z - 2.0f), FVector(StepD + 1.5f, Wd - 10.0f, 4.0f), R0, StTread, false);
			Q(Box, FVector(StepD * i + 1.5f, 0, Z - 0.1f), FVector(3.0f, Wd - 10.0f, 0.6f), R0, Yellow, false);   // nosing
			for (int32 g = 1; g < 4; ++g)
			{
				Q(Box, FVector(StepD * i + StepD * g / 4.0f, 0, Z - 0.2f), FVector(0.8f, Wd - 14.0f, 0.4f), R0, Dark, false);   // grating slots
			}
		}
		for (const float Side : { -1.0f, 1.0f })
		{
			Q(Box, FVector(Run * 0.5f, Side * (Wd * 0.5f - 3.0f), Rise * 0.5f + 2.0f), FVector(SlopeLen + 10.0f, 5.0f, 24.0f), FRotator(Slope, 0, 0), StStringer, false);
			for (int32 i = 0; i <= Steps; i = (i + 3 > Steps && i < Steps) ? Steps : i + 3)
			{
				// A post every third step, and always one at the top so the handrail never ends in mid-air.
				const float X = FMath::Min(StepD * (i + 0.5f), Run - 4.0f), Z = StepH * FMath::Min(i + 1, Steps);
				Q(Cyl, FVector(X, Side * (Wd * 0.5f - 3.0f), Z + 48.0f), FVector(3.6f, 3.6f, 96.0f), R0, StRail, true);   // posts
			}
			Q(Cyl, FVector(Run * 0.5f, Side * (Wd * 0.5f - 3.0f), Rise * 0.5f + StepH + 96.0f), FVector(4.4f, 4.4f, SlopeLen + 24.0f), AlongSlope, StRail, true);   // handrail
			Q(Cyl, FVector(Run * 0.5f, Side * (Wd * 0.5f - 3.0f), Rise * 0.5f + StepH + 50.0f), FVector(3.0f, 3.0f, SlopeLen), AlongSlope, StStringer, true);   // mid rail
		}
		// Walking surface: a ramp through the middle of the tread faces, flush with both floors.
		const FVector RampN = FRotator(Slope, 0, 0).RotateVector(FVector(0, 0, 1));
		if (UStaticMeshComponent* Ramp = Q(Box, FVector(Run * 0.5f, 0, Rise * 0.5f + StepH * 0.5f) - RampN * 5.0f, FVector(SlopeLen + 30.0f, Wd - 10.0f, 10.0f), FRotator(Slope, 0, 0), Dark, true))
		{
			Ramp->SetVisibility(false);
			Ramp->SetCastShadow(false);
		}
		Q(Box, FVector(-6.0f, 0, 0.6f), FVector(14.0f, Wd, 1.2f), R0, ScaleRGB(Yellow, 0.9f), false);   // foot plate
		break;
	}

	case EMarsPropKind::WellRailing:
	{
		// Guard rail round a floor opening: yellow posts on base plates, top and mid rails, a kick plate.
		const float Hx = BuildExtent.X * 0.5f, Hy = BuildExtent.Y * 0.5f;
		const bool bOpenFront = BuildTint.R > 0.5f, bSkipLeft = BuildTint.G > 0.5f;
		const FLinearColor WrRail(0.86f, 0.68f, 0.12f);
		auto RailRun = [&](const FVector& A, const FVector& B)
		{
			const FVector Dir = B - A;
			const float Len = Dir.Size();
			const FRotator Rot = Dir.Rotation();
			const int32 Posts = FMath::Max(FMath::CeilToInt(Len / 90.0f), 1);
			for (int32 i = 0; i <= Posts; ++i)
			{
				const FVector Pt = A + Dir * (static_cast<float>(i) / Posts);
				P(Cyl, Pt + FVector(0, 0, 53), FVector(4.4f, 4.4f, 106), R0, WrRail);
				P(Box, Pt + FVector(0, 0, 0.8f), FVector(10, 10, 1.6f), R0, Dark);
			}
			P(Cyl, (A + B) * 0.5f + FVector(0, 0, 106), FVector(4.6f, 4.6f, Len + 4.0f), FRotationMatrix::MakeFromZ(Dir).Rotator(), WrRail);
			P(Cyl, (A + B) * 0.5f + FVector(0, 0, 56), FVector(3.0f, 3.0f, Len), FRotationMatrix::MakeFromZ(Dir).Rotator(), Steel);
			P(Box, (A + B) * 0.5f + FVector(0, 0, 6), FVector(Len, 1.5f, 12), Rot, ScaleRGB(Yellow, 0.85f));
		};
		RailRun(FVector(-Hx - 4.0f, -Hy - 4.0f, 0), FVector(-Hx - 4.0f, Hy + 4.0f, 0));          // back end
		RailRun(FVector(-Hx - 4.0f, Hy + 4.0f, 0), FVector(Hx + 4.0f, Hy + 4.0f, 0));            // +Y side
		if (!bSkipLeft)
		{
			RailRun(FVector(-Hx - 4.0f, -Hy - 4.0f, 0), FVector(Hx + 4.0f, -Hy - 4.0f, 0));
		}
		if (!bOpenFront)
		{
			RailRun(FVector(Hx + 4.0f, -Hy - 4.0f, 0), FVector(Hx + 4.0f, Hy + 4.0f, 0));
		}
		break;
	}

	case EMarsPropKind::ObservationScope:
	{
		// Weather / horizon scanner: a pedestal console with a sloped deck and twin screens, and a periscope-style
		// sensor head on an articulated arm reaching toward the viewport (+X).
		const FLinearColor ObBody(0.3f, 0.31f, 0.33f), ObTrim(0.12f, 0.125f, 0.135f), ObLens(0.15f, 0.3f, 0.45f);
		P(Box, FVector(-2, 0, 4), FVector(56, 74, 8), R0, Dark);
		P(Box, FVector(0, 0, 50), FVector(50, 70, 84), R0, ObBody);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(1, Side * 36.5f, 48), FVector(54, 3, 96), R0, ObTrim);
		}
		P(Box, FVector(14, 0, 97), FVector(40, 76, 5), FRotator(-14, 0, 0), ObTrim);                   // deck
		for (const float Sy : { -18.0f, 18.0f })
		{
			P(Box, FVector(4, Sy, 122), FVector(5, 33, 26), FRotator(15, 0, 0), Dark);                   // screen housings
			P(Box, FVector(6.6f, Sy, 122.6f), FVector(0.6f, 29, 21), FRotator(15, 0, 0), ScreenGreen, 0.35f);
		}
		for (int32 k = 0; k < 6; ++k)
		{
			P(Box, FVector(24 + (k % 2) * 6.0f, -26.0f + (k / 2) * 9.0f + 26.0f, 100.5f - (k % 2) * 1.4f), FVector(4, 6, 1.4f), FRotator(-14, 0, 0), k == 5 ? Amber : Steel);
		}
		P(Cyl, FVector(30, 22, 101), FVector(6, 6, 3), FRotator(-14, 0, 0), ObTrim);                   // trackball
		// Articulated arm and the sensor head.
		// Every joint touches the next part (the arm used to float 11 cm above the turntable).
		for (const float Sy : { -18.0f, 18.0f })
		{
			P(Box, FVector(3, Sy, 102), FVector(5, 7, 20), R0, ObTrim);                                  // screen stands (screens used to hover)
		}
		P(Cyl, FVector(-14, 0, 111), FVector(9, 9, 38), R0, ObBody);                                   // mast (stands on the body)
		P(Cyl, FVector(-14, 0, 132), FVector(13, 13, 6), R0, ObTrim);                                  // turntable
		P(Cyl, FVector(-14, 0, 140), FVector(7, 7, 12), R0, ObBody);                                   // riser
		P(Cyl, FVector(-14, 0, 149), FVector(11, 11, 13), FRotator(0, 0, 90), ObTrim);                 // elevation joint
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(-14, Side * 7.5f, 149), FVector(8, 1.5f, 12), R0, ObBody);                    // joint cheeks
		}
		P(Box, FVector(5, 0, 150.5f), FVector(38, 7, 7), FRotator(5, 0, 0), ObBody);                   // arm (runs into the barrel)
		P(Cyl, FVector(28, 0, 152), FVector(18, 18, 30), FRotator(-90, 0, 0), ObBody);                  // head barrel
		P(Cyl, FVector(43.5f, 0, 152), FVector(15, 15, 1.5f), FRotator(-90, 0, 0), ObLens, 0.6f);       // lens
		P(Cyl, FVector(44.3f, 0, 152), FVector(17.5f, 17.5f, 1.2f), FRotator(-90, 0, 0), ObTrim);       // lens hood ring
		P(Box, FVector(26, 0, 163), FVector(14, 6, 4), R0, Dark);                                      // rangefinder
		P(Box, FVector(26, 0, 165.4f), FVector(3, 3, 0.8f), R0, Red, 2.0f);
		break;
	}

	case EMarsPropKind::AriaCoreColumn:
	{
		// The physical A.R.I.A.: a stepped plinth, a processor column inside a glass sleeve with telemetry nodes that
		// pulse, cooling fins all round, heat pipes up into a ceiling manifold, and an interface lectern in front.
		const FLinearColor CoBody(0.22f, 0.23f, 0.25f), CoFin(0.36f, 0.37f, 0.39f), CoCore(0.08f, 0.09f, 0.11f);
		const FLinearColor CoNode(0.95f, 0.55f, 0.25f), CoGlass(0.55f, 0.75f, 0.85f, 0.25f);
		const float ColH = FMath::Max(BuildExtent.Z, 260.0f);
		P(Cyl, FVector(0, 0, 4), FVector(170, 170, 8), R0, Dark);
		P(Cyl, FVector(0, 0, 12), FVector(140, 140, 8), R0, CoBody);
		P(Cyl, FVector(0, 0, 20), FVector(110, 110, 8), R0, CoFin);
		P(Cyl, FVector(0, 0, 22 + (ColH - 60) * 0.5f), FVector(46, 46, ColH - 60), R0, CoCore);
		P(Cyl, FVector(0, 0, 22 + (ColH - 60) * 0.5f), FVector(64, 64, ColH - 70), R0, CoGlass, 0.05f);
		for (int32 n = 0; n < 7; ++n)
		{
			const float Z = 50.0f + n * (ColH - 120.0f) / 6.0f;
			P(Cyl, FVector(0, 0, Z), FVector(50, 50, 3), R0, CoNode, 1.2f, TEXT("Pulse"));              // telemetry node rings
		}
		// Radial cooling fins standing on the plinth and carrying the top cap (they used to float round the glass,
		// clear of both), heat pipes from the cap into the manifold, and ducts from the manifold into the ceiling.
		const float FinFrom = 24.0f, FinTo = ColH - 39.0f;
		for (int32 f = 0; f < 12; ++f)
		{
			const float A = FMath::DegreesToRadians(f * 30.0f);
			P(Box, FVector(FMath::Cos(A) * 38.5f, FMath::Sin(A) * 38.5f, (FinFrom + FinTo) * 0.5f), FVector(13, 3, FinTo - FinFrom), FRotator(0, f * 30.0f, 0), CoFin);
		}
		P(Cyl, FVector(0, 0, ColH - 32), FVector(86, 86, 14), R0, CoBody);                             // top cap
		for (int32 p = 0; p < 4; ++p)
		{
			const float A = FMath::DegreesToRadians(45.0f + p * 90.0f);
			P(Cyl, FVector(FMath::Cos(A) * 30.0f, FMath::Sin(A) * 30.0f, ColH + 5.0f), FVector(7, 7, 60), R0, CoFin);   // heat pipes
			P(Box, FVector(FMath::Cos(A) * 38.0f, FMath::Sin(A) * 38.0f, ColH + 66.0f), FVector(12, 12, 40), FRotator(0, 45.0f + p * 90.0f, 0), CoBody);   // ceiling ducts
		}
		P(Cyl, FVector(0, 0, ColH + 40.0f), FVector(110, 110, 12), R0, CoBody);                       // ceiling manifold
		// Interface lectern in front (+X).
		P(Box, FVector(78, 0, 52), FVector(20, 44, 104), R0, CoBody);
		P(Box, FVector(84, 0, 108), FVector(30, 50, 5), FRotator(-20, 0, 0), Dark);
		P(Box, FVector(85.5f, 0, 110), FVector(20, 40, 0.6f), FRotator(-20, 0, 0), FLinearColor(0.9f, 0.45f, 0.18f), 0.4f);
		break;
	}

	case EMarsPropKind::LoungeSet:
	{
		// Crew lounge corner: an L couch with cushions, a low table with mugs and a tablet, a rug, a floor lamp, a
		// shelf with books and a framed photo. Faces +X.
		const FLinearColor LsFabric(0.32f, 0.3f, 0.36f), LsCushion(0.42f, 0.36f, 0.3f), LsWood(0.38f, 0.27f, 0.18f), LsRug(0.3f, 0.2f, 0.16f);
		P(Box, FVector(30, 20, 0.6f), FVector(200, 170, 1.2f), R0, LsRug);
		P(Box, FVector(-40, 0, 20), FVector(70, 200, 40), R0, LsFabric);                               // couch base
		P(Box, FVector(-70, 0, 62), FVector(18, 200, 50), R0, LsFabric);                               // back
		P(Box, FVector(10, -80, 20), FVector(110, 60, 40), R0, LsFabric);                              // L return
		for (int32 c = 0; c < 3; ++c)
		{
			P(Box, FVector(-36, -62.0f + c * 62.0f, 44), FVector(60, 58, 10), R0, LsCushion);
			P(Box, FVector(-58, -62.0f + c * 62.0f, 70), FVector(12, 54, 34), FRotator(-8, 0, 0), ScaleRGB(LsCushion, 0.9f));
		}
		P(Box, FVector(20, -80, 44), FVector(80, 54, 10), R0, LsCushion);
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(-40, Side * 103.0f, 34), FVector(70, 8, 30), R0, ScaleRGB(LsFabric, 0.85f));  // arms
		}
		// Low table, mugs, tablet.
		P(Box, FVector(48, 30, 36), FVector(70, 50, 4), R0, LsWood);
		for (const float Tx : { 18.0f, 78.0f })
		{
			for (const float Ty : { 10.0f, 50.0f })
			{
				P(Box, FVector(Tx, Ty, 17), FVector(4, 4, 34), R0, Dark);
			}
		}
		P(Cyl, FVector(40, 22, 42), FVector(8, 8, 9), R0, FLinearColor(0.82f, 0.82f, 0.8f));
		P(Cyl, FVector(58, 40, 42), FVector(8, 8, 9), R0, FLinearColor(0.55f, 0.15f, 0.1f));
		P(Box, FVector(62, 18, 38.6f), FVector(16, 24, 1.2f), FRotator(0, 20, 0), Dark);
		P(Box, FVector(62, 18, 39.3f), FVector(14, 21, 0.2f), FRotator(0, 20, 0), ScreenGreen, 0.25f);
		// Floor lamp and shelf with books and a photo.
		P(Cyl, FVector(-40, 120, 2), FVector(26, 26, 4), R0, Dark);
		P(Cyl, FVector(-40, 120, 80), FVector(3, 3, 156), R0, Steel);
		P(Cone, FVector(-40, 120, 162), FVector(32, 32, 22), R0, FLinearColor(0.9f, 0.82f, 0.68f));
		P(Sph, FVector(-40, 120, 156), FVector(8, 8, 6), R0, FLinearColor(1.0f, 0.85f, 0.6f), 2.5f);
		// Wall shelf on two slotted standards that come up from behind the couch (it used to hover on nothing).
		P(Box, FVector(-66, 0, 128), FVector(26, 150, 3), R0, LsWood);
		for (const float Sy : { -60.0f, 60.0f })
		{
			P(Box, FVector(-77.5f, Sy, 122.5f), FVector(3, 3, 75), R0, Steel);                          // standard
			P(Box, FVector(-70, Sy, 124.5f), FVector(16, 2, 5), FRotator(-12, 0, 0), Steel);            // bracket
		}
		for (int32 b = 0; b < 9; ++b)
		{
			const FLinearColor Book = (b % 3 == 0) ? FLinearColor(0.5f, 0.15f, 0.12f) : (b % 3 == 1) ? FLinearColor(0.15f, 0.25f, 0.45f) : FLinearColor(0.7f, 0.62f, 0.4f);
			const float BookH = 22.0f + (b % 4) * 2.0f;
			P(Box, FVector(-62, -60.0f + b * 6.0f, 129.5f + BookH * 0.5f), FVector(18, 4.6f, BookH), FRotator(0, 0, b == 8 ? 14.0f : 0.0f), Book);
		}
		P(Box, FVector(-62, 40, 139.5f), FVector(3, 22, 18), FRotator(-10, 0, 0), Dark);                // photo frame, on the shelf
		P(Box, FVector(-60.8f, 40, 139.7f), FVector(0.4f, 18, 14), FRotator(-10, 0, 0), FLinearColor(0.75f, 0.6f, 0.45f));
		break;
	}

	case EMarsPropKind::RoofRailing:
	{
		// Roof-edge catwalk: grating walkway on stand-offs, yellow guard rail with posts, mid rail and kick plate.
		const float Len = FMath::Max(BuildExtent.X, 60.0f), WalkW = FMath::Max(BuildExtent.Y, 60.0f);
		const FLinearColor RrRail(0.86f, 0.68f, 0.12f), RrGrate(0.22f, 0.225f, 0.235f);
		P(Box, FVector(0, -WalkW * 0.5f, 4), FVector(Len, WalkW, 2.5f), R0, RrGrate);
		for (float Gx = -Len * 0.5f + 5.0f; Gx < Len * 0.5f; Gx += 10.0f)
		{
			P(Box, FVector(Gx, -WalkW * 0.5f, 5.4f), FVector(1.2f, WalkW - 6.0f, 0.4f), R0, Dark);
		}
		for (float Sx = -Len * 0.5f + 40.0f; Sx < Len * 0.5f; Sx += 120.0f)
		{
			P(Box, FVector(Sx, -WalkW * 0.5f, 1.4f), FVector(8, WalkW - 10.0f, 2.8f), R0, Dark);         // stand-offs
			P(Cyl, FVector(Sx, 0, 58), FVector(4.6f, 4.6f, 110), R0, RrRail);                            // posts
			P(Box, FVector(Sx, 0, 5), FVector(12, 12, 2), R0, Dark);
		}
		P(Cyl, FVector(0, 0, 112), FVector(5, 5, Len), AlongX, RrRail);
		P(Cyl, FVector(0, 0, 60), FVector(3.4f, 3.4f, Len), AlongX, Steel);
		P(Box, FVector(0, 0, 11), FVector(Len, 1.5f, 12), R0, ScaleRGB(Yellow, 0.85f));
		break;
	}

	case EMarsPropKind::AntennaMast:
	{
		// Ballasted tripod mast: weather head (anemometer cups, wind vane, sensor box), relay box with whip antennas,
		// a small dish, cable runs and a blinking aviation light on top.
		const FLinearColor AmSteel(0.5f, 0.51f, 0.53f), AmBox(0.82f, 0.82f, 0.8f);
		for (int32 l = 0; l < 3; ++l)
		{
			const float A = FMath::DegreesToRadians(l * 120.0f);
			const FVector Foot(FMath::Cos(A) * 90.0f, FMath::Sin(A) * 90.0f, 0.0f);
			const FVector Head(0, 0, 160);
			const FVector Dir = Head - Foot;
			P(Cyl, (Foot + Head) * 0.5f, FVector(6, 6, Dir.Size()), FRotationMatrix::MakeFromZ(Dir).Rotator(), AmSteel);
			P(Box, Foot + FVector(0, 0, 10), FVector(34, 34, 20), FRotator(0, l * 120.0f, 0), FLinearColor(0.4f, 0.38f, 0.35f));   // ballast
		}
		P(Cyl, FVector(0, 0, 300), FVector(9, 9, 600), R0, AmSteel);
		for (const float Z : { 200.0f, 400.0f })
		{
			P(Box, FVector(0, 0, Z), FVector(80, 6, 6), R0, AmSteel);                                    // cross arms
		}
		// Weather head at the top of the mast.
		P(Box, FVector(0, 0, 612), FVector(18, 18, 22), R0, AmBox);
		P(Cyl, FVector(0, 0, 640), FVector(3, 3, 36), R0, AmSteel);                                     // carries the vane and the light
		for (int32 c = 0; c < 3; ++c)
		{
			const float A = FMath::DegreesToRadians(c * 120.0f);
			P(Box, FVector(FMath::Cos(A) * 10.0f, FMath::Sin(A) * 10.0f, 642), FVector(20, 1.5f, 1.5f), FRotator(0, c * 120.0f, 0), AmSteel);
			P(Sph, FVector(FMath::Cos(A) * 20.0f, FMath::Sin(A) * 20.0f, 642), FVector(7, 7, 6), R0, AmBox);   // anemometer cups
		}
		P(Box, FVector(-12, 0, 652), FVector(26, 2, 10), R0, AmSteel);                                   // wind vane
		P(Sph, FVector(0, 0, 661), FVector(7, 7, 7), R0, Red, 6.0f, TEXT("Blink"));                     // aviation light
		// Relay box with whips, small dish.
		P(Box, FVector(38, 0, 410), FVector(26, 30, 40), R0, AmBox);
		P(Box, FVector(51.5f, 0, 418), FVector(0.4f, 20, 8), R0, Dark);
		for (const float Wy : { -10.0f, 10.0f })
		{
			P(Cyl, FVector(38, Wy, 470), FVector(1.4f, 1.4f, 80), R0, Dark);
		}
		P(Cyl, FVector(-40, 0, 210), FVector(60, 60, 5), FRotator(-60, 0, 0), AmBox);
		P(Cyl, FVector(-28, 0, 218), FVector(4, 4, 24), FRotator(-60, 0, 0), AmSteel);
		P(Cyl, FVector(10, 0, 300), FVector(3, 3, 590), R0, Dark);                                       // cable run
		break;
	}

	case EMarsPropKind::ViewportFrame:
	{
		// Armoured viewport surround on the inside face of a wall: deep chamfered frame, two mullions, a sill
		// shelf, external storm-shutter rails seen through the glass, and bolts on the frame.
		const float Fw = FMath::Max(BuildExtent.X, 100.0f), Fh = FMath::Max(BuildExtent.Z, 60.0f);
		const FLinearColor VfFrame(0.26f, 0.27f, 0.29f);
		P(Box, FVector(3, 0, -5), FVector(10, Fw + 20.0f, 10), R0, VfFrame);                            // bottom
		P(Box, FVector(3, 0, Fh + 5), FVector(10, Fw + 20.0f, 10), R0, VfFrame);                        // top
		for (const float Side : { -1.0f, 1.0f })
		{
			P(Box, FVector(3, Side * (Fw * 0.5f + 5.0f), Fh * 0.5f), FVector(10, 10, Fh + 20.0f), R0, VfFrame);
			P(Box, FVector(-12, Side * (Fw * 0.5f - 6.0f), Fh * 0.5f), FVector(4, 6, Fh), R0, Dark);    // shutter rails (outside)
		}
		for (const float My : { -Fw / 6.0f, Fw / 6.0f })
		{
			P(Box, FVector(1, My, Fh * 0.5f), FVector(6, 6, Fh), R0, VfFrame);                          // mullions
		}
		P(Box, FVector(14, 0, -8), FVector(24, Fw + 10.0f, 4), R0, Steel);                              // sill shelf
		for (float By = -Fw * 0.5f; By <= Fw * 0.5f + 1.0f; By += Fw / 4.0f)
		{
			P(Cyl, FVector(8.4f, By, Fh + 5), FVector(2.2f, 2.2f, 1.2f), AlongX, Steel);
			P(Cyl, FVector(8.4f, By, -5), FVector(2.2f, 2.2f, 1.2f), AlongX, Steel);
		}
		break;
	}

	default:
		break;
	}
	return Parts;
}

void AMarsPropBuilder::SetSurface(UStaticMeshComponent* Part, float Roughness, float Metallic)
{
	if (UMaterialInstanceDynamic* MID = Part ? Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)) : nullptr)
	{
		MID->SetScalarParameterValue(TEXT("Roughness"), Roughness);
		MID->SetScalarParameterValue(TEXT("Metallic"), Metallic);
	}
}
