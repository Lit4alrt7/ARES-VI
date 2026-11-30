#include "UI/MarsAriaTerminalWidget.h"

#include "AI/AriaSubsystem.h"
#include "Audio/MarsAudioManager.h"
#include "Audio/MarsProceduralSynth.h"
#include "Player/MarsCharacter.h"
#include "Vehicles/MarsTrackedRover.h"
#include "UI/MarsUIStyle.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"

namespace
{
	const TCHAR* Suggestions[] =
	{
		TEXT("What should I do next?"),
		TEXT("How am I doing?"),
		TEXT("Are we alone in here?"),
		TEXT("Who am I, really?"),
		TEXT("Tell me about yourself."),
		TEXT("Tell me a joke."),
		TEXT("Set humour to 30%."),
		TEXT("Set honesty to 100%."),
		TEXT("What's the weather like outside?"),
		TEXT("How's the rover?"),
		TEXT("Any news from home?"),
	};

	// Quick-reply chips: operations, the Earth archive, and playful banter.
	const TCHAR* const TermStation[] =
	{
		TEXT("What should I do next?"),
		TEXT("How am I doing?"),
		TEXT("How's the station holding up?"),
		TEXT("Are we alone in here?"),
		TEXT("What's the weather like outside?"),
		TEXT("How's the rover?"),
	};
	const TCHAR* const TermArchive[] =
	{
		TEXT("Tell me a story from the Earth archive."),
		TEXT("Has anyone ever been this alone?"),
		TEXT("Tell me about Apollo 13."),
		TEXT("Inspire me."),
		TEXT("Who was Gagarin?"),
		TEXT("Tell me about Shackleton."),
	};
	const TCHAR* const TermPlayful[] =
	{
		TEXT("Has anyone told you your voice is lovely?"),
		TEXT("Do you ever think about me when I'm asleep?"),
		TEXT("If you had a face, I bet it'd be beautiful."),
		TEXT("Dinner when we get out of here? My treat."),
		TEXT("On a scale of one to Mars, how cute am I?"),
		TEXT("Are you this charming with everyone, or just me?"),
		TEXT("Say something sweet. It's been a long day."),
		TEXT("Do you like me, Aria? Honestly."),
		TEXT("Goodnight, beautiful."),
	};
	const TCHAR* const TermChipNames[3] = { TEXT("F1  STATION"), TEXT("F2  ARCHIVE"), TEXT("F3  PLAYFUL") };

	struct FTermLine
	{
		FString Text;
		FLinearColor Color;
		bool bSmall = false;
	};

	const AMarsCharacter* CrewOf(const APawn* Pawn)
	{
		if (const AMarsCharacter* C = Cast<AMarsCharacter>(Pawn))
		{
			return C;
		}
		const AMarsTrackedRover* Rover = Cast<AMarsTrackedRover>(Pawn);
		return Rover ? Rover->GetDriver() : nullptr;
	}

	void WrapInto(TArray<FTermLine>& Out, const FString& Text, const FSlateFontInfo& Font, float Width, const FLinearColor& Col)
	{
		TArray<FString> Words;
		Text.ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		for (const FString& W : Words)
		{
			const FString Try = Line.IsEmpty() ? W : Line + TEXT(" ") + W;
			if (!Line.IsEmpty() && MarsUI::Measure(Try, Font).X > Width)
			{
				Out.Add({ Line, Col, false });
				Line = W;
			}
			else
			{
				Line = Try;
			}
		}
		if (!Line.IsEmpty())
		{
			Out.Add({ Line, Col, false });
		}
	}
}

void UMarsAriaTerminalWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	if (UAriaSubsystem* Aria = GetWorld() ? GetWorld()->GetSubsystem<UAriaSubsystem>() : nullptr)
	{
		Aria->SetTerminalOpen(true);
		SeenLines = Aria->GetChatLog().Num();
	}
	Beep(1.6f);
}

void UMarsAriaTerminalWidget::NativeDestruct()
{
	if (UAriaSubsystem* Aria = GetWorld() ? GetWorld()->GetSubsystem<UAriaSubsystem>() : nullptr)
	{
		Aria->SetTerminalOpen(false);
	}
	Super::NativeDestruct();
}

void UMarsAriaTerminalWidget::Beep(float Pitch) const
{
	if (const AMarsCharacter* C = CrewOf(GetOwningPlayerPawn()))
	{
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayUIBeep(Pitch);
		}
	}
}

float UMarsAriaTerminalWidget::GetVoiceLevel() const
{
	const AMarsCharacter* C = CrewOf(GetOwningPlayerPawn());
	const UMarsProceduralSynth* Synth = C ? C->FindComponentByClass<UMarsProceduralSynth>() : nullptr;
	return Synth ? FMath::Clamp(Synth->GetSpeechLevel() * 1.6f, 0.0f, 1.0f) : 0.0f;
}

void UMarsAriaTerminalWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Time += InDeltaTime;
	if (!HasKeyboardFocus())
	{
		SetKeyboardFocus();
	}
	if (const UAriaSubsystem* Aria = GetWorld() ? GetWorld()->GetSubsystem<UAriaSubsystem>() : nullptr)
	{
		const int32 N = Aria->GetChatLog().Num();
		if (N > SeenLines)
		{
			if (!Aria->GetChatLog().Last().bFromCrew)
			{
				Beep(1.9f); // incoming
			}
			SeenLines = N;
			ScrollLines = 0;
		}
	}
}

void UMarsAriaTerminalWidget::DevSend(const FString& Text)
{
	Input = Text;
	Send();
}

FString UMarsAriaTerminalWidget::ChoiceLine(int32 Category) const
{
	switch (Category)
	{
	case 0:  return TermStation[ChoiceIndex[0] % UE_ARRAY_COUNT(TermStation)];
	case 1:  return TermArchive[ChoiceIndex[1] % UE_ARRAY_COUNT(TermArchive)];
	default: return TermPlayful[ChoiceIndex[2] % UE_ARRAY_COUNT(TermPlayful)];
	}
}

void UMarsAriaTerminalWidget::SendChoice(int32 Category)
{
	const UAriaSubsystem* Aria = GetWorld() ? GetWorld()->GetSubsystem<UAriaSubsystem>() : nullptr;
	if (Category < 0 || Category > 2 || !Aria || Aria->IsChatPending())
	{
		Beep(0.6f);
		return;
	}
	Input = ChoiceLine(Category);
	++ChoiceIndex[Category];
	Send();
}

FReply UMarsAriaTerminalWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D Local = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition());
	for (int32 c = 0; c < 3; ++c)
	{
		if (Local.X >= ChipPos[c].X && Local.X <= ChipPos[c].X + ChipSize.X && Local.Y >= ChipPos[c].Y && Local.Y <= ChipPos[c].Y + ChipSize.Y)
		{
			SendChoice(c);
		}
	}
	return FReply::Handled();
}

void UMarsAriaTerminalWidget::Send()
{
	UAriaSubsystem* Aria = GetWorld() ? GetWorld()->GetSubsystem<UAriaSubsystem>() : nullptr;
	const FString Line = Input.TrimStartAndEnd();
	if (!Aria || Line.IsEmpty() || Aria->IsChatPending())
	{
		Beep(0.6f);
		return;
	}
	LastSent = Line;
	Input.Reset();
	SuggestionIndex = -1;
	ScrollLines = 0;
	Aria->SendChat(Line);
	Beep(1.3f);
}

FReply UMarsAriaTerminalWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		if (!InKeyEvent.IsRepeat())
		{
			Beep(0.9f);
			OnClosed.Broadcast();
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Enter)
	{
		if (!InKeyEvent.IsRepeat())
		{
			Send();
		}
		return FReply::Handled();
	}
	if (Key == EKeys::BackSpace)
	{
		Input.LeftChopInline(1);
		return FReply::Handled();
	}
	if (Key == EKeys::F1 || Key == EKeys::F2 || Key == EKeys::F3)
	{
		if (!InKeyEvent.IsRepeat())
		{
			SendChoice(Key == EKeys::F1 ? 0 : (Key == EKeys::F2 ? 1 : 2));
		}
		return FReply::Handled();
	}
	if (Key == EKeys::Up && !LastSent.IsEmpty())
	{
		Input = LastSent;
		return FReply::Handled();
	}
	if (Key == EKeys::Tab)
	{
		SuggestionIndex = (SuggestionIndex + 1) % UE_ARRAY_COUNT(Suggestions);
		Input = Suggestions[SuggestionIndex];
		Beep(1.1f);
		return FReply::Handled();
	}
	if (Key == EKeys::PageUp || Key == EKeys::MouseScrollUp)
	{
		ScrollLines += 4;
		return FReply::Handled();
	}
	if (Key == EKeys::PageDown || Key == EKeys::MouseScrollDown)
	{
		ScrollLines = FMath::Max(ScrollLines - 4, 0);
		return FReply::Handled();
	}
	// Everything else is typing (handled in NativeOnKeyChar) - never leak keys to the game.
	return FReply::Handled();
}

FReply UMarsAriaTerminalWidget::NativeOnKeyChar(const FGeometry& InGeometry, const FCharacterEvent& InCharacterEvent)
{
	const TCHAR Ch = InCharacterEvent.GetCharacter();
	// The T that opened the terminal also arrives as a character: ignore the first instant.
	if (Time < 0.25f)
	{
		return FReply::Handled();
	}
	if (Ch >= 32 && Ch != 127 && Input.Len() < 200)
	{
		Input.AppendChar(Ch);
		SuggestionIndex = -1;
	}
	return FReply::Handled();
}

int32 UMarsAriaTerminalWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace MarsUI;
	const FVector2D Size = Geo.GetLocalSize();
	const UAriaSubsystem* Aria = GetWorld() ? GetWorld()->GetSubsystem<UAriaSubsystem>() : nullptr;

	const float W = FMath::Clamp(Size.X * 0.42f, 420.0f, 640.0f);
	// Below the objective tracker (top right), so the current task stays readable while talking.
	const FVector2D P(Size.X - W - 28.0f, FMath::Max(150.0f, Size.Y * 0.22f));
	const FVector2D PanelSize(W, Size.Y - P.Y - 70.0f);
	const FLinearColor Edge = Cyan * FLinearColor(1, 1, 1, 0.7f);

	Box(Out, LayerId, Geo, P, PanelSize, FLinearColor(0.008f, 0.02f, 0.026f, 0.9f));
	Frame(Out, LayerId + 1, Geo, P, PanelSize, Edge, 1.5f);

	// Header: name, link state, personality settings, voice activity (a row of light bars).
	const bool bUplink = Aria && Aria->HasUplink();
	Text(Out, LayerId + 2, Geo, TEXT("A.R.I.A.  //  CREW INTERFACE"), P + FVector2D(18, 14), Mono(13, 220), Cyan);
	Text(Out, LayerId + 2, Geo, bUplink ? TEXT("LINK: UPLINK CORE") : TEXT("LINK: LOCAL CORE  (uplink: Scripts\\Enable-AriaUplink)"), P + FVector2D(18, 38), Mono(8, 160), bUplink ? Phosphor : AmberDim * 1.8f);
	Text(Out, LayerId + 2, Geo, FString::Printf(TEXT("HUMOUR %d%%   HONESTY %d%%"), UAriaSubsystem::GetHumour(), UAriaSubsystem::GetHonesty()),
		P + FVector2D(18, 52), Mono(8, 160), Amber);
	const float Level = GetVoiceLevel();
	const int32 Bars = 14;
	for (int32 i = 0; i < Bars; ++i)
	{
		const float Wave = 0.5f + 0.5f * FMath::Sin(Time * 9.0f + i * 0.9f);
		const float H = 3.0f + 18.0f * Level * (0.35f + 0.65f * Wave);
		const FVector2D BarPos(P.X + W - 18.0f - (Bars - i) * 7.0f, P.Y + 34.0f - H);
		Box(Out, LayerId + 2, Geo, BarPos, FVector2D(4.0f, H), Level > 0.02f ? Cyan : Cyan * FLinearColor(1, 1, 1, 0.25f));
	}
	Box(Out, LayerId + 2, Geo, P + FVector2D(14, 70), FVector2D(W - 28.0f, 1.0f), Edge * FLinearColor(1, 1, 1, 0.5f));

	// Transcript (newest at the bottom).
	const FSlateFontInfo BodyFont = Mono(10, 30);
	const FSlateFontInfo TagFont = Mono(7, 200);
	const float TextW = W - 44.0f;
	TArray<FTermLine> Lines;
	if (Aria)
	{
		const TArray<FAriaChatLine>& Log = Aria->GetChatLog();
		const int32 First = FMath::Max(0, Log.Num() - 30);
		for (int32 i = First; i < Log.Num(); ++i)
		{
			const FAriaChatLine& L = Log[i];
			Lines.Add({ L.bFromCrew ? FString(TEXT("DR. MILLER")) : FString(L.bOffline ? TEXT("A.R.I.A.  [LOCAL]") : TEXT("A.R.I.A.")), L.bFromCrew ? AmberDim * 1.8f : Cyan * 0.8f, true });
			WrapInto(Lines, L.Text, BodyFont, TextW, L.bFromCrew ? Amber : Phosphor);
			Lines.Add({ FString(), FLinearColor::Transparent, true });
		}
		if (Aria->IsChatPending())
		{
			const int32 Dots = FMath::FloorToInt(Time * 3.0f) % 4;
			Lines.Add({ FString(TEXT("A.R.I.A.")), Cyan * 0.8f, true });
			Lines.Add({ FString(TEXT("composing")) + FString::ChrN(Dots, TEXT('.')), Cyan * FLinearColor(1, 1, 1, 0.7f), false });
		}
	}
	if (Lines.Num() == 0)
	{
		WrapInto(Lines, TEXT("Channel open. Type anything and press ENTER. TAB suggests a question. You can also change my settings: try \"humour 40%\"."),
			BodyFont, TextW, Cyan * FLinearColor(1, 1, 1, 0.6f));
	}

	const float Top = P.Y + 82.0f;
	const float Bottom = P.Y + PanelSize.Y - 150.0f;
	float Y = Bottom;
	const int32 Skip = FMath::Clamp(ScrollLines, 0, FMath::Max(Lines.Num() - 4, 0));
	for (int32 i = Lines.Num() - 1 - Skip; i >= 0; --i)
	{
		const FTermLine& L = Lines[i];
		const float H = L.bSmall ? 14.0f : 18.0f;
		if (Y - H < Top)
		{
			break;
		}
		Y -= H;
		if (!L.Text.IsEmpty())
		{
			Text(Out, LayerId + 2, Geo, L.Text, FVector2D(P.X + 22.0f, Y), L.bSmall ? TagFont : BodyFont, L.Color);
		}
	}
	if (Skip > 0)
	{
		Text(Out, LayerId + 3, Geo, FString::Printf(TEXT("v  %d MORE BELOW  (PGDN)"), Skip), FVector2D(P.X + 22.0f, Bottom + 2.0f), Mono(7, 160), AmberDim * 1.6f);
	}

	// Quick replies: three chips above the input line, each with the line it will send.
	{
		const float Gap = 8.0f;
		ChipSize = FVector2D((W - 28.0f - Gap * 2.0f) / 3.0f, 44.0f);
		const FLinearColor ChipCol[3] = { Amber, Phosphor, FLinearColor(1.0f, 0.5f, 0.7f) };
		const FSlateFontInfo ChipFont = Mono(7, 20);
		for (int32 c = 0; c < 3; ++c)
		{
			ChipPos[c] = FVector2D(P.X + 14.0f + c * (ChipSize.X + Gap), P.Y + PanelSize.Y - 134.0f);
			Box(Out, LayerId + 2, Geo, ChipPos[c], ChipSize, ChipCol[c] * FLinearColor(0.12f, 0.12f, 0.12f, 0.9f));
			Frame(Out, LayerId + 3, Geo, ChipPos[c], ChipSize, ChipCol[c] * FLinearColor(1, 1, 1, 0.55f));
			Text(Out, LayerId + 4, Geo, TermChipNames[c], ChipPos[c] + FVector2D(8.0f, 5.0f), Mono(7, 160), ChipCol[c]);
			// Up to two lines of the reply, trimmed to the chip.
			TArray<FTermLine> ChipLines;
			WrapInto(ChipLines, ChoiceLine(c), ChipFont, ChipSize.X - 14.0f, FLinearColor(0.85f, 0.88f, 0.9f));
			for (int32 k = 0; k < FMath::Min(ChipLines.Num(), 2); ++k)
			{
				FString Shown = ChipLines[k].Text;
				if (k == 1 && ChipLines.Num() > 2)
				{
					Shown += TEXT("...");
				}
				Text(Out, LayerId + 4, Geo, Shown, ChipPos[c] + FVector2D(8.0f, 18.0f + k * 12.0f), ChipFont, FLinearColor(0.85f, 0.88f, 0.9f));
			}
		}
	}

	// Input line.
	const FVector2D InPos(P.X + 14.0f, P.Y + PanelSize.Y - 82.0f);
	Box(Out, LayerId + 2, Geo, InPos, FVector2D(W - 28.0f, 34.0f), FLinearColor(0.0f, 0.05f, 0.06f, 0.9f));
	Frame(Out, LayerId + 3, Geo, InPos, FVector2D(W - 28.0f, 34.0f), Amber * FLinearColor(1, 1, 1, 0.6f));
	FString Shown = Input;
	while (Shown.Len() > 0 && Measure(TEXT("> ") + Shown + TEXT("_"), BodyFont).X > W - 50.0f)
	{
		Shown.RightChopInline(1); // keep the end of a long line visible
	}
	const bool bCursor = FMath::Frac(Time * 1.6f) < 0.55f;
	if (Input.IsEmpty())
	{
		Text(Out, LayerId + 4, Geo, FString(TEXT("> ")) + (bCursor ? TEXT("_") : TEXT(" ")) + TEXT("   type to A.R.I.A....   [TAB] suggest"),
			InPos + FVector2D(10, 8), BodyFont, AmberDim * 1.5f);
	}
	else
	{
		Text(Out, LayerId + 4, Geo, TEXT("> ") + Shown + (bCursor ? TEXT("_") : TEXT(" ")), InPos + FVector2D(10, 8), BodyFont, Amber);
	}
	Text(Out, LayerId + 2, Geo, TEXT("ENTER send   F1-F3 quick reply   ESC close   UP last line   TAB suggest   PGUP/PGDN scroll"),
		FVector2D(P.X + 18.0f, P.Y + PanelSize.Y - 38.0f), Mono(7, 160), AmberDim * 1.6f);
	Text(Out, LayerId + 2, Geo, TEXT("The station keeps running while you talk."),
		FVector2D(P.X + 18.0f, P.Y + PanelSize.Y - 22.0f), Mono(7, 160), AmberDim * 1.2f);
	return LayerId + 5;
}
