/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

//////// BIGFileSystem.cpp ///////////////////////////
// Bryan Cleveland, August 2002
/////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "Common/BIGFileSystem.h"

#include "Common/AudioAffect.h"
#include "Common/ArchiveFile.h"
#include "Common/file.h"
#include "Common/GameAudio.h"
#include "Common/GameMemory.h"
#include "Common/LocalFileSystem.h"
#if defined(GENONLINE)
#include "../GenOnlineInclude.h"
#include "../GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineGameFolder.h"
#endif

#if RTS_ZEROHOUR
#include "Common/Registry.h"
#endif

#include "Utility/endian_compat.h"

#include <cstdio>
#include <vector>


static const char BIGFileIdentifier[] = { 'B', 'I', 'G', 'F' };

struct BIGFileHeader {
	char identifier[sizeof(BIGFileIdentifier)];
	UnsignedInt archiveFileSize; // little endian, retail reads it as Int so 2 GB max
	UnsignedInt numFiles; // big endian
	UnsignedInt firstEntryOffset; // big endian
};

struct BIGFileEntryHeader {
	UnsignedInt fileOffset; // big endian
	UnsignedInt fileSize; // big endian
};

static_assert(sizeof(BIGFileHeader) == 16, "Incorrect BIG header size");
static_assert(sizeof(BIGFileEntryHeader) == 8, "Incorrect BIG entry header size");

// Returns the length of the string, or -1 if it is truncated or does not fit the buffer.
static Int readNullTerminatedString(File *fp, char *buffer, Int bufferSize) {
	for (Int i = 0; i < bufferSize; ++i) {
		if (fp->read(buffer + i, 1) != 1) {
			return -1;
		}
		if (buffer[i] == 0) {
			return i;
		}
	}
	return -1;
}

BIGFileSystem::BIGFileSystem() : ArchiveFileSystem() {
}

BIGFileSystem::~BIGFileSystem() {
}

void BIGFileSystem::init() {
	DEBUG_ASSERTCRASH(TheLocalFileSystem != nullptr, ("TheLocalFileSystem must be initialized before TheArchiveFileSystem."));
	if (TheLocalFileSystem == nullptr) {
		return;
	}

	if (TheGlobalData != nullptr)
	{
		const std::vector<AsciiString>& modPaths = TheGlobalData->m_modPaths;
		for (std::vector<AsciiString>::const_iterator it = modPaths.begin(); it != modPaths.end(); ++it)
		{
			if (isPathSeparator(it->back()))
			{
#if defined(GENONLINE)
				if (!loadArchiveFilesFromDirectory(*it, "*.big", TRUE))
#else
				if (!loadArchiveFilesFromDirectory(*it, "*.big"))
#endif
				{
					DEBUG_LOG(("Mod dir '%s' has no .big files.", it->str()));
				}
			}
			else
			{
#if defined(GENONLINE)
				loadArchiveFile(*it, getNextModPriority());
#else
				loadArchiveFile(*it);
#endif
			}
		}
	}

	loadArchiveFilesFromDirectory("", "*.big");

	// TheSuperHackers @feature CryoTheRenegade 17/10/2026 Load the -dataDir folders in the listed order.
	// Files in the working directory take priority over those in any -dataDir folder, and earlier folders take priority over later ones.
	if (TheGlobalData != nullptr)
	{
		const std::vector<AsciiString>& dataDirs = TheGlobalData->m_dataDirs;
		for (std::vector<AsciiString>::const_iterator it = dataDirs.begin(); it != dataDirs.end(); ++it)
		{
			if (!loadArchiveFilesFromDirectory(*it, "*.big"))
			{
				DEBUG_LOG(("Data dir '%s' has no .big files. Skipping it.", it->str()));
			}
		}
	}

#if RTS_ZEROHOUR
    // load original Generals assets
#if defined(GENONLINE)
    // GenOnline @bugfix arcticdolphin 02/12/2026 Only complete retail Generals data is mounted, so a stale or merged folder is skipped.
    std::string ansi;
    const char* source = nullptr;
    const int index = GenOnlineGameFolder::FindGeneralsFolderForZeroHour(ansi, source);
    if (index == 0) {
      // The scan skips ZH_Generals, so it is mounted here. Mounting the Generals install as well would only add its mods.
      m_generalsBaseSource = "ZH_Generals folder";
      if (!loadArchiveFilesFromDirectory("ZH_Generals\\", "*.big"))
        NetworkLog(ELogVerbosity::LOG_RELEASE, "Generals folder ZH_Generals mounted no archives");
    } else if (index > 0) {
      m_generalsBaseSource.format("Generals folder from %s %s", source, ansi.c_str());
      // The file search appends the mask to the folder as is, so the folder needs its own trailing separator.
      if (!ansi.empty() && ansi.back() != '\\' && ansi.back() != '/')
        ansi += '\\';
      if (!loadArchiveFilesFromDirectory(AsciiString(ansi.c_str()), "*.big"))
        NetworkLog(ELogVerbosity::LOG_RELEASE, "Generals folder %s mounted no archives", ansi.c_str());
    }
#else
    AsciiString installPath;
    GetStringFromGeneralsRegistry("", "InstallPath", installPath );
    if (!installPath.isEmpty())
      loadArchiveFilesFromDirectory(installPath, "*.big");
#endif
#endif
}

void BIGFileSystem::reset() {
}

void BIGFileSystem::update() {
}

void BIGFileSystem::postProcessLoad() {
}

#if defined(GENONLINE)
ArchiveFile * BIGFileSystem::openArchiveFile(const Char *filename, ArchivePathFilter includePath) {
#else
ArchiveFile * BIGFileSystem::openArchiveFile(const Char *filename) {
#endif
	File *fp = TheLocalFileSystem->openFile(filename, File::READ | File::BINARY);
	AsciiString archiveFileName;
	archiveFileName = filename;
	archiveFileName.toLower();
	UnsignedInt archiveFileSize = 0;
	UnsignedInt numLittleFiles = 0;
	BIGFileHeader header;

	DEBUG_LOG(("BIGFileSystem::openArchiveFile - opening BIG file %s", filename));

	if (fp == nullptr) {
		DEBUG_CRASH(("Could not open archive file %s for parsing", filename));
		return nullptr;
	}

	AsciiString asciibuf;
	char buffer[_MAX_PATH];
	if (fp->read(&header, sizeof(header)) != sizeof(header) || memcmp(header.identifier, BIGFileIdentifier, sizeof(BIGFileIdentifier)) != 0) {
		DEBUG_CRASH(("Error reading BIG file header in file %s", filename));
		fp->close();
		fp = nullptr;
		return nullptr;
	}

	archiveFileSize = letoh(header.archiveFileSize);
	numLittleFiles = betoh(header.numFiles);

	DEBUG_LOG(("BIGFileSystem::openArchiveFile - size of archive file is %u bytes", archiveFileSize));

//	char t;

	DEBUG_LOG(("BIGFileSystem::openArchiveFile - %u are contained in archive", numLittleFiles));
//	for (Int i = 0; i < 2; ++i) {
//		t = buffer[i];
//		buffer[i] = buffer[(4-i)-1];
//		buffer[(4-i)-1] = t;
//	}

	// read in each directory listing.
	ArchivedFileInfo fileInfo;
	ArchiveFile *archiveFile = NEW ArchiveFile(filename, AsciiString::TheEmptyString);

	Bool corrupt = FALSE;
	for (UnsignedInt i = 0; i < numLittleFiles; ++i) {
		BIGFileEntryHeader entry;
		if (fp->read(&entry, sizeof(entry)) != sizeof(entry)) {
			corrupt = TRUE;
			break;
		}

		fileInfo.m_archiveFilename = archiveFileName;
		fileInfo.m_offset = betoh(entry.fileOffset);
		fileInfo.m_size = betoh(entry.fileSize);

		// read in the path name of the file.
		const Int pathIndex = readNullTerminatedString(fp, buffer, sizeof(buffer));
		if (pathIndex < 0) {
			corrupt = TRUE;
			break;
		}

#if defined(GENONLINE)
		if (includePath != nullptr && !includePath(buffer)) {
			continue;
		}

#endif
		char *leafName = getFileName(buffer);

		fileInfo.m_filename = leafName;
		fileInfo.m_filename.toLower();
		*leafName = 0;

		AsciiString path;
		path = buffer;

		AsciiString debugpath;
		debugpath = path;
		debugpath.concat(fileInfo.m_filename);
//		DEBUG_LOG(("BIGFileSystem::openArchiveFile - adding file %s to archive file %s, file number %d", debugpath.str(), fileInfo.m_archiveFilename.str(), i));

		archiveFile->addFile(path, &fileInfo);
	}

	if (corrupt) {
		DEBUG_CRASH(("Truncated or corrupt directory in BIG file %s", filename));
		delete archiveFile;
		fp->close();
		fp = nullptr;
		return nullptr;
	}

	archiveFile->attachFile(fp);

	// leave fp open as the archive file will be using it.

	return archiveFile;
}

void BIGFileSystem::closeArchiveFile(const Char *filename) {
	// Need to close the specified big file
	ArchiveFileMap::iterator it =  m_archiveFileMap.find(filename);
	if (it == m_archiveFileMap.end()) {
		return;
	}

	if (stricmp(filename, MUSIC_BIG) == 0) {
		// Stop the current audio
		TheAudio->stopAudio(AudioAffect_Music);

		// No need to turn off other audio, as the lookups will just fail.
	}
	DEBUG_ASSERTCRASH(stricmp(filename, MUSIC_BIG) == 0, ("Attempting to close Archive file '%s', need to add code to handle its shutdown correctly.", filename));

	// may need to do some other processing here first.

	delete (it->second);
	m_archiveFileMap.erase(it);
}

void BIGFileSystem::closeAllArchiveFiles() {
}

void BIGFileSystem::closeAllFiles() {
}

#if defined(GENONLINE)
Bool BIGFileSystem::loadArchiveFile(const AsciiString& filename, Int priority)
#else
Bool BIGFileSystem::loadArchiveFile(const AsciiString& filename)
#endif
{
	// An archive that is already loaded is not opened again, which would replace and leak the loaded one.
	if (m_archiveFileMap.find(filename) != m_archiveFileMap.end())
		return FALSE;

	ArchiveFile* archiveFile = openArchiveFile(filename.str());

	if (archiveFile != nullptr)
	{
		DEBUG_LOG(("BIGFileSystem::loadArchiveFile - loading %s into the directory tree.", filename.str()));
#if defined(GENONLINE)
		loadIntoDirectoryTree(archiveFile, priority);
#else
		loadIntoDirectoryTree(archiveFile);
#endif
		m_archiveFileMap[filename] = archiveFile;
		DEBUG_LOG(("BIGFileSystem::loadArchiveFile - %s inserted into the archive file map.", filename.str()));
		return TRUE;
	}

	DEBUG_LOG(("BIGFileSystem::loadArchiveFile - could not openArchiveFile(%s)", filename.str()));
	// GenOnline @bugfix bobtista 11/07/2026 A failed mount used to be
	// skipped silently in release builds; every asset in the archive then
	// stayed unavailable for the whole run. Say so where a release build
	// can see it.
	std::fprintf(stderr, "[ggc] ARCHIVE MOUNT FAILED, contents unavailable this run: %s\n", filename.str());
	std::fflush(stderr);
	return FALSE;
}

#if defined(GENONLINE)
Bool BIGFileSystem::loadArchiveFilesFromDirectory(AsciiString dir, AsciiString fileMask, Bool mod)
#else
Bool BIGFileSystem::loadArchiveFilesFromDirectory(AsciiString dir, AsciiString fileMask)
#endif
{

	// GenOnline @bugfix bobtista 30/07/2026 Normalize external archive
	// roots before getFileListInDirectory concatenates the root and filename.
	// Environment paths without a trailing separator otherwise enumerate the
	// directory but try to open "/path/to/dataINIZH.big".
#if !defined(_WIN32)
	if (!dir.isEmpty() && !dir.endsWith("/") && !dir.endsWith("\\"))
	{
		dir.concat('/');
	}
#endif

	FilenameList filenameList;
	TheLocalFileSystem->getFileListInDirectory(dir, "", fileMask, filenameList, TRUE);

	Bool actuallyAdded = FALSE;
#if defined(GENONLINE)
	Int retailMounted = 0;
	Int otherMounted = 0;
	Int excludedCount = 0;
	std::vector<std::string> archiveLines;
	const char* retailTier = "";
#endif
	FilenameListIter it = filenameList.begin();
	while (it != filenameList.end()) {
#if defined(GENONLINE) && RTS_ZEROHOUR
		// GenOnline @bugfix arcticdolphin 02/12/2026 ZH_Generals is mounted by init() only when it passes the Generals folder rule.
		if (dir.isEmpty() && isGeneralsArchivePath(*it, FALSE)) {
			it++;
			continue;
		}
#endif
#if RTS_ZEROHOUR
		// TheSuperHackers @bugfix bobtista 18/11/2025 Skip duplicate INIZH.big in Data\INI to prevent CRC mismatches.
		// English, Chinese, and Korean SKUs shipped with two INIZH.big files (one in Run directory, one in Run\Data\INI).
		// The DeleteFile cleanup doesn't work on EA App/Origin installs because the folder is not writable, so we skip loading it instead.
		if (it->endsWithNoCase("Data\\INI\\INIZH.big") || it->endsWithNoCase("Data/INI/INIZH.big")) {
			it++;
			continue;
		}
#endif

#if defined(GENONLINE)
		// GenOnline @feature arcticdolphin 15/12/2026 The archive of a map is mounted with its map only, where it cannot replace a file.
		if (it->endsWithNoCase("\\map.big") || it->endsWithNoCase("/map.big")) {
			it++;
			continue;
		}

		// A mod in the game folder keeps its mod priority and does not count as an archive of the game folder.
		if (m_archiveFileMap.find(*it) != m_archiveFileMap.end()) {
			it++;
			continue;
		}

#if RTS_ZEROHOUR
		const Bool zeroHour = TRUE;
#else
		const Bool zeroHour = FALSE;
#endif
		// The first scan is the game folder, the second one the Generals install: the retail archives are the bottom of the lookup
		const Int priority = mod ? getNextModPriority() : getGameFolderArchivePriority((*it), dir.isNotEmpty(), zeroHour);
		if (priority == ARCHIVE_PRIORITY_EXCLUDED) {
			++excludedCount;
			it++;
			continue;
		}

		if (loadArchiveFile(*it, priority)) {
			actuallyAdded = TRUE;
			if (priority >= ARCHIVE_PRIORITY_RETAIL) {
				++retailMounted;
				retailTier = getPriorityTierName(priority, zeroHour);
			} else {
				++otherMounted;
				FileInfo fileInfo;
				const unsigned long long size = TheLocalFileSystem->getFileInfo((*it), &fileInfo) ? (static_cast<unsigned long long>(fileInfo.sizeHigh) << 32) | fileInfo.sizeLow : 0;
				archiveLines.push_back("  " + std::string((*it).str()) + " " + std::to_string(size) + " bytes, priority " + std::to_string(priority) + " (" + getPriorityTierName(priority, zeroHour) + "), "
					+ std::to_string(m_archiveFileMap[*it]->getShadowedFiles()) + " files shadowed");
			}
		}
#else
		if (loadArchiveFile(*it))
			actuallyAdded = TRUE;
#endif

		it++;
	}

#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 02/12/2026 The release log shows what each folder mounted, so a folder that mounts nothing is visible.
	NetworkLog(ELogVerbosity::LOG_RELEASE, "%s", formatMountSummary(dir.str(), retailMounted, otherMounted, excludedCount, retailTier).c_str());
	for (const std::string& line : archiveLines)
		NetworkLog(ELogVerbosity::LOG_RELEASE, "%s", line.c_str());
#endif
	return actuallyAdded;
}

#if defined(GENONLINE)
void BIGFileSystem::loadMods()
{
	const GenOnlineSettings& settings = GenOnlineServicesManager::Settings;
	// The excludes take effect here and not at settings load, so the reads before loadMods, like GameData.ini, see the game folder and the retail archives in full.
	applyDataExcludes(settings.Data_ExcludePaths());

	// Order, highest first: loose files of the game folder, the GO menu layouts of the genonline_ data packs, -mod, the BIGs of the game folders that are not retail (data.exclude removes some),
	// the data packs of data.include or the baseline pack, the retail archives. The BIGs of the game folders were mounted by init(), and so were the -mod archives.
	for (const std::string& line : GenOnlineGameFolder::SelectionLog())
		NetworkLog(ELogVerbosity::LOG_RELEASE, "%s", line.c_str());
	NetworkLog(ELogVerbosity::LOG_RELEASE, "Generals data: %s", m_generalsBaseSource.isEmpty() ? "none" : m_generalsBaseSource.str());
	NetworkLog(ELogVerbosity::LOG_RELEASE, "Game folder archives above the data packs: %d", static_cast<int>(m_gameFolderArchives.size()));

	mountDataPacks(settings.Data_HasInclude() ? &settings.Data_Include() : nullptr);
}
#endif
