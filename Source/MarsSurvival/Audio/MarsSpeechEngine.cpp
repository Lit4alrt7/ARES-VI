#include "Audio/MarsSpeechEngine.h"

#include "MarsSurvival.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/AllowWindowsPlatformAtomics.h"
THIRD_PARTY_INCLUDES_START
#include <mmsystem.h>
#include <mmreg.h>
#include <sapi.h>
THIRD_PARTY_INCLUDES_END
#include "Windows/HideWindowsPlatformAtomics.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

// ----------------------------------------------------------------------------
// Text preparation
// ----------------------------------------------------------------------------

FString MarsSpeech::PrepareText(const FString& In)
{
	FString T = In;
	T.ReplaceInline(TEXT("A.R.I.A.:"), TEXT(""));
	T.ReplaceInline(TEXT("A.R.I.A."), TEXT("Aria"));
	T.ReplaceInline(TEXT("//"), TEXT(", "));
	T.ReplaceInline(TEXT("!!"), TEXT("!"));
	T.ReplaceInline(TEXT("..."), TEXT(", "));

	struct FSub { const TCHAR* From; const TCHAR* To; };
	static const FSub Subs[] =
	{
		{ TEXT("MetHb"), TEXT("met-hemoglobin") }, { TEXT("SaO2"), TEXT("oxygen saturation") }, { TEXT("SpO2"), TEXT("oxygen saturation") },
		{ TEXT("CO2"), TEXT("C O 2") }, { TEXT("H2O"), TEXT("water") }, { TEXT("O2"), TEXT("O 2") }, { TEXT("ClO4-"), TEXT("perchlorate") },
		{ TEXT("kPa"), TEXT(" kilopascals") }, { TEXT("mSv"), TEXT(" millisieverts") }, { TEXT("ppm"), TEXT(" parts per million") },
		{ TEXT("nmol/L"), TEXT(" nanomoles per litre") }, { TEXT("bpm"), TEXT(" beats per minute") }, { TEXT("kWh"), TEXT(" kilowatt hours") },
		{ TEXT("kW"), TEXT(" kilowatts") }, { TEXT("cm2"), TEXT(" square centimetres") }, { TEXT("km/h"), TEXT(" kilometres per hour") },
		{ TEXT("RTG"), TEXT("R T G") }, { TEXT("RV-1"), TEXT("R V 1") }, { TEXT("R-3"), TEXT("R 3") }, { TEXT("EVA"), TEXT("E V A") },
		{ TEXT("LMST"), TEXT("local time") }, { TEXT("SEC-0"), TEXT("sector ") }, { TEXT("J-"), TEXT("junction ") },
		{ TEXT("CAL-"), TEXT("cal ") }, { TEXT("SEIS-"), TEXT("seismic ") }, { TEXT("ICE-"), TEXT("ice ") }, { TEXT("CCTV"), TEXT("C C T V") },
	};
	for (const FSub& S : Subs)
	{
		T.ReplaceInline(S.From, S.To, ESearchCase::CaseSensitive);
	}
	// Symbols a speech engine would read out loud.
	for (const TCHAR* Junk : { TEXT("["), TEXT("]"), TEXT("<"), TEXT(">"), TEXT("_"), TEXT("*"), TEXT("#"), TEXT("|"), TEXT("~") })
	{
		T.ReplaceInline(Junk, TEXT(" "));
	}

	// "-73 C" -> "-73 degrees".
	TArray<FString> Words;
	T.ParseIntoArrayWS(Words);
	for (int32 i = 1; i < Words.Num(); ++i)
	{
		FString& W = Words[i];
		const FString Bare = W.TrimChar(TEXT('.')).TrimChar(TEXT(','));
		if (Bare == TEXT("C") && Words[i - 1].Len() > 0 && FChar::IsDigit(Words[i - 1][Words[i - 1].Len() - 1]))
		{
			W = TEXT("degrees") + W.Mid(1);
		}
	}
	T = FString::Join(Words, TEXT(" "));

	// Scripted alarms are written in capitals; read as shouting (or spelled out) they are tiring. Calm them down.
	int32 Upper = 0, Letters = 0;
	for (const TCHAR C : T)
	{
		if (FChar::IsAlpha(C))
		{
			++Letters;
			Upper += FChar::IsUpper(C) ? 1 : 0;
		}
	}
	if (Letters > 12 && Upper > Letters * 0.6f)
	{
		T = T.ToLower();
		bool bCap = true;
		for (int32 i = 0; i < T.Len(); ++i)
		{
			if (bCap && FChar::IsAlpha(T[i]))
			{
				T[i] = FChar::ToUpper(T[i]);
				bCap = false;
			}
			if (T[i] == TEXT('.') || T[i] == TEXT('!') || T[i] == TEXT('?'))
			{
				bCap = true;
			}
		}
		T.ReplaceInline(TEXT("aria"), TEXT("Aria"));
	}
	return T.TrimStartAndEnd();
}

// ----------------------------------------------------------------------------
// Human delivery: prosody markup
// ----------------------------------------------------------------------------

namespace
{
	/** Hesitation / dash marks that survive PrepareText and become timed silences. */
	const TCHAR* const SpeechEllipsis = TEXT("…");
	const TCHAR* const SpeechDash = TEXT("—");

	FString SignedInt(int32 V)
	{
		return (V > 0 ? TEXT("+") : TEXT("")) + FString::FromInt(V);
	}

	FString BareLower(const FString& Word)
	{
		FString B = Word.ToLower();
		while (B.Len() > 0 && !FChar::IsAlnum(B[B.Len() - 1]))
		{
			B.LeftChopInline(1);
		}
		while (B.Len() > 0 && !FChar::IsAlnum(B[0]))
		{
			B.RightChopInline(1);
		}
		return B;
	}

	bool IsOneOf(const FString& Bare, std::initializer_list<const TCHAR*> List)
	{
		for (const TCHAR* W : List)
		{
			if (Bare == W)
			{
				return true;
			}
		}
		return false;
	}

	/** Sentences with their terminators; a terminator only ends a sentence when a space or the end follows. */
	void SplitSentences(const FString& In, TArray<FString>& Out)
	{
		FString Cur;
		for (int32 i = 0; i < In.Len(); ++i)
		{
			const TCHAR C = In[i];
			Cur.AppendChar(C);
			const bool bTerm = C == TEXT('.') || C == TEXT('?') || C == TEXT('!');
			const bool bNextTerm = i + 1 < In.Len() && (In[i + 1] == TEXT('.') || In[i + 1] == TEXT('?') || In[i + 1] == TEXT('!'));
			if (bTerm && !bNextTerm && (i + 1 >= In.Len() || FChar::IsWhitespace(In[i + 1])))
			{
				Cur.TrimStartAndEndInline();
				if (!Cur.IsEmpty())
				{
					Out.Add(Cur);
				}
				Cur.Reset();
			}
		}
		Cur.TrimStartAndEndInline();
		if (!Cur.IsEmpty())
		{
			Out.Add(Cur);
		}
	}
}

FString MarsSpeech::BuildProsodyXml(const FString& In, float Expressiveness, bool bWarm, uint32 Seed)
{
	const float E = FMath::Clamp(Expressiveness, 0.0f, 1.0f);
	FRandomStream Rng(static_cast<int32>(Seed));
	const float PauseScale = (bWarm ? 1.1f : 0.9f) * (0.6f + 0.4f * E);
	auto Ms = [&Rng, PauseScale](float Lo, float Hi)
	{
		return FMath::RoundToInt(FMath::Lerp(Lo, Hi, Rng.FRand()) * PauseScale);
	};
	auto Silence = [](int32 Msec)
	{
		return FString::Printf(TEXT("<silence msec=\"%d\"/> "), FMath::Max(Msec, 10));
	};

	TArray<FString> Sentences;
	SplitSentences(In, Sentences);
	const int32 N = Sentences.Num();
	FString Out;
	for (int32 s = 0; s < N; ++s)
	{
		TArray<FString> W;
		Sentences[s].ParseIntoArrayWS(W);
		// Real words (not timing marks): the intonation tail is placed on these.
		TArray<int32> Real;
		for (int32 i = 0; i < W.Num(); ++i)
		{
			if (W[i] != SpeechEllipsis && W[i] != SpeechDash)
			{
				Real.Add(i);
			}
		}
		if (Real.Num() == 0)
		{
			continue;
		}
		const FString& LastWord = W[Real.Last()];
		const TCHAR End = LastWord[LastWord.Len() - 1];
		const bool bQuestion = End == TEXT('?');
		const bool bExclaim = End == TEXT('!');
		const bool bWhQuestion = bQuestion && IsOneOf(BareLower(W[Real[0]]),
			{ TEXT("what"), TEXT("why"), TEXT("how"), TEXT("where"), TEXT("when"), TEXT("who"), TEXT("which"), TEXT("whose"), TEXT("what's"), TEXT("how's"), TEXT("where's"), TEXT("who's") });

		// Sentence-level shape: start a touch brighter, settle lower through a long answer, never the same twice.
		int32 Pitch = 0, Rate = 0;
		if (N > 1)
		{
			Pitch = s == 0 ? 1 : (s == N - 1 ? -1 : 0);
		}
		if (Rng.FRand() < 0.55f * E)
		{
			Pitch += Rng.RandRange(-1, 1);
		}
		if (bExclaim)
		{
			Pitch += 2;
			Rate += 1;
		}
		if (Real.Num() <= 3)
		{
			Rate -= 1;   // "Still yes." "Okay." - short reactions land slower
		}
		else if (Real.Num() >= 16)
		{
			Rate += 1;   // long explanations flow
		}

		// One leaned-on word, if the sentence has a natural one.
		int32 Emph = INDEX_NONE;
		for (const int32 i : Real)
		{
			if (IsOneOf(BareLower(W[i]), { TEXT("very"), TEXT("really"), TEXT("never"), TEXT("always"), TEXT("everything"), TEXT("nothing"),
				TEXT("everyone"), TEXT("nobody"), TEXT("absolutely"), TEXT("completely"), TEXT("definitely"), TEXT("exactly"), TEXT("love"),
				TEXT("beautiful"), TEXT("terrible"), TEXT("wonderful"), TEXT("alive"), TEXT("home") }) && Rng.FRand() < 0.75f * E)
			{
				Emph = i;
				break;
			}
		}

		// Intonation tail: yes/no questions rise over the last two words, wh-questions lift a little,
		// statements fall and lengthen on the last word (phrase-final lengthening).
		const int32 TailWords = (bQuestion && !bWhQuestion) ? FMath::Min(2, Real.Num()) : 1;
		const int32 TailStart = Real[Real.Num() - TailWords];
		const int32 TailEnd = Real.Last();
		FString TailOpen, TailClose;
		if (bQuestion && !bWhQuestion)
		{
			TailOpen = FString::Printf(TEXT("<pitch middle=\"%s\">"), *SignedInt(FMath::Max(1, FMath::RoundToInt(4.0f * E))));
			TailClose = TEXT("</pitch>");
		}
		else if (bQuestion)
		{
			TailOpen = TEXT("<pitch middle=\"+1\">");
			TailClose = TEXT("</pitch>");
		}
		else if (!bExclaim)
		{
			const int32 Slow = FMath::Max(1, FMath::RoundToInt(2.0f * E));
			TailOpen = FString::Printf(TEXT("<pitch middle=\"-1\"><rate speed=\"-%d\">"), Slow);
			TailClose = TEXT("</rate></pitch>");
		}

		FString Line;
		for (int32 i = 0; i < W.Num(); ++i)
		{
			if (W[i] == SpeechEllipsis)
			{
				Line += Silence(Ms(260.0f, 380.0f));   // a thinking pause
				continue;
			}
			if (W[i] == SpeechDash)
			{
				Line += Silence(Ms(110.0f, 170.0f));
				continue;
			}
			if (i == TailStart)
			{
				Line += TailOpen;
			}
			Line += i == Emph ? TEXT("<emph>") + W[i] + TEXT("</emph>") : W[i];
			if (i == TailEnd)
			{
				Line += TailClose;
			}
			Line += TEXT(" ");
			const TCHAR Last = W[i][W[i].Len() - 1];
			if (i != TailEnd && (Last == TEXT(',') || Last == TEXT(';') || Last == TEXT(':')))
			{
				Line += Silence(Ms(Last == TEXT(',') ? 35.0f : 80.0f, Last == TEXT(',') ? 95.0f : 150.0f));
			}
		}

		// Wrap the sentence; the last of several trails off a little softer.
		FString Open, Close;
		if (Pitch != 0)
		{
			Open += FString::Printf(TEXT("<pitch middle=\"%s\">"), *SignedInt(FMath::Clamp(Pitch, -3, 3)));
			Close = TEXT("</pitch>") + Close;
		}
		if (Rate != 0)
		{
			Open += FString::Printf(TEXT("<rate speed=\"%s\">"), *SignedInt(FMath::Clamp(Rate, -2, 2)));
			Close = TEXT("</rate>") + Close;
		}
		if (N > 1 && s == N - 1)
		{
			Open += TEXT("<volume level=\"88\">");
			Close = TEXT("</volume>") + Close;
		}
		Out += Open + Line.TrimEnd() + Close + TEXT(" ");

		if (s < N - 1)
		{
			int32 Gap = bQuestion ? Ms(170.0f, 280.0f) : (bExclaim ? Ms(90.0f, 170.0f) : Ms(110.0f, 230.0f));
			if (Real.Num() <= 2)
			{
				Gap += Ms(60.0f, 140.0f);   // a beat after "Okay." or "Ouch."
			}
			Out += Silence(Gap);
		}
	}
	return Out.TrimEnd();
}

// ----------------------------------------------------------------------------
// Human delivery: audio post-process
// ----------------------------------------------------------------------------

void MarsSpeech::Humanize(TArray<float>& Pcm, int32 SampleRate, float Amount, bool bFemale, uint32 Seed, float Depth, float Breathiness)
{
	const float A = FMath::Clamp(Amount, 0.0f, 1.0f);
	const float Sr = static_cast<float>(FMath::Max(SampleRate, 8000));
	if (A <= 0.0f || Pcm.Num() < static_cast<int32>(Sr * 0.25f))
	{
		return;
	}
	FRandomStream Rng(static_cast<int32>(Seed ^ 0x5bd1e995u));
	uint32 NoiseState = Rng.GetUnsignedInt() | 1u;
	auto WhiteNoise = [&NoiseState]()
	{
		NoiseState ^= NoiseState << 13;
		NoiseState ^= NoiseState >> 17;
		NoiseState ^= NoiseState << 5;
		return static_cast<float>(NoiseState & 0xFFFF) / 32768.0f - 1.0f;
	};

	// An inhale: band-limited air with a soft throat resonance; it swells and is cut off as the word starts.
	const float BreathF = bFemale ? 1750.0f : 1300.0f;
	auto AddBreath = [&](int32 EndAt, int32 Len, float Gain)
	{
		const int32 Start = FMath::Max(EndAt - Len, 0);
		const int32 Stop = FMath::Min(EndAt, Pcm.Num());
		if (Stop - Start < 16)
		{
			return;
		}
		const float HpA = FMath::Exp(-2.0f * PI * 450.0f / Sr);
		const float LpC = 1.0f - FMath::Exp(-2.0f * PI * 4200.0f / Sr);
		const float SvF = 2.0f * FMath::Sin(PI * FMath::Min(BreathF, Sr * 0.2f) / Sr);
		float Hp = 0.0f, HpPrev = 0.0f, Lp1 = 0.0f, Lp2 = 0.0f, Low = 0.0f, Band = 0.0f;
		for (int32 i = Start; i < Stop; ++i)
		{
			const float X = static_cast<float>(i - Start) / static_cast<float>(Stop - Start);
			const float Nz = WhiteNoise();
			Hp = HpA * (Hp + Nz - HpPrev);
			HpPrev = Nz;
			Lp1 += LpC * (Hp - Lp1);
			Lp2 += LpC * (Lp1 - Lp2);
			Low += SvF * Band;
			const float High = Lp2 - Low - 0.55f * Band;
			Band += SvF * High;
			const float Shape = FMath::Pow(FMath::Max(FMath::Sin(PI * FMath::Pow(X, 0.62f)), 0.0f), 1.2f);
			Pcm[i] += (Lp2 * 0.55f + Band * 0.45f) * Shape * Gain;
		}
	};
	const float BreathGain = (bFemale ? 0.05f : 0.06f) * A;

	// 1) Half the time she draws a breath before she starts talking.
	if (Rng.FRand() < 0.5f * A)
	{
		const int32 Lead = static_cast<int32>(Sr * 0.2f);
		Pcm.InsertZeroed(0, Lead);
		AddBreath(Lead - static_cast<int32>(Sr * 0.03f), static_cast<int32>(Sr * Rng.FRandRange(0.12f, 0.16f)), BreathGain * 0.8f);
	}

	// 2) Envelope, used to find the gaps between phrases and to ride the air layer on the voice.
	TArray<float> Env;
	Env.SetNumUninitialized(Pcm.Num());
	{
		float Level = 0.0f;
		const float Release = FMath::Exp(-1.0f / (0.012f * Sr));
		for (int32 i = 0; i < Pcm.Num(); ++i)
		{
			Level = FMath::Max(FMath::Abs(Pcm[i]), Level * Release);
			Env[i] = Level;
		}
	}

	// 3) Inhales in most sentence gaps that lead into more speech.
	{
		const float Quiet = 0.02f;
		const int32 MinGap = static_cast<int32>(Sr * 0.15f);
		int32 RunStart = INDEX_NONE;
		bool bHeardSpeech = false;
		int32 GapIndex = 0;
		for (int32 i = 0; i < Pcm.Num(); ++i)
		{
			if (Env[i] < Quiet)
			{
				if (RunStart == INDEX_NONE)
				{
					RunStart = i;
				}
				continue;
			}
			if (RunStart != INDEX_NONE && bHeardSpeech && i - RunStart >= MinGap)
			{
				const float Chance = (GapIndex == 0 ? 0.8f : 0.55f) * A;
				++GapIndex;
				if (Rng.FRand() < Chance)
				{
					const int32 Room = i - RunStart - static_cast<int32>(Sr * 0.07f);
					const int32 Len = FMath::Min(Room, static_cast<int32>(Sr * Rng.FRandRange(0.13f, 0.21f)));
					if (Len >= static_cast<int32>(Sr * 0.08f))
					{
						AddBreath(i - static_cast<int32>(Sr * Rng.FRandRange(0.02f, 0.05f)), Len, BreathGain * Rng.FRandRange(0.75f, 1.1f));
					}
				}
			}
			RunStart = INDEX_NONE;
			bHeardSpeech = true;
		}
	}

	// 4) A little air on the voice itself (breathy, not hissy): high-passed noise riding the envelope.
	{
		const float HpA = FMath::Exp(-2.0f * PI * 2200.0f / Sr);
		float Hp = 0.0f, HpPrev = 0.0f;
		const float Air = (bFemale ? 0.03f : 0.018f) * A + 0.025f * FMath::Clamp(Breathiness, 0.0f, 1.0f);
		for (int32 i = 0; i < Pcm.Num(); ++i)
		{
			const float Nz = WhiteNoise();
			Hp = HpA * (Hp + Nz - HpPrev);
			HpPrev = Nz;
			Pcm[i] += Hp * Env[i] * Air;
		}
	}

	// 5) Slow, random pitch drift (about +-12 cents): resample along a smooth random curve so the voice
	//    never sits dead flat the way a synthesiser does. Length is preserved on average.
	{
		const float DriftDepth = 0.007f * A;
		const double Body = 1.0 - 0.06 * FMath::Clamp(Depth, 0.0f, 1.0f);   // < 1: played slower = deeper, fuller
		const float Step = 0.22f;   // seconds between drift targets
		const int32 Num = Pcm.Num();
		TArray<float> Points;
		const int32 NumPoints = static_cast<int32>(Num / (Step * Sr)) + 4;
		Points.Reserve(NumPoints);
		for (int32 k = 0; k < NumPoints; ++k)
		{
			Points.Add(Rng.FRandRange(-1.0f, 1.0f));
		}
		TArray<float> Out;
		Out.Reserve(Num + 64);
		double Pos = 0.0;
		while (Pos < Num - 2)
		{
			const float T = static_cast<float>(Pos) / (Step * Sr);
			const int32 K = FMath::Min(static_cast<int32>(T), NumPoints - 2);
			const float Fk = T - K;
			const float M = FMath::Lerp(Points[K], Points[K + 1], 0.5f - 0.5f * FMath::Cos(Fk * PI));
			const int32 I = static_cast<int32>(Pos);
			const float Fx = static_cast<float>(Pos - I);
			const float Xm1 = Pcm[FMath::Max(I - 1, 0)];
			const float X0 = Pcm[I];
			const float X1 = Pcm[I + 1];
			const float X2 = Pcm[FMath::Min(I + 2, Num - 1)];
			const float C1 = 0.5f * (X1 - Xm1);
			const float C2 = Xm1 - 2.5f * X0 + 2.0f * X1 - 0.5f * X2;
			const float C3 = 0.5f * (X2 - Xm1) + 1.5f * (X0 - X1);
			Out.Add(((C3 * Fx + C2) * Fx + C1) * Fx + X0);
			Pos += Body + DriftDepth * M;
		}
		Pcm = MoveTemp(Out);
	}

	// Keep the peak where the renderer put it.
	float Peak = 0.0f;
	for (const float S : Pcm)
	{
		Peak = FMath::Max(Peak, FMath::Abs(S));
	}
	if (Peak > 0.85f)
	{
		const float Gain = 0.82f / Peak;
		for (float& S : Pcm)
		{
			S *= Gain;
		}
	}
}

// ----------------------------------------------------------------------------
// SAPI rendering (Windows)
// ----------------------------------------------------------------------------

#if PLATFORM_WINDOWS
namespace
{
	/** Minimal COM reference holder (no ATL in this module). */
	template <typename T>
	struct TComRef
	{
		T* Ptr = nullptr;
		TComRef() = default;
		TComRef(const TComRef&) = delete;
		TComRef& operator=(const TComRef&) = delete;
		~TComRef() { Reset(); }
		void Reset() { if (Ptr) { Ptr->Release(); Ptr = nullptr; } }
		T** Out() { Reset(); return &Ptr; }
		T* Get() const { return Ptr; }
		T* operator->() const { return Ptr; }
		explicit operator bool() const { return Ptr != nullptr; }
	};

	const wchar_t* const OneCoreVoices = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices";
	const wchar_t* const DesktopVoices = L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices";

	/** English voice of the wanted gender in a SAPI token category; the preferred name wins. Caller releases. */
	ISpObjectToken* FindVoice(const wchar_t* CategoryId, bool bFemale, const FString& Preferred)
	{
		TComRef<ISpObjectTokenCategory> Category;
		if (FAILED(::CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL, IID_ISpObjectTokenCategory, reinterpret_cast<void**>(Category.Out()))))
		{
			return nullptr;
		}
		if (FAILED(Category->SetId(CategoryId, 0)))
		{
			return nullptr;
		}
		TComRef<IEnumSpObjectTokens> Tokens;
		const wchar_t* Required = bFemale ? L"Language=409;Gender=Female" : L"Language=409;Gender=Male";
		if (FAILED(Category->EnumTokens(Required, nullptr, Tokens.Out())) || !Tokens)
		{
			return nullptr;
		}
		ULONG Count = 0;
		Tokens->GetCount(&Count);
		ISpObjectToken* Best = nullptr;
		for (ULONG i = 0; i < Count; ++i)
		{
			ISpObjectToken* Token = nullptr;
			if (FAILED(Tokens->Next(1, &Token, nullptr)) || !Token)
			{
				break;
			}
			LPWSTR Name = nullptr;
			Token->GetStringValue(nullptr, &Name);
			const bool bPreferred = Name && !Preferred.IsEmpty() && FString(Name).Contains(Preferred);
			if (Name)
			{
				::CoTaskMemFree(Name);
			}
			if (!Best || bPreferred)
			{
				if (Best)
				{
					Best->Release();
				}
				Best = Token;
				if (bPreferred)
				{
					break;
				}
			}
			else
			{
				Token->Release();
			}
		}
		return Best;
	}

	bool SpeakToPcm(ISpObjectToken* Voice, const FString& Xml, TArray<float>& OutMono, int32& OutRate)
	{
		TComRef<ISpVoice> SpVoice;
		if (FAILED(::CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, reinterpret_cast<void**>(SpVoice.Out()))))
		{
			return false;
		}
		if (Voice && FAILED(SpVoice->SetVoice(Voice)))
		{
			return false;
		}

		TComRef<IStream> Memory;
		if (FAILED(::CreateStreamOnHGlobal(nullptr, 1, Memory.Out())))
		{
			return false;
		}
		TComRef<ISpStream> Stream;
		if (FAILED(::CoCreateInstance(CLSID_SpStream, nullptr, CLSCTX_ALL, IID_ISpStream, reinterpret_cast<void**>(Stream.Out()))))
		{
			return false;
		}
		constexpr int32 Rate = 22050;
		WAVEFORMATEX Format = {};
		Format.wFormatTag = WAVE_FORMAT_PCM;
		Format.nChannels = 1;
		Format.nSamplesPerSec = Rate;
		Format.wBitsPerSample = 16;
		Format.nBlockAlign = 2;
		Format.nAvgBytesPerSec = Rate * 2;
		Format.cbSize = 0;
		if (FAILED(Stream->SetBaseStream(Memory.Get(), SPDFID_WaveFormatEx, &Format)))
		{
			return false;
		}
		if (FAILED(SpVoice->SetOutput(Stream.Get(), 1)))
		{
			return false;
		}
		const HRESULT Spoken = SpVoice->Speak(*Xml, SPF_IS_XML | SPF_PURGEBEFORESPEAK, nullptr);
		SpVoice->SetOutput(nullptr, 0);
		if (FAILED(Spoken))
		{
			return false;
		}

		LARGE_INTEGER Zero = {};
		ULARGE_INTEGER End = {};
		Memory->Seek(Zero, STREAM_SEEK_CUR, &End);
		HGLOBAL Handle = nullptr;
		if (FAILED(::GetHGlobalFromStream(Memory.Get(), &Handle)) || !Handle || End.QuadPart < 64)
		{
			return false;
		}
		const uint8* Bytes = static_cast<const uint8*>(::GlobalLock(Handle));
		if (!Bytes)
		{
			return false;
		}
		int64 Offset = 0;
		if (End.QuadPart > 44 && Bytes[0] == 'R' && Bytes[1] == 'I' && Bytes[2] == 'F' && Bytes[3] == 'F')
		{
			Offset = 44; // a WAV header slipped in: skip it
		}
		const int64 NumSamples = (static_cast<int64>(End.QuadPart) - Offset) / 2;
		const int16* Samples = reinterpret_cast<const int16*>(Bytes + Offset);
		OutMono.SetNumUninitialized(static_cast<int32>(NumSamples));
		float Peak = 0.0f;
		for (int64 i = 0; i < NumSamples; ++i)
		{
			const float S = Samples[i] / 32768.0f;
			OutMono[static_cast<int32>(i)] = S;
			Peak = FMath::Max(Peak, FMath::Abs(S));
		}
		::GlobalUnlock(Handle);

		// Even loudness from line to line: normalise to a fixed peak.
		if (Peak > 0.01f)
		{
			const float Gain = 0.8f / Peak;
			for (float& S : OutMono)
			{
				S *= Gain;
			}
		}
		OutRate = Rate;
		return OutMono.Num() > Rate / 10;
	}
}
#endif

bool MarsSpeech::Render(const FMarsSpeechRequest& Request, TArray<float>& OutMono, int32& OutSampleRate)
{
	OutMono.Reset();
#if PLATFORM_WINDOWS
	const bool bExpressive = Request.Expressiveness > 0.0f;
	FString Source = Request.Text;
	if (bExpressive)
	{
		// Keep hesitations and spoken dashes as timing marks (PrepareText would flatten them into commas).
		Source.ReplaceInline(TEXT("..."), TEXT(" … "));
		Source.ReplaceInline(TEXT(" - "), TEXT(" — "));
		Source.ReplaceInline(TEXT("—"), TEXT(" — "));
	}
	const FString Text = PrepareText(Source);
	if (Text.IsEmpty())
	{
		return false;
	}
	const uint32 Seed = Request.Seed != 0 ? Request.Seed : GetTypeHash(Text);
	FString Escaped = Text;
	Escaped.ReplaceInline(TEXT("&"), TEXT("&amp;"));
	Escaped.ReplaceInline(TEXT("<"), TEXT("&lt;"));
	Escaped.ReplaceInline(TEXT(">"), TEXT("&gt;"));
	if (bExpressive)
	{
		Escaped = BuildProsodyXml(Escaped, Request.Expressiveness, Request.bWarm, Seed);
	}
	else if (Request.bWarm)
	{
		// Unhurried, conversational phrasing: a breath at each sentence end and a beat at commas.
		Escaped.ReplaceInline(TEXT(". "), TEXT(". <silence msec=\"170\"/> "));
		Escaped.ReplaceInline(TEXT("? "), TEXT("? <silence msec=\"190\"/> "));
		Escaped.ReplaceInline(TEXT("! "), TEXT("! <silence msec=\"150\"/> "));
		Escaped.ReplaceInline(TEXT(", "), TEXT(", <silence msec=\"45\"/> "));
	}
	const FString Xml = FString::Printf(TEXT("<rate absspeed=\"%d\"><pitch absmiddle=\"%d\">%s</pitch></rate>"),
		FMath::Clamp(Request.Rate, -10, 10), FMath::Clamp(Request.Pitch, -10, 10), *Escaped);

	const HRESULT Init = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	const bool bUninit = SUCCEEDED(Init);
	bool bOk = false;
	// The newer OneCore voices sound better; the classic desktop voices are the fallback.
	for (const wchar_t* Category : { OneCoreVoices, DesktopVoices })
	{
		ISpObjectToken* Voice = FindVoice(Category, Request.bFemale, Request.PreferredVoice);
		if (!Voice)
		{
			Voice = FindVoice(Category, !Request.bFemale, FString()); // any English voice beats no voice
		}
		if (Voice)
		{
			bOk = SpeakToPcm(Voice, Xml, OutMono, OutSampleRate);
			Voice->Release();
		}
		if (bOk)
		{
			break;
		}
	}
	if (bUninit)
	{
		::CoUninitialize();
	}
	if (!bOk)
	{
		UE_LOG(LogMarsSurvival, Warning, TEXT("A.R.I.A. voice: no English Windows speech voice could render a line - using the synth voice."));
	}
	else if (bExpressive)
	{
		Humanize(OutMono, OutSampleRate, Request.Expressiveness, Request.bFemale, Seed, Request.Depth, Request.Breathiness);
	}
	return bOk;
#else
	return false;
#endif
}
