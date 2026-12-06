#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TimerManager.h"
#include "NotebookGameMode.generated.h"

class ANotebookEnemy;

USTRUCT(BlueprintType)
struct FNotebookCrowdConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Spawn")
	float SpawnStaggerMin = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Spawn")
	float SpawnStaggerMax = 0.40f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Spawn")
	float MinEnemySpawnSpacing = 90.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Spawn")
	float MinHeroSpawnDistance = 420.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Slots")
	float SlotRadiusMin = 130.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Slots")
	float SlotRadiusMax = 220.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Slots")
	float CircleOrbitSpeed = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Tokens", meta = (ClampMin = "1"))
	int32 MaxConcurrentAttackersPC = 2;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Tokens", meta = (ClampMin = "1", ClampMax = "2"))
	int32 MaxConcurrentAttackersMobile = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Separation")
	float MinSeparationDistance = 64.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Separation")
	float SpatialGridCellSize = 64.0f;
};

UCLASS()
class NOTEBOOK_API ANotebookGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ANotebookGameMode();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Waves")
	int32 CurrentWave = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Waves")
	int32 EnemiesKilled = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd")
	FNotebookCrowdConfig CrowdConfig;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Bounds")
	float ArenaMinX = -175.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Bounds")
	float ArenaMaxX = 345.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Bounds")
	float ArenaMinY = -635.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crowd|Bounds")
	float ArenaMaxY = 635.0f;

	void OnEnemyKilled();
	virtual void Tick(float DeltaTime) override;

	void RegisterEnemy(ANotebookEnemy* Enemy);
	void UnregisterEnemy(ANotebookEnemy* Enemy);
	void ReassignSurroundSlots();

	bool TryAcquireAttackToken(ANotebookEnemy* Enemy);
	void ReleaseAttackToken(ANotebookEnemy* Enemy);
	bool HasAttackToken(const ANotebookEnemy* Enemy) const;
	int32 GetMaxConcurrentAttackers() const;

	FVector GetEnemySlotLocation(const ANotebookEnemy* Enemy, const FVector& HeroLocation) const;
	FVector ComputeSpatialSeparation(const ANotebookEnemy* Enemy) const;
	FVector ClampToArena(const FVector& Location) const;

protected:
	virtual void BeginPlay() override;

private:
	struct FEnemySlotData
	{
		float AngleRad = 0.0f;
		float Radius = 160.0f;
	};

	void SpawnNextWave();
	void SpawnNextQueuedEnemy();
	void BuildWaveSpawnQueue(int32 EnemyCount);
	void RebuildSpatialGrid();
	FIntPoint GetGridCell(const FVector& Location) const;

	FTimerHandle NextWaveTimerHandle;
	FTimerHandle StaggerSpawnTimerHandle;
	int32 EnemiesRemaining = 0;
	TArray<FVector> PendingSpawnLocations;

	TArray<TWeakObjectPtr<ANotebookEnemy>> ActiveEnemies;
	TArray<TWeakObjectPtr<ANotebookEnemy>> AttackTokenHolders;
	TMap<TWeakObjectPtr<ANotebookEnemy>, FEnemySlotData> AssignedSlots;
	TMap<FIntPoint, TArray<TWeakObjectPtr<ANotebookEnemy>>> SpatialGrid;
};
