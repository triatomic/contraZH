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

#include "PreRTS.h"

#include "GameNetwork/GenOnline/GenOnlineReleaseBuild.h"

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/version.h"
#include "GameNetwork/GenOnline/GenOnlineDefines.h"
#include "GameNetwork/GenOnline/GenOnlineInclude.h"
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/HTTP/HTTPManager.h"
#include "GameNetwork/GenOnline/json.hpp"

#include <cstdio>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#include <openssl/evp.h>

#include <map>
#include <vector>

#if !defined(_WIN32) || !defined(_M_IX86)
// Adds bytes the way CRC::computeCRC does.
static uint32_t AddToCRC(uint32_t crc, const void* bytes, size_t length)
{
	const uint8_t* byte = static_cast<const uint8_t*>(bytes);
	for (size_t i = 0; i < length; ++i)
	{
		crc = (crc << 1) + byte[i] + (crc >> 31);
	}
	return crc;
}

static bool s_bApplied = false;
// The service that does not know this binary, so a later sign-in there does not ask again.
static std::string s_unknownToOrigin;

static uint32_t AddFileToCRC(uint32_t crc, const char* path)
{
	File* file = TheFileSystem->openFile(path, File::READ | File::BINARY);
	if (file == nullptr)
	{
		return crc;
	}
	std::vector<uint8_t> block(65536);
	Int read = 0;
	while ((read = file->read(block.data(), static_cast<Int>(block.size()))) > 0)
	{
		crc = AddToCRC(crc, block.data(), static_cast<size_t>(read));
	}
	file->close();
	return crc;
}

static FILE* OpenExecutable()
{
#if defined(_WIN32)
	wchar_t path[MAX_PATH];
	const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
	return length > 0 && length < MAX_PATH ? _wfopen(path, L"rb") : nullptr;
#elif defined(__APPLE__)
	char path[4096];
	uint32_t size = sizeof(path);
	return _NSGetExecutablePath(path, &size) == 0 ? fopen(path, "rb") : nullptr;
#elif defined(__EMSCRIPTEN__)
	return nullptr;
#else
	return fopen("/proc/self/exe", "rb");
#endif
}

// The service hands out the release checksum only to a binary whose hash it has registered for the release.
static bool HashExecutable(std::string& outHex)
{
	FILE* file = OpenExecutable();
	if (file == nullptr)
	{
		return false;
	}
	EVP_MD_CTX* ctx = EVP_MD_CTX_new();
	bool bOk = ctx != nullptr && EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1;
	std::vector<uint8_t> block(65536);
	size_t read = 0;
	while (bOk && (read = fread(block.data(), 1, block.size(), file)) > 0)
	{
		bOk = EVP_DigestUpdate(ctx, block.data(), read) == 1;
	}
	bOk = bOk && ferror(file) == 0;
	unsigned char digest[EVP_MAX_MD_SIZE];
	unsigned int length = 0;
	bOk = bOk && EVP_DigestFinal_ex(ctx, digest, &length) == 1 && length == 32;
	EVP_MD_CTX_free(ctx);
	fclose(file);
	if (!bOk)
	{
		return false;
	}
	static const char* const hexDigits = "0123456789abcdef";
	outHex.clear();
	for (unsigned int i = 0; i < length; ++i)
	{
		outHex.push_back(hexDigits[digest[i] >> 4]);
		outHex.push_back(hexDigits[digest[i] & 0x0F]);
	}
	return true;
}

// The service sends the checksum of the executable bytes alone, and GlobalData::generateExeCRC adds the rest in this order.
static uint32_t ReleaseExeCRC(uint32_t executableCRC)
{
	uint32_t crc = executableCRC;
	if (TheVersion != nullptr)
	{
		const UnsignedInt version = TheVersion->getVersionNumber();
		crc = AddToCRC(crc, &version, sizeof(version));
	}
	crc = AddFileToCRC(crc, "Data\\Scripts\\SkirmishScripts.scb");
	crc = AddFileToCRC(crc, "Data\\Scripts\\MultiplayerScripts.scb");
	return crc;
}
#endif

void GenOnlineReleaseBuild::ApplyOnce(const std::string& origin, std::function<void()> next)
{
#if defined(_WIN32) && defined(_M_IX86)
	next();
#else
	GenOnlineServicesManager* pManager = GenOnlineServicesManager::GetInstance();
	if (s_bApplied || origin.empty() || origin == s_unknownToOrigin || pManager == nullptr || pManager->GetHTTPManager() == nullptr)
	{
		next();
		return;
	}
	std::string hash;
	if (!HashExecutable(hash))
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[AUTH]: Could not hash the running binary, keeping the exe CRC %08X", TheGlobalData->m_exeCRC);
		next();
		return;
	}
	const std::string url = origin + "/api/v1/release_build?client=" GENONLINE_CLIENT_ID "&sha256=" + hash;
	std::map<std::string, std::string> headers;
	pManager->GetHTTPManager()->SendGETRequest(url.c_str(), EIPProtocolVersion::DONT_CARE, headers,
		[next, hash, origin](bool bSuccess, int statusCode, std::string strBody, HTTPRequest*)
		{
			if (!s_bApplied && bSuccess && statusCode == 200)
			{
				try
				{
					const uint32_t executableCRC = nlohmann::json::parse(strBody).at("crc").get<uint32_t>();
					const uint32_t ownCRC = TheGlobalData->m_exeCRC;
					TheWritableGlobalData->m_exeCRC = ReleaseExeCRC(executableCRC);
					s_bApplied = true;
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[AUTH]: Using the exe CRC %08X of the Windows release instead of %08X", TheGlobalData->m_exeCRC, ownCRC);
				}
				catch (const std::exception&)
				{
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[AUTH]: Malformed release build response");
				}
			}
			else if (!s_bApplied)
			{
				if (bSuccess && statusCode == 404)
				{
					s_unknownToOrigin = origin;
				}
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[AUTH]: The service named no release build for binary %s (status %d), keeping the exe CRC %08X", hash.c_str(), statusCode, TheGlobalData->m_exeCRC);
			}
			next();
		}, nullptr, 10000);
#endif
}
