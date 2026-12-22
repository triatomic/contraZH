#ifdef NDEBUG
#undef NDEBUG
#endif

#include "ddsfile.h"
#include "WWLib/ffactory.h"
#include "WWLib/WWFILE.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

// ddsfile.cpp needs these, and linking the real ones would pull in the whole renderer.
WW3DFormat D3DFormat_To_WW3DFormat(D3DFORMAT format)
{
	return format == D3DFMT_DXT1 ? WW3D_FORMAT_DXT1 : WW3D_FORMAT_UNKNOWN;
}

unsigned Get_Bytes_Per_Pixel(WW3DFormat)
{
	return 0;
}

void Bitmap_Assert(bool)
{
}

void Log_DX8_ErrorCode(unsigned, const char*, int)
{
}

namespace
{

const unsigned HEADER_SIZE = 128;
const unsigned TEXTURE_SIZE = 64;
const unsigned MIP_COUNT = 7;

// Mip levels of a 64x64 DXT1 texture. The loader drops the last two.
const unsigned USED_SIZE = 2048 + 512 + 128 + 32 + 8;
const unsigned FULL_SIZE = USED_SIZE + 8 + 8;

std::vector<unsigned char> theBytes;
unsigned theUsedEnd = 0;
bool theFileIsInMemory = true;
int theOpenFiles = 0;

class TestFile : public FileClass
{
public:
	TestFile() : m_pos(0) {}

	virtual char const* File_Name() const override { return "test.dds"; }
	virtual char const* Set_Name(char const* filename) override { return filename; }
	virtual int Create() override { return 0; }
	virtual int Delete() override { return 0; }
	virtual bool Is_Available(int) override { return true; }
	virtual bool Is_Open() const override { return true; }
	virtual int Open(char const*, int) override { return Open(READ); }
	virtual int Open(int) override { m_pos = 0; return 1; }
	virtual int Size() override { return static_cast<int>(theBytes.size()); }
	virtual int Write(void const*, int) override { return 0; }
	virtual void Close() override {}

	virtual int Read(void* buffer, int size) override
	{
		const int left = Size() - m_pos;
		if (size > left)
		{
			size = left;
		}
		std::memcpy(buffer, theBytes.data() + m_pos, size);
		m_pos += size;
		return size;
	}

	virtual int Seek(int pos, int dir) override
	{
		m_pos = dir == SEEK_SET ? pos : dir == SEEK_CUR ? m_pos + pos : Size() + pos;
		return m_pos;
	}

	virtual const void* Peek_Data(int pos, int size) override
	{
		if (!theFileIsInMemory || pos < 0 || size < 0 || pos > Size() || size > Size() - pos)
		{
			return nullptr;
		}
		return theBytes.data() + pos;
	}

private:
	int m_pos;
};

class TestFileFactory : public FileFactoryClass
{
public:
	virtual FileClass* Get_File(char const*) override
	{
		++theOpenFiles;
		return new TestFile;
	}

	virtual void Return_File(FileClass* file) override
	{
		--theOpenFiles;
		delete file;
	}
};

void makeFile(bool isCubeMap, unsigned dataSize)
{
	LegacyDDSURFACEDESC2 desc;
	std::memset(&desc, 0, sizeof(desc));
	desc.Size = sizeof(desc);
	desc.Width = TEXTURE_SIZE;
	desc.Height = TEXTURE_SIZE;
	desc.MipMapCount = MIP_COUNT;
	desc.PixelFormat.FourCC = D3DFMT_DXT1;
	desc.Caps.Caps2 = isCubeMap ? 0x200 : 0;
	assert(sizeof(desc) + 4 == HEADER_SIZE);

	theUsedEnd = HEADER_SIZE + USED_SIZE + (isCubeMap ? 5 * FULL_SIZE : 0);
	theBytes.assign(HEADER_SIZE + dataSize, 0);
	std::memcpy(theBytes.data(), "DDS ", 4);
	std::memcpy(theBytes.data() + 4, &desc, sizeof(desc));
	for (unsigned i = 0; i < dataSize; ++i)
	{
		theBytes[HEADER_SIZE + i] = static_cast<unsigned char>(i * 31 + i / 256);
	}
}

// Loads the file made last and checks whether its levels are used in place.
void checkLoad(bool expectInPlace, unsigned reduction = 0, unsigned firstLevel = HEADER_SIZE)
{
	{
		DDSFileClass dds("test.tga", reduction);
		assert(dds.Is_Available());
		assert(theOpenFiles == 0);
		assert(dds.Load());

		const unsigned char* data = dds.Get_Memory_Pointer(0);
		assert((data == theBytes.data() + firstLevel) == expectInPlace);
		assert(theOpenFiles == (expectInPlace ? 1 : 0));

		// Bytes past the end of the file have to be blank.
		for (unsigned pos = firstLevel; pos < theUsedEnd; ++pos)
		{
			assert(data[pos - firstLevel] == (pos < theBytes.size() ? theBytes[pos] : 0));
		}
	}
	assert(theOpenFiles == 0);
}

}

int main()
{
	TestFileFactory factory;
	_TheFileFactory = &factory;

	makeFile(false, FULL_SIZE);
	checkLoad(true);
	checkLoad(true, 1, HEADER_SIZE + 2048);

	theFileIsInMemory = false;
	checkLoad(false);
	theFileIsInMemory = true;

	// The last byte that the loader uses decides.
	makeFile(false, USED_SIZE);
	checkLoad(true);
	makeFile(false, USED_SIZE - 1);
	checkLoad(false);
	checkLoad(false, 1, HEADER_SIZE + 2048);

	// A cube map has six faces, each with all of its levels.
	makeFile(true, 6 * FULL_SIZE);
	checkLoad(true);
	makeFile(true, 5 * FULL_SIZE + USED_SIZE);
	checkLoad(true);
	makeFile(true, 5 * FULL_SIZE + USED_SIZE - 1);
	checkLoad(false);
	makeFile(true, FULL_SIZE);
	checkLoad(false);

	// The file ends inside the first level, which the second load skips.
	makeFile(false, 100);
	checkLoad(false);
	checkLoad(false, 1, HEADER_SIZE + 2048);
	theFileIsInMemory = false;
	checkLoad(false);
	checkLoad(false, 1, HEADER_SIZE + 2048);

	std::puts("DdsFile tests passed");
	return 0;
}
