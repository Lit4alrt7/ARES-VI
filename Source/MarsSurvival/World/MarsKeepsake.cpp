#include "World/MarsKeepsake.h"

#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Core/MarsNarrativeDirector.h"
#include "Player/MarsCharacter.h"
#include "Player/PlayerBiometricsComponent.h"
#include "Props/MarsPropBuilder.h"
#include "Components/BoxComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"

namespace
{
	const FLinearColor KeepsakePaper(0.93f, 0.92f, 0.88f);
	const FLinearColor KeepsakeSteel(0.42f, 0.43f, 0.45f);
	const FLinearColor KeepsakeInk(0.12f, 0.16f, 0.36f);
}

AMarsKeepsake::AMarsKeepsake()
{
	PrimaryActorTick.bCanEverTick = false;
	Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("Collision"));
	Collision->SetBoxExtent(FVector(20.0f, 20.0f, 20.0f));
	Collision->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SetRootComponent(Collision);
}

void AMarsKeepsake::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	USceneComponent* R = GetRootComponent();
	switch (Kind)
	{
	case EMarsKeepsake::MotherLetter:  BuildLetter(R); break;
	case EMarsKeepsake::NieceDrawing:  BuildDrawing(R); break;
	case EMarsKeepsake::ConsentForm:   BuildConsentForm(R); break;
	}
}

UTextRenderComponent* AMarsKeepsake::AddLabel(USceneComponent* R, const FString& Text, const FVector& At, float WorldSize, const FColor& Color)
{
	UTextRenderComponent* T = NewObject<UTextRenderComponent>(this, NAME_None, RF_Transactional);
	T->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	T->SetupAttachment(R);
	T->SetRelativeLocation(At);
	T->SetHorizontalAlignment(EHTA_Center);
	T->SetVerticalAlignment(EVRTA_TextCenter);
	T->SetWorldSize(WorldSize);
	T->SetTextRenderColor(Color);
	T->SetText(FText::FromString(Text));
	T->SetCastShadow(false);
	T->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	T->RegisterComponent();
	return T;
}

void AMarsKeepsake::BuildLetter(USceneComponent* R)
{
	// A crew footlocker at the head of the bunk, and on its lid an airmail envelope with the letter unfolded on top:
	// blue ink lines, a fold crease. Origin on the floor, latch facing +X.
	using S = EMarsPropShape;
	Collision->SetBoxExtent(FVector(30.0f, 22.0f, 23.0f));
	const FVector Base(0.0f, 0.0f, -23.0f);
	const FLinearColor Olive(0.24f, 0.27f, 0.2f);
	AMarsPropBuilder::AddPart(R, S::Box, Base + FVector(0, 0, 20), FVector(56, 40, 40), FRotator::ZeroRotator, Olive);
	AMarsPropBuilder::AddPart(R, S::Box, Base + FVector(0, 0, 41), FVector(58, 42, 3), FRotator::ZeroRotator, FLinearColor(0.2f, 0.22f, 0.17f));
	AMarsPropBuilder::AddPart(R, S::Box, Base + FVector(0, 0, 10), FVector(56.6f, 40.6f, 1.5f), FRotator::ZeroRotator, FLinearColor(0.07f, 0.07f, 0.08f));
	AMarsPropBuilder::AddPart(R, S::Box, Base + FVector(29.2f, 0, 33), FVector(1, 8, 5), FRotator::ZeroRotator, KeepsakeSteel);
	AddLabel(R, TEXT("D. MILLER"), Base + FVector(28.6f, 0, 22), 4.0f, FColor(200, 200, 185));

	const FRotator EnvRot(0.0f, -8.0f, 0.0f);
	AMarsPropBuilder::AddPart(R, S::Box, Base + FVector(-6, 4, 42.8f), FVector(22, 13, 0.4f), EnvRot, FLinearColor(0.78f, 0.83f, 0.9f));
	AMarsPropBuilder::AddPart(R, S::Box, Base + FVector(-6, 4, 43.05f) + EnvRot.RotateVector(FVector(0, 5.8f, 0)), FVector(22, 0.8f, 0.1f), EnvRot, FLinearColor(0.75f, 0.12f, 0.12f));
	const FRotator PageRot(0.0f, 14.0f, 0.0f);
	const FVector Page = Base + FVector(3, -3, 43.25f);
	AMarsPropBuilder::AddPart(R, S::Box, Page, FVector(21, 15, 0.4f), PageRot, KeepsakePaper);
	AMarsPropBuilder::AddPart(R, S::Box, Page + FVector(0, 0, 0.22f), FVector(0.3f, 15, 0.05f), PageRot, FLinearColor(0.78f, 0.77f, 0.72f));
	for (int32 i = 0; i < 7; ++i)
	{
		const float Len = i == 6 ? 5.0f : (i == 0 ? 7.0f : 11.0f);
		const FVector Off = PageRot.RotateVector(FVector(7.5f - i * 2.4f, (11.0f - Len) * -0.5f + 0.5f, 0.0f));
		AMarsPropBuilder::AddPart(R, S::Box, Page + Off + FVector(0, 0, 0.26f), FVector(0.35f, Len, 0.06f), PageRot, KeepsakeInk);
	}
}

void AMarsKeepsake::BuildDrawing(USceneComponent* R)
{
	// A crayon drawing printed from Ruth's mail, taped to the wall: red Mars with a stick man in a fishbowl helmet,
	// a rocket that is mostly flames, a blue dot with three tiny people waving. Origin at the sheet centre, faces +X.
	using S = EMarsPropShape;
	Collision->SetBoxExtent(FVector(1.5f, 15.0f, 11.5f));
	const FRotator Face(90.0f, 0.0f, 0.0f);   // discs (cylinders) lie flat on the sheet
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0.15f, 0, 0), FVector(0.3f, 28, 21), FRotator::ZeroRotator, FLinearColor(0.95f, 0.95f, 0.93f));
	for (int32 k = 0; k < 4; ++k)
	{
		const float Sy = (k & 1) ? 1.0f : -1.0f;
		const float Sz = (k & 2) ? 1.0f : -1.0f;
		AMarsPropBuilder::AddPart(R, S::Box, FVector(0.36f, Sy * 13.0f, Sz * 9.6f), FVector(0.1f, 5.0f, 2.0f), FRotator(0, 0, Sy * Sz * 30.0f), FLinearColor(0.86f, 0.82f, 0.68f));
	}
	const FLinearColor Crayon(0.1f, 0.1f, 0.12f);
	AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0.4f, 3, -4), FVector(11, 11, 0.2f), Face, FLinearColor(0.86f, 0.27f, 0.1f));          // Mars
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0.5f, 3, 3.2f), FVector(0.1f, 0.5f, 3.4f), FRotator::ZeroRotator, Crayon);                  // body
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0.5f, 3, 3.8f), FVector(0.1f, 3.4f, 0.45f), FRotator(0, 0, 12), Crayon);                    // arms (one waving)
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0.5f, 2.3f, 1.2f), FVector(0.1f, 0.45f, 1.8f), FRotator(0, 0, 25), Crayon);                 // legs
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0.5f, 3.7f, 1.2f), FVector(0.1f, 0.45f, 1.8f), FRotator(0, 0, -25), Crayon);
	AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0.45f, 3, 5.9f), FVector(3.0f, 3.0f, 0.2f), Face, FLinearColor(0.55f, 0.78f, 0.96f));   // fishbowl helmet
	AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0.4f, -10, 5.5f), FVector(3.6f, 3.6f, 0.2f), Face, FLinearColor(0.15f, 0.35f, 0.9f));  // Earth
	const float People[3][2] = { { -7.2f, 2.2f }, { -6.2f, 2.0f }, { -5.4f, 1.2f } };
	for (const auto& P : People)
	{
		AMarsPropBuilder::AddPart(R, S::Box, FVector(0.5f, P[0], 5.3f + P[1] * 0.5f), FVector(0.1f, 0.35f, P[1]), FRotator::ZeroRotator, FLinearColor(0.15f, 0.5f, 0.2f));
	}
	AMarsPropBuilder::AddPart(R, S::Cone, FVector(0.5f, 10.5f, 2.5f), FVector(0.2f, 2.6f, 5.0f), FRotator::ZeroRotator, FLinearColor(0.6f, 0.62f, 0.66f));   // rocket
	AMarsPropBuilder::AddPart(R, S::Cone, FVector(0.5f, 10.5f, -1.8f), FVector(0.2f, 2.6f, 4.0f), FRotator(180, 0, 0), FLinearColor(1.0f, 0.55f, 0.1f)); // flames
	AddLabel(R, TEXT("UNCLE DAVEY ON MARS"), FVector(0.6f, 0, 8.4f), 2.1f, FColor(140, 60, 190));
	AddLabel(R, TEXT("WE WAVE EVERY NITE"), FVector(0.6f, 1.5f, -8.6f), 1.5f, FColor(30, 130, 60));
}

void AMarsKeepsake::BuildConsentForm(USceneComponent* R)
{
	// A clipboard on a hook by the medical database: the form he signed at the pre-flight medical. Faces +X; it hangs
	// 14 cm proud of the wall (clear of the Med-Bay's padded cladding) on a steel bracket that reaches back to it.
	using S = EMarsPropShape;
	Collision->SetBoxExtent(FVector(2.0f, 13.0f, 18.0f));
	AMarsPropBuilder::AddPart(R, S::Box, FVector(-6.5f, 0, 17.8f), FVector(13.0f, 1.4f, 1.4f), FRotator::ZeroRotator, KeepsakeSteel);
	AMarsPropBuilder::AddPart(R, S::Box, FVector(0.5f, 0, 0), FVector(1, 24, 33), FRotator::ZeroRotator, FLinearColor(0.4f, 0.28f, 0.16f));
	AMarsPropBuilder::AddPart(R, S::Box, FVector(1.15f, 0, -1.5f), FVector(0.3f, 21, 28), FRotator::ZeroRotator, KeepsakePaper);
	AMarsPropBuilder::AddPart(R, S::Box, FVector(1.6f, 0, 14.6f), FVector(1.2f, 9, 3), FRotator::ZeroRotator, KeepsakeSteel);
	AMarsPropBuilder::AddPart(R, S::Cylinder, FVector(0.3f, 0, 17.8f), FVector(1.0f, 1.0f, 2.0f), FRotator::ZeroRotator, KeepsakeSteel);
	AddLabel(R, TEXT("MD-7B  CONSENT"), FVector(1.4f, 0, 10.6f), 1.6f, FColor(170, 30, 30));
	for (int32 i = 0; i < 10; ++i)
	{
		const bool bShort = i % 3 == 2;
		AMarsPropBuilder::AddPart(R, S::Box, FVector(1.33f, bShort ? -2.0f : 0.0f, 7.5f - i * 1.7f), FVector(0.05f, bShort ? 14.0f : 18.0f, 0.35f), FRotator::ZeroRotator, FLinearColor(0.35f, 0.35f, 0.38f));
	}
	for (int32 k = 0; k < 5; ++k)
	{
		AMarsPropBuilder::AddPart(R, S::Box, FVector(1.34f, -5.0f + k * 1.5f, -11.0f + (k % 2) * 0.6f), FVector(0.05f, 1.8f, 0.25f), FRotator(0, 0, k % 2 ? 25.0f : -25.0f), KeepsakeInk);
	}
	AMarsPropBuilder::AddPart(R, S::Box, FVector(1.34f, 8.0f, -6.5f), FVector(0.05f, 3.4f, 0.25f), FRotator(0, 0, 8.0f), FLinearColor(0.3f, 0.3f, 0.3f));
}

FString AMarsKeepsake::GetTitle(EMarsKeepsake InKind)
{
	switch (InKind)
	{
	case EMarsKeepsake::MotherLetter: return TEXT("Mom's letter");
	case EMarsKeepsake::NieceDrawing: return TEXT("June's drawing");
	case EMarsKeepsake::ConsentForm:  return TEXT("Form MD-7B (biological monitoring consent)");
	}
	return FString();
}

FName AMarsKeepsake::GetEvent(EMarsKeepsake InKind)
{
	switch (InKind)
	{
	case EMarsKeepsake::MotherLetter: return TEXT("Read_MotherLetter");
	case EMarsKeepsake::NieceDrawing: return TEXT("Read_NieceDrawing");
	case EMarsKeepsake::ConsentForm:  return TEXT("Read_ConsentForm");
	}
	return NAME_None;
}

FString AMarsKeepsake::GetText(EMarsKeepsake InKind)
{
	switch (InKind)
	{
	case EMarsKeepsake::MotherLetter:
		return TEXT(
			"HANDWRITTEN LETTER  //  BLUE INK, FOLDED IN FOUR\n"
			"\n"
			"Davey,\n"
			"Ruth says the uplink charges by the byte, so I wrote\n"
			"this on paper and asked the crew to tuck it into your\n"
			"kit. That is cheating and I don't care.\n"
			"\n"
			"Eat the real food first. Sleep when it's dark, even\n"
			"when it's always dark. Write to Ines, she worries.\n"
			"\n"
			"Your father used to say a greenhouse is a promise you\n"
			"keep every morning. You kept his. Keep this one too.\n"
			"\n"
			"I'll look after your lemon tree. You look after you.\n"
			"\n"
			"All my love,\n"
			"Mom");
	case EMarsKeepsake::NieceDrawing:
		return TEXT(
			"CRAYON DRAWING  //  PRINTED FROM RUTH'S MAIL, TAPED UP\n"
			"\n"
			"A red ball with a stick man standing on it, in a\n"
			"round fishbowl helmet. A rocket, mostly flames.\n"
			"In the top corner a small blue dot, and three stick\n"
			"people waving. One of them is very small.\n"
			"\n"
			"Across the top, the letters shrinking as they run\n"
			"out of room:\n"
			"   UNCLE DAVEY ON MARS. WE WAVE EVERY NITE.\n"
			"   CAN YOU SEE US\n"
			"\n"
			"Under it, the mail footer: \"June insisted I send\n"
			"this. Theo did the rocket. - R.\"");
	case EMarsKeepsake::ConsentForm:
		return TEXT(
			"MARS DIRECTORATE  //  ARES PROGRAMME MEDICAL OFFICE\n"
			"FORM MD-7B    BIOLOGICAL MONITORING CONSENT\n"
			"\n"
			"I, DAVID MILLER, consent to weekly venous blood\n"
			"draws (20 ml) and to tissue and marrow sampling as\n"
			"directed by the Directorate medical office.\n"
			"Purpose: CREW HEALTH BASELINE.\n"
			"\n"
			"Samples and derived data may be shared with\n"
			"programme partners, including Study ES-4\n"
			"(LONG-TERM ENVIRONMENTAL EXPOSURE).\n"
			"\n"
			"Signed:  D. Miller            Pre-flight medical\n"
			"\n"
			"In the margin, in your own pencil: \"ask what ES-4 is\"\n"
			"Nobody ever answered.");
	}
	return FString();
}

void AMarsKeepsake::Interact_Implementation(AMarsCharacter* C)
{
	if (!C)
	{
		return;
	}
	UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	const FName Event = GetEvent(Kind);
	const bool bFirst = !Story || !Story->HasFired(Event);
	C->ShowPanel(GetText(Kind), 20.0f);
	if (UMarsAudioManager* Audio = C->GetAudioManager())
	{
		Audio->PlayPaper();
	}

	// Home steadies him: a breath, the panic easing. Not a pill you can spam - once every couple of minutes.
	const float Now = GetWorld()->GetTimeSeconds();
	if (Kind != EMarsKeepsake::ConsentForm && Now - LastComfortTime > 120.0f)
	{
		LastComfortTime = Now;
		if (UPlayerBiometricsComponent* Bio = C->GetBiometrics())
		{
			Bio->AdministerSedative(bFirst ? 0.35f : 0.15f);
		}
		if (!bFirst)
		{
			C->ShowNotification(FText::FromString(TEXT("YOU READ IT AGAIN. YOUR BREATHING SLOWS.")), 3.0f);
		}
	}

	if (!bFirst)
	{
		return;
	}
	UMarsNarrativeDirector::Report(this, Event);
	if (UAriaSubsystem* Aria = GetWorld()->GetSubsystem<UAriaSubsystem>())
	{
		switch (Kind)
		{
		case EMarsKeepsake::MotherLetter:
			Aria->SayScripted(TEXT("Your mother's handwriting. She smuggled real paper onto a Mars mission, which I find deeply admirable. Read it as often as you need, David. I'll keep the lights on."));
			break;
		case EMarsKeepsake::NieceDrawing:
			Aria->SayScripted(TEXT("June gave you an excellent helmet. For the record, Earth is up just after sunset. You could wave back."));
			break;
		case EMarsKeepsake::ConsentForm:
			Aria->SayScripted(TEXT("Form MD-7B. I have the sample manifests, David. Twenty millilitres a week, shipped out on every shuttle rotation since you landed. Nobody ever told me what ES-4 is either. I'm starting to think that was deliberate."));
			break;
		}
	}
}

FText AMarsKeepsake::GetInteractionPrompt_Implementation(AMarsCharacter* C) const
{
	switch (Kind)
	{
	case EMarsKeepsake::MotherLetter: return FText::FromString(TEXT("[E] Read Mom's letter"));
	case EMarsKeepsake::NieceDrawing: return FText::FromString(TEXT("[E] Look at June's drawing"));
	case EMarsKeepsake::ConsentForm:  return FText::FromString(TEXT("[E] Read the clipboard - form MD-7B"));
	}
	return FText::GetEmpty();
}
