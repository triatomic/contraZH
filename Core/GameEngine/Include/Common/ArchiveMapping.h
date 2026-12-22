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

#pragma once

#include <memory>

/**
	* A read only view of a whole archive file in the address space.
	* Open files share it, so it outlives the archive when it has to.
	*/
class ArchiveMapping
{
public:
	static std::shared_ptr<ArchiveMapping> create(const Char *filename); ///< null when the archive has to be read instead
	~ArchiveMapping();

	const Char *getEntry(UnsignedInt offset, UnsignedInt size) const; ///< loads the entry into memory, null if it cannot be read

private:
	ArchiveMapping(const Char *data, UnsignedInt64 size);
	ArchiveMapping(const ArchiveMapping&) = delete;
	ArchiveMapping& operator=(const ArchiveMapping&) = delete;

	const Char *m_data;
	UnsignedInt64 m_size;
};
