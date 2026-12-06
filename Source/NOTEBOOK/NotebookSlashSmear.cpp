#include "NotebookSlashSmear.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	TMap<TWeakObjectPtr<UWorld>, TArray<TWeakObjectPtr<ANotebookSlashSmear>>> GSlashSmearPools;

	TArray<TWeakObjectPtr<ANotebookSlashSmear>>& GetWorldPool(UWorld* World)
	{
		for (auto It = GSlashSmearPools.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}

		TArray<TWeakObjectPtr<ANotebookSlashSmear>>& Pool = GSlashSmearPools.FindOrAdd(World);
		Pool.RemoveAll([](const TWeakObjectPtr<ANotebookSlashSmear>& Ptr)
		{
			return !Ptr.IsValid();
		});
		return Pool;
	}
}

ANotebookSlashSmear::ANotebookSlashSmear()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	SmearFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("SmearFlipbook"));
	SmearFlipbook->SetupAttachment(SceneRoot);
	SmearFlipbook->SetLooping(false);
	SmearFlipbook->SetVisibility(false);
	SmearFlipbook->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UPaperFlipbook> CrescentAsset(
		TEXT("/Game/Art/VFX/FB_SlashCrescent.FB_SlashCrescent"));
	if (CrescentAsset.Succeeded())
	{
		SlashCrescentFlipbook = CrescentAsset.Object;
		SmearFlipbook->SetFlipbook(SlashCrescentFlipbook);
	}

	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
}

void ANotebookSlashSmear::BeginPlay()
{
	Super::BeginPlay();
	EnsureFlipbookLoaded();
	if (!bActiveInPool)
	{
		DeactivateToPool();
	}
}

void ANotebookSlashSmear::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (TArray<TWeakObjectPtr<ANotebookSlashSmear>>* Pool = GSlashSmearPools.Find(World))
		{
			Pool->RemoveAll([this](const TWeakObjectPtr<ANotebookSlashSmear>& Ptr)
			{
				return !Ptr.IsValid() || Ptr.Get() == this;
			});
		}
	}

	Super::EndPlay(EndPlayReason);
}

void ANotebookSlashSmear::EnsureFlipbookLoaded()
{
	if (!SlashCrescentFlipbook)
	{
		SlashCrescentFlipbook = LoadObject<UPaperFlipbook>(
			nullptr,
			TEXT("/Game/Art/VFX/FB_SlashCrescent.FB_SlashCrescent"));
	}
}

void ANotebookSlashSmear::PrewarmPool(UWorld* World, int32 Count)
{
	if (!World || Count <= 0)
	{
		return;
	}

	TArray<TWeakObjectPtr<ANotebookSlashSmear>>& Pool = GetWorldPool(World);
	while (Pool.Num() < Count)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ANotebookSlashSmear* Smear = World->SpawnActor<ANotebookSlashSmear>(
			ANotebookSlashSmear::StaticClass(),
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			Params);
		if (!Smear)
		{
			break;
		}
		Smear->DeactivateToPool();
		Pool.Add(Smear);
	}
}

ANotebookSlashSmear* ANotebookSlashSmear::AcquireFromPool(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	TArray<TWeakObjectPtr<ANotebookSlashSmear>>& Pool = GetWorldPool(World);
	for (const TWeakObjectPtr<ANotebookSlashSmear>& Candidate : Pool)
	{
		if (ANotebookSlashSmear* Smear = Candidate.Get())
		{
			if (!Smear->IsActiveInPool())
			{
				return Smear;
			}
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ANotebookSlashSmear* Spawned = World->SpawnActor<ANotebookSlashSmear>(
		ANotebookSlashSmear::StaticClass(),
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		Params);
	if (Spawned)
	{
		Pool.Add(Spawned);
	}
	return Spawned;
}

void ANotebookSlashSmear::ActivateSmear(
	const FVector& WorldLocation,
	const FVector& AimDirection,
	float RollDegrees,
	float BaseScale,
	bool bFlipVertical,
	float PlayRate,
	const FLinearColor& Tint)
{
	EnsureFlipbookLoaded();

	FVector Dir2D = FVector(AimDirection.X, AimDirection.Y, 0.0f).GetSafeNormal();
	if (Dir2D.IsNearlyZero())
	{
		Dir2D = FVector(0.0f, 1.0f, 0.0f);
	}

	// Orient local +X along AimDirection and local +Y toward +Z (overhead camera), keeping sprite planar on XY paper.
	const FRotator PlanarRotation = FRotationMatrix::MakeFromXY(Dir2D, FVector::UpVector).Rotator();
	SetActorLocationAndRotation(WorldLocation, PlanarRotation);

	bActiveInPool = true;
	Elapsed = 0.0f;
	ActiveBaseScale = FMath::Max(BaseScale, 0.25f);
	bActiveFlipVertical = bFlipVertical;
	ActiveTint = Tint;

	const float ClampedRate = FMath::Max(PlayRate, 0.1f);
	const float FlipbookLength = (SlashCrescentFlipbook && SlashCrescentFlipbook->GetTotalDuration() > 0.02f)
		? SlashCrescentFlipbook->GetTotalDuration()
		: 0.25f;
	Duration = FlipbookLength / ClampedRate;

	if (SmearFlipbook)
	{
		if (SlashCrescentFlipbook && SmearFlipbook->GetFlipbook() != SlashCrescentFlipbook)
		{
			SmearFlipbook->SetFlipbook(SlashCrescentFlipbook);
		}
		// Local Pitch rotates around local Y (which is World +Z), tilting the crescent in the XY plane.
		SmearFlipbook->SetRelativeRotation(FRotator(RollDegrees, 0.0f, 0.0f));
		const float ZSign = bActiveFlipVertical ? -1.0f : 1.0f;
		SmearFlipbook->SetRelativeScale3D(FVector(ActiveBaseScale, ActiveBaseScale, ActiveBaseScale * ZSign));
		SmearFlipbook->SetSpriteColor(ActiveTint);
		SmearFlipbook->SetLooping(false);
		SmearFlipbook->SetPlayRate(ClampedRate);
		SmearFlipbook->SetVisibility(true);
		SmearFlipbook->PlayFromStart();
	}

	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
}

void ANotebookSlashSmear::DeactivateToPool()
{
	bActiveInPool = false;
	Elapsed = 0.0f;
	SetActorTickEnabled(false);
	SetActorHiddenInGame(true);

	if (SmearFlipbook)
	{
		SmearFlipbook->Stop();
		SmearFlipbook->SetVisibility(false);
	}
}

void ANotebookSlashSmear::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bActiveInPool)
	{
		return;
	}

	Elapsed += DeltaTime;
	const float Alpha = FMath::Clamp(Elapsed / FMath::Max(Duration, 0.01f), 0.0f, 1.0f);

	if (SmearFlipbook)
	{
		const float Swell = FMath::Lerp(0.92f, 1.10f, FMath::Sin(Alpha * PI * 0.65f));
		const float ZSign = bActiveFlipVertical ? -1.0f : 1.0f;
		SmearFlipbook->SetRelativeScale3D(FVector(ActiveBaseScale * Swell, ActiveBaseScale * Swell, ActiveBaseScale * Swell * ZSign));

		FLinearColor Color = ActiveTint;
		if (Alpha > 0.55f)
		{
			Color.A *= 1.0f - ((Alpha - 0.55f) / 0.45f);
		}
		SmearFlipbook->SetSpriteColor(Color);
	}

	if (Alpha >= 1.0f)
	{
		DeactivateToPool();
	}
}
