#ifdef NDEBUG
#undef NDEBUG
#endif

#include "PreRTS.h"
#include "Common/ArchiveMapping.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

int main()
{
	char folder[MAX_PATH];
	char path[MAX_PATH];
	assert(GetTempPathA(MAX_PATH, folder) != 0);
	assert(GetTempFileNameA(folder, "arc", 0, path) != 0);

	std::vector<char> bytes(3 * 4096 + 100);
	for (size_t i = 0; i < bytes.size(); ++i)
	{
		bytes[i] = static_cast<char>(i * 31 + i / 256);
	}
	const UnsignedInt size = static_cast<UnsignedInt>(bytes.size());

	FILE* file = std::fopen(path, "wb");
	assert(file != NULL);
	assert(std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size());
	std::fclose(file);

	{
		const std::shared_ptr<ArchiveMapping> mapping = ArchiveMapping::create(path);
		assert(mapping != nullptr);

		const UnsignedInt entries[][2] = { { 0, size }, { 0, 1 }, { 4095, 2 }, { 5000, 5000 }, { size - 1, 1 } };
		for (const UnsignedInt (&entry)[2] : entries)
		{
			const Char* data = mapping->getEntry(entry[0], entry[1]);
			assert(data != nullptr);
			assert(std::memcmp(data, bytes.data() + entry[0], entry[1]) == 0);
		}

		assert(mapping->getEntry(0, 0) == nullptr);
		assert(mapping->getEntry(size, 1) == nullptr);
		assert(mapping->getEntry(size - 1, 2) == nullptr);
		assert(mapping->getEntry(0xFFFFFFFFu, 0xFFFFFFFFu) == nullptr);
	}

	_putenv("CONTRA_MAPARCHIVES=0");
	assert(ArchiveMapping::create(path) == nullptr);
	_putenv("CONTRA_MAPARCHIVES=");

	// Also proves that the mapping above let go of the file.
	assert(std::remove(path) == 0);
	assert(ArchiveMapping::create(path) == nullptr);

	std::puts("ArchiveMapping tests passed");
	return 0;
}
