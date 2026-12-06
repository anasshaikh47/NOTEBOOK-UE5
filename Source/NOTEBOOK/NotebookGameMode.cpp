#include "NotebookGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NotebookEnemy.h"
#include "NotebookHero.h"

ANotebookGameMode::ANotebookGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = ANotebookHero::StaticClass();
}

void ANotebookGameMode::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	if (World)
	{
		APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
		ANotebookHero* PossessedHero = PC ? Cast<ANotebookHero>(PC->GetPawn()) : nullptr;

		if (!PossessedHero)
		{
			ANotebookHero* ExistingHero = Cast<ANotebookHero>(
				UGameplayStatics::GetActorOfClass(World, ANotebookHero::StaticClass()));

			if (!ExistingHero)
			{
				FActorSpawnParameters SpawnParams;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				ExistingHero = World->SpawnActor<ANotebookHero>(
					ANotebookHero::StaticClass(),
					FVector(40.0f, 0.0f, 105.0f),
					FRotator::ZeroRotator,
					SpawnParams);
			}

			if (ExistingHero && PC)
			{
				if (APawn* OldPawn = PC->GetPawn())
				{
					if (OldPawn != ExistingHero)
					{
						PC->UnPossess();
					}
				}
				PC->Possess(ExistingHero);
				PC->SetInputMode(FInputModeGameOnly());
			}
		}
	}

	SpawnNextWave();
}

void ANotebookGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ActiveEnemies.RemoveAll([](const TWeakObjectPtr<ANotebookEnemy>& Ptr)
	{
		return !Ptr.IsValid() || Ptr->CurrentState == EEnemyState::Dead;
	});
	AttackTokenHolders.RemoveAll([](const TWeakObjectPtr<ANotebookEnemy>& Ptr)
	{
		return !Ptr.IsValid() || Ptr->CurrentState == EEnemyState::Dead || Ptr->CurrentState == EEnemyState::Knockdown;
	});

	RebuildSpatialGrid();
	ReassignSurroundSlots();
}

void ANotebookGameMode::OnEnemyKilled()
{
	EnemiesKilled++;
	EnemiesRemaining = FMath::Max(0, EnemiesRemaining - 1);
	ReassignSurroundSlots();

	if (EnemiesRemaining == 0 && PendingSpawnLocations.Num() == 0)
	{
		UE_LOG(
			LogTemp,
			Log,
			TEXT("Wave %d cleared after %d total enemy defeats. Next wave in 3 seconds."),
			CurrentWave,
			EnemiesKilled);
		GetWorldTimerManager().SetTimer(
			NextWaveTimerHandle,
			this,
			&ANotebookGameMode::SpawnNextWave,
			3.0f,
			false);
	}
}

void ANotebookGameMode::SpawnNextWave()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(NextWaveTimerHandle);
	GetWorldTimerManager().ClearTimer(StaggerSpawnTimerHandle);
	PendingSpawnLocations.Reset();

	CurrentWave++;
	const int32 EnemyCount = 3 + ((CurrentWave - 1) * 2);
	EnemiesRemaining = 0;

	BuildWaveSpawnQueue(EnemyCount);
	UE_LOG(LogTemp, Log, TEXT("Wave %d queued %d staggered enemies."), CurrentWave, PendingSpawnLocations.Num());

	if (PendingSpawnLocations.Num() > 0)
	{
		SpawnNextQueuedEnemy();
	}
	else
	{
		GetWorldTimerManager().SetTimer(
			NextWaveTimerHandle,
			this,
			&ANotebookGameMode::SpawnNextWave,
			3.0f,
			false);
	}
}

void ANotebookGameMode::BuildWaveSpawnQueue(int32 EnemyCount)
{
	UWorld* World = GetWorld();
	ANotebookHero* Hero = World
		? Cast<ANotebookHero>(UGameplayStatics::GetActorOfClass(World, ANotebookHero::StaticClass()))
		: nullptr;
	const FVector HeroLoc = Hero ? Hero->GetActorLocation() : FVector(40.0f, 0.0f, 105.0f);

	// Spread perimeter anchors along the top gate, left edge, right edge, and bottom corners.
	static const FVector EdgeAnchors[] =
	{
		FVector(-155.0f, -540.0f, 100.0f),
		FVector(-165.0f, -180.0f, 100.0f),
		FVector(-165.0f,  180.0f, 100.0f),
		FVector(-155.0f,  540.0f, 100.0f),
		FVector(  70.0f, -580.0f, 100.0f),
		FVector(  70.0f,  580.0f, 100.0f),
		FVector( 290.0f, -520.0f, 100.0f),
		FVector( 290.0f,  520.0f, 100.0f),
		FVector( 310.0f, -220.0f, 100.0f),
		FVector( 310.0f,  220.0f, 100.0f)
	};

	TArray<FVector> ExistingAndQueued;
	for (const TWeakObjectPtr<ANotebookEnemy>& EnemyPtr : ActiveEnemies)
	{
		if (EnemyPtr.IsValid() && EnemyPtr->CurrentState != EEnemyState::Dead)
		{
			ExistingAndQueued.Add(EnemyPtr->GetActorLocation());
		}
	}

	const float MinHeroDist = FMath::Max(CrowdConfig.MinHeroSpawnDistance, 420.0f);
	const float MinEnemySpacing = FMath::Max(CrowdConfig.MinEnemySpawnSpacing, 90.0f);
	constexpr int32 NumAnchors = UE_ARRAY_COUNT(EdgeAnchors);

	// Shuffle anchor traversal order each wave after Wave 1 so spawn directions feel organic.
	TArray<int32> AnchorOrder;
	AnchorOrder.Reserve(NumAnchors);
	for (int32 i = 0; i < NumAnchors; ++i)
	{
		AnchorOrder.Add(i);
	}
	if (CurrentWave > 1)
	{
		for (int32 i = AnchorOrder.Num() - 1; i > 0; --i)
		{
			AnchorOrder.Swap(i, FMath::RandRange(0, i));
		}
	}

	for (int32 SpawnIdx = 0; SpawnIdx < EnemyCount; ++SpawnIdx)
	{
		FVector ChosenPoint = FVector::ZeroVector;
		bool bFoundValid = false;

		for (int32 Attempt = 0; Attempt < 36; ++Attempt)
		{
			const int32 AnchorIdx = AnchorOrder[(SpawnIdx + Attempt) % NumAnchors];
			const FVector Anchor = EdgeAnchors[AnchorIdx];
			const float JitterX = (CurrentWave == 1 && Attempt == 0) ? 0.0f : FMath::FRandRange(-45.0f, 45.0f);
			const float JitterY = (CurrentWave == 1 && Attempt == 0) ? 0.0f : FMath::FRandRange(-85.0f, 85.0f);

			const FVector Candidate(
				FMath::Clamp(Anchor.X + JitterX, ArenaMinX + 10.0f, ArenaMaxX - 10.0f),
				FMath::Clamp(Anchor.Y + JitterY, ArenaMinY + 15.0f, ArenaMaxY - 15.0f),
				100.0f);

			if (FVector::Dist2D(Candidate, HeroLoc) < MinHeroDist)
			{
				continue;
			}

			bool bTooCloseToOther = false;
			for (const FVector& Other : ExistingAndQueued)
			{
				if (FVector::Dist2D(Candidate, Other) < MinEnemySpacing)
				{
					bTooCloseToOther = true;
					break;
				}
			}
			if (!bTooCloseToOther)
			{
				ChosenPoint = Candidate;
				bFoundValid = true;
				break;
			}
		}

		if (!bFoundValid)
		{
			// Pick the farthest arena corner from Hero respecting spacing as fallback.
			const float CornerX = (HeroLoc.X > (ArenaMinX + ArenaMaxX) * 0.5f) ? (ArenaMinX + 20.0f) : (ArenaMaxX - 20.0f);
			const float CornerY = (HeroLoc.Y > 0.0f)
				? (ArenaMinY + 30.0f + (SpawnIdx % 3) * 95.0f)
				: (ArenaMaxY - 30.0f - (SpawnIdx % 3) * 95.0f);
			ChosenPoint = ClampToArena(FVector(CornerX, CornerY, 100.0f));
			ChosenPoint.Z = 100.0f;
		}

		PendingSpawnLocations.Add(ChosenPoint);
		ExistingAndQueued.Add(ChosenPoint);
	}
}

void ANotebookGameMode::SpawnNextQueuedEnemy()
{
	UWorld* World = GetWorld();
	if (!World || PendingSpawnLocations.Num() == 0)
	{
		return;
	}

	FVector SpawnLoc = PendingSpawnLocations[0];
	PendingSpawnLocations.RemoveAt(0);

	// Re-check hero distance at the actual staggered spawn moment in case hero moved near the queued edge.
	if (ANotebookHero* Hero = Cast<ANotebookHero>(UGameplayStatics::GetActorOfClass(World, ANotebookHero::StaticClass())))
	{
		const FVector HeroLoc = Hero->GetActorLocation();
		if (FVector::Dist2D(SpawnLoc, HeroLoc) < FMath::Max(CrowdConfig.MinHeroSpawnDistance, 420.0f))
		{
			const float AltX = (HeroLoc.X > (ArenaMinX + ArenaMaxX) * 0.5f) ? (ArenaMinX + 20.0f) : (ArenaMaxX - 20.0f);
			const float AltY = (HeroLoc.Y > 0.0f) ? (ArenaMinY + 40.0f) : (ArenaMaxY - 40.0f);
			SpawnLoc = FVector(AltX, AltY, 100.0f);
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ANotebookEnemy* Spawned = World->SpawnActor<ANotebookEnemy>(
		ANotebookEnemy::StaticClass(),
		SpawnLoc,
		FRotator::ZeroRotator,
		SpawnParams))
	{
		EnemiesRemaining++;
		ReassignSurroundSlots();
	}

	if (PendingSpawnLocations.Num() > 0)
	{
		const float MinDelay = FMath::Max(0.05f, CrowdConfig.SpawnStaggerMin);
		const float MaxDelay = FMath::Max(MinDelay, CrowdConfig.SpawnStaggerMax);
		const float NextDelay = FMath::FRandRange(MinDelay, MaxDelay);
		GetWorldTimerManager().SetTimer(
			StaggerSpawnTimerHandle,
			this,
			&ANotebookGameMode::SpawnNextQueuedEnemy,
			NextDelay,
			false);
	}
}

void ANotebookGameMode::RegisterEnemy(ANotebookEnemy* Enemy)
{
	if (!Enemy || Enemy->CurrentState == EEnemyState::Dead)
	{
		return;
	}

	ActiveEnemies.AddUnique(Enemy);
	ReassignSurroundSlots();
}

void ANotebookGameMode::UnregisterEnemy(ANotebookEnemy* Enemy)
{
	if (!Enemy)
	{
		return;
	}

	ActiveEnemies.Remove(Enemy);
	AttackTokenHolders.Remove(Enemy);
	AssignedSlots.Remove(Enemy);
	ReassignSurroundSlots();
}

void ANotebookGameMode::ReassignSurroundSlots()
{
	UWorld* World = GetWorld();
	ANotebookHero* Hero = World
		? Cast<ANotebookHero>(UGameplayStatics::GetActorOfClass(World, ANotebookHero::StaticClass()))
		: nullptr;
	const FVector HeroLoc = Hero ? Hero->GetActorLocation() : FVector(40.0f, 0.0f, 105.0f);

	struct FEnemyAngleEntry
	{
		ANotebookEnemy* Enemy = nullptr;
		float AngleRad = 0.0f;
	};

	TArray<FEnemyAngleEntry> Entries;
	Entries.Reserve(ActiveEnemies.Num());
	for (const TWeakObjectPtr<ANotebookEnemy>& Ptr : ActiveEnemies)
	{
		ANotebookEnemy* Enemy = Ptr.Get();
		if (!Enemy || Enemy->CurrentState == EEnemyState::Dead)
		{
			continue;
		}
		const FVector Rel = Enemy->GetActorLocation() - HeroLoc;
		const float Angle = FMath::Atan2(Rel.Y, Rel.X);
		Entries.Add({ Enemy, Angle });
	}

	if (Entries.Num() == 0)
	{
		return;
	}

	// Sort by polar angle around Hero so radial slot assignments never cross paths.
	Entries.Sort([](const FEnemyAngleEntry& A, const FEnemyAngleEntry& B)
	{
		return A.AngleRad < B.AngleRad;
	});

	const int32 Count = Entries.Num();
	const float InnerR = FMath::Clamp(CrowdConfig.SlotRadiusMin + 18.0f, 130.0f, 220.0f);
	const float OuterR = FMath::Clamp(CrowdConfig.SlotRadiusMax - 12.0f, InnerR, 220.0f);
	const float MidR = (InnerR + OuterR) * 0.5f;
	const float AngleStep = (2.0f * PI) / static_cast<float>(Count);

	// Circular-mean alignment minimizes total angular shift and eliminates wrap discontinuities across -PI/+PI.
	float SumSin = 0.0f;
	float SumCos = 0.0f;
	for (int32 i = 0; i < Count; ++i)
	{
		const float DeltaAngle = Entries[i].AngleRad - (AngleStep * static_cast<float>(i));
		SumSin += FMath::Sin(DeltaAngle);
		SumCos += FMath::Cos(DeltaAngle);
	}
	const float BaseAngle = FMath::Atan2(SumSin, SumCos);

	AssignedSlots.Reset();
	for (int32 i = 0; i < Count; ++i)
	{
		FEnemySlotData Slot;
		Slot.AngleRad = BaseAngle + AngleStep * static_cast<float>(i);
		if (Count <= 5)
		{
			Slot.Radius = FMath::Lerp(InnerR, MidR, static_cast<float>(i % 2));
		}
		else
		{
			Slot.Radius = (i % 2 == 0) ? InnerR : OuterR;
		}
		AssignedSlots.Add(Entries[i].Enemy, Slot);
	}
}

int32 ANotebookGameMode::GetMaxConcurrentAttackers() const
{
#if PLATFORM_ANDROID || PLATFORM_IOS
	return FMath::Clamp(CrowdConfig.MaxConcurrentAttackersMobile, 1, 2);
#else
	return FMath::Max(CrowdConfig.MaxConcurrentAttackersPC, 1);
#endif
}

bool ANotebookGameMode::TryAcquireAttackToken(ANotebookEnemy* Enemy)
{
	if (!Enemy || Enemy->CurrentState == EEnemyState::Dead || Enemy->CurrentState == EEnemyState::Knockdown)
	{
		return false;
	}

	if (AttackTokenHolders.Contains(Enemy))
	{
		return true;
	}

	AttackTokenHolders.RemoveAll([](const TWeakObjectPtr<ANotebookEnemy>& Ptr)
	{
		return !Ptr.IsValid() || Ptr->CurrentState == EEnemyState::Dead || Ptr->CurrentState == EEnemyState::Knockdown;
	});

	if (AttackTokenHolders.Num() < GetMaxConcurrentAttackers())
	{
		AttackTokenHolders.Add(Enemy);
		return true;
	}

	return false;
}

void ANotebookGameMode::ReleaseAttackToken(ANotebookEnemy* Enemy)
{
	if (Enemy)
	{
		AttackTokenHolders.Remove(Enemy);
	}
}

bool ANotebookGameMode::HasAttackToken(const ANotebookEnemy* Enemy) const
{
	return Enemy && AttackTokenHolders.Contains(Enemy);
}

FVector ANotebookGameMode::GetEnemySlotLocation(const ANotebookEnemy* Enemy, const FVector& HeroLocation) const
{
	if (!Enemy)
	{
		return HeroLocation;
	}

	if (const FEnemySlotData* Slot = AssignedSlots.Find(const_cast<ANotebookEnemy*>(Enemy)))
	{
		const FVector Offset(FMath::Cos(Slot->AngleRad) * Slot->Radius, FMath::Sin(Slot->AngleRad) * Slot->Radius, 0.0f);
		FVector SlotWorld(HeroLocation.X + Offset.X, HeroLocation.Y + Offset.Y, Enemy->GetActorLocation().Z);
		return ClampToArena(SlotWorld);
	}

	const FVector FallbackDir = (Enemy->GetActorLocation() - HeroLocation).GetSafeNormal2D();
	return ClampToArena(HeroLocation + FallbackDir * CrowdConfig.SlotRadiusMin);
}

FIntPoint ANotebookGameMode::GetGridCell(const FVector& Location) const
{
	const float CellSize = FMath::Max(CrowdConfig.SpatialGridCellSize, 32.0f);
	return FIntPoint(FMath::FloorToInt(Location.X / CellSize), FMath::FloorToInt(Location.Y / CellSize));
}

void ANotebookGameMode::RebuildSpatialGrid()
{
	SpatialGrid.Reset();
	for (const TWeakObjectPtr<ANotebookEnemy>& Ptr : ActiveEnemies)
	{
		ANotebookEnemy* Enemy = Ptr.Get();
		if (!Enemy || Enemy->CurrentState == EEnemyState::Dead)
		{
			continue;
		}
		const FIntPoint Cell = GetGridCell(Enemy->GetActorLocation());
		SpatialGrid.FindOrAdd(Cell).Add(Enemy);
	}
}

FVector ANotebookGameMode::ComputeSpatialSeparation(const ANotebookEnemy* Enemy) const
{
	if (!Enemy || Enemy->CurrentState == EEnemyState::Dead)
	{
		return FVector::ZeroVector;
	}

	const FVector MyLoc = Enemy->GetActorLocation();
	const FIntPoint CenterCell = GetGridCell(MyLoc);
	const float SepRadius = FMath::Max(CrowdConfig.MinSeparationDistance, 60.0f);
	const float SepRadiusSq = SepRadius * SepRadius;

	FVector TotalPush = FVector::ZeroVector;
	for (int32 Dx = -1; Dx <= 1; ++Dx)
	{
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			const FIntPoint NeighborCell(CenterCell.X + Dx, CenterCell.Y + Dy);
			const TArray<TWeakObjectPtr<ANotebookEnemy>>* Bucket = SpatialGrid.Find(NeighborCell);
			if (!Bucket)
			{
				continue;
			}

			for (const TWeakObjectPtr<ANotebookEnemy>& OtherPtr : *Bucket)
			{
				ANotebookEnemy* Other = OtherPtr.Get();
				if (!Other || Other == Enemy || Other->CurrentState == EEnemyState::Dead)
				{
					continue;
				}

				FVector Diff = MyLoc - Other->GetActorLocation();
				Diff.Z = 0.0f;
				const float DistSq = Diff.SizeSquared();
				if (DistSq < SepRadiusSq)
				{
					const float Dist = FMath::Sqrt(DistSq);
					if (Dist > KINDA_SMALL_NUMBER)
					{
						TotalPush += (Diff / Dist) * (SepRadius - Dist);
					}
					else
					{
						const float SideSign = (Enemy->GetUniqueID() % 2 == 0) ? 1.0f : -1.0f;
						TotalPush += FVector(0.0f, SideSign * SepRadius * 0.5f, 0.0f);
					}
				}
			}
		}
	}

	return TotalPush;
}

FVector ANotebookGameMode::ClampToArena(const FVector& Location) const
{
	return FVector(
		FMath::Clamp(Location.X, ArenaMinX, ArenaMaxX),
		FMath::Clamp(Location.Y, ArenaMinY, ArenaMaxY),
		Location.Z);
}
