#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NotebookSlashSmear.generated.h"

class UPaperFlipbook;
class UPaperFlipbookComponent;
class USceneComponent;

/** Pooled runtime slash crescent VFX actor driven by native 24 FPS Paper2D flipbook playback. */
UCLASS()
class NOTEBOOK_API ANotebookSlashSmear : public AActor
{
	GENERATED_BODY()

public:
	ANotebookSlashSmear();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SlashSmear")
	USceneComponent* SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "SlashSmear")
	UPaperFlipbookComponent* SmearFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SlashSmear")
	TObjectPtr<UPaperFlipbook> SlashCrescentFlipbook;

	/** Pre-allocates pooled smear actors for the given world to avoid runtime spawn hitches. */
	static void PrewarmPool(UWorld* World, int32 Count = 4);

	/** Acquires an inactive smear actor from the world's pool or spawns a new one. */
	static ANotebookSlashSmear* AcquireFromPool(UWorld* World);

	/** Activates this pooled smear aligned to AimDirection in the XY notebook plane. */
	void ActivateSmear(
		const FVector& WorldLocation,
		const FVector& AimDirection,
		float RollDegrees,
		float BaseScale,
		bool bFlipVertical,
		float PlayRate = 1.0f,
		const FLinearColor& Tint = FLinearColor(0.95f, 0.98f, 1.0f, 1.0f));

	/** Returns this actor back to its world pool without destroying it. */
	void DeactivateToPool();

	bool IsActiveInPool() const { return bActiveInPool; }

	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void EnsureFlipbookLoaded();

	bool bActiveInPool = false;
	float Elapsed = 0.0f;
	float Duration = 0.25f;
	float ActiveBaseScale = 1.45f;
	bool bActiveFlipVertical = false;
	FLinearColor ActiveTint = FLinearColor::White;
};
