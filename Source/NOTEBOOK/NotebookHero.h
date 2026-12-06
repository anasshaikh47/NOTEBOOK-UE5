#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "Containers/Ticker.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"
#include "NotebookHero.generated.h"

class ANotebookEnemy;
class UPaperFlipbook;
class UPaperFlipbookComponent;

/** Procedural impact camera shake pattern scaled by FNotebookAttackData::CameraShakeScale. */
UCLASS()
class NOTEBOOK_API UNotebookHitShakePattern : public UCameraShakePattern
{
	GENERATED_BODY()

private:
	virtual void GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const override;
	virtual void StartShakePatternImpl(const FCameraShakePatternStartParams& Params) override;
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual bool IsFinishedImpl() const override;

	float Elapsed = 0.0f;
	float Duration = 0.14f;
};

UCLASS()
class NOTEBOOK_API UNotebookHitCameraShake : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UNotebookHitCameraShake(const FObjectInitializer& ObjectInitializer);
};

UENUM(BlueprintType)
enum class EHeroState : uint8
{
	Idle,
	Run,
	Attack,
	Dash,
	Jump,
	Knockdown
};

UENUM(BlueprintType)
enum class ESkillPhase : uint8
{
	None,
	Windup,
	Active,
	Recovery
};

/** Data-driven attack definition keyed directly to native 24 FPS flipbook frame indices. */
USTRUCT(BlueprintType)
struct FNotebookAttackData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
	TObjectPtr<UPaperFlipbook> Flipbook = nullptr;

	/** Native flipbook frame rate (24 FPS) and play rate (1.0 = exact 1:1 with baked frames). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "1.0"))
	float FrameRate = 24.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0.1"))
	float PlayRate = 1.0f;

	/** Inclusive flipbook frame index range for forward lunge motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0"))
	int32 LungeStartFrame = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0"))
	int32 LungeEndFrame = 8;

	/** Inclusive flipbook frame index range when the hitbox is live (each target hit at most once). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0"))
	int32 ActiveStartFrame = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0"))
	int32 ActiveEndFrame = 8;

	/** Flipbook frame index when the pooled ANotebookSlashSmear crescent spawns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|VFX", meta = (ClampMin = "0"))
	int32 SmearSpawnFrame = 6;

	/** Inclusive flipbook frame index range during which a buffered attack chains into the next cut. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0"))
	int32 ComboWindowStartFrame = 9;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0"))
	int32 ComboWindowEndFrame = 14;

	/** Frame index from which Dash / Jump recovery cancel is permitted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Timing", meta = (ClampMin = "0"))
	int32 RecoveryCancelFrame = 9;

	/** How far the body travels on the strike, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Motion")
	float LungeDistance = 85.0f;

	/** Small step backward during windup frames before LungeStartFrame, in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Motion")
	float PullbackDistance = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Hitbox")
	float Damage = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Hitbox")
	float HitRange = 135.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Hitbox")
	float HitRadius = 78.0f;

	/** Added to aim direction. Alternating signs read as a flowing katana exchange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|VFX")
	float SlashYawDegrees = 0.0f;

	/** Planar tilt of the crescent smear on the notebook page, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|VFX")
	float SmearRollDegrees = 0.0f;

	/** Base scale applied to the pooled ANotebookSlashSmear actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|VFX", meta = (ClampMin = "0.25"))
	float SmearScale = 1.35f;

	/** Mirrors the crescent sweep across the cut axis (true for upward/backhand slashes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|VFX")
	bool bFlipSmear = false;

	/** Sprite lean across the swing, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Feel")
	float BodyLeanDegrees = 16.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Feel", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float HitStopDilation = 0.18f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Feel", meta = (ClampMin = "0.0"))
	float HitStopDuration = 0.035f;

	/** Camera shake scale triggered on enemy hit (0 = disabled). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack|Feel", meta = (ClampMin = "0.0"))
	float CameraShakeScale = 0.75f;
};

/** Single data struct containing all tunable parameters for the Giant Blade ultimate skill. */
USTRUCT(BlueprintType)
struct FNotebookGiantBladeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade")
	TObjectPtr<UPaperFlipbook> Flipbook = nullptr;

	/** Windup cast time while Hero raises sword & ink-wind + telegraph circle appear (8 frames @ 24 FPS). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.05"))
	float CastTime = 0.333f;

	/** Time for the massive blue blade to drop from top of screen onto the target point (4 frames @ 24 FPS). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.04"))
	float BladeDropTime = 0.167f;

	/** AoE impact radius around target point in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "40.0"))
	float AoERadius = 340.0f;

	/** Target point forward offset ahead of hero aim direction, clamped to arena bounds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade")
	float ForwardOffset = 120.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "1.0"))
	float Damage = 120.0f;

	/** Outward radial knockback speed applied to surviving enemies on impact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.0"))
	float Knockback = 720.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.5"))
	float Cooldown = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float HitStopDilation = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.0"))
	float HitStopDuration = 0.065f;

	/** Global world time dilation factor on Giant Blade impact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float WorldTimeDilation = 0.32f;

	/** Real-time duration of world slow-mo before restoring 1.0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.0"))
	float WorldTimeDilationDuration = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.0"))
	float CameraShakeScale = 2.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0"))
	int32 DebrisCountPC = 36;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0", ClampMax = "24"))
	int32 DebrisCountMobile = 24;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.05"))
	float BladeBlueToBlackTime = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "0.05"))
	float BladeBlackToFadeTime = 0.45f;

	/** Duration ink stain remains on the paper (matches defeated body lifetime). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skill|GiantBlade", meta = (ClampMin = "1.0"))
	float InkStainLifetime = 15.0f;
};

/** Tunable parameters for melee cone aim-assist and target-stopping lunge behavior. */
USTRUCT(BlueprintType)
struct FNotebookAimAssistConfig
{
	GENERATED_BODY()

	/** Half-angle of primary directional target acquisition cone (+/-70 degrees around input/facing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AimAssist", meta = (ClampMin = "5.0", ClampMax = "180.0"))
	float ConeHalfAngleDegrees = 70.0f;

	/** Maximum range inside directional aim cone to lock onto the nearest living enemy (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AimAssist", meta = (ClampMin = "20.0"))
	float ConeSearchRange = 260.0f;

	/** Fallback omni-directional snap radius when no living enemy is inside the aim cone (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AimAssist", meta = (ClampMin = "20.0"))
	float FallbackOmniRange = 160.0f;

	/** Minimum clearance distance before the target where lunge stops to avoid overlapping (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AimAssist", meta = (ClampMin = "10.0"))
	float LungeStopDistance = 70.0f;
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
	UPaperFlipbook* AttackUpFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* AttackFinisherFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* DashFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* JumpFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* KnockdownFlipbook;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Animation")
	UPaperFlipbook* SkillGiantBladeFlipbook;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|State")
	EHeroState CurrentState = EHeroState::Idle;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|State")
	bool bFacingRight = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|State")
	FVector2D LastMoveInput = FVector2D(1.0f, 0.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement")
	float MoveSpeed = 580.0f;

	/** Flipbook rate at full speed. Lower speeds scale the stride down with velocity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "0.4", ClampMax = "2.5"))
	float RunStrideRate = 1.2f;

	/** How quickly velocity catches the stick. Higher is snappier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "1.0"))
	float RunAccelSharpness = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "1.0"))
	float RunStopSharpness = 6.0f;

	/** How quickly the body turns when the stick changes direction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "1.0"))
	float RunTurnSharpness = 14.0f;

	/** Page-lift on each step, in cm. The body is lowest when a foot plants. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "0.0"))
	float RunBobHeight = 6.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement")
	float RunLeanDegrees = 8.0f;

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

	/** Katana string. Empty at startup is filled with the default three-cut 24 FPS combo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Combat")
	TArray<FNotebookAttackData> KatanaCombo;

	/** All Giant Blade skill timings, AoE, hit-stop, time dilation, shake, and debris tuning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Skill")
	FNotebookGiantBladeData GiantBladeData;

	/** Tunable cone angle, snap radii, and lunge stopping clearance for KatanaCombo aim assist. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Combat")
	FNotebookAimAssistConfig AimAssistConfig;

	static constexpr int32 GiantBladeSkillIndex = 3;

	UFUNCTION(BlueprintCallable, Category = "Hero|Skill")
	void TriggerGiantBladeDebug();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|Combat")
	int32 ActiveSkillIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hero|Combat")
	ESkillPhase SkillPhase = ESkillPhase::None;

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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "0.2"))
	float JumpDuration = 0.52f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "10.0"))
	float JumpPeakHeight = 95.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hero|Movement", meta = (ClampMin = "100.0"))
	float JumpMoveSpeed = 640.0f;

	bool IsAirborne() const { return CurrentState == EHeroState::Jump && JumpHeight > 22.0f; }

	UFUNCTION(BlueprintCallable, Category = "Hero|Combat")
	void TriggerKnockdown(FVector KnockbackVelocity, float RecoveryTime = 0.85f);

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void MoveUpDown(float Value);
	void MoveLeftRight(float Value);
	void Attack();
	void Dash();
	void StartJump();
	void UseGiantBladeSkill();
	void StartGiantBladeSkill(bool bBypassCooldown = false);
	void AdvanceGiantBladeSkill(float DeltaTime);
	void ResolveGiantBladeImpact();
	void ResetGiantBladeCooldown();
	void ApplyGlobalTimeDilation(float Dilation, float RealDurationSeconds);
	void RestoreGlobalTimeDilation();
	void UpdateJump(float DeltaTime);
	void ResetToIdle();
	void ResetDashCooldown();
	void EndInvulnerability();
	void EndHitStop();
	void SpawnDashGhosts(const FVector& DashDirection);
	void DestroyDashGhosts();

	void PlayStateFlipbook(UPaperFlipbook* TargetFlipbook, bool bLooping, float PlayRate = 1.0f);
	FVector GetWorldDirectionFromInput(const FVector2D& Input) const;
	FVector GetAimDirection() const;
	ANotebookEnemy* FindBestAttackTarget(const FVector& ConeCenterDir, FVector& OutAimDir, bool& bOutUsedCone) const;
	void DrawAimAssistDebug() const;
	void EnsureDefaultKatanaCombo();
	void StartSkillStep(int32 StepIndex);
	void AdvanceSkill(float DeltaTime);
	void ApplySkillMotion(const FNotebookAttackData& Step, int32 CurrentFrame, float DeltaTime);
	void ResolveSkillHit(const FNotebookAttackData& Step, int32 CurrentFrame);
	void SpawnAttackSmear(const FNotebookAttackData& Step);
	void UpdateSkillPresentation(const FNotebookAttackData& Step, int32 TotalFrames);
	void RestoreHeroPose();
	void UpdateLocomotion(float DeltaTime);
	void ApplyRunPose(float Plant, float Cycle);
	void CancelSkillMotion();
	int32 GetAttackTotalFrames(const FNotebookAttackData& Step) const;
	float GetAttackDuration(const FNotebookAttackData& Step) const;
	int32 GetCurrentAttackFrame(const FNotebookAttackData& Step, int32 TotalFrames) const;
	bool CanCancelAttack() const;

private:
	FVector2D CurrentMoveInput = FVector2D::ZeroVector;
	FVector ActiveDashDirection = FVector::ZeroVector;
	FTimerHandle StateTimerHandle;
	FTimerHandle DashCooldownTimerHandle;
	FTimerHandle InvulnerabilityTimerHandle;
	FTimerHandle HitStopTimerHandle;
	FTimerHandle DashGhostTimerHandle;
	FTimerHandle GiantBladeCooldownTimerHandle;
	FTimerHandle GlobalDilationTimerHandle;
	FTSTicker::FDelegateHandle GlobalDilationTickerHandle;
	bool bDashOnCooldown = false;
	bool bGiantBladeOnCooldown = false;
	bool bGiantBladeDropped = false;
	bool bGiantBladeImpactResolved = false;
	bool bGlobalDilationActive = false;
	bool bComboBuffered = false;
	bool bSmearSpawnedForStep = false;
	bool bLoggedActiveFrameForStep = false;
	int32 CurrentAttackFrame = 0;
	float SkillElapsed = 0.0f;
	double GlobalDilationRestoreRealTime = 0.0;
	FVector GiantBladeImpactCenter = FVector::ZeroVector;
	FVector SkillDirection = FVector(0.0f, 1.0f, 0.0f);
	FVector HeroPoseLocation = FVector(0.0f, 0.0f, 15.0f);
	FVector SmoothedMoveDirection = FVector(0.0f, 1.0f, 0.0f);
	float RunBlend = 0.0f;
	float JumpElapsed = 0.0f;
	float JumpHeight = 0.0f;

	TArray<TWeakObjectPtr<AActor>> HitActorsThisStep;
	TWeakObjectPtr<ANotebookEnemy> ActiveAttackTarget;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UPaperFlipbookComponent>> DashGhostComponents;

public:
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
};
