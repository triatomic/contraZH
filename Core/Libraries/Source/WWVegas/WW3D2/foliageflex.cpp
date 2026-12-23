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

#include "foliageflex.h"
#include "WWMath/vector2.h"
#include "WWMath/vector3.h"
#include "WWMath/vector3i.h"
#include "WWMath/wwmath.h"
#include <algorithm>
#include <map>
#include <math.h>

// Vertices this close count as one, since a mesh splits them where its UVs or normals break.
static const float WELD_DISTANCE = 0.01f;

// A piece is a leaf card once this much of the texture on it is cut out.
static const float LEAF_CUTOUT = 0.05f;

// Flutter of a leaf card's far corner, as a share of the card's size, for cards up to a size.
static const float FLUTTER_SHARE = 0.06f;
static const float MAX_FLUTTER_SIZE = 25.0f;

// Radians the flutter lags from a card's stem to its far corner.
static const float FLUTTER_LAG = 1.5f;

// The share of a plant's height, up from the ground, that is held still.
static const float ROOTED_HEIGHT = 0.3f;

enum { TRUNK_SLICES = 8, SAMPLE_STEPS = 8 };

struct WeldKeyStruct
{
	int	X, Y, Z;

	bool operator < (const WeldKeyStruct & that) const
	{
		if (X != that.X)
		{
			return X < that.X;
		}
		return (Y != that.Y) ? (Y < that.Y) : (Z < that.Z);
	}
};

struct PieceStruct
{
	PieceStruct() : Textured(0), CutOut(0.0f), Leaf(false), Low(0.0f), High(0.0f) {}

	std::vector<int>		Vertices;
	int						Textured;		// triangles that cover some of the texture
	float						CutOut;
	bool						Leaf;
	float						Low;
	float						High;
};

typedef std::map<int, PieceStruct> PieceMap;

// The middle line of the trunk, or of the plant when it has none.
struct TrunkAxisStruct
{
	TrunkAxisStruct(const Vector3 * vertices, const PieceStruct * trunk, const Vector2 & middle);

	Vector2					Get_Center(float z) const;

	Vector2					Centers[TRUNK_SLICES];
	float						Low;
	float						SliceHeight;
	float						Radius;
};

static int Find_Root(std::vector<int> & parents, int index)
{
	while (parents[index] != index)
	{
		parents[index] = parents[parents[index]];
		index = parents[index];
	}
	return index;
}

static float Flat_Distance(const Vector3 & a, const Vector2 & b)
{
	const float x = a.X - b.X;
	const float y = a.Y - b.Y;
	return (float)sqrt(x * x + y * y);
}

static int Wrap_Texel(float coordinate, int size)
{
	const int texel = (int)floor(coordinate * size) % size;
	return (texel < 0) ? texel + size : texel;
}

// A triangle smeared from a line of the texture, such as the cap under a trunk, shows no cutout of its own.
static bool Covers_Texture(const FoliageAlphaStruct & map, const Vector2 & a, const Vector2 & b, const Vector2 & c)
{
	const float doubled_area = (b.X - a.X) * (c.Y - a.Y) - (c.X - a.X) * (b.Y - a.Y);
	return (float)fabs(doubled_area) * map.Width * map.Height >= 1.0f;
}

// The share of a triangle's texture that is cut out.
static float Get_Cut_Out(const FoliageAlphaStruct & map, const Vector2 & a, const Vector2 & b, const Vector2 & c)
{
	if (map.Width == 0 || map.Height == 0)
	{
		return 0.0f;
	}
	int cut_out = 0;
	int samples = 0;
	for (int i=1;i<SAMPLE_STEPS-1;++i)
	{
		for (int j=1;j<SAMPLE_STEPS-i;++j)
		{
			const int k = SAMPLE_STEPS - i - j;
			const float u = (a.X * i + b.X * j + c.X * k) / SAMPLE_STEPS;
			const float v = (a.Y * i + b.Y * j + c.Y * k) / SAMPLE_STEPS;
			if (map.CutOut[Wrap_Texel(v, map.Height) * map.Width + Wrap_Texel(u, map.Width)])
			{
				++cut_out;
			}
			++samples;
		}
	}
	return (float)cut_out / samples;
}

// Sorts the polygons into connected pieces. Each vertex's piece is named by the vertex in piece_of.
static void Find_Pieces(const Vector3 * vertices, const Vector2 * uvs, int vertex_count, const Vector3i16 * polygons,
	const FoliageAlphaStruct * const * polygon_alphas, int polygon_count, PieceMap & pieces, std::vector<int> & piece_of)
{
	std::map<WeldKeyStruct, int> welds;
	std::vector<int> welded(vertex_count);
	std::vector<int> parents(vertex_count);
	for (int i=0;i<vertex_count;++i)
	{
		WeldKeyStruct key;
		key.X = (int)floor(vertices[i].X / WELD_DISTANCE + 0.5f);
		key.Y = (int)floor(vertices[i].Y / WELD_DISTANCE + 0.5f);
		key.Z = (int)floor(vertices[i].Z / WELD_DISTANCE + 0.5f);
		welded[i] = welds.insert(std::make_pair(key, i)).first->second;
		parents[i] = i;
	}
	for (int i=0;i<polygon_count;++i)
	{
		const int root = Find_Root(parents, welded[polygons[i].I]);
		parents[Find_Root(parents, welded[polygons[i].J])] = root;
		parents[Find_Root(parents, welded[polygons[i].K])] = root;
	}

	for (int i=0;i<polygon_count;++i)
	{
		PieceStruct & piece = pieces[Find_Root(parents, welded[polygons[i].I])];
		const FoliageAlphaStruct * alpha = polygon_alphas[i];
		if (alpha == nullptr)
		{
			continue;
		}
		const Vector2 & a = uvs[polygons[i].I];
		const Vector2 & b = uvs[polygons[i].J];
		const Vector2 & c = uvs[polygons[i].K];
		if (Covers_Texture(*alpha, a, b, c))
		{
			piece.Textured++;
			piece.CutOut += Get_Cut_Out(*alpha, a, b, c);
		}
	}

	piece_of.resize(vertex_count);
	for (int i=0;i<vertex_count;++i)
	{
		piece_of[i] = Find_Root(parents, welded[i]);
	}
}

TrunkAxisStruct::TrunkAxisStruct(const Vector3 * vertices, const PieceStruct * trunk, const Vector2 & middle)
{
	// The trunk's centre in slices up its height, so a leaning trunk is followed. Without a trunk the plant grows from its middle.
	int center_counts[TRUNK_SLICES];
	for (int i=0;i<TRUNK_SLICES;++i)
	{
		Centers[i] = middle;
		center_counts[i] = 0;
	}
	Low = (trunk != nullptr) ? trunk->Low : 0.0f;
	SliceHeight = (trunk != nullptr) ? std::max(trunk->High - trunk->Low, WELD_DISTANCE) / TRUNK_SLICES : 1.0f;
	Radius = 0.0f;
	if (trunk != nullptr)
	{
		for (int i=0;i<TRUNK_SLICES;++i)
		{
			Centers[i].Set(0.0f, 0.0f);
		}
		for (size_t i=0;i<trunk->Vertices.size();++i)
		{
			const Vector3 & vertex = vertices[trunk->Vertices[i]];
			const int slice = std::min((int)((vertex.Z - Low) / SliceHeight), TRUNK_SLICES - 1);
			Centers[slice].X += vertex.X;
			Centers[slice].Y += vertex.Y;
			center_counts[slice]++;
		}
		for (int i=0;i<TRUNK_SLICES;++i)
		{
			if (center_counts[i] > 0)
			{
				Centers[i].X /= center_counts[i];
				Centers[i].Y /= center_counts[i];
			}
			else if (i > 0)
			{
				Centers[i] = Centers[i - 1];
			}
		}
		for (size_t i=0;i<trunk->Vertices.size();++i)
		{
			const Vector3 & vertex = vertices[trunk->Vertices[i]];
			if (vertex.Z < Low + SliceHeight)
			{
				Radius = std::max(Radius, Flat_Distance(vertex, Centers[0]));
			}
		}
	}
}

Vector2 TrunkAxisStruct::Get_Center(float z) const
{
	// Between slice centres the axis runs straight, so neighbouring vertices never jump apart.
	const float place = WWMath::Clamp((z - Low) / SliceHeight - 0.5f, 0.0f, (float)(TRUNK_SLICES - 1));
	const int slice = std::min((int)place, TRUNK_SLICES - 2);
	const float part = place - slice;
	return Vector2(Centers[slice].X + (Centers[slice + 1].X - Centers[slice].X) * part,
		Centers[slice].Y + (Centers[slice + 1].Y - Centers[slice].Y) * part);
}

static void Flutter_Card(const Vector3 * vertices, const PieceStruct & piece, const std::vector<int> & solid,
	const std::vector<Vector2> & axes, const std::vector<float> & levers, std::vector<FoliageFlexStruct> & flexes)
{
	// The card hangs from its vertex nearest the wood.
	int stem = piece.Vertices[0];
	float nearest = -1.0f;
	Vector3 center(0.0f, 0.0f, 0.0f);
	Vector2 box_low(vertices[stem].X, vertices[stem].Y);
	Vector2 box_high = box_low;
	for (size_t i=0;i<piece.Vertices.size();++i)
	{
		const int index = piece.Vertices[i];
		const Vector3 & vertex = vertices[index];
		center += vertex;
		box_low.X = std::min(box_low.X, vertex.X);
		box_low.Y = std::min(box_low.Y, vertex.Y);
		box_high.X = std::max(box_high.X, vertex.X);
		box_high.Y = std::max(box_high.Y, vertex.Y);

		float distance = Flat_Distance(vertex, axes[index]);
		distance *= distance;
		for (size_t j=0;j<solid.size();++j)
		{
			const float gap = (vertices[solid[j]] - vertex).Length2();
			distance = (j == 0) ? gap : std::min(distance, gap);
		}
		if (nearest < 0.0f || distance < nearest)
		{
			nearest = distance;
			stem = index;
		}
	}
	center /= (float)piece.Vertices.size();

	// A card the trunk runs through hangs from the trunk instead.
	const Vector2 & axis = axes[stem];
	const bool around_trunk = axis.X > box_low.X && axis.X < box_high.X && axis.Y > box_low.Y && axis.Y < box_high.Y;
	std::vector<float> reaches(piece.Vertices.size());
	float size = WELD_DISTANCE;
	for (size_t i=0;i<piece.Vertices.size();++i)
	{
		const int index = piece.Vertices[i];
		reaches[i] = around_trunk ? levers[index] : (vertices[index] - vertices[stem]).Length();
		size = std::max(size, reaches[i]);
	}

	const float seed = center.X * 12.9898f + center.Y * 78.233f + center.Z * 37.719f;
	const float phase = (seed - (float)floor(seed)) * 2.0f * WWMATH_PI;
	const float amount = std::min(size, MAX_FLUTTER_SIZE) * FLUTTER_SHARE;
	for (size_t i=0;i<piece.Vertices.size();++i)
	{
		FoliageFlexStruct & flex = flexes[piece.Vertices[i]];
		flex.Flutter = amount * reaches[i] / size;
		flex.Phase = phase - FLUTTER_LAG * reaches[i] / size;
	}
}

bool Find_Foliage_Flex(const Vector3 * vertices, const Vector2 * uvs, int vertex_count, const Vector3i16 * polygons,
	const FoliageAlphaStruct * const * polygon_alphas, int polygon_count, std::vector<FoliageFlexStruct> & flexes)
{
	PieceMap pieces;
	std::vector<int> piece_of;
	Find_Pieces(vertices, uvs, vertex_count, polygons, polygon_alphas, polygon_count, pieces, piece_of);

	Vector2 middle(0.0f, 0.0f);
	float low = vertices[0].Z;
	float high = vertices[0].Z;
	for (int i=0;i<vertex_count;++i)
	{
		const float z = vertices[i].Z;
		middle.X += vertices[i].X / vertex_count;
		middle.Y += vertices[i].Y / vertex_count;
		low = std::min(low, z);
		high = std::max(high, z);
		PieceMap::iterator found = pieces.find(piece_of[i]);
		if (found == pieces.end())
		{
			continue;
		}
		PieceStruct & piece = found->second;
		piece.Low = piece.Vertices.empty() ? z : std::min(piece.Low, z);
		piece.High = piece.Vertices.empty() ? z : std::max(piece.High, z);
		piece.Vertices.push_back(i);
	}

	// The tallest solid piece is the trunk.
	bool any_leaf = false;
	std::vector<int> solid;
	const PieceStruct * trunk = nullptr;
	for (PieceMap::iterator it = pieces.begin(); it != pieces.end(); ++it)
	{
		PieceStruct & piece = it->second;
		piece.Leaf = piece.CutOut > 0.0f && piece.CutOut / piece.Textured >= LEAF_CUTOUT;
		if (piece.Leaf)
		{
			any_leaf = true;
			continue;
		}
		solid.insert(solid.end(), piece.Vertices.begin(), piece.Vertices.end());
		if (trunk == nullptr || piece.High - piece.Low > trunk->High - trunk->Low)
		{
			trunk = &piece;
		}
	}
	if (!any_leaf)
	{
		return false;
	}

	const TrunkAxisStruct axis(vertices, trunk, middle);
	const float rooted = std::max((high - low) * ROOTED_HEIGHT, WELD_DISTANCE);
	std::vector<Vector2> axes(vertex_count);
	std::vector<float> levers(vertex_count);
	float longest = WELD_DISTANCE;
	for (int i=0;i<vertex_count;++i)
	{
		axes[i] = axis.Get_Center(vertices[i].Z);
		levers[i] = std::max(Flat_Distance(vertices[i], axes[i]) - axis.Radius, 0.0f);
		longest = std::max(longest, levers[i]);
	}

	flexes.resize(vertex_count);
	for (int i=0;i<vertex_count;++i)
	{
		const float root = WWMath::Clamp((vertices[i].Z - low) / rooted, 0.0f, 1.0f);
		const float out = std::max(Flat_Distance(vertices[i], axes[i]), WELD_DISTANCE);
		const float share = levers[i] * levers[i] / longest * root / out;
		flexes[i].ReachX = (vertices[i].X - axes[i].X) * share;
		flexes[i].ReachY = (vertices[i].Y - axes[i].Y) * share;
		flexes[i].Flutter = 0.0f;
		flexes[i].Phase = 0.0f;
	}

	for (PieceMap::const_iterator it = pieces.begin(); it != pieces.end(); ++it)
	{
		if (it->second.Leaf)
		{
			Flutter_Card(vertices, it->second, solid, axes, levers, flexes);
		}
	}
	return true;
}
