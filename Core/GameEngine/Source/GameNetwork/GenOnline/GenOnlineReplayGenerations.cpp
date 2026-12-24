/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "GameNetwork/GenOnline/GenOnlineReplayGenerations.h"

#include "GameNetwork/GenOnline/GenOnlineClientFile.h"
#include "GameNetwork/GenOnline/GenOnlineDefines.h"
#include "GameNetwork/GenOnline/GenOnlineInclude.h"
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/HTTP/HTTPManager.h"
#include "GameNetwork/GenOnline/json.hpp"

#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <vector>

namespace
{
struct Release
{
	uint32_t exeCRC = 0;
	uint32_t iniCRC = 0;
	int64_t generation = 0;
};

std::mutex s_lock;
std::vector<Release> s_releases;
bool s_bLoaded = false;
bool s_bFetched = false;

const char* const CacheLeaf = "replay_generations.json";

uint32_t ReadCRC(const nlohmann::json& entry, const char* snakeKey, const char* camelKey)
{
	const auto snake = entry.find(snakeKey);
	return snake != entry.end() ? snake->get<uint32_t>() : entry.at(camelKey).get<uint32_t>();
}

bool Parse(const std::string& body, std::vector<Release>& outReleases)
{
	try
	{
		const nlohmann::json document = nlohmann::json::parse(body);
		std::vector<Release> releases;
		for (const nlohmann::json& entry : document.at("entries"))
		{
			Release release;
			release.exeCRC = ReadCRC(entry, "exe_crc", "exeCrc");
			release.iniCRC = ReadCRC(entry, "ini_crc", "iniCrc");
			release.generation = entry.at("generation").get<int64_t>();
			releases.push_back(release);
		}
		outReleases.swap(releases);
		return true;
	}
	catch (const std::exception&)
	{
		return false;
	}
}

// Callers hold s_lock.
void LoadCacheOnce()
{
	if (s_bLoaded)
	{
		return;
	}
	s_bLoaded = true;
	const std::string path = GenOnlineClientFile::GameFile(CacheLeaf);
	if (path.empty())
	{
		return;
	}
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		return;
	}
	std::stringstream bytes;
	bytes << file.rdbuf();
	if (!Parse(bytes.str(), s_releases))
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[REPLAY]: The cached replay generation table is malformed");
	}
}

// A crash during the write leaves the previous copy in place.
void StoreCache(const std::string& body)
{
	const std::string path = GenOnlineClientFile::GameFile(CacheLeaf);
	if (path.empty())
	{
		return;
	}
	const std::string temporary = path + ".tmp";
	{
		std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
		file << body;
		if (!file.flush())
		{
			return;
		}
	}
#if defined(_WIN32)
	const bool bReplaced = MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
	const bool bReplaced = std::rename(temporary.c_str(), path.c_str()) == 0;
#endif
	if (!bReplaced)
	{
		std::remove(temporary.c_str());
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[REPLAY]: Could not replace the cached replay generation table");
	}
}

const Release* Find(uint32_t exeCRC, uint32_t iniCRC)
{
	for (const Release& release : s_releases)
	{
		if (release.exeCRC == exeCRC && release.iniCRC == iniCRC)
		{
			return &release;
		}
	}
	return nullptr;
}
}

void GenOnlineReplayGenerations::FetchOnce(const std::string& origin)
{
	GenOnlineServicesManager* pManager = GenOnlineServicesManager::GetInstance();
	if (origin.empty() || pManager == nullptr || pManager->GetHTTPManager() == nullptr)
	{
		return;
	}
	{
		std::lock_guard<std::mutex> guard(s_lock);
		if (s_bFetched)
		{
			return;
		}
	}
	const std::string url = origin + "/api/v1/replay_generations?client=" GENONLINE_CLIENT_ID;
	std::map<std::string, std::string> headers;
	pManager->GetHTTPManager()->SendGETRequest(url.c_str(), EIPProtocolVersion::DONT_CARE, headers,
		[](bool bSuccess, int statusCode, std::string strBody, HTTPRequest*)
		{
			if (!bSuccess || statusCode != 200)
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[REPLAY]: No replay generation table from the service (status %d), keeping the cached one", statusCode);
				return;
			}
			std::vector<Release> releases;
			if (!Parse(strBody, releases))
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[REPLAY]: Malformed replay generation table");
				return;
			}
			std::lock_guard<std::mutex> guard(s_lock);
			s_bLoaded = true;
			s_bFetched = true;
			s_releases.swap(releases);
			StoreCache(strBody);
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[REPLAY]: Read %u releases from the replay generation table", static_cast<unsigned>(s_releases.size()));
		}, nullptr, 10000);
}

bool GenOnlineReplayGenerations::SameGeneration(uint32_t replayExeCRC, uint32_t replayIniCRC, uint32_t gameExeCRC, uint32_t gameIniCRC)
{
	std::lock_guard<std::mutex> guard(s_lock);
	LoadCacheOnce();
	const Release* replay = Find(replayExeCRC, replayIniCRC);
	const Release* game = Find(gameExeCRC, gameIniCRC);
	return replay != nullptr && game != nullptr && replay->generation == game->generation;
}
