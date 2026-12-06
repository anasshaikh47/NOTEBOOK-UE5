#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NotebookGiantBladeVFX.generated.h"

class UPaperFlipbook;
class UPaperFlipbookComponent;
class USceneComponent;

/** Shared pooled Paper2D VFX actor base (zero editor dependencies). */
UCLASS(Abstract)
class NOTEBOOK_API ANotebookPooledVFXActor : public AActor
{
	GENERATED_BODY()

public:
	ANotebookPooledVFXActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	USceneComponent* SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	UPaperFlipbookComponent* PrimaryFlipbook;

	bool IsActiveInPool() const { return bActiveInPool; }
	virtual void DeactivateToPool();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPaperFlipbook* LoadFlipbookCached(TObjectPtr<UPaperFlipbook>& CacheSlot, const TCHAR* AssetPath);
	void BeginPooledPlayback(UPaperFlipbook* Flipbook, bool bLooping, float PlayRate, float InLifetime);

	bool bActiveInPool = false;
	float Elapsed = 0.0f;
	float Lifetime = 0.25f;

public:
	/** Prewarms all Giant Blade VFX pools in World to eliminate first-cast spawn hitches. */
	static void PrewarmGiantBladePools(UWorld* World, int32 MaxDebrisPool = 36);

	template <typename TActor>
	static TActor* AcquireFromPool(UWorld* World);
};

/** Pooled planar ring/circle/swirl/dust VFX actor for Giant Blade cast wind, telegraph, swirl, shockwave, and haze. */
UCLASS()
class NOTEBOOK_API ANotebookInkRingVFX : public ANotebookPooledVFXActor
{
	GENERATED_BODY()

public:
	void ActivateRingVFX(
		const TCHAR* AssetPath,
		const FVector& WorldLocation,
		float StartScale,
		float EndScale,
		float SpinDegPerSec,
		float InLifetime,
		bool bLooping,
		const FLinearColor& StartColor,
		const FLinearColor& EndColor);

	virtual void Tick(float DeltaTime) override;

private:
	float InitialScale = 1.0f;
	float TargetScale = 1.0f;
	float SpinSpeed = 0.0f;
	FLinearColor BeginColor = FLinearColor::White;
	FLinearColor FinishColor = FLinearColor::White;
};

/** Pooled falling Giant Blade actor: drops from top of screen -> cools Blue -> Black -> Fade. */
UCLASS()
class NOTEBOOK_API ANotebookGiantBladeActor : public ANotebookPooledVFXActor
{
	GENERATED_BODY()

public:
	ANotebookGiantBladeActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	UPaperFlipbookComponent* HiltFlipbook;

	void ActivateGiantBlade(
		const FVector& InImpactLocation,
		float DropStartOffsetX,
		float InDropDuration,
		float InBlueToBlackDuration,
		float InBlackToFadeDuration,
		float InBladeScale);

	virtual void DeactivateToPool() override;
	virtual void Tick(float DeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UPaperFlipbook> CachedBladeFlipbook;

	UPROPERTY(Transient)
	TObjectPtr<UPaperFlipbook> CachedHiltFlipbook;

	FVector DropStartLocation = FVector::ZeroVector;
	FVector ImpactLocation = FVector::ZeroVector;
	float DropDuration = 0.167f;
	float BlueToBlackDuration = 0.28f;
	float BlackToFadeDuration = 0.45f;
	float BladeScale = 2.05f;
};

/** Pooled ballistic ink debris shard blasted radially from Giant Blade impact. */
UCLASS()
class NOTEBOOK_API ANotebookInkDebrisActor : public ANotebookPooledVFXActor
{
	GENERATED_BODY()

public:
	void ActivateDebris(
		const FVector& SpawnLocation,
		const FVector& InitialVelocity2D,
		float InitialUpVelocity,
		float SpinDegPerSec,
		float InScale,
		float InLifetime,
		int32 VariantFrame);

	virtual void Tick(float DeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UPaperFlipbook> CachedDebrisFlipbook;

	FVector BaseLocation = FVector::ZeroVector;
	FVector Velocity2D = FVector::ZeroVector;
	float UpVelocity = 0.0f;
	float VerticalOffset = 0.0f;
	float SpinSpeed = 0.0f;
	float VisualScale = 1.0f;
};

/** Pooled persistent crater ink stain on the paper (persists 15 s like defeated bodies). */
UCLASS()
class NOTEBOOK_API ANotebookInkStainActor : public ANotebookPooledVFXActor
{
	GENERATED_BODY()

public:
	void ActivateInkStain(
		const FVector& ImpactCenter,
		float InScale,
		float InLifetime = 15.0f);

	virtual void Tick(float DeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UPaperFlipbook> CachedStainFlipbook;

	float FadeOutDuration = 1.5f;
};
