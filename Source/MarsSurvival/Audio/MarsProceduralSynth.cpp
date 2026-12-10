#include "Audio/MarsProceduralSynth.h"

namespace
{
	constexpr float TwoPi = 6.28318530718f;

	FORCEINLINE float OnePole(float& State, float In, float Coef) { State += Coef * (In - State); return State; }
	FORCEINLINE float Env(float T, float Attack, float Decay) { return T < Attack ? T / FMath::Max(Attack, 1e-4f) : FMath::Exp(-(T - Attack) * Decay); }
	FORCEINLINE float SoftClip(float X) { return FMath::Clamp(X * (27.0f + X * X) / (27.0f + 9.0f * X * X), -1.0f, 1.0f); }
	FORCEINLINE float Svf(float& Low, float& Band, float In, float Fc, float Q, float SR)
	{
		const float F = 2.0f * FMath::Sin(PI * FMath::Min(Fc, SR * 0.24f) / SR);
		Low += F * Band;
		const float High = In - Low - Q * Band;
		Band += F * High;
		return Band;
	}
	FORCEINLINE float Saw(float& Phase, float Freq, float Dt) { Phase += Freq * Dt; Phase -= FMath::FloorToFloat(Phase); return Phase * 2.0f - 1.0f; }
	FORCEINLINE float MidiToHz(float Note) { return 440.0f * FMath::Pow(2.0f, (Note - 69.0f) / 12.0f); }
}

// ----------------------------------------------------------------------------
// Reverb building blocks (Freeverb-style)
// ----------------------------------------------------------------------------

float UMarsProceduralSynth::FComb::Process(float In, float Feedback, float Damp)
{
	if (Buffer.Num() == 0)
	{
		return 0.0f;
	}
	const float Out = Buffer[Index];
	Store = Out * (1.0f - Damp) + Store * Damp;
	Buffer[Index] = In + Store * Feedback;
	Index = (Index + 1) % Buffer.Num();
	return Out;
}

float UMarsProceduralSynth::FAllPass::Process(float In)
{
	if (Buffer.Num() == 0)
	{
		return In;
	}
	const float Buffered = Buffer[Index];
	Buffer[Index] = In + Buffered * 0.5f;
	Index = (Index + 1) % Buffer.Num();
	return Buffered - In;
}

UMarsProceduralSynth::UMarsProceduralSynth(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	NumChannels = 2;
	bAutoActivate = true;
	bIsUISound = true; // keep playing while the game is paused (menus, briefing)
	for (std::atomic<float>& B : Bands)
	{
		B.store(0.0f);
	}
}

bool UMarsProceduralSynth::Init(int32& SampleRate)
{
	NumChannels = 2;
	SR = static_cast<float>(SampleRate > 0 ? SampleRate : 48000);
	Voices.Reserve(48);

	// Freeverb tunings (samples @44.1 kHz), scaled to the device rate; R channel offset for width.
	const int32 CombTune[4] = { 1557, 1617, 1491, 1422 };
	const int32 AllTune[2] = { 556, 441 };
	const float Scale = SR / 44100.0f * 1.25f; // a bit larger room
	for (int32 i = 0; i < 4; ++i)
	{
		CombsL[i].Buffer.Init(0.0f, FMath::RoundToInt(CombTune[i] * Scale));
		CombsR[i].Buffer.Init(0.0f, FMath::RoundToInt((CombTune[i] + 23) * Scale));
	}
	for (int32 i = 0; i < 2; ++i)
	{
		AllPassL[i].Buffer.Init(0.0f, FMath::RoundToInt(AllTune[i] * Scale));
		AllPassR[i].Buffer.Init(0.0f, FMath::RoundToInt((AllTune[i] + 23) * Scale));
	}
	return true;
}

float UMarsProceduralSynth::NoiseFrom(uint32& State)
{
	State ^= State << 13;
	State ^= State >> 17;
	State ^= State << 5;
	return (State & 0xFFFFFF) / 8388607.5f - 1.0f;
}

float UMarsProceduralSynth::Noise()
{
	return NoiseFrom(RngState);
}

// ----------------------------------------------------------------------------
// Game-thread API
// ----------------------------------------------------------------------------

void UMarsProceduralSynth::Trigger(EMarsSynthEvent Event, float Gain, float Pan, float Param)
{
	const uint32 Seed = FMath::Rand() | 1u;
	// Nothing physical sounds the same twice: every one-shot gets its own playback speed (pitch and length) and
	// level. Small mechanical sounds move most; UI tones barely move; timed cues (hisses, rumbles, alarms, drones)
	// keep their exact length because gameplay is synced to them.
	float Spread = 0.0f;
	float GainSpread = 0.0f;
	switch (Event)
	{
	case EMarsSynthEvent::Footstep:           Spread = 0.08f; GainSpread = 0.22f; break;
	case EMarsSynthEvent::UIBeep:             Spread = 0.012f; GainSpread = 0.08f; break;
	case EMarsSynthEvent::Ratchet:
	case EMarsSynthEvent::DryFire:            Spread = 0.07f; GainSpread = 0.15f; break;
	case EMarsSynthEvent::Gunshot:            Spread = 0.05f; GainSpread = 0.1f; break;
	case EMarsSynthEvent::BulletImpactMetal:
	case EMarsSynthEvent::BulletImpactSoft:   Spread = 0.1f; GainSpread = 0.2f; break;
	case EMarsSynthEvent::DoorSlide:
	case EMarsSynthEvent::DoorSlam:           Spread = 0.05f; GainSpread = 0.12f; break;
	case EMarsSynthEvent::HydraulicSqueak:    Spread = 0.1f; GainSpread = 0.2f; break;
	case EMarsSynthEvent::HullGroan:          Spread = 0.12f; GainSpread = 0.15f; break;
	case EMarsSynthEvent::CherenkovZap:       Spread = 0.12f; GainSpread = 0.2f; break;
	case EMarsSynthEvent::PhantomKnock:
	case EMarsSynthEvent::PhantomFootsteps:
	case EMarsSynthEvent::PhantomScrape:
	case EMarsSynthEvent::WetClicks:          Spread = 0.08f; GainSpread = 0.15f; break;
	case EMarsSynthEvent::DrillGrind:         Spread = 0.06f; GainSpread = 0.1f; break;
	case EMarsSynthEvent::LandingThud:        Spread = 0.06f; GainSpread = 0.12f; break;
	case EMarsSynthEvent::SwitchClick:        Spread = 0.04f; GainSpread = 0.1f; break;
	default: break;
	}
	const float Rate = 1.0f + FMath::FRandRange(-Spread, Spread);
	const float GainMul = 1.0f + FMath::FRandRange(-GainSpread, GainSpread * 0.5f);
	const float Var = FMath::FRand();
	SynthCommand([this, Event, Gain, Pan, Param, Seed, Rate, GainMul, Var]()
	{
		if (Voices.Num() >= 48)
		{
			Voices.RemoveAt(0);
		}
		FVoice V;
		V.Type = Event;
		V.Gain = Gain * GainMul;
		V.Pan = FMath::Clamp(Pan, -1.0f, 1.0f);
		V.Param = Param;
		V.Seed = Seed;
		V.Rate = Rate;
		V.Var = Var;
		switch (Event)
		{
		case EMarsSynthEvent::Gunshot:            V.Duration = 0.9f; break;
		case EMarsSynthEvent::BulletImpactMetal:  V.Duration = 0.9f; break;
		case EMarsSynthEvent::BulletImpactSoft:   V.Duration = 0.25f; break;
		case EMarsSynthEvent::DryFire:            V.Duration = 0.05f; break;
		case EMarsSynthEvent::HullGroan:          V.Duration = 3.2f; break;
		case EMarsSynthEvent::AirlockHiss:        V.Duration = FMath::Max(Param, 1.0f); break;
		case EMarsSynthEvent::PhantomFootsteps:   V.Duration = 3.4f; break;
		case EMarsSynthEvent::PhantomKnock:       V.Duration = 2.2f; break;
		case EMarsSynthEvent::PhantomScrape:      V.Duration = 2.6f; break;
		case EMarsSynthEvent::PhantomWhisper:     V.Duration = 1.8f; break;
		case EMarsSynthEvent::PhantomRadioVoice:  V.Duration = 3.0f; break;
		case EMarsSynthEvent::CherenkovZap:       V.Duration = 0.14f; break;
		case EMarsSynthEvent::UIBeep:             V.Duration = 0.09f; break;
		case EMarsSynthEvent::Footstep:           V.Duration = Param > 1.5f ? 0.5f : 0.24f; break;   // metal rings on
		case EMarsSynthEvent::LandingThud:        V.Duration = 0.65f; break;
		case EMarsSynthEvent::SwitchClick:        V.Duration = 0.22f; break;
		case EMarsSynthEvent::PaperRustle:        V.Duration = 0.6f; break;
		case EMarsSynthEvent::Ratchet:            V.Duration = 0.04f; break;
		case EMarsSynthEvent::SealantHiss:        V.Duration = 0.4f; break;
		case EMarsSynthEvent::LeakBurst:          V.Duration = 1.5f; break;
		case EMarsSynthEvent::PhantomShriek:      V.Duration = 1.1f; break;
		case EMarsSynthEvent::ShuttleRumble:      V.Duration = FMath::Max(Param, 2.0f); break;
		case EMarsSynthEvent::WetClicks:          V.Duration = 1.8f; break;
		case EMarsSynthEvent::HelmetRasp:         V.Duration = 5.0f; break;
		case EMarsSynthEvent::DreadDrone:         V.Duration = 9.0f; break;
		case EMarsSynthEvent::DoorSlide:          V.Duration = 1.1f; break;
		case EMarsSynthEvent::DoorSlam:           V.Duration = 0.9f; break;
		case EMarsSynthEvent::BreachWhistle:      V.Duration = 1.9f; break;
		case EMarsSynthEvent::BreachAlarm:        V.Duration = 2.6f; break;
		case EMarsSynthEvent::HydraulicSqueak:    V.Duration = 0.55f; break;
		case EMarsSynthEvent::DrillGrind:         V.Duration = 1.0f; break;
		}
		Voices.Add(V);
	});
}

void UMarsProceduralSynth::SetMusicPCM(TArray<float>&& InterleavedStereo, int32 SourceSampleRate)
{
	TSharedPtr<TArray<float>> Data = MakeShared<TArray<float>>(MoveTemp(InterleavedStereo));
	SynthCommand([this, Data, SourceSampleRate]()
	{
		MusicPCM = MoveTemp(*Data);
		MusicSourceRate = FMath::Max(SourceSampleRate, 8000);
		MusicPos = 0.0;
	});
}

void UMarsProceduralSynth::SetMusicTarget(float Gain, float FadeSeconds)
{
	MusicTarget.store(FMath::Clamp(Gain, 0.0f, 1.5f));
	MusicFade.store(FMath::Max(FadeSeconds, 0.05f));
}

void UMarsProceduralSynth::GetMusicBands(float OutBands[8]) const
{
	for (int32 i = 0; i < 8; ++i)
	{
		OutBands[i] = Bands[i].load();
	}
}

void UMarsProceduralSynth::QueueSpeech(TArray<FMarsPhoneme>&& Phonemes)
{
	TSharedPtr<TArray<FMarsPhoneme>> Data = MakeShared<TArray<FMarsPhoneme>>(MoveTemp(Phonemes));
	bSpeaking.store(Data->Num() > 0);
	SynthCommand([this, Data]()
	{
		SpeechPCM.Reset();
		SpeechQueue = MoveTemp(*Data);
		SpeechIndex = 0;
		PhonemeTime = 0.0f;
		BeatTime = 0.0f;
	});
}

void UMarsProceduralSynth::QueueSpeechPCM(TArray<float>&& Mono, int32 SourceRate, float Radio01, float Warmth01)
{
	TSharedPtr<TArray<float>> Data = MakeShared<TArray<float>>(MoveTemp(Mono));
	bSpeaking.store(Data->Num() > 0);
	SynthCommand([this, Data, SourceRate, Radio01, Warmth01]()
	{
		SpeechWarmth = FMath::Clamp(Warmth01, 0.0f, 1.0f);
		PcmLowBody = 0.0f;
		PcmSoftTop = 0.0f;
		if (PcmRoom.Num() != 4096)
		{
			PcmRoom.SetNumZeroed(4096);
		}
		else
		{
			FMemory::Memzero(PcmRoom.GetData(), PcmRoom.Num() * sizeof(float));
		}
		PcmRoomPos = 0;
		SpeechQueue.Reset();
		SpeechIndex = 0;
		SpeechTail = 0.0f;
		SpeechPCM = MoveTemp(*Data);
		SpeechPCMPos = 0.0;
		SpeechPCMStep = static_cast<double>(FMath::Max(SourceRate, 8000)) / FMath::Max(SR, 8000.0f);
		SpeechRadio = FMath::Clamp(Radio01, 0.0f, 1.0f);
		PcmTime = 0.0f;
		PcmTail = 0.0f;
	});
}

void UMarsProceduralSynth::StopSpeech()
{
	bSpeaking.store(false);
	SynthCommand([this]()
	{
		SpeechPCM.Reset();
		SpeechQueue.Reset();
		SpeechIndex = 0;
		SpeechTail = 0.0f;
		PcmTail = 0.0f;
	});
}

// ----------------------------------------------------------------------------
// One-shot voices
// ----------------------------------------------------------------------------

float UMarsProceduralSynth::RenderVoice(FVoice& V, float Dt)
{
	Dt *= V.Rate;   // per-trigger playback speed (see Trigger)
	const float T = V.Time;
	float Out = 0.0f;

	switch (V.Type)
	{
	case EMarsSynthEvent::Gunshot:
	{
		const float N = NoiseFrom(V.Seed);
		const float Crack = (N - OnePole(V.Lp, N, 0.08f)) * FMath::Exp(-T * 60.0f) * 1.2f;
		V.Phase += TwoPi * (55.0f + 240.0f * FMath::Exp(-T * 45.0f)) * Dt;
		const float Thump = FMath::Sin(V.Phase) * FMath::Exp(-T * 14.0f) * 0.9f;
		V.Phase2 += TwoPi * 2350.0f * Dt;
		const float Ring = FMath::Sin(V.Phase2) * FMath::Exp(-T * 30.0f) * 0.12f;
		const float Tail = OnePole(V.Lp2, N, 0.03f) * FMath::Exp(-T * 5.0f) * 0.6f;
		Out = Crack + Thump + Ring + Tail;
		break;
	}
	case EMarsSynthEvent::BulletImpactMetal:
	{
		const float N = NoiseFrom(V.Seed);
		V.Phase += TwoPi * 523.0f * Dt;
		V.Phase2 += TwoPi * 1347.0f * Dt;
		const float Clang = (FMath::Sin(V.Phase) * 0.6f + FMath::Sin(V.Phase2) * 0.35f + FMath::Sin(V.Phase * 5.63f) * 0.15f) * FMath::Exp(-T * 6.0f);
		Out = Clang * 0.6f + N * FMath::Exp(-T * 50.0f) * 0.5f;
		break;
	}
	case EMarsSynthEvent::BulletImpactSoft:
		Out = OnePole(V.Lp, NoiseFrom(V.Seed), 0.15f) * FMath::Exp(-T * 25.0f) * 1.2f;
		break;
	case EMarsSynthEvent::DryFire:
	case EMarsSynthEvent::Ratchet:
	{
		const float N = NoiseFrom(V.Seed);
		V.Phase += TwoPi * (V.Type == EMarsSynthEvent::DryFire ? 1800.0f : 3200.0f) * Dt;
		Out = (N * 0.5f + FMath::Sin(V.Phase) * 0.6f) * FMath::Exp(-T * 120.0f);
		break;
	}
	case EMarsSynthEvent::HullGroan:
	{
		const float Freq = FMath::Lerp(34.0f, 58.0f, FMath::Sin(T / V.Duration * PI)) * (0.9f + V.Param * 0.2f);
		V.Phase += TwoPi * Freq * Dt;
		const float Tone = FMath::Sin(V.Phase) + 0.5f * FMath::Sin(V.Phase * 2.01f) + 0.3f * FMath::Sin(V.Phase * 3.03f);
		const float Trem = 0.7f + 0.3f * FMath::Sin(TwoPi * 6.5f * T);
		const float Amp = FMath::Sin(FMath::Clamp(T / V.Duration, 0.0f, 1.0f) * PI);
		const float N = NoiseFrom(V.Seed);
		const float Creak = (FMath::Frac(T * 7.0f) < 0.08f ? OnePole(V.Lp, N, 0.3f) : 0.0f) * 0.4f;
		Out = (Tone * 0.35f * Trem + Creak) * Amp;
		break;
	}
	case EMarsSynthEvent::AirlockHiss:
	case EMarsSynthEvent::LeakBurst:
	case EMarsSynthEvent::SealantHiss:
	{
		const float N = NoiseFrom(V.Seed);
		const float HpIn = N - OnePole(V.Lp, N, 0.25f);
		const float Amp = V.Type == EMarsSynthEvent::AirlockHiss
			? FMath::Min(T * 4.0f, 1.0f) * FMath::Min((V.Duration - T) * 2.0f, 1.0f) * (0.6f + 0.4f * FMath::Sin(T * 3.0f))
			: Env(T, 0.02f, V.Type == EMarsSynthEvent::LeakBurst ? 2.0f : 6.0f);
		Out = HpIn * Amp * 0.5f;
		break;
	}
	case EMarsSynthEvent::PhantomFootsteps:
	{
		const float StepT = FMath::Fmod(T, 0.62f);
		const float N = NoiseFrom(V.Seed);
		V.Phase += TwoPi * 70.0f * Dt;
		Out = (OnePole(V.Lp, N, 0.05f) * 2.0f + FMath::Sin(V.Phase) * 0.6f) * FMath::Exp(-StepT * 30.0f) * FMath::Min((V.Duration - T) * 2.0f, 1.0f) * 0.8f;
		break;
	}
	case EMarsSynthEvent::PhantomKnock:
	{
		const float KnockT = FMath::Fmod(T, 0.6f);
		V.Phase += TwoPi * 190.0f * Dt;
		V.Phase2 += TwoPi * 437.0f * Dt;
		Out = T < 1.8f ? (FMath::Sin(V.Phase) * 0.7f + FMath::Sin(V.Phase2) * 0.35f + NoiseFrom(V.Seed) * 0.3f) * FMath::Exp(-KnockT * 22.0f) : 0.0f;
		break;
	}
	case EMarsSynthEvent::PhantomScrape:
	{
		const float N = NoiseFrom(V.Seed);
		const float Band = Svf(V.Low, V.Band, N, FMath::Lerp(700.0f, 1700.0f, 0.5f + 0.5f * FMath::Sin(T * 2.3f)), 0.08f, SR);
		const float Rough = 0.5f + 0.5f * FMath::Abs(FMath::Sin(T * 37.0f + FMath::Sin(T * 11.0f)));
		Out = Band * 0.25f * Rough * FMath::Sin(FMath::Clamp(T / V.Duration, 0.0f, 1.0f) * PI);
		break;
	}
	case EMarsSynthEvent::PhantomWhisper:
	{
		const float N = NoiseFrom(V.Seed);
		const float Hp = N - OnePole(V.Lp, N, 0.35f);
		const float Band = Svf(V.Low, V.Band, Hp, 2400.0f + 600.0f * FMath::Sin(T * 9.0f), 0.3f, SR);
		const float Syllable = FMath::Max(FMath::Sin(T * TwoPi * 4.5f), 0.0f);
		Out = (Band * 0.6f + Hp * 0.15f) * Syllable * FMath::Sin(FMath::Clamp(T / V.Duration, 0.0f, 1.0f) * PI) * 0.6f;
		break;
	}
	case EMarsSynthEvent::PhantomRadioVoice:
	{
		const float N = NoiseFrom(V.Seed);
		const float Band = OnePole(V.Lp, N, 0.3f) - OnePole(V.Lp2, N, 0.02f);
		V.Phase += TwoPi * (120.0f + 25.0f * FMath::Sin(T * 3.0f)) * Dt;
		const float Buzz = FMath::Frac(V.Phase / TwoPi) * 2.0f - 1.0f;
		const float Syllable = FMath::Max(FMath::Sin(T * TwoPi * 3.2f + FMath::Sin(T * 5.0f)), 0.0f);
		Out = (Band * 0.35f + Buzz * Syllable * 0.18f) * (FMath::Frac(T * 1.7f) < 0.85f ? 1.0f : 0.1f);
		break;
	}
	case EMarsSynthEvent::PhantomShriek:
	{
		// Inhuman screech: descending chirp, heavy fold-over distortion, noise breath.
		V.Phase += TwoPi * FMath::Lerp(1900.0f, 380.0f, FMath::Sqrt(T / V.Duration)) * Dt;
		V.Phase2 += TwoPi * 37.0f * Dt;
		const float Tone = FMath::Sin(V.Phase + 3.0f * FMath::Sin(V.Phase2));
		const float N = NoiseFrom(V.Seed);
		Out = SoftClip((Tone * 2.5f + N * 0.8f) * 0.8f) * Env(T, 0.02f, 3.0f) * 0.55f;
		break;
	}
	case EMarsSynthEvent::ShuttleRumble:
	{
		// Rocket engine roar heard through the hull: low noise + sub + crackle, swelling then receding.
		const float N = NoiseFrom(V.Seed);
		const float Low = OnePole(V.Lp2, OnePole(V.Lp, N, 0.02f), 0.04f) * 6.0f;
		V.Phase += TwoPi * 32.0f * Dt;
		const float Crackle = FMath::Abs(N) > 0.97f ? N : 0.0f;
		const float X = FMath::Clamp(T / V.Duration, 0.0f, 1.0f);
		const float Shape = FMath::Sin(X * PI) * (X < 0.15f ? X / 0.15f : 1.0f);
		Out = (Low + FMath::Sin(V.Phase) * 0.4f + Crackle * 0.3f) * Shape * 0.6f;
		break;
	}
	case EMarsSynthEvent::WetClicks:
	{
		// Wet, irregular biological clicking - something working its jaws in the dark.
		const float N = NoiseFrom(V.Seed);
		V.Phase += Dt * (9.0f + 7.0f * FMath::Sin(T * 3.1f) + 4.0f * FMath::Sin(T * 11.3f));
		if (V.Phase >= 1.0f)
		{
			V.Phase -= 1.0f;
			V.Phase2 = 1.0f;
		}
		V.Phase2 *= FMath::Exp(-Dt * 55.0f);
		const float Click = Svf(V.Low, V.Band, N * V.Phase2, 1100.0f + 500.0f * FMath::Sin(T * 7.0f), 0.06f, SR);
		const float Wet = OnePole(V.Lp, N, 0.05f) * 0.15f * (0.5f + 0.5f * FMath::Sin(T * 13.0f));
		Out = (Click * 1.4f + Wet) * FMath::Sin(FMath::Clamp(T / V.Duration, 0.0f, 1.0f) * PI) * 0.7f;
		break;
	}
	case EMarsSynthEvent::HelmetRasp:
	{
		// Labored, raspy breathing that is not yours - inside your own helmet comms.
		const float N = NoiseFrom(V.Seed);
		const float Cycle = FMath::Frac(T / 2.3f);
		const bool bIn = Cycle < 0.45f;
		const float Breath = bIn ? FMath::Sin(Cycle / 0.45f * PI) : FMath::Sin((Cycle - 0.45f) / 0.55f * PI) * 0.8f;
		const float Band = Svf(V.Low, V.Band, N, bIn ? 900.0f : 620.0f, 0.15f, SR);
		const float Rasp = 0.55f + 0.45f * FMath::Abs(FMath::Sin(T * 61.0f + FMath::Sin(T * 17.0f) * 3.0f));
		V.Phase += TwoPi * (bIn ? 410.0f : 290.0f) * Dt;
		Out = (Band * Rasp + FMath::Sin(V.Phase) * 0.08f) * Breath * FMath::Sin(FMath::Clamp(T / V.Duration, 0.0f, 1.0f) * PI) * 0.9f;
		break;
	}
	case EMarsSynthEvent::DreadDrone:
	{
		// Sub-bass dread: two beating fundamentals around 34 Hz over a low rumble, slow swell.
		V.Phase += TwoPi * 34.0f * Dt;
		V.Phase2 += TwoPi * 34.8f * Dt;
		const float N = NoiseFrom(V.Seed);
		const float Rumble = OnePole(V.Lp2, OnePole(V.Lp, N, 0.01f), 0.02f) * 5.0f;
		const float X = FMath::Clamp(T / V.Duration, 0.0f, 1.0f);
		const float Swell = FMath::Sin(X * PI);
		Out = (FMath::Sin(V.Phase) + FMath::Sin(V.Phase2) * 0.8f + Rumble * 0.6f + FMath::Sin(V.Phase * 3.01f) * 0.15f) * Swell * Swell * 0.45f;
		break;
	}
	case EMarsSynthEvent::DoorSlide:
	{
		const float N = NoiseFrom(V.Seed);
		const float Hp = N - OnePole(V.Lp, N, 0.3f);
		V.Phase += TwoPi * (180.0f + 120.0f * FMath::Min(T / 0.6f, 1.0f)) * Dt;
		Out = (Hp * 0.35f + FMath::Sin(V.Phase) * 0.12f + FMath::Sin(V.Phase * 2.0f) * 0.05f) * Env(T, 0.02f, 4.0f) * 0.7f;
		break;
	}
	case EMarsSynthEvent::DoorSlam:
	{
		V.Phase += TwoPi * (70.0f + 80.0f * FMath::Exp(-T * 20.0f)) * Dt;
		V.Phase2 += TwoPi * 523.0f * Dt;
		const float N = NoiseFrom(V.Seed);
		Out = FMath::Sin(V.Phase) * FMath::Exp(-T * 9.0f) * 1.2f + FMath::Sin(V.Phase2) * FMath::Exp(-T * 5.0f) * 0.25f
			+ FMath::Sin(V.Phase2 * 1.53f) * FMath::Exp(-T * 7.0f) * 0.15f + N * FMath::Exp(-T * 40.0f) * 0.6f;
		break;
	}
	case EMarsSynthEvent::BreachWhistle:
	{
		// Air screaming through a 9 mm hole: unstable high whistle riding on hiss, pitch wandering.
		const float N = NoiseFrom(V.Seed);
		const float Wander = 1.0f + 0.04f * FMath::Sin(T * 13.0f) + 0.02f * FMath::Sin(T * 37.0f);
		const float F = (2900.0f + 900.0f * V.Param) * Wander;
		const float Tone = Svf(V.Low, V.Band, N, F, 0.05f, SR);
		const float Hiss = N - OnePole(V.Lp, N, 0.25f);
		V.Phase += TwoPi * F * Dt;
		Out = (Tone * 1.1f + Hiss * 0.25f + FMath::Sin(V.Phase) * 0.08f) * FMath::Sin(FMath::Clamp(T / V.Duration, 0.0f, 1.0f) * PI) * 0.55f;
		break;
	}
	case EMarsSynthEvent::BreachAlarm:
	{
		// Two-tone depressurisation klaxon.
		const bool bHigh = FMath::Frac(T * 2.0f) < 0.5f;
		V.Phase += TwoPi * (bHigh ? 960.0f : 720.0f) * Dt;
		const float Sq = FMath::Sin(V.Phase) > 0.0f ? 1.0f : -1.0f;
		Out = OnePole(V.Lp, Sq, 0.3f) * 0.22f * Env(T, 0.01f, 0.4f) * (T < 2.4f ? 1.0f : 0.0f);
		break;
	}
	case EMarsSynthEvent::HydraulicSqueak:
	{
		// Suspension strut: a short rising squeal with grit, then a damped thunk.
		const float N = NoiseFrom(V.Seed);
		V.Phase += TwoPi * FMath::Lerp(520.0f, 880.0f, FMath::Min(T / 0.35f, 1.0f)) * Dt;
		V.Phase2 += TwoPi * 62.0f * Dt;
		const float Squeal = FMath::Sin(V.Phase + 0.6f * FMath::Sin(V.Phase * 0.5f)) * (0.6f + 0.4f * FMath::Abs(N));
		Out = (Squeal * 0.16f * Env(T, 0.02f, 6.0f) + FMath::Sin(V.Phase2) * FMath::Exp(-T * 14.0f) * 0.5f) * 0.8f;
		break;
	}
	case EMarsSynthEvent::DrillGrind:
	{
		// Core drill chewing through frozen regolith: modulated grind + motor tone.
		const float N = NoiseFrom(V.Seed);
		V.Phase += TwoPi * (140.0f + 25.0f * FMath::Sin(T * 9.0f)) * Dt;
		const float Grind = Svf(V.Low, V.Band, N, 900.0f + 400.0f * FMath::Sin(T * 23.0f), 0.3f, SR) * (0.6f + 0.4f * FMath::Sin(T * 71.0f));
		Out = (Grind * 0.9f + (FMath::Sin(V.Phase) > 0.0f ? 0.12f : -0.12f)) * FMath::Sin(FMath::Clamp(T / V.Duration, 0.0f, 1.0f) * PI) * 0.6f;
		break;
	}
	case EMarsSynthEvent::CherenkovZap:
		V.Phase += TwoPi * FMath::Lerp(9000.0f, 5000.0f, T / V.Duration) * Dt;
		Out = (FMath::Sin(V.Phase) * 0.3f + NoiseFrom(V.Seed) * 0.2f) * FMath::Exp(-T * 30.0f);
		break;
	case EMarsSynthEvent::UIBeep:
	{
		// A soft panel chirp rather than a raw square wave: mostly sine, a touch of edge, a tiny pitch settle.
		const float F = 1250.0f * FMath::Max(V.Param, 0.3f) * (1.0f + 0.025f * FMath::Exp(-T * 70.0f));
		V.Phase += TwoPi * F * Dt;
		const float Tone = FMath::Sin(V.Phase) * 0.82f + FMath::Sin(V.Phase * 2.0f) * 0.1f + (FMath::Sin(V.Phase) > 0.0f ? 0.07f : -0.07f);
		Out = Tone * 0.2f * Env(T, 0.003f, 25.0f);
		break;
	}
	case EMarsSynthEvent::Footstep:
	{
		// Heel strike, then the toe rolls down 55-90 ms later. Param 0 = station deck (dull boot thump with a faint
		// ring from the floor plate, sometimes a scuff), 1 = regolith (a soft crunch of grit), 2 = maintenance duct
		// (thin sheet metal over a hollow box: a boomy bong), 3 = open grating (stair treads, catwalk, ladder rungs:
		// a bright inharmonic clang and the bars chattering), 4 = wreck hull plate (low dented clank under dust).
		// Var picks the variant.
		const float N = NoiseFrom(V.Seed);
		const float ToeT = T - (0.055f + 0.035f * V.Var);
		const float Heel = FMath::Exp(-T * 38.0f);
		const float Toe = ToeT > 0.0f ? FMath::Exp(-ToeT * 55.0f) * (0.4f + 0.3f * V.Var) : 0.0f;
		if (V.Param > 3.5f)
		{
			V.Phase += TwoPi * (96.0f + 40.0f * V.Var) * Dt;
			V.Phase2 += TwoPi * (870.0f + 210.0f * V.Var) * Dt;
			const float Thump = OnePole(V.Lp, N, 0.06f) * 1.3f;
			const float Plate = FMath::Sin(V.Phase) * 0.24f * FMath::Exp(-T * 10.0f) + FMath::Sin(V.Phase2) * 0.04f * FMath::Exp(-T * 30.0f);
			const float Dust = Svf(V.Low, V.Band, N, 1600.0f + 600.0f * V.Var, 0.5f, SR) * 0.35f;
			Out = (Thump + Dust) * (Heel + Toe) + Plate;
		}
		else if (V.Param > 2.5f)
		{
			V.Phase += TwoPi * (620.0f + 140.0f * V.Var) * Dt;
			V.Phase2 += TwoPi * (1710.0f + 260.0f * V.Var) * Dt;
			const float Thump = OnePole(V.Lp, N, 0.07f) * 1.1f;
			const float Clang = FMath::Sin(V.Phase) * 0.08f + FMath::Sin(V.Phase * 2.76f) * 0.05f + FMath::Sin(V.Phase2) * 0.04f;
			const float Bars = (N - OnePole(V.Lp2, N, 0.25f)) * (0.5f + 0.5f * FMath::Sin(T * TwoPi * 47.0f)) * FMath::Exp(-T * 26.0f) * 0.12f;
			Out = Thump * (Heel + Toe) + Clang * (FMath::Exp(-T * 16.0f) + Toe * 0.6f) + Bars;
		}
		else if (V.Param > 1.5f)
		{
			V.Phase += TwoPi * (132.0f + 30.0f * V.Var) * Dt;
			V.Phase2 += TwoPi * (311.0f + 60.0f * V.Var) * Dt;
			const float Thump = OnePole(V.Lp, N, 0.05f) * 1.4f;
			const float Boom = (FMath::Sin(V.Phase) * 0.32f + FMath::Sin(V.Phase2) * 0.12f) * (FMath::Exp(-T * 13.0f) + Toe * 0.5f);
			const float Rattle = (N - OnePole(V.Lp2, N, 0.3f)) * FMath::Exp(-T * 40.0f) * 0.06f;
			Out = Thump * (Heel + Toe) + Boom + Rattle;
		}
		else if (V.Param < 0.5f)
		{
			V.Phase += TwoPi * (74.0f + 28.0f * V.Var) * Dt;
			V.Phase2 += TwoPi * (380.0f + 300.0f * V.Var) * Dt;
			const float Thump = OnePole(V.Lp, N, 0.06f) * 1.5f + FMath::Sin(V.Phase) * 0.3f;
			const float Ring = FMath::Sin(V.Phase2) * FMath::Exp(-T * 28.0f) * 0.045f;
			const float Hiss = N - OnePole(V.Lp2, N, 0.2f);
			const float Scuff = (V.Var > 0.62f && ToeT > 0.0f) ? Hiss * FMath::Exp(-ToeT * 22.0f) * 0.1f : 0.0f;
			Out = Thump * (Heel + Toe) + Ring + Scuff;
		}
		else
		{
			const float Grit = Svf(V.Low, V.Band, N, 1200.0f + 800.0f * V.Var, 0.5f, SR);
			const float Crackle = FMath::Abs(N) > 0.94f ? N * 0.45f : 0.0f;
			V.Phase += TwoPi * 58.0f * Dt;
			Out = (Grit * 0.9f + Crackle + FMath::Sin(V.Phase) * 0.14f) * (Heel + Toe);
		}
		break;
	}
	case EMarsSynthEvent::LandingThud:
	{
		// Both boots land ~30 ms apart, the floor answers in its own voice, then the suit's hip bearings creak as
		// the weight settles. Param = surface as for Footstep.
		const float N = NoiseFrom(V.Seed);
		const float FirstBoot = FMath::Exp(-T * 18.0f);
		const float SecondBoot = T > 0.03f ? FMath::Exp(-(T - 0.03f) * 24.0f) * 0.7f : 0.0f;
		V.Phase += TwoPi * (52.0f + 10.0f * V.Var) * Dt;
		const float Body = OnePole(V.Lp, N, 0.04f) * 2.0f + FMath::Sin(V.Phase) * 0.5f;
		float Floor = 0.0f;
		if (V.Param > 0.5f && V.Param < 1.5f)
		{
			Floor = Svf(V.Low, V.Band, N, 900.0f, 0.6f, SR) * 0.7f * FMath::Exp(-T * 9.0f);
		}
		else if (V.Param >= 1.5f)
		{
			V.Phase2 += TwoPi * (540.0f + 120.0f * V.Var) * Dt;
			Floor = (FMath::Sin(V.Phase2) + 0.5f * FMath::Sin(V.Phase2 * 2.41f)) * FMath::Exp(-T * 12.0f) * 0.12f;
		}
		else
		{
			V.Phase2 += TwoPi * (230.0f + 40.0f * V.Var) * Dt;
			Floor = FMath::Sin(V.Phase2) * FMath::Exp(-T * 9.0f) * 0.12f;
		}
		const float CreakT = T - 0.12f;
		const float Creak = CreakT > 0.0f
			? (N - OnePole(V.Lp2, N, 0.3f)) * (FMath::Frac(CreakT * 38.0f) < 0.3f ? 1.0f : 0.2f) * FMath::Exp(-CreakT * 14.0f) * 0.05f
			: 0.0f;
		Out = Body * (FirstBoot + SecondBoot) + Floor + Creak;
		break;
	}
	case EMarsSynthEvent::SwitchClick:
	{
		// Panel hardware, short and crisp so it reads through the helmet: a toggle snaps with a spring ping, a heavy
		// lever clunks then drops into its detent, a push button ticks down and back up.
		const float N = NoiseFrom(V.Seed);
		const float Edge = N - OnePole(V.Lp, N, 0.4f);
		if (V.Param < 0.5f)
		{
			V.Phase += TwoPi * (3100.0f + 400.0f * V.Var) * Dt;
			Out = Edge * FMath::Exp(-T * 260.0f) * 0.9f + FMath::Sin(V.Phase) * FMath::Exp(-T * 90.0f) * 0.12f;
		}
		else if (V.Param < 1.5f)
		{
			V.Phase += TwoPi * (140.0f + 30.0f * V.Var) * Dt;
			const float Clunk = (OnePole(V.Lp2, N, 0.08f) * 1.4f + FMath::Sin(V.Phase) * 0.4f) * FMath::Exp(-T * 30.0f);
			const float DetentT = T - 0.07f;
			Out = Clunk + (DetentT > 0.0f ? Edge * FMath::Exp(-DetentT * 220.0f) * 0.6f : 0.0f);
		}
		else
		{
			const float UpT = T - 0.06f;
			Out = Edge * FMath::Exp(-T * 300.0f) * 0.5f + (UpT > 0.0f ? Edge * FMath::Exp(-UpT * 300.0f) * 0.35f : 0.0f);
		}
		break;
	}
	case EMarsSynthEvent::PaperRustle:
	{
		// Dry, papery: a band of high noise that swells and settles, with sparse crinkles riding on it.
		const float N = NoiseFrom(V.Seed);
		const float Bed = Svf(V.Low, V.Band, N, 2600.0f + 1400.0f * V.Var, 0.7f, SR) * 0.5f;
		const float Crinkle = FMath::Abs(N) > 0.93f ? N * 0.8f : 0.0f;
		const float Shape = FMath::Sin(PI * FMath::Clamp(T / 0.55f, 0.0f, 1.0f));
		Out = (Bed + Crinkle) * Shape * (0.6f + 0.4f * FMath::Sin(T * 37.0f + V.Var * 6.0f));
		break;
	}
	}

	V.Time += Dt;
	return Out * V.Gain;
}

// ----------------------------------------------------------------------------
// Music: user track (slowed) or original procedural theme
// ----------------------------------------------------------------------------

float UMarsProceduralSynth::RenderProceduralTheme(float Dt, float& OutR)
{
	// Original dark-ambient progression (Am - Fmaj7 - Cmaj7 - Em), 5 s per chord.
	static const float Chords[4][3] = { { 57, 60, 64 }, { 53, 57, 64 }, { 48, 55, 59 }, { 52, 55, 59 } };
	const int32 ChordIndex = static_cast<int32>(MusicTime / 5.0f) % 4;
	const float* Chord = Chords[ChordIndex];

	float Pad = 0.0f;
	for (int32 v = 0; v < 3; ++v)
	{
		const float F = MidiToHz(Chord[v]);
		Pad += Saw(ThemePhases[v * 2], F * 0.997f, Dt) + Saw(ThemePhases[v * 2 + 1], F * 1.004f, Dt);
	}
	const float Cut = 0.02f + 0.012f * (0.5f + 0.5f * FMath::Sin(MusicTime * 0.21f));
	const float PadL = OnePole(ThemeLp[0], Pad, Cut) * 0.08f;
	const float PadR = OnePole(ThemeLp[1], Pad, Cut * 0.9f) * 0.08f;

	// Sub bass on the root.
	SubPhase += TwoPi * MidiToHz(Chord[0] - 24.0f) * Dt;
	const float Sub = FMath::Sin(SubPhase) * 0.12f;

	// Slow glassy arpeggio (every 0.75 s).
	const float ArpStep = FMath::Fmod(MusicTime, 0.75f);
	if (ArpStep < Dt)
	{
		const int32 Step = static_cast<int32>(MusicTime / 0.75f);
		ArpFreq = MidiToHz(Chord[Step % 3] + 12.0f * (1 + (Step / 3) % 2));
		ArpEnv = 1.0f;
	}
	ArpPhase += TwoPi * ArpFreq * Dt;
	ArpEnv *= FMath::Exp(-Dt * 2.2f);
	const float Arp = (FMath::Sin(ArpPhase) + 0.3f * FMath::Sin(ArpPhase * 2.0f)) * ArpEnv * 0.07f;

	OutR = PadR + Sub + Arp * 0.8f;
	return PadL + Sub + Arp;
}

void UMarsProceduralSynth::RenderMusic(float& OutL, float& OutR, float Dt)
{
	const float Target = MusicTarget.load();
	const float FadeRate = Dt / MusicFade.load();
	MusicGainNow += FMath::Clamp(Target - MusicGainNow, -FadeRate, FadeRate);
	if (MusicGainNow <= 0.0005f && Target <= 0.0f)
	{
		OutL = OutR = 0.0f;
		return;
	}
	const float Speed = MusicSpeed.load();
	MusicTime += Dt * Speed;

	float L, R;
	const int32 Frames = MusicPCM.Num() / 2;
	if (Frames > 1)
	{
		// Linear-interpolated resampling; speed < 1 lowers tempo and pitch together ("slowed").
		const int32 I0 = static_cast<int32>(MusicPos) % Frames;
		const int32 I1 = (I0 + 1) % Frames;
		const float Frac = static_cast<float>(MusicPos - FMath::FloorToDouble(MusicPos));
		L = FMath::Lerp(MusicPCM[I0 * 2], MusicPCM[I1 * 2], Frac);
		R = FMath::Lerp(MusicPCM[I0 * 2 + 1], MusicPCM[I1 * 2 + 1], Frac);
		MusicPos += static_cast<double>(MusicSourceRate) / SR * Speed;
		if (MusicPos >= Frames)
		{
			MusicPos -= Frames; // loop
		}
	}
	else
	{
		L = RenderProceduralTheme(Dt, R);
	}

	// Big hall reverb (parallel combs -> series all-passes), damped highs.
	const float Wet = ReverbWet.load();
	const float In = (L + R) * 0.5f * 0.35f;
	float RevL = 0.0f, RevR = 0.0f;
	for (int32 i = 0; i < 4; ++i)
	{
		RevL += CombsL[i].Process(In, 0.88f, 0.35f);
		RevR += CombsR[i].Process(In, 0.88f, 0.35f);
	}
	for (int32 i = 0; i < 2; ++i)
	{
		RevL = AllPassL[i].Process(RevL);
		RevR = AllPassR[i].Process(RevR);
	}
	OutL = (L * (1.0f - Wet * 0.5f) + RevL * Wet) * MusicGainNow;
	OutR = (R * (1.0f - Wet * 0.5f) + RevR * Wet) * MusicGainNow;

	// 8-band analyser for the retro EQ display.
	static const float Centers[8] = { 60, 150, 320, 640, 1250, 2500, 5000, 9000 };
	const float Mono = (OutL + OutR) * 0.5f;
	for (int32 b = 0; b < 8; ++b)
	{
		const float Band = Svf(BandLow[b], BandBand[b], Mono, Centers[b], 1.0f, SR);
		BandEnv[b] = FMath::Max(FMath::Abs(Band), BandEnv[b] * (1.0f - Dt * 6.0f));
	}
}

// ----------------------------------------------------------------------------
// Speech: formant synthesis + radio processing + beat bed
// ----------------------------------------------------------------------------

float UMarsProceduralSynth::RenderSpeechPCM(float Dt)
{
	// Clear text-to-speech voice. A short squelch click opens and closes the channel; the voice itself is
	// only lightly coloured (high-pass + optional comm band-limit) so every word stays intelligible.
	float S = 0.0f;
	const int32 N = SpeechPCM.Num();
	if (SpeechPCMPos < N - 1)
	{
		const int32 I = static_cast<int32>(SpeechPCMPos);
		const float Fr = static_cast<float>(SpeechPCMPos - I);
		S = SpeechPCM[I] + (SpeechPCM[I + 1] - SpeechPCM[I]) * Fr;
		SpeechPCMPos += SpeechPCMStep;
		PcmTail = 0.18f;
	}
	else
	{
		PcmTail -= Dt;
		if (PcmTail <= 0.0f)
		{
			SpeechPCM.Reset();
			bSpeaking.store(false);
			SpeechLevel.store(0.0f);
			return 0.0f;
		}
	}
	PcmTime += Dt;

	// High-pass ~130 Hz (no boom on small speakers).
	const float HpA = FMath::Exp(-TwoPi * 130.0f / SR);
	PcmHp = HpA * (PcmHp + S - PcmHpPrev);
	PcmHpPrev = S;
	const float Clean = PcmHp;
	// Comm band: two one-poles at ~3.6 kHz.
	const float LpC = 1.0f - FMath::Exp(-TwoPi * 3600.0f / SR);
	const float Band = OnePole(PcmLp2, OnePole(PcmLp, Clean, LpC), LpC);
	float Out = FMath::Lerp(Clean, SoftClip(Band * 1.6f) * 0.75f, SpeechRadio);

	if (SpeechWarmth > 0.001f)
	{
		// Warm, close voice: the chest kept (+3 dB of low-mid body from the unfiltered signal), the sibilant
		// top softened, and faint early reflections so she sounds like she is in the room with you rather
		// than on a radio.
		const float BodyC = 1.0f - FMath::Exp(-TwoPi * 330.0f / SR);
		PcmLowBody += BodyC * (S - PcmLowBody);
		const float TopC = 1.0f - FMath::Exp(-TwoPi * 6200.0f / SR);
		PcmSoftTop += TopC * (Clean - PcmSoftTop);
		float Warm = FMath::Lerp(Clean, PcmSoftTop, 0.6f) + PcmLowBody * 0.5f;   // fuller chest, softer top
		const int32 RoomLen = PcmRoom.Num();
		if (RoomLen > 0)
		{
			auto Tap = [&](float Ms)
			{
				const int32 D = FMath::Clamp(FMath::RoundToInt(Ms * 0.001f * SR), 1, RoomLen - 1);
				return PcmRoom[(PcmRoomPos - D + RoomLen) % RoomLen];
			};
			const float Room = Tap(11.0f) * 0.16f + Tap(17.0f) * 0.11f + Tap(29.0f) * 0.07f + Tap(41.0f) * 0.045f;
			PcmRoom[PcmRoomPos] = Warm + Room * 0.25f;
			PcmRoomPos = (PcmRoomPos + 1) % RoomLen;
			Warm += Room;
		}
		Out = FMath::Lerp(Out, Warm * 0.92f, SpeechWarmth);
	}

	// Squelch: open at the start, close after the last word (not for the warm in-room voice).
	const bool bOpening = PcmTime < 0.035f;
	const bool bClosing = SpeechPCMPos >= N - 1 && PcmTail > 0.12f;
	if (bOpening || bClosing)
	{
		Out += Noise() * 0.06f * (0.3f + 0.7f * SpeechRadio) * (1.0f - SpeechWarmth);
	}
	Out += Noise() * 0.002f * SpeechRadio;

	SpeechEnvFollow = FMath::Max(FMath::Abs(Out), SpeechEnvFollow * (1.0f - Dt * 8.0f));
	SpeechLevel.store(SpeechEnvFollow);
	return Out * 0.9f;
}

float UMarsProceduralSynth::RenderSpeech(float Dt)
{
	if (SpeechPCM.Num() > 0)
	{
		return RenderSpeechPCM(Dt);
	}
	float Target = 0.0f, NoiseAmt = 0.0f;
	float TargetF1 = CurF1, TargetF2 = CurF2, TargetF3 = CurF3, Pitch = 92.0f;
	bool bBurst = false;

	if (SpeechQueue.IsValidIndex(SpeechIndex))
	{
		const FMarsPhoneme& P = SpeechQueue[SpeechIndex];
		Pitch = P.Pitch;
		TargetF1 = P.F1; TargetF2 = P.F2; TargetF3 = P.F3;
		switch (P.Kind)
		{
		case FMarsPhoneme::EKind::Vowel:     Target = P.Gain; break;
		case FMarsPhoneme::EKind::Nasal:     Target = P.Gain * 0.45f; break;
		case FMarsPhoneme::EKind::Fricative: NoiseAmt = P.Gain * 0.6f; break;
		case FMarsPhoneme::EKind::Breath:    NoiseAmt = P.Gain * 0.25f; break;
		case FMarsPhoneme::EKind::Plosive:   bBurst = PhonemeTime < 0.025f; NoiseAmt = bBurst ? P.Gain : 0.0f; break;
		default: break;
		}
		PhonemeTime += Dt;
		if (PhonemeTime >= P.Duration)
		{
			PhonemeTime = 0.0f;
			++SpeechIndex;
		}
		SpeechTail = 1.2f;
	}
	else if (SpeechTail > 0.0f)
	{
		SpeechTail -= Dt;
		if (SpeechTail <= 0.0f)
		{
			bSpeaking.store(false);
		}
	}

	// Smooth articulation.
	const float Glide = 1.0f - FMath::Exp(-Dt * 60.0f);
	CurF1 += (TargetF1 - CurF1) * Glide;
	CurF2 += (TargetF2 - CurF2) * Glide;
	CurF3 += (TargetF3 - CurF3) * Glide;
	CurAmp += (Target - CurAmp) * (1.0f - FMath::Exp(-Dt * 120.0f));
	CurNoise += (NoiseAmt - CurNoise) * (1.0f - FMath::Exp(-Dt * 200.0f));

	// Glottal source: band-limited-ish pulse train (deep monotone).
	GlottalPhase += Pitch * Dt;
	GlottalPhase -= FMath::FloorToFloat(GlottalPhase);
	const float Pulse = FMath::Exp(-GlottalPhase * 9.0f) * 2.0f - 0.22f;
	const float Source = Pulse * CurAmp + Noise() * CurNoise;

	// Three parallel formant resonators.
	float Voice = 0.0f;
	Voice += Svf(FormLow[0], FormBand[0], Source, CurF1, 0.18f, SR) * 1.0f;
	Voice += Svf(FormLow[1], FormBand[1], Source, CurF2, 0.14f, SR) * 0.7f;
	Voice += Svf(FormLow[2], FormBand[2], Source, CurF3, 0.12f, SR) * 0.35f;
	Voice += Noise() * CurNoise * 0.3f; // sibilance

	// Radio transmitter: 300 Hz - 3.4 kHz band, sample-rate reduction + 6-bit crush, ring-mod shimmer.
	RadioHp = 0.97f * (RadioHp + Voice - RadioHpPrev);
	RadioHpPrev = Voice;
	float Radio = OnePole(RadioLp, RadioHp, 0.35f);
	if (++CrushCounter >= 3)
	{
		CrushCounter = 0;
		CrushHold = FMath::RoundToFloat(Radio * 32.0f) / 32.0f;
	}
	Radio = CrushHold * (0.85f + 0.15f * FMath::Sin(TwoPi * 30.0f * BeatTime));

	const bool bActive = SpeechTail > 0.0f;
	const float Static = bActive ? Noise() * 0.012f : 0.0f;
	SpeechEnvFollow = FMath::Max(FMath::Abs(Radio), SpeechEnvFollow * (1.0f - Dt * 8.0f));
	SpeechLevel.store(SpeechEnvFollow);
	return (Radio * 0.9f + Static) * (bActive ? 1.0f : 0.0f);
}

float UMarsProceduralSynth::RenderBeat(float Dt)
{
	// Lo-fi boom-bap bed under the classic synth voice only (never under clear speech).
	if (SpeechTail <= 0.0f || SpeechPCM.Num() > 0)
	{
		return 0.0f;
	}
	BeatTime += Dt;
	const float Beat = 60.0f / 88.0f;
	const float InBar = FMath::Fmod(BeatTime, Beat * 4.0f);
	const float BeatPos = FMath::Fmod(BeatTime, Beat);
	const int32 BeatIdx = static_cast<int32>(InBar / Beat);

	float Out = 0.0f;
	if (BeatIdx == 0 || BeatIdx == 2)
	{
		KickPhase += TwoPi * (48.0f + 90.0f * FMath::Exp(-BeatPos * 30.0f)) * Dt;
		Out += FMath::Sin(KickPhase) * FMath::Exp(-BeatPos * 9.0f) * 0.35f;
	}
	else
	{
		Out += Noise() * FMath::Exp(-BeatPos * 22.0f) * 0.12f;
	}
	const float Half = FMath::Fmod(BeatTime + Beat * 0.08f, Beat * 0.5f);
	Out += Noise() * FMath::Exp(-Half * 90.0f) * 0.03f;
	if (Noise() > 0.9993f)
	{
		Out += Noise() * 0.15f;
	}
	return Out * FMath::Clamp(SpeechTail, 0.0f, 1.0f);
}

// ----------------------------------------------------------------------------
// Mixer
// ----------------------------------------------------------------------------

int32 UMarsProceduralSynth::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	const int32 Frames = NumSamples / FMath::Max(NumChannels, 1);
	const float Dt = 1.0f / SR;
	const float Smooth = 1.0f - FMath::Exp(-Dt * 8.0f);

	const float HeartBpmV = HeartBpm.load();
	const float HeartGainV = HeartGain.load();
	const float BreathRateV = BreathRate.load();
	const float BreathGainV = BreathGain.load();
	const float BreathGaspV = BreathGasp.load();
	const float TinV = TinnitusGain.load();
	const float GeigerRateV = GeigerRate.load();
	const float GeigerGainV = GeigerGain.load();
	const float StaticRateV = StaticRate.load();
	const float HumGainV = HumGain.load();
	const float HumPowerV = HumPower.load();
	const float LeakV = LeakGain.load();
	const float WindV = WindGain.load();
	const float RoverGainV = RoverGain.load();
	const float RoverRpmV = RoverRpm.load();
	const float RoverClankV = RoverClank.load();
	const float RoverInteriorV = RoverInterior.load();
	const float Master = MasterGain.load();
	const float SfxV = SfxBus.load();
	const float AmbV = AmbientBus.load();
	const float VoiceV = VoiceBus.load();
	const float MusicV = MusicBus.load();
	const float MuffleV = Muffle.load();

	for (int32 f = 0; f < Frames; ++f)
	{
		SmoothHeart += (HeartGainV - SmoothHeart) * Smooth;
		SmoothBreath += (BreathGainV - SmoothBreath) * Smooth;
		SmoothTin += (TinV - SmoothTin) * Smooth;
		SmoothHum += (HumGainV - SmoothHum) * Smooth;
		SmoothLeak += (LeakV - SmoothLeak) * Smooth;
		SmoothWind += (WindV - SmoothWind) * Smooth;

		float L = 0.0f, R = 0.0f;

		// Heartbeat
		HeartPhase += Dt * HeartBpmV / 60.0f;
		if (HeartPhase >= 1.0f) { HeartPhase -= 1.0f; }
		const float BeatT = HeartPhase * 60.0f / FMath::Max(HeartBpmV, 30.0f);
		const float DubT = BeatT - 0.28f;
		float Heart = FMath::Sin(TwoPi * 52.0f * BeatT) * FMath::Exp(-BeatT * 16.0f);
		if (DubT > 0.0f) { Heart += 0.7f * FMath::Sin(TwoPi * 44.0f * DubT) * FMath::Exp(-DubT * 20.0f); }
		Heart *= SmoothHeart * 0.9f;

		// Breathing
		BreathPhase += Dt * BreathRateV / 60.0f;
		if (BreathPhase >= 1.0f) { BreathPhase -= 1.0f; }
		const float Inhale = BreathPhase < 0.42f ? FMath::Sin(BreathPhase / 0.42f * PI) : 0.0f;
		const float Exhale = BreathPhase >= 0.42f ? FMath::Sin((BreathPhase - 0.42f) / 0.58f * PI) * 0.7f : 0.0f;
		const float BN = Noise();
		const float BLp = OnePole(BreathLp, BN, 0.08f + 0.12f * BreathGaspV);
		const float BBand = Svf(BreathLow, BreathBand, BN, 380.0f + 220.0f * BreathGaspV, 0.4f, SR);
		const float Breath = (BLp * 0.6f + BBand * 0.25f * BreathGaspV) * (Inhale + Exhale) * SmoothBreath;

		// Tinnitus
		TinPhaseA += TwoPi * 7800.0f * Dt;
		TinPhaseB += TwoPi * 7806.0f * Dt;
		if (TinPhaseA > TwoPi) { TinPhaseA -= TwoPi; }
		if (TinPhaseB > TwoPi) { TinPhaseB -= TwoPi; }
		const float Tin = (FMath::Sin(TinPhaseA) + FMath::Sin(TinPhaseB)) * 0.5f * SmoothTin;

		// Life-support hum. Never a frozen drone: the airflow drifts (a new target every few seconds, eased in),
		// which nudges the transformer pitch and the fan's level and colour, and a second, smaller fan breathes
		// underneath it.
		AmbDriftTimer -= Dt;
		if (AmbDriftTimer <= 0.0f)
		{
			AmbDriftTimer = 2.0f + 4.0f * (Noise() * 0.5f + 0.5f);
			AmbDriftTarget = Noise();
		}
		AmbDrift += (AmbDriftTarget - AmbDrift) * (1.0f - FMath::Exp(-Dt * 0.6f));
		HumPhase += TwoPi * (50.0f * FMath::Lerp(0.85f, 1.0f, HumPowerV) * (1.0f + 0.003f * AmbDrift)) * Dt;
		if (HumPhase > TwoPi) { HumPhase -= TwoPi; }
		const float Fan = OnePole(FanLp, Noise(), 0.02f + 0.006f * AmbDrift) * (0.8f + 0.12f * AmbDrift);
		const float Fan2 = Svf(FanBandLow, FanBandBand, Noise(), 210.0f + 50.0f * AmbDrift, 0.35f, SR) * 0.1f * (0.75f - 0.25f * AmbDrift);
		const float Hum = (FMath::Sin(HumPhase) * 0.5f + FMath::Sin(HumPhase * 2.0f) * (0.25f + 0.04f * AmbDrift) + FMath::Sin(HumPhase * 3.0f) * 0.12f + Fan + Fan2) * SmoothHum * HumPowerV;

		// Thermal ticks in the ducts (sometimes in pairs) and, rarely, a distant clunk somewhere in the ring.
		// Only while the station hum is audible; each lands in its own place in the stereo field.
		float LifeL = 0.0f, LifeR = 0.0f;
		if (SmoothHum > 0.01f)
		{
			TickTimer -= Dt;
			if (TickTimer <= 0.0f)
			{
				const bool bPair = Noise() > 0.4f;
				TickTimer = bPair ? 0.07f + 0.12f * (Noise() * 0.5f + 0.5f) : 2.5f + 9.0f * (Noise() * 0.5f + 0.5f);
				TickEnv = 0.6f + 0.4f * (Noise() * 0.5f + 0.5f);
				TickFreq = 1700.0f + 2600.0f * (Noise() * 0.5f + 0.5f);
				TickPan = bPair ? TickPan : Noise() * 0.85f;
			}
			TickEnv *= FMath::Exp(-Dt * 190.0f);
			const float Tick = Svf(TickLow, TickBand, Noise() * TickEnv, TickFreq, 0.12f, SR) * 0.035f * SmoothHum;
			ClunkTimer -= Dt;
			if (ClunkTimer <= 0.0f)
			{
				ClunkTimer = 18.0f + 40.0f * (Noise() * 0.5f + 0.5f);
				ClunkEnv = 1.0f;
				ClunkFreq = 46.0f + 26.0f * (Noise() * 0.5f + 0.5f);
				ClunkPan = Noise() * 0.7f;
			}
			ClunkEnv *= FMath::Exp(-Dt * 6.5f);
			ClunkPhase += TwoPi * ClunkFreq * Dt;
			if (ClunkPhase > TwoPi) { ClunkPhase -= TwoPi; }
			const float Clunk = (FMath::Sin(ClunkPhase) * 0.7f + OnePole(ClunkLp, Noise(), 0.015f) * 2.0f) * ClunkEnv * ClunkEnv * 0.07f * SmoothHum;
			LifeL = Tick * (1.0f - TickPan) + Clunk * (1.0f - ClunkPan);
			LifeR = Tick * (1.0f + TickPan) + Clunk * (1.0f + ClunkPan);
		}

		// Leak hiss
		const float LN = Noise();
		LeakHpOut = 0.98f * (LeakHpOut + LN - LeakHpPrev);
		LeakHpPrev = LN;
		const float Leak = OnePole(LeakLp, LeakHpOut, 0.5f) * SmoothLeak * (0.8f + 0.2f * FMath::Sin(HumPhase * 0.37f));

		// Wind
		WindLfo += Dt * 0.23f;
		const float Gust = 0.55f + 0.45f * FMath::Sin(TwoPi * WindLfo) * FMath::Sin(TwoPi * WindLfo * 0.37f);
		const float Wind = OnePole(WindLp2, OnePole(WindLp, Noise(), 0.03f), 0.05f) * 3.0f * SmoothWind * Gust;

		// Tracked rover, tuned to be pleasant over long drives: a warm low electric-drive hum (sine stack, slow
		// swell), the soft rhythmic roll of track pads over sand (low-passed noise breathing at the link rate),
		// a faint motor hum an octave up, and in the cab the occasional quiet relay click. No whine, no pings.
		float Rover = 0.0f;
		SmoothRover += (RoverGainV - SmoothRover) * Smooth;
		SmoothRpm += (RoverRpmV - SmoothRpm) * Smooth * 0.35f;
		if (SmoothRover > 0.001f)
		{
			const float F0 = 44.0f + 26.0f * SmoothRpm;
			RoverPhaseB += TwoPi * F0 * Dt;
			RoverPhaseA += TwoPi * (F0 * 3.0f + 18.0f) * Dt;
			RoverPhaseC += TwoPi * 0.21f * Dt;
			if (RoverPhaseA > TwoPi) { RoverPhaseA -= TwoPi; }
			if (RoverPhaseB > TwoPi) { RoverPhaseB -= TwoPi; }
			if (RoverPhaseC > TwoPi) { RoverPhaseC -= TwoPi; }
			const float Swell = 0.92f + 0.08f * FMath::Sin(RoverPhaseC);
			const float DriveHum = (FMath::Sin(RoverPhaseB) + 0.32f * FMath::Sin(RoverPhaseB * 2.0f) + 0.1f * FMath::Sin(RoverPhaseB * 3.0f)) * Swell;
			const float Motor = FMath::Sin(RoverPhaseA) * 0.06f * SmoothRpm;

			// Track roll: each link pad presses into the sand - a smooth raised-cosine swell of dull noise.
			RoverPulse += Dt * FMath::Max(RoverClankV, 0.0f);
			if (RoverPulse >= 1.0f) { RoverPulse -= FMath::FloorToFloat(RoverPulse); }
			const float Roll = 0.5f - 0.5f * FMath::Cos(TwoPi * RoverPulse);
			const float Sand = OnePole(RoverNoiseLp, Noise(), 0.03f);
			const float Moving = FMath::Clamp(RoverClankV / 8.0f, 0.0f, 1.0f);
			const float TrackRoll = Sand * (0.35f + 0.65f * Roll * Roll) * 2.4f * Moving;

			// Cab relays: soft, sparse, two-tone clicks.
			float Relay = 0.0f;
			if (RoverInteriorV > 0.5f)
			{
				ClankTimer -= Dt;
				if (ClankTimer <= 0.0f)
				{
					ClankTimer = 2.5f + 6.0f * (Noise() * 0.5f + 0.5f);
					ClankEnv = 1.0f;
					ClankFreq = 1500.0f + 500.0f * (Noise() * 0.5f + 0.5f);
				}
				ClankEnv *= FMath::Exp(-Dt * 260.0f);
				Relay = Svf(ClankLow, ClankBand, Noise() * ClankEnv, ClankFreq, 0.3f, SR) * 0.06f;
			}

			float Raw = (DriveHum * (0.22f + 0.12f * SmoothRpm) + Motor + TrackRoll) * SmoothRover;
			// Inside the pressurised cab: everything airborne is muffled, the structure-borne low end stays.
			const float Coef = FMath::Lerp(0.5f, 0.07f, RoverInteriorV);
			Raw = OnePole(RoverLp, Raw, Coef);
			Rover = OnePole(RoverLp2, Raw, FMath::Lerp(0.7f, 0.35f, RoverInteriorV)) * (1.0f + 0.25f * RoverInteriorV) + Relay;
		}

		// Rover core drill: a hydraulic motor (fundamental and harmonics) through a gearbox (gear-mesh whine), the
		// string turning a couple of times a second, and once the bit bites: a gritty band of crushed rock that pulses
		// with each cutter pass, chips cracking off, a low rumble through the mast, and the motor bogging down under
		// load. The bite wanders between harder and softer layers, so it never loops.
		float Drill = 0.0f;
		{
			const float DrillSpinV = DrillSpin.load();
			const float DrillLoadV = DrillLoad.load();
			DrSpin += (DrillSpinV - DrSpin) * (1.0f - FMath::Exp(-Dt * (DrillSpinV > DrSpin ? 1.8f : 0.9f)));
			DrLoad += (DrillLoadV - DrLoad) * (1.0f - FMath::Exp(-Dt * 3.0f));
			if (DrSpin > 0.002f)
			{
				DrBiteTimer -= Dt;
				if (DrBiteTimer <= 0.0f)
				{
					DrBiteTimer = 0.25f + 0.9f * (Noise() * 0.5f + 0.5f);
					DrBiteTarget = FMath::Clamp(0.5f + 0.5f * Noise(), 0.0f, 1.0f);
				}
				DrBite += (DrBiteTarget - DrBite) * (1.0f - FMath::Exp(-Dt * 4.0f));
				const float Bite = DrLoad * (0.65f + 0.45f * DrBite);
				const float Rpm = DrSpin * (1.0f - 0.22f * Bite);
				const float F0 = 38.0f + 62.0f * Rpm;
				DrMotorPhase += TwoPi * F0 * Dt;
				if (DrMotorPhase > TwoPi) { DrMotorPhase -= TwoPi; }
				DrGearPhase += TwoPi * F0 * 13.0f * Dt;
				if (DrGearPhase > TwoPi) { DrGearPhase -= TwoPi; }
				DrRotPhase = FMath::Frac(DrRotPhase + Dt * 2.6f * Rpm);
				const float Strain = 0.25f + 0.75f * Bite;
				const float Motor = (FMath::Sin(DrMotorPhase) + 0.45f * Strain * FMath::Sin(DrMotorPhase * 2.0f) + 0.22f * FMath::Sin(DrMotorPhase * 3.0f + 0.4f))
					* (0.16f + 0.06f * Strain);
				const float Gear = FMath::Sin(DrGearPhase + 0.6f * FMath::Sin(DrMotorPhase)) * 0.025f * Rpm * (1.0f + 0.6f * Bite);
				const float Pass = FMath::Exp(-FMath::Frac(DrRotPhase * 4.0f) * 7.0f);   // four cutters per turn
				const float DrNz = Noise();
				const float Grit = Svf(DrGritLow, DrGritBand, DrNz, 650.0f + 700.0f * Rpm + 300.0f * DrBite, 0.35f, SR) * Bite * (0.45f + 0.75f * Pass) * 0.9f;
				if (Noise() * 0.5f + 0.5f < Bite * 38.0f * Dt)
				{
					DrChipEnv = 0.6f + 0.4f * (Noise() * 0.5f + 0.5f);
					DrChipFreq = 1600.0f + 2600.0f * (Noise() * 0.5f + 0.5f);
				}
				DrChipEnv *= FMath::Exp(-Dt * 140.0f);
				const float Chip = Svf(DrChipLow, DrChipBand, Noise() * DrChipEnv, DrChipFreq, 0.18f, SR) * 0.35f * Bite;
				DrThudPhase += TwoPi * (34.0f + 8.0f * DrBite) * Dt;
				if (DrThudPhase > TwoPi) { DrThudPhase -= TwoPi; }
				const float Rumble = (FMath::Sin(DrThudPhase) * 0.35f + OnePole(DrRumble, DrNz, 0.02f) * 3.0f) * Bite * (0.6f + 0.4f * Pass) * 0.45f;
				const float Raw = (Motor + Gear) * DrSpin + Grit + Chip + Rumble;
				// Inside the pressurised cab the airborne top end goes; the structure-borne low end stays.
				const float Interior = DrillInterior.load();
				DrOutLp += (Raw - DrOutLp) * FMath::Lerp(0.6f, 0.08f, Interior);
				DrOutLp2 += (DrOutLp - DrOutLp2) * FMath::Lerp(0.85f, 0.35f, Interior);
				Drill = DrOutLp2 * (1.0f + 0.3f * Interior) * 0.85f;
			}
		}

		// Geiger + static
		if (Noise() * 0.5f + 0.5f < GeigerRateV * Dt)
		{
			ClickEnv = 1.0f;
			GeigerClicks.fetch_add(1);
		}
		ClickPhase += TwoPi * 3100.0f * Dt;
		const float Click = (Noise() * 0.6f + FMath::Sin(ClickPhase) * 0.5f) * ClickEnv * GeigerGainV;
		ClickEnv *= 0.992f;
		if (Noise() * 0.5f + 0.5f < StaticRateV * Dt)
		{
			StaticEnv = 1.0f;
		}
		const float Static = Noise() * StaticEnv * 0.25f;
		StaticEnv *= 0.97f;

		// A.R.I.A. speech + beat bed (centre)
		const float Speech = RenderSpeech(Dt) + RenderBeat(Dt);

		// Body sounds stay dry; the world (ambience + one-shots) goes through the muffle filter.
		const float Body = (Heart + Breath + Tin) * (0.5f + 0.5f * SfxV);
		const float WorldMix = (Hum + Leak + Static) * AmbV + Click * SfxV + (Rover + Drill) * SfxV;
		float WL = WorldMix + Wind * 0.9f * AmbV + LifeL * AmbV;
		float WR = WorldMix + Wind * 1.1f * AmbV + LifeR * AmbV;

		// One-shots
		for (int32 v = Voices.Num() - 1; v >= 0; --v)
		{
			FVoice& V = Voices[v];
			const float S = RenderVoice(V, Dt) * SfxV;
			WL += S * FMath::Sqrt(0.5f * (1.0f - V.Pan)) * 1.41f;
			WR += S * FMath::Sqrt(0.5f * (1.0f + V.Pan)) * 1.41f;
			if (V.Time >= V.Duration)
			{
				Voices.RemoveAtSwap(v);
			}
		}

		SmoothMuffle += (MuffleV - SmoothMuffle) * Smooth * 0.25f;
		if (SmoothMuffle > 0.01f)
		{
			const float Coef = FMath::Lerp(1.0f, 0.035f, SmoothMuffle);
			MuffleL += (WL - MuffleL) * Coef;
			MuffleR += (WR - MuffleR) * Coef;
			WL = MuffleL * (1.0f - 0.35f * SmoothMuffle);
			WR = MuffleR * (1.0f - 0.35f * SmoothMuffle);
		}
		else
		{
			MuffleL = WL;
			MuffleR = WR;
		}

		L += Body + WL + Speech * VoiceV;
		R += Body + WR + Speech * VoiceV;

		// Music
		float ML = 0.0f, MR = 0.0f;
		RenderMusic(ML, MR, Dt);
		L += ML * MusicV;
		R += MR * MusicV;

		OutAudio[f * NumChannels] = SoftClip(L * Master);
		if (NumChannels > 1)
		{
			OutAudio[f * NumChannels + 1] = SoftClip(R * Master);
		}
	}

	for (int32 b = 0; b < 8; ++b)
	{
		Bands[b].store(FMath::Clamp(BandEnv[b] * 6.0f, 0.0f, 1.0f));
	}
	return NumSamples;
}
