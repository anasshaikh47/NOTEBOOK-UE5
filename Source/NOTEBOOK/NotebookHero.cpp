#include "NotebookHero.h"

#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "NotebookEnemy.h"
#include "NotebookGiantBladeVFX.h"
#include "NotebookSlashSmear.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Engine/EngineTypes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"
#include "UObject/ConstructorHelpers.h"

static TAutoConsoleVariable<int32> CVarNotebookDebugHitbox(
	TEXT("nb.DebugHitbox"),
	0,
	TEXT("Draw active hero katana hitboxes and log hit frames (0 = off, 1 = on)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarNotebookDebugGiantBlade(
	TEXT("nb.DebugGiantBlade"),
	0,
	TEXT("Draw Giant Blade AoE radius and log cast/impact/dilation events (0 = off, 1 = on)."),
	ECVF_Default);

static FAutoConsoleCommandWithWorld CCmdTriggerGiantBlade(
	TEXT("nb.TriggerGiantBlade"),
	TEXT("Immediately triggers the Giant Blade skill on the Hero, bypassing cooldown."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (!World)
		{
			return;
		}
		if (ANotebookHero* Hero = Cast<ANotebookHero>(
			UGameplayStatics::GetActorOfClass(World, ANotebookHero::StaticClass())))
		{
			Hero->TriggerGiantBladeDebug();
		}
	}));

void UNotebookHitShakePattern::GetShakePatternInfoImpl(FCameraShakeInfo& OutInfo) const
{
	OutInfo.Duration = FCameraShakeDuration(Duration);
	OutInfo.BlendIn = 0.0f;
	OutInfo.BlendOut = 0.06f;
}

void UNotebookHitShakePattern::StartShakePatternImpl(const FCameraShakePatternStartParams& Params)
{
	static_cast<void>(Params);
	Elapsed = 0.0f;
}

void UNotebookHitShakePattern::UpdateShakePatternImpl(
	const FCameraShakePatternUpdateParams& Params,
	FCameraShakePatternUpdateResult& OutResult)
{
	Elapsed += Params.DeltaTime;
	const float Alpha = FMath::Clamp(Elapsed / FMath::Max(Duration, 0.01f), 0.0f, 1.0f);
	const float Decay = (1.0f - Alpha) * (1.0f - Alpha);
	OutResult.Location = FVector(
		FMath::Sin(Elapsed * 115.0f) * 6.0f * Decay,
		FMath::Cos(Elapsed * 92.0f) * 7.5f * Decay,
		0.0f);
}

bool UNotebookHitShakePattern::IsFinishedImpl() const
{
	return Elapsed >= Duration;
}

UNotebookHitCameraShake::UNotebookHitCameraShake(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSingleInstance = false;
	SetRootShakePattern(
		ObjectInitializer.CreateDefaultSubobject<UNotebookHitShakePattern>(this, TEXT("HitShakePattern")));
}

ANotebookHero::ANotebookHero()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessPlayer = EAutoReceiveInput::Player0;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	HeroFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("HeroFlipbook"));
	HeroFlipbook->SetupAttachment(RootComponent);
	HeroFlipbook->SetRelativeLocation(FVector(0.0f, 0.0f, 15.0f));
	HeroFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
	HeroFlipbook->SetRelativeScale3D(FVector(1.5f, 1.5f, 1.5f));

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> IdleAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Idle.FB_Hero_Idle"));
	if (!IdleFlipbook && IdleAsset.Succeeded())
	{
		IdleFlipbook = IdleAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> RunAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Run.FB_Hero_Run"));
	if (!RunFlipbook && RunAsset.Succeeded())
	{
		RunFlipbook = RunAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> AttackAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Attack.FB_Hero_Attack"));
	if (!AttackFlipbook && AttackAsset.Succeeded())
	{
		AttackFlipbook = AttackAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> AttackUpAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Attack_Up.FB_Hero_Attack_Up"));
	if (!AttackUpFlipbook && AttackUpAsset.Succeeded())
	{
		AttackUpFlipbook = AttackUpAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> AttackFinisherAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Attack_Finisher.FB_Hero_Attack_Finisher"));
	if (!AttackFinisherFlipbook && AttackFinisherAsset.Succeeded())
	{
		AttackFinisherFlipbook = AttackFinisherAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> DashAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Dash.FB_Hero_Dash"));
	if (!DashFlipbook && DashAsset.Succeeded())
	{
		DashFlipbook = DashAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> JumpAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Jump.FB_Hero_Jump"));
	if (!JumpFlipbook && JumpAsset.Succeeded())
	{
		JumpFlipbook = JumpAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> KnockdownAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Knockdown.FB_Hero_Knockdown"));
	if (!KnockdownFlipbook && KnockdownAsset.Succeeded())
	{
		KnockdownFlipbook = KnockdownAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> GiantBladeAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Skill_GiantBlade.FB_Hero_Skill_GiantBlade"));
	if (!SkillGiantBladeFlipbook && GiantBladeAsset.Succeeded())
	{
		SkillGiantBladeFlipbook = GiantBladeAsset.Object;
		GiantBladeData.Flipbook = SkillGiantBladeFlipbook;
	}

	if (HeroFlipbook)
	{
		HeroFlipbook->SetFlipbook(IdleFlipbook);
		HeroFlipbook->SetLooping(true);
		HeroFlipbook->Play();
		HeroFlipbook->SetVisibility(true);
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->GravityScale = 0.0f;
	Movement->DefaultLandMovementMode = MOVE_Flying;
	Movement->SetMovementMode(MOVE_Flying);
	Movement->bConstrainToPlane = true;
	Movement->SetPlaneConstraintNormal(FVector(0.0f, 0.0f, 1.0f));
	Movement->SetPlaneConstraintOrigin(GetActorLocation());
	Movement->MaxFlySpeed = MoveSpeed;
	Movement->MaxAcceleration = 8000.0f;
	Movement->BrakingDecelerationFlying = 0.0f;

	EnsureDefaultKatanaCombo();
}

void ANotebookHero::BeginPlay()
{
	Super::BeginPlay();

	AutoPossessPlayer = EAutoReceiveInput::Player0;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->GravityScale = 0.0f;
	Movement->DefaultLandMovementMode = MOVE_Flying;
	Movement->SetMovementMode(MOVE_Flying);
	Movement->bConstrainToPlane = true;
	Movement->SetPlaneConstraintNormal(FVector(0.0f, 0.0f, 1.0f));
	Movement->SetPlaneConstraintOrigin(GetActorLocation());
	Movement->MaxFlySpeed = MoveSpeed;
	Movement->MaxAcceleration = 8000.0f;
	Movement->BrakingDecelerationFlying = 0.0f;

	if (UPaperFlipbook* LoadedIdle = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Idle.FB_Hero_Idle")))
	{
		IdleFlipbook = LoadedIdle;
	}
	if (UPaperFlipbook* LoadedRun = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Run.FB_Hero_Run")))
	{
		RunFlipbook = LoadedRun;
	}
	if (UPaperFlipbook* LoadedAttack = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Attack.FB_Hero_Attack")))
	{
		AttackFlipbook = LoadedAttack;
	}
	if (UPaperFlipbook* LoadedAttackUp = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Attack_Up.FB_Hero_Attack_Up")))
	{
		AttackUpFlipbook = LoadedAttackUp;
	}
	if (UPaperFlipbook* LoadedAttackFinisher = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Attack_Finisher.FB_Hero_Attack_Finisher")))
	{
		AttackFinisherFlipbook = LoadedAttackFinisher;
	}
	if (UPaperFlipbook* LoadedDash = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Dash.FB_Hero_Dash")))
	{
		DashFlipbook = LoadedDash;
	}
	if (UPaperFlipbook* LoadedJump = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Jump.FB_Hero_Jump")))
	{
		JumpFlipbook = LoadedJump;
	}
	if (UPaperFlipbook* LoadedKnockdown = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Knockdown.FB_Hero_Knockdown")))
	{
		KnockdownFlipbook = LoadedKnockdown;
	}
	if (UPaperFlipbook* LoadedGiantBlade = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Skill_GiantBlade.FB_Hero_Skill_GiantBlade")))
	{
		SkillGiantBladeFlipbook = LoadedGiantBlade;
		GiantBladeData.Flipbook = LoadedGiantBlade;
	}

	EnsureDefaultKatanaCombo();
	if (KatanaCombo.IsValidIndex(0) && AttackFlipbook)
	{
		KatanaCombo[0].Flipbook = AttackFlipbook;
	}
	if (KatanaCombo.IsValidIndex(1))
	{
		KatanaCombo[1].Flipbook = AttackUpFlipbook ? AttackUpFlipbook : AttackFlipbook;
	}
	if (KatanaCombo.IsValidIndex(2))
	{
		KatanaCombo[2].Flipbook = AttackFinisherFlipbook ? AttackFinisherFlipbook : AttackFlipbook;
	}
	for (FNotebookAttackData& Step : KatanaCombo)
	{
		if (!Step.Flipbook)
		{
			Step.Flipbook = AttackFlipbook;
		}
	}

	ANotebookSlashSmear::PrewarmPool(GetWorld(), 4);
	ANotebookPooledVFXActor::PrewarmGiantBladePools(GetWorld(), FMath::Max(GiantBladeData.DebrisCountPC, 24));

	SetActorHiddenInGame(false);
	if (HeroFlipbook)
	{
		HeroFlipbook->SetRelativeLocation(FVector(0.0f, 0.0f, 15.0f));
		HeroFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
		HeroFlipbook->SetRelativeScale3D(FVector(1.5f, bFacingRight ? 1.5f : -1.5f, 1.5f));
		HeroFlipbook->SetVisibility(true, true);
		HeroFlipbook->SetHiddenInGame(false);
		HeroFlipbook->SetFlipbook(IdleFlipbook);
		HeroFlipbook->SetLooping(true);
		HeroFlipbook->Play();
	}

	if (GetController() == nullptr)
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
		{
			PC->Possess(this);
			PC->SetInputMode(FInputModeGameOnly());
		}
	}

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->SetInputMode(FInputModeGameOnly());
		EnableInput(PC);
	}
}

void ANotebookHero::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreGlobalTimeDilation();
	Super::EndPlay(EndPlayReason);
}

void ANotebookHero::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (bGlobalDilationActive)
	{
		const UWorld* World = GetWorld();
		if (!World || UGameplayStatics::IsGamePaused(World) || FPlatformTime::Seconds() >= GlobalDilationRestoreRealTime)
		{
			RestoreGlobalTimeDilation();
		}
	}

	const FVector ActorLocation = GetActorLocation();
	const FVector ClampedLocation(
		FMath::Clamp(ActorLocation.X, MinX, MaxX),
		FMath::Clamp(ActorLocation.Y, MinY, MaxY),
		ActorLocation.Z);

	if (!ActorLocation.Equals(ClampedLocation, KINDA_SMALL_NUMBER))
	{
		SetActorLocation(ClampedLocation, false, nullptr, ETeleportType::TeleportPhysics);
	}

	if (CurrentState == EHeroState::Attack)
	{
		AdvanceSkill(DeltaTime);
	}
	else if (CurrentState == EHeroState::Jump)
	{
		UpdateJump(DeltaTime);
	}
	else if (CurrentState == EHeroState::Dash)
	{
		GetCharacterMovement()->Velocity = ActiveDashDirection * DashSpeed;
	}
	else if (CurrentState == EHeroState::Idle || CurrentState == EHeroState::Run)
	{
		UpdateLocomotion(DeltaTime);
	}
	else if (CurrentState == EHeroState::Knockdown)
	{
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			FVector Velocity = Movement->Velocity;
			Velocity.Z = 0.0f;
			Movement->Velocity = FMath::VInterpTo(Velocity, FVector::ZeroVector, DeltaTime, 4.0f);
		}
	}

	if (CVarNotebookDebugHitbox.GetValueOnGameThread() != 0)
	{
		DrawAimAssistDebug();
	}
}

void ANotebookHero::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindAxis("MoveUpDown", this, &ANotebookHero::MoveUpDown);
	PlayerInputComponent->BindAxis("MoveLeftRight", this, &ANotebookHero::MoveLeftRight);
	PlayerInputComponent->BindAction("Attack", IE_Pressed, this, &ANotebookHero::Attack);
	PlayerInputComponent->BindAction("Dash", IE_Pressed, this, &ANotebookHero::Dash);
	PlayerInputComponent->BindAction("Jump", IE_Pressed, this, &ANotebookHero::StartJump);
	PlayerInputComponent->BindAction("GiantBladeSkill", IE_Pressed, this, &ANotebookHero::UseGiantBladeSkill);
}

void ANotebookHero::MoveUpDown(float Value)
{
	CurrentMoveInput.Y = Value;
	if (!CurrentMoveInput.IsNearlyZero())
	{
		LastMoveInput = CurrentMoveInput;
	}
}

void ANotebookHero::MoveLeftRight(float Value)
{
	CurrentMoveInput.X = Value;
	if (!CurrentMoveInput.IsNearlyZero())
	{
		LastMoveInput = CurrentMoveInput;
	}

	if (!FMath::IsNearlyZero(Value))
	{
		bFacingRight = Value > 0.0f;

		if (HeroFlipbook)
		{
			FVector CurrentScale = HeroFlipbook->GetRelativeScale3D();
			CurrentScale.X = 1.5f;
			CurrentScale.Y = bFacingRight ? 1.5f : -1.5f;
			CurrentScale.Z = 1.5f;
			HeroFlipbook->SetRelativeScale3D(CurrentScale);
		}
	}
}

void ANotebookHero::Attack()
{
	if (CurrentState == EHeroState::Knockdown || CurrentState == EHeroState::Dash)
	{
		return;
	}

	if (CurrentState == EHeroState::Attack)
	{
		if (ActiveSkillIndex != GiantBladeSkillIndex)
		{
			bComboBuffered = true;
		}
		return;
	}

	EnsureDefaultKatanaCombo();
	StartSkillStep(0);
}

void ANotebookHero::Dash()
{
	const bool bSkillCancel = CanCancelAttack();
	if ((CurrentState != EHeroState::Idle && CurrentState != EHeroState::Run && CurrentState != EHeroState::Jump && !bSkillCancel) || bDashOnCooldown)
	{
		return;
	}

	if (bSkillCancel)
	{
		CancelSkillMotion();
	}
	JumpHeight = 0.0f;
	JumpElapsed = 0.0f;
	RestoreHeroPose();

	const FVector2D DashInput = CurrentMoveInput.IsNearlyZero()
		? FVector2D(bFacingRight ? 1.0f : -1.0f, 0.0f)
		: CurrentMoveInput;
	ActiveDashDirection = GetWorldDirectionFromInput(DashInput);

	GetWorldTimerManager().ClearTimer(StateTimerHandle);
	CurrentState = EHeroState::Dash;
	PlayStateFlipbook(DashFlipbook, false, 2.2f);

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
	SpawnDashGhosts(ActiveDashDirection);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxFlySpeed = FMath::Max(MoveSpeed, DashSpeed);
	Movement->Velocity = ActiveDashDirection * DashSpeed;

	bDashOnCooldown = true;
	GetWorldTimerManager().SetTimer(
		StateTimerHandle,
		this,
		&ANotebookHero::ResetToIdle,
		DashDuration,
		false);
	GetWorldTimerManager().SetTimer(
		DashCooldownTimerHandle,
		this,
		&ANotebookHero::ResetDashCooldown,
		DashCooldown,
		false);
}

void ANotebookHero::StartJump()
{
	const bool bSkillCancel = CanCancelAttack();
	if (CurrentState != EHeroState::Idle && CurrentState != EHeroState::Run && !bSkillCancel)
	{
		return;
	}

	if (bSkillCancel)
	{
		CancelSkillMotion();
	}

	GetWorldTimerManager().ClearTimer(StateTimerHandle);
	CurrentState = EHeroState::Jump;
	JumpElapsed = 0.0f;
	JumpHeight = 0.0f;
	RunBlend = 0.0f;

	const float FlipbookLength = (JumpFlipbook && JumpFlipbook->GetTotalDuration() > 0.05f)
		? JumpFlipbook->GetTotalDuration()
		: 0.50f;
	const float JumpPlayRate = FlipbookLength / FMath::Max(JumpDuration, 0.15f);
	PlayStateFlipbook(JumpFlipbook, false, JumpPlayRate);
}

void ANotebookHero::UpdateJump(float DeltaTime)
{
	JumpElapsed += DeltaTime;
	const float Duration = FMath::Max(JumpDuration, 0.15f);
	const float Alpha = FMath::Clamp(JumpElapsed / Duration, 0.0f, 1.0f);

	// Smooth parabolic aerial arc: fast takeoff, floaty folded-knee apex, clean landing
	JumpHeight = 4.0f * JumpPeakHeight * Alpha * (1.0f - Alpha);

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		const bool bPassThrough = (Alpha > 0.16f && Alpha < 0.84f);
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, bPassThrough ? ECR_Ignore : ECR_Block);
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		const bool bHasInput = CurrentMoveInput.SizeSquared() > 0.04f;
		const FVector WishDir = bHasInput ? GetWorldDirectionFromInput(CurrentMoveInput) : FVector::ZeroVector;
		const FVector TargetVel = WishDir * JumpMoveSpeed * FMath::Clamp(CurrentMoveInput.Size(), 0.0f, 1.0f);
		FVector Velocity = Movement->Velocity;
		Velocity.Z = 0.0f;
		Velocity = FMath::VInterpTo(Velocity, TargetVel, DeltaTime, bHasInput ? 7.5f : 3.5f);
		Velocity.Z = 0.0f;
		Movement->MaxFlySpeed = FMath::Max(MoveSpeed, JumpMoveSpeed);
		Movement->Velocity = Velocity;
	}

	if (HeroFlipbook)
	{
		const float Facing = bFacingRight ? 1.0f : -1.0f;
		const float AirLiftScale = 1.0f + 0.08f * FMath::Sin(Alpha * PI);
		const float AirTilt = FMath::Sin(Alpha * 2.0f * PI) * 6.0f * Facing;
		HeroFlipbook->SetRelativeLocation(HeroPoseLocation + FVector(0.0f, 0.0f, JumpHeight));
		HeroFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f + AirTilt));
		HeroFlipbook->SetRelativeScale3D(FVector(1.5f * AirLiftScale, 1.5f * AirLiftScale * Facing, 1.5f));
	}

	if (Alpha >= 1.0f)
	{
		JumpHeight = 0.0f;
		JumpElapsed = 0.0f;
		ResetToIdle();
	}
}

void ANotebookHero::TriggerKnockdown(FVector KnockbackVelocity, float RecoveryTime)
{
	if (bIsInvulnerable || CurrentState == EHeroState::Dash || IsAirborne())
	{
		return;
	}

	bIsInvulnerable = true;
	JumpHeight = 0.0f;
	JumpElapsed = 0.0f;
	CancelSkillMotion();
	if (HeroFlipbook)
	{
		HeroFlipbook->SetSpriteColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.55f));
	}
	GetWorldTimerManager().SetTimer(
		InvulnerabilityTimerHandle,
		this,
		&ANotebookHero::EndInvulnerability,
		1.2f,
		false);

	GetWorldTimerManager().ClearTimer(StateTimerHandle);
	CurrentState = EHeroState::Knockdown;
	PlayStateFlipbook(KnockdownFlipbook, false);

	const FVector PlanarKnockback(KnockbackVelocity.X, KnockbackVelocity.Y, 0.0f);
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxFlySpeed = FMath::Max(MoveSpeed, PlanarKnockback.Size());
	Movement->Velocity = PlanarKnockback;

	GetWorldTimerManager().SetTimer(
		StateTimerHandle,
		this,
		&ANotebookHero::ResetToIdle,
		RecoveryTime,
		false);
}

void ANotebookHero::ResetToIdle()
{
	GetWorldTimerManager().ClearTimer(StateTimerHandle);
	CurrentState = EHeroState::Idle;
	ActiveSkillIndex = INDEX_NONE;
	SkillPhase = ESkillPhase::None;
	bComboBuffered = false;
	bSmearSpawnedForStep = false;
	bLoggedActiveFrameForStep = false;
	bGiantBladeDropped = false;
	bGiantBladeImpactResolved = false;
	CurrentAttackFrame = 0;
	HitActorsThisStep.Reset();
	ActiveAttackTarget.Reset();
	JumpElapsed = 0.0f;
	JumpHeight = 0.0f;
	ActiveDashDirection = FVector::ZeroVector;
	RestoreHeroPose();

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->MaxFlySpeed = MoveSpeed;
	PlayStateFlipbook(IdleFlipbook, true);
}

void ANotebookHero::ResetDashCooldown()
{
	bDashOnCooldown = false;
}

void ANotebookHero::EndInvulnerability()
{
	bIsInvulnerable = false;
	if (HeroFlipbook)
	{
		HeroFlipbook->SetSpriteColor(FLinearColor::White);
	}
}

void ANotebookHero::PlayStateFlipbook(UPaperFlipbook* TargetFlipbook, bool bLooping, float PlayRate)
{
	if (!HeroFlipbook || !TargetFlipbook)
	{
		return;
	}

	const bool bFlipbookChanged = (HeroFlipbook->GetFlipbook() != TargetFlipbook);
	if (bFlipbookChanged)
	{
		HeroFlipbook->SetFlipbook(TargetFlipbook);
	}

	HeroFlipbook->SetLooping(bLooping);
	HeroFlipbook->SetPlayRate(PlayRate);
	if (!bLooping)
	{
		HeroFlipbook->PlayFromStart();
	}
	else if (bFlipbookChanged || !HeroFlipbook->IsPlaying())
	{
		HeroFlipbook->Play();
	}
}

void ANotebookHero::UpdateLocomotion(float DeltaTime)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}

	const bool bHasInput = CurrentMoveInput.SizeSquared() > 0.04f;
	FVector DesiredVelocity = FVector::ZeroVector;
	if (bHasInput)
	{
		const FVector WishDirection = GetWorldDirectionFromInput(CurrentMoveInput);
		if (SmoothedMoveDirection.IsNearlyZero())
		{
			SmoothedMoveDirection = WishDirection;
		}
		else
		{
			SmoothedMoveDirection = FMath::VInterpTo(
				SmoothedMoveDirection,
				WishDirection,
				DeltaTime,
				RunTurnSharpness).GetSafeNormal();
			if (SmoothedMoveDirection.IsNearlyZero())
			{
				SmoothedMoveDirection = WishDirection;
			}
		}

		const float InputScale = FMath::Clamp(CurrentMoveInput.Size(), 0.0f, 1.0f);
		DesiredVelocity = SmoothedMoveDirection * MoveSpeed * InputScale;
	}

	FVector Velocity = Movement->Velocity;
	Velocity.Z = 0.0f;
	Velocity = FMath::VInterpTo(
		Velocity,
		DesiredVelocity,
		DeltaTime,
		bHasInput ? RunAccelSharpness : RunStopSharpness);
	Velocity.Z = 0.0f;
	Movement->MaxFlySpeed = MoveSpeed;
	Movement->Velocity = Velocity;

	const float Speed = Velocity.Size2D();
	if (CurrentState == EHeroState::Idle && bHasInput && Speed > 36.0f)
	{
		CurrentState = EHeroState::Run;
		PlayStateFlipbook(RunFlipbook, true);
	}
	else if (CurrentState == EHeroState::Run && !bHasInput && Speed < 48.0f)
	{
		CurrentState = EHeroState::Idle;
		PlayStateFlipbook(IdleFlipbook, true);
	}

	const float TargetBlend = (CurrentState == EHeroState::Run) ? 1.0f : 0.0f;
	RunBlend = FMath::FInterpTo(RunBlend, TargetBlend, DeltaTime, 9.0f);

	if (!HeroFlipbook)
	{
		return;
	}

	if (RunBlend <= 0.02f)
	{
		RunBlend = 0.0f;
		RestoreHeroPose();
		return;
	}

	if (CurrentState == EHeroState::Run && HeroFlipbook->GetFlipbook() == RunFlipbook)
	{
		const float Rate = FMath::GetMappedRangeValueClamped(
			FVector2D(48.0f, FMath::Max(MoveSpeed, 48.0f)),
			FVector2D(0.62f, RunStrideRate),
			Speed);
		HeroFlipbook->SetPlayRate(Rate);
		const float Length = FMath::Max(HeroFlipbook->GetFlipbookLength(), 0.05f);
		const float Cycle = HeroFlipbook->GetPlaybackPosition() / Length;
		const float Plant = FMath::Abs(FMath::Sin(Cycle * 2.0f * PI));
		ApplyRunPose(Plant, Cycle);
		return;
	}

	ApplyRunPose(1.0f, 0.0f);
}

void ANotebookHero::ApplyRunPose(float Plant, float Cycle)
{
	if (!HeroFlipbook)
	{
		return;
	}

	const float Weight = FMath::Clamp(RunBlend, 0.0f, 1.0f);
	const float Lift = (1.0f - Plant) * RunBobHeight * Weight;
	const float Surge = FMath::Sin(Cycle * 2.0f * PI) * 3.5f * Weight;
	const float Facing = bFacingRight ? 1.0f : -1.0f;
	const float Lean = RunLeanDegrees * Weight * Facing;
	const float Pulse = 1.0f + (0.5f - Plant) * 0.05f * Weight;

	HeroFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f + Lean));
	HeroFlipbook->SetRelativeLocation(HeroPoseLocation + FVector(0.0f, Surge * Facing, Lift));
	HeroFlipbook->SetRelativeScale3D(FVector(1.5f * Pulse, 1.5f * Pulse * Facing, 1.5f));
}

FVector ANotebookHero::GetWorldDirectionFromInput(const FVector2D& Input) const
{
	return FVector(-Input.Y, Input.X, 0.0f).GetSafeNormal();
}

FVector ANotebookHero::GetAimDirection() const
{
	if (!LastMoveInput.IsNearlyZero())
	{
		return GetWorldDirectionFromInput(LastMoveInput);
	}

	return FVector(0.0f, bFacingRight ? 1.0f : -1.0f, 0.0f);
}

float ANotebookHero::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (bIsInvulnerable || CurrentState == EHeroState::Dash || IsAirborne())
	{
		return 0.0f;
	}

	const float AppliedDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.0f, Health - AppliedDamage);
	if (Health <= 0.0f)
	{
		CancelSkillMotion();
		RestoreGlobalTimeDilation();
	}
	return AppliedDamage;
}

void ANotebookHero::EndHitStop()
{
	CustomTimeDilation = 1.0f;
}

void ANotebookHero::EnsureDefaultKatanaCombo()
{
	if (KatanaCombo.Num() > 0)
	{
		return;
	}

	// Cut 1: FB_Hero_Attack (15 frames @ 24 FPS, 0.625s)
	FNotebookAttackData DrawCut;
	DrawCut.Flipbook = AttackFlipbook;
	DrawCut.FrameRate = 24.0f;
	DrawCut.PlayRate = 1.0f;
	DrawCut.LungeStartFrame = 5;
	DrawCut.LungeEndFrame = 8;
	DrawCut.ActiveStartFrame = 6;
	DrawCut.ActiveEndFrame = 8;
	DrawCut.SmearSpawnFrame = 6;
	DrawCut.ComboWindowStartFrame = 9;
	DrawCut.ComboWindowEndFrame = 14;
	DrawCut.RecoveryCancelFrame = 9;
	DrawCut.LungeDistance = 85.0f;
	DrawCut.PullbackDistance = 20.0f;
	DrawCut.Damage = 25.0f;
	DrawCut.HitRange = 135.0f;
	DrawCut.HitRadius = 78.0f;
	DrawCut.SlashYawDegrees = -18.0f;
	DrawCut.SmearRollDegrees = -8.0f;
	DrawCut.SmearScale = 1.35f;
	DrawCut.bFlipSmear = false;
	DrawCut.BodyLeanDegrees = 18.0f;
	DrawCut.HitStopDilation = 0.22f;
	DrawCut.HitStopDuration = 0.032f;
	DrawCut.CameraShakeScale = 0.65f;

	// Cut 2: FB_Hero_Attack_Up (15 frames @ 24 FPS, 0.625s)
	FNotebookAttackData ReturnCut;
	ReturnCut.Flipbook = AttackUpFlipbook ? AttackUpFlipbook : AttackFlipbook;
	ReturnCut.FrameRate = 24.0f;
	ReturnCut.PlayRate = 1.0f;
	ReturnCut.LungeStartFrame = 5;
	ReturnCut.LungeEndFrame = 8;
	ReturnCut.ActiveStartFrame = 6;
	ReturnCut.ActiveEndFrame = 8;
	ReturnCut.SmearSpawnFrame = 6;
	ReturnCut.ComboWindowStartFrame = 9;
	ReturnCut.ComboWindowEndFrame = 14;
	ReturnCut.RecoveryCancelFrame = 9;
	ReturnCut.LungeDistance = 115.0f;
	ReturnCut.PullbackDistance = 12.0f;
	ReturnCut.Damage = 25.0f;
	ReturnCut.HitRange = 148.0f;
	ReturnCut.HitRadius = 82.0f;
	ReturnCut.SlashYawDegrees = 18.0f;
	ReturnCut.SmearRollDegrees = 22.0f;
	ReturnCut.SmearScale = 1.42f;
	ReturnCut.bFlipSmear = true;
	ReturnCut.BodyLeanDegrees = -15.0f;
	ReturnCut.HitStopDilation = 0.20f;
	ReturnCut.HitStopDuration = 0.036f;
	ReturnCut.CameraShakeScale = 0.80f;

	// Cut 3: FB_Hero_Attack_Finisher (21 frames @ 24 FPS, 0.875s)
	FNotebookAttackData Finisher;
	Finisher.Flipbook = AttackFinisherFlipbook ? AttackFinisherFlipbook : AttackFlipbook;
	Finisher.FrameRate = 24.0f;
	Finisher.PlayRate = 1.0f;
	Finisher.LungeStartFrame = 6;
	Finisher.LungeEndFrame = 10;
	Finisher.ActiveStartFrame = 7;
	Finisher.ActiveEndFrame = 10;
	Finisher.SmearSpawnFrame = 7;
	Finisher.ComboWindowStartFrame = 21;
	Finisher.ComboWindowEndFrame = 20;
	Finisher.RecoveryCancelFrame = 12;
	Finisher.LungeDistance = 165.0f;
	Finisher.PullbackDistance = 14.0f;
	Finisher.Damage = 50.0f;
	Finisher.HitRange = 168.0f;
	Finisher.HitRadius = 96.0f;
	Finisher.SlashYawDegrees = 0.0f;
	Finisher.SmearRollDegrees = -32.0f;
	Finisher.SmearScale = 1.72f;
	Finisher.bFlipSmear = false;
	Finisher.BodyLeanDegrees = 14.0f;
	Finisher.HitStopDilation = 0.08f;
	Finisher.HitStopDuration = 0.055f;
	Finisher.CameraShakeScale = 1.45f;

	KatanaCombo.Add(DrawCut);
	KatanaCombo.Add(ReturnCut);
	KatanaCombo.Add(Finisher);
}

int32 ANotebookHero::GetAttackTotalFrames(const FNotebookAttackData& Step) const
{
	if (Step.Flipbook && Step.Flipbook->GetNumFrames() > 0)
	{
		return Step.Flipbook->GetNumFrames();
	}
	return 15;
}

float ANotebookHero::GetAttackDuration(const FNotebookAttackData& Step) const
{
	const float Rate = FMath::Max(Step.PlayRate, 0.1f);
	if (Step.Flipbook && Step.Flipbook->GetTotalDuration() > 0.02f)
	{
		return Step.Flipbook->GetTotalDuration() / Rate;
	}
	const float FPS = FMath::Max(Step.FrameRate, 1.0f);
	return static_cast<float>(GetAttackTotalFrames(Step)) / (FPS * Rate);
}

int32 ANotebookHero::GetCurrentAttackFrame(const FNotebookAttackData& Step, int32 TotalFrames) const
{
	const int32 MaxFrame = FMath::Max(TotalFrames - 1, 0);
	UPaperFlipbook* ExpectedFlipbook = Step.Flipbook ? Step.Flipbook.Get() : AttackFlipbook;
	if (HeroFlipbook && ExpectedFlipbook && HeroFlipbook->GetFlipbook() == ExpectedFlipbook)
	{
		return FMath::Clamp(HeroFlipbook->GetPlaybackPositionInFrames(), 0, MaxFrame);
	}

	const int32 FallbackFrame = FMath::FloorToInt(
		SkillElapsed * FMath::Max(Step.FrameRate, 1.0f) * FMath::Max(Step.PlayRate, 0.1f));
	return FMath::Clamp(FallbackFrame, 0, MaxFrame);
}

bool ANotebookHero::CanCancelAttack() const
{
	if (CurrentState != EHeroState::Attack)
	{
		return false;
	}

	if (ActiveSkillIndex == GiantBladeSkillIndex)
	{
		return SkillPhase == ESkillPhase::Recovery;
	}

	if (SkillPhase == ESkillPhase::Recovery)
	{
		return true;
	}

	if (KatanaCombo.IsValidIndex(ActiveSkillIndex))
	{
		return CurrentAttackFrame >= KatanaCombo[ActiveSkillIndex].RecoveryCancelFrame;
	}
	return false;
}

ANotebookEnemy* ANotebookHero::FindBestAttackTarget(
	const FVector& ConeCenterDir,
	FVector& OutAimDir,
	bool& bOutUsedCone) const
{
	FVector CenterDir = FVector(ConeCenterDir.X, ConeCenterDir.Y, 0.0f).GetSafeNormal();
	if (CenterDir.IsNearlyZero())
	{
		CenterDir = GetAimDirection();
	}

	OutAimDir = CenterDir;
	bOutUsedCone = false;

	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FVector HeroLoc = GetActorLocation();
	const float ConeCosThreshold = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(AimAssistConfig.ConeHalfAngleDegrees, 1.0f, 180.0f)));
	const float ConeRangeSq = FMath::Square(FMath::Max(AimAssistConfig.ConeSearchRange, 10.0f));
	const float FallbackRangeSq = FMath::Square(FMath::Max(AimAssistConfig.FallbackOmniRange, 10.0f));

	ANotebookEnemy* BestConeTarget = nullptr;
	float BestConeDistSq = ConeRangeSq;
	FVector BestConeDir = CenterDir;

	ANotebookEnemy* BestOmniTarget = nullptr;
	float BestOmniDistSq = FallbackRangeSq;
	FVector BestOmniDir = CenterDir;

	for (TActorIterator<ANotebookEnemy> It(World); It; ++It)
	{
		ANotebookEnemy* Enemy = *It;
		if (!Enemy || Enemy->CurrentState == EEnemyState::Dead)
		{
			continue;
		}

		FVector Diff = Enemy->GetActorLocation() - HeroLoc;
		Diff.Z = 0.0f;
		const float DistSq = Diff.SizeSquared();
		const FVector DirToEnemy = (DistSq > KINDA_SMALL_NUMBER) ? (Diff / FMath::Sqrt(DistSq)) : CenterDir;

		if (DistSq <= ConeRangeSq && FVector::DotProduct(CenterDir, DirToEnemy) >= ConeCosThreshold)
		{
			if (DistSq < BestConeDistSq)
			{
				BestConeDistSq = DistSq;
				BestConeTarget = Enemy;
				BestConeDir = DirToEnemy;
			}
		}

		if (DistSq <= FallbackRangeSq && DistSq < BestOmniDistSq)
		{
			BestOmniDistSq = DistSq;
			BestOmniTarget = Enemy;
			BestOmniDir = DirToEnemy;
		}
	}

	if (BestConeTarget)
	{
		OutAimDir = BestConeDir;
		bOutUsedCone = true;
		return BestConeTarget;
	}

	if (BestOmniTarget)
	{
		OutAimDir = BestOmniDir;
		bOutUsedCone = false;
		return BestOmniTarget;
	}

	return nullptr;
}

void ANotebookHero::DrawAimAssistDebug() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector HeroLoc = GetActorLocation() + FVector(0.0f, 0.0f, 14.0f);
	const FVector InputCenterDir = !CurrentMoveInput.IsNearlyZero()
		? GetWorldDirectionFromInput(CurrentMoveInput)
		: GetAimDirection();

	const float HalfAngle = FMath::Clamp(AimAssistConfig.ConeHalfAngleDegrees, 1.0f, 180.0f);
	const float ConeRange = FMath::Max(AimAssistConfig.ConeSearchRange, 10.0f);
	const FVector LeftRay = InputCenterDir.RotateAngleAxis(-HalfAngle, FVector::UpVector) * ConeRange;
	const FVector RightRay = InputCenterDir.RotateAngleAxis(HalfAngle, FVector::UpVector) * ConeRange;

	DrawDebugLine(World, HeroLoc, HeroLoc + LeftRay, FColor::Cyan, false, 0.04f, 0, 2.0f);
	DrawDebugLine(World, HeroLoc, HeroLoc + RightRay, FColor::Cyan, false, 0.04f, 0, 2.0f);

	constexpr int32 ArcSteps = 8;
	FVector PrevPt = HeroLoc + LeftRay;
	for (int32 i = 1; i <= ArcSteps; ++i)
	{
		const float Alpha = static_cast<float>(i) / static_cast<float>(ArcSteps);
		const float Angle = FMath::Lerp(-HalfAngle, HalfAngle, Alpha);
		const FVector Pt = HeroLoc + InputCenterDir.RotateAngleAxis(Angle, FVector::UpVector) * ConeRange;
		DrawDebugLine(World, PrevPt, Pt, FColor::Cyan, false, 0.04f, 0, 1.8f);
		PrevPt = Pt;
	}

	DrawDebugCircle(
		World,
		HeroLoc,
		AimAssistConfig.FallbackOmniRange,
		24,
		FColor::Yellow,
		false,
		0.04f,
		0,
		1.2f,
		FVector(1.0f, 0.0f, 0.0f),
		FVector(0.0f, 1.0f, 0.0f),
		false);

	FVector CandidateDir;
	bool bFromCone = false;
	ANotebookEnemy* TargetToShow = (CurrentState == EHeroState::Attack && ActiveAttackTarget.IsValid())
		? ActiveAttackTarget.Get()
		: FindBestAttackTarget(InputCenterDir, CandidateDir, bFromCone);
	if (TargetToShow)
	{
		const FVector TargetLoc = TargetToShow->GetActorLocation() + FVector(0.0f, 0.0f, 14.0f);
		DrawDebugLine(World, HeroLoc, TargetLoc, FColor::Green, false, 0.04f, 0, 2.8f);
		DrawDebugSphere(World, TargetLoc, 34.0f, 12, FColor::Green, false, 0.04f, 0, 2.0f);
	}
}

void ANotebookHero::StartSkillStep(int32 StepIndex)
{
	if (!KatanaCombo.IsValidIndex(StepIndex))
	{
		ResetToIdle();
		return;
	}

	const FNotebookAttackData& Step = KatanaCombo[StepIndex];
	ActiveSkillIndex = StepIndex;
	SkillPhase = ESkillPhase::Windup;
	SkillElapsed = 0.0f;
	CurrentAttackFrame = 0;
	bComboBuffered = false;
	bSmearSpawnedForStep = false;
	bLoggedActiveFrameForStep = false;
	HitActorsThisStep.Reset();
	CurrentState = EHeroState::Attack;

	const FVector InputCenterDir = !CurrentMoveInput.IsNearlyZero()
		? GetWorldDirectionFromInput(CurrentMoveInput)
		: GetAimDirection();
	FVector ResolvedAimDir = InputCenterDir;
	bool bTargetFromCone = false;
	ANotebookEnemy* BestTarget = FindBestAttackTarget(InputCenterDir, ResolvedAimDir, bTargetFromCone);
	ActiveAttackTarget = BestTarget;

	// Use the full 2D direction toward the chosen target for both hitbox arc and slash smear alignment.
	SkillDirection = ResolvedAimDir.GetSafeNormal2D();
	if (SkillDirection.IsNearlyZero())
	{
		SkillDirection = FVector(0.0f, bFacingRight ? 1.0f : -1.0f, 0.0f);
	}

	// Screen-horizontal axis in Level_01_Gate is World Y (+Y = screen right, -Y = screen left).
	if (!FMath::IsNearlyZero(SkillDirection.Y, 0.05f))
	{
		bFacingRight = SkillDirection.Y >= 0.0f;
	}
	if (HeroFlipbook)
	{
		FVector Scale = HeroFlipbook->GetRelativeScale3D();
		Scale.X = 1.5f;
		Scale.Y = bFacingRight ? 1.5f : -1.5f;
		Scale.Z = 1.5f;
		HeroFlipbook->SetRelativeScale3D(Scale);
	}

	if (CVarNotebookDebugHitbox.GetValueOnGameThread() != 0)
	{
		const TCHAR* ModeStr = BestTarget ? (bTargetFromCone ? TEXT("Cone") : TEXT("FallbackOmni")) : TEXT("NoTarget");
		const float Dist = BestTarget ? FVector::Dist2D(BestTarget->GetActorLocation(), GetActorLocation()) : 0.0f;
		UE_LOG(
			LogTemp,
			Display,
			TEXT("[nb.DebugHitbox] Attack[%d] AimTarget=%s (Mode=%s, Dist=%.1f, Dir=(%.2f, %.2f), FacingRight=%d)"),
			StepIndex,
			BestTarget ? *BestTarget->GetName() : TEXT("None"),
			ModeStr,
			Dist,
			SkillDirection.X,
			SkillDirection.Y,
			bFacingRight ? 1 : 0);
	}

	UPaperFlipbook* StepFlipbook = Step.Flipbook ? Step.Flipbook.Get() : AttackFlipbook;
	PlayStateFlipbook(StepFlipbook, false, FMath::Max(Step.PlayRate, 0.1f));

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxFlySpeed = FMath::Max(MoveSpeed, 2200.0f);
	}
}

void ANotebookHero::AdvanceSkill(float DeltaTime)
{
	if (ActiveSkillIndex == GiantBladeSkillIndex)
	{
		AdvanceGiantBladeSkill(DeltaTime);
		return;
	}

	if (!KatanaCombo.IsValidIndex(ActiveSkillIndex))
	{
		ResetToIdle();
		return;
	}

	const FNotebookAttackData Step = KatanaCombo[ActiveSkillIndex];
	const int32 TotalFrames = GetAttackTotalFrames(Step);
	const float TotalDuration = GetAttackDuration(Step);

	SkillElapsed += DeltaTime;
	CurrentAttackFrame = GetCurrentAttackFrame(Step, TotalFrames);

	const bool bCanChain = bComboBuffered
		&& KatanaCombo.IsValidIndex(ActiveSkillIndex + 1)
		&& CurrentAttackFrame >= Step.ComboWindowStartFrame
		&& CurrentAttackFrame <= Step.ComboWindowEndFrame;
	if (bCanChain)
	{
		StartSkillStep(ActiveSkillIndex + 1);
		return;
	}

	if (CurrentAttackFrame < Step.ActiveStartFrame)
	{
		SkillPhase = ESkillPhase::Windup;
	}
	else if (CurrentAttackFrame <= Step.ActiveEndFrame)
	{
		SkillPhase = ESkillPhase::Active;
	}
	else
	{
		SkillPhase = ESkillPhase::Recovery;
	}

	if (!bSmearSpawnedForStep && CurrentAttackFrame >= Step.SmearSpawnFrame)
	{
		bSmearSpawnedForStep = true;
		SpawnAttackSmear(Step);
	}

	if (SkillPhase == ESkillPhase::Active)
	{
		ResolveSkillHit(Step, CurrentAttackFrame);
	}

	const bool bFlipbookFinished = HeroFlipbook && !HeroFlipbook->IsPlaying() && SkillElapsed >= (TotalDuration * 0.85f);
	if (SkillElapsed >= TotalDuration || bFlipbookFinished)
	{
		ResetToIdle();
		return;
	}

	JumpHeight = FMath::FInterpTo(JumpHeight, 0.0f, DeltaTime, 10.0f);
	ApplySkillMotion(Step, CurrentAttackFrame, DeltaTime);
	UpdateSkillPresentation(Step, TotalFrames);
}

void ANotebookHero::ApplySkillMotion(const FNotebookAttackData& Step, int32 CurrentFrame, float DeltaTime)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}

	const float EffectiveFPS = FMath::Max(Step.FrameRate, 1.0f) * FMath::Max(Step.PlayRate, 0.1f);
	float Speed = 0.0f;

	if (CurrentFrame < Step.LungeStartFrame)
	{
		const int32 WindupFrames = FMath::Max(Step.LungeStartFrame, 1);
		const float WindupDuration = static_cast<float>(WindupFrames) / EffectiveFPS;
		const float Alpha = FMath::Clamp(
			static_cast<float>(CurrentFrame) / static_cast<float>(WindupFrames),
			0.0f,
			1.0f);
		Speed = -(Step.PullbackDistance / WindupDuration) * FMath::Sin(Alpha * PI);
	}
	else if (CurrentFrame <= Step.LungeEndFrame)
	{
		const int32 LungeFrames = FMath::Max(Step.LungeEndFrame - Step.LungeStartFrame + 1, 1);
		const float LungeDuration = static_cast<float>(LungeFrames) / EffectiveFPS;
		const float Alpha = FMath::Clamp(
			static_cast<float>(CurrentFrame - Step.LungeStartFrame) / static_cast<float>(LungeFrames),
			0.0f,
			1.0f);
		const float Ease = FMath::InterpEaseIn(1.25f, 0.22f, Alpha, 2.0f);
		Speed = (Step.LungeDistance / LungeDuration) * Ease;

		// Stop lunge ~70 units before overlapping the locked attack target.
		if (ActiveAttackTarget.IsValid() && ActiveAttackTarget->CurrentState != EEnemyState::Dead)
		{
			const float DistToTarget = FVector::Dist2D(ActiveAttackTarget->GetActorLocation(), GetActorLocation());
			const float RemainingAdvance = DistToTarget - FMath::Max(AimAssistConfig.LungeStopDistance, 10.0f);
			if (RemainingAdvance <= 0.0f)
			{
				Speed = 0.0f;
			}
			else
			{
				const float StopCap = RemainingAdvance / FMath::Max(DeltaTime, 0.015f);
				Speed = FMath::Min(Speed, StopCap);
			}
		}
	}
	else
	{
		const int32 LungeFrames = FMath::Max(Step.LungeEndFrame - Step.LungeStartFrame + 1, 1);
		const float LungeDuration = static_cast<float>(LungeFrames) / EffectiveFPS;
		const int32 TotalFrames = FMath::Max(GetAttackTotalFrames(Step), Step.LungeEndFrame + 2);
		const float RecAlpha = FMath::Clamp(
			static_cast<float>(CurrentFrame - Step.LungeEndFrame)
				/ static_cast<float>(FMath::Max(TotalFrames - Step.LungeEndFrame, 1)),
			0.0f,
			1.0f);
		Speed = (Step.LungeDistance / LungeDuration) * 0.16f * (1.0f - RecAlpha);
	}

	const FVector DesiredVelocity = SkillDirection * Speed;
	const float InterpSpeed = (SkillPhase == ESkillPhase::Active) ? 26.0f : 14.0f;
	Movement->MaxFlySpeed = FMath::Max(MoveSpeed, DesiredVelocity.Size() + 40.0f);
	Movement->Velocity = FMath::VInterpTo(Movement->Velocity, DesiredVelocity, DeltaTime, InterpSpeed);
}

void ANotebookHero::ResolveSkillHit(const FNotebookAttackData& Step, int32 CurrentFrame)
{
	const float Range = Step.HitRange > 0.0f ? Step.HitRange : AttackRange;
	const float Radius = Step.HitRadius > 0.0f ? Step.HitRadius : AttackRadius;
	const FVector OverlapLocation = GetActorLocation() + SkillDirection * (Range * 0.75f);

	const bool bDebugHitbox = CVarNotebookDebugHitbox.GetValueOnGameThread() != 0;
	if (bDebugHitbox)
	{
		if (!bLoggedActiveFrameForStep)
		{
			bLoggedActiveFrameForStep = true;
			UE_LOG(
				LogTemp,
				Display,
				TEXT("[nb.DebugHitbox] Attack[%d] Active window started at frame %d (Range %d..%d, Elapsed=%.3fs)"),
				ActiveSkillIndex,
				CurrentFrame,
				Step.ActiveStartFrame,
				Step.ActiveEndFrame,
				SkillElapsed);
		}

		if (UWorld* World = GetWorld())
		{
			DrawDebugSphere(World, OverlapLocation, Radius, 16, FColor::Red, false, 0.06f, 0, 2.0f);
			DrawDebugDirectionalArrow(
				World,
				GetActorLocation() + FVector(0.0f, 0.0f, 16.0f),
				OverlapLocation + FVector(0.0f, 0.0f, 16.0f),
				28.0f,
				FColor::Orange,
				false,
				0.06f,
				0,
				2.0f);
		}
	}

	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_WorldDynamic));

	TArray<AActor*> ActorsToIgnore;
	ActorsToIgnore.Add(this);

	TArray<AActor*> HitActors;
	UKismetSystemLibrary::SphereOverlapActors(
		this,
		OverlapLocation,
		Radius,
		ObjectTypes,
		nullptr,
		ActorsToIgnore,
		HitActors);

	bool bHitNewEnemy = false;
	for (AActor* HitActor : HitActors)
	{
		ANotebookEnemy* Enemy = Cast<ANotebookEnemy>(HitActor);
		if (!Enemy || Enemy->CurrentState == EEnemyState::Dead || HitActorsThisStep.Contains(Enemy))
		{
			continue;
		}

		HitActorsThisStep.Add(Enemy);
		bHitNewEnemy = true;

		if (bDebugHitbox)
		{
			UE_LOG(
				LogTemp,
				Display,
				TEXT("[nb.DebugHitbox] Attack[%d] HIT %s at frame %d (Elapsed=%.3fs, Damage=%.1f, Shake=%.2f)"),
				ActiveSkillIndex,
				*Enemy->GetName(),
				CurrentFrame,
				SkillElapsed,
				Step.Damage,
				Step.CameraShakeScale);
		}

		UGameplayStatics::ApplyDamage(
			Enemy,
			Step.Damage,
			GetInstigatorController(),
			this,
			nullptr);
		Enemy->ApplyHitStop(Step.HitStopDilation, Step.HitStopDuration);
	}

	if (bHitNewEnemy)
	{
		CustomTimeDilation = FMath::Clamp(Step.HitStopDilation, 0.05f, 1.0f);
		GetWorldTimerManager().SetTimer(
			HitStopTimerHandle,
			this,
			&ANotebookHero::EndHitStop,
			Step.HitStopDuration,
			false);

		if (Step.CameraShakeScale > KINDA_SMALL_NUMBER)
		{
			if (APlayerController* PC = Cast<APlayerController>(GetController()))
			{
				PC->ClientStartCameraShake(UNotebookHitCameraShake::StaticClass(), Step.CameraShakeScale);
			}
		}
	}
}

void ANotebookHero::SpawnAttackSmear(const FNotebookAttackData& Step)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (ANotebookSlashSmear* Smear = ANotebookSlashSmear::AcquireFromPool(World))
	{
		const float Range = Step.HitRange > 0.0f ? Step.HitRange : AttackRange;
		const FVector SpawnLoc = GetActorLocation() + SkillDirection * (Range * 0.28f) + FVector(0.0f, 0.0f, 18.0f + JumpHeight);
		Smear->ActivateSmear(
			SpawnLoc,
			SkillDirection,
			Step.SmearRollDegrees,
			Step.SmearScale,
			Step.bFlipSmear,
			Step.PlayRate);
	}
}

void ANotebookHero::UpdateSkillPresentation(const FNotebookAttackData& Step, int32 TotalFrames)
{
	const float Swing = FMath::Clamp(
		static_cast<float>(CurrentAttackFrame) / static_cast<float>(FMath::Max(TotalFrames - 1, 1)),
		0.0f,
		1.0f);
	const float Follow = FMath::Sin(Swing * PI);

	if (HeroFlipbook)
	{
		const float LeanSign = bFacingRight ? 1.0f : -1.0f;
		const float Lean = Follow * Step.BodyLeanDegrees * LeanSign;
		HeroFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f + Lean));
		HeroFlipbook->SetRelativeLocation(
			HeroPoseLocation
			+ SkillDirection * (Follow * 10.0f)
			+ FVector(0.0f, 0.0f, JumpHeight + Follow * 5.0f));
	}
}

void ANotebookHero::RestoreHeroPose()
{
	if (!HeroFlipbook)
	{
		return;
	}

	HeroFlipbook->SetRelativeLocation(HeroPoseLocation);
	HeroFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
	FVector Scale = HeroFlipbook->GetRelativeScale3D();
	Scale.X = 1.5f;
	Scale.Y = bFacingRight ? 1.5f : -1.5f;
	Scale.Z = 1.5f;
	HeroFlipbook->SetRelativeScale3D(Scale);
}

void ANotebookHero::CancelSkillMotion()
{
	ActiveSkillIndex = INDEX_NONE;
	SkillPhase = ESkillPhase::None;
	bComboBuffered = false;
	bSmearSpawnedForStep = false;
	bLoggedActiveFrameForStep = false;
	bGiantBladeDropped = false;
	bGiantBladeImpactResolved = false;
	CurrentAttackFrame = 0;
	HitActorsThisStep.Reset();
	ActiveAttackTarget.Reset();
	SkillElapsed = 0.0f;
	RestoreHeroPose();
	RestoreGlobalTimeDilation();
	if (CustomTimeDilation < 1.0f)
	{
		CustomTimeDilation = 1.0f;
	}
}

void ANotebookHero::SpawnDashGhosts(const FVector& DashDirection)
{
	DestroyDashGhosts();
	UPaperFlipbook* GhostFlipbook = DashFlipbook ? DashFlipbook : IdleFlipbook;
	if (!GhostFlipbook)
	{
		return;
	}

	const FVector BaseWorldLocation = GetActorLocation() + FVector(0.0f, 0.0f, 13.0f);
	const FRotator GhostRotation(0.0f, -90.0f, -90.0f);
	const FVector GhostScale(1.5f, bFacingRight ? 1.5f : -1.5f, 1.5f);

	for (int32 GhostIndex = 0; GhostIndex < 2; ++GhostIndex)
	{
		UPaperFlipbookComponent* Ghost = NewObject<UPaperFlipbookComponent>(this, NAME_None, RF_Transient);
		if (!Ghost)
		{
			continue;
		}

		AddInstanceComponent(Ghost);
		Ghost->SetUsingAbsoluteLocation(true);
		Ghost->SetUsingAbsoluteRotation(true);
		Ghost->SetUsingAbsoluteScale(true);
		Ghost->SetupAttachment(RootComponent);
		Ghost->SetWorldLocation(BaseWorldLocation + DashDirection * (GhostIndex * 55.0f));
		Ghost->SetWorldRotation(GhostRotation);
		Ghost->SetWorldScale3D(GhostScale);
		Ghost->SetFlipbook(GhostFlipbook);
		Ghost->SetLooping(false);
		Ghost->SetPlayRate(0.0f);
		Ghost->SetPlaybackPositionInFrames(GhostIndex * 2, false);
		Ghost->SetSpriteColor(FLinearColor(0.35f, 0.58f, 1.0f, 0.45f));
		Ghost->RegisterComponent();
		DashGhostComponents.Add(Ghost);
	}

	GetWorldTimerManager().SetTimer(
		DashGhostTimerHandle,
		this,
		&ANotebookHero::DestroyDashGhosts,
		0.15f,
		false);
}

void ANotebookHero::DestroyDashGhosts()
{
	GetWorldTimerManager().ClearTimer(DashGhostTimerHandle);
	for (UPaperFlipbookComponent* Ghost : DashGhostComponents)
	{
		if (Ghost)
		{
			Ghost->DestroyComponent();
		}
	}
	DashGhostComponents.Empty();
}

void ANotebookHero::UseGiantBladeSkill()
{
	StartGiantBladeSkill(false);
}

void ANotebookHero::TriggerGiantBladeDebug()
{
	GetWorldTimerManager().ClearTimer(GiantBladeCooldownTimerHandle);
	bGiantBladeOnCooldown = false;
	StartGiantBladeSkill(true);
}

void ANotebookHero::StartGiantBladeSkill(bool bBypassCooldown)
{
	if (Health <= 0.0f || CurrentState == EHeroState::Knockdown || CurrentState == EHeroState::Dash)
	{
		return;
	}

	if (CurrentState == EHeroState::Attack)
	{
		if (ActiveSkillIndex == GiantBladeSkillIndex)
		{
			return;
		}
		if (!bBypassCooldown && !CanCancelAttack())
		{
			return;
		}
		CancelSkillMotion();
	}

	if (!bBypassCooldown && bGiantBladeOnCooldown)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	JumpHeight = 0.0f;
	JumpElapsed = 0.0f;
	RestoreHeroPose();
	GetWorldTimerManager().ClearTimer(StateTimerHandle);

	FVector AimDir = GetAimDirection().GetSafeNormal2D();
	if (AimDir.IsNearlyZero())
	{
		AimDir = FVector(0.0f, bFacingRight ? 1.0f : -1.0f, 0.0f);
	}
	SkillDirection = AimDir;
	bFacingRight = AimDir.Y >= 0.0f;
	if (HeroFlipbook)
	{
		FVector Scale = HeroFlipbook->GetRelativeScale3D();
		Scale.X = 1.5f;
		Scale.Y = bFacingRight ? 1.5f : -1.5f;
		Scale.Z = 1.5f;
		HeroFlipbook->SetRelativeScale3D(Scale);
	}

	const FVector RawTarget = GetActorLocation() + AimDir * GiantBladeData.ForwardOffset;
	GiantBladeImpactCenter = FVector(
		FMath::Clamp(RawTarget.X, MinX, MaxX),
		FMath::Clamp(RawTarget.Y, MinY, MaxY),
		100.0f);

	ActiveSkillIndex = GiantBladeSkillIndex;
	SkillPhase = ESkillPhase::Windup;
	SkillElapsed = 0.0f;
	CurrentAttackFrame = 0;
	bComboBuffered = false;
	bGiantBladeDropped = false;
	bGiantBladeImpactResolved = false;
	HitActorsThisStep.Reset();
	CurrentState = EHeroState::Attack;

	if (!bBypassCooldown)
	{
		bGiantBladeOnCooldown = true;
		GetWorldTimerManager().SetTimer(
			GiantBladeCooldownTimerHandle,
			this,
			&ANotebookHero::ResetGiantBladeCooldown,
			FMath::Max(GiantBladeData.Cooldown, 0.5f),
			false);
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
	}

	UPaperFlipbook* BladeCastFB = GiantBladeData.Flipbook
		? GiantBladeData.Flipbook.Get()
		: (SkillGiantBladeFlipbook ? SkillGiantBladeFlipbook : AttackFinisherFlipbook);
	PlayStateFlipbook(BladeCastFB, false, 1.0f);

	const float WindLifetime = GiantBladeData.CastTime + GiantBladeData.BladeDropTime;
	if (ANotebookInkRingVFX* HeroWindRing = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkRingVFX>(World))
	{
		HeroWindRing->ActivateRingVFX(
			TEXT("/Game/Art/VFX/FB_InkWindRing.FB_InkWindRing"),
			GetActorLocation() + FVector(0.0f, 0.0f, 16.0f),
			0.85f,
			1.35f,
			360.0f,
			WindLifetime,
			true,
			FLinearColor(0.85f, 0.92f, 1.0f, 0.95f),
			FLinearColor(0.25f, 0.55f, 1.0f, 0.0f));
	}

	if (ANotebookInkRingVFX* TargetWindRing = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkRingVFX>(World))
	{
		TargetWindRing->ActivateRingVFX(
			TEXT("/Game/Art/VFX/FB_InkWindRing.FB_InkWindRing"),
			FVector(GiantBladeImpactCenter.X, GiantBladeImpactCenter.Y, 99.0f),
			1.55f,
			0.55f,
			-300.0f,
			WindLifetime,
			true,
			FLinearColor(0.20f, 0.52f, 1.0f, 0.45f),
			FLinearColor(0.15f, 0.48f, 1.0f, 0.95f));
	}

	// Sketched telegraph circle scaled directly to GiantBladeData.AoERadius (circle baked at radius 216 px)
	if (ANotebookInkRingVFX* Telegraph = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkRingVFX>(World))
	{
		const float TelegraphScale = GiantBladeData.AoERadius / 216.0f;
		Telegraph->ActivateRingVFX(
			TEXT("/Game/Art/VFX/FB_TelegraphCircle.FB_TelegraphCircle"),
			FVector(GiantBladeImpactCenter.X, GiantBladeImpactCenter.Y, 98.5f),
			TelegraphScale * 0.88f,
			TelegraphScale,
			22.0f,
			WindLifetime,
			true,
			FLinearColor(0.9f, 0.95f, 1.0f, 0.88f),
			FLinearColor(1.0f, 1.0f, 1.0f, 0.95f));
	}

	if (CVarNotebookDebugGiantBlade.GetValueOnGameThread() != 0 || CVarNotebookDebugHitbox.GetValueOnGameThread() != 0)
	{
		UE_LOG(
			LogTemp,
			Display,
			TEXT("[nb.DebugGiantBlade] Cast started at (%.1f, %.1f), AoE Radius=%.1f, Cast=%.3fs, Drop=%.3fs"),
			GiantBladeImpactCenter.X,
			GiantBladeImpactCenter.Y,
			GiantBladeData.AoERadius,
			GiantBladeData.CastTime,
			GiantBladeData.BladeDropTime);
	}
}

void ANotebookHero::AdvanceGiantBladeSkill(float DeltaTime)
{
	SkillElapsed += DeltaTime;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		FVector Vel = Movement->Velocity;
		Vel.Z = 0.0f;
		Movement->Velocity = FMath::VInterpTo(Vel, FVector::ZeroVector, DeltaTime, 16.0f);
	}

	UWorld* World = GetWorld();
	const bool bDebugAoE = CVarNotebookDebugGiantBlade.GetValueOnGameThread() != 0
		|| CVarNotebookDebugHitbox.GetValueOnGameThread() != 0;
	if (bDebugAoE && World && !bGiantBladeImpactResolved)
	{
		DrawDebugCircle(
			World,
			GiantBladeImpactCenter,
			GiantBladeData.AoERadius,
			40,
			bGiantBladeDropped ? FColor::Red : FColor::Cyan,
			false,
			0.05f,
			0,
			2.5f,
			FVector(1.0f, 0.0f, 0.0f),
			FVector(0.0f, 1.0f, 0.0f),
			false);
	}

	if (SkillElapsed < GiantBladeData.CastTime)
	{
		SkillPhase = ESkillPhase::Windup;
	}
	else if (!bGiantBladeDropped)
	{
		bGiantBladeDropped = true;
		SkillPhase = ESkillPhase::Active;

		if (ANotebookGiantBladeActor* Blade = ANotebookPooledVFXActor::AcquireFromPool<ANotebookGiantBladeActor>(World))
		{
			Blade->ActivateGiantBlade(
				GiantBladeImpactCenter,
				920.0f,
				GiantBladeData.BladeDropTime,
				GiantBladeData.BladeBlueToBlackTime,
				GiantBladeData.BladeBlackToFadeTime,
				2.05f);
		}
	}

	if (bGiantBladeDropped && !bGiantBladeImpactResolved && SkillElapsed >= (GiantBladeData.CastTime + GiantBladeData.BladeDropTime))
	{
		bGiantBladeImpactResolved = true;
		ResolveGiantBladeImpact();
	}

	if (bGiantBladeImpactResolved && SkillElapsed >= (GiantBladeData.CastTime + GiantBladeData.BladeDropTime + 0.05f))
	{
		SkillPhase = ESkillPhase::Recovery;
	}

	UPaperFlipbook* BladeCastFB = GiantBladeData.Flipbook
		? GiantBladeData.Flipbook.Get()
		: (SkillGiantBladeFlipbook ? SkillGiantBladeFlipbook : AttackFinisherFlipbook);
	const float FlipDuration = (BladeCastFB && BladeCastFB->GetTotalDuration() > 0.05f)
		? BladeCastFB->GetTotalDuration()
		: 0.958f;
	const float TotalDuration = FMath::Max(FlipDuration, GiantBladeData.CastTime + GiantBladeData.BladeDropTime + 0.35f);

	const bool bFlipbookDone = HeroFlipbook && !HeroFlipbook->IsPlaying() && SkillElapsed >= (TotalDuration * 0.85f);
	if (SkillElapsed >= TotalDuration || bFlipbookDone)
	{
		ResetToIdle();
	}
}

void ANotebookHero::ResolveGiantBladeImpact()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float RadiusScale = GiantBladeData.AoERadius / 216.0f;

	// 1. Full-screen ink swirl for ~2 frames (0.083s @ 24 FPS)
	if (ANotebookInkRingVFX* ScreenSwirl = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkRingVFX>(World))
	{
		ScreenSwirl->ActivateRingVFX(
			TEXT("/Game/Art/VFX/FB_ScreenSwirl.FB_ScreenSwirl"),
			FVector(GiantBladeImpactCenter.X, GiantBladeImpactCenter.Y, 190.0f),
			4.4f,
			5.1f,
			520.0f,
			0.083f,
			false,
			FLinearColor(0.88f, 0.94f, 1.0f, 0.95f),
			FLinearColor(0.88f, 0.94f, 1.0f, 0.80f));
	}

	// 2. Expanding radial shockwave ring
	if (ANotebookInkRingVFX* Shockwave = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkRingVFX>(World))
	{
		Shockwave->ActivateRingVFX(
			TEXT("/Game/Art/VFX/FB_ShockwaveRing.FB_ShockwaveRing"),
			FVector(GiantBladeImpactCenter.X, GiantBladeImpactCenter.Y, 102.0f),
			RadiusScale * 0.35f,
			RadiusScale * 1.25f,
			40.0f,
			0.28f,
			false,
			FLinearColor(0.85f, 0.94f, 1.0f, 1.0f),
			FLinearColor(0.20f, 0.50f, 1.0f, 0.25f));
	}

	// 3. Billowing dust haze
	if (ANotebookInkRingVFX* DustHaze = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkRingVFX>(World))
	{
		DustHaze->ActivateRingVFX(
			TEXT("/Game/Art/VFX/FB_DustHaze.FB_DustHaze"),
			FVector(GiantBladeImpactCenter.X, GiantBladeImpactCenter.Y, 101.0f),
			RadiusScale * 0.85f,
			RadiusScale * 2.15f,
			16.0f,
			0.65f,
			false,
			FLinearColor(0.85f, 0.87f, 0.90f, 0.88f),
			FLinearColor(0.75f, 0.78f, 0.82f, 0.0f));
	}

	// 4. Persistent crater ink stain (15 s lifetime matching fallen bodies)
	ANotebookInkStainActor* SpawnedStain = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkStainActor>(World);
	if (SpawnedStain)
	{
		SpawnedStain->ActivateInkStain(
			GiantBladeImpactCenter,
			RadiusScale * 1.1f,
			GiantBladeData.InkStainLifetime);
	}

	// 5. Ballistic ink debris shards (strictly capped at 24 on mobile platforms)
#if PLATFORM_ANDROID || PLATFORM_IOS
	const int32 DebrisCount = FMath::Clamp(GiantBladeData.DebrisCountMobile, 0, 24);
#else
	const int32 DebrisCount = FMath::Max(GiantBladeData.DebrisCountPC, 0);
#endif
	for (int32 i = 0; i < DebrisCount; ++i)
	{
		if (ANotebookInkDebrisActor* Debris = ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkDebrisActor>(World))
		{
			const float AngleRad = (2.0f * PI * static_cast<float>(i)) / static_cast<float>(FMath::Max(DebrisCount, 1))
				+ FMath::FRandRange(-0.18f, 0.18f);
			const FVector Dir(FMath::Cos(AngleRad), FMath::Sin(AngleRad), 0.0f);
			const float Speed2D = FMath::FRandRange(340.0f, 820.0f);
			Debris->ActivateDebris(
				GiantBladeImpactCenter + Dir * FMath::FRandRange(10.0f, 45.0f) + FVector(0.0f, 0.0f, 12.0f),
				Dir * Speed2D,
				FMath::FRandRange(180.0f, 420.0f),
				FMath::FRandRange(-520.0f, 520.0f),
				FMath::FRandRange(0.75f, 1.45f),
				FMath::FRandRange(0.38f, 0.65f),
				i);
		}
	}

	// 6. AoE damage + radial outward knockback + outward dead body alignment
	const bool bDebugAoE = CVarNotebookDebugGiantBlade.GetValueOnGameThread() != 0
		|| CVarNotebookDebugHitbox.GetValueOnGameThread() != 0;
	if (bDebugAoE)
	{
		DrawDebugSphere(World, GiantBladeImpactCenter, GiantBladeData.AoERadius, 28, FColor::Red, false, 1.2f, 0, 3.0f);
		UE_LOG(
			LogTemp,
			Display,
			TEXT("[nb.DebugGiantBlade] IMPACT at (%.1f, %.1f), Radius=%.1f, Damage=%.1f, TimeDilation=%.2f for %.2fs"),
			GiantBladeImpactCenter.X,
			GiantBladeImpactCenter.Y,
			GiantBladeData.AoERadius,
			GiantBladeData.Damage,
			GiantBladeData.WorldTimeDilation,
			GiantBladeData.WorldTimeDilationDuration);
	}

	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));
	TArray<AActor*> ActorsToIgnore;
	ActorsToIgnore.Add(this);
	TArray<AActor*> OverlappedActors;
	UKismetSystemLibrary::SphereOverlapActors(
		this,
		GiantBladeImpactCenter,
		GiantBladeData.AoERadius,
		ObjectTypes,
		nullptr,
		ActorsToIgnore,
		OverlappedActors);

	// Use SpawnedStain (located at ImpactCenter XY) as DamageCauser so TakeDamage computes exact radial outward vector.
	AActor* DamageCauserActor = SpawnedStain ? static_cast<AActor*>(SpawnedStain) : static_cast<AActor*>(this);

	bool bHitAnyEnemy = false;
	for (AActor* HitActor : OverlappedActors)
	{
		ANotebookEnemy* Enemy = Cast<ANotebookEnemy>(HitActor);
		if (!Enemy || Enemy->CurrentState == EEnemyState::Dead)
		{
			continue;
		}

		bHitAnyEnemy = true;
		FVector OutwardDir = (Enemy->GetActorLocation() - GiantBladeImpactCenter).GetSafeNormal2D();
		if (OutwardDir.IsNearlyZero())
		{
			OutwardDir = SkillDirection;
		}

		UGameplayStatics::ApplyDamage(
			Enemy,
			GiantBladeData.Damage,
			GetInstigatorController(),
			DamageCauserActor,
			nullptr);

		if (Enemy->Health > 0.0f)
		{
			if (UCharacterMovementComponent* EnemyMove = Enemy->GetCharacterMovement())
			{
				EnemyMove->MaxFlySpeed = FMath::Max(EnemyMove->MaxFlySpeed, GiantBladeData.Knockback);
				EnemyMove->Velocity = OutwardDir * GiantBladeData.Knockback;
			}
			Enemy->ApplyHitStop(GiantBladeData.HitStopDilation, GiantBladeData.HitStopDuration);
		}
		else if (bDebugAoE)
		{
			UE_LOG(
				LogTemp,
				Display,
				TEXT("[nb.DebugGiantBlade] Killed %s oriented outward (%.2f, %.2f) at Z=98.0"),
				*Enemy->GetName(),
				OutwardDir.X,
				OutwardDir.Y);
		}
	}

	// 7. Independent Hero Hit-Stop + Global World Time Dilation + Heavy Camera Shake
	if (bHitAnyEnemy)
	{
		CustomTimeDilation = FMath::Clamp(GiantBladeData.HitStopDilation, 0.05f, 1.0f);
		GetWorldTimerManager().SetTimer(
			HitStopTimerHandle,
			this,
			&ANotebookHero::EndHitStop,
			GiantBladeData.HitStopDuration,
			false);
	}

	ApplyGlobalTimeDilation(GiantBladeData.WorldTimeDilation, GiantBladeData.WorldTimeDilationDuration);

	if (GiantBladeData.CameraShakeScale > KINDA_SMALL_NUMBER)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			PC->ClientStartCameraShake(UNotebookHitCameraShake::StaticClass(), GiantBladeData.CameraShakeScale);
		}
	}
}

void ANotebookHero::ResetGiantBladeCooldown()
{
	bGiantBladeOnCooldown = false;
}

void ANotebookHero::ApplyGlobalTimeDilation(float Dilation, float RealDurationSeconds)
{
	UWorld* World = GetWorld();
	if (!World || RealDurationSeconds <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	RestoreGlobalTimeDilation();

	const float ClampedDilation = FMath::Clamp(Dilation, 0.05f, 1.0f);
	if (ClampedDilation >= 0.99f)
	{
		return;
	}

	UGameplayStatics::SetGlobalTimeDilation(World, ClampedDilation);
	bGlobalDilationActive = true;
	GlobalDilationRestoreRealTime = FPlatformTime::Seconds() + static_cast<double>(RealDurationSeconds);

	GetWorldTimerManager().SetTimer(
		GlobalDilationTimerHandle,
		this,
		&ANotebookHero::RestoreGlobalTimeDilation,
		RealDurationSeconds * ClampedDilation,
		false);

	// Core ticker runs even if the game is paused, guaranteeing global dilation always restores to 1.0.
	TWeakObjectPtr<ANotebookHero> WeakHero(this);
	TWeakObjectPtr<UWorld> WeakWorld(World);
	GlobalDilationTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([WeakHero, WeakWorld](float) -> bool
		{
			ANotebookHero* Hero = WeakHero.Get();
			UWorld* TickerWorld = WeakWorld.Get();
			if (!Hero || !Hero->bGlobalDilationActive || !TickerWorld)
			{
				if (TickerWorld)
				{
					UGameplayStatics::SetGlobalTimeDilation(TickerWorld, 1.0f);
				}
				return false;
			}

			if (UGameplayStatics::IsGamePaused(TickerWorld)
				|| FPlatformTime::Seconds() >= Hero->GlobalDilationRestoreRealTime)
			{
				Hero->RestoreGlobalTimeDilation();
				return false;
			}

			return true;
		}));
}

void ANotebookHero::RestoreGlobalTimeDilation()
{
	if (GlobalDilationTickerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(GlobalDilationTickerHandle);
		GlobalDilationTickerHandle.Reset();
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GlobalDilationTimerHandle);
		if (bGlobalDilationActive)
		{
			UGameplayStatics::SetGlobalTimeDilation(World, 1.0f);
		}
	}

	if (bGlobalDilationActive && CVarNotebookDebugGiantBlade.GetValueOnGameThread() != 0)
	{
		UE_LOG(LogTemp, Display, TEXT("[nb.DebugGiantBlade] GlobalTimeDilation restored to 1.0."));
	}

	bGlobalDilationActive = false;
	GlobalDilationRestoreRealTime = 0.0;
}
