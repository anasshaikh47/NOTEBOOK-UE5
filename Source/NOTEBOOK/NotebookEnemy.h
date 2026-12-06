#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "NotebookEnemy.generated.h"

class ANotebookHero;
class UPaperFlipbook;
class UPaperFlipbookComponent;

UENUM(BlueprintType)
enum class EEnemyState : uint8
{
	Idle,
	Chase,
	Attack,
	Knockdown,
	Dead
};

UCLASS()
class NOTEBOOK_API ANotebookEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	ANotebookEnemy();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Visual")
	UPaperFlipbookComponent* EnemyFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Animation")
	UPaperFlipbook* IdleFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Animation")
	UPaperFlipbook* RunFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Animation")
	UPaperFlipbook* AttackFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Animation")
	UPaperFlipbook* KnockdownFlipbook;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|State")
	EEnemyState CurrentState = EEnemyState::Idle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Stats")
	float Health = 50.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Movement")
	float ChaseSpeed = 320.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat")
	float AttackRange = 95.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat")
	float AttackDamage = 15.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat")
	float AttackLungeSpeed = 180.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat")
	float AttackCooldown = 1.4f;

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

	void ApplyHitStop(float TimeDilation, float Duration);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void StartAttack(const FVector& Direction);
	void ApplyAttackHit();
	void FinishAttack();
	void ResetAttackCooldown();
	void RecoverFromKnockdown();
	void NotifyDeathToGameMode();
	void FinishDeath();
	void EndHitStop();
	void PlayStateFlipbook(UPaperFlipbook* TargetFlipbook, bool bLooping);
	void FaceDirection(const FVector& Direction);

	TWeakObjectPtr<ANotebookHero> TargetHero;
	FTimerHandle StateTimerHandle;
	FTimerHandle AttackHitTimerHandle;
	FTimerHandle AttackCooldownTimerHandle;
	FTimerHandle HitStopTimerHandle;
	FVector AttackDirection = FVector::ZeroVector;
	float AttackElapsed = 0.0f;
	bool bAttackOnCooldown = false;
	bool bDeathNotified = false;

public:
	virtual void Tick(float DeltaTime) override;
};
