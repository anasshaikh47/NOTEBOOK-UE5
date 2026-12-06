#include "NotebookAssetGenCommandlet.h"

#if WITH_EDITOR

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/MaterialInterface.h"
#include "NotebookGameMode.h"
#include "NotebookHero.h"
#include "NotebookStickRig.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"

namespace
{
	void ApplyHeroDefaults(ANotebookHero* Hero, const TMap<FString, UPaperFlipbook*>& HeroFlipbooks)
	{
		if (!Hero)
		{
			return;
		}

		Hero->Modify();
		Hero->AutoPossessPlayer = EAutoReceiveInput::Player0;
		Hero->IdleFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Idle"));
		Hero->RunFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Run"));
		Hero->AttackFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Attack"));
		Hero->AttackUpFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Attack_Up"));
		Hero->AttackFinisherFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Attack_Finisher"));
		Hero->DashFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Dash"));
		Hero->JumpFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Jump"));
		Hero->KnockdownFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Knockdown"));
		Hero->SkillGiantBladeFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Skill_GiantBlade"));
		if (Hero->HeroFlipbook)
		{
			Hero->HeroFlipbook->Modify();
			Hero->HeroFlipbook->SetRelativeLocation(FVector(0.0f, 0.0f, 15.0f));
			Hero->HeroFlipbook->SetRelativeRotation(FRotator(0.0f, -90.0f, -90.0f));
			Hero->HeroFlipbook->SetRelativeScale3D(FVector(1.5f, 1.5f, 1.5f));
			Hero->HeroFlipbook->SetFlipbook(Hero->IdleFlipbook);
			Hero->HeroFlipbook->SetLooping(true);
			Hero->HeroFlipbook->SetVisibility(true);
		}
	}

	bool UpdateHeroBlueprint(const TMap<FString, UPaperFlipbook*>& HeroFlipbooks)
	{
		FAssetRegistryModule& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> Assets;
		AssetRegistry.Get().GetAssetsByPath(FName(TEXT("/Game")), Assets, true);

		int32 UpdatedBlueprintCount = 0;
		for (const FAssetData& AssetData : Assets)
		{
			if (AssetData.AssetClassPath != UBlueprint::StaticClass()->GetClassPathName())
			{
				continue;
			}

			UBlueprint* Blueprint = Cast<UBlueprint>(AssetData.GetAsset());
			if (!Blueprint || !Blueprint->ParentClass || !Blueprint->ParentClass->IsChildOf(ANotebookHero::StaticClass()))
			{
				continue;
			}

			ANotebookHero* Defaults = Blueprint->GeneratedClass
				? Cast<ANotebookHero>(Blueprint->GeneratedClass->GetDefaultObject())
				: nullptr;
			if (!Defaults || !Defaults->HeroFlipbook)
			{
				UE_LOG(LogTemp, Error, TEXT("Hero Blueprint %s has no valid hero flipbook component."), *Blueprint->GetPathName());
				return false;
			}

			ApplyHeroDefaults(Defaults, HeroFlipbooks);

			FKismetEditorUtilities::CompileBlueprint(Blueprint);
			Defaults = Blueprint->GeneratedClass
				? Cast<ANotebookHero>(Blueprint->GeneratedClass->GetDefaultObject())
				: nullptr;
			if (!Defaults || !Defaults->HeroFlipbook)
			{
				UE_LOG(LogTemp, Error, TEXT("Compiling hero Blueprint %s removed its hero component."), *Blueprint->GetPathName());
				return false;
			}

			ApplyHeroDefaults(Defaults, HeroFlipbooks);
			Blueprint->Modify();
			Blueprint->MarkPackageDirty();
			if (!FNotebookStickRig::SaveAssetPackage(Blueprint))
			{
				return false;
			}
			UpdatedBlueprintCount++;
			UE_LOG(LogTemp, Display, TEXT("Updated hero Blueprint defaults: %s"), *Blueprint->GetPathName());
		}

		UE_LOG(LogTemp, Display, TEXT("Updated %d hero Blueprint(s)."), UpdatedBlueprintCount);
		return true;
	}

	bool UpdateLevelGameMode(const TMap<FString, UPaperFlipbook*>& HeroFlipbooks)
	{
		FAssetRegistryModule& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> Assets;
		AssetRegistry.Get().GetAssetsByPath(FName(TEXT("/Game")), Assets, true);

		int32 UpdatedLevelCount = 0;
		for (const FAssetData& AssetData : Assets)
		{
			if (AssetData.AssetClassPath != UWorld::StaticClass()->GetClassPathName()
				|| AssetData.AssetName != FName(TEXT("Level_01_Gate")))
			{
				continue;
			}

			UWorld* LevelWorld = Cast<UWorld>(AssetData.GetAsset());
			if (!LevelWorld)
			{
				UE_LOG(LogTemp, Error, TEXT("Could not load level asset %s."), *AssetData.GetObjectPathString());
				return false;
			}

			AWorldSettings* WorldSettings = LevelWorld->GetWorldSettings();
			if (!WorldSettings)
			{
				UE_LOG(LogTemp, Error, TEXT("Level %s has no WorldSettings."), *LevelWorld->GetPathName());
				return false;
			}

			WorldSettings->Modify();
			WorldSettings->DefaultGameMode = ANotebookGameMode::StaticClass();
			WorldSettings->MarkPackageDirty();

			if (LevelWorld->PersistentLevel)
			{
				TArray<AActor*> ActorsToRemove;
				for (AActor* Actor : LevelWorld->PersistentLevel->Actors)
				{
					if (Actor && (Actor->IsA<ANotebookHero>() || Actor->GetClass()->GetName().Contains(TEXT("BP_NotebookHero"))))
					{
						ActorsToRemove.Add(Actor);
					}
				}

				for (AActor* OldActor : ActorsToRemove)
				{
					UE_LOG(LogTemp, Display, TEXT("Removing stale hero actor from level: %s (%s)"), *OldActor->GetName(), *OldActor->GetClass()->GetName());
					if (LevelWorld->bIsWorldInitialized)
					{
						LevelWorld->EditorDestroyActor(OldActor, false);
					}
					else
					{
						LevelWorld->RemoveActor(OldActor, true);
						OldActor->MarkAsGarbage();
					}
				}

				FActorSpawnParameters SpawnParams;
				SpawnParams.OverrideLevel = LevelWorld->PersistentLevel;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				ANotebookHero* SpawnedHero = LevelWorld->SpawnActor<ANotebookHero>(
					ANotebookHero::StaticClass(),
					FVector(40.0f, 0.0f, 105.0f),
					FRotator::ZeroRotator,
					SpawnParams);
				if (!SpawnedHero)
				{
					UE_LOG(LogTemp, Error, TEXT("Failed to spawn clean ANotebookHero in %s."), *LevelWorld->GetPathName());
					return false;
				}
				ApplyHeroDefaults(SpawnedHero, HeroFlipbooks);
				UE_LOG(LogTemp, Display, TEXT("Spawned pure C++ ANotebookHero at (40, 0, 105) in %s."), *LevelWorld->GetPathName());
			}

			LevelWorld->MarkPackageDirty();
			if (!FNotebookStickRig::SaveAssetPackage(LevelWorld))
			{
				return false;
			}

			UpdatedLevelCount++;
			UE_LOG(LogTemp, Display, TEXT("Updated DefaultGameMode and Hero actor on level: %s"), *LevelWorld->GetPathName());
		}

		if (UpdatedLevelCount == 0)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not find Level_01_Gate in /Game via AssetRegistry."));
			return false;
		}

		return true;
	}
}

UNotebookAssetGenCommandlet::UNotebookAssetGenCommandlet()
{
	IsEditor = true;
	IsClient = false;
	IsServer = false;
	LogToConsole = true;
}

int32 UNotebookAssetGenCommandlet::Main(const FString& Params)
{
	static_cast<void>(Params);

	UMaterialInterface* SpriteMaterial = LoadObject<UMaterialInterface>(
		nullptr,
		TEXT("/Paper2D/MaskedUnlitSpriteMaterial.MaskedUnlitSpriteMaterial"));
	if (!SpriteMaterial)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not load Paper2D MaskedUnlitSpriteMaterial."));
		return 1;
	}

	FAssetRegistryModule& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	AssetRegistry.Get().SearchAllAssets(true);

	FNotebookStickRig::SetLineBoil(true, 0.6f);

	const TArray<FStickAnimationSpec> Specs = {
		FNotebookStickRig::MakeHeroIdleSpec(),
		FNotebookStickRig::MakeHeroRunSpec(),
		FNotebookStickRig::MakeHeroAttack1Spec(),
		FNotebookStickRig::MakeHeroAttack2Spec(),
		FNotebookStickRig::MakeHeroAttack3Spec(),
		FNotebookStickRig::MakeHeroDashSpec(),
		FNotebookStickRig::MakeHeroJumpSpec(),
		FNotebookStickRig::MakeHeroKnockdownSpec(),
		FNotebookStickRig::MakeHeroSkillGiantBladeSpec(),
		FNotebookStickRig::MakeEnemyIdleSpec(),
		FNotebookStickRig::MakeEnemyRunSpec(),
		FNotebookStickRig::MakeEnemyAttackSpec(),
		FNotebookStickRig::MakeEnemyKnockdownSpec()
	};

	TMap<FString, UPaperFlipbook*> HeroFlipbooks;
	for (const FStickAnimationSpec& Spec : Specs)
	{
		FStickBakeResult Result;
		if (!FNotebookStickRig::BakeAnimation(Spec, SpriteMaterial, Result))
		{
			return 1;
		}

		if (Spec.RootAssetPath.Contains(TEXT("/Hero")))
		{
			HeroFlipbooks.Add(Spec.AssetName, Result.Flipbook);
		}
	}

	if (!UpdateHeroBlueprint(HeroFlipbooks))
	{
		return 1;
	}

	UMaterialInterface* TranslucentMaterial = LoadObject<UMaterialInterface>(
		nullptr,
		TEXT("/Paper2D/TranslucentUnlitSpriteMaterial.TranslucentUnlitSpriteMaterial"));
	UMaterialInterface* VFXMaterial = TranslucentMaterial ? TranslucentMaterial : SpriteMaterial;

	FStickBakeResult SlashResult;
	if (!FNotebookStickRig::BakeSlashCrescent(VFXMaterial, SlashResult))
	{
		return 1;
	}

	TArray<FStickBakeResult> GiantBladeVFXResults;
	if (!FNotebookStickRig::BakeGiantBladeVFX(VFXMaterial, GiantBladeVFXResults))
	{
		return 1;
	}

	if (!UpdateLevelGameMode(HeroFlipbooks))
	{
		return 1;
	}

	UE_LOG(LogTemp, Display, TEXT("Baked %d stick-rig animations at 24 FPS and updated Level_01_Gate."), Specs.Num());
	return 0;
}

#endif

#if !WITH_EDITOR
UNotebookAssetGenCommandlet::UNotebookAssetGenCommandlet()
{
}

int32 UNotebookAssetGenCommandlet::Main(const FString& Params)
{
	static_cast<void>(Params);
	return 1;
}
#endif
