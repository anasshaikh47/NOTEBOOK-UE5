#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "NotebookAssetGenCommandlet.generated.h"

UCLASS()
class NOTEBOOK_API UNotebookAssetGenCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UNotebookAssetGenCommandlet();

	virtual int32 Main(const FString& Params) override;
};
