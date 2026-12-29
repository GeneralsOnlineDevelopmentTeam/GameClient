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

//----------------------------------------------------------------------------
//
//                       Westwood Studios Pacific.
//
//                       Confidential Information
//                Copyright (C) 2001 - All Rights Reserved
//
//----------------------------------------------------------------------------
//
// Project:    Generals
//
// Module:     Archive files
//
// File name:  Common/ArchiveFileSystem.h
//
// Created:    11/26/01 TR
//
//----------------------------------------------------------------------------

#pragma once

#define MUSIC_BIG "Music.big"

//----------------------------------------------------------------------------
//           Includes
//----------------------------------------------------------------------------

#include "Common/SubsystemInterface.h"
#include "Common/AsciiString.h"
#include "Common/FileSystem.h" // for typedefs, etc.
#include "Common/STLTypedefs.h"
#if defined(GENONLINE)
#include <map>
#include <string>
#include <vector>
#endif

//----------------------------------------------------------------------------
//           Forward References
//----------------------------------------------------------------------------

class File;
class ArchiveFile;

//----------------------------------------------------------------------------
//           Type Defines
//----------------------------------------------------------------------------

#if defined(GENONLINE)
// Picks the files of a BIG to mount by their path inside it, TRUE keeps the file. A filter may shorten the path in place to
// mount the file somewhere else, never lengthen it.
typedef Bool (*ArchivePathFilter)(char* path);

#endif

//===============================
// ArchiveFileSystem
//===============================
/**
  *	Creates and manages ArchiveFile interfaces. ArchiveFiles can be accessed
	* by calling the openArchiveFile() member. ArchiveFiles can be accessed by
	* name or by File interface.
	*
	* openFile() member searches all Archive files for the specified sub file.
	*/
//===============================
class ArchivedDirectoryInfo;
class DetailedArchivedDirectoryInfo;
class ArchivedFileInfo;

typedef std::map<AsciiString, DetailedArchivedDirectoryInfo> DetailedArchivedDirectoryInfoMap; // Archived directory name to detailed archived directory info
typedef std::map<AsciiString, ArchivedDirectoryInfo> ArchivedDirectoryInfoMap; // Archived directory name to archived directory info
typedef std::map<AsciiString, ArchivedFileInfo> ArchivedFileInfoMap; // Archived file name to archived file info
typedef std::map<AsciiString, ArchiveFile *> ArchiveFileMap; // Archive file name to archive data
typedef std::multimap<AsciiString, ArchiveFile *> ArchivedFileLocationMap; // Archived file name to archive data

class ArchivedDirectoryInfo
{
public:
	AsciiString								m_path; // The full path to this directory
	AsciiString								m_directoryName; // The current directory
	ArchivedDirectoryInfoMap	m_directories; // Contained leaf directories
	ArchivedFileLocationMap		m_files; // Contained files
};

class DetailedArchivedDirectoryInfo
{
public:
	AsciiString												m_directoryName;
	DetailedArchivedDirectoryInfoMap	m_directories;
	ArchivedFileInfoMap								m_files;
};

class ArchivedFileInfo
{
public:
	AsciiString m_filename;
	AsciiString m_archiveFilename;
	UnsignedInt m_offset;
	UnsignedInt m_size;

	ArchivedFileInfo()
		: m_offset(0)
		, m_size(0)
	{
	}
};


#if defined(GENONLINE)
// Lookup priority of an archive, lower wins. The archive mounted first wins on equal priority.
enum ArchivePriority
{
	ARCHIVE_PRIORITY_GENONLINE_GUI = -1000,	///< the GO menu layouts of the genonline_ data packs, above every archive, while in-game layouts stay in the data tier
	ARCHIVE_PRIORITY_EXCLUDED = -1,			///< not mounted: a BIG of a game folder that matches data.exclude
	ARCHIVE_PRIORITY_MOD = 0,						///< -mod, 0 to 999, an earlier one is lower and wins
	ARCHIVE_PRIORITY_GAME_FOLDER = 1000,	///< BIGs of the Zero Hour folder that are not retail, in name order
	ARCHIVE_PRIORITY_GAME_FOLDER_GENERALS = 1100,	///< BIGs of the Generals data (ZH_Generals or the Generals install) that are not retail
	ARCHIVE_PRIORITY_DATA = 100000,				///< the first data pack of data.include, ARCHIVE_PRIORITY_PACK_STRIDE more for each pack after it
	ARCHIVE_PRIORITY_RETAIL = 3000000,		///< Zero Hour retail and official patch BIGs
	ARCHIVE_PRIORITY_RETAIL_GENERALS = 3000100,	///< Generals retail and official patch BIGs
	ARCHIVE_PRIORITY_MAP = 4000000	///< the archive of the loaded map, below every other archive so that it only adds files
};

// The priorities of one data pack, from its base: the loose files of a folder pack, the BIGs and GPKs at the top of the folder
enum PackPriority
{
	ARCHIVE_PRIORITY_PACK_FILES = 0,
	ARCHIVE_PRIORITY_PACK_TOP_BIGS = 1,
	ARCHIVE_PRIORITY_PACK_STRIDE = 10
};

struct ArchiveMountEntry
{
	enum Kind { KIND_BIG, KIND_BIG_GLOB };
	enum Base { BASE_GAME, BASE_USER, BASE_ABSOLUTE };

	Kind m_kind;
	Base m_base;
	AsciiString m_path;	///< with backslashes, relative to the base, the BASE_ABSOLUTE path is complete
};

#endif
class ArchiveFileSystem : public SubsystemInterface
{
public:
	ArchiveFileSystem();
	virtual ~ArchiveFileSystem() override;

	virtual void postProcessLoad() override = 0;

	// ArchiveFile operations
#if defined(GENONLINE)
	virtual ArchiveFile*	openArchiveFile( const Char *filename, ArchivePathFilter includePath = nullptr ) = 0;		///< Create new or return existing Archive file from file name
#else
	virtual ArchiveFile*	openArchiveFile( const Char *filename ) = 0;		///< Create new or return existing Archive file from file name
#endif
	virtual void					closeArchiveFile( const Char *filename ) = 0;		///< Close the one specified big file.
	virtual void					closeAllArchiveFiles() = 0;								///< Close all Archive files currently open

	// File operations
	virtual File*					openFile( const Char *filename, Int access = 0, FileInstance instance = 0);	///< Search Archive files for specified file name and open it if found
	virtual void					closeAllFiles() = 0;									///< Close all files associated with Archive files
	virtual Bool					doesFileExist(const Char *filename, FileInstance instance = 0) const;	///< return true if that file exists in an archive file somewhere.

	void					getFileListInDirectory(const AsciiString& currentDirectory, const AsciiString& originalDirectory, const AsciiString& searchName, FilenameList &filenameList, Bool searchSubdirectories) const; ///< search the given directory for files matching the searchName (egs. *.ini, *.rep).  Possibly search subdirectories.  Scans each Archive file.
	Bool					getFileInfo(const AsciiString& filename, FileInfo *fileInfo, FileInstance instance = 0) const; ///< see FileSystem.h

#if defined(GENONLINE)
	virtual Bool	loadArchiveFilesFromDirectory(AsciiString dir, AsciiString fileMask, Bool mod = FALSE) = 0;	///< mod mounts the archives at the -mod priority

	virtual void loadMods() = 0;	///< applies data.exclude and mounts the data packs, init() mounts the -mod archives
#else
	virtual Bool	loadArchiveFilesFromDirectory(AsciiString dir, AsciiString fileMask) = 0;
#endif

#if defined(GENONLINE)
	/// Parses a data pack path: "game:<path>", "user:<path>" or an absolute path. The data.include entries reach it as absolute paths, so the prefixes do not apply to them.
	/// A path ending in .big or .gpk is one archive, a name with * or ? ending in .big or .gpk is a set, a path ending in a slash is every .big in that folder.
	/// Returns FALSE and a reason for an entry that is not valid.
	static Bool parseMountEntry(const AsciiString& text, ArchiveMountEntry* entry, AsciiString* reason);

	/// TRUE for the retail archives and the official patches of Zero Hour and Generals, in every language.
	static Bool isGeneralsArchivePath(const AsciiString& path, Bool generalsFolder);	///< TRUE for the Generals archives: the Generals install folder, or a ZH_Generals folder

	static Bool isRetailArchive(const AsciiString& path, Bool generalsFolder, Bool zeroHour);

	/// The name of the priority tier of a game folder archive for the release log
	static const char* getPriorityTierName(Int priority, Bool zeroHour);
	/// The one line summary of a mounted folder for the release log
	static std::string formatMountSummary(const std::string& folder, Int retail, Int other, Int excluded, const char* retailTier);

	/// BIGs of the game folders that are not retail and not excluded by data.exclude, which are mounted above the data packs
	const std::vector<AsciiString>& getGameFolderArchives() const { return m_gameFolderArchives; }

	/// TRUE when the archive that provides the file is a GO menu layout archive at ARCHIVE_PRIORITY_GENONLINE_GUI
	Bool isGenOnlineMenuFile(const AsciiString& filename) const;

#endif
	ArchivedDirectoryInfo* friend_getArchivedDirectoryInfo(const Char* directory);

#if defined(GENONLINE)
	/// Makes the patterns of data.exclude the excluded paths of the file system. They unmount matching game folder BIGs and hide their files.
	/// loadMods calls it right before it mounts the data packs.
	void applyDataExcludes(const std::vector<std::string>& excludes);
	/// Mounts the data packs in list order, the first one wins. nullptr mounts the baseline pack of the game next to the executable.
	void mountDataPacks(const std::vector<std::string>* include);
	/// Where an archived file lies on disk: the archive file or pack folder file that holds it, and its place in that file.
	Bool findFileOnDisk(const AsciiString& filename, AsciiString* diskPath, UnsignedInt* offset, UnsignedInt* size) const;
	/// Replaces the archive of the loaded map and takes ownership of the new one. nullptr only unmounts.
	void mountMapArchive(ArchiveFile* archive);

#endif
protected:
	struct ArchivedDirectoryInfoResult
	{
		ArchivedDirectoryInfoResult() : dirInfo(nullptr) {}
		Bool valid() const { return dirInfo != nullptr; }

		ArchivedDirectoryInfo* dirInfo;
		AsciiString lastToken; ///< Synonymous for file name if the search directory was a file path
	};

	ArchiveFile* getArchiveFile(const AsciiString& filename, FileInstance instance = 0) const;
	ArchivedDirectoryInfoResult getArchivedDirectoryInfo(const Char* directory);

#if defined(GENONLINE)
	virtual void loadIntoDirectoryTree(ArchiveFile *archiveFile, Int priority = ARCHIVE_PRIORITY_RETAIL);	///< load the archive file's header information and apply it to the global archive directory tree. The lowest priority number wins, the first mounted wins on equal priority.

	Int getNextModPriority() { return m_nextModPriority < ARCHIVE_PRIORITY_MOD + 999 ? m_nextModPriority++ : ARCHIVE_PRIORITY_MOD + 999; }	///< -mod: an earlier one wins
	Int getGameFolderArchivePriority(const AsciiString& path, Bool generalsFolder, Bool zeroHour);	///< retail archives are the bottom, any other BIG of the game folders ranks above the data packs unless data.exclude matches it

	void mountListedArchive(const ArchiveMountEntry& entry, Int priority, std::vector<AsciiString>* genOnlineArchives = nullptr);	///< the archives named genonline_ are listed in genOnlineArchives
	void mountGenOnlineMenus(const std::vector<AsciiString>& genOnlineArchives);	///< mounts the menu layouts of the genonline_ archives again at ARCHIVE_PRIORITY_GENONLINE_GUI
	void mountPackFolderFiles(const std::string& folder, Int priority);	///< mounts the loose files of a pack folder, every file that is not a BIG or GPK, at their paths in the folder
	void removeUnmountedFiles(ArchivedDirectoryInfo& dirInfo, const std::vector<ArchiveFile*>& unmounted);	///< removes the files of unmounted archives from the lookup
#else
	virtual void loadIntoDirectoryTree(ArchiveFile* archiveFile);	///< load the archive file's header information and apply it to the global archive directory tree.
#endif

	ArchiveFileMap m_archiveFileMap;
#if defined(GENONLINE)
	std::vector<AsciiString> m_gameFolderArchives;
	AsciiString m_generalsBaseSource;	///< where the Generals data came from, for the log
	Int m_nextModPriority = ARCHIVE_PRIORITY_MOD;
	std::map<ArchiveFile*, AsciiString> m_packFolderArchives;	///< the loose files of a pack folder and that folder, opened from the folder
	std::vector<ArchiveFile*> m_unmountedArchives;	///< game folder BIGs that data.exclude excludes after init mounted them, kept until shutdown
	ArchiveFile* m_mapArchive = nullptr;	///< the archive of the loaded map
	ArchiveFile* m_retiredMapArchive = nullptr;	///< the map archive before it, kept for one more map because a stream may still read it
	mutable FastCriticalSectionClass m_directoryMutex;	///< the texture load thread looks files up while a map archive is mounted
#endif
	ArchivedDirectoryInfo m_rootDirectory;
};


extern ArchiveFileSystem *TheArchiveFileSystem;

//----------------------------------------------------------------------------
//           Inlining
//----------------------------------------------------------------------------
