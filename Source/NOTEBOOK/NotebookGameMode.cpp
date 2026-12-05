#include "NotebookGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NotebookEnemy.h"
#include "NotebookHero.h"

ANotebookGameMode::ANotebookGameMode()
{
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
			ANotebookHero* ExistingHero = nullptr;
			for (TActorIterator<ANotebookHero> It(World); It; ++It)
			{
				if (IsValid(*It))
				{
					ExistingHero = *It;
					break;
				}
			}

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

void ANotebookGameMode::OnEnemyKilled()
{
	EnemiesKilled++;
	EnemiesRemaining = FMath::Max(0, EnemiesRemaining - 1);
	if (EnemiesRemaining == 0)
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
	CurrentWave++;
	const int32 EnemyCount = 3 + ((CurrentWave - 1) * 2);
	EnemiesRemaining = 0;

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 EnemyIndex = 0; EnemyIndex < EnemyCount; ++EnemyIndex)
	{
		const FVector SpawnLocation = GetWaveSpawnLocation(EnemyIndex, EnemyCount);
		if (World->SpawnActor<ANotebookEnemy>(
			ANotebookEnemy::StaticClass(),
			SpawnLocation,
			FRotator::ZeroRotator,
			SpawnParameters))
		{
			EnemiesRemaining++;
		}
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Wave %d started with %d enemies."),
		CurrentWave,
		EnemiesRemaining);

	if (EnemiesRemaining == 0)
	{
		GetWorldTimerManager().SetTimer(
			NextWaveTimerHandle,
			this,
			&ANotebookGameMode::SpawnNextWave,
			3.0f,
			false);
	}
}

FVector ANotebookGameMode::GetWaveSpawnLocation(int32 EnemyIndex, int32 EnemyCount) const
{
	if (CurrentWave == 1)
	{
		static const FVector FirstWaveLocations[] =
		{
			FVector(-140.0f, -480.0f, 100.0f),
			FVector(220.0f, 480.0f, 100.0f),
			FVector(-140.0f, 480.0f, 100.0f)
		};
		return FirstWaveLocations[FMath::Clamp(EnemyIndex, 0, UE_ARRAY_COUNT(FirstWaveLocations) - 1)];
	}

	constexpr float MinHeroDistance = 420.0f;
	ANotebookHero* Hero = nullptr;
	if (UWorld* World = GetWorld())
	{
		Hero = Cast<ANotebookHero>(UGameplayStatics::GetActorOfClass(World, ANotebookHero::StaticClass()));
	}
	const FVector HeroLocation = Hero ? Hero->GetActorLocation() : FVector(40.0f, 0.0f, 105.0f);

	const float BaseAngle = 2.0f * PI * (static_cast<float>(EnemyIndex) + 0.5f)
		/ static_cast<float>(FMath::Max(EnemyCount, 1));
	const float CenterX = 80.0f;
	const float RadiusX = 240.0f;
	const float RadiusY = 560.0f;

	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		const float Angle = BaseAngle + Attempt * (PI / 6.0f);
		const FVector Candidate(
			FMath::Clamp(CenterX + FMath::Cos(Angle) * RadiusX, -160.0f, 320.0f),
			FMath::Clamp(FMath::Sin(Angle) * RadiusY, -580.0f, 580.0f),
			100.0f);
		if (FVector::Dist2D(Candidate, HeroLocation) >= MinHeroDistance)
		{
			return Candidate;
		}
	}

	// Fallback to the farthest arena edge corner from the Hero
	const float EdgeX = HeroLocation.X > 80.0f ? -150.0f : 310.0f;
	const float EdgeY = HeroLocation.Y > 0.0f ? -580.0f : 580.0f;
	return FVector(EdgeX, EdgeY, 100.0f);
}
