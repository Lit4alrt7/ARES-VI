#include "UI/MarsCctvWidget.h"

#include "Audio/MarsAudioManager.h"
#include "Player/MarsCharacter.h"
#include "Stations/MarsCctvBank.h"
#include "UI/MarsUIStyle.h"
#include "World/MarsEnvironmentSubsystem.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace
{
	// Camera-map layout (fractions of the map panel): where each CAM sits on the station schematic.
	const FVector2D MapSpots[6] =
	{
		FVector2D(0.50f, 0.80f),  // 01 airlock (bottom spur)
		FVector2D(0.84f, 0.48f),  // 02 corridor A / J-2 (east)
		FVector2D(0.50f, 0.17f),  // 03 bio-dome (north)
		FVector2D(0.16f, 0.48f),  // 04 engineering (west)
		FVector2D(0.80f, 0.92f),  // 05 exterior pad (outside)
		FVector2D(0.80f, 0.20f),  // 06 xenolab (north-east)
	};
}

void UMarsCctvWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	FeedBrush.DrawAs = ESlateBrushDrawType::Image;
	FeedBrush.ImageSize = FVector2D(320.0f, 180.0f);
}

void UMarsCctvWidget::NativeDestruct()
{
	if (AMarsCctvBank* B = Bank.Get())
	{
		B->SetFullscreenFeed(-1);
	}
	Super::NativeDestruct();
}

void UMarsCctvWidget::SetBank(AMarsCctvBank* InBank)
{
	Bank = InBank;
	Feed = -1;
	Select(0);
}

void UMarsCctvWidget::Sound(int32 Kind) const
{
	const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwningPlayerPawn());
	UMarsAudioManager* Audio = C ? C->GetAudioManager() : nullptr;
	if (!Audio)
	{
		return;
	}
	switch (Kind)
	{
	case 0: Audio->PlayCherenkovZap(0.35f); Audio->PlayUIBeep(1.3f); break;   // relay click + static tear
	case 1: Audio->PlayCherenkovZap(0.9f); Audio->PlayDreadDrone(); break;     // something is there
	case 2: Audio->PlayCherenkovZap(1.0f); Audio->PlayWetClicks(C->GetActorLocation()); Audio->PlayDreadDrone(); break;
	default: break;
	}
}

void UMarsCctvWidget::Select(int32 NewFeed)
{
	AMarsCctvBank* B = Bank.Get();
	if (!B || B->GetFeedCount() == 0)
	{
		return;
	}
	NewFeed = (NewFeed % B->GetFeedCount() + B->GetFeedCount()) % B->GetFeedCount();
	if (NewFeed == Feed)
	{
		return;
	}
	Feed = NewFeed;
	B->SetFullscreenFeed(Feed);
	SwitchFlash = 0.3f;
	const int32 Scare = B->OnFeedSwitched(Feed);
	if (Scare == 2)
	{
		DartTime = 0.0f;
		DartDir = FMath::RandBool() ? 1.0f : -1.0f;
		SwitchFlash = 0.15f;
	}
	else if (Scare == 1)
	{
		SwitchFlash = 0.55f;
	}
	Sound(Scare);
}

void UMarsCctvWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Time += InDeltaTime;
	SwitchFlash = FMath::Max(SwitchFlash - InDeltaTime, 0.0f);
	if (DartTime >= 0.0f)
	{
		DartTime += InDeltaTime;
		if (DartTime > 0.5f)
		{
			DartTime = -1.0f;
		}
	}
	if (!HasKeyboardFocus())
	{
		SetKeyboardFocus();
	}
}

FReply UMarsCctvWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (InKeyEvent.IsRepeat() || Time < 0.3f)
	{
		return FReply::Handled();
	}
	if (Key == EKeys::Escape || Key == EKeys::E || Key == EKeys::Tab || Key == EKeys::BackSpace)
	{
		OnClosed.Broadcast();
		return FReply::Handled();
	}
	static const FKey Digits[6] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six };
	for (int32 i = 0; i < 6; ++i)
	{
		if (Key == Digits[i])
		{
			Select(i);
			return FReply::Handled();
		}
	}
	if (Key == EKeys::A || Key == EKeys::Left)
	{
		Select(Feed - 1);
	}
	else if (Key == EKeys::D || Key == EKeys::Right || Key == EKeys::SpaceBar)
	{
		Select(Feed + 1);
	}
	return FReply::Handled();
}

void UMarsCctvWidget::ButtonRects(const FVector2D& Size, TArray<FSlateRect>& Out) const
{
	Out.Reset();
	const FVector2D MapSize(300.0f, 210.0f);
	const FVector2D MapPos(Size.X - MapSize.X - 30.0f, Size.Y - MapSize.Y - 40.0f);
	const int32 N = Bank.IsValid() ? FMath::Min(Bank->GetFeedCount(), 6) : 0;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2D C = MapPos + MapSpots[i] * MapSize;
		Out.Add(FSlateRect(C.X - 30.0f, C.Y - 13.0f, C.X + 30.0f, C.Y + 13.0f));
	}
}

FReply UMarsCctvWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D Local = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	TArray<FSlateRect> Rects;
	ButtonRects(InGeometry.GetLocalSize(), Rects);
	for (int32 i = 0; i < Rects.Num(); ++i)
	{
		if (Rects[i].ContainsPoint(Local))
		{
			Select(i);
			break;
		}
	}
	return FReply::Handled();
}

int32 UMarsCctvWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace MarsUI;
	const FVector2D Size = Geo.GetLocalSize();
	Box(Out, LayerId, Geo, FVector2D::ZeroVector, Size, FLinearColor::Black);
	const AMarsCctvBank* B = Bank.Get();
	if (!B)
	{
		return LayerId + 1;
	}

	// The picture: 16:9, as big as the screen allows.
	FVector2D FeedSize(Size.X, Size.X * 9.0f / 16.0f);
	if (FeedSize.Y > Size.Y)
	{
		FeedSize = FVector2D(Size.Y * 16.0f / 9.0f, Size.Y);
	}
	const FVector2D FeedPos = (Size - FeedSize) * 0.5f;
	if (UTextureRenderTarget2D* RT = B->GetFeedTarget(Feed))
	{
		FeedBrush.SetResourceObject(RT);
		const float Flicker = 0.93f + 0.07f * FMath::Sin(Time * 47.0f);
		FSlateDrawElement::MakeBox(Out, LayerId + 1, Geo.ToPaintGeometry(FeedSize, FSlateLayoutTransform(FeedPos)), &FeedBrush,
			ESlateDrawEffect::None, FLinearColor(0.82f, 1.0f, 0.88f) * Flicker);
	}

	// Static: baseline grain, infection spikes, and a full tear right after a switch.
	const float Level = FMath::Clamp(FMath::Max(B->GetFeedStatic(Feed) * 0.8f, SwitchFlash / 0.3f), 0.0f, 1.0f);
	const int32 Specks = 40 + FMath::RoundToInt(900.0f * Level);
	for (int32 i = 0; i < Specks; ++i)
	{
		const FVector2D P(FeedPos.X + FMath::FRand() * FeedSize.X, FeedPos.Y + FMath::FRand() * FeedSize.Y);
		const float G = FMath::FRand();
		Box(Out, LayerId + 2, Geo, P, FVector2D(2.0f + FMath::FRand() * 5.0f, 2.0f), FLinearColor(G, G, G, 0.25f + 0.6f * Level));
	}
	if (SwitchFlash > 0.0f)
	{
		Box(Out, LayerId + 2, Geo, FeedPos, FeedSize, FLinearColor(0.5f, 0.52f, 0.5f, FMath::Clamp(SwitchFlash * 2.2f, 0.0f, 0.85f)));
		for (int32 Band = 0; Band < 6; ++Band)
		{
			const float Y = FeedPos.Y + FMath::FRand() * FeedSize.Y;
			Box(Out, LayerId + 3, Geo, FVector2D(FeedPos.X, Y), FVector2D(FeedSize.X, 3.0f + FMath::FRand() * 12.0f), FLinearColor(0.9f, 0.9f, 0.9f, 0.5f));
		}
	}

	// It crosses the frame, in the static.
	if (DartTime >= 0.0f)
	{
		const float U = DartTime / 0.5f;
		const float X = FeedPos.X + FeedSize.X * (DartDir > 0.0f ? FMath::Lerp(-0.15f, 1.15f, U) : FMath::Lerp(1.15f, -0.15f, U));
		const float H = FeedSize.Y * 0.78f;
		const float Base = FeedPos.Y + FeedSize.Y * 0.95f;
		const FLinearColor Shade(0.015f, 0.015f, 0.02f, 0.92f);
		Box(Out, LayerId + 4, Geo, FVector2D(X - H * 0.07f, Base - H), FVector2D(H * 0.14f, H * 0.13f), Shade);                  // head
		Box(Out, LayerId + 4, Geo, FVector2D(X - H * 0.1f, Base - H * 0.86f), FVector2D(H * 0.2f, H * 0.42f), Shade);             // torso
		Box(Out, LayerId + 4, Geo, FVector2D(X - H * 0.2f, Base - H * 0.84f), FVector2D(H * 0.08f, H * 0.5f), Shade);             // long arms
		Box(Out, LayerId + 4, Geo, FVector2D(X + H * 0.12f, Base - H * 0.84f), FVector2D(H * 0.08f, H * 0.52f), Shade);
		Box(Out, LayerId + 4, Geo, FVector2D(X - H * 0.08f, Base - H * 0.44f), FVector2D(H * 0.06f, H * 0.44f), Shade);           // legs, mid-stride
		Box(Out, LayerId + 4, Geo, FVector2D(X + H * 0.03f, Base - H * 0.44f), FVector2D(H * 0.06f, H * 0.4f), Shade);
		Box(Out, LayerId + 5, Geo, FVector2D(X - H * 0.04f, Base - H * 0.95f), FVector2D(H * 0.025f, H * 0.012f), FLinearColor(0.95f, 0.95f, 0.85f, 0.9f)); // eyes
		Box(Out, LayerId + 5, Geo, FVector2D(X + H * 0.015f, Base - H * 0.95f), FVector2D(H * 0.025f, H * 0.012f), FLinearColor(0.95f, 0.95f, 0.85f, 0.9f));
	}

	// CRT: scanlines, rolling hum bar, vignette.
	for (float Y = FeedPos.Y; Y < FeedPos.Y + FeedSize.Y; Y += 3.0f)
	{
		Box(Out, LayerId + 6, Geo, FVector2D(FeedPos.X, Y), FVector2D(FeedSize.X, 1.0f), FLinearColor(0, 0, 0, 0.24f));
	}
	const float Roll = FMath::Fmod(Time * 0.11f, 1.0f);
	Box(Out, LayerId + 6, Geo, FVector2D(FeedPos.X, FeedPos.Y + Roll * FeedSize.Y), FVector2D(FeedSize.X, FeedSize.Y * 0.07f), FLinearColor(1, 1, 1, 0.045f));
	for (int32 v = 0; v < 10; ++v)
	{
		const float Inset = v * 7.0f;
		Frame(Out, LayerId + 7, Geo, FeedPos + FVector2D(Inset, Inset), FeedSize - FVector2D(Inset * 2.0f, Inset * 2.0f), FLinearColor(0, 0, 0, 0.32f - v * 0.03f), 7.0f);
	}

	// Overlay text.
	const FLinearColor PhosphorGreen(0.65f, 1.0f, 0.7f);
	const FVector2D TL = FeedPos + FVector2D(44.0f, 36.0f);
	if (FMath::Frac(Time) < 0.6f)
	{
		Box(Out, LayerId + 8, Geo, TL + FVector2D(0, 5), FVector2D(12, 12), FLinearColor(1.0f, 0.1f, 0.08f));
	}
	Text(Out, LayerId + 8, Geo, TEXT("REC"), TL + FVector2D(20, 0), Mono(14, 200), FLinearColor(1.0f, 0.2f, 0.15f));
	Text(Out, LayerId + 8, Geo, B->GetFeedLabel(Feed), TL + FVector2D(0, 30), Mono(18, 220), PhosphorGreen);
	FString Stamp = TEXT("SOL --  --:--:--");
	if (const UMarsEnvironmentSubsystem* Env = GetWorld() ? GetWorld()->GetSubsystem<UMarsEnvironmentSubsystem>() : nullptr)
	{
		const float H = Env->GetLocalSolarTimeHours();
		const int32 Secs = FMath::FloorToInt(H * 3600.0f);
		Stamp = FString::Printf(TEXT("SOL %02d  %02d:%02d:%02d  LMST"), Env->GetSolNumber(), Secs / 3600, (Secs / 60) % 60, Secs % 60);
	}
	Text(Out, LayerId + 8, Geo, Stamp, TL + FVector2D(0, 62), Mono(11, 160), PhosphorGreen * FLinearColor(1, 1, 1, 0.8f));
	const FVector2D TR(FeedPos.X + FeedSize.X - 420.0f, FeedPos.Y + 36.0f);
	Text(Out, LayerId + 8, Geo, TEXT("ARES-IV  //  SECURITY NET"), TR, Mono(11, 200), PhosphorGreen * FLinearColor(1, 1, 1, 0.7f));
	Text(Out, LayerId + 8, Geo, TEXT("MOTION: NO MOVEMENT DETECTED"), TR + FVector2D(0, 20), Mono(10, 160), FLinearColor(1.0f, 0.65f, 0.2f, 0.85f));

	// Camera map (FNAF-style): station schematic with a button per camera.
	const FVector2D MapSize(300.0f, 210.0f);
	const FVector2D MapPos(Size.X - MapSize.X - 30.0f, Size.Y - MapSize.Y - 40.0f);
	Box(Out, LayerId + 9, Geo, MapPos - FVector2D(10, 30), MapSize + FVector2D(20, 40), FLinearColor(0.0f, 0.03f, 0.02f, 0.82f));
	Frame(Out, LayerId + 10, Geo, MapPos - FVector2D(10, 30), MapSize + FVector2D(20, 40), PhosphorGreen * FLinearColor(1, 1, 1, 0.5f), 1.5f);
	Text(Out, LayerId + 10, Geo, TEXT("CAMERA MAP"), MapPos + FVector2D(0, -24), Mono(9, 220), PhosphorGreen * FLinearColor(1, 1, 1, 0.8f));
	Frame(Out, LayerId + 10, Geo, MapPos + MapSize * FVector2D(0.22f, 0.3f), MapSize * FVector2D(0.56f, 0.36f), PhosphorGreen * FLinearColor(1, 1, 1, 0.35f), 6.0f); // the ring
	Box(Out, LayerId + 10, Geo, MapPos + MapSize * FVector2D(0.47f, 0.66f), MapSize * FVector2D(0.06f, 0.14f), PhosphorGreen * FLinearColor(1, 1, 1, 0.25f));       // airlock spur
	TArray<FSlateRect> Rects;
	ButtonRects(Size, Rects);
	for (int32 i = 0; i < Rects.Num(); ++i)
	{
		const bool bSel = i == Feed;
		const FVector2D P(Rects[i].Left, Rects[i].Top);
		const FVector2D S(Rects[i].Right - Rects[i].Left, Rects[i].Bottom - Rects[i].Top);
		Box(Out, LayerId + 11, Geo, P, S, bSel ? FLinearColor(0.55f, 0.95f, 0.6f, 0.9f) : FLinearColor(0.05f, 0.12f, 0.08f, 0.95f));
		Frame(Out, LayerId + 12, Geo, P, S, PhosphorGreen, 1.0f);
		TextCentered(Out, LayerId + 12, Geo, FString::Printf(TEXT("CAM %02d"), i + 1), FVector2D(P.X + S.X * 0.5f, P.Y + 5.0f), Mono(8, 160), bSel ? FLinearColor::Black : PhosphorGreen);
	}
	Text(Out, LayerId + 12, Geo, TEXT("1-6 / CLICK  CAMERA     A / D  CYCLE     ESC  LEAVE"), FVector2D(FeedPos.X + 44.0f, Size.Y - 44.0f), Mono(9, 180),
		PhosphorGreen * FLinearColor(1, 1, 1, 0.75f));
	return LayerId + 13;
}
