#include "ShooterEditorUtils.h"
#include "Animation/BlendSpace.h"

bool UShooterEditorUtils::ResampleBlendSpace(UBlendSpace* BlendSpace)
{
#if WITH_EDITOR
	if (BlendSpace == nullptr)
	{
		return false;
	}
	BlendSpace->Modify();
	BlendSpace->ResampleData();
	BlendSpace->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}
