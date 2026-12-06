#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR

class UMaterialInterface;
class UPaperFlipbook;
class UPaperSprite;

enum class EStickEaseType : uint8
{
	Linear,
	EaseInOutCubic,
	EaseInQuad,
	EaseOutBack,
	EaseOutExpo
};

/** Forward-kinematics stickman pose. Origin (0, 0) is the feet pivot, +X right, +Y up. */
struct FStickRigPose
{
	FVector2D RootOffset = FVector2D::ZeroVector;
	float TorsoLean = 8.0f;
	float HeadTilt = 0.0f;

	float RightUpperArm = 48.0f;
	float RightForeArm = 40.0f;
	float LeftUpperArm = -22.0f;
	float LeftForeArm = 36.0f;

	float RightThigh = 24.0f;
	float RightShin = -38.0f;
	float LeftThigh = -22.0f;
	float LeftShin = -24.0f;

	/** Angle in degrees relative to the sword hand's forearm. */
	float SwordAngle = 14.0f;
	float SwordLengthScale = 1.0f;
};

struct FStickKeyPose
{
	FStickRigPose Pose;
	int32 TransitionFrames = 1;
	int32 HoldFrames = 1;
	EStickEaseType EaseType = EStickEaseType::EaseInOutCubic;
};

struct FStickRigPalette
{
	FColor BodyColor = FColor(30, 64, 175, 255);   // Hero cobalt blue #1E40AF
	FColor SwordColor = FColor(10, 10, 10, 255);   // Jet black #0A0A0A
};

struct FStickRigProportions
{
	float HeadRadius = 12.0f;
	float NeckLength = 6.0f;
	float TorsoLength = 44.0f;
	float UpperArmLength = 24.0f;
	float ForeArmLength = 22.0f;
	float ThighLength = 30.0f;
	float ShinLength = 30.0f;
	float KatanaLength = 96.0f;
	float LineThickness = 5.0f;
	float StandingHipHeight = 54.0f;
};

struct FStickAnimationSpec
{
	FString AssetName;
	FString RootAssetPath;
	FStickRigPalette Palette;
	TArray<FStickKeyPose> Keys;
	bool bLooping = false;
	float FramesPerSecond = 24.0f;
};

struct FStickBakeResult
{
	UPaperFlipbook* Flipbook = nullptr;
	FString PreviewSheetPath;
	int32 SpriteCount = 0;
	int32 TotalFlipbookFrames = 0;
	int32 CanvasWidth = 256;
	int32 CanvasHeight = 256;
	float DurationSeconds = 0.0f;
};

class FNotebookStickRig
{
public:
	static void SetLineBoil(bool bEnabled, float Amplitude = 0.6f);

	static bool BakeAnimation(
		const FStickAnimationSpec& Spec,
		UMaterialInterface* SpriteMaterial,
		FStickBakeResult& OutResult);

	static bool BakeSlashCrescent(
		UMaterialInterface* SpriteMaterial,
		FStickBakeResult& OutResult);

	static bool BakeGiantBladeVFX(
		UMaterialInterface* SpriteMaterial,
		TArray<FStickBakeResult>& OutResults);

	static bool SaveAssetPackage(UObject* Asset);

	/** Hero animation specs (24 FPS, keyposed with anticipation, strike, follow-through, recovery). */
	static FStickAnimationSpec MakeHeroIdleSpec();
	static FStickAnimationSpec MakeHeroRunSpec();
	static FStickAnimationSpec MakeHeroAttack1Spec();
	static FStickAnimationSpec MakeHeroAttack2Spec();
	static FStickAnimationSpec MakeHeroAttack3Spec();
	static FStickAnimationSpec MakeHeroDashSpec();
	static FStickAnimationSpec MakeHeroJumpSpec();
	static FStickAnimationSpec MakeHeroKnockdownSpec();
	static FStickAnimationSpec MakeHeroSkillGiantBladeSpec();

	/** Enemy animation specs using the same rig with #111111 ink palette. */
	static FStickAnimationSpec MakeEnemyIdleSpec();
	static FStickAnimationSpec MakeEnemyRunSpec();
	static FStickAnimationSpec MakeEnemyAttackSpec();
	static FStickAnimationSpec MakeEnemyKnockdownSpec();
};

#endif
