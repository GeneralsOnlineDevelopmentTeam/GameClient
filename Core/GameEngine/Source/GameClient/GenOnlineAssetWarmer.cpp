#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GenOnlineAssetWarmer.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>

namespace
{

struct DiskRead
{
	std::string path;
	UnsignedInt offset;
	UnsignedInt size;
};

// Archives can be larger than 2 GB, which the offset of fseek cannot reach on Windows.
bool seekTo(FILE *file, UnsignedInt offset)
{
#if defined(_WIN32)
	return _fseeki64(file, offset, SEEK_SET) == 0;
#else
	return fseeko(file, offset, SEEK_SET) == 0;
#endif
}

// Reading the bytes leaves them in the cache of the operating system, so the parse on the main thread does not wait for the disk.
class DiskReader
{
public:
	~DiskReader()
	{
		stop();
	}

	UnsignedInt submit(DiskRead read)
	{
		if (!m_thread.joinable())
		{
			m_thread = std::thread(&DiskReader::run, this);
		}
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_reads.push_back(std::move(read));
		}
		m_wake.notify_one();
		return ++m_submitted;
	}

	// Reads finish in the order they were submitted, so every read up to this count is done.
	UnsignedInt completed() const
	{
		return m_completed.load(std::memory_order_acquire);
	}

	UnsignedInt submitted() const
	{
		return m_submitted;
	}

	void stop()
	{
		if (m_thread.joinable())
		{
			{
				std::lock_guard<std::mutex> lock(m_mutex);
				m_stop = true;
			}
			m_wake.notify_one();
			m_thread.join();
		}
		m_stop = false;
		m_reads.clear();
		m_submitted = 0;
		m_completed.store(0, std::memory_order_release);
	}

private:
	void run()
	{
		std::vector<char> buffer(256 * 1024);
		FILE* file = nullptr;
		std::string openPath;
		for (;;)
		{
			DiskRead read;
			{
				std::unique_lock<std::mutex> lock(m_mutex);
				m_wake.wait(lock, [this] { return m_stop || !m_reads.empty(); });
				if (m_stop)
				{
					break;
				}
				read = std::move(m_reads.front());
				m_reads.pop_front();
			}

			if (read.path != openPath)
			{
				if (file != nullptr)
				{
					fclose(file);
				}
				file = fopen(read.path.c_str(), "rb");
				openPath = read.path;
			}
			if (file != nullptr && seekTo(file, read.offset))
			{
				size_t remaining = read.size;
				while (remaining > 0)
				{
					const size_t got = fread(buffer.data(), 1, std::min(remaining, buffer.size()), file);
					if (got == 0)
					{
						break;
					}
					remaining -= got;
				}
			}
			m_completed.fetch_add(1, std::memory_order_release);
		}
		if (file != nullptr)
		{
			fclose(file);
		}
	}

	std::thread m_thread;
	std::mutex m_mutex;
	std::condition_variable m_wake;
	std::deque<DiskRead> m_reads;
	Bool m_stop = false;
	UnsignedInt m_submitted = 0;
	std::atomic<UnsignedInt> m_completed { 0 };
};

DiskReader s_reader;
GenOnlineAssetWarmer::AssetCollector s_collector = nullptr;
GenOnlineAssetWarmer::AssetLoader s_loader = nullptr;
Bool s_active = false;
std::deque<const ThingTemplate*> s_requests;
std::deque<const ThingTemplate*> s_background;
std::unordered_set<const ThingTemplate*> s_queued;
std::unordered_set<std::string> s_readFiles;
std::unordered_set<std::string> s_loadedAssets;
const ThingTemplate* s_current = nullptr;
UnsignedInt s_currentTicket = 0;
std::vector<std::pair<AsciiString, Bool> > s_currentAssets;
size_t s_currentAsset = 0;

Bool isRunning()
{
	return s_active && TheGameLogic != nullptr && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
}

std::string lowerCase(const AsciiString& name)
{
	std::string lower(name.str());
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return lower;
}

void requestBehind(const ThingTemplate* thingTemplate)
{
	if (thingTemplate != nullptr && s_queued.insert(thingTemplate).second)
	{
		s_requests.push_back(thingTemplate);
	}
}

// A unit fires its projectiles only after it appears, so they follow it in the queue.
void requestProjectiles(const ThingTemplate* thingTemplate)
{
	const WeaponTemplateSetVector& sets = thingTemplate->getWeaponTemplateSets();
	for (WeaponTemplateSetVector::const_iterator set = sets.begin(); set != sets.end(); ++set)
	{
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const WeaponTemplate* weapon = set->getNth(static_cast<WeaponSlotType>(slot));
			if (weapon != nullptr)
			{
				requestBehind(weapon->getProjectileTemplate());
			}
		}
	}
}

const ThingTemplate* takeNext()
{
	if (!s_requests.empty())
	{
		const ThingTemplate* next = s_requests.front();
		s_requests.pop_front();
		return next;
	}
	while (!s_background.empty())
	{
		const ThingTemplate* next = s_background.front();
		s_background.pop_front();
		if (s_queued.insert(next).second)
		{
			return next;
		}
	}
	return nullptr;
}

// Lists the models and animations of a thing that are not loaded yet and the files that are not read yet.
void collectNewAssets(const ThingTemplate* thingTemplate, std::vector<std::pair<AsciiString, Bool> >& assets, std::vector<AsciiString>& newFiles)
{
	std::vector<AsciiString> models;
	std::vector<AsciiString> animations;
	std::vector<AsciiString> files;
	s_collector(thingTemplate, models, animations, files);

	for (std::vector<AsciiString>::const_iterator model = models.begin(); model != models.end(); ++model)
	{
		if (s_loadedAssets.insert("m:" + lowerCase(*model)).second)
		{
			assets.push_back(std::make_pair(*model, FALSE));
		}
	}
	for (std::vector<AsciiString>::const_iterator animation = animations.begin(); animation != animations.end(); ++animation)
	{
		if (s_loadedAssets.insert("a:" + lowerCase(*animation)).second)
		{
			assets.push_back(std::make_pair(*animation, TRUE));
		}
	}
	for (std::vector<AsciiString>::const_iterator file = files.begin(); file != files.end(); ++file)
	{
		if (s_readFiles.insert(lowerCase(*file)).second)
		{
			newFiles.push_back(*file);
		}
	}
}

void beginReading(const ThingTemplate* thingTemplate)
{
	std::vector<AsciiString> files;
	s_currentAssets.clear();
	s_currentAsset = 0;
	collectNewAssets(thingTemplate, s_currentAssets, files);

	for (std::vector<AsciiString>::const_iterator file = files.begin(); file != files.end(); ++file)
	{
		AsciiString archivedName = W3D_DIR_PATH;
		archivedName.concat(*file);
		AsciiString diskPath;
		UnsignedInt offset = 0;
		UnsignedInt size = 0;
		if (TheArchiveFileSystem != nullptr && TheArchiveFileSystem->findFileOnDisk(archivedName, &diskPath, &offset, &size))
		{
			s_reader.submit(DiskRead { diskPath.str(), offset, size });
		}
	}
	s_current = thingTemplate;
	s_currentTicket = s_reader.submitted();
}

}

void GenOnlineAssetWarmer::setDevice(AssetCollector collector, AssetLoader loader)
{
	s_collector = collector;
	s_loader = loader;
}

void GenOnlineAssetWarmer::startGame()
{
	s_reader.stop();
	s_requests.clear();
	s_background.clear();
	s_queued.clear();
	s_readFiles.clear();
	s_loadedAssets.clear();
	s_current = nullptr;
	s_currentAssets.clear();
	s_currentAsset = 0;
	s_active = s_collector != nullptr && s_loader != nullptr && TheGlobalData != nullptr && !TheGlobalData->m_headless;
	if (!s_active)
	{
		return;
	}

	std::vector<AsciiString> sides;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player* player = ThePlayerList->getNthPlayer(i);
		if (player != nullptr && !player->getSide().isEmpty() && std::find(sides.begin(), sides.end(), player->getSide()) == sides.end())
		{
			sides.push_back(player->getSide());
		}
	}

	std::vector<const ThingTemplate*> structures;
	std::vector<const ThingTemplate*> others;
	for (const ThingTemplate* thingTemplate = TheThingFactory->firstTemplate(); thingTemplate != nullptr; thingTemplate = thingTemplate->friend_getNextTemplate())
	{
		if (thingTemplate->getBuildable() == BSTATUS_NO || thingTemplate->friend_getBuildCost() <= 0)
		{
			continue;
		}
		if (std::find(sides.begin(), sides.end(), thingTemplate->getDefaultOwningSide()) == sides.end())
		{
			continue;
		}
		(thingTemplate->isKindOf(KINDOF_STRUCTURE) ? structures : others).push_back(thingTemplate);
	}

	// Structures go first, because a structure appears the moment it is ordered and gives no time to load it.
	// Cheap things go first within each group, because they are the ones built early.
	const auto cheaper = [](const ThingTemplate* a, const ThingTemplate* b) { return a->friend_getBuildCost() < b->friend_getBuildCost(); };
	std::stable_sort(structures.begin(), structures.end(), cheaper);
	std::stable_sort(others.begin(), others.end(), cheaper);
	s_background.assign(structures.begin(), structures.end());
	s_background.insert(s_background.end(), others.begin(), others.end());

	// An AI player places its first structure on the first logic frame, before the warmer gets a frame, so the cheapest structures load during the loading screen.
	const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
	while (!s_background.empty() && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(300))
	{
		const ThingTemplate* thingTemplate = s_background.front();
		s_background.pop_front();
		s_queued.insert(thingTemplate);
		std::vector<std::pair<AsciiString, Bool> > assets;
		std::vector<AsciiString> files;
		collectNewAssets(thingTemplate, assets, files);
		for (std::vector<std::pair<AsciiString, Bool> >::const_iterator asset = assets.begin(); asset != assets.end(); ++asset)
		{
			s_loader(asset->first, asset->second);
		}
	}
}

void GenOnlineAssetWarmer::request(const ThingTemplate* thingTemplate)
{
	if (!s_active || thingTemplate == nullptr || !s_queued.insert(thingTemplate).second)
	{
		return;
	}
	s_requests.push_front(thingTemplate);
}

void GenOnlineAssetWarmer::update()
{
	if (!isRunning())
	{
		return;
	}

	if (s_current != nullptr)
	{
		if (s_reader.completed() < s_currentTicket)
		{
			return;
		}
		// One model can take several milliseconds to parse, so a frame stops parsing once its budget is spent.
		const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
		while (s_currentAsset < s_currentAssets.size())
		{
			s_loader(s_currentAssets[s_currentAsset].first, s_currentAssets[s_currentAsset].second);
			++s_currentAsset;
			if (std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(2))
			{
				return;
			}
		}
		requestProjectiles(s_current);
		s_current = nullptr;
		return;
	}

	const ThingTemplate* next = takeNext();
	if (next != nullptr)
	{
		beginReading(next);
	}
}
