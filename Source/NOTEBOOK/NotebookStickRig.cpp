#include "NotebookStickRig.h"

#if WITH_EDITOR

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureDefines.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PaperFlipbook.h"
#include "PaperSprite.h"
#include "SpriteEditorOnlyTypes.h"
#include "UObject/SavePackage.h"

namespace
{
	bool GEnableLineBoil = true;
	float GLineBoilAmplitude = 0.6f;

	constexpr int32 BaseCanvasWidth = 256;
	constexpr int32 BaseCanvasHeight = 256;
	constexpr float BaseFeetPivotY = 210.0f;
	constexpr int32 SafeMarginPixels = 8;

	struct FRasterBounds
	{
		int32 MinX = MAX_int32;
		int32 MaxX = MIN_int32;
		int32 MinY = MAX_int32;
		int32 MaxY = MIN_int32;

		void IncludePixel(int32 X, int32 Y)
		{
			MinX = FMath::Min(MinX, X);
			MaxX = FMath::Max(MaxX, X);
			MinY = FMath::Min(MinY, Y);
			MaxY = FMath::Max(MaxY, Y);
		}

		bool IsValid() const
		{
			return MinX <= MaxX && MinY <= MaxY;
		}
	};

	float CoverageInside(float Distance, float Radius)
	{
		const float T = FMath::Clamp(Radius + 0.5f - Distance, 0.0f, 1.0f);
		return T * T * (3.0f - 2.0f * T);
	}

	float EvaluateEase(EStickEaseType EaseType, float T)
	{
		T = FMath::Clamp(T, 0.0f, 1.0f);
		switch (EaseType)
		{
		case EStickEaseType::Linear:
			return T;
		case EStickEaseType::EaseInOutCubic:
			return (T < 0.5f)
				? (4.0f * T * T * T)
				: (1.0f - FMath::Pow(-2.0f * T + 2.0f, 3.0f) * 0.5f);
		case EStickEaseType::EaseInQuad:
			return T * T;
		case EStickEaseType::EaseOutBack:
		{
			constexpr float C1 = 1.70158f;
			constexpr float C3 = C1 + 1.0f;
			return 1.0f + C3 * FMath::Pow(T - 1.0f, 3.0f) + C1 * FMath::Pow(T - 1.0f, 2.0f);
		}
		case EStickEaseType::EaseOutExpo:
			return (T >= 1.0f) ? 1.0f : (1.0f - FMath::Pow(2.0f, -10.0f * T));
		default:
			return T;
		}
	}

	float LerpAngleShortest(float A, float B, float Alpha)
	{
		return A + FMath::UnwindDegrees(B - A) * Alpha;
	}

	FStickRigPose LerpPose(const FStickRigPose& A, const FStickRigPose& B, float Alpha)
	{
		FStickRigPose Out;
		Out.RootOffset = FMath::Lerp(A.RootOffset, B.RootOffset, Alpha);
		Out.TorsoLean = LerpAngleShortest(A.TorsoLean, B.TorsoLean, Alpha);
		Out.HeadTilt = LerpAngleShortest(A.HeadTilt, B.HeadTilt, Alpha);
		Out.RightUpperArm = LerpAngleShortest(A.RightUpperArm, B.RightUpperArm, Alpha);
		Out.RightForeArm = LerpAngleShortest(A.RightForeArm, B.RightForeArm, Alpha);
		Out.LeftUpperArm = LerpAngleShortest(A.LeftUpperArm, B.LeftUpperArm, Alpha);
		Out.LeftForeArm = LerpAngleShortest(A.LeftForeArm, B.LeftForeArm, Alpha);
		Out.RightThigh = LerpAngleShortest(A.RightThigh, B.RightThigh, Alpha);
		Out.RightShin = LerpAngleShortest(A.RightShin, B.RightShin, Alpha);
		Out.LeftThigh = LerpAngleShortest(A.LeftThigh, B.LeftThigh, Alpha);
		Out.LeftShin = LerpAngleShortest(A.LeftShin, B.LeftShin, Alpha);
		Out.SwordAngle = LerpAngleShortest(A.SwordAngle, B.SwordAngle, Alpha);
		Out.SwordLengthScale = FMath::Lerp(A.SwordLengthScale, B.SwordLengthScale, Alpha);
		return Out;
	}

	FVector2D DirFromDegrees(float AngleDegrees)
	{
		const float Rad = FMath::DegreesToRadians(AngleDegrees);
		return FVector2D(FMath::Cos(Rad), FMath::Sin(Rad));
	}

	FVector2D DeterministicBoilJitter(int32 FrameIndex, int32 JointIndex)
	{
		if (!GEnableLineBoil || GLineBoilAmplitude <= KINDA_SMALL_NUMBER)
		{
			return FVector2D::ZeroVector;
		}

		// Changes every 2 frames (12 Hz at 24 FPS)
		const uint32 BoilStep = static_cast<uint32>(FrameIndex / 2);
		uint32 H1 = BoilStep * 747796405u + static_cast<uint32>(JointIndex) * 2891336453u + 17u;
		H1 ^= H1 >> 16;
		H1 *= 2246822519u;
		H1 ^= H1 >> 13;

		uint32 H2 = BoilStep * 3266489917u + static_cast<uint32>(JointIndex) * 668265263u + 53u;
		H2 ^= H2 >> 16;
		H2 *= 2246822519u;
		H2 ^= H2 >> 13;

		const float Jx = (static_cast<float>(H1 & 0xFFFFu) / 32767.5f - 1.0f) * GLineBoilAmplitude;
		const float Jy = (static_cast<float>(H2 & 0xFFFFu) / 32767.5f - 1.0f) * GLineBoilAmplitude;
		return FVector2D(Jx, Jy);
	}

	class FStickCanvas
	{
	public:
		FStickCanvas(int32 InWidth, int32 InHeight, FVector2D InFeetPivot)
			: Width(InWidth)
			, Height(InHeight)
			, FeetPivot(InFeetPivot)
		{
			Pixels.Init(FColor(0, 0, 0, 0), Width * Height);
		}

		FVector2D PoseToPixel(const FVector2D& PosePt) const
		{
			return FVector2D(FeetPivot.X + PosePt.X, FeetPivot.Y - PosePt.Y);
		}

		void DrawCapsule(const FVector2D& PoseStart, const FVector2D& PoseEnd, float StartThickness, float EndThickness, const FColor& Color)
		{
			const FVector2D Start = PoseToPixel(PoseStart);
			const FVector2D End = PoseToPixel(PoseEnd);
			const float MaxRadius = FMath::Max(StartThickness, EndThickness) * 0.5f;

			const int32 RawMinX = FMath::FloorToInt(FMath::Min(Start.X, End.X) - MaxRadius - 2.0f);
			const int32 RawMaxX = FMath::CeilToInt(FMath::Max(Start.X, End.X) + MaxRadius + 2.0f);
			const int32 RawMinY = FMath::FloorToInt(FMath::Min(Start.Y, End.Y) - MaxRadius - 2.0f);
			const int32 RawMaxY = FMath::CeilToInt(FMath::Max(Start.Y, End.Y) + MaxRadius + 2.0f);

			const int32 MinX = FMath::Clamp(RawMinX, 0, Width - 1);
			const int32 MaxX = FMath::Clamp(RawMaxX, 0, Width - 1);
			const int32 MinY = FMath::Clamp(RawMinY, 0, Height - 1);
			const int32 MaxY = FMath::Clamp(RawMaxY, 0, Height - 1);

			const FVector2D Segment = End - Start;
			const float SegmentLenSq = Segment.SizeSquared();

			for (int32 Y = MinY; Y <= MaxY; ++Y)
			{
				for (int32 X = MinX; X <= MaxX; ++X)
				{
					const FVector2D Pt(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
					const float T = SegmentLenSq > SMALL_NUMBER
						? FMath::Clamp(FVector2D::DotProduct(Pt - Start, Segment) / SegmentLenSq, 0.0f, 1.0f)
						: 0.0f;
					const float Radius = FMath::Lerp(StartThickness, EndThickness, T) * 0.5f;
					const float Distance = FVector2D::Distance(Pt, Start + Segment * T);
					const float Coverage = CoverageInside(Distance, Radius);
					if (Coverage >= 0.5f)
					{
						PlotInkPixel(X, Y, Color);
					}
				}
			}

			// Track virtual bounds even if clipped so auto-enlarge catches edge touches accurately
			Bounds.IncludePixel(RawMinX, RawMinY);
			Bounds.IncludePixel(RawMaxX, RawMaxY);
		}

		void DrawCircleOutline(const FVector2D& PoseCenter, float Radius, float Thickness, const FColor& Color)
		{
			const FVector2D Center = PoseToPixel(PoseCenter);
			const float OuterRadius = Radius + Thickness * 0.5f;
			const float InnerRadius = FMath::Max(0.0f, Radius - Thickness * 0.5f);

			const int32 RawMinX = FMath::FloorToInt(Center.X - OuterRadius - 2.0f);
			const int32 RawMaxX = FMath::CeilToInt(Center.X + OuterRadius + 2.0f);
			const int32 RawMinY = FMath::FloorToInt(Center.Y - OuterRadius - 2.0f);
			const int32 RawMaxY = FMath::CeilToInt(Center.Y + OuterRadius + 2.0f);

			const int32 MinX = FMath::Clamp(RawMinX, 0, Width - 1);
			const int32 MaxX = FMath::Clamp(RawMaxX, 0, Width - 1);
			const int32 MinY = FMath::Clamp(RawMinY, 0, Height - 1);
			const int32 MaxY = FMath::Clamp(RawMaxY, 0, Height - 1);

			for (int32 Y = MinY; Y <= MaxY; ++Y)
			{
				for (int32 X = MinX; X <= MaxX; ++X)
				{
					const FVector2D Pt(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
					const float Dist = FVector2D::Distance(Pt, Center);
					const float OuterCov = CoverageInside(Dist, OuterRadius);
					const float InnerCov = 1.0f - CoverageInside(Dist, InnerRadius);
					const float Coverage = OuterCov * InnerCov;
					if (Coverage >= 0.5f)
					{
						PlotInkPixel(X, Y, Color);
					}
				}
			}

			Bounds.IncludePixel(RawMinX, RawMinY);
			Bounds.IncludePixel(RawMaxX, RawMaxY);
		}

		void PlotInkPixel(int32 X, int32 Y, const FColor& Color)
		{
			FColor& Dst = Pixels[Y * Width + X];
			Dst.R = Color.R;
			Dst.G = Color.G;
			Dst.B = Color.B;
			Dst.A = 255;
		}

		int32 Width;
		int32 Height;
		FVector2D FeetPivot;
		TArray<FColor> Pixels;
		FRasterBounds Bounds;
	};

	void RenderPoseToCanvas(
		FStickCanvas& Canvas,
		const FStickRigPose& Pose,
		const FStickRigPalette& Palette,
		const FStickRigProportions& Props,
		int32 FrameIndex)
	{
		const FVector2D Hip = FVector2D(Pose.RootOffset.X, Props.StandingHipHeight + Pose.RootOffset.Y) + DeterministicBoilJitter(FrameIndex, 0);
		const float TorsoAngle = 90.0f - Pose.TorsoLean;
		const FVector2D TorsoDir = DirFromDegrees(TorsoAngle);

		const FVector2D Shoulder = Hip + TorsoDir * Props.TorsoLength + DeterministicBoilJitter(FrameIndex, 1);
		const FVector2D NeckTop = Shoulder + DirFromDegrees(TorsoAngle - Pose.HeadTilt * 0.5f) * Props.NeckLength;
		const FVector2D HeadCenter = NeckTop + DirFromDegrees(TorsoAngle - Pose.HeadTilt) * Props.HeadRadius + DeterministicBoilJitter(FrameIndex, 2);

		const float BaseDownAngle = TorsoAngle - 180.0f;

		// Right leg
		const float RThighWorld = BaseDownAngle + Pose.RightThigh;
		const FVector2D RKnee = Hip + DirFromDegrees(RThighWorld) * Props.ThighLength + DeterministicBoilJitter(FrameIndex, 3);
		const FVector2D RFoot = RKnee + DirFromDegrees(RThighWorld + Pose.RightShin) * Props.ShinLength + DeterministicBoilJitter(FrameIndex, 4);

		// Left leg
		const float LThighWorld = BaseDownAngle + Pose.LeftThigh;
		const FVector2D LKnee = Hip + DirFromDegrees(LThighWorld) * Props.ThighLength + DeterministicBoilJitter(FrameIndex, 5);
		const FVector2D LFoot = LKnee + DirFromDegrees(LThighWorld + Pose.LeftShin) * Props.ShinLength + DeterministicBoilJitter(FrameIndex, 6);

		// Left arm (off-hand)
		const float LUAWorld = BaseDownAngle + Pose.LeftUpperArm;
		const FVector2D LElbow = Shoulder + DirFromDegrees(LUAWorld) * Props.UpperArmLength + DeterministicBoilJitter(FrameIndex, 7);
		const FVector2D LHand = LElbow + DirFromDegrees(LUAWorld + Pose.LeftForeArm) * Props.ForeArmLength + DeterministicBoilJitter(FrameIndex, 8);

		// Right arm (sword hand)
		const float RUAWorld = BaseDownAngle + Pose.RightUpperArm;
		const float RFAWorld = RUAWorld + Pose.RightForeArm;
		const FVector2D RElbow = Shoulder + DirFromDegrees(RUAWorld) * Props.UpperArmLength + DeterministicBoilJitter(FrameIndex, 9);
		const FVector2D RHand = RElbow + DirFromDegrees(RFAWorld) * Props.ForeArmLength + DeterministicBoilJitter(FrameIndex, 10);

		const float T = Props.LineThickness;

		// Back limbs -> Torso & Head -> Front limbs -> Katana
		Canvas.DrawCapsule(Hip, LKnee, T, T, Palette.BodyColor);
		Canvas.DrawCapsule(LKnee, LFoot, T, T, Palette.BodyColor);
		Canvas.DrawCapsule(Shoulder, LElbow, T, T, Palette.BodyColor);
		Canvas.DrawCapsule(LElbow, LHand, T, T, Palette.BodyColor);

		Canvas.DrawCapsule(Hip, Shoulder, T, T, Palette.BodyColor);
		Canvas.DrawCapsule(Shoulder, NeckTop, T, T, Palette.BodyColor);
		Canvas.DrawCircleOutline(HeadCenter, Props.HeadRadius, T, Palette.BodyColor);

		Canvas.DrawCapsule(Hip, RKnee, T, T, Palette.BodyColor);
		Canvas.DrawCapsule(RKnee, RFoot, T, T, Palette.BodyColor);
		Canvas.DrawCapsule(Shoulder, RElbow, T, T, Palette.BodyColor);
		Canvas.DrawCapsule(RElbow, RHand, T, T, Palette.BodyColor);

		// Tapered katana + tsuba guard + hilt
		const float SwordWorld = RFAWorld + Pose.SwordAngle;
		const FVector2D SwordDir = DirFromDegrees(SwordWorld);
		const FVector2D SwordPerp(-SwordDir.Y, SwordDir.X);
		const float BladeLen = Props.KatanaLength * FMath::Max(Pose.SwordLengthScale, 0.5f);

		const FVector2D Pommel = RHand - SwordDir * 14.0f;
		const FVector2D Guard = RHand + SwordDir * 6.0f;
		const FVector2D MidBlade = Guard + SwordDir * (BladeLen * 0.55f) - SwordPerp * 1.5f;
		const FVector2D Tip = Guard + SwordDir * BladeLen - SwordPerp * 3.0f;

		Canvas.DrawCapsule(Pommel, Guard, 4.8f, 4.8f, Palette.SwordColor);
		Canvas.DrawCapsule(Guard - SwordPerp * 7.5f, Guard + SwordPerp * 7.5f, 3.8f, 3.8f, Palette.SwordColor);
		Canvas.DrawCapsule(Guard, MidBlade, 4.6f, 3.8f, Palette.SwordColor);
		Canvas.DrawCapsule(MidBlade, Tip, 3.8f, 2.2f, Palette.SwordColor);
	}

	struct FSampledFrame
	{
		FStickRigPose Pose;
		int32 FrameRun = 1;
	};

	void SampleAnimationFrames(const FStickAnimationSpec& Spec, TArray<FSampledFrame>& OutFrames)
	{
		OutFrames.Reset();
		if (Spec.Keys.Num() == 0)
		{
			return;
		}
		if (Spec.Keys.Num() == 1)
		{
			OutFrames.Add({ Spec.Keys[0].Pose, FMath::Max(1, Spec.Keys[0].HoldFrames) });
			return;
		}

		// Key 0 is always emitted first
		OutFrames.Add({ Spec.Keys[0].Pose, FMath::Max(1, Spec.Keys[0].HoldFrames) });

		const int32 SegmentCount = Spec.bLooping ? Spec.Keys.Num() : (Spec.Keys.Num() - 1);
		for (int32 SegIdx = 0; SegIdx < SegmentCount; ++SegIdx)
		{
			const FStickKeyPose& StartKey = Spec.Keys[SegIdx];
			const int32 EndIdx = (SegIdx + 1) % Spec.Keys.Num();
			const FStickKeyPose& EndKey = Spec.Keys[EndIdx];
			const int32 Steps = FMath::Max(1, EndKey.TransitionFrames);

			// Emit in-betweens (1 .. Steps-1)
			for (int32 Step = 1; Step < Steps; ++Step)
			{
				const float RawT = static_cast<float>(Step) / static_cast<float>(Steps);
				const float EasedT = EvaluateEase(EndKey.EaseType, RawT);
				OutFrames.Add({ LerpPose(StartKey.Pose, EndKey.Pose, EasedT), 1 });
			}

			// Emit target keypose with its FrameRun hold (skip duplicating Key 0 on loop close)
			if (!(Spec.bLooping && EndIdx == 0))
			{
				OutFrames.Add({ EndKey.Pose, FMath::Max(1, EndKey.HoldFrames) });
			}
		}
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

	bool CreateFrameTexture(
		const FString& PackageName,
		const FString& AssetName,
		int32 Width,
		int32 Height,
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
			Width,
			Height,
			1,
			1,
			TSF_BGRA8,
			reinterpret_cast<const uint8*>(Pixels.GetData()));
		OutTexture->LODGroup = TEXTUREGROUP_Pixels2D;
		OutTexture->CompressionSettings = TC_EditorIcon; // Lossless / UI-style compression: crisp thin ink lines
		OutTexture->CompressionNone = true;
		OutTexture->MipGenSettings = TMGS_NoMipmaps;
		OutTexture->SRGB = true;
		OutTexture->Filter = TF_Bilinear;
		OutTexture->PostEditChange();
		OutTexture->UpdateResource();

		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(OutTexture);
		}
		return FNotebookStickRig::SaveAssetPackage(OutTexture);
	}

	bool CreateFrameSprite(
		const FString& PackageName,
		const FString& AssetName,
		UTexture2D* Texture,
		int32 Width,
		int32 Height,
		const FVector2D& FeetPivot,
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
		InitParameters.Dimension = FIntPoint(Width, Height);
		InitParameters.SetPixelsPerUnrealUnit(1.0f);
		InitParameters.DefaultMaterialOverride = DefaultMaterial;
		OutSprite->InitializeSprite(InitParameters);
		OutSprite->SetPivotMode(ESpritePivotMode::Custom, FeetPivot);
		OutSprite->PostEditChange();
		OutSprite->RebuildRenderData();

		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(OutSprite);
		}
		return FNotebookStickRig::SaveAssetPackage(OutSprite);
	}

	// Minimal 3x5 bitmap font for contact-sheet frame indices (digits 0-9, 'x')
	void DrawMiniGlyph(TArray<FColor>& Sheet, int32 SheetW, int32 SheetH, int32 Ox, int32 Oy, TCHAR Ch, const FColor& Color)
	{
		static const uint16 FontBits[11] = {
			0b111101101101111, // 0
			0b010110010010111, // 1
			0b111001111100111, // 2
			0b111001111001111, // 3
			0b101101111001001, // 4
			0b111100111001111, // 5
			0b111100111101111, // 6
			0b111001001001001, // 7
			0b111101111101111, // 8
			0b111101111001111, // 9
			0b000101010101000  // x (index 10)
		};

		int32 Index = -1;
		if (Ch >= '0' && Ch <= '9')
		{
			Index = Ch - '0';
		}
		else if (Ch == 'x')
		{
			Index = 10;
		}
		if (Index < 0)
		{
			return;
		}

		const uint16 Bits = FontBits[Index];
		for (int32 Row = 0; Row < 5; ++Row)
		{
			for (int32 Col = 0; Col < 3; ++Col)
			{
				const int32 BitPos = (4 - Row) * 3 + (2 - Col);
				if ((Bits & (1 << BitPos)) != 0)
				{
					for (int32 Sy = 0; Sy < 2; ++Sy)
					{
						for (int32 Sx = 0; Sx < 2; ++Sx)
						{
							const int32 Px = Ox + Col * 2 + Sx;
							const int32 Py = Oy + Row * 2 + Sy;
							if (Px >= 0 && Px < SheetW && Py >= 0 && Py < SheetH)
							{
								Sheet[Py * SheetW + Px] = Color;
							}
						}
					}
				}
			}
		}
	}

	void DrawMiniText(TArray<FColor>& Sheet, int32 SheetW, int32 SheetH, int32 Ox, int32 Oy, const FString& Text, const FColor& Color)
	{
		int32 CursorX = Ox;
		for (TCHAR Ch : Text)
		{
			DrawMiniGlyph(Sheet, SheetW, SheetH, CursorX, Oy, Ch, Color);
			CursorX += 8;
		}
	}

	bool WriteContactSheetPNG(
		const FString& AnimName,
		const TArray<TArray<FColor>>& FramePixels,
		const TArray<int32>& FrameRuns,
		int32 FrameW,
		int32 FrameH,
		const FVector2D& FeetPivot,
		FString& OutFilePath)
	{
		const int32 NumFrames = FramePixels.Num();
		if (NumFrames <= 0)
		{
			return false;
		}

		const int32 SheetW = NumFrames * FrameW;
		const int32 SheetH = FrameH;
		const FColor PaperColor(229, 229, 224, 255); // #E5E5E0
		const FColor RuledColor(188, 190, 186, 255);
		const FColor DividerColor(160, 162, 158, 255);
		const FColor PivotMarkerColor(220, 38, 38, 255);
		const FColor LabelColor(40, 40, 44, 255);

		TArray<FColor> Sheet;
		Sheet.Init(PaperColor, SheetW * SheetH);

		// Ruled paper horizontal lines every 52px
		for (int32 Y = 52; Y < SheetH; Y += 52)
		{
			for (int32 X = 0; X < SheetW; ++X)
			{
				Sheet[Y * SheetW + X] = RuledColor;
				if (Y + 1 < SheetH)
				{
					Sheet[(Y + 1) * SheetW + X] = RuledColor;
				}
			}
		}

		// Composite each frame + divider + pivot marker + frame label
		for (int32 Idx = 0; Idx < NumFrames; ++Idx)
		{
			const int32 CellX = Idx * FrameW;
			const TArray<FColor>& Src = FramePixels[Idx];

			for (int32 Y = 0; Y < FrameH; ++Y)
			{
				for (int32 X = 0; X < FrameW; ++X)
				{
					const FColor& Px = Src[Y * FrameW + X];
					if (Px.A > 0)
					{
						Sheet[Y * SheetW + (CellX + X)] = Px;
					}
				}
			}

			// Cell vertical divider
			if (Idx > 0)
			{
				for (int32 Y = 0; Y < SheetH; ++Y)
				{
					Sheet[Y * SheetW + CellX] = DividerColor;
				}
			}

			// Small crosshair at feet pivot
			const int32 PivX = CellX + FMath::RoundToInt(FeetPivot.X);
			const int32 PivY = FMath::RoundToInt(FeetPivot.Y);
			for (int32 D = -5; D <= 5; ++D)
			{
				if (PivX + D >= CellX && PivX + D < CellX + FrameW && PivY >= 0 && PivY < SheetH)
				{
					Sheet[PivY * SheetW + (PivX + D)] = PivotMarkerColor;
				}
				if (PivY + D >= 0 && PivY + D < SheetH && PivX >= CellX && PivX < CellX + FrameW)
				{
					Sheet[(PivY + D) * SheetW + PivX] = PivotMarkerColor;
				}
			}

			// Frame index and FrameRun label
			const FString Label = (FrameRuns[Idx] > 1)
				? FString::Printf(TEXT("%d x%d"), Idx, FrameRuns[Idx])
				: FString::Printf(TEXT("%d"), Idx);
			DrawMiniText(Sheet, SheetW, SheetH, CellX + 8, 8, Label, LabelColor);
		}

		IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		TSharedPtr<IImageWrapper> PngWriter = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
		if (!PngWriter.IsValid() || !PngWriter->SetRaw(Sheet.GetData(), Sheet.Num() * sizeof(FColor), SheetW, SheetH, ERGBFormat::BGRA, 8))
		{
			UE_LOG(LogTemp, Error, TEXT("Failed to encode preview sheet PNG for %s"), *AnimName);
			return false;
		}

		const TArray64<uint8>& Compressed = PngWriter->GetCompressed();
		const FString PreviewDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AnimPreview"));
		IFileManager::Get().MakeDirectory(*PreviewDir, true);
		OutFilePath = FPaths::ConvertRelativePathToFull(FPaths::Combine(PreviewDir, FString::Printf(TEXT("%s_sheet.png"), *AnimName)));

		if (!FFileHelper::SaveArrayToFile(Compressed, *OutFilePath))
		{
			UE_LOG(LogTemp, Error, TEXT("Failed to write preview sheet file %s"), *OutFilePath);
			return false;
		}

		return true;
	}
}

void FNotebookStickRig::SetLineBoil(bool bEnabled, float Amplitude)
{
	GEnableLineBoil = bEnabled;
	GLineBoilAmplitude = FMath::Max(0.0f, Amplitude);
}

bool FNotebookStickRig::SaveAssetPackage(UObject* Asset)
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

bool FNotebookStickRig::BakeAnimation(
	const FStickAnimationSpec& Spec,
	UMaterialInterface* SpriteMaterial,
	FStickBakeResult& OutResult)
{
	OutResult = FStickBakeResult();

	TArray<FSampledFrame> SampledFrames;
	SampleAnimationFrames(Spec, SampledFrames);
	if (SampledFrames.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("Animation spec %s has no keyframes."), *Spec.AssetName);
		return false;
	}

	const FStickRigProportions Props;

	// Pass 1: rasterize at 256x256 and detect if any pose clips canvas edges
	int32 CanvasW = BaseCanvasWidth;
	int32 CanvasH = BaseCanvasHeight;
	FVector2D FeetPivot(static_cast<float>(CanvasW) * 0.5f, BaseFeetPivotY);

	FRasterBounds UnionBounds;
	for (int32 Idx = 0; Idx < SampledFrames.Num(); ++Idx)
	{
		FStickCanvas ProbeCanvas(CanvasW, CanvasH, FeetPivot);
		RenderPoseToCanvas(ProbeCanvas, SampledFrames[Idx].Pose, Spec.Palette, Props, Idx);
		if (ProbeCanvas.Bounds.IsValid())
		{
			UnionBounds.IncludePixel(ProbeCanvas.Bounds.MinX, ProbeCanvas.Bounds.MinY);
			UnionBounds.IncludePixel(ProbeCanvas.Bounds.MaxX, ProbeCanvas.Bounds.MaxY);
		}
	}

	if (UnionBounds.IsValid())
	{
		const int32 PadLeft = FMath::Max(0, SafeMarginPixels - UnionBounds.MinX);
		const int32 PadRight = FMath::Max(0, UnionBounds.MaxX - (CanvasW - 1 - SafeMarginPixels));
		const int32 PadTop = FMath::Max(0, SafeMarginPixels - UnionBounds.MinY);
		const int32 PadBottom = FMath::Max(0, UnionBounds.MaxY - (CanvasH - 1 - SafeMarginPixels));

		if (PadLeft > 0 || PadRight > 0 || PadTop > 0 || PadBottom > 0)
		{
			auto Round16 = [](int32 Val) { return ((Val + 15) / 16) * 16; };
			const int32 ExtraLeft = Round16(FMath::Max(PadLeft, PadRight));
			const int32 ExtraTop = Round16(PadTop);
			const int32 ExtraBottom = Round16(PadBottom);

			CanvasW = CanvasW + ExtraLeft * 2;
			CanvasH = CanvasH + ExtraTop + ExtraBottom;
			FeetPivot = FVector2D(static_cast<float>(CanvasW) * 0.5f, BaseFeetPivotY + static_cast<float>(ExtraTop));
		}
	}

	// Pass 2: final rasterization + texture/sprite creation
	TArray<TArray<FColor>> AllFramePixels;
	TArray<int32> AllFrameRuns;
	TArray<UPaperSprite*> Sprites;
	AllFramePixels.Reserve(SampledFrames.Num());
	AllFrameRuns.Reserve(SampledFrames.Num());
	Sprites.Reserve(SampledFrames.Num());

	int32 TotalTicks = 0;
	for (int32 FrameIdx = 0; FrameIdx < SampledFrames.Num(); ++FrameIdx)
	{
		FStickCanvas Canvas(CanvasW, CanvasH, FeetPivot);
		RenderPoseToCanvas(Canvas, SampledFrames[FrameIdx].Pose, Spec.Palette, Props, FrameIdx);

		const FString FrameName = FString::Printf(TEXT("%s_Frame_%02d"), *Spec.AssetName, FrameIdx);
		const FString TextureName = FString::Printf(TEXT("TX_%s"), *FrameName);
		const FString SpriteName = FString::Printf(TEXT("SP_%s"), *FrameName);
		const FString TexturePackage = FPaths::Combine(Spec.RootAssetPath, TEXT("Generated/Frames"), TextureName);
		const FString SpritePackage = FPaths::Combine(Spec.RootAssetPath, TEXT("Generated/Sprites"), SpriteName);

		UTexture2D* Texture = nullptr;
		if (!CreateFrameTexture(TexturePackage, TextureName, CanvasW, CanvasH, Canvas.Pixels, Texture))
		{
			return false;
		}

		UPaperSprite* Sprite = nullptr;
		if (!CreateFrameSprite(SpritePackage, SpriteName, Texture, CanvasW, CanvasH, FeetPivot, SpriteMaterial, Sprite))
		{
			return false;
		}

		AllFramePixels.Add(MoveTemp(Canvas.Pixels));
		AllFrameRuns.Add(SampledFrames[FrameIdx].FrameRun);
		Sprites.Add(Sprite);
		TotalTicks += SampledFrames[FrameIdx].FrameRun;
	}

	const FString FlipbookPackage = FPaths::Combine(Spec.RootAssetPath, Spec.AssetName);
	bool bCreated = false;
	UPaperFlipbook* Flipbook = FindOrCreateAsset<UPaperFlipbook>(FlipbookPackage, Spec.AssetName, bCreated);
	if (!Flipbook)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not create flipbook asset %s"), *FlipbookPackage);
		return false;
	}

	{
		FScopedFlipbookMutator Mutator(Flipbook);
		Mutator.FramesPerSecond = Spec.FramesPerSecond;
		Mutator.KeyFrames.Reset();
		for (int32 Idx = 0; Idx < Sprites.Num(); ++Idx)
		{
			FPaperFlipbookKeyFrame KeyFrame;
			KeyFrame.Sprite = Sprites[Idx];
			KeyFrame.FrameRun = AllFrameRuns[Idx];
			Mutator.KeyFrames.Add(KeyFrame);
		}
	}

	if (bCreated)
	{
		FAssetRegistryModule::AssetCreated(Flipbook);
	}
	if (!SaveAssetPackage(Flipbook))
	{
		return false;
	}

	FString PreviewPath;
	if (!WriteContactSheetPNG(Spec.AssetName, AllFramePixels, AllFrameRuns, CanvasW, CanvasH, FeetPivot, PreviewPath))
	{
		return false;
	}

	OutResult.Flipbook = Flipbook;
	OutResult.PreviewSheetPath = PreviewPath;
	OutResult.SpriteCount = Sprites.Num();
	OutResult.TotalFlipbookFrames = TotalTicks;
	OutResult.CanvasWidth = CanvasW;
	OutResult.CanvasHeight = CanvasH;
	OutResult.DurationSeconds = static_cast<float>(TotalTicks) / FMath::Max(Spec.FramesPerSecond, 1.0f);

	UE_LOG(
		LogTemp,
		Display,
		TEXT("Baked %s: %d sprites, %d flipbook frames, %.3fs @ %.1f FPS, canvas %dx%d -> %s"),
		*Spec.AssetName,
		OutResult.SpriteCount,
		OutResult.TotalFlipbookFrames,
		OutResult.DurationSeconds,
		Spec.FramesPerSecond,
		OutResult.CanvasWidth,
		OutResult.CanvasHeight,
		*OutResult.PreviewSheetPath);

	return true;
}

namespace
{
	FStickRigPose MakeReadyGuardPose()
	{
		FStickRigPose P;
		P.RootOffset = FVector2D(0.0f, -2.0f);
		P.TorsoLean = 8.0f;
		P.HeadTilt = -4.0f;
		P.RightUpperArm = 54.0f;
		P.RightForeArm = 46.0f;
		P.LeftUpperArm = -22.0f;
		P.LeftForeArm = 38.0f;
		P.RightThigh = 30.0f;
		P.RightShin = -38.0f;
		P.LeftThigh = -28.0f;
		P.LeftShin = -6.0f;
		P.SwordAngle = 22.0f;
		P.SwordLengthScale = 1.0f;
		return P;
	}
}

FStickAnimationSpec FNotebookStickRig::MakeHeroIdleSpec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Idle");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = true;
	Spec.FramesPerSecond = 24.0f;

	const FStickRigPose Base = MakeReadyGuardPose();

	FStickRigPose Inhale = Base;
	Inhale.RootOffset = FVector2D(0.0f, 1.0f);
	Inhale.TorsoLean = 5.0f;
	Inhale.RightUpperArm = 60.0f;
	Inhale.RightForeArm = 50.0f;
	Inhale.LeftUpperArm = -18.0f;
	Inhale.RightThigh = 24.0f;
	Inhale.RightShin = -36.0f;
	Inhale.LeftThigh = -24.0f;
	Inhale.LeftShin = -20.0f;
	Inhale.SwordAngle = 28.0f;

	FStickRigPose Exhale = Base;
	Exhale.RootOffset = FVector2D(0.0f, -5.0f);
	Exhale.TorsoLean = 10.0f;
	Exhale.RightUpperArm = 50.0f;
	Exhale.RightForeArm = 42.0f;
	Exhale.LeftUpperArm = -26.0f;
	Exhale.RightThigh = 32.0f;
	Exhale.RightShin = -48.0f;
	Exhale.LeftThigh = -30.0f;
	Exhale.LeftShin = -28.0f;
	Exhale.SwordAngle = 16.0f;

	Spec.Keys = {
		{ Base,   3, 1, EStickEaseType::EaseInOutCubic },
		{ Inhale, 3, 2, EStickEaseType::EaseInOutCubic },
		{ Base,   3, 1, EStickEaseType::EaseInOutCubic },
		{ Exhale, 3, 2, EStickEaseType::EaseInOutCubic }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroRunSpec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Run");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = true;
	Spec.FramesPerSecond = 24.0f;

	// 8 unique stride keyframes with forward lean and katana trailing behind
	FStickRigPose ContactR;
	ContactR.RootOffset = FVector2D(0.0f, -4.0f);
	ContactR.TorsoLean = 26.0f;
	ContactR.HeadTilt = -12.0f;
	ContactR.RightUpperArm = -34.0f;
	ContactR.RightForeArm = 14.0f;
	ContactR.LeftUpperArm = 46.0f;
	ContactR.LeftForeArm = 56.0f;
	ContactR.RightThigh = 48.0f;
	ContactR.RightShin = -28.0f;
	ContactR.LeftThigh = -38.0f;
	ContactR.LeftShin = -26.0f;
	ContactR.SwordAngle = -14.0f;

	FStickRigPose PassR = ContactR;
	PassR.RootOffset = FVector2D(0.0f, -8.0f);
	PassR.TorsoLean = 28.0f;
	PassR.RightUpperArm = -26.0f;
	PassR.RightForeArm = 18.0f;
	PassR.LeftUpperArm = 14.0f;
	PassR.LeftForeArm = 48.0f;
	PassR.RightThigh = 12.0f;
	PassR.RightShin = -22.0f;
	PassR.LeftThigh = 28.0f;
	PassR.LeftShin = -78.0f;
	PassR.SwordAngle = -18.0f;

	FStickRigPose ContactL = ContactR;
	ContactL.RightUpperArm = -20.0f;
	ContactL.RightForeArm = 22.0f;
	ContactL.LeftUpperArm = -32.0f;
	ContactL.LeftForeArm = 32.0f;
	ContactL.RightThigh = -38.0f;
	ContactL.RightShin = -26.0f;
	ContactL.LeftThigh = 48.0f;
	ContactL.LeftShin = -28.0f;
	ContactL.SwordAngle = -12.0f;

	FStickRigPose PassL = PassR;
	PassL.RightUpperArm = -28.0f;
	PassL.RightForeArm = 16.0f;
	PassL.LeftUpperArm = -8.0f;
	PassL.LeftForeArm = 40.0f;
	PassL.RightThigh = 28.0f;
	PassL.RightShin = -78.0f;
	PassL.LeftThigh = 12.0f;
	PassL.LeftShin = -22.0f;
	PassL.SwordAngle = -16.0f;

	Spec.Keys = {
		{ ContactR, 2, 1, EStickEaseType::Linear },
		{ PassR,    2, 1, EStickEaseType::Linear },
		{ ContactL, 2, 1, EStickEaseType::Linear },
		{ PassL,    2, 1, EStickEaseType::Linear }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroAttack1Spec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Attack");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = false;
	Spec.FramesPerSecond = 24.0f;

	const FStickRigPose Ready = MakeReadyGuardPose();

	// Extreme pullback anticipation (wide bent-knee stance, sword pulled far back overhead)
	FStickRigPose Windup;
	Windup.RootOffset = FVector2D(-10.0f, -6.0f);
	Windup.TorsoLean = -14.0f;
	Windup.HeadTilt = 10.0f;
	Windup.RightUpperArm = 148.0f;
	Windup.RightForeArm = 42.0f;
	Windup.LeftUpperArm = 54.0f;
	Windup.LeftForeArm = 34.0f;
	Windup.RightThigh = 42.0f;
	Windup.RightShin = -56.0f;
	Windup.LeftThigh = -36.0f;
	Windup.LeftShin = -14.0f;
	Windup.SwordAngle = 36.0f;
	Windup.SwordLengthScale = 1.0f;

	// Snap horizontal slash (1.25x reach, forward lean & wide lunge)
	FStickRigPose Strike;
	Strike.RootOffset = FVector2D(18.0f, -9.0f);
	Strike.TorsoLean = 32.0f;
	Strike.HeadTilt = -14.0f;
	Strike.RightUpperArm = 114.0f;
	Strike.RightForeArm = 10.0f;
	Strike.LeftUpperArm = -44.0f;
	Strike.LeftForeArm = 20.0f;
	Strike.RightThigh = 52.0f;
	Strike.RightShin = -62.0f;
	Strike.LeftThigh = -44.0f;
	Strike.LeftShin = -14.0f;
	Strike.SwordAngle = -4.0f;
	Strike.SwordLengthScale = 1.25f;

	// Follow-through overshoot
	FStickRigPose FollowThrough = Strike;
	FollowThrough.RootOffset = FVector2D(22.0f, -7.0f);
	FollowThrough.TorsoLean = 26.0f;
	FollowThrough.RightUpperArm = 142.0f;
	FollowThrough.RightForeArm = 18.0f;
	FollowThrough.SwordAngle = 14.0f;
	FollowThrough.SwordLengthScale = 1.12f;

	Spec.Keys = {
		{ Ready,         0, 1, EStickEaseType::Linear },
		{ Windup,        4, 2, EStickEaseType::EaseInQuad },
		{ Strike,        2, 1, EStickEaseType::EaseOutExpo },
		{ FollowThrough, 3, 2, EStickEaseType::EaseOutBack },
		{ Ready,         3, 1, EStickEaseType::EaseInOutCubic }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroAttack2Spec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Attack_Up");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = false;
	Spec.FramesPerSecond = 24.0f;

	const FStickRigPose Ready = MakeReadyGuardPose();

	// Reverse backhand coil (sword drawn back across upper body, coiled step)
	FStickRigPose Windup;
	Windup.RootOffset = FVector2D(-6.0f, -10.0f);
	Windup.TorsoLean = -6.0f;
	Windup.HeadTilt = 4.0f;
	Windup.RightUpperArm = 24.0f;
	Windup.RightForeArm = 92.0f;
	Windup.LeftUpperArm = -32.0f;
	Windup.LeftForeArm = 36.0f;
	Windup.RightThigh = 36.0f;
	Windup.RightShin = -56.0f;
	Windup.LeftThigh = -34.0f;
	Windup.LeftShin = -16.0f;
	Windup.SwordAngle = 82.0f;
	Windup.SwordLengthScale = 1.0f;

	// Snapping diagonal upward backhand cut (1.25x blade)
	FStickRigPose Strike;
	Strike.RootOffset = FVector2D(16.0f, -4.0f);
	Strike.TorsoLean = 18.0f;
	Strike.HeadTilt = -8.0f;
	Strike.RightUpperArm = 128.0f;
	Strike.RightForeArm = 18.0f;
	Strike.LeftUpperArm = -46.0f;
	Strike.LeftForeArm = 16.0f;
	Strike.RightThigh = 46.0f;
	Strike.RightShin = -48.0f;
	Strike.LeftThigh = -40.0f;
	Strike.LeftShin = -18.0f;
	Strike.SwordAngle = 14.0f;
	Strike.SwordLengthScale = 1.25f;

	// High backhand follow-through
	FStickRigPose FollowThrough = Strike;
	FollowThrough.RootOffset = FVector2D(18.0f, -2.0f);
	FollowThrough.TorsoLean = 8.0f;
	FollowThrough.RightUpperArm = 152.0f;
	FollowThrough.RightForeArm = 26.0f;
	FollowThrough.SwordAngle = 22.0f;
	FollowThrough.SwordLengthScale = 1.1f;

	Spec.Keys = {
		{ Ready,         0, 1, EStickEaseType::Linear },
		{ Windup,        4, 2, EStickEaseType::EaseInQuad },
		{ Strike,        2, 1, EStickEaseType::EaseOutExpo },
		{ FollowThrough, 3, 2, EStickEaseType::EaseOutBack },
		{ Ready,         3, 1, EStickEaseType::EaseInOutCubic }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroAttack3Spec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Attack_Finisher");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = false;
	Spec.FramesPerSecond = 24.0f;

	const FStickRigPose Ready = MakeReadyGuardPose();

	// High overhead two-hand raise (Jodan-no-kamae finisher windup)
	FStickRigPose Raise;
	Raise.RootOffset = FVector2D(-8.0f, -4.0f);
	Raise.TorsoLean = -12.0f;
	Raise.HeadTilt = 6.0f;
	Raise.RightUpperArm = 156.0f;
	Raise.RightForeArm = 34.0f;
	Raise.LeftUpperArm = 146.0f;
	Raise.LeftForeArm = 44.0f;
	Raise.RightThigh = 34.0f;
	Raise.RightShin = -46.0f;
	Raise.LeftThigh = -30.0f;
	Raise.LeftShin = -30.0f;
	Raise.SwordAngle = 42.0f;
	Raise.SwordLengthScale = 1.0f;

	// Full-power overhead slam (biggest lunge + 1.25x extended katana)
	FStickRigPose Slam;
	Slam.RootOffset = FVector2D(28.0f, -12.0f);
	Slam.TorsoLean = 42.0f;
	Slam.HeadTilt = -16.0f;
	Slam.RightUpperArm = 112.0f;
	Slam.RightForeArm = 6.0f;
	Slam.LeftUpperArm = 98.0f;
	Slam.LeftForeArm = 16.0f;
	Slam.RightThigh = 58.0f;
	Slam.RightShin = -68.0f;
	Slam.LeftThigh = -48.0f;
	Slam.LeftShin = -12.0f;
	Slam.SwordAngle = -14.0f;
	Slam.SwordLengthScale = 1.25f;

	// Heavy ground-cleave follow-through hold
	FStickRigPose Hold = Slam;
	Hold.RootOffset = FVector2D(30.0f, -14.0f);
	Hold.TorsoLean = 46.0f;
	Hold.RightUpperArm = 92.0f;
	Hold.RightForeArm = 8.0f;
	Hold.LeftUpperArm = -42.0f;
	Hold.LeftForeArm = 20.0f;
	Hold.SwordAngle = -26.0f;
	Hold.SwordLengthScale = 1.15f;

	Spec.Keys = {
		{ Ready, 0, 1, EStickEaseType::Linear },
		{ Raise, 5, 2, EStickEaseType::EaseInQuad },
		{ Slam,  2, 2, EStickEaseType::EaseOutExpo }, // 2 frames strike + 1 extra hold frame for hit-stop feel
		{ Hold,  4, 3, EStickEaseType::EaseOutBack },
		{ Ready, 5, 1, EStickEaseType::EaseInOutCubic }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroDashSpec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Dash");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = false;
	Spec.FramesPerSecond = 24.0f;

	FStickRigPose Launch;
	Launch.RootOffset = FVector2D(-6.0f, -10.0f);
	Launch.TorsoLean = 30.0f;
	Launch.HeadTilt = -14.0f;
	Launch.RightUpperArm = -36.0f;
	Launch.RightForeArm = 10.0f;
	Launch.LeftUpperArm = 46.0f;
	Launch.LeftForeArm = 46.0f;
	Launch.RightThigh = 50.0f;
	Launch.RightShin = -64.0f;
	Launch.LeftThigh = -42.0f;
	Launch.LeftShin = -24.0f;
	Launch.SwordAngle = -12.0f;

	FStickRigPose Blitz = Launch;
	Blitz.RootOffset = FVector2D(12.0f, -10.0f);
	Blitz.TorsoLean = 44.0f;
	Blitz.HeadTilt = -20.0f;
	Blitz.RightUpperArm = -56.0f;
	Blitz.RightForeArm = 4.0f;
	Blitz.LeftUpperArm = -34.0f;
	Blitz.LeftForeArm = 20.0f;
	Blitz.RightThigh = 56.0f;
	Blitz.RightShin = -56.0f;
	Blitz.LeftThigh = -54.0f;
	Blitz.LeftShin = -14.0f;
	Blitz.SwordAngle = -8.0f;

	FStickRigPose Brake = MakeReadyGuardPose();
	Brake.TorsoLean = 14.0f;
	Brake.RootOffset = FVector2D(4.0f, -4.0f);

	Spec.Keys = {
		{ Launch, 0, 1, EStickEaseType::Linear },
		{ Blitz,  3, 2, EStickEaseType::EaseOutExpo },
		{ Brake,  3, 1, EStickEaseType::EaseInOutCubic }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroJumpSpec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Jump");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = false;
	Spec.FramesPerSecond = 24.0f;

	// Takeoff crouch
	FStickRigPose Crouch;
	Crouch.RootOffset = FVector2D(0.0f, -14.0f);
	Crouch.TorsoLean = 18.0f;
	Crouch.HeadTilt = -8.0f;
	Crouch.RightUpperArm = -22.0f;
	Crouch.RightForeArm = 28.0f;
	Crouch.LeftUpperArm = 36.0f;
	Crouch.LeftForeArm = 44.0f;
	Crouch.RightThigh = 44.0f;
	Crouch.RightShin = -74.0f;
	Crouch.LeftThigh = -36.0f;
	Crouch.LeftShin = -62.0f;
	Crouch.SwordAngle = -14.0f;

	// Launch upward (arms sweep up, lead knee drives up)
	FStickRigPose Launch;
	Launch.RootOffset = FVector2D(2.0f, 8.0f);
	Launch.TorsoLean = 14.0f;
	Launch.HeadTilt = -6.0f;
	Launch.RightUpperArm = 112.0f;
	Launch.RightForeArm = 28.0f;
	Launch.LeftUpperArm = -42.0f;
	Launch.LeftForeArm = 24.0f;
	Launch.RightThigh = 78.0f;
	Launch.RightShin = -96.0f;
	Launch.LeftThigh = -12.0f;
	Launch.LeftShin = -14.0f;
	Launch.SwordAngle = 32.0f;

	// Aerial folded-leg shinobi tuck (both knees tucked up cleanly, blade poised)
	FStickRigPose Tuck;
	Tuck.RootOffset = FVector2D(2.0f, 12.0f);
	Tuck.TorsoLean = 22.0f;
	Tuck.HeadTilt = -10.0f;
	Tuck.RightUpperArm = -34.0f;
	Tuck.RightForeArm = 24.0f;
	Tuck.LeftUpperArm = -56.0f;
	Tuck.LeftForeArm = 40.0f;
	Tuck.RightThigh = 96.0f;
	Tuck.RightShin = -116.0f;
	Tuck.LeftThigh = 72.0f;
	Tuck.LeftShin = -110.0f;
	Tuck.SwordAngle = -18.0f;

	// Descent leg unfold
	FStickRigPose Descend;
	Descend.RootOffset = FVector2D(0.0f, 2.0f);
	Descend.TorsoLean = 12.0f;
	Descend.HeadTilt = -6.0f;
	Descend.RightUpperArm = 72.0f;
	Descend.RightForeArm = 36.0f;
	Descend.LeftUpperArm = -30.0f;
	Descend.LeftForeArm = 32.0f;
	Descend.RightThigh = 34.0f;
	Descend.RightShin = -34.0f;
	Descend.LeftThigh = -22.0f;
	Descend.LeftShin = -26.0f;
	Descend.SwordAngle = 14.0f;

	// Landing absorption
	FStickRigPose Land = MakeReadyGuardPose();
	Land.RootOffset = FVector2D(0.0f, -9.0f);
	Land.TorsoLean = 14.0f;
	Land.RightThigh = 40.0f;
	Land.RightShin = -62.0f;
	Land.LeftThigh = -34.0f;
	Land.LeftShin = -44.0f;

	Spec.Keys = {
		{ Crouch,  0, 1, EStickEaseType::Linear },
		{ Launch,  3, 1, EStickEaseType::EaseOutExpo },
		{ Tuck,    3, 2, EStickEaseType::EaseInOutCubic },
		{ Descend, 3, 1, EStickEaseType::EaseInOutCubic },
		{ Land,    3, 1, EStickEaseType::EaseOutBack }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroKnockdownSpec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Knockdown");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = false;
	Spec.FramesPerSecond = 24.0f;

	FStickRigPose Hit;
	Hit.RootOffset = FVector2D(-8.0f, 4.0f);
	Hit.TorsoLean = -34.0f;
	Hit.HeadTilt = -18.0f;
	Hit.RightUpperArm = 96.0f;
	Hit.RightForeArm = 30.0f;
	Hit.LeftUpperArm = -46.0f;
	Hit.LeftForeArm = 20.0f;
	Hit.RightThigh = 32.0f;
	Hit.RightShin = -28.0f;
	Hit.LeftThigh = -12.0f;
	Hit.LeftShin = -24.0f;
	Hit.SwordAngle = 22.0f;

	FStickRigPose MidAir;
	MidAir.RootOffset = FVector2D(-24.0f, -12.0f);
	MidAir.TorsoLean = -64.0f;
	MidAir.HeadTilt = -12.0f;
	MidAir.RightUpperArm = 72.0f;
	MidAir.RightForeArm = 20.0f;
	MidAir.LeftUpperArm = -24.0f;
	MidAir.LeftForeArm = 18.0f;
	MidAir.RightThigh = 42.0f;
	MidAir.RightShin = -54.0f;
	MidAir.LeftThigh = 14.0f;
	MidAir.LeftShin = -44.0f;
	MidAir.SwordAngle = 14.0f;

	// Flat on notebook paper (varied bent knee & resting sword matching ref_05)
	FStickRigPose Flat;
	Flat.RootOffset = FVector2D(-30.0f, -44.0f);
	Flat.TorsoLean = -86.0f;
	Flat.HeadTilt = 4.0f;
	Flat.RightUpperArm = 12.0f;
	Flat.RightForeArm = 10.0f;
	Flat.LeftUpperArm = -16.0f;
	Flat.LeftForeArm = 14.0f;
	Flat.RightThigh = 28.0f;
	Flat.RightShin = -44.0f;
	Flat.LeftThigh = 6.0f;
	Flat.LeftShin = -14.0f;
	Flat.SwordAngle = -14.0f;

	Spec.Keys = {
		{ Hit,    0, 1, EStickEaseType::Linear },
		{ MidAir, 4, 1, EStickEaseType::EaseOutExpo },
		{ Flat,   5, 3, EStickEaseType::EaseOutBack }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeHeroSkillGiantBladeSpec()
{
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Hero_Skill_GiantBlade");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Hero");
	Spec.bLooping = false;
	Spec.FramesPerSecond = 24.0f;

	const FStickRigPose Ready = MakeReadyGuardPose();

	// 1. Cast crouch + sword raised skyward (ref_03 sequence)
	FStickRigPose CastRaise;
	CastRaise.RootOffset = FVector2D(0.0f, -10.0f);
	CastRaise.TorsoLean = 10.0f;
	CastRaise.HeadTilt = -12.0f;
	CastRaise.RightUpperArm = 152.0f;
	CastRaise.RightForeArm = 26.0f;
	CastRaise.LeftUpperArm = -34.0f;
	CastRaise.LeftForeArm = 46.0f;
	CastRaise.RightThigh = 42.0f;
	CastRaise.RightShin = -64.0f;
	CastRaise.LeftThigh = -34.0f;
	CastRaise.LeftShin = -42.0f;
	CastRaise.SwordAngle = 8.0f;

	// 2. Impact brace (low wide stance as giant blade slams down)
	FStickRigPose ImpactBrace;
	ImpactBrace.RootOffset = FVector2D(-6.0f, -14.0f);
	ImpactBrace.TorsoLean = 22.0f;
	ImpactBrace.HeadTilt = -6.0f;
	ImpactBrace.RightUpperArm = 72.0f;
	ImpactBrace.RightForeArm = 24.0f;
	ImpactBrace.LeftUpperArm = -46.0f;
	ImpactBrace.LeftForeArm = 28.0f;
	ImpactBrace.RightThigh = 50.0f;
	ImpactBrace.RightShin = -74.0f;
	ImpactBrace.LeftThigh = -44.0f;
	ImpactBrace.LeftShin = -48.0f;
	ImpactBrace.SwordAngle = -10.0f;

	// 3. Low kneeling recovery pose with sword held upright (ref_03 final pose)
	FStickRigPose KneelRecovery;
	KneelRecovery.RootOffset = FVector2D(0.0f, -16.0f);
	KneelRecovery.TorsoLean = 14.0f;
	KneelRecovery.HeadTilt = -8.0f;
	KneelRecovery.RightUpperArm = 64.0f;
	KneelRecovery.RightForeArm = 40.0f;
	KneelRecovery.LeftUpperArm = -24.0f;
	KneelRecovery.LeftForeArm = 44.0f;
	KneelRecovery.RightThigh = 78.0f;
	KneelRecovery.RightShin = -66.0f;
	KneelRecovery.LeftThigh = -24.0f;
	KneelRecovery.LeftShin = -44.0f;
	KneelRecovery.SwordAngle = 90.0f; // Blade straight upright!

	Spec.Keys = {
		{ Ready,         0, 1, EStickEaseType::Linear },
		{ CastRaise,     4, 4, EStickEaseType::EaseInQuad },
		{ ImpactBrace,   3, 3, EStickEaseType::EaseOutExpo },
		{ KneelRecovery, 4, 4, EStickEaseType::EaseInOutCubic },
		{ Ready,         3, 1, EStickEaseType::EaseInOutCubic }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeEnemyIdleSpec()
{
	FStickAnimationSpec Spec = MakeHeroIdleSpec();
	Spec.AssetName = TEXT("FB_Enemy_Idle");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Enemy");
	Spec.Palette = { FColor(17, 17, 17, 255), FColor(17, 17, 17, 255) };
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeEnemyRunSpec()
{
	// Enemy charge pose: swords held low and forward like ref_04
	FStickAnimationSpec Spec;
	Spec.AssetName = TEXT("FB_Enemy_Run");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Enemy");
	Spec.Palette = { FColor(17, 17, 17, 255), FColor(17, 17, 17, 255) };
	Spec.bLooping = true;
	Spec.FramesPerSecond = 24.0f;

	FStickRigPose ContactR;
	ContactR.RootOffset = FVector2D(0.0f, -4.0f);
	ContactR.TorsoLean = 22.0f;
	ContactR.HeadTilt = -10.0f;
	ContactR.RightUpperArm = 48.0f;
	ContactR.RightForeArm = 28.0f;
	ContactR.LeftUpperArm = -28.0f;
	ContactR.LeftForeArm = 24.0f;
	ContactR.RightThigh = 46.0f;
	ContactR.RightShin = -28.0f;
	ContactR.LeftThigh = -36.0f;
	ContactR.LeftShin = -24.0f;
	ContactR.SwordAngle = 8.0f;

	FStickRigPose PassR = ContactR;
	PassR.RootOffset = FVector2D(0.0f, -7.0f);
	PassR.LeftThigh = 24.0f;
	PassR.LeftShin = -74.0f;
	PassR.RightThigh = 10.0f;
	PassR.RightShin = -20.0f;
	PassR.LeftUpperArm = 22.0f;

	FStickRigPose ContactL = ContactR;
	ContactL.RightThigh = -36.0f;
	ContactL.RightShin = -24.0f;
	ContactL.LeftThigh = 46.0f;
	ContactL.LeftShin = -28.0f;
	ContactL.LeftUpperArm = 36.0f;

	FStickRigPose PassL = PassR;
	PassL.RightThigh = 24.0f;
	PassL.RightShin = -74.0f;
	PassL.LeftThigh = 10.0f;
	PassL.LeftShin = -20.0f;
	PassL.LeftUpperArm = -10.0f;

	Spec.Keys = {
		{ ContactR, 2, 1, EStickEaseType::Linear },
		{ PassR,    2, 1, EStickEaseType::Linear },
		{ ContactL, 2, 1, EStickEaseType::Linear },
		{ PassL,    2, 1, EStickEaseType::Linear }
	};
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeEnemyAttackSpec()
{
	FStickAnimationSpec Spec = MakeHeroAttack1Spec();
	Spec.AssetName = TEXT("FB_Enemy_Attack");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Enemy");
	Spec.Palette = { FColor(17, 17, 17, 255), FColor(17, 17, 17, 255) };
	return Spec;
}

FStickAnimationSpec FNotebookStickRig::MakeEnemyKnockdownSpec()
{
	FStickAnimationSpec Spec = MakeHeroKnockdownSpec();
	Spec.AssetName = TEXT("FB_Enemy_Knockdown");
	Spec.RootAssetPath = TEXT("/Game/Art/Characters/Enemy");
	Spec.Palette = { FColor(17, 17, 17, 255), FColor(17, 17, 17, 255) };
	return Spec;
}

namespace
{
	bool BakePixelFramesFlipbook(
		const FString& AssetName,
		const FString& RootAssetPath,
		int32 CanvasW,
		int32 CanvasH,
		const FVector2D& Pivot,
		float FramesPerSecond,
		TArray<TArray<FColor>>&& AllFramePixels,
		UMaterialInterface* SpriteMaterial,
		FStickBakeResult& OutResult)
	{
		OutResult = FStickBakeResult();
		const int32 NumFrames = AllFramePixels.Num();
		if (NumFrames <= 0)
		{
			return false;
		}

		TArray<int32> AllFrameRuns;
		TArray<UPaperSprite*> Sprites;
		AllFrameRuns.Init(1, NumFrames);
		Sprites.Reserve(NumFrames);

		for (int32 FrameIdx = 0; FrameIdx < NumFrames; ++FrameIdx)
		{
			const FString FrameName = FString::Printf(TEXT("%s_Frame_%02d"), *AssetName, FrameIdx);
			const FString TextureName = FString::Printf(TEXT("TX_%s"), *FrameName);
			const FString SpriteName = FString::Printf(TEXT("SP_%s"), *FrameName);
			const FString TexturePackage = FPaths::Combine(RootAssetPath, TEXT("Generated/Frames"), TextureName);
			const FString SpritePackage = FPaths::Combine(RootAssetPath, TEXT("Generated/Sprites"), SpriteName);

			UTexture2D* Texture = nullptr;
			if (!CreateFrameTexture(TexturePackage, TextureName, CanvasW, CanvasH, AllFramePixels[FrameIdx], Texture))
			{
				return false;
			}

			UPaperSprite* Sprite = nullptr;
			if (!CreateFrameSprite(SpritePackage, SpriteName, Texture, CanvasW, CanvasH, Pivot, SpriteMaterial, Sprite))
			{
				return false;
			}

			Sprites.Add(Sprite);
		}

		const FString FlipbookPackage = FPaths::Combine(RootAssetPath, AssetName);
		bool bCreated = false;
		UPaperFlipbook* Flipbook = FindOrCreateAsset<UPaperFlipbook>(FlipbookPackage, AssetName, bCreated);
		if (!Flipbook)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not create flipbook asset %s"), *FlipbookPackage);
			return false;
		}

		{
			FScopedFlipbookMutator Mutator(Flipbook);
			Mutator.FramesPerSecond = FramesPerSecond;
			Mutator.KeyFrames.Reset();
			for (int32 Idx = 0; Idx < Sprites.Num(); ++Idx)
			{
				FPaperFlipbookKeyFrame KeyFrame;
				KeyFrame.Sprite = Sprites[Idx];
				KeyFrame.FrameRun = AllFrameRuns[Idx];
				Mutator.KeyFrames.Add(KeyFrame);
			}
		}

		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(Flipbook);
		}
		if (!FNotebookStickRig::SaveAssetPackage(Flipbook))
		{
			return false;
		}

		FString PreviewPath;
		if (!WriteContactSheetPNG(AssetName, AllFramePixels, AllFrameRuns, CanvasW, CanvasH, Pivot, PreviewPath))
		{
			return false;
		}

		OutResult.Flipbook = Flipbook;
		OutResult.PreviewSheetPath = PreviewPath;
		OutResult.SpriteCount = Sprites.Num();
		OutResult.TotalFlipbookFrames = NumFrames;
		OutResult.CanvasWidth = CanvasW;
		OutResult.CanvasHeight = CanvasH;
		OutResult.DurationSeconds = static_cast<float>(NumFrames) / FMath::Max(FramesPerSecond, 1.0f);

		UE_LOG(
			LogTemp,
			Display,
			TEXT("Baked %s: %d sprites, %d flipbook frames, %.3fs @ %.1f FPS, canvas %dx%d -> %s"),
			*AssetName,
			OutResult.SpriteCount,
			OutResult.TotalFlipbookFrames,
			OutResult.DurationSeconds,
			FramesPerSecond,
			OutResult.CanvasWidth,
			OutResult.CanvasHeight,
			*OutResult.PreviewSheetPath);

		return true;
	}

	float HashNoise01(int32 SeedA, int32 SeedB)
	{
		uint32 H = static_cast<uint32>(SeedA) * 747796405u + static_cast<uint32>(SeedB) * 2891336453u + 97u;
		H ^= H >> 16;
		H *= 2246822519u;
		H ^= H >> 13;
		return static_cast<float>(H & 0xFFFFu) / 65535.0f;
	}
}

bool FNotebookStickRig::BakeSlashCrescent(UMaterialInterface* SpriteMaterial, FStickBakeResult& OutResult)
{
	constexpr int32 CanvasW = 256;
	constexpr int32 CanvasH = 256;
	const FVector2D Pivot(128.0f, 128.0f);
	constexpr int32 NumFrames = 6;

	const FVector2D ArcOrigin(96.0f, 128.0f);
	const float OuterRadius = 112.0f;

	TArray<TArray<FColor>> AllFramePixels;
	AllFramePixels.Reserve(NumFrames);

	for (int32 FrameIdx = 0; FrameIdx < NumFrames; ++FrameIdx)
	{
		TArray<FColor> Pixels;
		Pixels.Init(FColor(0, 0, 0, 0), CanvasW * CanvasH);

		const float LifeT = static_cast<float>(FrameIdx) / static_cast<float>(NumFrames - 1);
		const float StartDeg = FMath::Lerp(-80.0f, 8.0f, FMath::Pow(LifeT, 1.3f));
		const float EndDeg = (FrameIdx == 0) ? 22.0f : FMath::Lerp(76.0f, 92.0f, LifeT);
		const float MaxWidth = (FrameIdx == 0) ? 14.0f
			: (FrameIdx == 1) ? 22.0f
			: FMath::Lerp(20.0f, 6.0f, (LifeT - 0.2f) / 0.8f);
		const float FrameOpacity = (FrameIdx <= 2) ? 1.0f : FMath::Lerp(0.88f, 0.35f, (LifeT - 0.4f) / 0.6f);

		for (int32 Y = 0; Y < CanvasH; ++Y)
		{
			for (int32 X = 0; X < CanvasW; ++X)
			{
				const FVector2D Pt(static_cast<float>(X) + 0.5f, static_cast<float>(Y) + 0.5f);
				const FVector2D Rel = Pt - ArcOrigin;
				const float Dist = Rel.Size();
				if (Dist < 36.0f || Dist > OuterRadius + 24.0f)
				{
					continue;
				}

				const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(-Rel.Y, Rel.X));
				const float Span = FMath::Max(EndDeg - StartDeg, 1.0f);
				const float ArcT = (AngleDeg - StartDeg) / Span;
				if (ArcT < 0.0f || ArcT > 1.0f)
				{
					continue;
				}

				const float Taper = FMath::Pow(FMath::Sin(ArcT * PI), 0.75f) * FMath::Lerp(0.42f, 1.25f, ArcT);
				const float LocalHalfWidth = MaxWidth * Taper * 0.5f;
				const float MidRadius = OuterRadius - LocalHalfWidth * 0.45f;
				const float RadialDist = FMath::Abs(Dist - MidRadius);

				float WhiskerCov = 0.0f;
				if (FrameIdx >= 1 && FrameIdx <= 4 && ArcT > 0.15f && ArcT < 0.92f)
				{
					const float WhiskerRadius = OuterRadius + 9.0f + FrameIdx * 2.5f;
					const float WhiskerDist = FMath::Abs(Dist - WhiskerRadius);
					const float WhiskerHalfW = 1.6f * FMath::Sin(ArcT * PI) * (1.0f - LifeT * 0.5f);
					WhiskerCov = CoverageInside(WhiskerDist, WhiskerHalfW);
				}

				const float MainCov = CoverageInside(RadialDist, LocalHalfWidth);
				const float TotalCov = FMath::Max(MainCov, WhiskerCov);
				if (TotalCov <= 0.02f)
				{
					continue;
				}

				FColor PixelColor(10, 10, 10, 255);
				if (WhiskerCov > MainCov)
				{
					PixelColor = FColor(17, 24, 39, 255);
				}
				else if (RadialDist < LocalHalfWidth * 0.72f && LocalHalfWidth > 2.6f)
				{
					if (RadialDist < LocalHalfWidth * 0.34f && ArcT > 0.38f && FrameIdx <= 2)
					{
						PixelColor = FColor(147, 197, 253, 255);
					}
					else
					{
						PixelColor = FColor(30, 64, 175, 255);
					}
				}

				PixelColor.A = static_cast<uint8>(FMath::Clamp(TotalCov * FrameOpacity * 255.0f, 0.0f, 255.0f));
				Pixels[Y * CanvasW + X] = PixelColor;
			}
		}

		AllFramePixels.Add(MoveTemp(Pixels));
	}

	return BakePixelFramesFlipbook(
		TEXT("FB_SlashCrescent"),
		TEXT("/Game/Art/VFX"),
		CanvasW,
		CanvasH,
		Pivot,
		24.0f,
		MoveTemp(AllFramePixels),
		SpriteMaterial,
		OutResult);
}

bool FNotebookStickRig::BakeGiantBladeVFX(
	UMaterialInterface* SpriteMaterial,
	TArray<FStickBakeResult>& OutResults)
{
	OutResults.Reset();
	const FString RootVFX = TEXT("/Game/Art/VFX");

	// 1. FB_GiantBlade_Blade (256x512, tip pivot at (128, 480); white-cyan luminance so runtime tints Blue -> Black -> Fade cleanly)
	{
		constexpr int32 W = 256;
		constexpr int32 H = 512;
		const FVector2D Pivot(128.0f, 480.0f);
		TArray<FColor> Pixels;
		Pixels.Init(FColor(0, 0, 0, 0), W * H);

		for (int32 Y = 136; Y <= 484; ++Y)
		{
			const float Py = static_cast<float>(Y) + 0.5f;
			float HalfWidth = 36.0f;
			if (Py > 395.0f)
			{
				const float TipT = FMath::Clamp((Py - 395.0f) / 85.0f, 0.0f, 1.0f);
				HalfWidth = 36.0f * (1.0f - FMath::Pow(TipT, 1.15f));
			}
			else if (Py < 165.0f)
			{
				HalfWidth = FMath::Lerp(30.0f, 36.0f, (Py - 136.0f) / 29.0f);
			}

			for (int32 X = 64; X < 192; ++X)
			{
				const float Dx = FMath::Abs((static_cast<float>(X) + 0.5f) - 128.0f);
				const float OuterCov = CoverageInside(Dx, HalfWidth + 4.5f);
				if (OuterCov <= 0.02f)
				{
					continue;
				}

				// Soft glow + bright core + crisp ink edge (strictly blue/white/black tintable, zero purple)
				const float InnerNorm = Dx / FMath::Max(HalfWidth, 1.0f);
				FColor Color;
				if (Dx <= HalfWidth * 0.42f)
				{
					Color = FColor(235, 248, 255, 255); // Ice-white energy core
				}
				else if (Dx <= HalfWidth * 0.88f)
				{
					Color = FColor(165, 212, 255, 255); // High-value tintable cobalt carrier
				}
				else
				{
					Color = FColor(18, 28, 48, 255); // Deep ink-blue outline
				}
				const float AlphaScale = (InnerNorm > 1.0f) ? OuterCov * 0.7f : OuterCov;
				Color.A = static_cast<uint8>(FMath::Clamp(AlphaScale * 255.0f, 0.0f, 255.0f));
				Pixels[Y * W + X] = Color;
			}
		}

		TArray<TArray<FColor>> Frames;
		Frames.Add(MoveTemp(Pixels));
		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_GiantBlade_Blade"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 2. FB_GiantBlade_Hilt (256x512, matching pivot (128, 480), jet black ink guard & wrapped handle)
	{
		constexpr int32 W = 256;
		constexpr int32 H = 512;
		const FVector2D Pivot(128.0f, 480.0f);
		FStickCanvas Canvas(W, H, Pivot);
		// Pose coordinates: Pivot (0, 0) = tip, +Y is UP toward top of screen -> guard at Y = +336, pommel at Y = +456
		const FColor BlackInk(10, 10, 10, 255);
		const FColor SteelInk(38, 42, 48, 255);

		// Swept diamond tsuba/crossguard
		Canvas.DrawCapsule(FVector2D(-72.0f, 352.0f), FVector2D(0.0f, 336.0f), 8.0f, 18.0f, BlackInk);
		Canvas.DrawCapsule(FVector2D(0.0f, 336.0f), FVector2D(72.0f, 352.0f), 18.0f, 8.0f, BlackInk);
		Canvas.DrawCapsule(FVector2D(-46.0f, 336.0f), FVector2D(46.0f, 336.0f), 10.0f, 10.0f, SteelInk);
		// Heavy wrapped grip + pommel cap
		Canvas.DrawCapsule(FVector2D(0.0f, 342.0f), FVector2D(0.0f, 444.0f), 20.0f, 18.0f, BlackInk);
		for (int32 Step = 0; Step < 6; ++Step)
		{
			const float YLo = 352.0f + Step * 14.0f;
			Canvas.DrawCapsule(FVector2D(-9.0f, YLo), FVector2D(9.0f, YLo + 9.0f), 3.0f, 3.0f, SteelInk);
		}
		Canvas.DrawCapsule(FVector2D(-16.0f, 448.0f), FVector2D(16.0f, 448.0f), 16.0f, 16.0f, BlackInk);

		TArray<TArray<FColor>> Frames;
		Frames.Add(MoveTemp(Canvas.Pixels));
		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_GiantBlade_Hilt"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 3. FB_InkWindRing (256x256, 8 frames @ 24 FPS, swirling cast wind rings in black & cobalt blue)
	{
		constexpr int32 W = 256;
		constexpr int32 H = 256;
		const FVector2D Pivot(128.0f, 128.0f);
		constexpr int32 NumFrames = 8;
		TArray<TArray<FColor>> Frames;
		Frames.Reserve(NumFrames);

		for (int32 F = 0; F < NumFrames; ++F)
		{
			TArray<FColor> Pixels;
			Pixels.Init(FColor(0, 0, 0, 0), W * H);
			const float Phase = (static_cast<float>(F) / static_cast<float>(NumFrames)) * 2.0f * PI;

			for (int32 Y = 0; Y < H; ++Y)
			{
				for (int32 X = 0; X < W; ++X)
				{
					const FVector2D Rel(static_cast<float>(X) + 0.5f - Pivot.X, static_cast<float>(Y) + 0.5f - Pivot.Y);
					const float R = Rel.Size();
					if (R < 34.0f || R > 124.0f)
					{
						continue;
					}

					const float Ang = FMath::Atan2(Rel.Y, Rel.X);
					float BestCov = 0.0f;
					bool bBlueBand = false;

					for (int32 Band = 0; Band < 3; ++Band)
					{
						const float BandR = 54.0f + Band * 26.0f + 5.0f * FMath::Sin(Ang * 2.0f + Phase + Band);
						const float ArcMask = 0.5f + 0.5f * FMath::Sin(Ang * 2.0f - Phase * (1.0f + Band * 0.5f) + Band * 2.1f);
						if (ArcMask > 0.25f)
						{
							const float HalfT = (Band == 1 ? 3.8f : 2.6f) * FMath::Clamp((ArcMask - 0.25f) * 1.35f, 0.0f, 1.0f);
							const float Cov = CoverageInside(FMath::Abs(R - BandR), HalfT);
							if (Cov > BestCov)
							{
								BestCov = Cov;
								bBlueBand = (Band == 1);
							}
						}
					}

					if (BestCov > 0.02f)
					{
						FColor Color = bBlueBand ? FColor(37, 99, 235, 255) : FColor(17, 17, 17, 255);
						Color.A = static_cast<uint8>(FMath::Clamp(BestCov * 230.0f, 0.0f, 255.0f));
						Pixels[Y * W + X] = Color;
					}
				}
			}
			Frames.Add(MoveTemp(Pixels));
		}

		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_InkWindRing"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 4. FB_TelegraphCircle (512x512, 6 frames @ 24 FPS, sketched double circle at Radius 216 px)
	{
		constexpr int32 W = 512;
		constexpr int32 H = 512;
		const FVector2D Pivot(256.0f, 256.0f);
		constexpr int32 NumFrames = 6;
		TArray<TArray<FColor>> Frames;
		Frames.Reserve(NumFrames);

		for (int32 F = 0; F < NumFrames; ++F)
		{
			TArray<FColor> Pixels;
			Pixels.Init(FColor(0, 0, 0, 0), W * H);
			const int32 BoilStep = F / 2;

			for (int32 Y = 0; Y < H; ++Y)
			{
				for (int32 X = 0; X < W; ++X)
				{
					const FVector2D Rel(static_cast<float>(X) + 0.5f - Pivot.X, static_cast<float>(Y) + 0.5f - Pivot.Y);
					const float R = Rel.Size();
					if (R > 236.0f)
					{
						continue;
					}

					const float Ang = FMath::Atan2(Rel.Y, Rel.X);
					const float Wobble1 = 2.6f * FMath::Sin(Ang * 9.0f + BoilStep * 1.9f);
					const float Wobble2 = 3.2f * FMath::Cos(Ang * 7.0f - BoilStep * 2.3f);

					const float OuterCov = CoverageInside(FMath::Abs(R - (216.0f + Wobble1)), 3.2f);
					const float InnerCov = CoverageInside(FMath::Abs(R - (204.0f + Wobble2)), 2.2f);
					const float CrossTick = (R > 192.0f && R < 226.0f && FMath::Abs(FMath::Sin(Ang * 8.0f)) < 0.06f) ? 1.0f : 0.0f;

					const float InkCov = FMath::Max(FMath::Max(OuterCov, InnerCov * 0.85f), CrossTick * 0.8f);
					if (InkCov > 0.02f)
					{
						FColor Color = (InnerCov > OuterCov) ? FColor(30, 64, 175, 255) : FColor(12, 12, 14, 255);
						Color.A = static_cast<uint8>(FMath::Clamp(InkCov * 240.0f, 0.0f, 255.0f));
						Pixels[Y * W + X] = Color;
					}
					else if (R < 204.0f)
					{
						// Soft cobalt ink wash inside telegraph AoE
						const float Wash = FMath::Lerp(0.08f, 0.22f, R / 204.0f);
						Pixels[Y * W + X] = FColor(37, 99, 235, static_cast<uint8>(Wash * 255.0f));
					}
				}
			}
			Frames.Add(MoveTemp(Pixels));
		}

		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_TelegraphCircle"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 5. FB_ScreenSwirl (512x512, 2 frames @ 24 FPS, full-screen 1-2 frame curved ink vortex)
	{
		constexpr int32 W = 512;
		constexpr int32 H = 512;
		const FVector2D Pivot(256.0f, 256.0f);
		constexpr int32 NumFrames = 2;
		TArray<TArray<FColor>> Frames;
		Frames.Reserve(NumFrames);

		for (int32 F = 0; F < NumFrames; ++F)
		{
			TArray<FColor> Pixels;
			Pixels.Init(FColor(0, 0, 0, 0), W * H);
			const float Rot = F * 1.45f;

			for (int32 Y = 0; Y < H; ++Y)
			{
				for (int32 X = 0; X < W; ++X)
				{
					const FVector2D Rel(static_cast<float>(X) + 0.5f - Pivot.X, static_cast<float>(Y) + 0.5f - Pivot.Y);
					const float R = Rel.Size();
					if (R < 26.0f || R > 248.0f)
					{
						continue;
					}

					const float Ang = FMath::Atan2(Rel.Y, Rel.X) + Rot;
					const float PrimarySwirl = FMath::Sin(Ang * 5.0f + R * 0.082f);
					const float CurvedStreak = FMath::Sin(Ang * 9.0f - FMath::Loge(FMath::Max(R, 10.0f)) * 2.8f + F * 0.9f);
					const float SpiralCov = CoverageInside(FMath::Abs(PrimarySwirl), 0.24f);
					const float StreakCov = CoverageInside(FMath::Abs(CurvedStreak), 0.14f) * 0.85f;
					const float EdgeFade = FMath::Clamp((248.0f - R) / 42.0f, 0.0f, 1.0f);
					const float Cov = FMath::Max(SpiralCov * 0.8f, StreakCov) * EdgeFade;

					if (Cov > 0.02f)
					{
						const bool bCobalt = (StreakCov > SpiralCov * 0.7f) || (FMath::Sin(Ang * 3.0f - R * 0.04f) > 0.3f);
						FColor Color = bCobalt ? FColor(59, 130, 246, 255) : FColor(17, 17, 20, 255);
						Color.A = static_cast<uint8>(FMath::Clamp(Cov * 195.0f, 0.0f, 255.0f));
						Pixels[Y * W + X] = Color;
					}
				}
			}
			Frames.Add(MoveTemp(Pixels));
		}

		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_ScreenSwirl"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 6. FB_ShockwaveRing (512x512, 6 frames @ 24 FPS, expanding jagged black & blue shockwave ring)
	{
		constexpr int32 W = 512;
		constexpr int32 H = 512;
		const FVector2D Pivot(256.0f, 256.0f);
		constexpr int32 NumFrames = 6;
		TArray<TArray<FColor>> Frames;
		Frames.Reserve(NumFrames);

		for (int32 F = 0; F < NumFrames; ++F)
		{
			TArray<FColor> Pixels;
			Pixels.Init(FColor(0, 0, 0, 0), W * H);
			const float T = static_cast<float>(F) / static_cast<float>(NumFrames - 1);
			const float RingRadius = FMath::Lerp(68.0f, 232.0f, FMath::Pow(T, 0.65f));
			const float RingHalfWidth = FMath::Lerp(20.0f, 5.0f, T);
			const float Opacity = 1.0f - FMath::Pow(T, 1.8f) * 0.72f;

			for (int32 Y = 0; Y < H; ++Y)
			{
				for (int32 X = 0; X < W; ++X)
				{
					const FVector2D Rel(static_cast<float>(X) + 0.5f - Pivot.X, static_cast<float>(Y) + 0.5f - Pivot.Y);
					const float R = Rel.Size();
					if (R < RingRadius - 42.0f || R > RingRadius + 42.0f)
					{
						continue;
					}

					const float Ang = FMath::Atan2(Rel.Y, Rel.X);
					const float Jagged = 8.0f * FMath::Sin(Ang * 13.0f + F * 1.1f) + 4.0f * FMath::Cos(Ang * 21.0f);
					const float Dist = FMath::Abs(R - (RingRadius + Jagged));
					const float Cov = CoverageInside(Dist, RingHalfWidth);
					if (Cov > 0.02f)
					{
						FColor Color;
						if (Dist < RingHalfWidth * 0.35f)
						{
							Color = FColor(191, 219, 254, 255); // White-blue core shock
						}
						else if (Dist < RingHalfWidth * 0.75f)
						{
							Color = FColor(37, 99, 235, 255); // Cobalt energy
						}
						else
						{
							Color = FColor(10, 10, 10, 255); // Black ink border
						}
						Color.A = static_cast<uint8>(FMath::Clamp(Cov * Opacity * 255.0f, 0.0f, 255.0f));
						Pixels[Y * W + X] = Color;
					}
				}
			}
			Frames.Add(MoveTemp(Pixels));
		}

		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_ShockwaveRing"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 7. FB_InkDebris (64x64, 4 frames @ 24 FPS, angular ink shards & droplets)
	{
		constexpr int32 W = 64;
		constexpr int32 H = 64;
		const FVector2D Pivot(32.0f, 32.0f);
		constexpr int32 NumFrames = 4;
		TArray<TArray<FColor>> Frames;
		Frames.Reserve(NumFrames);

		for (int32 F = 0; F < NumFrames; ++F)
		{
			FStickCanvas Canvas(W, H, Pivot);
			const FColor ShardColor = (F % 2 == 0) ? FColor(10, 10, 10, 255) : FColor(30, 64, 175, 255);
			const float AngleDeg = F * 37.0f;
			const FVector2D D = DirFromDegrees(AngleDeg);
			const FVector2D P(-D.Y, D.X);
			Canvas.DrawCapsule(-D * 14.0f, D * 14.0f, 9.0f, 4.0f, ShardColor);
			Canvas.DrawCapsule(-P * 7.0f, P * 6.0f, 6.0f, 3.0f, FColor(10, 10, 10, 255));
			Canvas.DrawCapsule(D * 18.0f + P * 5.0f, D * 22.0f + P * 7.0f, 4.0f, 2.0f, ShardColor);
			Frames.Add(MoveTemp(Canvas.Pixels));
		}

		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_InkDebris"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 8. FB_DustHaze (256x256, 6 frames @ 24 FPS, expanding billowing ink-wash haze puffs kept safely inside 256x256)
	{
		constexpr int32 W = 256;
		constexpr int32 H = 256;
		const FVector2D Pivot(128.0f, 128.0f);
		constexpr int32 NumFrames = 6;
		TArray<TArray<FColor>> Frames;
		Frames.Reserve(NumFrames);

		for (int32 F = 0; F < NumFrames; ++F)
		{
			TArray<FColor> Pixels;
			Pixels.Init(FColor(0, 0, 0, 0), W * H);
			const float T = static_cast<float>(F) / static_cast<float>(NumFrames - 1);
			const float Spread = FMath::Lerp(34.0f, 70.0f, T);
			const float Opacity = FMath::Lerp(0.55f, 0.16f, T);

			for (int32 Y = 0; Y < H; ++Y)
			{
				for (int32 X = 0; X < W; ++X)
				{
					const FVector2D Rel(static_cast<float>(X) + 0.5f - Pivot.X, static_cast<float>(Y) + 0.5f - Pivot.Y);
					float PuffCov = 0.0f;
					for (int32 Lobe = 0; Lobe < 7; ++Lobe)
					{
						const float LobeAng = (2.0f * PI * Lobe) / 7.0f + F * 0.15f;
						const FVector2D Center(FMath::Cos(LobeAng) * Spread, FMath::Sin(LobeAng) * Spread);
						const float LobeR = 26.0f + (Lobe % 3) * 6.0f + T * 10.0f;
						const float Dist = FVector2D::Distance(Rel, Center);
						const float C = CoverageInside(Dist, LobeR) * (1.0f - FMath::Clamp(Dist / LobeR, 0.0f, 1.0f) * 0.55f);
						PuffCov = FMath::Max(PuffCov, C);
					}

					if (PuffCov > 0.02f)
					{
						const uint8 Alpha = static_cast<uint8>(FMath::Clamp(PuffCov * Opacity * 255.0f, 0.0f, 255.0f));
						Pixels[Y * W + X] = FColor(55, 65, 81, Alpha);
					}
				}
			}
			Frames.Add(MoveTemp(Pixels));
		}

		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_DustHaze"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	// 9. FB_InkCraterStain (512x512, 1 frame @ 24 FPS, persistent jagged ink crater stain + round splatters on paper)
	{
		constexpr int32 W = 512;
		constexpr int32 H = 512;
		const FVector2D Pivot(256.0f, 256.0f);
		TArray<FColor> Pixels;
		Pixels.Init(FColor(0, 0, 0, 0), W * H);

		struct FSplatDot { FVector2D Pos; float Radius; };
		TArray<FSplatDot> Splats;
		for (int32 i = 0; i < 36; ++i)
		{
			const float Ang = HashNoise01(i, 11) * 2.0f * PI;
			const float Dist = FMath::Lerp(75.0f, 212.0f, HashNoise01(i, 23));
			const float Rad = FMath::Lerp(3.0f, 9.5f, HashNoise01(i, 37));
			Splats.Add({ FVector2D(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist), Rad });
		}

		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				const FVector2D Rel(static_cast<float>(X) + 0.5f - Pivot.X, static_cast<float>(Y) + 0.5f - Pivot.Y);
				const float R = Rel.Size();
				if (R > 232.0f)
				{
					continue;
				}

				const float Ang = FMath::Atan2(Rel.Y, Rel.X);
				const float Crack = FMath::Pow(FMath::Abs(FMath::Sin(Ang * 11.0f + FMath::Cos(Ang * 5.0f))), 10.0f);
				const float CoreR = 46.0f + 16.0f * FMath::Sin(Ang * 6.0f) + Crack * 122.0f;
				const float CoreCov = CoverageInside(R, CoreR);
				const float OuterRing = CoverageInside(FMath::Abs(R - (142.0f + 18.0f * FMath::Cos(Ang * 7.0f))), 2.6f) * 0.55f;

				float SplatCov = 0.0f;
				for (const FSplatDot& Dot : Splats)
				{
					SplatCov = FMath::Max(SplatCov, CoverageInside(FVector2D::Distance(Rel, Dot.Pos), Dot.Radius));
				}

				const float Cov = FMath::Max(CoreCov, FMath::Max(OuterRing, SplatCov * 0.85f));
				if (Cov > 0.02f)
				{
					FColor Color = (R < 52.0f) ? FColor(10, 10, 12, 255) : FColor(20, 32, 68, 255);
					const float EdgeFade = (R > 165.0f) ? FMath::Clamp((232.0f - R) / 67.0f, 0.0f, 1.0f) : 0.88f;
					Color.A = static_cast<uint8>(FMath::Clamp(Cov * EdgeFade * 225.0f, 0.0f, 255.0f));
					Pixels[Y * W + X] = Color;
				}
			}
		}

		TArray<TArray<FColor>> Frames;
		Frames.Add(MoveTemp(Pixels));
		FStickBakeResult Result;
		if (!BakePixelFramesFlipbook(TEXT("FB_InkCraterStain"), RootVFX, W, H, Pivot, 24.0f, MoveTemp(Frames), SpriteMaterial, Result))
		{
			return false;
		}
		OutResults.Add(Result);
	}

	return true;
}

#endif
