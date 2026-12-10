#include "Vehicles/MarsTrackedRover.h"

#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Core/MarsGameMode.h"
#include "Core/MarsHUD.h"
#include "Core/MarsNarrativeDirector.h"
#include "Equipment/MarsImpactFX.h"
#include "Items/MarsInventoryComponent.h"
#include "Items/MarsItemLibrary.h"
#include "Player/EVASuitComponent.h"
#include "Player/MarsCharacter.h"
#include "Props/MarsPropBuilder.h"
#include "World/MarsSolarStormManager.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "World/MarsTerrainGenerator.h"
#include "World/RoverTaskSite.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// Hull collision box (root) sits this far above the ground plane; the visual's local Z = 0 is the ground.
	constexpr float GroundOffset = 112.0f;
	const FVector HullExtent(300.0f, 168.0f, 82.0f);

	// Track loop geometry (visual space, cm).
	constexpr float TrackY = 136.0f;
	constexpr float TrackR = 48.0f;          // sprocket / idler radius
	constexpr float TrackHalfLen = 255.0f;   // sprocket and idler centres at +/- this X
	constexpr float TrackCenterZ = 56.0f;
	constexpr int32 LinksPerSide = 44;
	constexpr float LinkHalfThick = 3.0f;    // the belt centre-line runs this far outside wheels and sprockets
	constexpr float WheelRadius = 30.0f;
	const float WheelX[5] = { -190.0f, -95.0f, 0.0f, 95.0f, 190.0f };
	constexpr float WheelZ = 38.0f;

	constexpr float MarsG = 371.0f;

	float LoopLength() { return 4.0f * TrackHalfLen + 2.0f * PI * (TrackR + LinkHalfThick); }

	// Driver's seat (left) and yoke, visual space.
	const FVector SeatTop(140.0f, -42.0f, 189.0f);
	const FVector YokePos(192.0f, -42.0f, 206.0f);
	constexpr float UpperArmLen = 32.0f;
	constexpr float ForeArmLen = 34.0f;

	/** Orient a stretched "bone" pivot (part laid along +X) from A to B. */
	void PlaceBone(USceneComponent* Bone, const FVector& A, const FVector& B, float RestLength)
	{
		if (!Bone)
		{
			return;
		}
		const FVector D = B - A;
		Bone->SetRelativeLocationAndRotation(A, FRotationMatrix::MakeFromX(D.IsNearlyZero() ? FVector::ForwardVector : D).Rotator());
		Bone->SetRelativeScale3D(FVector(FMath::Max(D.Size(), 1.0f) / RestLength, 1.0f, 1.0f));
	}

	/** Two-bone arm: elbow from shoulder S to hand H, bending toward Hint. */
	FVector SolveElbow(const FVector& S, const FVector& H, const FVector& Hint)
	{
		const FVector SH = H - S;
		const float D = FMath::Clamp(SH.Size(), 5.0f, UpperArmLen + ForeArmLen - 0.5f);
		const FVector Dir = SH.GetSafeNormal();
		const float A = (UpperArmLen * UpperArmLen - ForeArmLen * ForeArmLen + D * D) / (2.0f * D);
		const float Hgt = FMath::Sqrt(FMath::Max(UpperArmLen * UpperArmLen - A * A, 0.0f));
		const FVector Bend = (Hint - Dir * FVector::DotProduct(Hint, Dir)).GetSafeNormal();
		return S + Dir * A + Bend * Hgt;
	}

	const FLinearColor HullWhite(0.8f, 0.79f, 0.75f);
	const FLinearColor Armor(0.46f, 0.47f, 0.45f);
	const FLinearColor Gunmetal(0.2f, 0.21f, 0.23f);
	const FLinearColor TreadSteel(0.16f, 0.16f, 0.17f);
	const FLinearColor Rubber(0.05f, 0.05f, 0.055f);
	const FLinearColor Hazard(0.95f, 0.62f, 0.08f);
	const FLinearColor Orange(0.92f, 0.38f, 0.07f);
	const FLinearColor Glass(0.25f, 0.42f, 0.5f, 0.1f);
	const FLinearColor Screen(0.03f, 0.16f, 0.11f);
	const FRotator AlongX(90.0f, 0.0f, 0.0f);
	const FRotator AlongY(0.0f, 0.0f, 90.0f);
}

AMarsTrackedRover::AMarsTrackedRover()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessPlayer = EAutoReceiveInput::Disabled;

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	Hull->SetBoxExtent(HullExtent);
	Hull->SetCollisionProfileName(TEXT("BlockAll"));
	Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SetRootComponent(Hull);

	Visual = CreateDefaultSubobject<USceneComponent>(TEXT("Visual"));
	Visual->SetupAttachment(Hull);
	Visual->SetRelativeLocation(FVector(0.0f, 0.0f, -GroundOffset));

	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(Hull);
	Boom->TargetArmLength = 1250.0f;
	Boom->SocketOffset = FVector(0.0f, 0.0f, 230.0f);
	Boom->bUsePawnControlRotation = false;
	Boom->bInheritPitch = false;
	Boom->bInheritRoll = false;
	Boom->bInheritYaw = false;
	Boom->bEnableCameraLag = true;
	Boom->CameraLagSpeed = 6.0f;
	Boom->bEnableCameraRotationLag = true;
	Boom->CameraRotationLagSpeed = 10.0f;
	Boom->bDoCollisionTest = true;

	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(Boom);
	ChaseCamera->SetFieldOfView(82.0f);

	// Driver's eye point: inside the seated driver's helmet (left seat), so you see your own gloves on the yoke.
	CabCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("CabCamera"));
	CabCamera->SetupAttachment(Visual);
	CabCamera->SetRelativeLocation(FVector(150.0f, -42.0f, 268.0f));
	CabCamera->SetFieldOfView(92.0f);
	CabCamera->SetAutoActivate(false);

	auto MakeHeadlight = [this](const TCHAR* Name, float Y)
	{
		USpotLightComponent* L = CreateDefaultSubobject<USpotLightComponent>(Name);
		L->SetupAttachment(Visual);
		L->SetRelativeLocationAndRotation(FVector(318.0f, Y, 168.0f), FRotator(-9.0f, 0.0f, 0.0f));
		L->SetIntensityUnits(ELightUnits::Lumens);
		L->SetIntensity(9000.0f);
		L->SetAttenuationRadius(5200.0f);
		L->SetInnerConeAngle(14.0f);
		L->SetOuterConeAngle(32.0f);
		L->SetLightColor(FLinearColor(0.9f, 0.95f, 1.0f));
		L->SetCastShadows(false);
		return L;
	};
	HeadlightL = MakeHeadlight(TEXT("HeadlightL"), -112.0f);
	HeadlightR = MakeHeadlight(TEXT("HeadlightR"), 112.0f);

	CabLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CabLight"));
	CabLight->SetupAttachment(Visual);
	CabLight->SetRelativeLocation(FVector(150.0f, 0.0f, 270.0f));
	CabLight->SetIntensityUnits(ELightUnits::Lumens);
	CabLight->SetIntensity(18.0f);
	CabLight->SetAttenuationRadius(160.0f);
	CabLight->SetLightColor(FLinearColor(1.0f, 0.72f, 0.45f));
	CabLight->SetCastShadows(false);
}

void AMarsTrackedRover::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildRover();
}

// ----------------------------------------------------------------------------
// Model
// ----------------------------------------------------------------------------

void AMarsTrackedRover::BuildRover()
{
	using S = EMarsPropShape;
	LinksL.Reset(); LinksR.Reset(); WheelsL.Reset(); WheelsR.Reset(); BogiesL.Reset(); BogiesR.Reset(); Sprockets.Reset(); TailLights.Reset();
	USceneComponent* V = Visual;
	auto P = [&](USceneComponent* Parent, S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f, FName Tag = NAME_None)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, R, C, E, false, Tag);
	};

	// ---- Lower hull: armoured tub between the track runs, sloped glacis, belly skid plate.
	P(V, S::Box, FVector(0, 0, 112), FVector(560, 210, 80), FRotator::ZeroRotator, Armor);
	P(V, S::Box, FVector(300, 0, 118), FVector(70, 206, 60), FRotator(-34, 0, 0), Armor);                // glacis
	P(V, S::Box, FVector(-300, 0, 114), FVector(50, 206, 70), FRotator(25, 0, 0), Armor);
	P(V, S::Box, FVector(0, 0, 70), FVector(500, 180, 12), FRotator::ZeroRotator, Gunmetal);              // skid plate
	for (int32 i = 0; i < 4; ++i)
	{
		P(V, S::Box, FVector(-210.0f + i * 140.0f, 0, 153), FVector(6, 214, 4), FRotator::ZeroRotator, Gunmetal); // weld seams
	}
	// Tow hooks + bumper.
	P(V, S::Box, FVector(334, 0, 96), FVector(16, 230, 22), FRotator::ZeroRotator, Gunmetal);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		P(V, S::Cylinder, FVector(344, Side * 80.0f, 96), FVector(10, 10, 16), AlongX, Hazard);
	}

	// ---- Pressurised cab (front): built from panels so the interior camera can see out.
	const float CabX0 = 40.0f, CabX1 = 262.0f, CabZ0 = 152.0f, CabZ1 = 312.0f, CabW = 200.0f;
	const float CabCx = (CabX0 + CabX1) * 0.5f, CabLen = CabX1 - CabX0;
	P(V, S::Box, FVector(CabCx, 0, CabZ0 + 3), FVector(CabLen, CabW, 6), FRotator::ZeroRotator, Gunmetal);      // floor
	P(V, S::Box, FVector(CabCx - 10, 0, CabZ1), FVector(CabLen + 20, CabW + 12, 12), FRotator::ZeroRotator, HullWhite); // roof
	P(V, S::Box, FVector(CabX0, 0, (CabZ0 + CabZ1) * 0.5f), FVector(8, CabW, CabZ1 - CabZ0), FRotator::ZeroRotator, HullWhite); // rear bulkhead
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Y = Side * CabW * 0.5f;
		P(V, S::Box, FVector(CabCx, Y, CabZ0 + 38), FVector(CabLen, 8, 76), FRotator::ZeroRotator, HullWhite);   // lower side wall
		P(V, S::Box, FVector(CabCx, Y, CabZ1 - 14), FVector(CabLen, 8, 16), FRotator::ZeroRotator, HullWhite);   // header
		P(V, S::Box, FVector(CabCx, Y, (CabZ0 + 76 + CabZ1 - 22) * 0.5f), FVector(CabLen - 30, 3, CabZ1 - CabZ0 - 98), FRotator::ZeroRotator, Glass, 0.0f); // side window
		for (int32 k = 0; k < 3; ++k)
		{
			P(V, S::Box, FVector(CabX0 + 10.0f + k * 100.0f, Y, (CabZ0 + CabZ1) * 0.5f + 10.0f), FVector(10, 10, CabZ1 - CabZ0 - 20), FRotator::ZeroRotator, Gunmetal); // pillars
		}
		P(V, S::Box, FVector(CabCx, Y + Side * 5.0f, CabZ0 + 50), FVector(CabLen - 40, 2, 6), FRotator::ZeroRotator, Orange, 2.0f);  // ID stripe
		// Hatch on the left side.
		if (Side < 0)
		{
			P(V, S::Box, FVector(120, Y - 5.0f, CabZ0 + 40), FVector(70, 3, 70), FRotator::ZeroRotator, Armor);
			P(V, S::Box, FVector(120, Y - 7.0f, CabZ0 + 40), FVector(10, 2, 30), FRotator::ZeroRotator, Hazard);
		}
	}
	// Raked windshield + frame, lower nose panel under it.
	P(V, S::Box, FVector(CabX1 + 10, 0, 268), FVector(4, CabW - 10, 90), FRotator(-28, 0, 0), Glass, 0.0f);
	P(V, S::Box, FVector(CabX1 + 12, 0, 225), FVector(10, CabW + 4, 10), FRotator::ZeroRotator, Gunmetal);
	P(V, S::Box, FVector(CabX1 - 10, 0, 310), FVector(10, CabW + 4, 10), FRotator::ZeroRotator, Gunmetal);
	P(V, S::Box, FVector(CabX1 + 6, 0, 0.5f * (CabZ0 + 225)), FVector(16, CabW, 225 - CabZ0), FRotator(-10, 0, 0), HullWhite);
	P(V, S::Box, FVector(CabX1 + 14, 0, 268), FVector(4, 6, 92), FRotator(-28, 0, 0), Gunmetal);               // centre mullion

	// ---- Cab interior: dash with screens, yokes, seats, overhead panel, sample-store readout.
	P(V, S::Box, FVector(236, 0, 196), FVector(44, CabW - 20, 40), FRotator(-12, 0, 0), Gunmetal);             // dash body
	const FVector Screens[4] = { FVector(246, -62, 218), FVector(246, -20, 218), FVector(246, 24, 218), FVector(246, 66, 218) };
	for (int32 i = 0; i < 4; ++i)
	{
		P(V, S::Box, Screens[i], FVector(2, 34, 16), FRotator(-30, 0, 0), i == 1 ? FLinearColor(0.03f, 0.12f, 0.2f) : Screen, 0.8f);
	}
	for (int32 i = 0; i < 12; ++i)
	{
		P(V, S::Box, FVector(222, -80.0f + i * 14.0f, 214), FVector(4, 8, 2), FRotator(-12, 0, 0), i % 4 == 0 ? Hazard : FLinearColor(0.2f, 0.7f, 0.4f), 3.0f, i % 5 == 0 ? FName(TEXT("Blink")) : FName());
	}
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Y = Side * 42.0f;
		const FLinearColor SeatFabric(0.15f, 0.2f, 0.28f);
		P(V, S::Box, FVector(140, Y, 182), FVector(52, 46, 14), FRotator::ZeroRotator, SeatFabric);                 // seat pan
		P(V, S::Box, FVector(114, Y, 224), FVector(10, 46, 70), FRotator(12, 0, 0), SeatFabric);                   // backrest
		P(V, S::Box, FVector(108, Y, 266), FVector(10, 26, 18), FRotator(12, 0, 0), SeatFabric);                   // headrest
		P(V, S::Box, FVector(140, Y, 170), FVector(40, 30, 10), FRotator::ZeroRotator, Gunmetal);                  // seat rail / damper
		for (int32 Belt = -1; Belt <= 1; Belt += 2)
		{
			P(V, S::Box, FVector(122, Y + Belt * 12.0f, 232), FVector(2, 5, 60), FRotator(12, 0, 0), Hazard);      // harness straps
		}
	}
	P(V, S::Box, FVector(196, 0, 297), FVector(78, 120, 8), FRotator::ZeroRotator, Gunmetal);                   // overhead panel
	P(V, S::Box, FVector(233, 0, 292), FVector(3, 70, 1.5f), FRotator::ZeroRotator, FLinearColor(0.6f, 0.4f, 0.1f), 1.2f, TEXT("Blink")); // master caution strip

	// ---- Rear lab / cargo module with chilled sample drawers and a ladder.
	P(V, S::Box, FVector(-140, 0, 214), FVector(330, 214, 124), FRotator::ZeroRotator, HullWhite);
	P(V, S::Box, FVector(-140, 0, 279), FVector(320, 200, 8), FRotator::ZeroRotator, Armor);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		for (int32 d = 0; d < 4; ++d)
		{
			const FVector DPos(-250.0f + d * 70.0f, Side * 108.0f, 196.0f);
			P(V, S::Box, DPos, FVector(60, 4, 40), FRotator::ZeroRotator, Gunmetal);                             // drawer face
			P(V, S::Box, DPos + FVector(0, Side * 2.5f, 12), FVector(30, 2, 4), FRotator::ZeroRotator, FLinearColor(0.3f, 0.8f, 1.0f), 3.0f); // status strip
		}
		P(V, S::Box, FVector(-140, Side * 109.0f, 250), FVector(300, 2, 10), FRotator::ZeroRotator, Orange, 1.5f);
	}
	// Rear cargo hatch: hinged at the top, swings up and out when you take a sample. Behind it, a chilled
	// rack of sample canisters (shown one per sample aboard).
	RearHatch = AMarsPropBuilder::AddPivot(V, FVector(-308, 0, 266), FRotator::ZeroRotator, NAME_None);
	if (RearHatch)
	{
		P(RearHatch, S::Box, FVector(0, 0, -56), FVector(4, 120, 110), FRotator::ZeroRotator, Gunmetal);
		P(RearHatch, S::Box, FVector(-3, 0, -56), FVector(2, 108, 98), FRotator::ZeroRotator, Armor);
		P(RearHatch, S::Box, FVector(-5, 0, -96), FVector(3, 40, 6), FRotator::ZeroRotator, FLinearColor(0.75f, 0.75f, 0.75f)); // pull handle
		P(RearHatch, S::Box, FVector(-4, 0, -30), FVector(2, 80, 8), FRotator::ZeroRotator, Hazard);                           // "BIOHAZARD" band
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(RearHatch, S::Cylinder, FVector(-2, Side * 52.0f, -2), FVector(6, 6, 14), AlongY, Gunmetal);                    // hinge knuckles
		}
	}
	P(V, S::Box, FVector(-290, 0, 168), FVector(36, 116, 4), FRotator::ZeroRotator, Gunmetal);                    // rack floor
	P(V, S::Box, FVector(-276, 0, 216), FVector(4, 112, 100), FRotator::ZeroRotator, FLinearColor(0.12f, 0.16f, 0.2f)); // insulated back wall
	P(V, S::Box, FVector(-288, 0, 262), FVector(30, 112, 3), FRotator::ZeroRotator, FLinearColor(0.6f, 0.85f, 1.0f), 2.5f); // cold-store light
	for (int32 c = 0; c < 4; ++c)
	{
		if (UStaticMeshComponent* Can = P(V, S::Cylinder, FVector(-292, -42.0f + c * 28.0f, 186), FVector(20, 20, 30), AlongX, FLinearColor(0.85f, 0.9f, 0.95f)))
		{
			Can->SetVisibility(false);
			CargoCanisters.Add(Can);
		}
	}
	for (int32 r = 0; r < 5; ++r)
	{
		P(V, S::Cylinder, FVector(-312, 60, 160.0f + r * 26.0f), FVector(4, 4, 34), AlongY, FLinearColor(0.7f, 0.7f, 0.7f)); // ladder rungs
	}
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		if (UStaticMeshComponent* T = P(V, S::Box, FVector(-310, Side * 95.0f, 158), FVector(4, 26, 14), FRotator::ZeroRotator, FLinearColor(1.0f, 0.05f, 0.03f), 4.0f))
		{
			TailLights.Add(T);
		}
	}
	// Seismometer packages racked on the back.
	for (int32 k = 0; k < 3; ++k)
	{
		P(V, S::Cylinder, FVector(-220.0f + k * 60.0f, 0, 300), FVector(40, 40, 36), FRotator::ZeroRotator, Hazard);
		P(V, S::Cylinder, FVector(-220.0f + k * 60.0f, 0, 320), FVector(30, 30, 6), FRotator::ZeroRotator, Gunmetal);
	}

	// ---- Roof: light bar, comms mast, spinning radar, solar film, aux battery boxes.
	P(V, S::Box, FVector(240, 0, 322), FVector(20, 190, 12), FRotator::ZeroRotator, Gunmetal);
	for (int32 i = 0; i < 6; ++i)
	{
		P(V, S::Box, FVector(251, -75.0f + i * 30.0f, 322), FVector(2, 20, 8), FRotator::ZeroRotator, FLinearColor(1.0f, 0.95f, 0.85f), 6.0f);
	}
	P(V, S::Cylinder, FVector(70, 70, 400), FVector(5, 5, 170), FRotator::ZeroRotator, FLinearColor(0.7f, 0.7f, 0.7f));
	P(V, S::Sphere, FVector(70, 70, 488), FVector(10, 10, 10), FRotator::ZeroRotator, FLinearColor(1.0f, 0.1f, 0.05f), 10.0f, TEXT("Blink"));
	RadarDish = AMarsPropBuilder::AddPivot(V, FVector(-60, -40, 300), FRotator::ZeroRotator, NAME_None);
	if (RadarDish)
	{
		P(RadarDish, S::Cylinder, FVector(0, 0, 12), FVector(8, 8, 24), FRotator::ZeroRotator, Gunmetal);
		P(RadarDish, S::Box, FVector(0, 0, 34), FVector(14, 90, 26), FRotator(10, 0, 0), FLinearColor(0.75f, 0.76f, 0.78f));
	}
	P(V, S::Box, FVector(140, 0, 320), FVector(160, 170, 3), FRotator::ZeroRotator, FLinearColor(0.06f, 0.1f, 0.25f), 0.3f); // solar film

	// ---- Armoured side skirts over the upper track run, with rock guards.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Y = Side * (TrackY + 42.0f);
		P(V, S::Box, FVector(0, Y, 132), FVector(600, 8, 36), FRotator::ZeroRotator, Armor);
		P(V, S::Box, FVector(0, Y + Side * 4.0f, 132), FVector(560, 2, 6), FRotator::ZeroRotator, Hazard);
		P(V, S::Box, FVector(0, Side * (TrackY + 20.0f), 150), FVector(600, 46, 6), FRotator::ZeroRotator, Gunmetal);  // fender
		for (int32 g = 0; g < 5; ++g)
		{
			P(V, S::Box, FVector(-240.0f + g * 120.0f, Y + Side * 3.0f, 132), FVector(6, 3, 34), FRotator::ZeroRotator, Gunmetal);
		}
	}

	BuildDrillRig();
	BuildTrack(-1);
	BuildTrack(+1);
	BuildCockpit();
	BuildDriverFigure();
	// Bolts, gaskets and chamfer lines on every hull panel (instanced: two draw calls for the lot).
	AMarsPropBuilder::AddHardSurfaceDetail(V);
}

void AMarsTrackedRover::BuildDrillRig()
{
	using S = EMarsPropShape;
	USceneComponent* V = Visual;
	auto P = [](USceneComponent* Parent, S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, R, C, E, false, NAME_None);
	};
	const FLinearColor Chrome(0.78f, 0.79f, 0.82f);
	const FLinearColor Hose(0.05f, 0.05f, 0.055f);

	// Slewing base on the front-right fender (outside the windscreen), yaws the whole rig outboard.
	DrillBase = AMarsPropBuilder::AddPivot(V, FVector(300, 118, 178), FRotator::ZeroRotator, NAME_None);
	if (!DrillBase)
	{
		return;
	}
	P(DrillBase, S::Cylinder, FVector(0, 0, -2), FVector(38, 38, 14), FRotator::ZeroRotator, Gunmetal);      // turret ring
	P(DrillBase, S::Cylinder, FVector(0, 0, 6), FVector(30, 30, 6), FRotator::ZeroRotator, Hazard);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		P(DrillBase, S::Box, FVector(0, Side * 13.0f, 14), FVector(16, 5, 22), FRotator::ZeroRotator, Armor);   // hinge lugs
	}
	P(DrillBase, S::Box, FVector(-26, 0, -6), FVector(14, 18, 10), FRotator::ZeroRotator, Armor);               // ram anchor

	// Boom: box girder with side plates and two hydraulic hoses.
	DrillBoom = AMarsPropBuilder::AddPivot(DrillBase, FVector(0, 0, 14), FRotator::ZeroRotator, NAME_None);
	if (DrillBoom)
	{
		P(DrillBoom, S::Cylinder, FVector(0, 0, 0), FVector(12, 12, 24), AlongY, Gunmetal);                    // root pin
		P(DrillBoom, S::Box, FVector(75, 0, 0), FVector(150, 16, 16), FRotator::ZeroRotator, Hazard);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(DrillBoom, S::Box, FVector(75, Side * 8.5f, 0), FVector(130, 1.5f, 11), FRotator::ZeroRotator, Armor); // side plates
			P(DrillBoom, S::Cylinder, FVector(75, Side * 5.0f, 10), FVector(2.4f, 2.4f, 140), AlongX, Hose);       // hoses
		}
		P(DrillBoom, S::Cylinder, FVector(150, 0, 0), FVector(14, 14, 26), AlongY, Gunmetal);                  // tip knuckle

		// Mast: stays vertical (counter-rotated), twin guide rails, the carriage rides between them.
		DrillMast = AMarsPropBuilder::AddPivot(DrillBoom, FVector(150, 0, 0), FRotator::ZeroRotator, NAME_None);
		if (DrillMast)
		{
			P(DrillMast, S::Box, FVector(0, 0, -4), FVector(22, 34, 12), FRotator::ZeroRotator, Gunmetal);     // mast head
			for (int32 Side = -1; Side <= 1; Side += 2)
			{
				P(DrillMast, S::Box, FVector(0, Side * 12.0f, -44), FVector(6, 5, 80), FRotator::ZeroRotator, Chrome); // guide rails
				P(DrillMast, S::Box, FVector(-4, Side * 12.0f, -44), FVector(2, 7, 80), FRotator::ZeroRotator, Gunmetal);
			}
			P(DrillMast, S::Box, FVector(0, 0, -85), FVector(8, 30, 5), FRotator::ZeroRotator, Gunmetal);      // rail foot / dust skirt
			P(DrillMast, S::Cylinder, FVector(0, 0, -88), FVector(30, 30, 3), FRotator::ZeroRotator, Hose);

			DrillCarriage = AMarsPropBuilder::AddPivot(DrillMast, FVector(0, 0, -14), FRotator::ZeroRotator, NAME_None);
			if (DrillCarriage)
			{
				P(DrillCarriage, S::Box, FVector(0, 0, 0), FVector(18, 30, 16), FRotator::ZeroRotator, Gunmetal);       // carriage shoes the rails
				P(DrillCarriage, S::Cylinder, FVector(0, 0, 13), FVector(17, 17, 14), FRotator::ZeroRotator, Hazard);   // drill motor
				P(DrillCarriage, S::Box, FVector(9.5f, 0, 2), FVector(1, 6, 3), FRotator::ZeroRotator, FLinearColor(0.2f, 1.0f, 0.4f), 4.0f);
				DrillSpin = AMarsPropBuilder::AddPivot(DrillCarriage, FVector(0, 0, -8), FRotator::ZeroRotator, NAME_None);
				if (DrillSpin)
				{
					P(DrillSpin, S::Cylinder, FVector(0, 0, -42), FVector(7, 7, 84), FRotator::ZeroRotator, FLinearColor(0.6f, 0.6f, 0.62f)); // drill string
					for (int32 f = 0; f < 6; ++f)
					{
						P(DrillSpin, S::Box, FVector(0, 0, -20.0f - f * 11.0f), FVector(13, 2.5f, 3), FRotator(0, f * 60.0f, 14), Gunmetal);  // auger flights
					}
					P(DrillSpin, S::Cone, FVector(0, 0, -90), FVector(11, 11, 12), FRotator(180, 0, 0), FLinearColor(0.85f, 0.75f, 0.4f)); // carbide bit
				}
			}
		}
	}

	// Hydraulic ram from the base to the boom: barrel fixed to the base, chrome rod re-aimed every frame.
	RamPivot = AMarsPropBuilder::AddPivot(DrillBase, FVector(-26, 0, -6), FRotator::ZeroRotator, NAME_None);
	if (RamPivot)
	{
		P(RamPivot, S::Cylinder, FVector(0, 0, 22), FVector(9, 9, 44), FRotator::ZeroRotator, Armor);           // barrel
		P(RamPivot, S::Cylinder, FVector(0, 0, 42), FVector(11, 11, 4), FRotator::ZeroRotator, Gunmetal);       // gland
		RamRod = P(RamPivot, S::Cylinder, FVector(0, 0, 50), FVector(4.5f, 4.5f, 60), FRotator::ZeroRotator, Chrome);
	}
}

void AMarsTrackedRover::BuildCockpit()
{
	using S = EMarsPropShape;
	USceneComponent* V = Visual;
	auto P = [](USceneComponent* Parent, S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f, FName Tag = NAME_None)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, R, C, E, false, Tag);
	};
	const FLinearColor Black(0.04f, 0.04f, 0.045f);
	const FLinearColor Panel(0.16f, 0.17f, 0.19f);
	const FLinearColor White(0.85f, 0.85f, 0.85f);
	const FLinearColor LampColors[4] = { FLinearColor(0.2f, 1.0f, 0.35f), FLinearColor(1.0f, 0.62f, 0.1f), FLinearColor(0.2f, 0.6f, 1.0f), FLinearColor(1.0f, 0.15f, 0.1f) };

	// Driver's yoke (rolls with steering, pitches with throttle); the passenger's is fixed.
	Yoke = AMarsPropBuilder::AddPivot(V, YokePos, FRotator::ZeroRotator, NAME_None);
	if (Yoke)
	{
		P(Yoke, S::Box, FVector(0, 0, 0), FVector(6, 30, 6), FRotator::ZeroRotator, Rubber);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			P(Yoke, S::Box, FVector(0, Side * 14.0f, 9), FVector(6, 5, 20), FRotator::ZeroRotator, Rubber);   // grips
			P(Yoke, S::Cylinder, FVector(2, Side * 14.0f, 20), FVector(3, 3, 1.5f), FRotator(-90, 0, 0), LampColors[Side < 0 ? 3 : 1], 3.0f); // thumb buttons
		}
		P(Yoke, S::Box, FVector(-8, 0, -6), FVector(16, 8, 8), FRotator::ZeroRotator, Gunmetal);            // column
	}
	P(V, S::Box, FVector(205, 42, 205), FVector(6, 30, 6), FRotator::ZeroRotator, Rubber);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		P(V, S::Box, FVector(205, 42 + Side * 14.0f, 214), FVector(6, 5, 20), FRotator::ZeroRotator, Rubber);
	}

	// Centre console: gear lever, headlight toggle, rows of illuminated push-buttons.
	P(V, S::Box, FVector(172, 0, 182), FVector(64, 26, 44), FRotator::ZeroRotator, Panel);
	P(V, S::Box, FVector(172, 0, 205), FVector(58, 22, 2), FRotator::ZeroRotator, Black);
	GearLever = AMarsPropBuilder::AddPivot(V, FVector(166, 0, 205), FRotator::ZeroRotator, NAME_None);
	if (GearLever)
	{
		P(GearLever, S::Cylinder, FVector(0, 0, 11), FVector(2.4f, 2.4f, 22), FRotator::ZeroRotator, White);
		P(GearLever, S::Sphere, FVector(0, 0, 23), FVector(6, 6, 7), FRotator::ZeroRotator, Orange);
	}
	P(V, S::Box, FVector(166, 0, 206), FVector(16, 3, 1), FRotator::ZeroRotator, FLinearColor(0.7f, 0.7f, 0.7f));   // gate slot
	LightToggle = AMarsPropBuilder::AddPivot(V, FVector(188, -7, 206), FRotator::ZeroRotator, NAME_None);
	if (LightToggle)
	{
		P(LightToggle, S::Cylinder, FVector(0, 0, 3), FVector(1.2f, 1.2f, 6), FRotator::ZeroRotator, White);
	}
	for (int32 b = 0; b < 6; ++b)
	{
		if (UStaticMeshComponent* Lamp = P(V, S::Cylinder, FVector(186.0f - (b / 2) * 8.0f, 6.0f + (b % 2) * 6.0f, 206), FVector(3.5f, 3.5f, 1.5f), FRotator::ZeroRotator, LampColors[b % 4], 2.5f))
		{
			CockpitLamps.Add(Lamp);
		}
	}

	// Lower dash: a row of illuminated push-buttons and four analogue gauges (needles animate).
	// Faces point back at the driver and up: a cylinder's cap faces along its local Z, so pitch +78 / +60
	// tips that axis toward -X (the seat). The needles' pivots use a frame whose X is the same face normal.
	for (int32 b = 0; b < 12; ++b)
	{
		P(V, S::Cylinder, FVector(229, -78.0f + b * 14.0f, 200), FVector(4, 4, 2), FRotator(78, 0, 0), LampColors[(b * 7) % 4], b % 3 == 0 ? 3.0f : 0.8f);
	}
	const float GaugeY[4] = { -88.0f, -6.0f, 34.0f, 86.0f };
	const FRotator FaceFrame(30.0f, 180.0f, 0.0f);       // X = face normal (toward the seat), Z = up the dial
	const FVector FaceNormal = FaceFrame.Vector();
	for (int32 g = 0; g < 4; ++g)
	{
		const FVector At(232, GaugeY[g], 232);
		P(V, S::Cylinder, At, FVector(13, 13, 2), FRotator(60, 0, 0), Black);                                     // gauge bezel
		P(V, S::Cylinder, At + FaceNormal * 0.7f, FVector(11, 11, 1), FRotator(60, 0, 0), FLinearColor(0.85f, 0.82f, 0.7f), 0.4f); // dial face
		for (int32 t = 0; t < 5; ++t)
		{
			const float A = FMath::DegreesToRadians(-120.0f + t * 60.0f);
			P(V, S::Box, At + FaceFrame.RotateVector(FVector(1.3f, FMath::Sin(A) * 4.6f, FMath::Cos(A) * 4.6f)), FVector(0.4f, 0.4f, 1.6f),
				FRotator(FaceFrame.Pitch, FaceFrame.Yaw, -FMath::RadiansToDegrees(A)), Black);                       // tick marks
		}
		if (USceneComponent* Needle = AMarsPropBuilder::AddPivot(V, At + FaceNormal * 1.6f, FaceFrame, NAME_None))
		{
			P(Needle, S::Box, FVector(0, 0, 2.2f), FVector(0.4f, 0.6f, 4.6f), FRotator::ZeroRotator, FLinearColor(0.95f, 0.15f, 0.05f), 1.0f);
			GaugeNeedles.Add(Needle);
		}
	}

	// Overhead panel, above and slightly ahead of the helmet (look up to see it): a row of toggle switches,
	// a bank of circuit breakers, and warning annunciators along its front edge.
	for (int32 t = 0; t < 14; ++t)
	{
		const FVector At(190, -52.0f + t * 8.0f, 292);
		P(V, S::Box, At, FVector(4, 5, 1.5f), FRotator::ZeroRotator, Black);
		P(V, S::Cylinder, At + FVector(1.2f, 0, -2.4f), FVector(1.1f, 1.1f, 4.5f), FRotator(t % 3 == 0 ? 25 : -25, 0, 0), White);  // toggle levers
	}
	for (int32 b = 0; b < 16; ++b)
	{
		const FVector At(170, -56.0f + b * 7.5f, 292);
		P(V, S::Box, At, FVector(5, 5, 2.5f), FRotator::ZeroRotator, Black);                                       // breakers
		P(V, S::Box, At + FVector(0, 0, -1.8f), FVector(2.5f, 2.5f, 1.2f), FRotator::ZeroRotator, b % 5 == 0 ? Hazard : White);
	}
	for (int32 a = 0; a < 6; ++a)
	{
		if (UStaticMeshComponent* Lamp = P(V, S::Box, FVector(226, -40.0f + a * 16.0f, 291), FVector(3, 12, 3), FRotator::ZeroRotator, LampColors[a % 2 == 0 ? 1 : 0], 1.0f))
		{
			CockpitLamps.Add(Lamp);
		}
	}

	// Right-side breaker wall, pressure gauges on the bulkhead, side telemetry screens on the A-pillars.
	for (int32 r = 0; r < 3; ++r)
	{
		for (int32 c = 0; c < 8; ++c)
		{
			P(V, S::Box, FVector(70.0f + c * 9.0f, 94, 236.0f + r * 9.0f), FVector(6, 3, 6), FRotator::ZeroRotator, (r + c) % 6 == 0 ? Hazard : Black);
		}
	}
	for (int32 g = 0; g < 2; ++g)
	{
		const FVector At(48, -60.0f + g * 120.0f, 250);
		P(V, S::Cylinder, At, FVector(16, 16, 3), FRotator(0, 0, 0) + FRotator(90, 0, 0), Black);
		P(V, S::Cylinder, At + FVector(1.8f, 0, 0), FVector(13, 13, 1), FRotator(90, 0, 0), FLinearColor(0.85f, 0.82f, 0.7f), 0.3f);
		P(V, S::Box, At + FVector(2.6f, 0, 2.0f), FVector(0.5f, 0.8f, 5.5f), FRotator(0, 0, 35.0f - g * 70.0f), FLinearColor(0.95f, 0.15f, 0.05f), 0.8f);
	}
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		// A-pillar telemetry screens: dark bezel, dim face, a few lines of readout.
		const FRotator ScreenRot(-20, Side * -30.0f, 0);
		const FVector At(248, Side * 88.0f, 258);
		P(V, S::Box, At + ScreenRot.RotateVector(FVector(1.6f, 0, 0)), FVector(2.5f, 21, 16), ScreenRot, Black);
		P(V, S::Box, At, FVector(1, 18, 13), ScreenRot, FLinearColor(0.02f, 0.08f, 0.1f), 0.5f);
		for (int32 Row = 0; Row < 4; ++Row)
		{
			P(V, S::Box, At + ScreenRot.RotateVector(FVector(-0.7f, -3.0f + (Row % 2) * 2.0f, 4.0f - Row * 2.6f)), FVector(0.3f, 10.0f - (Row % 3) * 2.5f, 0.7f),
				ScreenRot, Row == 0 ? FLinearColor(1.0f, 0.62f, 0.1f) : FLinearColor(0.3f, 0.9f, 0.6f), 1.2f);
		}
	}
}

void AMarsTrackedRover::BuildDriverFigure()
{
	using S = EMarsPropShape;
	auto P = [](USceneComponent* Parent, S Shape, const FVector& L, const FVector& Sz, const FRotator& R, const FLinearColor& C, float E = 0.0f)
	{
		return AMarsPropBuilder::AddPart(Parent, Shape, L, Sz, R, C, E, false, NAME_None);
	};
	const FLinearColor SuitWhite(0.86f, 0.86f, 0.84f);
	const FLinearColor SuitGrey(0.48f, 0.49f, 0.5f);
	const FLinearColor Glove(0.66f, 0.66f, 0.64f);
	const FLinearColor Visor(0.55f, 0.42f, 0.12f);

	DriverFigure = AMarsPropBuilder::AddPivot(Visual, SeatTop, FRotator::ZeroRotator, NAME_None);
	if (!DriverFigure)
	{
		return;
	}
	DriverAll.Add(DriverFigure);
	auto Upper = [&](UStaticMeshComponent* Part) { if (Part) { DriverUpperBody.Add(Part); } };

	// Legs (stay visible in the cab view: look down and they are yours).
	P(DriverFigure, S::Box, FVector(2, 0, 7), FVector(30, 34, 14), FRotator::ZeroRotator, SuitGrey);                  // pelvis
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		const float Y = Side * 9.0f;
		P(DriverFigure, S::Box, FVector(24, Y, 12), FVector(42, 14, 14), FRotator(-4, 0, 0), SuitWhite);                // thigh
		P(DriverFigure, S::Sphere, FVector(46, Y, 13), FVector(15, 15, 15), FRotator::ZeroRotator, SuitGrey);          // knee joint
		P(DriverFigure, S::Box, FVector(50, Y, -8), FVector(13, 13, 40), FRotator(8, 0, 0), SuitWhite);               // shin
		P(DriverFigure, S::Box, FVector(58, Y, -28), FVector(24, 14, 10), FRotator::ZeroRotator, FLinearColor(0.2f, 0.2f, 0.22f)); // boot
	}
	// Torso, life-support pack, helmet (hidden in the cab view: that is where the camera is).
	Upper(P(DriverFigure, S::Box, FVector(-4, 0, 38), FVector(26, 40, 46), FRotator(-8, 0, 0), SuitWhite));          // torso
	Upper(P(DriverFigure, S::Box, FVector(10, 0, 44), FVector(5, 24, 16), FRotator(-8, 0, 0), SuitGrey));            // chest control unit
	Upper(P(DriverFigure, S::Box, FVector(13, -5, 48), FVector(1, 4, 2), FRotator(-8, 0, 0), FLinearColor(0.2f, 1.0f, 0.4f), 4.0f));
	Upper(P(DriverFigure, S::Box, FVector(13, 5, 48), FVector(1, 4, 2), FRotator(-8, 0, 0), FLinearColor(1.0f, 0.6f, 0.1f), 4.0f));
	Upper(P(DriverFigure, S::Box, FVector(-24, 0, 40), FVector(16, 36, 42), FRotator(-8, 0, 0), SuitGrey));          // PLSS backpack
	Upper(P(DriverFigure, S::Cylinder, FVector(-2, 0, 64), FVector(24, 24, 6), FRotator::ZeroRotator, SuitGrey));    // neck ring
	Upper(P(DriverFigure, S::Sphere, FVector(-2, 0, 80), FVector(30, 30, 32), FRotator::ZeroRotator, SuitWhite));    // helmet shell
	Upper(P(DriverFigure, S::Sphere, FVector(8, 0, 80), FVector(18, 24, 18), FRotator::ZeroRotator, Visor, 0.15f));  // gold visor
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		Upper(P(DriverFigure, S::Cylinder, FVector(4, Side * 13.0f, 90), FVector(4, 4, 5), FRotator(-90, 0, 0), FLinearColor(1.0f, 0.95f, 0.85f), 3.0f)); // helmet lamps
		Upper(P(DriverFigure, S::Sphere, FVector(-2, Side * 22.0f, 56), FVector(16, 16, 16), FRotator::ZeroRotator, SuitGrey)); // shoulder bearings
	}

	// Arms: stretchable bones re-aimed every frame (two-bone IK to the yoke grips); gloves ride the yoke itself.
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		for (int32 Seg = 0; Seg < 2; ++Seg)
		{
			const float Len = Seg == 0 ? UpperArmLen : ForeArmLen;
			if (USceneComponent* Bone = AMarsPropBuilder::AddPivot(Visual, FVector::ZeroVector, FRotator::ZeroRotator, NAME_None))
			{
				P(Bone, S::Box, FVector(Len * 0.5f, 0, 0), FVector(Len, Seg == 0 ? 13.0f : 11.0f, Seg == 0 ? 13.0f : 11.0f), FRotator::ZeroRotator, SuitWhite);
				if (Seg == 1)
				{
					P(Bone, S::Cylinder, FVector(Len - 3.0f, 0, 0), FVector(13, 13, 5), AlongX, SuitGrey);                      // wrist ring
				}
				ArmBones.Add(Bone);
				DriverAll.Add(Bone);
			}
		}
	}
	if (Yoke)
	{
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			if (UStaticMeshComponent* G = P(Yoke, S::Box, FVector(-1, Side * 14.0f, 11), FVector(10, 9, 11), FRotator::ZeroRotator, Glove))
			{
				DriverAll.Add(G);
			}
		}
	}
	for (USceneComponent* C : DriverAll)
	{
		if (C)
		{
			C->SetVisibility(false, true);
		}
	}
}

void AMarsTrackedRover::BuildTrack(int32 Side)
{
	using S = EMarsPropShape;
	USceneComponent* V = Visual;
	const float Y = Side * TrackY;
	TArray<TObjectPtr<USceneComponent>>& Links = Side < 0 ? LinksL : LinksR;
	TArray<TObjectPtr<USceneComponent>>& Wheels = Side < 0 ? WheelsL : WheelsR;
	TArray<TObjectPtr<USceneComponent>>& Bogies = Side < 0 ? BogiesL : BogiesR;

	// Tread links: steel shoe with a raised grouser bar (local +Z = outward face).
	const float Spacing = LoopLength() / LinksPerSide;
	for (int32 i = 0; i < LinksPerSide; ++i)
	{
		USceneComponent* Link = AMarsPropBuilder::AddPivot(V, FVector(0, Y, 0), FRotator::ZeroRotator, NAME_None);
		if (!Link)
		{
			continue;
		}
		AMarsPropBuilder::AddPart(Link, S::Box, FVector(0, 0, 0), FVector(Spacing - 3.0f, 72, 5), FRotator::ZeroRotator, TreadSteel);  // shoe plate
		AMarsPropBuilder::AddPart(Link, S::Box, FVector(0, 0, 4.5f), FVector(5, 68, 4), FRotator::ZeroRotator, Gunmetal);             // grouser
		AMarsPropBuilder::AddPart(Link, S::Box, FVector(-Spacing * 0.22f, 0, 3.5f), FVector(Spacing * 0.36f, 54, 2.5f), FRotator::ZeroRotator, Rubber); // rubber pad
		AMarsPropBuilder::AddPart(Link, S::Box, FVector(0, 0, -4.5f), FVector(10, 12, 6), FRotator::ZeroRotator, Gunmetal);           // guide horn
		AMarsPropBuilder::AddPart(Link, S::Cylinder, FVector(Spacing * 0.5f - 1.5f, 0, 0), FVector(3.4f, 3.4f, 76), AlongY, Gunmetal); // hinge pin / end connectors
		Links.Add(Link);
	}

	// Sprocket (rear, driven) and idler (front): toothed discs on hubs.
	for (int32 End = -1; End <= 1; End += 2)
	{
		USceneComponent* Hub = AMarsPropBuilder::AddPivot(V, FVector(End * TrackHalfLen, Y, TrackCenterZ), FRotator::ZeroRotator, NAME_None);
		if (!Hub)
		{
			continue;
		}
		AMarsPropBuilder::AddPart(Hub, S::Cylinder, FVector::ZeroVector, FVector(TrackR * 1.75f, TrackR * 1.75f, 50), AlongY, Gunmetal);
		AMarsPropBuilder::AddPart(Hub, S::Cylinder, FVector(0, Side * 26.0f, 0), FVector(30, 30, 6), AlongY, Hazard);
		for (int32 t = 0; t < 10; ++t)
		{
			AMarsPropBuilder::AddPart(Hub, S::Box, FVector(0, 0, 0), FVector(TrackR * 2.0f + 6.0f, 20, 8), FRotator(t * 18.0f, 0, 0), TreadSteel); // teeth / spokes
		}
		Sprockets.Add(Hub);
	}

	// Road wheels on bogie arms (the bogie pivot moves vertically with the suspension).
	for (int32 w = 0; w < 5; ++w)
	{
		USceneComponent* Bogie = AMarsPropBuilder::AddPivot(V, FVector(WheelX[w], Y, WheelZ), FRotator::ZeroRotator, NAME_None);
		if (!Bogie)
		{
			continue;
		}
		// Torsion arm back to the hull + damper.
		AMarsPropBuilder::AddPart(Bogie, S::Box, FVector(-20, -Side * 26.0f, 22), FVector(52, 8, 10), FRotator(-28, 0, 0), Gunmetal);
		AMarsPropBuilder::AddPart(Bogie, S::Cylinder, FVector(10, -Side * 30.0f, 40), FVector(7, 7, 50), FRotator(15, 0, 0), FLinearColor(0.75f, 0.75f, 0.75f));
		USceneComponent* Wheel = AMarsPropBuilder::AddPivot(Bogie, FVector::ZeroVector, FRotator::ZeroRotator, NAME_None);
		if (Wheel)
		{
			AMarsPropBuilder::AddPart(Wheel, S::Cylinder, FVector(0, -10, 0), FVector(WheelRadius * 2.0f, WheelRadius * 2.0f, 18), AlongY, Rubber);
			AMarsPropBuilder::AddPart(Wheel, S::Cylinder, FVector(0, 10, 0), FVector(WheelRadius * 2.0f, WheelRadius * 2.0f, 18), AlongY, Rubber);
			AMarsPropBuilder::AddPart(Wheel, S::Cylinder, FVector(0, Side * 20.0f, 0), FVector(22, 22, 4), AlongY, FLinearColor(0.7f, 0.7f, 0.72f));
			for (int32 k = 0; k < 3; ++k)
			{
				AMarsPropBuilder::AddPart(Wheel, S::Box, FVector(0, Side * 21.0f, 0), FVector(WheelRadius * 1.5f, 2, 5), FRotator(k * 60.0f, 0, 0), Gunmetal);
			}
			Wheels.Add(Wheel);
		}
		Bogies.Add(Bogie);
	}
	// Return rollers on the top run.
	for (int32 r = -1; r <= 1; r += 2)
	{
		AMarsPropBuilder::AddPart(V, S::Cylinder, FVector(r * 120.0f, Y, TrackCenterZ + TrackR - 12.0f), FVector(20, 20, 30), AlongY, Gunmetal);
	}
}

void AMarsTrackedRover::BuildTrackPath(int32 SideIndex, TArray<FVector2D>& Pts, TArray<float>& Cum, float& Length) const
{
	const float* Off = SideIndex == 0 ? WheelOffsetL : WheelOffsetR;
	const float R = TrackR + LinkHalfThick;
	Pts.Reset();
	auto Arc = [&](float Cx, float Cz, float A0, float A1, int32 Steps)
	{
		for (int32 i = 0; i <= Steps; ++i)
		{
			const float A = FMath::Lerp(A0, A1, static_cast<float>(i) / Steps);
			Pts.Add(FVector2D(Cx + R * FMath::Cos(A), Cz + R * FMath::Sin(A)));
		}
	};
	// Top run from the rear sprocket to the front idler (riding the return rollers), then down around the idler...
	Pts.Add(FVector2D(-TrackHalfLen, TrackCenterZ + R));
	Arc(TrackHalfLen, TrackCenterZ, HALF_PI, -HALF_PI, 12);
	// ...under each road wheel at its current suspension height (the ground run follows the wheels)...
	for (int32 w = 4; w >= 0; --w)
	{
		const float Bottom = WheelZ + Off[w] - WheelRadius - LinkHalfThick;
		Pts.Add(FVector2D(WheelX[w] + 12.0f, Bottom));
		Pts.Add(FVector2D(WheelX[w] - 12.0f, Bottom));
	}
	// ...and back up around the drive sprocket to the start.
	Arc(-TrackHalfLen, TrackCenterZ, -HALF_PI, -1.5f * PI, 12);

	Cum.SetNum(Pts.Num());
	Cum[0] = 0.0f;
	for (int32 i = 1; i < Pts.Num(); ++i)
	{
		Cum[i] = Cum[i - 1] + FVector2D::Distance(Pts[i - 1], Pts[i]);
	}
	Length = Cum.Last() + FVector2D::Distance(Pts.Last(), Pts[0]);
}

// ----------------------------------------------------------------------------
// Lifecycle / input
// ----------------------------------------------------------------------------

void AMarsTrackedRover::BeginPlay()
{
	Super::BeginPlay();
	Yaw = GetActorRotation().Yaw;
	if (DockLocation.IsNearlyZero())
	{
		DockLocation = GetActorLocation();
	}
	for (TActorIterator<AMarsTerrainGenerator> It(GetWorld()); It; ++It)
	{
		TerrainActor = *It;
		break;
	}
	bool bHit = false;
	const float G = GroundZ(GetActorLocation(), bHit);
	if (bHit)
	{
		SetActorLocationAndRotation(FVector(GetActorLocation().X, GetActorLocation().Y, G + GroundOffset), FRotator(0.0f, Yaw, 0.0f));
		LastGroundZ = G;
	}
	HeadlightL->SetVisibility(false);
	HeadlightR->SetVisibility(false);
	UpdateTracks(0.0f);
}

void AMarsTrackedRover::SetupPlayerInputComponent(UInputComponent* In)
{
	Super::SetupPlayerInputComponent(In);
	In->BindAxis(TEXT("MoveForward"), this, &AMarsTrackedRover::MoveForwardInput);
	In->BindAxis(TEXT("MoveRight"), this, &AMarsTrackedRover::MoveRightInput);
	In->BindAxis(TEXT("Turn"), this, &AMarsTrackedRover::TurnInput);
	In->BindAxis(TEXT("LookUp"), this, &AMarsTrackedRover::LookUpInput);
	In->BindAction(TEXT("Sprint"), IE_Pressed, this, &AMarsTrackedRover::GearPressed);
	In->BindAction(TEXT("Interact"), IE_Pressed, this, &AMarsTrackedRover::ExitPressed);
	In->BindAction(TEXT("LandingGear"), IE_Pressed, this, &AMarsTrackedRover::ToggleLights);
	In->BindAction(TEXT("CameraView"), IE_Pressed, this, &AMarsTrackedRover::ToggleCamera);
	In->BindAction(TEXT("Reload"), IE_Pressed, this, &AMarsTrackedRover::ToolPressed);
	In->BindAction(TEXT("Reload"), IE_Released, this, &AMarsTrackedRover::ToolReleased);
	In->BindAction(TEXT("ToggleHUD"), IE_Pressed, this, &AMarsTrackedRover::ToggleHUDPressed);
	In->BindAction(TEXT("Map"), IE_Pressed, this, &AMarsTrackedRover::ToggleMapPressed);
	In->BindAction(TEXT("TalkToAria"), IE_Pressed, this, &AMarsTrackedRover::TalkPressed);
	FInputActionBinding& Pause = In->BindAction(TEXT("Pause"), IE_Pressed, this, &AMarsTrackedRover::PausePressed);
	Pause.bExecuteWhenPaused = true;
}

void AMarsTrackedRover::PausePressed()
{
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->TogglePauseMenu();
	}
}

void AMarsTrackedRover::ToggleHUDPressed()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->ToggleMinimalHUD();
		}
	}
}

void AMarsTrackedRover::TalkPressed()
{
	if (AMarsGameMode* GM = GetWorld()->GetAuthGameMode<AMarsGameMode>())
	{
		GM->OpenAriaTerminal();
	}
}

void AMarsTrackedRover::ToggleMapPressed()
{
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (AMarsHUD* Hud = Cast<AMarsHUD>(PC->GetHUD()))
		{
			Hud->ToggleMap();
		}
	}
}

void AMarsTrackedRover::ToggleLights()
{
	bLights = !bLights;
	if (AMarsCharacter* D = Driver.Get())
	{
		D->ShowNotification(FText::FromString(bLights ? TEXT("FLOODLIGHTS ON") : TEXT("FLOODLIGHTS OFF")), 1.5f);
		if (UMarsAudioManager* Audio = D->GetAudioManager())
		{
			Audio->PlayUIBeep(bLights ? 1.3f : 0.9f);
		}
	}
}

void AMarsTrackedRover::ToggleCamera()
{
	bCockpitView = !bCockpitView;
	ChaseCamera->SetActive(!bCockpitView);
	CabCamera->SetActive(bCockpitView);
	CabYaw = 0.0f;
	CabPitch = -6.0f;
}

// ----------------------------------------------------------------------------
// Boarding
// ----------------------------------------------------------------------------

void AMarsTrackedRover::Interact_Implementation(AMarsCharacter* Character)
{
	if (IsAtRearHatch(Character))
	{
		UseRearHatch(Character);
		return;
	}
	Board(Character);
}

FText AMarsTrackedRover::GetInteractionPrompt_Implementation(AMarsCharacter* Character) const
{
	if (IsAtRearHatch(Character))
	{
		return RearHatchPrompt(Character);
	}
	return FText::FromString(FString::Printf(TEXT("[E] Climb into rover RV-1   (battery %.0f %%, %d in the rear cargo bay)"), GetBattery01() * 100.0f, GetCargoCount()));
}

bool AMarsTrackedRover::IsAtRearHatch(const AMarsCharacter* Character) const
{
	if (!Character || Driver.IsValid())
	{
		return false;
	}
	const FVector Local = GetActorTransform().InverseTransformPosition(Character->GetActorLocation());
	return Local.X < -230.0f && FMath::Abs(Local.Y) < 260.0f;
}

FText AMarsTrackedRover::RearHatchPrompt(const AMarsCharacter* Character) const
{
	if (Character && Character->IsCarrying())
	{
		return FText::FromString(FString::Printf(TEXT("[E] Stow the %s back in the chilled cargo bay"), *UMarsItemLibrary::GetItemName(Character->GetCarriedItem()).ToString().ToLower()));
	}
	for (const FMarsInventorySlot& S : Cargo)
	{
		if (S.Count > 0 && AMarsCharacter::IsHeavySample(S.ItemType))
		{
			return FText::FromString(FString::Printf(TEXT("[E] Open the rear hatch and lift out the %s (two hands)   - %d aboard"),
				*UMarsItemLibrary::GetItemName(S.ItemType).ToString().ToLower(), GetCargoCount()));
		}
	}
	if (GetCargoCount() > 0)
	{
		return FText::FromString(TEXT("[E] Open the rear hatch and take the salvage"));
	}
	return FText::FromString(TEXT("Rear cargo bay - empty"));
}

void AMarsTrackedRover::UseRearHatch(AMarsCharacter* Character)
{
	if (!Character)
	{
		return;
	}
	HatchHold = 4.0f;
	if (UMarsAudioManager* Audio = Character->GetAudioManager())
	{
		Audio->PlayHydraulicSqueak(0.35f);
		Audio->PlayAirlockHiss(GetActorLocation(), 0.6f);
	}
	// Putting a sample back.
	if (Character->IsCarrying())
	{
		const EMarsItemType Item = Character->GetCarriedItem();
		AddCargo(Item, 1);
		Character->EndCarry();
		Character->ShowNotification(FText::FromString(FString::Printf(TEXT("%s STOWED IN THE CHILLED CARGO BAY"), *UMarsItemLibrary::GetItemName(Item).ToString().ToUpper())), 2.5f);
		return;
	}
	// Heavy samples come out one at a time, into your arms.
	for (int32 i = 0; i < Cargo.Num(); ++i)
	{
		FMarsInventorySlot& S = Cargo[i];
		if (S.Count > 0 && AMarsCharacter::IsHeavySample(S.ItemType))
		{
			const EMarsItemType Item = S.ItemType;
			if (!Character->BeginCarry(Item, false))
			{
				return;
			}
			if (--S.Count <= 0)
			{
				Cargo.RemoveAt(i);
			}
			Character->ShowNotification(FText::FromString(FString::Printf(TEXT("%s LIFTED OUT - SEAL IT AT THE PACKAGING UNIT (SEC-01 AIRLOCK), THEN TAKE THE CRATE TO THE XENOLAB ANALYZER"),
				*UMarsItemLibrary::GetItemName(Item).ToString().ToUpper())), 6.0f);
			UMarsNarrativeDirector::Report(this, TEXT("RoverUnloaded"));
			return;
		}
	}
	if (GetCargoCount() > 0)
	{
		UnloadLightCargoTo(Character);
		return;
	}
	Character->ShowNotification(FText::FromString(TEXT("CARGO BAY EMPTY")), 2.0f);
}

void AMarsTrackedRover::Board(AMarsCharacter* Character)
{
	APlayerController* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!PC || Driver.IsValid() || Character->IsDead())
	{
		return;
	}
	if (!Character->GetSuit() || !Character->GetSuit()->IsSuitDonned())
	{
		Character->ShowNotification(FText::FromString(TEXT("SUIT UP FIRST - THE ROVER HATCH IS ON THE SURFACE SIDE")), 3.0f);
		return;
	}
	if (Character->IsCarrying())
	{
		Character->ShowNotification(FText::FromString(TEXT("HANDS FULL - STOW IT IN THE REAR CARGO HATCH OR SET IT DOWN (X)")), 3.0f);
		return;
	}
	Driver = Character;
	Character->Holster();
	Character->GetCharacterMovement()->DisableMovement();
	Character->SetActorEnableCollision(false);
	Character->SetActorHiddenInGame(true);
	Character->AttachToComponent(Visual, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Character->SetActorRelativeLocation(FVector(150.0f, -42.0f, 210.0f));
	PC->Possess(this);
	PC->SetControlRotation(FRotator(0.0f, Yaw, 0.0f));
	// Climbing through the hatch: a blink instead of a hard cut to the chase camera.
	if (PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, 0.45f, FLinearColor::Black, false, false);
	}
	CameraPitch = -14.0f;
	CameraYawOffset = 0.0f;
	bCockpitView = FParse::Param(FCommandLine::Get(), TEXT("AutoCab"));
	// Floodlights default on after dark only (they wash out the ground in daylight).
	if (const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>())
	{
		bLights = Env->IsNight() || Env->GetStormIntensity() > 0.3f;
	}
	ChaseCamera->SetActive(!bCockpitView);
	CabCamera->SetActive(bCockpitView);
	if (UMarsAudioManager* Audio = Character->GetAudioManager())
	{
		Audio->PlayAirlockHiss(GetActorLocation(), 1.5f);
	}
	Character->ShowNotification(FText::FromString(TEXT("RV-1 ONLINE  //  W/S DRIVE  A/D STEER  SHIFT GEAR  V CAB VIEW  L LIGHTS  R TOOL ARM  E EXIT")), 5.0f);
	UMarsNarrativeDirector::Report(this, TEXT("RoverBoarded"));
}

bool AMarsTrackedRover::TryExit()
{
	AMarsCharacter* Character = Driver.Get();
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!Character || !PC)
	{
		return false;
	}
	if (FMath::Abs(Speed) > 120.0f)
	{
		Character->ShowNotification(FText::FromString(TEXT("STOP THE ROVER BEFORE YOU OPEN THE HATCH")), 2.0f);
		return false;
	}
	const FRotator Heading(0.0f, Yaw, 0.0f);
	const FVector Left = -FRotationMatrix(Heading).GetUnitAxis(EAxis::Y);
	FVector Out = GetActorLocation() + Left * 330.0f + Heading.Vector() * 60.0f;
	bool bHit = false;
	const float G = GroundZ(Out, bHit);
	Out.Z = (bHit ? G : GetActorLocation().Z - GroundOffset) + 110.0f;

	Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Character->SetActorLocationAndRotation(Out, FRotator(0.0f, Yaw - 90.0f, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
	Character->SetActorHiddenInGame(false);
	Character->SetActorEnableCollision(true);
	Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	PC->Possess(Character);
	PC->SetControlRotation(FRotator(0.0f, Yaw - 90.0f, 0.0f));
	// Glide from the rover camera down to your eyes beside the hatch rather than cutting.
	PC->SetViewTarget(this);
	PC->SetViewTargetWithBlend(Character, 0.5f, VTBlend_EaseInOut, 2.0f, false);
	if (UMarsAudioManager* Audio = Character->GetAudioManager())
	{
		Audio->PlaySwitchClick(1);
		Audio->PlayAirlockHiss(GetActorLocation(), 0.8f);
	}
	if (GetCargoCount() > 0)
	{
		Character->ShowNotification(FText::FromString(TEXT("CARGO IS IN THE REAR BAY - WALK TO THE BACK OF THE ROVER AND PRESS E AT THE HATCH")), 4.0f);
	}
	Driver.Reset();
	InForward = InTurn = 0.0f;
	bToolHeld = false;
	ChaseCamera->SetActive(true);
	CabCamera->SetActive(false);
	UMarsNarrativeDirector::Report(this, TEXT("RoverExited"));
	return true;
}

void AMarsTrackedRover::PlaceRover(const FTransform& Xf)
{
	Yaw = Xf.Rotator().Yaw;
	BodyPitch = Xf.Rotator().Pitch;
	BodyRoll = Xf.Rotator().Roll;
	TrackL = TrackR = 0.0f;
	VelZ = 0.0f;
	SetActorTransform(Xf, false, nullptr, ETeleportType::TeleportPhysics);
	LastGroundZ = Xf.GetLocation().Z - GroundOffset;
}

int32 AMarsTrackedRover::GetCargoCount() const
{
	int32 N = 0;
	for (const FMarsInventorySlot& S : Cargo)
	{
		N += S.Count;
	}
	return N;
}

void AMarsTrackedRover::AddCargo(EMarsItemType Type, int32 Count)
{
	for (FMarsInventorySlot& S : Cargo)
	{
		if (S.ItemType == Type)
		{
			S.Count += Count;
			return;
		}
	}
	FMarsInventorySlot Slot;
	Slot.ItemType = Type;
	Slot.Count = Count;
	Cargo.Add(Slot);
}

void AMarsTrackedRover::UnloadLightCargoTo(AMarsCharacter* Character)
{
	UMarsInventoryComponent* Inv = Character ? Character->GetInventory() : nullptr;
	if (!Inv || Cargo.Num() == 0)
	{
		return;
	}
	// Carry mass is limited: whatever does not fit stays in the sample case (never destroy story cargo).
	FString Summary;
	TArray<FMarsInventorySlot> LeftInCase;
	for (const FMarsInventorySlot& S : Cargo)
	{
		if (S.Count <= 0)
		{
			continue;
		}
		if (AMarsCharacter::IsHeavySample(S.ItemType))
		{
			LeftInCase.Add(S); // cores come out by hand, one at a time
			continue;
		}
		const int32 Taken = Inv->AddItem(S.ItemType, S.Count);
		if (Taken > 0)
		{
			Summary += FString::Printf(TEXT("%s%d x %s"), Summary.IsEmpty() ? TEXT("") : TEXT(", "), Taken, *UMarsItemLibrary::GetItemName(S.ItemType).ToString().ToUpper());
		}
		if (Taken < S.Count)
		{
			FMarsInventorySlot Rest = S;
			Rest.Count = S.Count - Taken;
			LeftInCase.Add(Rest);
		}
	}
	Cargo = MoveTemp(LeftInCase);
	if (!Summary.IsEmpty())
	{
		Character->ShowNotification(FText::FromString(TEXT("TAKEN FROM THE CARGO BAY: ") + Summary), 5.0f);
		UMarsNarrativeDirector::Report(this, TEXT("RoverUnloaded"));
	}
	else if (Cargo.Num() > 0)
	{
		Character->ShowNotification(FText::FromString(TEXT("TOO HEAVY - DROP SOMETHING FROM YOUR INVENTORY, THEN TRY THE HATCH AGAIN")), 5.0f);
	}
}

ARoverTaskSite* AMarsTrackedRover::FindToolSite(float RadiusCm) const
{
	ARoverTaskSite* Best = nullptr;
	float BestD = RadiusCm;
	for (TActorIterator<ARoverTaskSite> It(GetWorld()); It; ++It)
	{
		if (It->IsCompleted() || It->Task == ERoverTask::Calibrate)
		{
			continue;
		}
		const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (D < BestD)
		{
			BestD = D;
			Best = *It;
		}
	}
	return Best;
}

// ----------------------------------------------------------------------------
// Simulation
// ----------------------------------------------------------------------------

float AMarsTrackedRover::GroundZ(const FVector& At, bool& bHit) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RoverGround), false, this);
	if (Driver.IsValid())
	{
		Params.AddIgnoredActor(Driver.Get());
	}
	const FVector Top(At.X, At.Y, At.Z + 400.0f);
	bHit = GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0, 0, 200000.0f), ECC_WorldStatic, Params);
	return bHit ? Hit.ImpactPoint.Z : -1e7f;
}

void AMarsTrackedRover::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (DeltaTime <= 0.0f)
	{
		return;
	}
	UpdateDrive(DeltaTime);
	UpdateTracks(DeltaTime);
	UpdateTool(DeltaTime);
	UpdateCockpit(DeltaTime);
	UpdateSystems(DeltaTime);
	UpdateWear(DeltaTime);
	UpdateCamera(DeltaTime);
	UpdateAudio(DeltaTime);
}

void AMarsTrackedRover::UpdateDrive(float DeltaTime)
{
	const bool bDriving = Driver.IsValid() && GetController() != nullptr;
	// Solar storm: the motor controllers brown out in bursts.
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	const bool bStormGlitch = Storm && Storm->IsActive() && FMath::Frac(GetWorld()->GetTimeSeconds() * 0.37f) < 0.16f;
	const bool bPower = BatteryWh > 0.0f && !bStormGlitch;

	// Dev capture: "-AutoDrive" rolls forward, carves a turn, then pivots.
	if (bDriving && FParse::Param(FCommandLine::Get(), TEXT("AutoDrive")))
	{
		AutoDriveTime += DeltaTime;
		InForward = AutoDriveTime > 1.5f && AutoDriveTime < 12.0f ? 1.0f : 0.0f;
		InTurn = (AutoDriveTime > 6.0f && AutoDriveTime < 8.5f) ? 0.6f : (AutoDriveTime > 12.0f ? 1.0f : 0.0f);
	}

	const float Throttle = bDriving && bPower ? FMath::Clamp(InForward, -1.0f, 1.0f) : 0.0f;
	const float Turn = bDriving && bPower ? FMath::Clamp(InTurn, -1.0f, 1.0f) : 0.0f;
	// Differential skid-steer: the outer track speeds up, the inner one slows (or reverses for a pivot).
	const float TargetL = FMath::Clamp(Throttle + Turn * (FMath::Abs(Throttle) > 0.1f ? 0.55f : 0.8f), -1.0f, 1.0f);
	const float TargetR = FMath::Clamp(Throttle - Turn * (FMath::Abs(Throttle) > 0.1f ? 0.55f : 0.8f), -1.0f, 1.0f);
	const float Accel = (Throttle == 0.0f && Turn == 0.0f) ? 2.4f : 1.3f; // engine braking is quicker than spin-up
	TrackL = FMath::FInterpTo(TrackL, TargetL, DeltaTime, Accel);
	TrackR = FMath::FInterpTo(TrackR, TargetR, DeltaTime, Accel);

	// Worn treads lose grip and top speed; a hot motor is derated until it cools. Never below ~45 % (no soft-lock).
	const float WearSpeed = (1.0f - 0.25f * (TreadWearL + TreadWearR) * 0.5f) * (bThermalDerate ? 0.6f : 1.0f);
	const float MaxV = (bHighGear ? HighGearSpeedCmS : MaxSpeedCmS) * WearSpeed;
	// Climbing costs speed, descending gains a little; very steep ground bleeds traction.
	const float Avg = (TrackL + TrackR) * 0.5f;
	const float Uphill = BodyPitch * FMath::Sign(Avg);
	const float SlopeFactor = FMath::Clamp(1.0f - Uphill / 38.0f, 0.12f, 1.25f);
	Speed = Avg * MaxV * SlopeFactor;
	const float YawRate = (TrackL - TrackR) * 0.5f * MaxYawRate * (bHighGear ? 0.8f : 1.0f);
	// Uneven tread wear: the more worn belt slips, so she pulls toward that side.
	const float Pull = (TreadWearR - TreadWearL) * 7.0f * FMath::Abs(Avg);
	Yaw += (YawRate + Pull) * DeltaTime;
	MotorLoad = FMath::Clamp(FMath::Max(FMath::Abs(TrackL), FMath::Abs(TrackR)) * (0.6f + 0.4f * FMath::Clamp(Uphill / 20.0f, 0.0f, 1.0f)) + (bHighGear ? 0.1f : 0.0f), 0.0f, 1.0f);

	const FRotator Heading(0.0f, Yaw, 0.0f);
	const FVector Fwd = Heading.Vector();
	const FVector Right = FRotationMatrix(Heading).GetUnitAxis(EAxis::Y);
	FVector Loc = GetActorLocation();
	FVector Delta = Fwd * Speed * DeltaTime;

	// Steep side-slope / rollover protection: slide downhill a little when roll is extreme.
	if (FMath::Abs(BodyRoll) > 26.0f)
	{
		Delta += Right * FMath::Sign(BodyRoll) * 120.0f * DeltaTime;
	}

	// Collision: sweep a raised hull box (so pebbles pass under the belly) against everything but the terrain.
	if (!Delta.IsNearlyZero())
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RoverSweep), false, this);
		if (Driver.IsValid())
		{
			Params.AddIgnoredActor(Driver.Get());
		}
		if (TerrainActor.IsValid())
		{
			Params.AddIgnoredActor(TerrainActor.Get());
		}
		const FVector Raise(0, 0, 40.0f);
		FHitResult Hit;
		const FVector Ext(HullExtent.X, HullExtent.Y, HullExtent.Z - 30.0f);
		if (GetWorld()->SweepSingleByChannel(Hit, Loc + Raise, Loc + Raise + Delta, Heading.Quaternion(), ECC_WorldStatic, FCollisionShape::MakeBox(Ext), Params))
		{
			if (Hit.bStartPenetrating)
			{
				// Already overlapping (spawned in a prop): push out along the penetration normal.
				Delta = Hit.Normal * Hit.PenetrationDepth;
			}
			else
			{
				Delta = Delta * FMath::Max(Hit.Time - 0.02f, 0.0f);
				const FVector Slide = FVector::VectorPlaneProject(Fwd * Speed * DeltaTime, Hit.ImpactNormal) * 0.4f;
				Delta += FVector(Slide.X, Slide.Y, 0.0f);
				if (FMath::Abs(Speed) > 250.0f)
				{
					if (AMarsCharacter* D = Driver.Get())
					{
						D->AddCameraShake(0.8f);
						if (UMarsAudioManager* Audio = D->GetAudioManager())
						{
							Audio->PlayBulletImpact(Hit.ImpactPoint, true);
						}
					}
					if (BumpCooldown <= 0.0f)
					{
						BumpCooldown = 0.8f;
						AddDamage(EMarsRoverSystem::Hull, FMath::Clamp((FMath::Abs(Speed) - 250.0f) / 2000.0f, 0.01f, 0.08f), TEXT("impact"));
						AddDamage(EMarsRoverSystem::Suspension, 0.01f, nullptr);
					}
				}
				TrackL *= 0.5f;
				TrackR *= 0.5f;
			}
		}
	}
	Loc += FVector(Delta.X, Delta.Y, 0.0f);

	// Terrain following: four contact points under the track ends.
	FVector Corners[4] = { FVector(TrackHalfLen, -TrackY, 0), FVector(TrackHalfLen, TrackY, 0), FVector(-TrackHalfLen, -TrackY, 0), FVector(-TrackHalfLen, TrackY, 0) };
	float Z[4];
	int32 Hits = 0;
	float Sum = 0.0f;
	for (int32 i = 0; i < 4; ++i)
	{
		const FVector W = Loc + Heading.RotateVector(Corners[i]);
		bool bHit = false;
		Z[i] = GroundZ(FVector(W.X, W.Y, Loc.Z), bHit);
		if (!bHit)
		{
			Z[i] = LastGroundZ;
		}
		else
		{
			++Hits;
		}
		Sum += Z[i];
	}
	const float GroundAvg = Sum / 4.0f;
	LastGroundZ = GroundAvg;
	const float FrontZ = (Z[0] + Z[1]) * 0.5f, RearZ = (Z[2] + Z[3]) * 0.5f;
	const float LeftZ = (Z[0] + Z[2]) * 0.5f, RightZ = (Z[1] + Z[3]) * 0.5f;
	const float TargetPitch = FMath::RadiansToDegrees(FMath::Atan2(FrontZ - RearZ, 2.0f * TrackHalfLen));
	const float TargetRoll = FMath::RadiansToDegrees(FMath::Atan2(LeftZ - RightZ, 2.0f * TrackY));
	// Sprung hull: a damped spring toward the ground plane (sub-stepped), so she rocks and settles over rock
	// instead of snapping to it. Worn dampers let her wallow.
	{
		const float Stiff = 60.0f;
		const float Damp = 12.5f * (1.0f - 0.45f * SuspensionWear);
		const float GoalPitch = FMath::Clamp(TargetPitch, -40.0f, 40.0f);
		const float GoalRoll = FMath::Clamp(TargetRoll, -35.0f, 35.0f);
		float Remaining = FMath::Min(DeltaTime, 0.1f);
		while (Remaining > KINDA_SMALL_NUMBER)
		{
			const float Step = FMath::Min(Remaining, 1.0f / 120.0f);
			PitchVel += ((GoalPitch - BodyPitch) * Stiff - PitchVel * Damp) * Step;
			RollVel += ((GoalRoll - BodyRoll) * Stiff - RollVel * Damp) * Step;
			BodyPitch += PitchVel * Step;
			BodyRoll += RollVel * Step;
			Remaining -= Step;
		}
	}

	// Height: settle onto the ground; off a crest it falls at Mars gravity.
	const float TargetZ = GroundAvg + GroundOffset;
	if (Hits > 0 && Loc.Z > TargetZ + 6.0f)
	{
		VelZ -= MarsG * DeltaTime;
		Loc.Z = FMath::Max(Loc.Z + VelZ * DeltaTime, TargetZ);
		if (Loc.Z <= TargetZ + 0.5f && VelZ < -260.0f)
		{
			AddDamage(EMarsRoverSystem::Suspension, FMath::Clamp(-VelZ / 12000.0f, 0.01f, 0.06f), TEXT("landing"));
			PitchVel -= FMath::Clamp(-VelZ / 25.0f, 0.0f, 40.0f); // the nose dips on the landing and springs back
			if (AMarsCharacter* D = Driver.Get())
			{
				D->AddCameraShake(FMath::Clamp(-VelZ / 500.0f, 0.3f, 1.4f));
				if (UMarsAudioManager* Audio = D->GetAudioManager())
				{
					Audio->PlayHydraulicSqueak(1.4f);
				}
			}
		}
	}
	else
	{
		VelZ = 0.0f;
		Loc.Z = Hits > 0 ? FMath::FInterpTo(Loc.Z, TargetZ, DeltaTime, 14.0f) : Loc.Z;
	}
	SetActorLocationAndRotation(Loc, FRotator(BodyPitch, Yaw, BodyRoll));

	// Docked at the vehicle bay?
	const bool bWasDocked = bDocked;
	bDocked = DistanceToBay() < 1000.0f && FMath::Abs(Speed) < 60.0f;
	if (bDocked && !bWasDocked && Driver.IsValid())
	{
		Driver->ShowNotification(FText::FromString(TEXT("DOCKED AT THE VEHICLE BAY - CHARGING. E TO CLIMB OUT AND UNLOAD")), 3.0f);
		UMarsNarrativeDirector::Report(this, TEXT("RoverDocked"));
	}

	// Drive-through calibration gates complete themselves.
	if (Driver.IsValid())
	{
		for (TActorIterator<ARoverTaskSite> It(GetWorld()); It; ++It)
		{
			if (!It->IsCompleted() && It->Task == ERoverTask::Calibrate && FVector::Dist2D(It->GetActorLocation(), Loc) < 1100.0f)
			{
				It->Complete(this);
			}
		}
	}
}

void AMarsTrackedRover::UpdateTracks(float DeltaTime)
{
	const float MaxV = bHighGear ? HighGearSpeedCmS : MaxSpeedCmS;
	TrackDistL += TrackL * MaxV * DeltaTime;
	TrackDistR += TrackR * MaxV * DeltaTime;

	// Suspension: each road wheel finds the ground under it and the bogie rises / drops (-14..+18 cm).
	const FTransform Xf = Visual->GetComponentTransform();
	float MaxJolt = 0.0f;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TArray<TObjectPtr<USceneComponent>>& Bogies = Side == 0 ? BogiesL : BogiesR;
		float* Offsets = Side == 0 ? WheelOffsetL : WheelOffsetR;
		const float Y = (Side == 0 ? -1.0f : 1.0f) * TrackY;
		for (int32 w = 0; w < 5 && w < Bogies.Num(); ++w)
		{
			const FVector NominalWorld = Xf.TransformPosition(FVector(WheelX[w], Y, WheelZ));
			bool bHit = false;
			const float G = DeltaTime > 0.0f ? GroundZ(NominalWorld + FVector(0, 0, -300.0f), bHit) : 0.0f;
			float Target = 0.0f;
			if (bHit)
			{
				// Bottom of the track under this wheel should sit on the ground.
				const float Bottom = NominalWorld.Z - WheelRadius - 6.0f;
				Target = FMath::Clamp(G - Bottom, -14.0f, 18.0f);
			}
			const float Prev = Offsets[w];
			Offsets[w] = DeltaTime > 0.0f ? FMath::FInterpTo(Offsets[w], Target, DeltaTime, 16.0f) : Target;
			MaxJolt = FMath::Max(MaxJolt, FMath::Abs(Offsets[w] - Prev) / FMath::Max(DeltaTime, 0.001f));
			if (Bogies[w])
			{
				Bogies[w]->SetRelativeLocation(FVector(WheelX[w], Y, WheelZ + Offsets[w]));
			}
		}
	}
	BumpCooldown -= DeltaTime;
	if (MaxJolt > 70.0f && BumpCooldown <= 0.0f && Driver.IsValid())
	{
		BumpCooldown = 0.45f;
		if (UMarsAudioManager* Audio = Driver->GetAudioManager())
		{
			Audio->PlayHydraulicSqueak(FMath::Clamp(MaxJolt / 400.0f, 0.15f, 0.45f)); // soft damper knock, not a squeal
		}
	}

	// Tread links: evenly spaced along this frame's belt path (wraps sprocket, idler and every road wheel).
	TArray<FVector2D> Path;
	TArray<float> Cum;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		TArray<TObjectPtr<USceneComponent>>& Links = Side == 0 ? LinksL : LinksR;
		if (Links.Num() == 0)
		{
			continue;
		}
		float Length = 0.0f;
		BuildTrackPath(Side, Path, Cum, Length);
		const float Spacing = Length / Links.Num();
		const float Dist = Side == 0 ? TrackDistL : TrackDistR;
		const float Y = (Side == 0 ? -1.0f : 1.0f) * TrackY;
		int32 Seg = 0;
		for (int32 i = 0; i < Links.Num(); ++i)
		{
			float S = FMath::Fmod(i * Spacing + Dist, Length);
			if (S < 0.0f)
			{
				S += Length;
			}
			// Walk to the segment holding S (closed loop: the last segment returns to point 0).
			Seg = 0;
			while (Seg + 1 < Path.Num() && Cum[Seg + 1] <= S)
			{
				++Seg;
			}
			const FVector2D A = Path[Seg];
			const FVector2D B = Seg + 1 < Path.Num() ? Path[Seg + 1] : Path[0];
			const float SegLen = FMath::Max(FVector2D::Distance(A, B), 0.001f);
			const FVector2D Pt = A + (B - A) * FMath::Clamp((S - Cum[Seg]) / SegLen, 0.0f, 1.0f);
			const FVector2D T = (B - A) / SegLen;
			// Local +X along the direction of travel, local +Z = the outer face of the belt.
			const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(T.Y, T.X));
			if (Links[i])
			{
				Links[i]->SetRelativeLocationAndRotation(FVector(Pt.X, Y, Pt.Y), FRotator(Pitch, 0.0f, 0.0f));
			}
		}
	}

	// Wheels, sprockets and idlers roll with their belts.
	const float WheelDegL = FMath::RadiansToDegrees(TrackDistL / WheelRadius);
	const float WheelDegR = FMath::RadiansToDegrees(TrackDistR / WheelRadius);
	for (USceneComponent* W : WheelsL) { if (W) { W->SetRelativeRotation(FRotator(-WheelDegL, 0, 0)); } }
	for (USceneComponent* W : WheelsR) { if (W) { W->SetRelativeRotation(FRotator(-WheelDegR, 0, 0)); } }
	for (int32 i = 0; i < Sprockets.Num(); ++i)
	{
		if (Sprockets[i])
		{
			const float D = i < 2 ? TrackDistL : TrackDistR;
			Sprockets[i]->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(D / TrackR), 0, 0));
		}
	}
	if (RadarDish)
	{
		RadarDish->AddRelativeRotation(FRotator(0.0f, DeltaTime * (Driver.IsValid() ? 90.0f : 12.0f), 0.0f));
	}

	// Regolith kicked up behind the tracks.
	if (FMath::Abs(Speed) > 200.0f && FMath::FRand() < DeltaTime * (4.0f + FMath::Abs(Speed) / 120.0f))
	{
		const FRotator Heading(0.0f, Yaw, 0.0f);
		const float SideY = FMath::RandBool() ? -TrackY : TrackY;
		const FVector At = GetActorLocation() + Heading.RotateVector(FVector(-FMath::Sign(Speed) * (TrackHalfLen + 40.0f), SideY, -GroundOffset + 10.0f));
		AMarsImpactFX::Spawn(GetWorld(), At, (-Heading.Vector() * FMath::Sign(Speed) + FVector(0, 0, 0.6f)).GetSafeNormal(), EMarsImpactType::ThrusterDust);
	}
}

void AMarsTrackedRover::UpdateTool(float DeltaTime)
{
	ToolStatus.Reset();
	static const bool bAutoTool = FParse::Param(FCommandLine::Get(), TEXT("AutoTool")); // dev capture: hold R
	if (bAutoTool && Driver.IsValid() && GetWorld()->GetTimeSeconds() > 4.0f)
	{
		bToolHeld = true;
	}
	ARoverTaskSite* Site = Driver.IsValid() ? FindToolSite() : nullptr;
	ToolSite = Site;
	bool bWorking = false;
	if (Driver.IsValid() && bToolHeld)
	{
		if (!Site)
		{
			ToolStatus = TEXT("NO MARKED SITE IN REACH (park within 25 m of a survey pad)");
		}
		else if (FMath::Abs(Speed) > 50.0f)
		{
			ToolStatus = TEXT("STOP THE ROVER TO DEPLOY THE ARM");
		}
		else
		{
			bWorking = true;
			const bool bDrillJob = Site->Task == ERoverTask::Drill;
			// A dull bit cuts slower (never stops); every core takes a little more off it.
			ToolProgress += DeltaTime / FMath::Max(Site->GetToolSeconds(), 0.5f) * (bDrillJob ? 1.0f - 0.45f * DrillWear : 1.0f);
			if (bDrillJob && ToolExtend > 0.9f)
			{
				DrillWear = FMath::Min(DrillWear + DeltaTime * 0.006f, 1.0f);
				MotorTempC += DeltaTime * 0.6f;
			}
			ToolStatus = FString::Printf(TEXT("%s  %s  %.0f %%"), *Site->SiteLabel, *Site->GetVerb(), ToolProgress * 100.0f);
			GrindTimer -= DeltaTime;
			if (GrindTimer <= 0.0f)
			{
				GrindTimer = 0.9f;
				// The drill has its own continuous voice (below); the other tools still squeak their hydraulics.
				if (Site->Task != ERoverTask::Drill)
				{
					if (UMarsAudioManager* Audio = Driver->GetAudioManager())
					{
						Audio->PlayHydraulicSqueak(0.7f);
					}
				}
				Driver->AddCameraShake(Site->Task == ERoverTask::Drill ? 0.08f + 0.12f * DrillDepth : 0.15f);
			}
			if (ToolProgress >= 1.0f)
			{
				ToolProgress = 0.0f;
				Site->Complete(this);
			}
		}
	}
	else if (Site)
	{
		ToolStatus = FString::Printf(TEXT("%s IN REACH - HOLD R: %s"), *Site->SiteLabel, *Site->GetVerb());
	}
	if (!bWorking)
	{
		ToolProgress = FMath::Max(ToolProgress - DeltaTime * 0.5f, 0.0f);
	}
	ToolExtend = FMath::FInterpTo(ToolExtend, bWorking ? 1.0f : 0.0f, DeltaTime, 2.2f);
	const bool bDrilling = bWorking && Site && Site->Task == ERoverTask::Drill && ToolExtend > 0.9f;
	DrillDepth = FMath::FInterpTo(DrillDepth, bDrilling ? FMath::Clamp(ToolProgress * 1.15f, 0.0f, 1.0f) : 0.0f, DeltaTime, 1.6f);

	// Continuous drill audio: the motor spins up while the boom lowers over a drill site and spins down as it
	// folds away; the bit only bites (load) once it is down and turning, harder the deeper it goes.
	if (Driver.IsValid())
	{
		const bool bDrillSite = Site && Site->Task == ERoverTask::Drill;
		const float DrillSpinCmd = bDrillSite && bWorking ? FMath::Clamp((ToolExtend - 0.6f) / 0.3f, 0.0f, 1.0f) : 0.0f;
		const float DrillLoadCmd = bDrilling ? FMath::Clamp(0.35f + 0.65f * DrillDepth, 0.0f, 1.0f) : 0.0f;
		if (DrillSpinCmd > 0.0f || DrillDepth > 0.01f)
		{
			if (UMarsAudioManager* Audio = Driver->GetAudioManager())
			{
				Audio->SetDrillAudio(DrillSpinCmd, DrillLoadCmd, bCockpitView);
			}
		}
	}

	// Boom swings from folded upright (beside the windscreen) to lowered over the ground; the mast is
	// counter-rotated so it always hangs plumb, and the carriage / bit only ever move along its rails.
	const float BoomPitch = FMath::Lerp(84.0f, -38.0f, ToolExtend);
	if (DrillBase)
	{
		DrillBase->SetRelativeRotation(FRotator(0.0f, 12.0f * ToolExtend, 0.0f));
	}
	if (DrillBoom)
	{
		DrillBoom->SetRelativeRotation(FRotator(BoomPitch, 0.0f, 0.0f));
	}
	if (DrillMast)
	{
		DrillMast->SetRelativeRotation(FRotator(-BoomPitch, 0.0f, 0.0f));
	}
	if (DrillCarriage)
	{
		DrillCarriage->SetRelativeLocation(FVector(0.0f, 0.0f, FMath::Lerp(-14.0f, -60.0f, DrillDepth)));
	}
	if (DrillSpin)
	{
		BitSpin = FMath::Fmod(BitSpin + DeltaTime * (bDrilling ? 900.0f : 90.0f * ToolExtend), 360.0f);
		DrillSpin->SetRelativeRotation(FRotator(0.0f, BitSpin, 0.0f));
	}
	if (RamPivot && RamRod)
	{
		// Ram from its anchor on the base to a lug 60 cm along the boom (both in base space).
		const FVector Anchor(-26.0f, 0.0f, -6.0f);
		const FVector Lug = FVector(0.0f, 0.0f, 14.0f) + FRotator(BoomPitch, 0.0f, 0.0f).RotateVector(FVector(60.0f, 0.0f, -9.0f));
		const FVector Dir = Lug - Anchor;
		const float Len = FMath::Max(Dir.Size(), 30.0f);
		RamPivot->SetRelativeRotation(FRotationMatrix::MakeFromZ(Dir).Rotator());
		RamRod->SetRelativeLocation(FVector(0.0f, 0.0f, (12.0f + Len) * 0.5f));
		RamRod->SetRelativeScale3D(FVector(0.045f, 0.045f, (Len - 12.0f) / 100.0f));
	}

	// Regolith spoil thrown up around the bit while it bites.
	if (bDrilling && DrillSpin)
	{
		DustTimer -= DeltaTime;
		if (DustTimer <= 0.0f)
		{
			DustTimer = 0.12f;
			const FVector Tip = DrillSpin->GetComponentTransform().TransformPosition(FVector(0.0f, 0.0f, -90.0f));
			bool bHit = false;
			const float G = GroundZ(Tip, bHit);
			const FVector At(Tip.X + FMath::FRandRange(-20.0f, 20.0f), Tip.Y + FMath::FRandRange(-20.0f, 20.0f), bHit ? G + 4.0f : Tip.Z);
			AMarsImpactFX::Spawn(GetWorld(), At, FVector(FMath::FRandRange(-0.4f, 0.4f), FMath::FRandRange(-0.4f, 0.4f), 1.0f).GetSafeNormal(), EMarsImpactType::ThrusterDust);
		}
	}
}

void AMarsTrackedRover::UpdateCockpit(float DeltaTime)
{
	const bool bDriving = Driver.IsValid();

	// Controls follow the inputs.
	YokeRoll = FMath::FInterpTo(YokeRoll, bDriving ? -InTurn * 24.0f : 0.0f, DeltaTime, 8.0f);
	YokePitch = FMath::FInterpTo(YokePitch, bDriving ? -InForward * 7.0f : 0.0f, DeltaTime, 6.0f);
	if (Yoke)
	{
		Yoke->SetRelativeRotation(FRotator(YokePitch, 0.0f, YokeRoll));
	}
	// Lever and toggle are sprung: they throw past the detent and settle, with a clack in the cab.
	{
		const float GearGoal = bHighGear ? 18.0f : -18.0f;
		const float ToggleGoal = bLights ? 28.0f : -28.0f;
		float Remaining = FMath::Min(DeltaTime, 0.1f);
		while (Remaining > KINDA_SMALL_NUMBER)
		{
			const float Step = FMath::Min(Remaining, 1.0f / 120.0f);
			GearVel += ((GearGoal - GearAngle) * 520.0f - GearVel * 26.0f) * Step;
			GearAngle += GearVel * Step;
			ToggleVel += ((ToggleGoal - ToggleAngle) * 1400.0f - ToggleVel * 30.0f) * Step;
			ToggleAngle += ToggleVel * Step;
			Remaining -= Step;
		}
		if (bHighGear != bPrevHighGear)
		{
			bPrevHighGear = bHighGear;
			if (AMarsCharacter* D = Driver.Get())
			{
				D->AddCameraShake(0.12f);
				if (UMarsAudioManager* Audio = D->GetAudioManager())
				{
					Audio->PlayUIBeep(bHighGear ? 0.62f : 0.5f);
					Audio->PlayHydraulicSqueak(0.25f);
				}
				D->ShowNotification(FText::FromString(bHighGear ? TEXT("HIGH GEAR") : TEXT("LOW GEAR")), 1.0f);
			}
		}
	}
	if (GearLever)
	{
		GearLever->SetRelativeRotation(FRotator(GearAngle, 0.0f, 0.0f));
	}
	if (LightToggle)
	{
		LightToggle->SetRelativeRotation(FRotator(ToggleAngle, 0.0f, 0.0f));
	}

	// Console status lamps (0 floodlights, 1 high gear, 2 tool site in reach, 3 docked / charging, 4 battery low,
	// 5 cab O2 low) and the overhead SERVICE annunciators (tread L, tread R, suspension, drill, battery / heat, hull):
	// green when healthy, amber when worn, red and blinking when it needs the bay.
	if (CockpitLamps.Num() >= 12)
	{
		const float Now = GetWorld()->GetTimeSeconds();
		const bool bBlink = FMath::Frac(Now * 2.2f) < 0.5f;
		auto SetLamp = [](UStaticMeshComponent* Lamp, const FLinearColor& Color, float Emissive)
		{
			if (UMaterialInstanceDynamic* MID = Lamp ? Cast<UMaterialInstanceDynamic>(Lamp->GetMaterial(0)) : nullptr)
			{
				MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Emissive);
			}
		};
		const FLinearColor Green(0.2f, 1.0f, 0.35f), Amber(1.0f, 0.55f, 0.08f), Red(1.0f, 0.1f, 0.06f), Off(0.1f, 0.1f, 0.1f);
		SetLamp(CockpitLamps[0], bLights ? Green : Off, bLights ? 3.0f : 0.2f);
		SetLamp(CockpitLamps[1], bHighGear ? Amber : Off, bHighGear ? 3.0f : 0.2f);
		SetLamp(CockpitLamps[2], ToolSite.IsValid() ? FLinearColor(0.2f, 0.6f, 1.0f) : Off, ToolSite.IsValid() ? (bToolHeld && bBlink ? 5.0f : 2.5f) : 0.2f);
		SetLamp(CockpitLamps[3], bDocked ? Green : Off, bDocked ? (bBlink ? 3.5f : 1.5f) : 0.2f);
		SetLamp(CockpitLamps[4], GetBattery01() < 0.15f ? Red : Off, GetBattery01() < 0.15f ? (bBlink ? 6.0f : 0.5f) : 0.2f);
		SetLamp(CockpitLamps[5], GetO2Reserve01() < 0.2f ? Red : Off, GetO2Reserve01() < 0.2f ? (bBlink ? 6.0f : 0.5f) : 0.2f);
		for (int32 s = 0; s < NumSystems; ++s)
		{
			float Worn = GetWear(static_cast<EMarsRoverSystem>(s));
			if (s == static_cast<int32>(EMarsRoverSystem::Battery))
			{
				Worn = FMath::Max(Worn, bThermalDerate ? 0.9f : FMath::Clamp((MotorTempC - 40.0f) / 70.0f, 0.0f, 0.79f));
			}
			const FLinearColor C = Worn < 0.5f ? Green : (Worn < 0.8f ? Amber : Red);
			const float E = Worn < 0.5f ? 1.2f : (Worn < 0.8f ? 3.0f : (bBlink ? 6.0f : 0.6f));
			SetLamp(CockpitLamps[6 + s], C, E);
		}
	}
	// Gauges: speed, battery, cabin O2 reserve, motor load (-120 .. +120 degrees of sweep).
	const float Values[4] = { FMath::Clamp(GetSpeedKmh() / 45.0f, 0.0f, 1.0f), GetBattery01(), GetO2Reserve01(), MotorLoad };
	for (int32 g = 0; g < GaugeNeedles.Num() && g < 4; ++g)
	{
		if (GaugeNeedles[g])
		{
			const float Jitter = g == 3 && bDriving ? FMath::Sin(GetWorld()->GetTimeSeconds() * 23.0f) * 2.0f : 0.0f;
			GaugeNeedles[g]->SetRelativeRotation(FRotator(30.0f, 180.0f, 120.0f - 240.0f * Values[g] - Jitter)); // clockwise as the value rises
		}
	}

	// The driver in the seat: visible from outside; in the cab view you are inside the helmet, so only
	// your arms, gloves and legs show.
	const bool bShowUpper = bDriving && !bCockpitView;
	for (USceneComponent* C : DriverAll)
	{
		if (C && C->IsVisible() != bDriving)
		{
			C->SetVisibility(bDriving, true);
		}
	}
	if (bDriving && bFigureShownInCab != bShowUpper)
	{
		for (USceneComponent* C : DriverUpperBody)
		{
			if (C)
			{
				C->SetVisibility(bShowUpper);
			}
		}
		bFigureShownInCab = bShowUpper;
	}
	else if (!bDriving)
	{
		bFigureShownInCab = true;
	}
	if (bDriving && Yoke && ArmBones.Num() == 4)
	{
		const FTransform YokeXf(FRotator(YokePitch, 0.0f, YokeRoll), YokePos);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const float SY = Side == 0 ? -1.0f : 1.0f;
			const FVector Shoulder = SeatTop + FVector(-2.0f, SY * 22.0f, 56.0f);
			const FVector Hand = YokeXf.TransformPosition(FVector(-5.0f, SY * 14.0f, 11.0f));
			const FVector Elbow = SolveElbow(Shoulder, Hand, FVector(-0.2f, SY * 0.6f, -1.0f));
			PlaceBone(ArmBones[Side * 2], Shoulder, Elbow, UpperArmLen);
			PlaceBone(ArmBones[Side * 2 + 1], Elbow, Hand, ForeArmLen);
		}
	}

	// Rear hatch swings open while you work at it, then closes. Canisters show what is aboard.
	HatchHold = FMath::Max(HatchHold - DeltaTime, 0.0f);
	HatchOpen = FMath::FInterpTo(HatchOpen, HatchHold > 0.0f ? 1.0f : 0.0f, DeltaTime, 3.0f);
	if (RearHatch)
	{
		RearHatch->SetRelativeRotation(FRotator(-80.0f * HatchOpen, 0.0f, 0.0f));
	}
	int32 Shown = 0;
	for (const FMarsInventorySlot& Slot : Cargo)
	{
		for (int32 n = 0; n < Slot.Count && Shown < CargoCanisters.Num(); ++n)
		{
			if (UStaticMeshComponent* Can = CargoCanisters[Shown])
			{
				if (!Can->IsVisible())
				{
					Can->SetVisibility(true);
				}
				if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Can->GetMaterial(0)))
				{
					MID->SetVectorParameterValue(TEXT("BaseColor"), Slot.ItemType == EMarsItemType::IceCoreSample ? FLinearColor(0.75f, 0.88f, 0.98f)
						: Slot.ItemType == EMarsItemType::DeepCoreSample ? FLinearColor(0.45f, 0.24f, 0.14f) : FLinearColor(0.5f, 0.5f, 0.52f));
				}
			}
			++Shown;
		}
	}
	for (int32 i = Shown; i < CargoCanisters.Num(); ++i)
	{
		if (CargoCanisters[i] && CargoCanisters[i]->IsVisible())
		{
			CargoCanisters[i]->SetVisibility(false);
		}
	}
}

void AMarsTrackedRover::UpdateSystems(float DeltaTime)
{
	const UMarsSolarStormManager* Storm = UMarsSolarStormManager::Get(this);
	const float StormDrain = Storm && Storm->IsActive() ? 2.5f : 1.0f;
	if (bDocked)
	{
		BatteryWh = FMath::Min(BatteryWh + 90.0f * DeltaTime, FMath::Max(GetEffectiveCapacityWh(), BatteryWh));
		O2ReserveLiters = FMath::Min(O2ReserveLiters + 25.0f * DeltaTime, O2ReserveCapacity);
	}
	else if (Driver.IsValid() || FMath::Abs(Speed) > 1.0f)
	{
		const float Draw = 1.0f + 9.0f * MotorLoad + (bLights ? 0.5f : 0.0f) + 0.6f; // motors + lights + cab HVAC
		BatteryWh = FMath::Max(BatteryWh - Draw * DeltaTime * StormDrain, 0.0f);
	}

	const bool bLightsOn = bLights && Driver.IsValid();
	HeadlightL->SetVisibility(bLightsOn);
	HeadlightR->SetVisibility(bLightsOn);
	CabLight->SetVisibility(Driver.IsValid());
	const bool bBraking = FMath::Abs(TrackL + TrackR) < FMath::Abs(Speed) / FMath::Max(MaxSpeedCmS, 1.0f) * 1.6f && FMath::Abs(Speed) > 50.0f;
	for (UStaticMeshComponent* T : TailLights)
	{
		if (UMaterialInstanceDynamic* MID = T ? Cast<UMaterialInstanceDynamic>(T->GetMaterial(0)) : nullptr)
		{
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(1.0f, 0.05f, 0.03f) * (bBraking ? 16.0f : (Driver.IsValid() ? 4.0f : 0.5f)));
		}
	}

	// Pressurised cab: top up the driver's suit O2 and suit battery.
	if (AMarsCharacter* D = Driver.Get())
	{
		if (UEVASuitComponent* Suit = D->GetSuit())
		{
			if (O2ReserveLiters > 0.0f)
			{
				O2ReserveLiters -= Suit->RefillO2(FMath::Min(15.0f * DeltaTime, O2ReserveLiters));
			}
			if (BatteryWh > 300.0f && Suit->BatteryWh < Suit->BatteryCapacityWh)
			{
				const float Wh = FMath::Min(8.0f * DeltaTime, Suit->BatteryCapacityWh - Suit->BatteryWh);
				Suit->BatteryWh += Wh;
				BatteryWh -= Wh;
			}
		}
		WarnCooldown -= DeltaTime;
		if (WarnCooldown <= 0.0f && GetBattery01() < 0.15f && !bDocked)
		{
			WarnCooldown = 25.0f;
			D->ShowNotification(FText::FromString(GetBattery01() <= 0.0f ? TEXT("ROVER BATTERY FLAT - DRIVE MOTORS OFFLINE. WALK BACK OR WAIT FOR DAYLIGHT CHARGE") : TEXT("ROVER BATTERY LOW - HEAD BACK TO THE VEHICLE BAY")), 3.5f);
		}
		// Thin solar film trickle-charges in daylight even when the battery is flat (never a hard soft-lock).
		BatteryWh = FMath::Min(BatteryWh + 1.2f * DeltaTime, FMath::Max(GetEffectiveCapacityWh(), BatteryWh));
	}
}

void AMarsTrackedRover::UpdateCamera(float DeltaTime)
{
	const bool bDriving = Driver.IsValid() && GetController() != nullptr;
	if (bDriving)
	{
		const bool bMouse = !FMath::IsNearlyZero(InYaw) || !FMath::IsNearlyZero(InLook);
		if (bCockpitView)
		{
			CabYaw = FMath::Clamp(CabYaw + InYaw * 1.1f, -125.0f, 125.0f);
			CabPitch = FMath::Clamp(CabPitch - InLook * 1.0f, -55.0f, 40.0f);
		}
		else
		{
			CameraYawOffset = FRotator::NormalizeAxis(CameraYawOffset + InYaw * 1.2f);
			CameraPitch = FMath::Clamp(CameraPitch - InLook * 1.0f, -70.0f, 30.0f);
		}
		static const bool bAutoLook = FParse::Param(FCommandLine::Get(), TEXT("AutoLookAround"));
		if (bAutoLook)
		{
			CameraYawOffset = FRotator::NormalizeAxis(CameraYawOffset + 30.0f * DeltaTime);
			CameraPitch = -14.0f;
		}
		LookIdle = bMouse ? 0.0f : LookIdle + DeltaTime;
		if (!bAutoLook && LookIdle > 2.5f && FMath::Abs(Speed) > 150.0f)
		{
			CameraYawOffset = FMath::FInterpTo(CameraYawOffset, Speed < 0.0f ? 180.0f : 0.0f, DeltaTime, 1.0f);
		}
	}
	InYaw = 0.0f;
	InLook = 0.0f;
	Boom->SetWorldRotation(FRotator(CameraPitch, Yaw + CameraYawOffset, 0.0f));
	CabCamera->SetRelativeRotation(FRotator(CabPitch, CabYaw, 0.0f));
}

void AMarsTrackedRover::UpdateAudio(float DeltaTime)
{
	AMarsCharacter* D = Driver.Get();
	UMarsAudioManager* Audio = D ? D->GetAudioManager() : nullptr;
	if (!Audio)
	{
		return;
	}
	const float MaxV = bHighGear ? HighGearSpeedCmS : MaxSpeedCmS;
	const float BeltSpeed = FMath::Max(FMath::Abs(TrackL), FMath::Abs(TrackR)) * MaxV;     // cm/s of tread
	const float LinkPitch = LoopLength() / LinksPerSide;
	const float Clanks = FMath::Min(BeltSpeed / LinkPitch, 16.0f);
	const float Rpm = FMath::Clamp(0.12f + MotorLoad * 0.88f, 0.0f, 1.0f) * (BatteryWh > 0.0f ? 1.0f : 0.0f);
	Audio->SetVehicleAudio(BatteryWh > 0.0f ? 0.55f : 0.0f, Rpm, Clanks, bCockpitView);
}

// ----------------------------------------------------------------------------
// Maintenance
// ----------------------------------------------------------------------------

float AMarsTrackedRover::GetWear(EMarsRoverSystem System) const
{
	switch (System)
	{
	case EMarsRoverSystem::TreadL:     return TreadWearL;
	case EMarsRoverSystem::TreadR:     return TreadWearR;
	case EMarsRoverSystem::Suspension: return SuspensionWear;
	case EMarsRoverSystem::Drill:      return DrillWear;
	case EMarsRoverSystem::Battery:    return BatteryWear;
	case EMarsRoverSystem::Hull:       return HullDamage;
	default:                           return 0.0f;
	}
}

void AMarsTrackedRover::SetWear(EMarsRoverSystem System, float Wear01)
{
	const float V = FMath::Clamp(Wear01, 0.0f, 1.0f);
	switch (System)
	{
	case EMarsRoverSystem::TreadL:     TreadWearL = V; break;
	case EMarsRoverSystem::TreadR:     TreadWearR = V; break;
	case EMarsRoverSystem::Suspension: SuspensionWear = V; break;
	case EMarsRoverSystem::Drill:      DrillWear = V; break;
	case EMarsRoverSystem::Battery:    BatteryWear = V; break;
	case EMarsRoverSystem::Hull:       HullDamage = V; break;
	default: break;
	}
	const int32 Index = static_cast<int32>(System);
	if (Index >= 0 && Index < NumSystems && V < 0.4f)
	{
		WearAnnounced[Index] = 0.0f;
	}
}

float AMarsTrackedRover::Service(EMarsRoverSystem System, float Amount)
{
	SetWear(System, GetWear(System) - FMath::Max(Amount, 0.0f));
	return GetWear(System);
}

FString AMarsTrackedRover::SystemName(EMarsRoverSystem System)
{
	switch (System)
	{
	case EMarsRoverSystem::TreadL:     return TEXT("LEFT TRACK");
	case EMarsRoverSystem::TreadR:     return TEXT("RIGHT TRACK");
	case EMarsRoverSystem::Suspension: return TEXT("SUSPENSION");
	case EMarsRoverSystem::Drill:      return TEXT("DRILL ASSEMBLY");
	case EMarsRoverSystem::Battery:    return TEXT("BATTERY / THERMAL");
	case EMarsRoverSystem::Hull:       return TEXT("HULL / ARMOUR");
	default:                           return TEXT("?");
	}
}

float AMarsTrackedRover::GetReadiness01() const
{
	float Worst = 0.0f, Sum = 0.0f;
	for (int32 s = 0; s < NumSystems; ++s)
	{
		const float W = GetWear(static_cast<EMarsRoverSystem>(s));
		Worst = FMath::Max(Worst, W);
		Sum += W;
	}
	const float Health = 1.0f - (0.55f * Worst + 0.45f * Sum / NumSystems);
	return FMath::Clamp(Health * (0.7f + 0.3f * GetBattery01()) * (bThermalDerate ? 0.85f : 1.0f), 0.0f, 1.0f);
}

TArray<float> AMarsTrackedRover::GetWearArray() const
{
	TArray<float> Out;
	for (int32 s = 0; s < NumSystems; ++s)
	{
		Out.Add(GetWear(static_cast<EMarsRoverSystem>(s)));
	}
	return Out;
}

void AMarsTrackedRover::SetWearArray(const TArray<float>& In)
{
	for (int32 s = 0; s < NumSystems && s < In.Num(); ++s)
	{
		SetWear(static_cast<EMarsRoverSystem>(s), In[s]);
		WearAnnounced[s] = In[s] >= 0.8f ? 0.8f : (In[s] >= 0.5f ? 0.5f : 0.0f);
	}
}

void AMarsTrackedRover::AddDamage(EMarsRoverSystem System, float Amount, const TCHAR* Why)
{
	SetWear(System, GetWear(System) + Amount);
	if (Why && Amount >= 0.03f && RoverAriaCooldown <= 0.0f && Driver.IsValid())
	{
		if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
		{
			static const TCHAR* Lines[] =
			{
				TEXT("Ow. That one's going in the hull report."),
				TEXT("Careful! That rock didn't move. We did."),
				TEXT("I felt that in my sensors. Easy on her, she's the only ride home."),
				TEXT("Armour took that one. It won't take many more like it.")
			};
			Aria->SayScripted(Lines[FMath::RandRange(0, UE_ARRAY_COUNT(Lines) - 1)]);
			RoverAriaCooldown = 25.0f;
		}
	}
}

void AMarsTrackedRover::UpdateWear(float DeltaTime)
{
	RoverAriaCooldown = FMath::Max(RoverAriaCooldown - DeltaTime, 0.0f);
	LeakWarnCooldown = FMath::Max(LeakWarnCooldown - DeltaTime, 0.0f);
	const bool bDriving = Driver.IsValid();
	const UMarsEnvironmentSubsystem* Env = GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>();

	// Treads and suspension: distance, roughness, gear; pivot turns scrub the belts.
	const float Moved = FMath::Abs(Speed) * DeltaTime;
	if (Moved > 0.0f)
	{
		const float Km = Moved / 100000.0f;
		const float Rough = 1.0f + (FMath::Abs(BodyPitch) + FMath::Abs(BodyRoll)) / 22.0f;
		const float Gear = bHighGear ? 1.3f : 1.0f;
		TreadWearL = FMath::Min(TreadWearL + Km * 0.028f * Rough * Gear * (0.6f + 0.4f * FMath::Abs(TrackL)), 1.0f);
		TreadWearR = FMath::Min(TreadWearR + Km * 0.028f * Rough * Gear * (0.6f + 0.4f * FMath::Abs(TrackR)), 1.0f);
		SuspensionWear = FMath::Min(SuspensionWear + Km * 0.02f * Rough, 1.0f);
	}
	if (bDriving)
	{
		const float Scrub = FMath::Abs(TrackL - TrackR) * DeltaTime * 0.0004f;
		TreadWearL = FMath::Min(TreadWearL + Scrub, 1.0f);
		TreadWearR = FMath::Min(TreadWearR + Scrub, 1.0f);
		// Dust storms sandblast the armour while you drive in them.
		const float StormNow = Env ? Env->GetStormIntensity() : 0.0f;
		if (StormNow > 0.4f)
		{
			HullDamage = FMath::Min(HullDamage + DeltaTime * 0.00015f * StormNow, 1.0f);
		}
	}

	// Motor / battery heat: load in, radiator out. Worn running gear makes the motors work harder.
	const float Ambient = Env ? FMath::Clamp(Env->GetAmbientTemperatureC(), -90.0f, 0.0f) : -40.0f;
	const float Friction = 1.0f + 0.5f * SuspensionWear + 0.3f * (TreadWearL + TreadWearR) * 0.5f + 0.4f * BatteryWear;
	const float HeatTarget = (bDocked ? -10.0f : Ambient * 0.5f) + (bDriving ? 150.0f * MotorLoad * (bHighGear ? 1.15f : 1.0f) * Friction : 0.0f);
	const float HeatRate = HeatTarget > MotorTempC ? 0.035f : (bDocked ? 0.06f : 0.02f);
	MotorTempC += (HeatTarget - MotorTempC) * FMath::Min(HeatRate * DeltaTime, 1.0f);
	if (!bThermalDerate && MotorTempC > 95.0f)
	{
		bThermalDerate = true;
		if (bDriving)
		{
			Driver->ShowNotification(FText::FromString(TEXT("MOTOR OVER TEMPERATURE - DRIVES DERATED")), 3.0f);
			if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
			{
				Aria->SayHint(TEXT("Motors are overheating. I'm derating the drives until they cool. Ease off, or stop for a minute and let her breathe."));
			}
		}
	}
	else if (bThermalDerate && MotorTempC < 80.0f)
	{
		bThermalDerate = false;
		if (bDriving)
		{
			Driver->ShowNotification(FText::FromString(TEXT("MOTOR TEMPERATURE NOMINAL - FULL POWER")), 2.0f);
		}
	}

	// Battery ageing: deep discharge and heat.
	if (bDriving && GetBattery01() < 0.12f)
	{
		BatteryWear = FMath::Min(BatteryWear + DeltaTime * 0.00025f, 1.0f);
	}
	if (MotorTempC > 90.0f)
	{
		BatteryWear = FMath::Min(BatteryWear + DeltaTime * 0.0002f, 1.0f);
	}

	// Cab seals weep once the armour is badly hurt: the O2 reserve bleeds (slowly; your suit has its own).
	if (HullDamage > 0.35f && !bDocked)
	{
		const float Leak = FMath::Pow(HullDamage - 0.35f, 1.5f) * 6.0f;
		O2ReserveLiters = FMath::Max(O2ReserveLiters - Leak * DeltaTime, 0.0f);
		if (bDriving && LeakWarnCooldown <= 0.0f && HullDamage > 0.5f)
		{
			LeakWarnCooldown = 45.0f;
			Driver->ShowNotification(FText::FromString(FString::Printf(TEXT("CAB SEAL LEAK - O2 RESERVE DRAINING (HULL %d %%)"), FMath::RoundToInt((1.0f - HullDamage) * 100.0f))), 3.0f);
		}
	}

	// A.R.I.A. calls out a subsystem crossing 50 % and 80 % wear.
	for (int32 s = 0; s < NumSystems; ++s)
	{
		const EMarsRoverSystem Sys = static_cast<EMarsRoverSystem>(s);
		const float W = GetWear(Sys);
		const float Threshold = W >= 0.8f ? 0.8f : (W >= 0.5f ? 0.5f : 0.0f);
		if (Threshold <= WearAnnounced[s])
		{
			continue;
		}
		WearAnnounced[s] = Threshold;
		if (!bDriving)
		{
			continue;
		}
		const bool bBad = Threshold >= 0.8f;
		Driver->ShowNotification(FText::FromString(FString::Printf(TEXT("RV-1 SERVICE: %s %d %% WORN"), *SystemName(Sys), FMath::RoundToInt(W * 100.0f))), 3.0f);
		const TCHAR* Line = nullptr;
		switch (Sys)
		{
		case EMarsRoverSystem::TreadL:
			Line = bBad ? TEXT("That left track is nearly bald. We're losing grip and speed. Bay service, soon, please.") : TEXT("Left track's getting chewed up. She'll start pulling to that side. Get it looked at on the bay.");
			break;
		case EMarsRoverSystem::TreadR:
			Line = bBad ? TEXT("Right track's almost gone. She drags right and she's slow. Bay. Soon.") : TEXT("Right track's wearing. Feel that pull to the right? That's why. The bay can re-tension it.");
			break;
		case EMarsRoverSystem::Suspension:
			Line = bBad ? TEXT("Suspension's shot. Every rock goes straight into your spine, and the motors run hotter carrying it.") : TEXT("The dampers are going soft. You'll feel her wallow over the rocks.");
			break;
		case EMarsRoverSystem::Drill:
			Line = bBad ? TEXT("That drill bit is nearly finished. It'll still cut, slowly. The bay has spare bits.") : TEXT("Drill bit's dulling. Cores will take longer from here.");
			break;
		case EMarsRoverSystem::Battery:
			Line = bBad ? TEXT("Battery's lost a lot of capacity. Plan shorter trips until we recondition it.") : TEXT("Battery's lost some capacity. Deep discharges and heat do that. We can recondition it at the bay.");
			break;
		case EMarsRoverSystem::Hull:
			Line = bBad ? TEXT("Cab seals are weeping. We're losing O2 reserve, and the armour isn't stopping much radiation. Bay. Now-ish.") : TEXT("Hull plating's taken a beating. The cab's letting a little more radiation through.");
			break;
		}
		if (Line)
		{
			if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
			{
				Aria->SayScripted(Line);
				RoverAriaCooldown = 20.0f;
			}
		}
	}
}
