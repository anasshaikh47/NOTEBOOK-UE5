#include "NotebookEnemy.h"

#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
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
}

void ANotebookEnemy::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (CurrentState == EEnemyState::Dead
		|| CurrentState == EEnemyState::Attack
		|| CurrentState == EEnemyState::Knockdown)
	{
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

	FVector ToHero = Hero->GetActorLocation() - GetActorLocation();
	ToHero.Z = 0.0f;
	const float DistanceToHero = ToHero.Size();
	const FVector Dir = ToHero.GetSafeNormal();
	FaceDirection(Dir);

	if (DistanceToHero <= AttackRange)
	{
		if (!bAttackOnCooldown)
		{
			StartAttack(Dir);
		}
		else
		{
			GetCharacterMovement()->StopMovementImmediately();
			CurrentState = EEnemyState::Idle;
			PlayStateFlipbook(IdleFlipbook, true);
		}
		return;
	}

	// Soft separation steering between living enemies so they surround instead of stacking
	constexpr float SeparationRadius = 70.0f;
	FVector Separation = FVector::ZeroVector;
	if (UWorld* World = GetWorld())
	{
		const FVector MyLoc = GetActorLocation();
		for (TActorIterator<ANotebookEnemy> It(World); It; ++It)
		{
			ANotebookEnemy* Other = *It;
			if (!Other || Other == this || Other->CurrentState == EEnemyState::Dead)
			{
				continue;
			}

			FVector Diff = MyLoc - Other->GetActorLocation();
			Diff.Z = 0.0f;
			const float Dist = Diff.Size();
			if (Dist < SeparationRadius)
			{
				if (Dist > KINDA_SMALL_NUMBER)
				{
					Separation += (Diff / Dist) * ((SeparationRadius - Dist) / SeparationRadius);
				}
				else
				{
					const float SideSign = (GetUniqueID() % 2 == 0) ? 1.0f : -1.0f;
					Separation += FVector(0.0f, SideSign, 0.0f);
				}
			}
		}
	}

	FVector MoveDir = (Dir + Separation * 1.4f);
	MoveDir.Z = 0.0f;
	MoveDir = MoveDir.GetSafeNormal();
	if (MoveDir.IsNearlyZero())
	{
		MoveDir = Dir;
	}

	CurrentState = EEnemyState::Chase;
	GetCharacterMovement()->MaxFlySpeed = ChaseSpeed;
	AddMovementInput(MoveDir, 1.0f);
	if (!GetController())
	{
		SetActorLocation(GetActorLocation() + MoveDir * ChaseSpeed * DeltaTime, false);
	}
	PlayStateFlipbook(RunFlipbook, true);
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
	AttackDirection = Direction.GetSafeNormal2D();
	PlayStateFlipbook(AttackFlipbook, false);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxFlySpeed = FMath::Max(ChaseSpeed, AttackLungeSpeed);
	Movement->Velocity = AttackDirection * AttackLungeSpeed;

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

	if (Hero->bIsInvulnerable || Hero->CurrentState == EHeroState::Dash)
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
