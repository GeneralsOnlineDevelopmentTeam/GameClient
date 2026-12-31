#include "GameNetwork/GenOnline/GenOnlineContentTables.h"
#include "GameNetwork/GenOnline/GenOnlineInclude.h"

#include "Common/AudioEventInfo.h"
#include "Common/GameAudio.h"
#include "Common/XferCRC.h"
#include "Common/crc.h"
#include "GameClient/ParticleSys.h"

#include <algorithm>
#include <iterator>

#include <windows.h>
#if defined(_WIN32)
#include "GameNetwork/GenOnline/Provider/GenOnlinePluginPlatform.h"
#else
#include <openssl/sha.h>
#endif

namespace GenOnlineContentTables
{
	uint32_t HashRows(Rows rows)
	{
		std::sort(rows.begin(), rows.end());
		CRC crc;
		for (const auto& row : rows)
		{
			const uint32_t length = static_cast<uint32_t>(row.first.size());
			crc.computeCRC(&length, sizeof(length));
			crc.computeCRC(row.first.data(), static_cast<Int>(row.first.size()));
			crc.computeCRC(&row.second, sizeof(row.second));
		}
		return crc.get();
	}

	// File names stay out, so replaced or localized sound files keep the value.
	static bool HashAudioEvents(Rows& rows)
	{
		if (TheAudio == nullptr)
		{
			return false;
		}
		for (const auto& entry : TheAudio->getAllAudioEvents())
		{
			const AudioEventInfo* info = entry.second;
			if (info == nullptr)
			{
				continue;
			}
			const Int priority = info->m_priority;
			CRC crc;
			crc.computeCRC(&info->m_type, sizeof(info->m_type));
			crc.computeCRC(&priority, sizeof(priority));
			crc.computeCRC(&info->m_minDistance, sizeof(info->m_minDistance));
			crc.computeCRC(&info->m_maxDistance, sizeof(info->m_maxDistance));
			rows.emplace_back(info->m_audioName.str(), crc.get());
		}
		return true;
	}

	static bool HashParticleSystems(Rows& rows)
	{
		if (TheParticleSystemManager == nullptr)
		{
			return false;
		}
		for (auto it = TheParticleSystemManager->beginParticleSystemTemplate(); it != TheParticleSystemManager->endParticleSystemTemplate(); ++it)
		{
			ParticleSystemTemplate* particleTemplate = it->second;
			if (particleTemplate == nullptr)
			{
				continue;
			}
			XferCRC xfer;
			xfer.open("ContentTable");
			particleTemplate->xferContentFields(&xfer);
			xfer.close();
			rows.emplace_back(particleTemplate->getName().str(), xfer.getCRC());
		}
		return true;
	}

	const char* const TABLE_NAMES[2] = { "AudioEvent", "ParticleSystem" };

	static bool (* const COLLECTORS[2])(Rows& rows) = { HashAudioEvents, HashParticleSystems };

	bool CollectTable(const std::string& table, Rows& rows)
	{
		for (size_t i = 0; i < std::size(TABLE_NAMES); ++i)
		{
			if (table == TABLE_NAMES[i])
			{
				return COLLECTORS[i](rows);
			}
		}
		return false;
	}

	bool HashTable(const std::string& table, uint32_t& hash)
	{
		Rows rows;
		if (!CollectTable(table, rows))
		{
			return false;
		}
		hash = HashRows(rows);
		return true;
	}

	std::string CanonicalBytes(Rows rows, int part, int parts)
	{
		std::sort(rows.begin(), rows.end());
		std::string bytes;
		for (size_t i = static_cast<size_t>(part); i < rows.size(); i += static_cast<size_t>(parts))
		{
			const uint32_t length = static_cast<uint32_t>(rows[i].first.size());
			bytes.append(reinterpret_cast<const char*>(&length), sizeof(length));
			bytes.append(rows[i].first);
			bytes.append(reinterpret_cast<const char*>(&rows[i].second), sizeof(rows[i].second));
		}
		return bytes;
	}

	std::string ProbeDigest(const std::string& nonce, const std::string& canonicalBytes)
	{
		const std::string data = nonce + canonicalBytes;
		std::array<uint8_t, 32> digest;
#if !defined(_WIN32)
		SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), digest.data());
#else
		// BCryptHash needs Windows 10, the platform hash runs on Windows 7.
		if (!GenOnlinePluginPlatform::ComputeSha256OfData(data.data(), data.size(), digest))
		{
			return std::string();
		}
#endif
		static const char HEX[] = "0123456789abcdef";
		std::string hex;
		for (unsigned char byte : digest)
		{
			hex += HEX[byte >> 4];
			hex += HEX[byte & 15];
		}
		return hex;
	}

	bool ContentProbeHash(const std::string& nonceBase64, const std::string& table, int part, int parts, std::string& hash)
	{
		const std::vector<uint8_t> nonce = Base64Decode(nonceBase64);
		Rows rows;
		if (nonce.empty() || parts < 1 || part < 0 || part >= parts || !CollectTable(table, rows))
		{
			return false;
		}
		hash = ProbeDigest(std::string(nonce.begin(), nonce.end()), CanonicalBytes(std::move(rows), part, parts));
		return !hash.empty();
	}
}
