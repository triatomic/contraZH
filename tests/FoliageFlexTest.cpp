#ifdef NDEBUG
#undef NDEBUG
#endif

#include "foliageflex.h"
#include "WWMath/vector2.h"
#include "WWMath/vector3.h"
#include "WWMath/vector3i.h"

#include <cassert>
#include <cmath>
#include <vector>

namespace
{

const int TEXTURE_SIZE = 64;

struct TestMesh
{
	std::vector<Vector3> vertices;
	std::vector<Vector2> uvs;
	std::vector<Vector3i16> polygons;

	int addVertex(float x, float y, float z, float u, float v)
	{
		vertices.push_back(Vector3(x, y, z));
		uvs.push_back(Vector2(u, v));
		return static_cast<int>(vertices.size()) - 1;
	}

	void addTriangle(int a, int b, int c)
	{
		polygons.push_back(Vector3i16(static_cast<unsigned short>(a), static_cast<unsigned short>(b), static_cast<unsigned short>(c)));
	}
};

// The top half is cut out in stripes like a leaf, and the bottom half is solid bark.
FoliageAlphaStruct makeTexture()
{
	FoliageAlphaStruct alpha;
	alpha.Width = TEXTURE_SIZE;
	alpha.Height = TEXTURE_SIZE;
	alpha.CutOut.resize(TEXTURE_SIZE * TEXTURE_SIZE);
	for (int y = 0; y < TEXTURE_SIZE / 2; ++y)
	{
		for (int x = 0; x < TEXTURE_SIZE; ++x)
		{
			alpha.CutOut[y * TEXTURE_SIZE + x] = y < 4 || (x / 4) % 2 == 0;
		}
	}
	return alpha;
}

// A square trunk 40 high. Its cap maps to the texture's bottom edge, where sampling wraps to the cut out top row.
int addTrunk(TestMesh& mesh)
{
	const float corners[5][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
	for (int i = 0; i < 5; ++i)
	{
		mesh.addVertex(corners[i][0], corners[i][1], 0.0f, i / 4.0f, 1.0f);
		mesh.addVertex(corners[i][0], corners[i][1], 40.0f, i / 4.0f, 0.6f);
	}
	for (int i = 0; i < 4; ++i)
	{
		mesh.addTriangle(i * 2, i * 2 + 2, i * 2 + 1);
		mesh.addTriangle(i * 2 + 1, i * 2 + 2, i * 2 + 3);
	}
	mesh.addTriangle(0, 4, 2);
	mesh.addTriangle(0, 6, 4);
	return static_cast<int>(mesh.vertices.size());
}

// A card from the trunk's side out along x. Its first two vertices are the stem's.
int addCard(TestMesh& mesh, float z)
{
	const int first = mesh.addVertex(1.5f, -3.0f, z, 0.0f, 0.45f);
	mesh.addVertex(1.5f, 3.0f, z, 1.0f, 0.45f);
	mesh.addVertex(16.5f, -3.0f, z, 0.0f, 0.1f);
	mesh.addVertex(16.5f, 3.0f, z, 1.0f, 0.1f);
	mesh.addTriangle(first, first + 1, first + 2);
	mesh.addTriangle(first + 2, first + 1, first + 3);
	return first;
}

bool findFlex(const TestMesh& mesh, const FoliageAlphaStruct* alpha, std::vector<FoliageFlexStruct>& flexes)
{
	const std::vector<const FoliageAlphaStruct*> alphas(mesh.polygons.size(), alpha);
	return Find_Foliage_Flex(&mesh.vertices[0], &mesh.uvs[0], static_cast<int>(mesh.vertices.size()),
		&mesh.polygons[0], &alphas[0], static_cast<int>(mesh.polygons.size()), flexes);
}

void testTree()
{
	const FoliageAlphaStruct alpha = makeTexture();
	TestMesh mesh;
	const int trunkVertices = addTrunk(mesh);
	const int highCard = addCard(mesh, 35.0f);
	const int groundCard = addCard(mesh, 0.0f);

	std::vector<FoliageFlexStruct> flexes;
	assert(findFlex(mesh, &alpha, flexes));
	assert(flexes.size() == mesh.vertices.size());

	for (int i = 0; i < trunkVertices; ++i)
	{
		assert(flexes[i].Flutter == 0.0f);
		assert(std::fabs(flexes[i].ReachX) < 0.001f && std::fabs(flexes[i].ReachY) < 0.001f);
	}

	// The card's far end flutters most and bends outward.
	assert(flexes[highCard + 2].Flutter > 0.0f && flexes[highCard + 3].Flutter > 0.0f);
	assert(flexes[highCard + 2].Flutter > flexes[highCard].Flutter);
	assert(flexes[highCard + 2].ReachX > 0.0f);
	assert(flexes[highCard + 2].ReachX > flexes[highCard].ReachX);

	for (int i = groundCard; i < groundCard + 4; ++i)
	{
		assert(flexes[i].ReachX == 0.0f && flexes[i].ReachY == 0.0f);
	}
}

void testNoLeaves()
{
	const FoliageAlphaStruct alpha = makeTexture();
	std::vector<FoliageFlexStruct> flexes;

	TestMesh trunk;
	addTrunk(trunk);
	assert(!findFlex(trunk, &alpha, flexes));

	TestMesh untextured;
	addTrunk(untextured);
	addCard(untextured, 35.0f);
	assert(!findFlex(untextured, nullptr, flexes));
}

}

int main()
{
	testTree();
	testNoLeaves();
	return 0;
}
