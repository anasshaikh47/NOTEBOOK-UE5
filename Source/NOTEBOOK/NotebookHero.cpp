#include "NotebookHero.h"

#include "NotebookEnemy.h"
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

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> DashAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Dash.FB_Hero_Dash"));
	if (!DashFlipbook && DashAsset.Succeeded())
	{
		DashFlipbook = DashAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> KnockdownAsset(
		TEXT("/Game/Art/Characters/Hero/FB_Hero_Knockdown.FB_Hero_Knockdown"));
	if (!KnockdownFlipbook && KnockdownAsset.Succeeded())
	{
		KnockdownFlipbook = KnockdownAsset.Object;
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
	Movement->MaxAcceleration = 4500.0f;
	Movement->BrakingDecelerationFlying = 4500.0f;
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
	Movement->MaxAcceleration = 4500.0f;
	Movement->BrakingDecelerationFlying = 4500.0f;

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
	if (UPaperFlipbook* LoadedDash = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Dash.FB_Hero_Dash")))
	{
		DashFlipbook = LoadedDash;
	}
	if (UPaperFlipbook* LoadedKnockdown = LoadObject<UPaperFlipbook>(nullptr, TEXT("/Game/Art/Characters/Hero/FB_Hero_Knockdown.FB_Hero_Knockdown")))
	{
		KnockdownFlipbook = LoadedKnockdown;
	}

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

void ANotebookHero::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const FVector ActorLocation = GetActorLocation();
	const FVector ClampedLocation(
		FMath::Clamp(ActorLocation.X, MinX, MaxX),
		FMath::Clamp(ActorLocation.Y, MinY, MaxY),
		ActorLocation.Z);

	if (!ActorLocation.Equals(ClampedLocation, KINDA_SMALL_NUMBER))
	{
		SetActorLocation(ClampedLocation, false, nullptr, ETeleportType::TeleportPhysics);
	}

	if (CurrentState == EHeroState::Dash)
	{
		GetCharacterMovement()->Velocity = ActiveDashDirection * DashSpeed;
	}
	else if ((CurrentState == EHeroState::Idle || CurrentState == EHeroState::Run)
		&& !CurrentMoveInput.IsNearlyZero())
	{
		AddMovementInput(GetWorldDirectionFromInput(CurrentMoveInput));
	}

	if (CurrentState == EHeroState::Idle || CurrentState == EHeroState::Run)
	{
		if (GetVelocity().SizeSquared2D() > 25.0f)
		{
			CurrentState = EHeroState::Run;
			PlayStateFlipbook(RunFlipbook, true);
		}
		else
		{
			CurrentState = EHeroState::Idle;
			PlayStateFlipbook(IdleFlipbook, true);
		}
	}
}

void ANotebookHero::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindAxis("MoveUpDown", this, &ANotebookHero::MoveUpDown);
	PlayerInputComponent->BindAxis("MoveLeftRight", this, &ANotebookHero::MoveLeftRight);
	PlayerInputComponent->BindAction("Attack", IE_Pressed, this, &ANotebookHero::Attack);
	PlayerInputComponent->BindAction("Dash", IE_Pressed, this, &ANotebookHero::Dash);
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
	if (CurrentState != EHeroState::Idle && CurrentState != EHeroState::Run)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(StateTimerHandle);
	CurrentState = EHeroState::Attack;
	PlayStateFlipbook(AttackFlipbook, false, 1.4f);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FVector AttackDirection = GetAimDirection();
	Movement->MaxFlySpeed = FMath::Max(MoveSpeed, AttackLungeSpeed);
	Movement->Velocity = AttackDirection * AttackLungeSpeed;

	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_WorldDynamic));

	TArray<AActor*> ActorsToIgnore;
	ActorsToIgnore.Add(this);

	TArray<AActor*> HitActors;
	const FVector OverlapLocation = GetActorLocation() + AttackDirection * (AttackRange * 0.8f);
	UKismetSystemLibrary::SphereOverlapActors(
		this,
		OverlapLocation,
		AttackRadius,
		ObjectTypes,
		nullptr,
		ActorsToIgnore,
		HitActors);

	bool bHitEnemy = false;
	for (AActor* HitActor : HitActors)
	{
		if (ANotebookEnemy* Enemy = Cast<ANotebookEnemy>(HitActor))
		{
			bHitEnemy = true;
			UGameplayStatics::ApplyDamage(
				Enemy,
				AttackDamage,
				GetInstigatorController(),
				this,
				nullptr);
			Enemy->ApplyHitStop(0.08f, 0.045f);
		}
	}

	if (bHitEnemy)
	{
		CustomTimeDilation = 0.08f;
		GetWorldTimerManager().SetTimer(
			HitStopTimerHandle,
			this,
			&ANotebookHero::EndHitStop,
			0.045f,
			false);
		SpawnInkSlash(AttackDirection);
	}

	GetWorldTimerManager().SetTimer(
		StateTimerHandle,
		this,
		&ANotebookHero::ResetToIdle,
		AttackDuration,
		false);
}

void ANotebookHero::Dash()
{
	if ((CurrentState != EHeroState::Idle && CurrentState != EHeroState::Run) || bDashOnCooldown)
	{
		return;
	}

	const FVector2D DashInput = CurrentMoveInput.IsNearlyZero()
		? FVector2D(bFacingRight ? 1.0f : -1.0f, 0.0f)
		: CurrentMoveInput;
	ActiveDashDirection = GetWorldDirectionFromInput(DashInput);

	GetWorldTimerManager().ClearTimer(StateTimerHandle);
	CurrentState = EHeroState::Dash;
	PlayStateFlipbook(DashFlipbook, false, 1.5f);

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

void ANotebookHero::TriggerKnockdown(FVector KnockbackVelocity, float RecoveryTime)
{
	if (bIsInvulnerable || CurrentState == EHeroState::Dash)
	{
		return;
	}

	bIsInvulnerable = true;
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
	ActiveDashDirection = FVector::ZeroVector;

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
	if (bIsInvulnerable || CurrentState == EHeroState::Dash)
	{
		return 0.0f;
	}

	const float AppliedDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.0f, Health - AppliedDamage);
	return AppliedDamage;
}

void ANotebookHero::EndHitStop()
{
	CustomTimeDilation = 1.0f;
}

void ANotebookHero::SpawnInkSlash(const FVector& Direction)
{
	if (!AttackFlipbook)
	{
		return;
	}

	if (InkSlashComponent)
	{
		GetWorldTimerManager().ClearTimer(InkSlashTimerHandle);
		InkSlashComponent->DestroyComponent();
		InkSlashComponent = nullptr;
	}

	InkSlashComponent = NewObject<UPaperFlipbookComponent>(this, NAME_None, RF_Transient);
	if (!InkSlashComponent)
	{
		return;
	}

	AddInstanceComponent(InkSlashComponent);
	InkSlashComponent->SetupAttachment(RootComponent);
	InkSlashComponent->SetRelativeLocation(Direction * AttackRange + FVector(0.0f, 0.0f, 15.0f));
	InkSlashComponent->SetRelativeRotation(
		FRotator(0.0f, -90.0f, -90.0f + Direction.Rotation().Yaw));
	InkSlashComponent->SetRelativeScale3D(FVector(1.5f, 1.5f, 1.5f));
	InkSlashComponent->SetFlipbook(AttackFlipbook);
	InkSlashComponent->SetLooping(false);
	InkSlashComponent->SetPlayRate(1.5f);
	InkSlashComponent->RegisterComponent();
	InkSlashComponent->PlayFromStart();

	GetWorldTimerManager().SetTimer(
		InkSlashTimerHandle,
		this,
		&ANotebookHero::DestroyInkSlash,
		0.22f,
		false);
}

void ANotebookHero::DestroyInkSlash()
{
	if (InkSlashComponent)
	{
		InkSlashComponent->DestroyComponent();
		InkSlashComponent = nullptr;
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
