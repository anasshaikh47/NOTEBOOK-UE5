#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "NotebookHero.generated.h"

class UPaperFlipbook;
class UPaperFlipbookComponent;

UENUM(BlueprintType)
enum class EHeroState : uint8
{
	Idle,
	Run,
	Attack,
	Dash,
	Knockdown
};

UCLASS()
class NOTEBOOK_API ANotebookHero : public ACharacter
{
	GENERATED_BODY()

public:
	ANotebookHero();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|Visual")
	UPaperFlipbookComponent* HeroFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* IdleFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* RunFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* AttackFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* DashFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* KnockdownFlipbook;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|State")
	EHeroState CurrentState = EHeroState::Idle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|State")
	bool bFacingRight = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|State")
	FVector2D LastMoveInput = FVector2D(1.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement")
	float MoveSpeed = 580.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Combat")
	float Health = 100.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Bounds")
	float MinX = -180.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Bounds")
	float MaxX = 350.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Bounds")
	float MinY = -650.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Bounds")
	float MaxY = 650.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float AttackDuration = 0.22f;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float AttackLungeSpeed = 650.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float AttackRange = 145.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float AttackRadius = 90.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float AttackDamage = 50.0f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|State")
	bool bIsInvulnerable = false;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float DashSpeed = 1800.0f;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float DashDuration = 0.12f;

	UPROPERTY(EditAnywhere, Category = "Hero|Combat")
	float DashCooldown = 0.35f;

	UFUNCTION(BlueprintCallable, Category = "Hero|Combat")
	void TriggerKnockdown(FVector KnockbackVelocity, float RecoveryTime = 0.85f);

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

protected:
	virtual void BeginPlay() override;

	void MoveUpDown(float Value);
	void MoveLeftRight(float Value);
	void Attack();
	void Dash();
	void ResetToIdle();
	void ResetDashCooldown();
	void EndInvulnerability();
	void EndHitStop();
	void DestroyInkSlash();
	void SpawnInkSlash(const FVector& Direction);
	void SpawnDashGhosts(const FVector& DashDirection);
	void DestroyDashGhosts();

	void PlayStateFlipbook(UPaperFlipbook* TargetFlipbook, bool bLooping, float PlayRate = 1.0f);
	FVector GetWorldDirectionFromInput(const FVector2D& Input) const;
	FVector GetAimDirection() const;

private:
	FVector2D CurrentMoveInput = FVector2D::ZeroVector;
	FVector ActiveDashDirection = FVector::ZeroVector;
	FTimerHandle StateTimerHandle;
	FTimerHandle DashCooldownTimerHandle;
	FTimerHandle InvulnerabilityTimerHandle;
	FTimerHandle HitStopTimerHandle;
	FTimerHandle InkSlashTimerHandle;
	FTimerHandle DashGhostTimerHandle;
	bool bDashOnCooldown = false;

	UPROPERTY(Transient)
	UPaperFlipbookComponent* InkSlashComponent = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPaperFlipbookComponent>> DashGhostComponents;

public:
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
};
