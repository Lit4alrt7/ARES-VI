#pragma once

#include "CoreMinimal.h"
#include "Stations/MarsStations.h"
#include "MarsCctvBank.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UMaterialInstanceDynamic;

/**
 * Command-room CCTV bank: four live feeds (Airlock, J-2 corridor, Engineering, Xenolab) rendered by scene
 * captures into low-res render targets (PS1-grade, a few frames per second, refreshed only while you are
 * near). As the infection progresses the feeds glitch with static - and between the bursts the creature
 * stands in an empty corridor, staring into the lens. It exists only on camera
 * (bVisibleInSceneCaptureOnly): walk there and nothing is in the room.
 */
UCLASS(Blueprintable)
class MARSSURVIVAL_API AMarsCctvBank : public AMarsStationBase
{
	GENERATED_BODY()

public:
	AMarsCctvBank();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void Interact_Implementation(AMarsCharacter* C) override;
	virtual FText GetInteractionPrompt_Implementation(AMarsCharacter* C) const override;

	/** Put the thing on a feed now (also used by the dev command MarsFeedGhost). */
	void SpawnFeedGhost(int32 Feed);

	// ---- Fullscreen security monitor (UMarsCctvWidget) ----
	int32 GetFeedCount() const { return Targets.Num(); }
	class UTextureRenderTarget2D* GetFeedTarget(int32 Feed) const { return Targets.IsValidIndex(Feed) ? Targets[Feed].Get() : nullptr; }
	FString GetFeedLabel(int32 Feed) const { return FeedNames.IsValidIndex(Feed) ? FeedNames[Feed] : FString(); }
	float GetFeedStatic(int32 Feed) const { return Static.IsValidIndex(Feed) ? Static[Feed] : 0.0f; }
	/** Index of the feed whose label / module matches (e.g. "XENO"), or 0. */
	int32 FindFeed(const TCHAR* Match) const;
	/** The monitor is showing this feed full-screen (-1: nobody is watching). It refreshes at ~15 fps. */
	void SetFullscreenFeed(int32 Feed) { FullscreenFeed = Feed; }
	/** Switching cameras: may put the creature in front of the lens (1) or let it dart across the frame (2). */
	int32 OnFeedSwitched(int32 Feed);
	/** 0..1 how sick the viewer is (static and scare odds). */
	float GetViewerSeverity() const;

protected:
	virtual FString GetScreenText() const override;

private:
	void SetupFeeds();
	void AddFeed(const FVector& CamWorld, const FRotator& CamRot, AActor* Module, const FString& Label, TArray<UStaticMeshComponent*>& Meshes, UMaterialInterface* ScreenMat);

	UPROPERTY(Transient)
	TArray<TObjectPtr<USceneCaptureComponent2D>> Captures;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextureRenderTarget2D>> Targets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Screens;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> FeedModules;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> CameraProps;

	TArray<FString> FeedNames;
	TArray<float> Static;
	int32 NextCapture = 0;
	float CaptureTimer = 0.0f;
	float GhostTimer = 15.0f;
	int32 SelectedFeed = 0;
	bool bFeedsReady = false;
	int32 FullscreenFeed = -1;
	float FullscreenTimer = 0.0f;
	double LastScare = -100.0;
	FVector PadLocation = FVector::ZeroVector;
};
