#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TimerManager.h"
#include "NotebookGameMode.generated.h"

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

	void OnEnemyKilled();

protected:
	virtual void BeginPlay() override;

private:
	void SpawnNextWave();
	FVector GetWaveSpawnLocation(int32 EnemyIndex, int32 EnemyCount) const;

	FTimerHandle NextWaveTimerHandle;
	int32 EnemiesRemaining = 0;
};
