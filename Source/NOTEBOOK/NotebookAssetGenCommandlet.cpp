#include "NotebookAssetGenCommandlet.h"

#if WITH_EDITOR

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/Level.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureDefines.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NotebookGameMode.h"
#include "NotebookHero.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"
#include "PaperSprite.h"
#include "SpriteEditorOnlyTypes.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/SavePackage.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr int32 FrameSize = 256;

	enum class EGeneratedAnimation : uint8
	{
		Idle,
		Run,
		Attack,
		Dash,
		Knockdown
	};

	struct FAnimationDefinition
	{
		bool bHero;
		const TCHAR* AssetName;
		EGeneratedAnimation Animation;
		int32 FrameCount;
	};

	class FInkFrame
	{
	public:
		FInkFrame()
			: Pixels()
		{
			Pixels.Init(FColor(0, 0, 0, 0), FrameSize * FrameSize);
		}

		void DrawLine(const FVector2D& Start, const FVector2D& End, float Thickness, const FColor& Color)
		{
			const float Radius = Thickness * 0.5f;
			const int32 MinX = FMath::Clamp(FMath::FloorToInt(FMath::Min(Start.X, End.X) - Radius - 1.0f), 0, FrameSize - 1);
			const int32 MaxX = FMath::Clamp(FMath::CeilToInt(FMath::Max(Start.X, End.X) + Radius + 1.0f), 0, FrameSize - 1);
			const int32 MinY = FMath::Clamp(FMath::FloorToInt(FMath::Min(Start.Y, End.Y) - Radius - 1.0f), 0, FrameSize - 1);
			const int32 MaxY = FMath::Clamp(FMath::CeilToInt(FMath::Max(Start.Y, End.Y) + Radius + 1.0f), 0, FrameSize - 1);
			const FVector2D Segment = End - Start;
			const float SegmentLengthSquared = Segment.SizeSquared();

			for (int32 Y = MinY; Y <= MaxY; ++Y)
			{
				for (int32 X = MinX; X <= MaxX; ++X)
				{
					const FVector2D Point(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
					const float Projection = SegmentLengthSquared > SMALL_NUMBER
						? FMath::Clamp(FVector2D::DotProduct(Point - Start, Segment) / SegmentLengthSquared, 0.0f, 1.0f)
						: 0.0f;
					const float Distance = FVector2D::Distance(Point, Start + Segment * Projection);
					const float Coverage = FMath::Clamp(Radius + 0.5f - Distance, 0.0f, 1.0f);
					if (Coverage > 0.0f)
					{
						BlendPixel(X, Y, Color, Coverage);
					}
				}
			}
		}

		void DrawCircle(const FVector2D& Center, float Radius, const FColor& Color, float Thickness = 0.0f)
		{
			const float OuterRadius = Radius + Thickness * 0.5f;
			const float InnerRadius = FMath::Max(0.0f, Radius - Thickness * 0.5f);
			const int32 MinX = FMath::Clamp(FMath::FloorToInt(Center.X - OuterRadius - 1.0f), 0, FrameSize - 1);
			const int32 MaxX = FMath::Clamp(FMath::CeilToInt(Center.X + OuterRadius + 1.0f), 0, FrameSize - 1);
			const int32 MinY = FMath::Clamp(FMath::FloorToInt(Center.Y - OuterRadius - 1.0f), 0, FrameSize - 1);
			const int32 MaxY = FMath::Clamp(FMath::CeilToInt(Center.Y + OuterRadius + 1.0f), 0, FrameSize - 1);

			for (int32 Y = MinY; Y <= MaxY; ++Y)
			{
				for (int32 X = MinX; X <= MaxX; ++X)
				{
					const FVector2D Point(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
					const float Distance = FVector2D::Distance(Point, Center);
					const float Coverage = Thickness > 0.0f
						? FMath::Clamp(OuterRadius + 0.5f - Distance, 0.0f, 1.0f)
							* FMath::Clamp(Distance - InnerRadius + 0.5f, 0.0f, 1.0f)
						: FMath::Clamp(Radius + 0.5f - Distance, 0.0f, 1.0f);
					if (Coverage > 0.0f)
					{
						BlendPixel(X, Y, Color, Coverage);
					}
				}
			}
		}

		void DrawArc(const FVector2D& Center, float Radius, float StartDegrees, float EndDegrees, float Thickness, const FColor& Color)
		{
			const int32 SegmentCount = 28;
			FVector2D Previous = Center + FVector2D(
				FMath::Cos(FMath::DegreesToRadians(StartDegrees)),
				FMath::Sin(FMath::DegreesToRadians(StartDegrees))) * Radius;

			for (int32 SegmentIndex = 1; SegmentIndex <= SegmentCount; ++SegmentIndex)
			{
				const float Alpha = static_cast<float>(SegmentIndex) / SegmentCount;
				const float Angle = FMath::DegreesToRadians(FMath::Lerp(StartDegrees, EndDegrees, Alpha));
				const FVector2D Current = Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
				DrawLine(Previous, Current, Thickness, Color);
				Previous = Current;
			}
		}

		const TArray<FColor>& GetPixels() const
		{
			return Pixels;
		}

	private:
		void BlendPixel(int32 X, int32 Y, const FColor& Color, float Coverage)
		{
			const float SrcA = FMath::Clamp(Coverage * (static_cast<float>(Color.A) / 255.0f), 0.0f, 1.0f);
			if (SrcA <= 0.0f)
			{
				return;
			}

			FColor& Dst = Pixels[Y * FrameSize + X];
			const float DstA = static_cast<float>(Dst.A) / 255.0f;
			const float OutA = SrcA + DstA * (1.0f - SrcA);
			if (OutA <= KINDA_SMALL_NUMBER)
			{
				Dst = FColor(0, 0, 0, 0);
				return;
			}

			const float InvOutA = 1.0f / OutA;
			const float OutR = (static_cast<float>(Color.R) * SrcA + static_cast<float>(Dst.R) * DstA * (1.0f - SrcA)) * InvOutA;
			const float OutG = (static_cast<float>(Color.G) * SrcA + static_cast<float>(Dst.G) * DstA * (1.0f - SrcA)) * InvOutA;
			const float OutB = (static_cast<float>(Color.B) * SrcA + static_cast<float>(Dst.B) * DstA * (1.0f - SrcA)) * InvOutA;

			Dst.R = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(OutR), 0, 255));
			Dst.G = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(OutG), 0, 255));
			Dst.B = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(OutB), 0, 255));
			Dst.A = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(OutA * 255.0f), 0, 255));
		}

		TArray<FColor> Pixels;
	};

	void DrawKatana(FInkFrame& Frame, const FVector2D& Hand, float AngleDegrees, float BladeLength, const FColor& KatanaColor)
	{
		const float Rad = FMath::DegreesToRadians(AngleDegrees);
		const FVector2D Dir(FMath::Cos(Rad), FMath::Sin(Rad));
		const FVector2D Perp(-Dir.Y, Dir.X);

		const FVector2D Pommel = Hand - Dir * 11.0f;
		const FVector2D Guard = Hand + Dir * 6.0f;
		const FVector2D MidBlade = Guard + Dir * (BladeLength * 0.55f) - Perp * 1.5f;
		const FVector2D Tip = Guard + Dir * BladeLength - Perp * 3.0f;

		Frame.DrawLine(Pommel, Guard, 4.5f, KatanaColor);
		Frame.DrawLine(Guard - Perp * 6.5f, Guard + Perp * 6.5f, 3.5f, KatanaColor);
		Frame.DrawLine(Guard, MidBlade, 4.2f, KatanaColor);
		Frame.DrawLine(MidBlade, Tip, 3.4f, KatanaColor);
	}

	void DrawStickman(FInkFrame& Frame, bool bHero, EGeneratedAnimation Animation, int32 FrameIndex, int32 FrameCount)
	{
		const FColor BodyInk = bHero ? FColor(30, 64, 175, 255) : FColor(17, 17, 17, 255); // #1E40AF / #111111
		const FColor KatanaInk = bHero ? FColor(10, 10, 10, 255) : FColor(17, 17, 17, 255); // #0A0A0A / #111111
		const FColor SlashLightBlue = FColor(165, 216, 255, 230);
		const FColor SlashWhite = FColor(245, 250, 255, 255);

		constexpr float Stroke = 5.0f;
		constexpr float HeadRadius = 11.0f;

		const float NormT = static_cast<float>(FrameIndex) / static_cast<float>(FMath::Max(FrameCount, 1));
		const float Phase = 2.0f * PI * NormT;
		const float Swing = FMath::Sin(Phase);

		if (Animation == EGeneratedAnimation::Knockdown)
		{
			// Smooth fall across frames 0..3, then rest flat on the ruled paper for frames 4..7
			const float FallAlpha = FMath::Clamp(static_cast<float>(FrameIndex) / 3.0f, 0.0f, 1.0f);
			const float SmoothFall = FallAlpha * FallAlpha * (3.0f - 2.0f * FallAlpha);

			const FVector2D Head = FMath::Lerp(FVector2D(120.0f, 82.0f), FVector2D(72.0f, 198.0f), SmoothFall);
			const FVector2D Shoulder = FMath::Lerp(FVector2D(124.0f, 100.0f), FVector2D(92.0f, 199.0f), SmoothFall);
			const FVector2D Hip = FMath::Lerp(FVector2D(130.0f, 148.0f), FVector2D(142.0f, 200.0f), SmoothFall);

			const FVector2D FrontKnee = FMath::Lerp(FVector2D(144.0f, 175.0f), FVector2D(168.0f, 189.0f), SmoothFall);
			const FVector2D FrontFoot = FMath::Lerp(FVector2D(150.0f, 204.0f), FVector2D(192.0f, 204.0f), SmoothFall);
			const FVector2D BackKnee = FMath::Lerp(FVector2D(118.0f, 178.0f), FVector2D(170.0f, 204.0f), SmoothFall);
			const FVector2D BackFoot = FMath::Lerp(FVector2D(110.0f, 204.0f), FVector2D(200.0f, 206.0f), SmoothFall);

			const FVector2D BackArm = FMath::Lerp(FVector2D(102.0f, 118.0f), FVector2D(116.0f, 214.0f), SmoothFall);
			const FVector2D FrontArm = FMath::Lerp(FVector2D(148.0f, 110.0f), FVector2D(126.0f, 188.0f), SmoothFall);

			Frame.DrawCircle(Head, HeadRadius, BodyInk);
			Frame.DrawLine(Head, Hip, Stroke, BodyInk);
			Frame.DrawLine(Shoulder, BackArm, Stroke, BodyInk);
			Frame.DrawLine(Shoulder, FrontArm, Stroke, BodyInk);
			Frame.DrawLine(Hip, BackKnee, Stroke, BodyInk);
			Frame.DrawLine(BackKnee, BackFoot, Stroke, BodyInk);
			Frame.DrawLine(Hip, FrontKnee, Stroke, BodyInk);
			Frame.DrawLine(FrontKnee, FrontFoot, Stroke, BodyInk);

			const float KatanaAngle = FMath::Lerp(-35.0f, 6.0f, SmoothFall);
			const FVector2D KatanaPos = FMath::Lerp(FrontArm, FVector2D(148.0f, 214.0f), SmoothFall);
			DrawKatana(Frame, KatanaPos, KatanaAngle, 56.0f, KatanaInk);
			return;
		}

		// Standing / combat proportions matching video stickmen
		float Lean = 7.0f;
		float DropY = 0.0f;
		float CenterX = 122.0f;
		if (Animation == EGeneratedAnimation::Idle)
		{
			Lean = 6.0f + Swing * 1.2f;
			DropY = Swing * 2.0f;
		}
		else if (Animation == EGeneratedAnimation::Run)
		{
			Lean = 14.0f;
			DropY = FMath::Abs(Swing) * 4.0f;
		}
		else if (Animation == EGeneratedAnimation::Dash)
		{
			Lean = 26.0f;
			DropY = 10.0f;
			CenterX = 132.0f;
		}
		else if (Animation == EGeneratedAnimation::Attack)
		{
			const float AttackCurve = (FrameIndex <= 1) ? -0.3f
				: (FrameIndex <= 3) ? 1.0f
				: FMath::Lerp(1.0f, 0.2f, static_cast<float>(FrameIndex - 3) / 4.0f);
			Lean = 8.0f + AttackCurve * 12.0f;
			DropY = (FrameIndex == 2 || FrameIndex == 3) ? 6.0f : 2.0f;
		}

		const FVector2D Head(CenterX + Lean * 0.45f, 70.0f + DropY);
		const FVector2D Neck(CenterX + Lean * 0.4f, 82.0f + DropY);
		const FVector2D Shoulder(CenterX + Lean * 0.42f, 92.0f + DropY);
		const FVector2D Hip(CenterX - Lean * 0.25f, 144.0f + DropY);

		FVector2D BackElbow, BackHand;
		FVector2D FrontElbow, FrontHand;
		FVector2D BackKnee, BackFoot;
		FVector2D FrontKnee, FrontFoot;
		float KatanaAngle = -28.0f;

		if (Animation == EGeneratedAnimation::Run)
		{
			const float Stride = Swing;
			BackKnee = Hip + FVector2D(-10.0f - Stride * 18.0f, 26.0f - FMath::Max(0.0f, -Stride) * 8.0f);
			BackFoot = BackKnee + FVector2D(-12.0f - Stride * 14.0f, 26.0f);
			FrontKnee = Hip + FVector2D(12.0f + Stride * 18.0f, 25.0f - FMath::Max(0.0f, Stride) * 8.0f);
			FrontFoot = FrontKnee + FVector2D(8.0f + Stride * 14.0f, 27.0f);

			BackElbow = Shoulder + FVector2D(-16.0f + Stride * 10.0f, 14.0f);
			BackHand = BackElbow + FVector2D(-10.0f + Stride * 12.0f, 12.0f);
			FrontElbow = Shoulder + FVector2D(18.0f - Stride * 6.0f, 12.0f);
			FrontHand = FrontElbow + FVector2D(14.0f, 2.0f);
			KatanaAngle = -22.0f + Swing * 6.0f;
		}
		else if (Animation == EGeneratedAnimation::Dash)
		{
			BackKnee = Hip + FVector2D(-20.0f, 22.0f);
			BackFoot = BackKnee + FVector2D(-22.0f, 18.0f);
			FrontKnee = Hip + FVector2D(24.0f, 20.0f);
			FrontFoot = FrontKnee + FVector2D(8.0f, 26.0f);

			FrontElbow = Shoulder + FVector2D(20.0f, 6.0f);
			FrontHand = FrontElbow + FVector2D(16.0f, -4.0f);
			BackElbow = Shoulder + FVector2D(-18.0f, 10.0f);
			BackHand = BackElbow + FVector2D(-16.0f, 6.0f);
			KatanaAngle = -168.0f; // Swept back during high-speed burst
		}
		else if (Animation == EGeneratedAnimation::Attack)
		{
			// Bent-knee forward combat lunge
			BackKnee = Hip + FVector2D(-14.0f, 27.0f);
			BackFoot = BackKnee + FVector2D(-14.0f, 26.0f);
			FrontKnee = Hip + FVector2D(20.0f, 23.0f);
			FrontFoot = FrontKnee + FVector2D(6.0f, 28.0f);

			BackElbow = Shoulder + FVector2D(-14.0f, 16.0f);
			BackHand = BackElbow + FVector2D(-8.0f, 12.0f);

			// 8-frame katana swing arc
			static const float SwingAngles[8] = { -115.0f, -95.0f, -15.0f, 28.0f, 44.0f, 36.0f, 12.0f, -16.0f };
			static const FVector2D HandOffsets[8] = {
				FVector2D(12.0f, -14.0f),
				FVector2D(18.0f, -12.0f),
				FVector2D(34.0f, -2.0f),
				FVector2D(36.0f, 10.0f),
				FVector2D(32.0f, 16.0f),
				FVector2D(28.0f, 14.0f),
				FVector2D(26.0f, 8.0f),
				FVector2D(24.0f, 4.0f)
			};
			const int32 ClampedIdx = FMath::Clamp(FrameIndex, 0, 7);
			KatanaAngle = SwingAngles[ClampedIdx];
			FrontHand = Shoulder + HandOffsets[ClampedIdx];
			FrontElbow = FMath::Lerp(Shoulder, FrontHand, 0.52f) + FVector2D(0.0f, 6.0f);
		}
		else // Idle bent-knee sword stance
		{
			BackKnee = Hip + FVector2D(-11.0f, 27.0f);
			BackFoot = BackKnee + FVector2D(-9.0f, 27.0f);
			FrontKnee = Hip + FVector2D(14.0f, 25.0f);
			FrontFoot = FrontKnee + FVector2D(6.0f, 29.0f);

			BackElbow = Shoulder + FVector2D(-14.0f, 15.0f + Swing * 1.5f);
			BackHand = BackElbow + FVector2D(-6.0f, 12.0f);
			FrontElbow = Shoulder + FVector2D(15.0f, 12.0f - Swing * 1.0f);
			FrontHand = FrontElbow + FVector2D(13.0f, -4.0f);
			KatanaAngle = -26.0f + Swing * 2.5f;
		}

		// Head & torso
		Frame.DrawCircle(Head, HeadRadius, BodyInk);
		Frame.DrawLine(Neck, Hip, Stroke, BodyInk);

		// Bent-knee legs
		Frame.DrawLine(Hip, BackKnee, Stroke, BodyInk);
		Frame.DrawLine(BackKnee, BackFoot, Stroke, BodyInk);
		Frame.DrawLine(Hip, FrontKnee, Stroke, BodyInk);
		Frame.DrawLine(FrontKnee, FrontFoot, Stroke, BodyInk);

		// Arms
		Frame.DrawLine(Shoulder, BackElbow, Stroke, BodyInk);
		Frame.DrawLine(BackElbow, BackHand, Stroke, BodyInk);
		Frame.DrawLine(Shoulder, FrontElbow, Stroke, BodyInk);
		Frame.DrawLine(FrontElbow, FrontHand, Stroke, BodyInk);

		// Distinct jet-black katana held forward/angled
		DrawKatana(Frame, FrontHand, KatanaAngle, 62.0f, KatanaInk);

		// Clean white/light-blue motion slash arc ONLY on Hero Attack frames 2-3
		if (bHero && Animation == EGeneratedAnimation::Attack && (FrameIndex == 2 || FrameIndex == 3))
		{
			const FVector2D SlashOrigin = Shoulder + FVector2D(10.0f, 14.0f);
			const float StartDeg = (FrameIndex == 2) ? -88.0f : -58.0f;
			const float EndDeg = (FrameIndex == 2) ? 18.0f : 48.0f;
			Frame.DrawArc(SlashOrigin, 76.0f, StartDeg, EndDeg, 8.5f, SlashLightBlue);
			Frame.DrawArc(SlashOrigin, 78.0f, StartDeg + 10.0f, EndDeg - 6.0f, 4.0f, SlashWhite);
		}
	}

	FString GetRootPath(bool bHero)
	{
		return bHero
			? TEXT("/Game/Art/Characters/Hero")
			: TEXT("/Game/Art/Characters/Enemy");
	}

	template <typename TAsset>
	TAsset* FindOrCreateAsset(const FString& PackageName, const FString& AssetName, bool& bOutCreated)
	{
		bOutCreated = false;
		UPackage* Package = FindPackage(nullptr, *PackageName);
		if (!Package)
		{
			const FString PackageFilename = FPackageName::LongPackageNameToFilename(
				PackageName,
				FPackageName::GetAssetPackageExtension());
			if (IFileManager::Get().FileExists(*PackageFilename))
			{
				Package = LoadPackage(nullptr, *PackageName, LOAD_None);
			}
		}

		if (!Package)
		{
			Package = CreatePackage(*PackageName);
		}
		if (!Package)
		{
			return nullptr;
		}

		if (UObject* ExistingObject = FindObject<UObject>(Package, *AssetName))
		{
			return Cast<TAsset>(ExistingObject);
		}

		TAsset* Asset = NewObject<TAsset>(Package, *AssetName, RF_Public | RF_Standalone);
		bOutCreated = Asset != nullptr;
		return Asset;
	}

	bool SaveAsset(UObject* Asset)
	{
		if (!Asset)
		{
			return false;
		}

		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString Extension = Asset->IsA<UWorld>()
			? FPackageName::GetMapPackageExtension()
			: FPackageName::GetAssetPackageExtension();
		const FString PackageFilename = FPackageName::LongPackageNameToFilename(
			Package->GetName(),
			Extension);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(PackageFilename), true);

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_None;
		const bool bSaved = UPackage::SavePackage(
			Package,
			Asset,
			*PackageFilename,
			SaveArgs);
		if (!bSaved)
		{
			UE_LOG(LogTemp, Error, TEXT("Failed to save generated asset %s"), *Asset->GetPathName());
			return false;
		}

		return true;
	}

	bool CreateFrameTexture(
		const FString& PackageName,
		const FString& AssetName,
		const TArray<FColor>& Pixels,
		UTexture2D*& OutTexture)
	{
		bool bCreated = false;
		OutTexture = FindOrCreateAsset<UTexture2D>(PackageName, AssetName, bCreated);
		if (!OutTexture)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not create texture asset %s"), *PackageName);
			return false;
		}

		OutTexture->Source.Init(
			FrameSize,
			FrameSize,
			1,
			1,
			TSF_BGRA8,
			reinterpret_cast<const uint8*>(Pixels.GetData()));
		OutTexture->LODGroup = TEXTUREGROUP_Pixels2D;
		OutTexture->CompressionSettings = TC_Default;
		OutTexture->CompressionNone = true;
		OutTexture->SRGB = true;
		OutTexture->Filter = TF_Bilinear;
		OutTexture->PostEditChange();
		OutTexture->UpdateResource();
		if (OutTexture->Source.GetFormat() != TSF_BGRA8)
		{
			UE_LOG(LogTemp, Error, TEXT("Generated texture %s does not have BGRA8 source pixels."), *OutTexture->GetPathName());
			return false;
		}

		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(OutTexture);
		}
		return SaveAsset(OutTexture);
	}

	bool CreateFrameSprite(
		const FString& PackageName,
		const FString& AssetName,
		UTexture2D* Texture,
		UMaterialInterface* DefaultMaterial,
		UPaperSprite*& OutSprite)
	{
		bool bCreated = false;
		OutSprite = FindOrCreateAsset<UPaperSprite>(PackageName, AssetName, bCreated);
		if (!OutSprite || !Texture)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not create sprite asset %s"), *PackageName);
			return false;
		}

		FSpriteAssetInitParameters InitParameters;
		InitParameters.SetTextureAndFill(Texture);
		InitParameters.Offset = FIntPoint::ZeroValue;
		InitParameters.Dimension = FIntPoint(FrameSize, FrameSize);
		InitParameters.SetPixelsPerUnrealUnit(1.0f);
		InitParameters.DefaultMaterialOverride = DefaultMaterial;
		OutSprite->InitializeSprite(InitParameters);
		OutSprite->SetPivotMode(ESpritePivotMode::Center_Center, FVector2D::ZeroVector);
		OutSprite->PostEditChange();
		OutSprite->RebuildRenderData();
		if (!OutSprite->GetSourceUV().IsNearlyZero()
			|| !OutSprite->GetSourceSize().Equals(FVector2D(FrameSize, FrameSize))
			|| !FMath::IsNearlyEqual(OutSprite->GetPixelsPerUnrealUnit(), 1.0f))
		{
			UE_LOG(LogTemp, Error, TEXT("Generated sprite %s has invalid source dimensions."), *OutSprite->GetPathName());
			return false;
		}

		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(OutSprite);
		}
		return SaveAsset(OutSprite);
	}

	bool CreateFlipbook(
		const FAnimationDefinition& Definition,
		UMaterialInterface* DefaultMaterial,
		UPaperFlipbook*& OutFlipbook)
	{
		TArray<UPaperSprite*> Sprites;
		Sprites.Reserve(Definition.FrameCount);
		const FString RootPath = GetRootPath(Definition.bHero);

		for (int32 FrameIndex = 0; FrameIndex < Definition.FrameCount; ++FrameIndex)
		{
			FInkFrame Frame;
			DrawStickman(Frame, Definition.bHero, Definition.Animation, FrameIndex, Definition.FrameCount);

			const FString FrameName = FString::Printf(TEXT("%s_Frame_%02d"), Definition.AssetName, FrameIndex);
			const FString TextureName = FString::Printf(TEXT("TX_%s"), *FrameName);
			const FString SpriteName = FString::Printf(TEXT("SP_%s"), *FrameName);
			const FString TexturePackage = FPaths::Combine(
				FPaths::Combine(RootPath, TEXT("Generated/Frames")),
				TextureName);
			const FString SpritePackage = FPaths::Combine(
				FPaths::Combine(RootPath, TEXT("Generated/Sprites")),
				SpriteName);

			UTexture2D* Texture = nullptr;
			if (!CreateFrameTexture(TexturePackage, TextureName, Frame.GetPixels(), Texture))
			{
				return false;
			}

			UPaperSprite* Sprite = nullptr;
			if (!CreateFrameSprite(SpritePackage, SpriteName, Texture, DefaultMaterial, Sprite))
			{
				return false;
			}
			Sprites.Add(Sprite);
		}

		const FString FlipbookName = Definition.AssetName;
		const FString FlipbookPackage = FPaths::Combine(RootPath, FlipbookName);
		bool bCreated = false;
		OutFlipbook = FindOrCreateAsset<UPaperFlipbook>(FlipbookPackage, FlipbookName, bCreated);
		if (!OutFlipbook)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not create flipbook asset %s"), *FlipbookPackage);
			return false;
		}

		{
			FScopedFlipbookMutator Mutator(OutFlipbook);
			Mutator.FramesPerSecond = 24.0f;
			Mutator.KeyFrames.Reset();
			for (UPaperSprite* Sprite : Sprites)
			{
				FPaperFlipbookKeyFrame KeyFrame;
				KeyFrame.Sprite = Sprite;
				KeyFrame.FrameRun = 1;
				Mutator.KeyFrames.Add(KeyFrame);
			}
		}

		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(OutFlipbook);
		}
		return SaveAsset(OutFlipbook);
	}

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
		Hero->DashFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Dash"));
		Hero->KnockdownFlipbook = HeroFlipbooks.FindRef(TEXT("FB_Hero_Knockdown"));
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
			if (!SaveAsset(Blueprint))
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
			if (!SaveAsset(LevelWorld))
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

	const FAnimationDefinition Definitions[] =
	{
		{ true, TEXT("FB_Hero_Idle"), EGeneratedAnimation::Idle, 8 },
		{ true, TEXT("FB_Hero_Run"), EGeneratedAnimation::Run, 8 },
		{ true, TEXT("FB_Hero_Attack"), EGeneratedAnimation::Attack, 8 },
		{ true, TEXT("FB_Hero_Dash"), EGeneratedAnimation::Dash, 8 },
		{ true, TEXT("FB_Hero_Knockdown"), EGeneratedAnimation::Knockdown, 8 },
		{ false, TEXT("FB_Enemy_Idle"), EGeneratedAnimation::Idle, 8 },
		{ false, TEXT("FB_Enemy_Run"), EGeneratedAnimation::Run, 8 },
		{ false, TEXT("FB_Enemy_Attack"), EGeneratedAnimation::Attack, 8 },
		{ false, TEXT("FB_Enemy_Knockdown"), EGeneratedAnimation::Knockdown, 8 }
	};

	TMap<FString, UPaperFlipbook*> HeroFlipbooks;
	for (const FAnimationDefinition& Definition : Definitions)
	{
		UPaperFlipbook* Flipbook = nullptr;
		if (!CreateFlipbook(Definition, SpriteMaterial, Flipbook))
		{
			return 1;
		}

		if (Definition.bHero)
		{
			HeroFlipbooks.Add(Definition.AssetName, Flipbook);
		}
	}

	if (!UpdateHeroBlueprint(HeroFlipbooks))
	{
		return 1;
	}

	if (!UpdateLevelGameMode(HeroFlipbooks))
	{
		return 1;
	}

	UE_LOG(LogTemp, Display, TEXT("Generated all 8-frame 24 FPS hero and enemy Paper2D animations and updated Level_01_Gate."));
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
