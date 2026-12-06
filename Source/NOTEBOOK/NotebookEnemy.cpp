#include "NotebookEnemy.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "NotebookGameMode.h"
#include "NotebookHero.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"
#include "UObject/ConstructorHelpers.h"

ANotebookEnemy::ANotebookEnemy()
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	EnemyFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("EnemyFlipbook"));
	EnemyFlipbook->SetupAttachment(RootComponent);
	EnemyFlipbook->SetRelativeLocation(FVector::ZeroVector);
	EnemyFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
	EnemyFlipbook->SetRelativeScale3D(FVector(1.6f, 1.6f, 1.6f));

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> IdleAsset(
		TEXT("/Game/Art/Characters/Enemy/FB_Enemy_Idle.FB_Enemy_Idle"));
	if (!IdleFlipbook && IdleAsset.Succeeded())
	{
		IdleFlipbook = IdleAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> RunAsset(
		TEXT("/Game/Art/Characters/Enemy/FB_Enemy_Run.FB_Enemy_Run"));
	if (!RunFlipbook && RunAsset.Succeeded())
	{
		RunFlipbook = RunAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> AttackAsset(
		TEXT("/Game/Art/Characters/Enemy/FB_Enemy_Attack.FB_Enemy_Attack"));
	if (!AttackFlipbook && AttackAsset.Succeeded())
	{
		AttackFlipbook = AttackAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> KnockdownAsset(
		TEXT("/Game/Art/Characters/Enemy/FB_Enemy_Knockdown.FB_Enemy_Knockdown"));
	if (!KnockdownFlipbook && KnockdownAsset.Succeeded())
	{
		KnockdownFlipbook = KnockdownAsset.Object;
	}

	if (EnemyFlipbook)
	{
		EnemyFlipbook->SetFlipbook(RunFlipbook);
		EnemyFlipbook->SetLooping(true);
		EnemyFlipbook->Play();
		EnemyFlipbook->SetVisibility(true);
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bRunPhysicsWithNoController = true;
	Movement->GravityScale = 0.0f;
	Movement->DefaultLandMovementMode = MOVE_Flying;
	Movement->SetMovementMode(MOVE_Flying);
	Movement->bConstrainToPlane = true;
	Movement->SetPlaneConstraintNormal(FVector(0.0f, 0.0f, 1.0f));
	Movement->SetPlaneConstraintOrigin(GetActorLocation());
	Movement->MaxFlySpeed = 320.0f;
	Movement->MaxAcceleration = 3500.0f;
	Movement->BrakingDecelerationFlying = 3500.0f;
}

void ANotebookEnemy::BeginPlay()
{
	Super::BeginPlay();

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bRunPhysicsWithNoController = true;
	Movement->GravityScale = 0.0f;
	Movement->DefaultLandMovementMode = MOVE_Flying;
	Movement->SetMovementMode(MOVE_Flying);
	Movement->bConstrainToPlane = true;
	Movement->SetPlaneConstraintNormal(FVector(0.0f, 0.0f, 1.0f));
	Movement->SetPlaneConstraintOrigin(GetActorLocation());
	Movement->MaxFlySpeed = ChaseSpeed;
	Movement->MaxAcceleration = 3500.0f;
	Movement->BrakingDecelerationFlying = 3500.0f;

	if (EnemyFlipbook)
	{
		if (!EnemyFlipbook->GetFlipbook() && RunFlipbook)
		{
			EnemyFlipbook->SetFlipbook(RunFlipbook);
		}
		EnemyFlipbook->SetLooping(true);
		EnemyFlipbook->Play();
		EnemyFlipbook->SetVisibility(true);
	}

	if (UWorld* World = GetWorld())
	{
		if (ANotebookGameMode* GM = World->GetAuthGameMode<ANotebookGameMode>())
		{
			GM->RegisterEnemy(this);
		}
	}
}

void ANotebookEnemy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (ANotebookGameMode* GM = World->GetAuthGameMode<ANotebookGameMode>())
		{
			GM->UnregisterEnemy(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ANotebookEnemy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (CurrentState == EEnemyState::Dead)
	{
		return;
	}

	UWorld* World = GetWorld();
	ANotebookGameMode* GM = World ? World->GetAuthGameMode<ANotebookGameMode>() : nullptr;
	const FVector SepPush = GM ? GM->ComputeSpatialSeparation(this) : FVector::ZeroVector;
	if (!SepPush.IsNearlyZero())
	{
		FVector Depenetrated = GetActorLocation() + SepPush * 0.45f;
		Depenetrated.Z = GetActorLocation().Z;
		if (GM)
		{
			Depenetrated = GM->ClampToArena(Depenetrated);
		}
		SetActorLocation(Depenetrated, false);
	}

	if (CurrentState == EEnemyState::Attack)
	{
		AttackElapsed += DeltaTime;
		constexpr float WindupTime = 0.10f;
		constexpr float ActiveTime = 0.20f;
		FVector DesiredVelocity = FVector::ZeroVector;
		if (AttackElapsed < WindupTime)
		{
			const float Alpha = AttackElapsed / WindupTime;
			DesiredVelocity = -AttackDirection * (48.0f * FMath::Sin(Alpha * PI));
		}
		else if (AttackElapsed < WindupTime + ActiveTime)
		{
			const float Alpha = (AttackElapsed - WindupTime) / ActiveTime;
			const float Ease = FMath::Lerp(1.15f, 0.2f, Alpha * Alpha);
			DesiredVelocity = AttackDirection * AttackLungeSpeed * Ease;
		}
		DesiredVelocity += SepPush * 2.5f;

		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			Movement->MaxFlySpeed = FMath::Max(ChaseSpeed, DesiredVelocity.Size());
			Movement->Velocity = FMath::VInterpTo(Movement->Velocity, DesiredVelocity, DeltaTime, 16.0f);
		}
		return;
	}

	if (CurrentState == EEnemyState::Knockdown)
	{
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			FVector Vel = Movement->Velocity;
			Vel.Z = 0.0f;
			Movement->Velocity = FMath::VInterpTo(Vel, SepPush * 2.0f, DeltaTime, 5.0f);
		}
		return;
	}

	if (!TargetHero.IsValid())
	{
		TargetHero = Cast<ANotebookHero>(
			UGameplayStatics::GetActorOfClass(GetWorld(), ANotebookHero::StaticClass()));
	}

	ANotebookHero* Hero = TargetHero.Get();
	if (!Hero)
	{
		CurrentState = EEnemyState::Idle;
		PlayStateFlipbook(IdleFlipbook, true);
		return;
	}

	const FVector HeroLoc = Hero->GetActorLocation();
	FVector ToHero = HeroLoc - GetActorLocation();
	ToHero.Z = 0.0f;
	const float DistanceToHero = ToHero.Size();
	const FVector Dir = ToHero.GetSafeNormal();
	FaceDirection(Dir);

	bool bHasToken = GM ? GM->HasAttackToken(this) : true;
	if (GM && !bHasToken && !bAttackOnCooldown && DistanceToHero <= 260.0f)
	{
		bHasToken = GM->TryAcquireAttackToken(this);
	}

	if (bHasToken)
	{
		if (DistanceToHero <= AttackRange && !bAttackOnCooldown)
		{
			StartAttack(Dir);
			return;
		}

		FVector CloseDir = (Dir + SepPush.GetSafeNormal() * 0.7f);
		CloseDir.Z = 0.0f;
		CloseDir = CloseDir.GetSafeNormal();
		if (CloseDir.IsNearlyZero())
		{
			CloseDir = Dir;
		}

		CurrentState = EEnemyState::Chase;
		GetCharacterMovement()->MaxFlySpeed = ChaseSpeed;
		AddMovementInput(CloseDir, 1.0f);
		if (!GetController())
		{
			SetActorLocation(GetActorLocation() + CloseDir * ChaseSpeed * DeltaTime, false);
		}
		PlayStateFlipbook(RunFlipbook, true);
		return;
	}

	// Hold assigned surround slot (130..220 cm around Hero) and circle slowly without crowding the hero.
	const FVector SlotLoc = GM
		? GM->GetEnemySlotLocation(this, HeroLoc)
		: (HeroLoc - Dir * 165.0f);
	FVector ToSlot = SlotLoc - GetActorLocation();
	ToSlot.Z = 0.0f;
	const float DistToSlot = ToSlot.Size();

	FVector MoveDir = FVector::ZeroVector;
	float MoveSpeed = ChaseSpeed;
	if (DistToSlot > 26.0f)
	{
		MoveDir = ToSlot.GetSafeNormal() + SepPush.GetSafeNormal() * 0.75f;
		MoveSpeed = ChaseSpeed * 0.92f;
	}
	else
	{
		const float OrbitSign = (GetUniqueID() % 2 == 0) ? 1.0f : -1.0f;
		const FVector Tangent = FVector(-Dir.Y, Dir.X, 0.0f) * OrbitSign;
		MoveDir = Tangent + (ToSlot / 26.0f) * 0.6f + SepPush.GetSafeNormal() * 0.85f;
		MoveSpeed = GM ? GM->CrowdConfig.CircleOrbitSpeed : 85.0f;
	}

	MoveDir.Z = 0.0f;
	MoveDir = MoveDir.GetSafeNormal();

	if (MoveDir.IsNearlyZero())
	{
		GetCharacterMovement()->StopMovementImmediately();
		CurrentState = EEnemyState::Idle;
		PlayStateFlipbook(IdleFlipbook, true);
	}
	else
	{
		CurrentState = EEnemyState::Chase;
		GetCharacterMovement()->MaxFlySpeed = MoveSpeed;
		AddMovementInput(MoveDir, 1.0f);
		if (!GetController())
		{
			SetActorLocation(GetActorLocation() + MoveDir * MoveSpeed * DeltaTime, false);
		}
		PlayStateFlipbook(RunFlipbook, true);
	}

	if (GM)
	{
		const FVector Clamped = GM->ClampToArena(GetActorLocation());
		if (!Clamped.Equals(GetActorLocation(), KINDA_SMALL_NUMBER))
		{
			SetActorLocation(Clamped, false);
		}
	}
}

float ANotebookEnemy::TakeDamage(
	float DamageAmount,
	FDamageEvent const& DamageEvent,
	AController* EventInstigator,
	AActor* DamageCauser)
{
	if (CurrentState == EEnemyState::Dead)
	{
		return 0.0f;
	}

	const float AppliedDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (AppliedDamage <= 0.0f)
	{
		return 0.0f;
	}

	Health = FMath::Max(0.0f, Health - AppliedDamage);
	GetWorldTimerManager().ClearTimer(StateTimerHandle);
	GetWorldTimerManager().ClearTimer(AttackHitTimerHandle);

	FVector KnockbackDirection = AttackDirection.GetSafeNormal2D() * -1.0f;
	if (DamageCauser)
	{
		KnockbackDirection = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal2D();
	}
	if (KnockbackDirection.IsNearlyZero())
	{
		KnockbackDirection = FVector(0.0f, 1.0f, 0.0f);
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();

	if (Health <= 0.0f)
	{
		CurrentState = EEnemyState::Dead;
		// KnockdownFlipbook falls backward behind facing direction, so face toward blast center to fall radially outward.
		FaceDirection(-KnockbackDirection);
		PlayStateFlipbook(KnockdownFlipbook, false);
		Movement->MaxFlySpeed = 0.0f;
		Movement->Velocity = FVector::ZeroVector;
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		FVector FallenLocation = GetActorLocation();
		FallenLocation.Z = 98.0f;
		SetActorLocation(FallenLocation, false, nullptr, ETeleportType::TeleportPhysics);
		if (UWorld* World = GetWorld())
		{
			if (ANotebookGameMode* GM = World->GetAuthGameMode<ANotebookGameMode>())
			{
				GM->UnregisterEnemy(this);
			}
		}
		NotifyDeathToGameMode();
		GetWorldTimerManager().SetTimer(
			StateTimerHandle,
			this,
			&ANotebookEnemy::FinishDeath,
			15.0f,
			false);
	}
	else
	{
		if (UWorld* World = GetWorld())
		{
			if (ANotebookGameMode* GM = World->GetAuthGameMode<ANotebookGameMode>())
			{
				GM->ReleaseAttackToken(this);
			}
		}
		CurrentState = EEnemyState::Knockdown;
		PlayStateFlipbook(KnockdownFlipbook, false);
		Movement->MaxFlySpeed = 500.0f;
		Movement->Velocity = KnockbackDirection * 500.0f;
		if (bAttackOnCooldown && !GetWorldTimerManager().IsTimerActive(AttackCooldownTimerHandle))
		{
			GetWorldTimerManager().SetTimer(
				AttackCooldownTimerHandle,
				this,
				&ANotebookEnemy::ResetAttackCooldown,
				AttackCooldown,
				false);
		}
		GetWorldTimerManager().SetTimer(
			StateTimerHandle,
			this,
			&ANotebookEnemy::RecoverFromKnockdown,
			0.65f,
			false);
	}

	return AppliedDamage;
}

void ANotebookEnemy::ApplyHitStop(float TimeDilation, float Duration)
{
	CustomTimeDilation = FMath::Clamp(TimeDilation, 0.01f, 1.0f);
	GetWorldTimerManager().SetTimer(
		HitStopTimerHandle,
		this,
		&ANotebookEnemy::EndHitStop,
		Duration,
		false);
}

void ANotebookEnemy::StartAttack(const FVector& Direction)
{
	bAttackOnCooldown = true;
	CurrentState = EEnemyState::Attack;
	AttackElapsed = 0.0f;
	AttackDirection = Direction.GetSafeNormal2D();
	PlayStateFlipbook(AttackFlipbook, false);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxFlySpeed = FMath::Max(ChaseSpeed, AttackLungeSpeed);
	Movement->Velocity = FVector::ZeroVector;

	GetWorldTimerManager().SetTimer(
		AttackHitTimerHandle,
		this,
		&ANotebookEnemy::ApplyAttackHit,
		0.22f,
		false);
	GetWorldTimerManager().SetTimer(
		StateTimerHandle,
		this,
		&ANotebookEnemy::FinishAttack,
		0.58f,
		false);
}

void ANotebookEnemy::ApplyAttackHit()
{
	ANotebookHero* Hero = TargetHero.Get();
	if (!Hero || CurrentState != EEnemyState::Attack)
	{
		return;
	}

	const FVector ToHero = Hero->GetActorLocation() - GetActorLocation();
	if (ToHero.Size2D() > AttackRange + 25.0f)
	{
		return;
	}

	if (Hero->bIsInvulnerable || Hero->CurrentState == EHeroState::Dash || Hero->IsAirborne())
	{
		return;
	}

	UGameplayStatics::ApplyDamage(
		Hero,
		AttackDamage,
		GetController(),
		this,
		nullptr);
	Hero->TriggerKnockdown(AttackDirection * 360.0f, 0.85f);
}

void ANotebookEnemy::FinishAttack()
{
	if (CurrentState != EEnemyState::Attack)
	{
		return;
	}

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->MaxFlySpeed = ChaseSpeed;
	CurrentState = EEnemyState::Idle;
	PlayStateFlipbook(IdleFlipbook, true);

	if (UWorld* World = GetWorld())
	{
		if (ANotebookGameMode* GM = World->GetAuthGameMode<ANotebookGameMode>())
		{
			GM->ReleaseAttackToken(this);
		}
	}

	GetWorldTimerManager().SetTimer(
		AttackCooldownTimerHandle,
		this,
		&ANotebookEnemy::ResetAttackCooldown,
		AttackCooldown,
		false);
}

void ANotebookEnemy::ResetAttackCooldown()
{
	bAttackOnCooldown = false;
}

void ANotebookEnemy::RecoverFromKnockdown()
{
	if (CurrentState != EEnemyState::Knockdown)
	{
		return;
	}

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->MaxFlySpeed = ChaseSpeed;
	CurrentState = EEnemyState::Idle;
	PlayStateFlipbook(IdleFlipbook, true);
}

void ANotebookEnemy::NotifyDeathToGameMode()
{
	if (!bDeathNotified)
	{
		bDeathNotified = true;
		if (UWorld* World = GetWorld())
		{
			if (ANotebookGameMode* GameMode = World->GetAuthGameMode<ANotebookGameMode>())
			{
				GameMode->OnEnemyKilled();
			}
		}
	}
}

void ANotebookEnemy::FinishDeath()
{
	NotifyDeathToGameMode();
	Destroy();
}

void ANotebookEnemy::EndHitStop()
{
	CustomTimeDilation = 1.0f;
}

void ANotebookEnemy::PlayStateFlipbook(UPaperFlipbook* TargetFlipbook, bool bLooping)
{
	if (!EnemyFlipbook || !TargetFlipbook)
	{
		return;
	}

	const bool bFlipbookChanged = (EnemyFlipbook->GetFlipbook() != TargetFlipbook);
	if (bFlipbookChanged)
	{
		EnemyFlipbook->SetFlipbook(TargetFlipbook);
	}

	EnemyFlipbook->SetLooping(bLooping);
	EnemyFlipbook->SetPlayRate(1.0f);
	if (!bLooping)
	{
		EnemyFlipbook->PlayFromStart();
	}
	else if (bFlipbookChanged || !EnemyFlipbook->IsPlaying())
	{
		EnemyFlipbook->Play();
	}
}

void ANotebookEnemy::FaceDirection(const FVector& Direction)
{
	if (FMath::IsNearlyZero(Direction.Y) || !EnemyFlipbook)
	{
		return;
	}

	FVector Scale = EnemyFlipbook->GetRelativeScale3D();
	Scale.X = 1.6f;
	Scale.Y = Direction.Y > 0.0f ? 1.6f : -1.6f;
	Scale.Z = 1.6f;
	EnemyFlipbook->SetRelativeScale3D(Scale);
}
