#include "Audio/AriaVoiceComponent.h"

#include "MarsSurvival.h"
#include "Audio/MarsProceduralSynth.h"
#include "Audio/MarsSpeechEngine.h"
#include "Core/MarsNarrativeDirector.h"
#include "Core/MarsUserSettings.h"
#include "Async/Async.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"

namespace
{
	using EKind = FMarsPhoneme::EKind;

	FMarsPhoneme Make(EKind Kind, float F1, float F2, float F3, float Dur, float Pitch, float Gain = 1.0f)
	{
		FMarsPhoneme P;
		P.Kind = Kind; P.F1 = F1; P.F2 = F2; P.F3 = F3; P.Duration = Dur; P.Pitch = Pitch; P.Gain = Gain;
		return P;
	}

	FString SpellNumber(TCHAR C)
	{
		static const TCHAR* Words[] = { TEXT("ZERO"), TEXT("WUN"), TEXT("TOO"), TEXT("THREE"), TEXT("FOR"), TEXT("FIVE"), TEXT("SIKS"), TEXT("SEVEN"), TEXT("AIT"), TEXT("NINER") };
		return Words[C - TEXT('0')];
	}

	/** Classic synth: uppercase, numbers spelled out, symbols to words, punctuation kept as pause markers. */
	FString NormaliseClassic(FString Text, int32 MaxChars)
	{
		Text.ReplaceInline(TEXT("A.R.I.A.:"), TEXT(""));
		Text.ReplaceInline(TEXT("A.R.I.A."), TEXT("ARIA"));
		Text.ReplaceInline(TEXT("%"), TEXT(" PERCENT"));
		Text.ReplaceInline(TEXT("mSv"), TEXT(" MILLISIEVERT"));
		Text.ReplaceInline(TEXT("kPa"), TEXT(" KILOPASCAL"));
		Text.ReplaceInline(TEXT("ppm"), TEXT(" P P M"));
		Text.ReplaceInline(TEXT("CO2"), TEXT("C O TWO"));
		Text.ReplaceInline(TEXT("MetHb"), TEXT("MET HEMOGLOBIN"));
		Text = Text.ToUpper();
		if (Text.Len() > MaxChars)
		{
			int32 Cut = MaxChars;
			for (int32 i = MaxChars; i > MaxChars / 2; --i)
			{
				if (Text[i] == TEXT('.')) { Cut = i + 1; break; }
			}
			Text = Text.Left(Cut);
		}
		FString Out;
		for (int32 i = 0; i < Text.Len(); ++i)
		{
			const TCHAR C = Text[i];
			if (FChar::IsDigit(C))
			{
				Out += TEXT(" ") + SpellNumber(C) + TEXT(" ");
			}
			else if (C == TEXT('.') && i + 1 < Text.Len() && FChar::IsDigit(Text[i + 1]))
			{
				Out += TEXT(" POINT ");
			}
			else
			{
				Out.AppendChar(C);
			}
		}
		return Out;
	}

	/** Strip the HUD speaker tag; key for the "said that recently" check. */
	FString CleanLine(const FString& Text)
	{
		FString T = Text;
		T.ReplaceInline(TEXT("A.R.I.A.:"), TEXT(""));
		return T.TrimStartAndEnd();
	}
}

UAriaVoiceComponent::UAriaVoiceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.05f;
	// Keeps talking while the game is paused (pause menu over a story line).
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

UMarsProceduralSynth* UAriaVoiceComponent::GetSynth() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UMarsProceduralSynth>() : nullptr;
}

bool UAriaVoiceComponent::IsSynthBusy() const
{
	const UMarsProceduralSynth* Synth = GetSynth();
	return Synth && Synth->IsSpeaking() && FPlatformTime::Seconds() < PlayingUntil + 1.0;
}

bool UAriaVoiceComponent::IsSpeaking() const
{
	return bRendering || Queue.Num() > 0 || IsSynthBusy();
}

void UAriaVoiceComponent::Speak(const FString& Text, EAriaLinePriority Priority)
{
	FLine Line;
	Line.Text = CleanLine(Text);
	Line.Priority = Priority;
	Line.bAria = true;
	Line.PitchHintHz = BasePitchHz;
	Enqueue(MoveTemp(Line));
}

void UAriaVoiceComponent::SpeakAs(const FString& Text, float PitchHintHz)
{
	FLine Line;
	Line.Text = CleanLine(Text);
	Line.Priority = EAriaLinePriority::Normal;
	Line.bAria = false;
	Line.PitchHintHz = PitchHintHz;
	Enqueue(MoveTemp(Line));
}

void UAriaVoiceComponent::StopAll()
{
	Queue.Reset();
	++RenderSerial;          // a render still in flight is dropped when it lands
	bRendering = false;
	if (UMarsProceduralSynth* Synth = GetSynth())
	{
		Synth->StopSpeech();
	}
}

void UAriaVoiceComponent::Enqueue(FLine&& Line)
{
	if (!bVoiceEnabled || Line.Text.IsEmpty() || FMarsUserSettings::Get().AriaVoiceStyle == 3)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	for (auto It = RecentLines.CreateIterator(); It; ++It)
	{
		if (Now - It.Value() > 45.0)
		{
			It.RemoveCurrent();
		}
	}
	// The same words twice in a row is exactly what makes a station computer grating.
	if (Line.Priority != EAriaLinePriority::Urgent && RecentLines.Contains(Line.Text))
	{
		return;
	}
	RecentLines.Add(Line.Text, Now);

	const bool bBusy = IsSpeaking();
	switch (Line.Priority)
	{
	case EAriaLinePriority::Low:
		if (bBusy)
		{
			return; // routine status never waits in line
		}
		Queue.Add(MoveTemp(Line));
		break;
	case EAriaLinePriority::Normal:
		Queue.RemoveAll([](const FLine& L) { return L.Priority == EAriaLinePriority::Low; });
		Queue.Add(MoveTemp(Line));
		while (Queue.Num() > 3)
		{
			Queue.RemoveAt(0); // never let a backlog build: drop the stalest line
		}
		break;
	case EAriaLinePriority::Urgent:
		Queue.RemoveAll([](const FLine& L) { return L.Priority == EAriaLinePriority::Low; });
		Queue.Insert(MoveTemp(Line), 0);
		if (PlayingPriority != EAriaLinePriority::Urgent || bRendering)
		{
			// Cut routine speech now; the reply is what the player is waiting for.
			++RenderSerial;
			bRendering = false;
			if (UMarsProceduralSynth* Synth = GetSynth())
			{
				Synth->StopSpeech();
			}
		}
		break;
	}
	SetComponentTickEnabled(true);
}

void UAriaVoiceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bRendering && Queue.Num() > 0 && !IsSynthBusy())
	{
		StartNext();
	}
}

void UAriaVoiceComponent::StartNext()
{
	if (Queue.Num() == 0)
	{
		return;
	}
	// While a crew recording plays, A.R.I.A. waits for it to finish (unless it is urgent).
	int32 Index = 0;
	const UMarsNarrativeDirector* Story = UMarsNarrativeDirector::Get(this);
	if (Story && Story->GetAudioLog().bActive)
	{
		Index = Queue.IndexOfByPredicate([](const FLine& L) { return !L.bAria || L.Priority == EAriaLinePriority::Urgent; });
		if (Index == INDEX_NONE)
		{
			return;
		}
	}
	const FLine Line = Queue[Index];
	Queue.RemoveAt(Index);
	PlayingPriority = Line.Priority;

	const FMarsUserSettings& S = FMarsUserSettings::Get();
	if (S.AriaVoiceStyle == 2)
	{
		SpeakClassic(Line.Text, Line.bAria ? BasePitchHz : Line.PitchHintHz);
		return;
	}

	FMarsSpeechRequest Request;
	Request.Text = Line.Text;
	Request.Rate = S.AriaVoiceRate * 2;
	if (Line.bAria)
	{
		// A.R.I.A.: the default feminine profile is rich, warm and confident - lower and fuller in the chest (a
		// deeper pitch plus a slightly slower playback that lowers the whole vocal tract), a little breathy and
		// close, relaxed in rhythm, every sentence with its own expressive intonation, mixed as a voice in the
		// room rather than over a radio. (Pauses and lengthened phrase endings slow her on their own, so the base
		// rate only drops one step.)
		Request.bFemale = S.AriaVoiceStyle == 1;
		Request.PreferredVoice = Request.bFemale ? TEXT("Zira") : TEXT("David");
		Request.Pitch = Request.bFemale ? -3 : -2;
		Request.Rate -= 1;
		Request.bWarm = Request.bFemale;
		Request.Expressiveness = Request.bFemale ? 1.0f : 0.7f;
		Request.Depth = Request.bFemale ? 0.6f : 0.2f;
		Request.Breathiness = Request.bFemale ? 0.5f : 0.0f;
	}
	else
	{
		// Crew logs: gender and pitch from the recorded voice's register; people on a recorder breathe too.
		Request.bFemale = Line.PitchHintHz >= 130.0f;
		Request.PreferredVoice = Request.bFemale ? TEXT("Zira") : TEXT("Mark");
		const float Centre = Request.bFemale ? 145.0f : 105.0f;
		Request.Pitch = FMath::Clamp(FMath::RoundToInt((Line.PitchHintHz - Centre) / 5.0f), -6, 6);
		Request.Expressiveness = 0.6f;
	}
	Request.Seed = static_cast<uint32>(FMath::Rand()) * 2654435761u + RenderSerial + 1u;

	bRendering = true;
	const uint32 Serial = ++RenderSerial;
	TWeakObjectPtr<UAriaVoiceComponent> WeakThis(this);
	Async(EAsyncExecution::ThreadPool, [WeakThis, Serial, Request, Line]()
	{
		TArray<float> Pcm;
		int32 Rate = 22050;
		const bool bOk = MarsSpeech::Render(Request, Pcm, Rate);
		AsyncTask(ENamedThreads::GameThread, [WeakThis, Serial, Pcm = MoveTemp(Pcm), Rate, Line, bOk]() mutable
		{
			if (UAriaVoiceComponent* Self = WeakThis.Get())
			{
				Self->OnRendered(Serial, MoveTemp(Pcm), Rate, Line, bOk);
			}
		});
	});
}

void UAriaVoiceComponent::OnRendered(uint32 Serial, TArray<float>&& Pcm, int32 SampleRate, const FLine& Line, bool bOk)
{
	if (Serial != RenderSerial)
	{
		return; // cut off (StopAll / urgent line) while it was rendering
	}
	bRendering = false;
	UMarsProceduralSynth* Synth = GetSynth();
	if (!Synth)
	{
		return;
	}
	if (bOk && Pcm.Num() > 0)
	{
		const float Seconds = Pcm.Num() / static_cast<float>(FMath::Max(SampleRate, 1));
		PlayingUntil = FPlatformTime::Seconds() + Seconds + 0.4;
		UE_LOG(LogMarsSurvival, Log, TEXT("A.R.I.A. voice: %.1f s of speech (%s): %s"), Seconds, Line.bAria ? TEXT("A.R.I.A.") : TEXT("log"), *Line.Text.Left(60));
		// The warm A.R.I.A. profile is in the room with you; the clear male one is a little "on the comm";
		// the crew logs are old recordings, so more so.
		const bool bWarm = Line.bAria && FMarsUserSettings::Get().AriaVoiceStyle == 1;
		Synth->QueueSpeechPCM(MoveTemp(Pcm), SampleRate, bWarm ? 0.0f : (Line.bAria ? 0.22f : 0.6f), bWarm ? 1.0f : 0.0f);
	}
	else
	{
		SpeakClassic(Line.Text, Line.bAria ? BasePitchHz : Line.PitchHintHz);
	}
}

void UAriaVoiceComponent::SpeakClassic(const FString& Text, float PitchHz)
{
	UMarsProceduralSynth* Synth = GetSynth();
	if (!Synth)
	{
		return;
	}

	const FString Clean = NormaliseClassic(Text, MaxCharacters);
	const float Sixteenth = 60.0f / FMath::Max(CadenceBpm, 40.0f) / 4.0f;

	TArray<FMarsPhoneme> Out;
	float Clock = 0.0f;
	auto Push = [&](const FMarsPhoneme& P) { Out.Add(P); Clock += P.Duration; };
	auto PadToGrid = [&]()
	{
		// Rhythmic cadence: every word starts on the next 16th-note boundary.
		const float Next = FMath::CeilToFloat(Clock / Sixteenth - 0.001f) * Sixteenth;
		if (Next - Clock > 0.001f)
		{
			Push(Make(EKind::Silence, 500, 1500, 2500, Next - Clock, PitchHz));
		}
	};

	TArray<FString> Words;
	Clean.ParseIntoArrayWS(Words);
	for (int32 w = 0; w < Words.Num(); ++w)
	{
		FString Word = Words[w];
		const bool bSentenceEnd = Word.EndsWith(TEXT(".")) || Word.EndsWith(TEXT("!")) || Word.EndsWith(TEXT("?"));
		const bool bComma = Word.EndsWith(TEXT(",")) || Word.EndsWith(TEXT(";")) || Word.EndsWith(TEXT(":"));
		const float Pitch = PitchHz * (bSentenceEnd ? 0.86f : 1.0f) * (w % 4 == 3 ? 0.97f : 1.0f);

		PadToGrid();
		for (int32 i = 0; i < Word.Len(); ++i)
		{
			const TCHAR C = Word[i];
			const TCHAR Next = i + 1 < Word.Len() ? Word[i + 1] : TEXT(' ');
			switch (C)
			{
			case 'A': Push(Make(EKind::Vowel, 760, 1250, 2550, 0.12f, Pitch)); break;
			case 'E': Push(Make(EKind::Vowel, 520, 1850, 2500, 0.10f, Pitch)); break;
			case 'I': Push(Make(EKind::Vowel, 320, 2250, 2950, 0.10f, Pitch)); break;
			case 'O': Push(Make(EKind::Vowel, 520, 900, 2400, 0.13f, Pitch)); break;
			case 'U': Push(Make(EKind::Vowel, 340, 820, 2300, 0.11f, Pitch)); break;
			case 'Y': Push(Make(EKind::Vowel, 300, 2200, 2900, 0.08f, Pitch)); break;
			case 'L': Push(Make(EKind::Vowel, 360, 1150, 2600, 0.06f, Pitch, 0.7f)); break;
			case 'R': Push(Make(EKind::Vowel, 430, 1250, 1650, 0.06f, Pitch, 0.7f)); break;
			case 'W': Push(Make(EKind::Vowel, 300, 700, 2200, 0.06f, Pitch, 0.7f)); break;
			case 'M': Push(Make(EKind::Nasal, 260, 1100, 2400, 0.07f, Pitch)); break;
			case 'N': Push(Make(EKind::Nasal, 280, 1600, 2600, 0.06f, Pitch)); break;
			case 'S': case 'Z': case 'C': case 'X':
				if (C == 'S' && Next == 'H') { Push(Make(EKind::Fricative, 2200, 3000, 4000, 0.09f, Pitch, 0.8f)); ++i; }
				else { Push(Make(EKind::Fricative, 3800, 5200, 6500, 0.08f, Pitch, 0.7f)); }
				break;
			case 'F': case 'V': Push(Make(EKind::Fricative, 1600, 3200, 5000, 0.07f, Pitch, 0.5f)); break;
			case 'T':
				if (Next == 'H') { Push(Make(EKind::Fricative, 1800, 3400, 5200, 0.07f, Pitch, 0.4f)); ++i; }
				else { Push(Make(EKind::Plosive, 400, 1800, 3500, 0.05f, Pitch, 0.9f)); }
				break;
			case 'P': case 'B': case 'D': case 'K': case 'G': case 'Q': case 'J':
				Push(Make(EKind::Plosive, 400, 1500, 3000, 0.05f, Pitch, 0.8f)); break;
			case 'H': Push(Make(EKind::Breath, 600, 1400, 2500, 0.05f, Pitch)); break;
			default: break;
			}
		}
		if (bSentenceEnd)
		{
			Push(Make(EKind::Silence, 500, 1500, 2500, Sixteenth * 3.0f, PitchHz));
		}
		else if (bComma)
		{
			Push(Make(EKind::Silence, 500, 1500, 2500, Sixteenth * 1.5f, PitchHz));
		}
	}

	PlayingUntil = FPlatformTime::Seconds() + Clock + 1.3; // + the synth's release tail
	Synth->QueueSpeech(MoveTemp(Out));
}
