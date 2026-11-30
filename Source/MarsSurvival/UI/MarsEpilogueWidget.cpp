#include "UI/MarsEpilogueWidget.h"

#include "Audio/AriaVoiceComponent.h"
#include "Audio/MarsAudioManager.h"
#include "Player/MarsCharacter.h"
#include "Vehicles/MarsTrackedRover.h"
#include "UI/MarsUIStyle.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	constexpr float EpilogueCharsPerSecond = 70.0f;

	const AMarsCharacter* EpilogueCrewOf(const APawn* Pawn)
	{
		if (const AMarsCharacter* C = Cast<AMarsCharacter>(Pawn))
		{
			return C;
		}
		const AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(Pawn);
		return Rover ? Rover->GetDriver() : nullptr;
	}

	uint32 EpilogueHash(uint32 X)
	{
		X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
		return X;
	}
}

void UMarsEpilogueWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	Pages = MarsLore::BuildEpilogue(GetWorld());
	if (const AMarsCharacter* C = EpilogueCrewOf(GetOwningPlayerPawn()))
	{
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayIntroMusic(5.0f);
		}
	}
	GoToPage(0);
	// Dev capture: "-EpiloguePage=N" opens on a page (timers are frozen while the epilogue pauses the game).
	int32 DevPage = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("EpiloguePage="), DevPage) && DevPage > 0)
	{
		GoToPage(DevPage);
		PageTime = 100.0f;
	}
}

void UMarsEpilogueWidget::Beep(float Pitch) const
{
	if (const AMarsCharacter* C = EpilogueCrewOf(GetOwningPlayerPawn()))
	{
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayUIBeep(Pitch);
		}
	}
}

void UMarsEpilogueWidget::GoToPage(int32 Page)
{
	PageIndex = FMath::Clamp(Page, 0, FMath::Max(Pages.Num() - 1, 0));
	PageTime = 0.0f;
	LastTickChar = 0;
	if (!Pages.IsValidIndex(PageIndex))
	{
		return;
	}
	// A.R.I.A. reads its own last entry.
	if (Pages[PageIndex].Heading.StartsWith(TEXT("A.R.I.A.")))
	{
		if (const AMarsCharacter* C = EpilogueCrewOf(GetOwningPlayerPawn()))
		{
			if (UAriaVoiceComponent* Voice = C->GetAriaVoice())
			{
				Voice->Speak(Pages[PageIndex].Body.Replace(TEXT("\n"), TEXT(" ")), EAriaLinePriority::Urgent);
			}
		}
	}
}

void UMarsEpilogueWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!HasKeyboardFocus())
	{
		SetKeyboardFocus();
	}
	Time += InDeltaTime;
	PageTime += InDeltaTime;
	if (Pages.IsValidIndex(PageIndex))
	{
		const int32 Chars = FMath::FloorToInt(PageTime * EpilogueCharsPerSecond);
		if (Chars < Pages[PageIndex].Body.Len() && Chars - LastTickChar >= 7)
		{
			LastTickChar = Chars;
			Beep(2.4f);
		}
	}
}

void UMarsEpilogueWidget::Advance()
{
	if (bDone || !Pages.IsValidIndex(PageIndex))
	{
		return;
	}
	if (PageTime * EpilogueCharsPerSecond < Pages[PageIndex].Body.Len())
	{
		PageTime = 1000.0f; // first press: finish the page
		return;
	}
	if (PageIndex + 1 < Pages.Num())
	{
		Beep(1.4f);
		GoToPage(PageIndex + 1);
		return;
	}
	bDone = true;
	OnFinished.Broadcast();
}

FReply UMarsEpilogueWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (InKeyEvent.IsRepeat() || Time < 0.6f)
	{
		return FReply::Handled();
	}
	if (Key == EKeys::Escape && !bDone)
	{
		bDone = true;
		OnFinished.Broadcast();
	}
	else if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::E || Key == EKeys::Right || Key == EKeys::D)
	{
		Advance();
	}
	else if ((Key == EKeys::Left || Key == EKeys::A) && PageIndex > 0)
	{
		GoToPage(PageIndex - 1);
		PageTime = 1000.0f;
	}
	return FReply::Handled();
}

FReply UMarsEpilogueWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (Time > 0.6f)
	{
		Advance();
	}
	return FReply::Handled();
}

int32 UMarsEpilogueWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace MarsUI;
	const FVector2D Size = Geo.GetLocalSize();
	const float FadeIn = FMath::Clamp(Time / 2.0f, 0.0f, 1.0f);
	Box(Out, LayerId, Geo, FVector2D::ZeroVector, Size, FLinearColor(0.0f, 0.0f, 0.004f, 0.25f + 0.73f * FadeIn));

	// Slow star field and a thin red limb of Mars at the bottom.
	for (uint32 i = 0; i < 180; ++i)
	{
		const uint32 H = EpilogueHash(i * 2654435761u + 17u);
		const float X = FMath::Fmod((H & 0xffff) / 65535.0f * Size.X + Time * (2.0f + (H >> 28)), Size.X);
		const float Y = ((H >> 16) & 0xfff) / 4095.0f * Size.Y * 0.85f;
		const float Twinkle = 0.45f + 0.55f * FMath::Abs(FMath::Sin(Time * (0.4f + (H >> 29) * 0.3f) + i));
		const float S = (H >> 30) == 3 ? 2.0f : 1.0f;
		Box(Out, LayerId + 1, Geo, FVector2D(X, Y), FVector2D(S, S), FLinearColor(0.8f, 0.85f, 1.0f, 0.55f * Twinkle * FadeIn));
	}
	for (int32 b = 0; b < 10; ++b)
	{
		Box(Out, LayerId + 1, Geo, FVector2D(0.0f, Size.Y - 6.0f - b * 4.0f), FVector2D(Size.X, 4.0f),
			FLinearColor(0.55f, 0.16f, 0.05f, 0.05f * (10 - b) * FadeIn));
	}

	if (!Pages.IsValidIndex(PageIndex))
	{
		return LayerId + 2;
	}
	const FMarsEpiloguePage& Page = Pages[PageIndex];
	const float X = Size.X * 0.16f;
	float Y = Size.Y * 0.16f;
	const float Alpha = FMath::Clamp(PageTime / 0.6f, 0.0f, 1.0f) * FadeIn;

	Text(Out, LayerId + 3, Geo, TEXT("EPILOGUE"), FVector2D(X, Y - 34.0f), Mono(8, 400), AmberDim * FLinearColor(1.6f, 1.6f, 1.6f, Alpha));
	Text(Out, LayerId + 3, Geo, FString::Printf(TEXT("%d / %d"), PageIndex + 1, Pages.Num()), FVector2D(Size.X * 0.84f - 40.0f, Y - 34.0f), Mono(8, 200),
		AmberDim * FLinearColor(1.6f, 1.6f, 1.6f, Alpha));
	Text(Out, LayerId + 3, Geo, Page.Heading, FVector2D(X, Y), Mono(22, 260), Amber * FLinearColor(1, 1, 1, Alpha));
	Y += 56.0f;
	Box(Out, LayerId + 3, Geo, FVector2D(X, Y - 14.0f), FVector2D(Size.X * 0.68f, 1.0f), AmberDim * FLinearColor(1, 1, 1, Alpha));

	// Teletype body with word wrap.
	const int32 Visible = FMath::Clamp(FMath::FloorToInt(PageTime * EpilogueCharsPerSecond), 0, Page.Body.Len());
	const FString Shown = Page.Body.Left(Visible);
	const FSlateFontInfo Font = Mono(13, 30);
	const float WrapW = Size.X * 0.62f; // Measure() ignores letter spacing: leave a margin
	const bool bAria = Page.Heading.StartsWith(TEXT("A.R.I.A."));
	const FLinearColor BodyCol = bAria ? Cyan : FLinearColor(0.86f, 0.9f, 0.86f);
	TArray<FString> Paras;
	Shown.ParseIntoArray(Paras, TEXT("\n"), false);
	for (const FString& Para : Paras)
	{
		if (Para.IsEmpty())
		{
			Y += 14.0f;
			continue;
		}
		if (Measure(Para, Font).X <= WrapW)
		{
			// Fits: draw verbatim (keeps column alignment and indents).
			Text(Out, LayerId + 3, Geo, Para, FVector2D(X, Y), Font, BodyCol * FLinearColor(1, 1, 1, Alpha));
			Y += 25.0f;
			continue;
		}
		// Preserve leading spaces (indented quotes) in the first word.
		TArray<FString> Words;
		Para.ParseIntoArray(Words, TEXT(" "), true);
		FString Indent;
		for (int32 i = 0; i < Para.Len() && Para[i] == TEXT(' '); ++i)
		{
			Indent.AppendChar(TEXT(' '));
		}
		FString Line = Indent;
		for (const FString& Word : Words)
		{
			const FString Try = Line.TrimStart().IsEmpty() ? Line + Word : Line + TEXT(" ") + Word;
			if (!Line.TrimStart().IsEmpty() && Measure(Try, Font).X > WrapW)
			{
				Text(Out, LayerId + 3, Geo, Line, FVector2D(X, Y), Font, BodyCol * FLinearColor(1, 1, 1, Alpha));
				Y += 25.0f;
				Line = Word;
			}
			else
			{
				Line = Try;
			}
		}
		Text(Out, LayerId + 3, Geo, Line, FVector2D(X, Y), Font, BodyCol * FLinearColor(1, 1, 1, Alpha));
		Y += 25.0f;
	}
	if (Visible < Page.Body.Len() && FMath::Frac(Time * 2.0f) < 0.5f)
	{
		Text(Out, LayerId + 3, Geo, TEXT("_"), FVector2D(X, Y), Font, BodyCol);
	}

	const bool bLast = PageIndex == Pages.Num() - 1;
	TextCentered(Out, LayerId + 3, Geo, bLast ? TEXT("ENTER  CONTINUE") : TEXT("ENTER  NEXT      A  BACK      ESC  SKIP"),
		FVector2D(Size.X * 0.5f, Size.Y * 0.9f), Mono(9, 220), AmberDim * FLinearColor(1.6f, 1.6f, 1.6f, 0.6f + 0.4f * FMath::Sin(Time * 2.0f)));
	return LayerId + 4;
}
