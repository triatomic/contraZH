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

#include "foliage.h"
#include "dx8fvf.h"
#include "dx8vertexbuffer.h"
#include "foliageflex.h"
#include "meshmdl.h"
#include "surfaceclass.h"
#include "texture.h"
#include <algorithm>
#include <map>
#include <vector>

static const unsigned CUTOUT_ALPHA = 96;

enum { ALPHA_SIZE = 256 };

static void Read_Alpha(TextureClass * texture, FoliageAlphaStruct & map)
{
	map.Width = map.Height = 0;
	SurfaceClass * source = texture->Get_Surface_Level(0);
	if (source == nullptr)
	{
		return;
	}
	SurfaceClass::SurfaceDescription desc;
	source->Get_Description(desc);
	const int width = std::min((int)desc.Width, (int)ALPHA_SIZE);
	const int height = std::min((int)desc.Height, (int)ALPHA_SIZE);

	// The stretch copy also unpacks compressed textures.
	SurfaceClass * readable = NEW_REF(SurfaceClass, (width, height, WW3D_FORMAT_A8R8G8B8));
	readable->Stretch_Copy(0, 0, width, height, 0, 0, desc.Width, desc.Height, source);
	int pitch = 0;
	const unsigned char * bits = (const unsigned char *)readable->Lock(&pitch);
	if (bits != nullptr)
	{
		map.Width = width;
		map.Height = height;
		map.CutOut.resize(width * height);
		for (int y=0;y<height;++y)
		{
			const unsigned * row = (const unsigned *)(bits + y * pitch);
			for (int x=0;x<width;++x)
			{
				map.CutOut[y * width + x] = (row[x] >> 24) < CUTOUT_ALPHA;
			}
		}
		readable->Unlock();
	}
	REF_PTR_RELEASE(readable);
	REF_PTR_RELEASE(source);
}

FoliageClass::~FoliageClass()
{
	REF_PTR_RELEASE(VertexBuffer);
}

bool FoliageClass::Is_Ready(MeshModelClass * model)
{
	for (int i=0;i<model->Get_Polygon_Count();++i)
	{
		TextureClass * texture = model->Peek_Texture(i);
		if (texture != nullptr && !texture->Is_Initialized())
		{
			return false;
		}
	}
	return true;
}

FoliageClass * FoliageClass::Create(MeshModelClass * model)
{
	const int vertex_count = model->Get_Vertex_Count();
	const int polygon_count = model->Get_Polygon_Count();
	const Vector2 * uvs = model->Get_UV_Array(0, 0);
	if (vertex_count <= 0 || vertex_count > 65535 || polygon_count <= 0 || uvs == nullptr || model->Get_Flag(MeshGeometryClass::SKIN))
	{
		return nullptr;
	}

	std::map<TextureClass *, FoliageAlphaStruct> alphas;
	std::vector<const FoliageAlphaStruct *> polygon_alphas(polygon_count);
	for (int i=0;i<polygon_count;++i)
	{
		TextureClass * texture = model->Peek_Texture(i);
		if (texture == nullptr)
		{
			continue;
		}
		if (alphas.find(texture) == alphas.end())
		{
			Read_Alpha(texture, alphas[texture]);
		}
		polygon_alphas[i] = &alphas[texture];
	}

	std::vector<FoliageFlexStruct> flexes;
	if (!Find_Foliage_Flex(model->Get_Vertex_Array(), uvs, vertex_count, model->Get_Polygon_Array(), &polygon_alphas[0], polygon_count, flexes))
	{
		return nullptr;
	}

	// The format only gives the buffer its size per vertex; the instanced declaration reads it as four floats.
	DX8VertexBufferClass * buffer = NEW_REF(DX8VertexBufferClass, (D3DFVF_XYZRHW, (unsigned short)vertex_count));
	{
		VertexBufferClass::WriteLockClass lock(buffer);
		memcpy(lock.Get_Vertex_Array(), &flexes[0], vertex_count * sizeof(FoliageFlexStruct));
	}
	return W3DNEW FoliageClass(buffer);
}
