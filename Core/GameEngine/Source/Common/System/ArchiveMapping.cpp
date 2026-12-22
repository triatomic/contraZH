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

#include "PreRTS.h"

#include "Common/ArchiveMapping.h"

ArchiveMapping::ArchiveMapping(const Char *data, UnsignedInt64 size)
	: m_data(data)
	, m_size(size)
{
}

#if defined(_WIN64) && defined(_MSC_VER)

namespace
{

// Matches WIN32_MEMORY_RANGE_ENTRY, which older SDK targets do not declare.
struct MemoryRange
{
	const void *address;
	SIZE_T size;
};

typedef BOOL (WINAPI *PrefetchVirtualMemoryPtr)(HANDLE process, ULONG_PTR count, const MemoryRange *ranges, ULONG flags);

PrefetchVirtualMemoryPtr getPrefetchFunction()
{
	static const PrefetchVirtualMemoryPtr function = reinterpret_cast<PrefetchVirtualMemoryPtr>(
		::GetProcAddress(::GetModuleHandleA("kernel32.dll"), "PrefetchVirtualMemory"));
	return function;
}

Bool isMappingEnabled()
{
	const char *value = getenv("CONTRA_MAPARCHIVES");
	return value == nullptr || atoi(value) != 0;
}

// A network or removable drive can vanish while its pages are in use.
Bool isOnFixedDrive(const Char *filename)
{
	char volume[_MAX_PATH];
	return ::GetVolumePathNameA(filename, volume, ARRAY_SIZE(volume)) && ::GetDriveTypeA(volume) == DRIVE_FIXED;
}

// Touches every page, so a disk error shows here and not at a later access.
Bool loadPages(const Char *data, UnsignedInt size)
{
	constexpr const UnsignedInt PAGE_SIZE = 4096;

	__try
	{
		for (UnsignedInt i = 0; i < size; i += PAGE_SIZE)
		{
			(void)*static_cast<const volatile Char *>(data + i);
		}
		(void)*static_cast<const volatile Char *>(data + size - 1);
	}
	__except (::GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)
	{
		return FALSE;
	}
	return TRUE;
}

}

std::shared_ptr<ArchiveMapping> ArchiveMapping::create(const Char *filename)
{
	// Without read ahead a mapped file loads slower than a read one.
	if (getPrefetchFunction() == nullptr || !isMappingEnabled() || !isOnFixedDrive(filename))
	{
		return nullptr;
	}

	const HANDLE file = ::CreateFileA(filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE)
	{
		return nullptr;
	}

	const void *data = nullptr;
	LARGE_INTEGER size;
	size.QuadPart = 0;
	if (::GetFileSizeEx(file, &size))
	{
		const HANDLE section = ::CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
		if (section != nullptr)
		{
			data = ::MapViewOfFile(section, FILE_MAP_READ, 0, 0, 0);
			::CloseHandle(section);
		}
	}
	::CloseHandle(file);

	if (data == nullptr)
	{
		return nullptr;
	}
	return std::shared_ptr<ArchiveMapping>(new ArchiveMapping(static_cast<const Char *>(data), size.QuadPart));
}

ArchiveMapping::~ArchiveMapping()
{
	::UnmapViewOfFile(m_data);
}

const Char *ArchiveMapping::getEntry(UnsignedInt offset, UnsignedInt size) const
{
	if (size == 0 || static_cast<UnsignedInt64>(offset) + size > m_size)
	{
		return nullptr;
	}

	const Char *data = m_data + offset;
	const MemoryRange range = { data, size };
	getPrefetchFunction()(::GetCurrentProcess(), 1, &range, 0);

	return loadPages(data, size) ? data : nullptr;
}

#else

// A 32-bit process has no address space to spare for whole archives.
std::shared_ptr<ArchiveMapping> ArchiveMapping::create(const Char *filename)
{
	return nullptr;
}

ArchiveMapping::~ArchiveMapping()
{
}

const Char *ArchiveMapping::getEntry(UnsignedInt offset, UnsignedInt size) const
{
	return nullptr;
}

#endif
