#include "UI/MarsArcadeWidget.h"

#include "Audio/MarsAudioManager.h"
#include "Core/MarsNarrativeDirector.h"
#include "Player/MarsCharacter.h"
#include "Stations/MarsRecreationStations.h"
#include "UI/MarsUIStyle.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace
{
	struct FMail { const TCHAR* From; const TCHAR* Subject; const TCHAR* Body; };

	const FMail Mails[] =
	{
		{ TEXT("Ruth Miller <Portland, OR>"), TEXT("the lemon tree"),
		  TEXT("Davey,\n\nThe lemon tree you planted before launch finally fruited. Eleven lemons. Mom made the ugliest pie in the history of pies and we ate all of it on the porch and pointed at the sky like idiots.\n\nThe kids want to know if you can see us. I told them yes. Don't make me a liar - wave at the blue dot sometimes.\n\nThe news says the Ares program is 'under review'. Nobody will tell me what that means. Are you eating? Are you sleeping? Answer the second one honestly.\n\nLove you. Come home in one piece.\n- R") },
		{ TEXT("Capt. Ines Okafor (ret.) <Houston>"), TEXT("re: your last call"),
		  TEXT("David,\n\nYou sounded tired on the relay. That's normal. Here's what I told every crew I flew with: the work will eat every hour you give it, so give it fewer. Run the treadmill even when it's stupid. Water the plants even when they don't need it. Play the dumb game on the rec console - I set the high score on that thing in training and I expect it to still be standing.\n\nRoutine is not a luxury out there. It is a life-support system for the part of you no sensor reads.\n\nAlso: if anything about that program starts to smell wrong, write it down. Dates, names, commands. Paper doesn't get de-orbited.\n\n- I.") },
		{ TEXT("MARS DIRECTORATE // CREW WELFARE"), TEXT("[AUTOMATED] Sol schedule reminder"),
		  TEXT("Dear Crew Member,\n\nThis is a reminder that all off-schedule transmissions are routed through A.R.I.A. for your comfort and safety.\n\nYour continued participation in the Ares-IV Long-Duration Habitation Study is deeply valued. Please report any headaches, vivid dreams, or auditory phenomena to A.R.I.A. ONLY.\n\nDo not attempt to repair the primary uplink. A replacement is scheduled.\n\n[ message footer corrupted: ...observ##ion window exten### indef#####... ]") },
	};
	constexpr int32 NumMails = UE_ARRAY_COUNT(Mails);

	// Playfield in screen space: tall rectangle in the middle of the screen.
	FVector2D FieldSize(const FVector2D& Size) { const float H = Size.Y * 0.78f; return FVector2D(H * 0.62f, H); }
	FVector2D FieldOrigin(const FVector2D& Size) { const FVector2D F = FieldSize(Size); return FVector2D(Size.X * 0.5f - F.X * 0.5f, Size.Y * 0.5f - F.Y * 0.5f + 10.0f); }

	void Lines(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const TArray<FVector2f>& Pts, const FLinearColor& Col, float W)
	{
		FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, true, W);
	}

	void Wrap(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo, const FString& Text, FVector2D Pos, int32 MaxChars, const FSlateFontInfo& Font, const FLinearColor& Col, float LineH)
	{
		TArray<FString> Paras;
		Text.ParseIntoArray(Paras, TEXT("\n"), false);
		for (const FString& Para : Paras)
		{
			TArray<FString> Words;
			Para.ParseIntoArray(Words, TEXT(" "), true);
			FString Line;
			for (const FString& W : Words)
			{
				if (Line.Len() + W.Len() + 1 > MaxChars)
				{
					MarsUI::Text(Out, Layer, Geo, Line, Pos, Font, Col);
					Pos.Y += LineH;
					Line.Reset();
				}
				Line += (Line.IsEmpty() ? TEXT("") : TEXT(" ")) + W;
			}
			MarsUI::Text(Out, Layer, Geo, Line, Pos, Font, Col);
			Pos.Y += LineH;
		}
	}
}

void UMarsArcadeWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::Visible);
	HighScore = AMarsRecConsole::GetHighScore();
	Rng.Initialize(static_cast<int32>(FPlatformTime::Cycles() & 0x7fffffff));
}

void UMarsArcadeWidget::Beep(float Pitch) const
{
	if (const AMarsCharacter* C = Cast<AMarsCharacter>(GetOwningPlayerPawn()))
	{
		if (UMarsAudioManager* Audio = C->GetAudioManager())
		{
			Audio->PlayUIBeep(Pitch);
		}
	}
}

void UMarsArcadeWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	Time += InDeltaTime;
	if (!HasKeyboardFocus())
	{
		SetKeyboardFocus();
	}
	if (Screen == EScreen::Game)
	{
		TickGame(FMath::Min(InDeltaTime, 0.05f));
	}
}

// ----------------------------------------------------------------------------
// REGOLITH RUN
// ----------------------------------------------------------------------------

void UMarsArcadeWidget::StartGame()
{
	Screen = EScreen::Game;
	Entities.Reset();
	RoverX = 0.5f;
	Speed = 0.32f;
	Distance = 0.0f;
	Spawn = 0.6f;
	Invuln = 1.0f;
	Hull = 3;
	Ice = 0;
	Score = 0;
	bNewHigh = false;
	Beep(1.5f);
}

void UMarsArcadeWidget::TickGame(float Dt)
{
	if (bAutoPilot)
	{
		// Dev autopilot: steer away from the nearest boulder ahead.
		float Want = 0.5f;
		float Nearest = 2.0f;
		for (const FEntity& E : Entities)
		{
			if (E.Kind != 1 && E.Pos.Y < 0.86f && 0.86f - E.Pos.Y < Nearest && FMath::Abs(E.Pos.X - RoverX) < 0.18f)
			{
				Nearest = 0.86f - E.Pos.Y;
				Want = E.Pos.X > 0.5f ? 0.2f : 0.8f;
			}
		}
		bLeft = Want < RoverX - 0.03f;
		bRight = Want > RoverX + 0.03f;
	}
	// Steering: the rover has a little inertia-free slide; edges are canyon walls.
	const float Steer = (bRight ? 1.0f : 0.0f) - (bLeft ? 1.0f : 0.0f);
	RoverX = FMath::Clamp(RoverX + Steer * Dt * (0.85f + Speed * 0.6f), 0.08f, 0.92f);

	Speed = FMath::Min(0.32f + Distance * 0.0045f, 1.05f);
	Distance += Speed * Dt * 10.0f;
	Scroll = FMath::Frac(Scroll + Speed * Dt);
	Invuln = FMath::Max(Invuln - Dt, 0.0f);
	Shake = FMath::Max(Shake - Dt * 3.0f, 0.0f);

	// Spawning: more boulders and devils the further you get.
	Spawn -= Dt;
	if (Spawn <= 0.0f)
	{
		Spawn = FMath::Max(0.75f - Distance * 0.0025f, 0.22f) * Rng.FRandRange(0.7f, 1.3f);
		FEntity E;
		const float Roll = Rng.FRand();
		E.Kind = Roll < 0.24f ? 1 : (Distance > 60.0f && Roll > 0.9f ? 2 : 0);
		E.Radius = E.Kind == 0 ? Rng.FRandRange(0.035f, 0.075f) : E.Kind == 1 ? 0.03f : 0.05f;
		E.Pos = FVector2D(Rng.FRandRange(0.12f, 0.88f), -0.08f);
		E.Phase = Rng.FRandRange(0.0f, 6.28f);
		Entities.Add(E);
	}

	const FVector2D Rover(RoverX, 0.86f);
	for (int32 i = Entities.Num() - 1; i >= 0; --i)
	{
		FEntity& E = Entities[i];
		E.Pos.Y += Speed * Dt * (E.Kind == 2 ? 0.75f : 1.0f);
		if (E.Kind == 2)
		{
			E.Pos.X = FMath::Clamp(E.Pos.X + FMath::Sin(Time * 3.0f + E.Phase) * Dt * 0.45f, 0.1f, 0.9f); // dust devils wander
		}
		// Field is taller than wide (aspect 0.62): compare in screen-proportional space.
		const FVector2D D((E.Pos.X - Rover.X) * 0.62f, E.Pos.Y - Rover.Y);
		if (D.Size() < E.Radius * 0.62f + 0.032f)
		{
			if (E.Kind == 1)
			{
				++Ice;
				Beep(2.0f);
				Entities.RemoveAt(i);
				continue;
			}
			if (Invuln <= 0.0f)
			{
				--Hull;
				Invuln = 1.2f;
				Shake = 1.0f;
				Beep(0.5f);
				if (Hull <= 0)
				{
					EndGame();
					return;
				}
			}
		}
		if (E.Pos.Y > 1.1f)
		{
			Entities.RemoveAt(i);
		}
	}
	Score = FMath::FloorToInt(Distance * 10.0f) + Ice * 50;
}

void UMarsArcadeWidget::EndGame()
{
	Screen = EScreen::GameOver;
	bNewHigh = Score > HighScore;
	AMarsRecConsole::SubmitScore(Score);
	HighScore = FMath::Max(HighScore, Score);
	bLeft = bRight = false;
	Beep(0.4f);
	UMarsNarrativeDirector::Report(GetOwningPlayer(), TEXT("Routine_Arcade"));
}

void UMarsArcadeWidget::Select(int32 Index)
{
	switch (Index)
	{
	case 0: StartGame(); break;
	case 1: Screen = EScreen::Mail; MailPage = 0; Beep(1.2f); break;
	default: OnClosed.Broadcast(); break;
	}
}

FReply UMarsArcadeWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Time < 0.35f || InKeyEvent.IsRepeat())
	{
		return FReply::Handled(); // the E press that opened the console must not also pick a menu item
	}
	const bool bBack = Key == EKeys::Escape || Key == EKeys::BackSpace;
	const bool bOk = Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::E;
	switch (Screen)
	{
	case EScreen::Menu:
		if (bBack) { OnClosed.Broadcast(); }
		else if (Key == EKeys::W || Key == EKeys::Up) { MenuIndex = (MenuIndex + 2) % 3; Beep(1.0f); }
		else if (Key == EKeys::S || Key == EKeys::Down) { MenuIndex = (MenuIndex + 1) % 3; Beep(1.0f); }
		else if (bOk) { Select(MenuIndex); }
		else if (Key == EKeys::One) { Select(0); }
		else if (Key == EKeys::Two) { Select(1); }
		else if (Key == EKeys::Three) { Select(2); }
		break;
	case EScreen::Game:
		if (bBack) { EndGame(); }
		else if (Key == EKeys::A || Key == EKeys::Left) { bLeft = true; }
		else if (Key == EKeys::D || Key == EKeys::Right) { bRight = true; }
		break;
	case EScreen::GameOver:
		if (bBack) { Screen = EScreen::Menu; Beep(0.9f); }
		else if (bOk) { StartGame(); }
		break;
	case EScreen::Mail:
		if (bBack) { Screen = EScreen::Menu; Beep(0.9f); }
		else if (Key == EKeys::D || Key == EKeys::Right || bOk)
		{
			MailPage = FMath::Min(MailPage + 1, NumMails - 1);
			Beep(1.2f);
		}
		else if (Key == EKeys::A || Key == EKeys::Left) { MailPage = FMath::Max(MailPage - 1, 0); Beep(1.0f); }
		if (MailPage == NumMails - 1)
		{
			UMarsNarrativeDirector::Report(GetOwningPlayer(), TEXT("Routine_Mail"));
		}
		break;
	}
	return FReply::Handled();
}

FReply UMarsArcadeWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::A || Key == EKeys::Left) { bLeft = false; }
	if (Key == EKeys::D || Key == EKeys::Right) { bRight = false; }
	return FReply::Handled();
}

// ----------------------------------------------------------------------------
// Painting
// ----------------------------------------------------------------------------

int32 UMarsArcadeWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2D Size = Geo.GetLocalSize();
	// The cabinet's CRT fills your view: dark surround, slight phosphor bloom border.
	MarsUI::Box(Out, LayerId, Geo, FVector2D::ZeroVector, Size, FLinearColor(0.005f, 0.01f, 0.012f, 0.97f));
	switch (Screen)
	{
	case EScreen::Menu: PaintMenu(Out, LayerId + 1, Geo); break;
	case EScreen::Mail: PaintMail(Out, LayerId + 1, Geo); break;
	default: PaintGame(Out, LayerId + 1, Geo); break;
	}
	// Scanlines over everything.
	for (float Y = 0.0f; Y < Size.Y; Y += 4.0f)
	{
		MarsUI::Box(Out, LayerId + 8, Geo, FVector2D(0.0f, Y), FVector2D(Size.X, 1.0f), FLinearColor(0, 0, 0, 0.18f));
	}
	return LayerId + 9;
}

void UMarsArcadeWidget::PaintMenu(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo) const
{
	using namespace MarsUI;
	const FVector2D Size = Geo.GetLocalSize();
	const float CX = Size.X * 0.5f;
	TextCentered(Out, Layer, Geo, TEXT("ARES-IV  //  CREW REC CONSOLE"), FVector2D(CX, Size.Y * 0.16f), Mono(11, 300), AmberDim * 1.6f);
	TextCentered(Out, Layer, Geo, TEXT("OFF-DUTY. THE STATION CLOCK KEEPS RUNNING."), FVector2D(CX, Size.Y * 0.16f + 22.0f), Mono(8, 160), AmberDim * 1.3f);

	static const TCHAR* Items[3] = { TEXT("1   REGOLITH RUN"), TEXT("2   MAIL FROM EARTH"), TEXT("3   LOG OFF") };
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector2D P(CX - 170.0f, Size.Y * 0.34f + i * 56.0f);
		const bool bSel = i == MenuIndex;
		if (bSel)
		{
			Box(Out, Layer, Geo, P - FVector2D(14, 8), FVector2D(340, 42), Cyan * FLinearColor(1, 1, 1, 0.14f));
			Frame(Out, Layer + 1, Geo, P - FVector2D(14, 8), FVector2D(340, 42), Cyan, 1.5f);
		}
		Text(Out, Layer + 1, Geo, Items[i], P, Mono(16, 160), bSel ? FLinearColor::White : Cyan * 0.85f);
	}
	TextCentered(Out, Layer, Geo, FString::Printf(TEXT("REGOLITH RUN HIGH SCORE  %05d"), HighScore), FVector2D(CX, Size.Y * 0.34f + 190.0f), Mono(10, 200), Phosphor);
	TextCentered(Out, Layer, Geo, TEXT("W/S + ENTER  //  1-3  //  ESC LOG OFF"), FVector2D(CX, Size.Y * 0.86f), Mono(8, 160), AmberDim * 1.5f);
}

void UMarsArcadeWidget::PaintGame(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo) const
{
	using namespace MarsUI;
	const FVector2D Size = Geo.GetLocalSize();
	const FVector2D F = FieldSize(Size);
	FVector2D O = FieldOrigin(Size);
	if (Shake > 0.0f)
	{
		O += FVector2D(FMath::Sin(Time * 90.0f), FMath::Cos(Time * 77.0f)) * 6.0f * Shake;
	}
	auto ToScreen = [&](const FVector2D& P) { return O + FVector2D(P.X * F.X, P.Y * F.Y); };

	// Canyon floor + scrolling ripples.
	Box(Out, Layer, Geo, O, F, FLinearColor(0.16f, 0.06f, 0.025f, 1.0f));
	for (int32 i = 0; i < 14; ++i)
	{
		const float Y = FMath::Frac(i / 14.0f + Scroll) * F.Y;
		Box(Out, Layer + 1, Geo, O + FVector2D(F.X * 0.1f, Y), FVector2D(F.X * 0.8f, 2.0f), FLinearColor(0.3f, 0.12f, 0.05f, 0.6f));
	}
	// Canyon walls with jagged strata.
	for (int32 i = 0; i < 24; ++i)
	{
		const float Y = FMath::Frac(i / 24.0f + Scroll) * F.Y;
		const float JL = 0.06f + 0.03f * FMath::Abs(FMath::Sin(i * 1.7f));
		const float JR = 0.06f + 0.03f * FMath::Abs(FMath::Cos(i * 2.3f));
		Box(Out, Layer + 1, Geo, O + FVector2D(0, Y), FVector2D(F.X * JL, F.Y / 24.0f + 1.0f), FLinearColor(0.42f, 0.17f, 0.07f));
		Box(Out, Layer + 1, Geo, O + FVector2D(F.X * (1.0f - JR), Y), FVector2D(F.X * JR, F.Y / 24.0f + 1.0f), FLinearColor(0.42f, 0.17f, 0.07f));
	}

	// Entities.
	for (const FEntity& E : Entities)
	{
		const FVector2D C = ToScreen(E.Pos);
		const float R = E.Radius * F.X;
		if (E.Kind == 0)
		{
			Box(Out, Layer + 2, Geo, C - FVector2D(R, R * 0.8f), FVector2D(R * 2.0f, R * 1.6f), FLinearColor(0.28f, 0.22f, 0.2f));
			Box(Out, Layer + 3, Geo, C - FVector2D(R * 0.7f, R * 0.8f), FVector2D(R * 1.2f, R * 0.5f), FLinearColor(0.45f, 0.38f, 0.34f));
		}
		else if (E.Kind == 1)
		{
			const float Pulse = 0.7f + 0.3f * FMath::Sin(Time * 6.0f + E.Phase);
			TArray<FVector2f> Pts = { FVector2f(C + FVector2D(0, -R)), FVector2f(C + FVector2D(R, 0)), FVector2f(C + FVector2D(0, R)), FVector2f(C + FVector2D(-R, 0)), FVector2f(C + FVector2D(0, -R)) };
			Lines(Out, Layer + 3, Geo, Pts, FLinearColor(0.5f, 0.95f, 1.0f) * Pulse, 3.0f);
		}
		else
		{
			for (int32 k = 0; k < 4; ++k)
			{
				const float A = Time * 7.0f + k * 1.57f;
				const FVector2D Off(FMath::Cos(A) * R * (0.4f + 0.15f * k), FMath::Sin(A) * R * 0.3f - k * R * 0.35f);
				Box(Out, Layer + 3, Geo, C + Off - FVector2D(R * 0.35f, R * 0.2f), FVector2D(R * 0.7f, R * 0.4f), FLinearColor(0.75f, 0.5f, 0.3f, 0.65f));
			}
		}
	}

	// Rover (blinks while the hull plate re-seats).
	if (Invuln <= 0.0f || FMath::Frac(Time * 10.0f) < 0.5f)
	{
		const FVector2D C = ToScreen(FVector2D(RoverX, 0.86f));
		const float W = F.X * 0.07f, H = F.X * 0.1f;
		for (int32 sx = -1; sx <= 1; sx += 2)
		{
			for (int32 sy = -1; sy <= 1; sy += 2)
			{
				Box(Out, Layer + 4, Geo, C + FVector2D(sx * W * 0.62f - W * 0.18f, sy * H * 0.32f - H * 0.14f), FVector2D(W * 0.36f, H * 0.28f), FLinearColor(0.08f, 0.08f, 0.09f));
			}
		}
		Box(Out, Layer + 5, Geo, C - FVector2D(W * 0.5f, H * 0.5f), FVector2D(W, H), FLinearColor(0.85f, 0.86f, 0.88f));
		Box(Out, Layer + 6, Geo, C - FVector2D(W * 0.3f, H * 0.42f), FVector2D(W * 0.6f, H * 0.25f), Cyan * 0.8f);
		Box(Out, Layer + 6, Geo, C + FVector2D(-W * 0.5f, H * 0.2f), FVector2D(W, H * 0.12f), Amber);
	}
	Frame(Out, Layer + 6, Geo, O, F, Cyan * FLinearColor(1, 1, 1, 0.6f), 2.0f);

	// Readouts.
	const FVector2D L(O.X - 230.0f, O.Y);
	Text(Out, Layer + 6, Geo, TEXT("REGOLITH RUN"), L, Mono(13, 200), Amber);
	Text(Out, Layer + 6, Geo, FString::Printf(TEXT("SCORE  %05d"), Score), L + FVector2D(0, 40), Mono(12, 120), Phosphor);
	Text(Out, Layer + 6, Geo, FString::Printf(TEXT("HIGH   %05d"), FMath::Max(HighScore, Score)), L + FVector2D(0, 64), Mono(10, 120), AmberDim * 1.6f);
	Text(Out, Layer + 6, Geo, FString::Printf(TEXT("DIST   %.2f km"), Distance / 100.0f), L + FVector2D(0, 96), Mono(10, 120), Cyan);
	Text(Out, Layer + 6, Geo, FString::Printf(TEXT("ICE    %d"), Ice), L + FVector2D(0, 118), Mono(10, 120), Cyan);
	Text(Out, Layer + 6, Geo, TEXT("HULL"), L + FVector2D(0, 150), Mono(10, 120), AmberDim * 1.6f);
	for (int32 i = 0; i < 3; ++i)
	{
		Box(Out, Layer + 6, Geo, L + FVector2D(60.0f + i * 26.0f, 152.0f), FVector2D(20.0f, 12.0f), i < Hull ? Phosphor : Alarm * 0.35f);
	}
	Text(Out, Layer + 6, Geo, TEXT("A/D  STEER"), L + FVector2D(0, 200), Mono(8, 120), AmberDim * 1.4f);
	Text(Out, Layer + 6, Geo, TEXT("ICE  +50"), L + FVector2D(0, 216), Mono(8, 120), AmberDim * 1.4f);
	Text(Out, Layer + 6, Geo, TEXT("ESC  QUIT"), L + FVector2D(0, 232), Mono(8, 120), AmberDim * 1.4f);

	if (Screen == EScreen::GameOver)
	{
		const FVector2D C(Size.X * 0.5f, Size.Y * 0.4f);
		Box(Out, Layer + 7, Geo, C - FVector2D(220, 30), FVector2D(440, 150), FLinearColor(0, 0, 0, 0.85f));
		Frame(Out, Layer + 7, Geo, C - FVector2D(220, 30), FVector2D(440, 150), Alarm, 2.0f);
		TextCentered(Out, Layer + 7, Geo, TEXT("ROVER SIGNAL LOST"), C - FVector2D(0, 14), Mono(16, 200), Alarm);
		TextCentered(Out, Layer + 7, Geo, FString::Printf(TEXT("SCORE %05d"), Score), C + FVector2D(0, 24), Mono(12, 160), Phosphor);
		if (bNewHigh)
		{
			TextCentered(Out, Layer + 7, Geo, TEXT("NEW HIGH SCORE - SORRY, CAPTAIN OKAFOR"), C + FVector2D(0, 50), Mono(9, 160), Amber);
		}
		TextCentered(Out, Layer + 7, Geo, TEXT("ENTER  RETRY     ESC  MENU"), C + FVector2D(0, 84), Mono(9, 160), Cyan);
	}
}

void UMarsArcadeWidget::PaintMail(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geo) const
{
	using namespace MarsUI;
	const FVector2D Size = Geo.GetLocalSize();
	const FMail& M = Mails[FMath::Clamp(MailPage, 0, NumMails - 1)];
	const FVector2D P(Size.X * 0.5f - 380.0f, Size.Y * 0.1f);
	Box(Out, Layer, Geo, P - FVector2D(24, 20), FVector2D(808, Size.Y * 0.8f), FLinearColor(0.02f, 0.035f, 0.04f, 0.95f));
	Frame(Out, Layer + 1, Geo, P - FVector2D(24, 20), FVector2D(808, Size.Y * 0.8f), Cyan * FLinearColor(1, 1, 1, 0.6f), 1.5f);
	Text(Out, Layer + 1, Geo, FString::Printf(TEXT("PERSONAL MAIL  %d / %d   (last supply-drop sync, Sol -3)"), MailPage + 1, NumMails), P, Mono(9, 160), AmberDim * 1.6f);
	Text(Out, Layer + 1, Geo, FString::Printf(TEXT("FROM:  %s"), M.From), P + FVector2D(0, 28), Mono(10, 80), Cyan);
	Text(Out, Layer + 1, Geo, FString::Printf(TEXT("RE:    %s"), M.Subject), P + FVector2D(0, 48), Mono(10, 80), Cyan);
	Box(Out, Layer + 1, Geo, P + FVector2D(0, 72), FVector2D(760, 1.5f), Cyan * FLinearColor(1, 1, 1, 0.4f));
	Wrap(Out, Layer + 1, Geo, M.Body, P + FVector2D(0, 86), 88, Mono(10, 40), MailPage == NumMails - 1 ? Amber : Phosphor, 18.0f);
	TextCentered(Out, Layer + 1, Geo, TEXT("A / D  PREV / NEXT      ESC  BACK"), FVector2D(Size.X * 0.5f, Size.Y * 0.86f), Mono(8, 160), AmberDim * 1.5f);
}
