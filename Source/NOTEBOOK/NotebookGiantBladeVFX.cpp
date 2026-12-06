#include "NotebookGiantBladeVFX.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"

namespace
{
	TMap<TWeakObjectPtr<UWorld>, TArray<TWeakObjectPtr<ANotebookPooledVFXActor>>> GGiantBladeVFXPools;

	TArray<TWeakObjectPtr<ANotebookPooledVFXActor>>& GetWorldPool(UWorld* World)
	{
		for (auto It = GGiantBladeVFXPools.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}

		TArray<TWeakObjectPtr<ANotebookPooledVFXActor>>& Pool = GGiantBladeVFXPools.FindOrAdd(World);
		Pool.RemoveAll([](const TWeakObjectPtr<ANotebookPooledVFXActor>& Ptr)
		{
			return !Ptr.IsValid();
		});
		return Pool;
	}
}

ANotebookPooledVFXActor::ANotebookPooledVFXActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	PrimaryFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("PrimaryFlipbook"));
	PrimaryFlipbook->SetupAttachment(SceneRoot);
	PrimaryFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
	PrimaryFlipbook->SetLooping(false);
	PrimaryFlipbook->SetVisibility(false);
	PrimaryFlipbook->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
}

void ANotebookPooledVFXActor::BeginPlay()
{
	Super::BeginPlay();
	if (!bActiveInPool)
	{
		DeactivateToPool();
	}
}

void ANotebookPooledVFXActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (TArray<TWeakObjectPtr<ANotebookPooledVFXActor>>* Pool = GGiantBladeVFXPools.Find(World))
		{
			Pool->RemoveAll([this](const TWeakObjectPtr<ANotebookPooledVFXActor>& Ptr)
			{
				return !Ptr.IsValid() || Ptr.Get() == this;
			});
		}
	}

	Super::EndPlay(EndPlayReason);
}

UPaperFlipbook* ANotebookPooledVFXActor::LoadFlipbookCached(TObjectPtr<UPaperFlipbook>& CacheSlot, const TCHAR* AssetPath)
{
	if (!CacheSlot && AssetPath)
	{
		CacheSlot = LoadObject<UPaperFlipbook>(nullptr, AssetPath);
	}
	return CacheSlot.Get();
}

void ANotebookPooledVFXActor::BeginPooledPlayback(UPaperFlipbook* Flipbook, bool bLooping, float PlayRate, float InLifetime)
{
	bActiveInPool = true;
	Elapsed = 0.0f;
	Lifetime = FMath::Max(InLifetime, 0.02f);

	if (PrimaryFlipbook)
	{
		if (Flipbook && PrimaryFlipbook->GetFlipbook() != Flipbook)
		{
			PrimaryFlipbook->SetFlipbook(Flipbook);
		}
		PrimaryFlipbook->SetLooping(bLooping);
		PrimaryFlipbook->SetPlayRate(FMath::Max(PlayRate, 0.0f));
		PrimaryFlipbook->SetVisibility(true);
		if (bLooping || PlayRate > 0.0f)
		{
			PrimaryFlipbook->PlayFromStart();
		}
		else
		{
			PrimaryFlipbook->Stop();
		}
	}

	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);
}

void ANotebookPooledVFXActor::DeactivateToPool()
{
	bActiveInPool = false;
	Elapsed = 0.0f;
	SetActorTickEnabled(false);
	SetActorHiddenInGame(true);

	if (PrimaryFlipbook)
	{
		PrimaryFlipbook->Stop();
		PrimaryFlipbook->SetVisibility(false);
	}
}

template <typename TActor>
TActor* ANotebookPooledVFXActor::AcquireFromPool(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	TArray<TWeakObjectPtr<ANotebookPooledVFXActor>>& Pool = GetWorldPool(World);
	for (const TWeakObjectPtr<ANotebookPooledVFXActor>& Entry : Pool)
	{
		if (TActor* Candidate = Cast<TActor>(Entry.Get()))
		{
			if (!Candidate->IsActiveInPool())
			{
				return Candidate;
			}
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	TActor* Spawned = World->SpawnActor<TActor>(TActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Spawned)
	{
		Pool.Add(Spawned);
	}
	return Spawned;
}

template ANotebookInkRingVFX* ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkRingVFX>(UWorld*);
template ANotebookGiantBladeActor* ANotebookPooledVFXActor::AcquireFromPool<ANotebookGiantBladeActor>(UWorld*);
template ANotebookInkDebrisActor* ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkDebrisActor>(UWorld*);
template ANotebookInkStainActor* ANotebookPooledVFXActor::AcquireFromPool<ANotebookInkStainActor>(UWorld*);

void ANotebookPooledVFXActor::PrewarmGiantBladePools(UWorld* World, int32 MaxDebrisPool)
{
	if (!World)
	{
		return;
	}

	auto PrewarmClass = [World](UClass* ClassToSpawn, int32 DesiredCount)
	{
		TArray<TWeakObjectPtr<ANotebookPooledVFXActor>>& Pool = GetWorldPool(World);
		int32 Existing = 0;
		for (const TWeakObjectPtr<ANotebookPooledVFXActor>& Entry : Pool)
		{
			if (Entry.IsValid() && Entry->IsA(ClassToSpawn))
			{
				++Existing;
			}
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		while (Existing < DesiredCount)
		{
			ANotebookPooledVFXActor* Actor = World->SpawnActor<ANotebookPooledVFXActor>(
				ClassToSpawn,
				FVector::ZeroVector,
				FRotator::ZeroRotator,
				Params);
			if (!Actor)
			{
				break;
			}
			Actor->DeactivateToPool();
			Pool.Add(Actor);
			++Existing;
		}
	};

	PrewarmClass(ANotebookInkRingVFX::StaticClass(), 6);
	PrewarmClass(ANotebookGiantBladeActor::StaticClass(), 2);
	PrewarmClass(ANotebookInkDebrisActor::StaticClass(), FMath::Clamp(MaxDebrisPool, 8, 48));
	PrewarmClass(ANotebookInkStainActor::StaticClass(), 3);
}

// --- ANotebookInkRingVFX ---

void ANotebookInkRingVFX::ActivateRingVFX(
	const TCHAR* AssetPath,
	const FVector& WorldLocation,
	float StartScale,
	float EndScale,
	float SpinDegPerSec,
	float InLifetime,
	bool bLooping,
	const FLinearColor& StartColor,
	const FLinearColor& EndColor)
{
	UPaperFlipbook* LoadedFlipbook = AssetPath ? LoadObject<UPaperFlipbook>(nullptr, AssetPath) : nullptr;
	InitialScale = FMath::Max(StartScale, 0.05f);
	TargetScale = FMath::Max(EndScale, 0.05f);
	SpinSpeed = SpinDegPerSec;
	BeginColor = StartColor;
	FinishColor = EndColor;

	SetActorLocationAndRotation(WorldLocation, FRotator::ZeroRotator);
	if (PrimaryFlipbook)
	{
		PrimaryFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
		PrimaryFlipbook->SetRelativeScale3D(FVector(InitialScale, InitialScale, InitialScale));
		PrimaryFlipbook->SetSpriteColor(BeginColor);
	}

	const float FlipRate = (LoadedFlipbook && !bLooping && LoadedFlipbook->GetTotalDuration() > 0.02f)
		? (LoadedFlipbook->GetTotalDuration() / FMath::Max(InLifetime, 0.02f))
		: 1.0f;
	BeginPooledPlayback(LoadedFlipbook, bLooping, FlipRate, InLifetime);
}

void ANotebookInkRingVFX::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bActiveInPool)
	{
		return;
	}

	Elapsed += DeltaTime;
	const float Alpha = FMath::Clamp(Elapsed / FMath::Max(Lifetime, 0.01f), 0.0f, 1.0f);

	if (!FMath::IsNearlyZero(SpinSpeed))
	{
		AddActorWorldRotation(FRotator(0.0f, SpinSpeed * DeltaTime, 0.0f));
	}

	if (PrimaryFlipbook)
	{
		const float S = FMath::Lerp(InitialScale, TargetScale, Alpha);
		PrimaryFlipbook->SetRelativeScale3D(FVector(S, S, S));
		PrimaryFlipbook->SetSpriteColor(FMath::Lerp(BeginColor, FinishColor, Alpha));
	}

	if (Alpha >= 1.0f)
	{
		DeactivateToPool();
	}
}

// --- ANotebookGiantBladeActor ---

ANotebookGiantBladeActor::ANotebookGiantBladeActor()
{
	HiltFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("HiltFlipbook"));
	HiltFlipbook->SetupAttachment(SceneRoot);
	HiltFlipbook->SetRelativeLocation(FVector(0.0f, 0.0f, 1.5f));
	HiltFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
	HiltFlipbook->SetLooping(false);
	HiltFlipbook->SetVisibility(false);
	HiltFlipbook->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ANotebookGiantBladeActor::ActivateGiantBlade(
	const FVector& InImpactLocation,
	float DropStartOffsetX,
	float InDropDuration,
	float InBlueToBlackDuration,
	float InBlackToFadeDuration,
	float InBladeScale)
{
	UPaperFlipbook* BladeFB = LoadFlipbookCached(
		CachedBladeFlipbook,
		TEXT("/Game/Art/VFX/FB_GiantBlade_Blade.FB_GiantBlade_Blade"));
	UPaperFlipbook* HiltFB = LoadFlipbookCached(
		CachedHiltFlipbook,
		TEXT("/Game/Art/VFX/FB_GiantBlade_Hilt.FB_GiantBlade_Hilt"));

	ImpactLocation = InImpactLocation + FVector(0.0f, 0.0f, 24.0f);
	DropStartLocation = ImpactLocation + FVector(-FMath::Abs(DropStartOffsetX), 0.0f, 90.0f);
	DropDuration = FMath::Max(InDropDuration, 0.03f);
	BlueToBlackDuration = FMath::Max(InBlueToBlackDuration, 0.05f);
	BlackToFadeDuration = FMath::Max(InBlackToFadeDuration, 0.05f);
	BladeScale = FMath::Max(InBladeScale, 0.5f);

	SetActorLocationAndRotation(DropStartLocation, FRotator::ZeroRotator);

	// Strictly blue energy (no purple) + jet black hilt at launch
	const FLinearColor ElectricBlue(0.14f, 0.45f, 1.0f, 1.0f);
	if (PrimaryFlipbook)
	{
		PrimaryFlipbook->SetRelativeScale3D(FVector(BladeScale, BladeScale, BladeScale));
		PrimaryFlipbook->SetSpriteColor(ElectricBlue);
	}
	if (HiltFlipbook)
	{
		if (HiltFB && HiltFlipbook->GetFlipbook() != HiltFB)
		{
			HiltFlipbook->SetFlipbook(HiltFB);
		}
		HiltFlipbook->SetRelativeScale3D(FVector(BladeScale, BladeScale, BladeScale));
		HiltFlipbook->SetSpriteColor(FLinearColor::White);
		HiltFlipbook->SetVisibility(true);
	}

	const float TotalTime = DropDuration + BlueToBlackDuration + BlackToFadeDuration;
	BeginPooledPlayback(BladeFB, false, 1.0f, TotalTime);
}

void ANotebookGiantBladeActor::DeactivateToPool()
{
	if (HiltFlipbook)
	{
		HiltFlipbook->Stop();
		HiltFlipbook->SetVisibility(false);
	}
	Super::DeactivateToPool();
}

void ANotebookGiantBladeActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bActiveInPool)
	{
		return;
	}

	Elapsed += DeltaTime;

	const FLinearColor ElectricBlue(0.14f, 0.45f, 1.0f, 1.0f);
	const FLinearColor CooledBlack(0.04f, 0.04f, 0.05f, 1.0f);
	const FLinearColor FadedBlack(0.04f, 0.04f, 0.05f, 0.0f);

	if (Elapsed < DropDuration)
	{
		const float DropT = FMath::Clamp(Elapsed / DropDuration, 0.0f, 1.0f);
		const float Accel = FMath::Pow(DropT, 2.2f);
		SetActorLocation(FMath::Lerp(DropStartLocation, ImpactLocation, Accel));
		if (PrimaryFlipbook)
		{
			PrimaryFlipbook->SetSpriteColor(ElectricBlue);
		}
		if (HiltFlipbook)
		{
			HiltFlipbook->SetSpriteColor(FLinearColor::White);
		}
	}
	else if (Elapsed < DropDuration + BlueToBlackDuration)
	{
		const float CoolT = FMath::Clamp((Elapsed - DropDuration) / BlueToBlackDuration, 0.0f, 1.0f);
		// Slight settle embed + post-impact tremor
		const float Tremor = FMath::Sin(Elapsed * 95.0f) * 3.0f * (1.0f - CoolT);
		SetActorLocation(ImpactLocation + FVector(4.0f, Tremor, 0.0f));
		if (PrimaryFlipbook)
		{
			PrimaryFlipbook->SetSpriteColor(FMath::Lerp(ElectricBlue, CooledBlack, CoolT));
		}
	}
	else
	{
		const float FadeT = FMath::Clamp(
			(Elapsed - DropDuration - BlueToBlackDuration) / BlackToFadeDuration,
			0.0f,
			1.0f);
		SetActorLocation(ImpactLocation + FVector(4.0f, 0.0f, 0.0f));
		if (PrimaryFlipbook)
		{
			PrimaryFlipbook->SetSpriteColor(FMath::Lerp(CooledBlack, FadedBlack, FadeT));
		}
		if (HiltFlipbook)
		{
			HiltFlipbook->SetSpriteColor(FLinearColor(1.0f, 1.0f, 1.0f, 1.0f - FadeT));
		}

		if (FadeT >= 1.0f)
		{
			DeactivateToPool();
		}
	}
}

// --- ANotebookInkDebrisActor ---

void ANotebookInkDebrisActor::ActivateDebris(
	const FVector& SpawnLocation,
	const FVector& InitialVelocity2D,
	float InitialUpVelocity,
	float SpinDegPerSec,
	float InScale,
	float InLifetime,
	int32 VariantFrame)
{
	UPaperFlipbook* DebrisFB = LoadFlipbookCached(
		CachedDebrisFlipbook,
		TEXT("/Game/Art/VFX/FB_InkDebris.FB_InkDebris"));

	BaseLocation = SpawnLocation;
	Velocity2D = FVector(InitialVelocity2D.X, InitialVelocity2D.Y, 0.0f);
	UpVelocity = InitialUpVelocity;
	VerticalOffset = 0.0f;
	SpinSpeed = SpinDegPerSec;
	VisualScale = FMath::Max(InScale, 0.3f);

	SetActorLocationAndRotation(BaseLocation, FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f));
	BeginPooledPlayback(DebrisFB, false, 0.0f, InLifetime);

	if (PrimaryFlipbook)
	{
		const int32 NumFrames = DebrisFB ? FMath::Max(DebrisFB->GetNumFrames(), 1) : 1;
		PrimaryFlipbook->SetPlaybackPositionInFrames(FMath::Abs(VariantFrame) % NumFrames, false);
		PrimaryFlipbook->SetRelativeScale3D(FVector(VisualScale, VisualScale, VisualScale));
		PrimaryFlipbook->SetSpriteColor(FLinearColor::White);
	}
}

void ANotebookInkDebrisActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bActiveInPool)
	{
		return;
	}

	Elapsed += DeltaTime;
	const float Alpha = FMath::Clamp(Elapsed / FMath::Max(Lifetime, 0.01f), 0.0f, 1.0f);

	BaseLocation += Velocity2D * DeltaTime;
	Velocity2D = FMath::VInterpTo(Velocity2D, FVector::ZeroVector, DeltaTime, 3.2f);
	UpVelocity -= 1300.0f * DeltaTime;
	VerticalOffset += UpVelocity * DeltaTime;
	if (VerticalOffset < 0.0f)
	{
		VerticalOffset = 0.0f;
		UpVelocity = FMath::Abs(UpVelocity) * 0.35f;
		Velocity2D *= 0.65f;
	}

	SetActorLocation(BaseLocation + FVector(0.0f, 0.0f, VerticalOffset));
	AddActorWorldRotation(FRotator(0.0f, SpinSpeed * DeltaTime, 0.0f));

	if (PrimaryFlipbook && Alpha > 0.6f)
	{
		const float Fade = 1.0f - ((Alpha - 0.6f) / 0.4f);
		PrimaryFlipbook->SetSpriteColor(FLinearColor(1.0f, 1.0f, 1.0f, FMath::Clamp(Fade, 0.0f, 1.0f)));
	}

	if (Alpha >= 1.0f)
	{
		DeactivateToPool();
	}
}

// --- ANotebookInkStainActor ---

void ANotebookInkStainActor::ActivateInkStain(const FVector& ImpactCenter, float InScale, float InLifetime)
{
	UPaperFlipbook* StainFB = LoadFlipbookCached(
		CachedStainFlipbook,
		TEXT("/Game/Art/VFX/FB_InkCraterStain.FB_InkCraterStain"));

	// Keep crater stain at Z = 97.5f just beneath dead bodies (Z = 98.0f) on the ruled paper.
	const FVector GroundLoc(ImpactCenter.X, ImpactCenter.Y, 97.5f);
	SetActorLocationAndRotation(GroundLoc, FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f));

	const float S = FMath::Max(InScale, 0.4f);
	if (PrimaryFlipbook)
	{
		PrimaryFlipbook->SetRelativeScale3D(FVector(S, S, S));
		PrimaryFlipbook->SetSpriteColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.92f));
	}

	BeginPooledPlayback(StainFB, false, 0.0f, InLifetime);
}

void ANotebookInkStainActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bActiveInPool)
	{
		return;
	}

	Elapsed += DeltaTime;
	const float FadeStart = FMath::Max(0.0f, Lifetime - FadeOutDuration);
	if (Elapsed >= FadeStart && PrimaryFlipbook)
	{
		const float FadeAlpha = 1.0f - FMath::Clamp((Elapsed - FadeStart) / FMath::Max(FadeOutDuration, 0.1f), 0.0f, 1.0f);
		PrimaryFlipbook->SetSpriteColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.92f * FadeAlpha));
	}

	if (Elapsed >= Lifetime)
	{
		DeactivateToPool();
	}
}
