#pragma once

#include "CoreMinimal.h"

/** One line for the platform text-to-speech voice. */
struct FMarsSpeechRequest
{
	FString Text;
	bool bFemale = false;
	/** Voice name fragment to prefer, e.g. "David" or "Mark" (falls back to any voice of the right gender). */
	FString PreferredVoice;
	/** -10 .. 10 (0 = the voice's normal speed). */
	int32 Rate = 0;
	/** -10 .. 10 (0 = the voice's normal pitch). */
	int32 Pitch = 0;
	/** Warm delivery: short breaths between sentences and after commas (A.R.I.A.'s feminine profile). */
	bool bWarm = false;
	/**
	 * Human delivery, 0..1. Above zero each sentence gets its own intonation (a settling pitch across the
	 * line, lifted yes/no questions, lengthened phrase endings, jittered pauses, a softer last sentence) and
	 * the rendered audio gets quiet inhales in the gaps, a slow natural pitch drift and a little air.
	 */
	float Expressiveness = 0.0f;
	/** Varies the pauses, breaths and drift from line to line (0 = derive from the text). */
	uint32 Seed = 0;
	/**
	 * 0..1: a fuller, deeper body. The rendered voice is played back up to 6 % slower, which lowers the whole
	 * vocal tract (formants and pitch together, like a bigger chest) and relaxes the cadence a touch.
	 */
	float Depth = 0.0f;
	/** 0..1 extra breathiness (air on the voice) on top of the expressive pass. */
	float Breathiness = 0.0f;
};

/**
 * Clear speech for A.R.I.A. and the crew audio logs, rendered by the Windows speech API (SAPI 5,
 * the English voices that ship with Windows) into PCM in memory. The game mixes that PCM itself
 * (UMarsProceduralSynth), so the voice follows the volume settings and gets a light radio tint.
 * No voice is cloned and no audio files are shipped. Other platforms report "unavailable" and the
 * caller falls back to the procedural formant voice.
 */
namespace MarsSpeech
{
	/** Blocking render to mono float PCM (-1..1). Run it on a worker thread. False if no voice could speak. */
	MARSSURVIVAL_API bool Render(const FMarsSpeechRequest& Request, TArray<float>& OutMono, int32& OutSampleRate);

	/** HUD text -> something a speech engine reads naturally (units spelled out, shouting toned down). */
	MARSSURVIVAL_API FString PrepareText(const FString& Text);

	/**
	 * Prepared, XML-escaped text -> SAPI XML body with per-sentence prosody (see Expressiveness).
	 * Pure string work, exposed for tests.
	 */
	MARSSURVIVAL_API FString BuildProsodyXml(const FString& EscapedText, float Expressiveness, bool bWarm, uint32 Seed);

	/** Post-process rendered speech in place: inhales in sentence gaps, slow pitch drift, a little air. */
	MARSSURVIVAL_API void Humanize(TArray<float>& Mono, int32 SampleRate, float Amount, bool bFemale, uint32 Seed, float Depth = 0.0f, float Breathiness = 0.0f);
}
