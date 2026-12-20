#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// The byte layout of what a client signs: a header, then the frame or command. The service rebuilds and checks the same bytes.
namespace GenOnlineSignedBytes
{

inline void AppendLittleEndian(std::vector<uint8_t>& out, uint64_t value, int count)
{
	for (int i = 0; i < count; ++i)
	{
		out.push_back(static_cast<uint8_t>(value >> (8 * i)));
	}
}

inline void AppendHeader(std::vector<uint8_t>& out, char kind, uint64_t matchID, int64_t userID, int slot)
{
	out.push_back('G');
	out.push_back('O');
	out.push_back('S');
	out.push_back(static_cast<uint8_t>(kind));
	out.push_back(1); // version
	AppendLittleEndian(out, matchID, 8);
	AppendLittleEndian(out, static_cast<uint64_t>(userID), 8);
	out.push_back(static_cast<uint8_t>(slot));
}

constexpr size_t HeaderBytes = 22;
constexpr size_t FrameBytes = HeaderBytes + 4 + 2;
constexpr size_t MaxFrameCommands = 1024;
constexpr size_t MaxCommandBytes = 16384;

struct SignedFrame
{
	uint64_t matchID = 0;
	int64_t userID = 0;
	int slot = 0;
	uint32_t frame = 0;
	uint16_t commandCount = 0;
	std::vector<std::pair<size_t, size_t>> commands;	///< Offset and length of each command in the bytes.
};

inline uint64_t ReadLittleEndian(const uint8_t* data, int count)
{
	uint64_t value = 0;
	for (int i = 0; i < count; ++i)
	{
		value |= static_cast<uint64_t>(data[i]) << (8 * i);
	}
	return value;
}

// Reads a signed frame from remote bytes, false for anything but one well formed frame.
inline bool ParseFrame(const std::vector<uint8_t>& bytes, SignedFrame& out)
{
	if (bytes.size() < FrameBytes || bytes[0] != 'G' || bytes[1] != 'O' || bytes[2] != 'S' || bytes[3] != 'F' || bytes[4] != 1)
	{
		return false;
	}
	out.matchID = ReadLittleEndian(&bytes[5], 8);
	out.userID = static_cast<int64_t>(ReadLittleEndian(&bytes[13], 8));
	out.slot = bytes[21];
	out.frame = static_cast<uint32_t>(ReadLittleEndian(&bytes[22], 4));
	out.commandCount = static_cast<uint16_t>(ReadLittleEndian(&bytes[26], 2));
	out.commands.clear();
	if (out.commandCount > MaxFrameCommands)
	{
		return false;
	}
	size_t offset = FrameBytes;
	for (uint16_t i = 0; i < out.commandCount; ++i)
	{
		if (bytes.size() - offset < 4)
		{
			return false;
		}
		const size_t length = static_cast<size_t>(ReadLittleEndian(&bytes[offset], 4));
		offset += 4;
		if (length == 0 || length > MaxCommandBytes || length > bytes.size() - offset)
		{
			return false;
		}
		out.commands.push_back(std::make_pair(offset, length));
		offset += length;
	}
	return offset == bytes.size();
}

}
