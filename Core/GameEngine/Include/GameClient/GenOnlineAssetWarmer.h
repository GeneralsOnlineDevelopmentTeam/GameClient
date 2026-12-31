#pragma once

#include "Common/AsciiString.h"

#include <vector>

class ThingTemplate;

/// Loads the models of things before their first object appears, so the first object does not stall a logic frame.
/// A worker thread reads the model files from disk and the main thread parses them outside the logic update.
/// It changes no game state, because a model loads the same whenever it loads.
namespace GenOnlineAssetWarmer
{
	/// Lists the models and animations a thing can show and the W3D files they live in.
	typedef void (*AssetCollector)(const ThingTemplate* thingTemplate, std::vector<AsciiString>& models, std::vector<AsciiString>& animations, std::vector<AsciiString>& files);

	/// Loads one model or animation unless the asset manager holds it already.
	typedef void (*AssetLoader)(const AsciiString& name, Bool animation);

	/// The display device registers how it finds and loads the assets of a thing.
	void setDevice(AssetCollector collector, AssetLoader loader);

	/// Clears the queues of the last match, lists the buildable things of the sides in play for loading in the background
	/// and loads the cheapest structures right away within a time budget.
	void startGame();

	/// Puts a thing that is about to appear ahead of the background list.
	void request(const ThingTemplate* thingTemplate);

	/// Parses the assets of the thing whose files are read within a small time budget, then starts reading the next thing.
	void update();
}
