#include "W3DDevice/GameClient/GenOnlineW3DAssetFiles.h"

#include "Common/ThingTemplate.h"
#include "GameClient/GenOnlineAssetWarmer.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/hanim.h"

#include <cstring>

namespace
{

void addOnce(std::vector<AsciiString>& names, const AsciiString& name)
{
	for (std::vector<AsciiString>::const_iterator it = names.begin(); it != names.end(); ++it)
	{
		if (it->compareNoCase(name) == 0)
		{
			return;
		}
	}
	names.push_back(name);
}

void collectW3DAssetFiles(const ThingTemplate* thingTemplate, std::vector<AsciiString>& models, std::vector<AsciiString>& animations, std::vector<AsciiString>& files)
{
	const ModuleInfo& drawModules = thingTemplate->getDrawModuleInfo();
	for (Int i = 0; i < drawModules.getCount(); ++i)
	{
		const ModuleData* data = drawModules.getNthData(i);
		const W3DModelDrawModuleData* modelData = data != nullptr ? data->getAsW3DModelDrawModuleData() : nullptr;
		if (modelData == nullptr)
		{
			continue;
		}
		for (ModelConditionVector::const_iterator state = modelData->m_conditionStates.begin(); state != modelData->m_conditionStates.end(); ++state)
		{
			AsciiString file;
			if (!state->m_modelName.isEmpty())
			{
				addOnce(models, state->m_modelName);
				file.format("%s.w3d", state->m_modelName.str());
				addOnce(files, file);
			}
			for (W3DAnimationVector::const_iterator animation = state->m_animations.begin(); animation != state->m_animations.end(); ++animation)
			{
				// The asset manager loads an animation named skeleton.animation from the file named after the part behind the dot.
				addOnce(animations, animation->getName());
				const char* dot = strchr(animation->getName().str(), '.');
				if (dot != nullptr && dot[1] != '\0')
				{
					file.format("%s.w3d", dot + 1);
					addOnce(files, file);
				}
			}
		}
	}
}

void loadW3DAsset(const AsciiString& name, Bool animation)
{
	if (W3DDisplay::m_assetManager == nullptr)
	{
		return;
	}
	if (animation)
	{
		// Get_HAnim loads the animation only when the asset manager does not hold it yet.
		HAnimClass* handle = W3DDisplay::m_assetManager->Get_HAnim(name.str());
		if (handle != nullptr)
		{
			handle->Release_Ref();
		}
		return;
	}
	AsciiString file;
	file.format("%s.w3d", name.str());
	W3DDisplay::m_assetManager->Load_3D_Assets(file.str());
}

}

void GenOnlineRegisterW3DAssetFiles()
{
	GenOnlineAssetWarmer::setDevice(&collectW3DAssetFiles, &loadW3DAsset);
}
