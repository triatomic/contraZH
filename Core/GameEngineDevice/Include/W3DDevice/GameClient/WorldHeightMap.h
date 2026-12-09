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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////


// WorldHeightMap.h
// Class to encapsulate height map.
// Author: John Ahlquist, April 2001

#pragma once

#include "Lib/BaseType.h"
#include "WWLib/refcount.h"
#include "WWMath/vector3.h"
#include "W3DDevice/GameClient/TileData.h"
#include "Common/MapObject.h"

#include "Common/STLTypedefs.h"
typedef std::vector<ICoord2D> VecICoord2D;
typedef UnsignedShort HeightSampleType;	//type of data to store in heightmap, changed to short (2bytes) to allow more height difference

/** MapObject class
Not ref counted.  Do not store pointers to this class.  */

#define VERTEX_BUFFER_TILE_LENGTH 32 //tiles of side length 32 (grid of 33x33 vertices).
#define VERTS_IN_BLOCK_ROW (VERTEX_BUFFER_TILE_LENGTH + 1)
#define HEIGHTMAP_VERTEX_NUM (VERTEX_BUFFER_TILE_LENGTH * 2 * VERTEX_BUFFER_TILE_LENGTH * 2)
#define HEIGHTMAP_POLYGON_NUM (VERTEX_BUFFER_TILE_LENGTH * VERTEX_BUFFER_TILE_LENGTH * 2)

#define K_MIN_HEIGHT  0
#define K_MAX_HEIGHT  255

#define NUM_SOURCE_TILES ((TEXTURE_WIDTH/TILE_PIXEL_EXTENT)*(TEXTURE_WIDTH/TILE_PIXEL_EXTENT))
#define NUM_BLEND_TILES 16192
#define NUM_CLIFF_INFO 32384
#define FLAG_VAL 0x7ADA0000

// For backwards compatiblity.
#define TEX_PATH_LEN 256


/// Struct in memory.
typedef struct {
	Int globalTextureClass;
	Int firstTile;
	Int numTiles;
	Int width;
	Int isBlendEdgeTile; ///< True if the texture contains blend edges.
	AsciiString name;
	ICoord2D positionInTexture;
} TXTextureClass;

typedef enum {POS_X, POS_Y, NEG_X, NEG_Y} TVDirection;
// Map files store cliff UVs relative to this width, independently of the render atlas.
#define CLIFF_UV_REFERENCE_WIDTH 2048

/// Struct in memory.
typedef struct {
	Real	u0, v0;	 // Upper left uv
	Real	u1, v1;	 // Lower left uv
	Real	u2, v2;	 // Lower right uv
	Real	u3, v3;	 // Upper right uv
	Bool  flip;
	Bool	mutant;  // Mutant mapping needed to get this to fit.
	Short tileIndex; // Tile texture.
} TCliffInfo;

// TheSuperHackers @feature Palette size, unrelated to NUM_SOURCE_TILES. Was 256,
// too few for mods (Contra defines 309 terrain types).
#define NUM_TEXTURE_CLASSES 1024

// Atlas slots along each side of the seabed's slot lookup, which terrainshadow.hlsl divides by too.
#define CLASS_MAP_SLOTS (TEXTURE_WIDTH/TILE_PIXEL_EXTENT)

// Bytes a cell of painted stochastic terrain takes: strength, seed and blending rate.
#define STOCHASTIC_BYTES 3


class TextureClass;
class ChunkInputStream;
class InputStream;
class File;
class OutputStream;
class DataChunkInput;
struct DataChunkInfo;
class TerrainTextureClass;
class TerrainNormalTextureClass;
class TerrainHeightTextureClass;
#if defined(RTS_ZEROHOUR)
class TerrainEmissiveTextureClass;
#endif
class AlphaTerrainTextureClass;
class AlphaEdgeTextureClass;

#define NUM_ALPHA_TILES 12

class WorldHeightMap : public RefCountClass,
                       public WorldHeightMapInterfaceClass
{
	friend class TerrainTextureClass;
	friend class TerrainNormalTextureClass;
	friend class TerrainHeightTextureClass;
#if defined(RTS_ZEROHOUR)
	friend class TerrainEmissiveTextureClass;
#endif
	friend class AlphaTerrainTextureClass;
	friend class AlphaEdgeTextureClass;

#define NO_EVAL_TILING_MODES

public:

	struct DrawArea
	{
		Int originX;
		Int originY;
		Int sizeX;
		Int sizeY;
	};

#ifdef EVAL_TILING_MODES
	enum {TILE_4x4, TILE_6x6, TILE_8x8} m_tileMode;
#endif
	enum {
		NORMAL_DRAW_WIDTH = 1 + 4*VERTEX_BUFFER_TILE_LENGTH,
		NORMAL_DRAW_HEIGHT = 1 + 4*VERTEX_BUFFER_TILE_LENGTH,
		LOW_ANGLE_DRAW_WIDTH = 1 + (NORMAL_DRAW_WIDTH-1) * 2,
		LOW_ANGLE_DRAW_HEIGHT = 1 + (NORMAL_DRAW_HEIGHT-1) * 2,
		FREE_CAM_DRAW_WIDTH = 1 + (NORMAL_DRAW_WIDTH-1) * 4,
		FREE_CAM_DRAW_HEIGHT = 1 + (NORMAL_DRAW_HEIGHT-1) * 4,
	};

	// We need to expose this for the blending of textures for copy mode
	Short  *m_extraBlendTileNdxes;  ///< matches m_Data, indexes into m_extraBlendedTiles.  0 means no blend info.	
	Short  *m_blendTileNdxes;  ///< matches m_Data, indexes into m_blendedTiles.  0 means no blend info.	
	TBlendTileInfo	m_blendedTiles[NUM_BLEND_TILES];
	TBlendTileInfo	m_extraBlendedTiles[NUM_BLEND_TILES];
	Int m_numBlendedTiles;	// Number of blended tiles created from bitmap tiles.

protected:
	Int m_width;				///< Height map width.
	Int m_height;				///< Height map height (y size of array).
	Int m_borderSize;		///< Non-playable border area.
	VecICoord2D m_boundaries;	///< the in-game boundaries
	Int m_dataSize;			///< size of m_data.
	HeightSampleType *m_data;	///< array of z(height) values in the height map.

  UnsignedByte *m_seismicUpdateFlag;  ///< array of bits to prevent ovelapping physics-update regions from doubling effects on shared cells
  UnsignedInt   m_seismicUpdateWidth; ///< width of the array holding SeismicUpdateFlags
  Real         *m_seismicZVelocities; ///< how fast is the dirt rising/falling at this location

  UnsignedByte *m_cellFlipState;	///< array of bits to indicate the flip state of each cell.
	Int m_flipStateWidth;			///< with of the array holding cellFlipState
	UnsignedByte *m_cellCliffState;	///< array of bits to indicate the cliff state of each cell.


	/// Texture indices.
	Short  *m_tileNdxes;  ///< matches m_Data, indexes into m_SourceTiles.
	Short  *m_cliffInfoNdxes;  ///< matches m_Data, indexes into m_cliffInfo.	 0 means no cliff info.
	
	/// Painted stochastic terrain, STOCHASTIC_BYTES per cell matching m_data: strength, seed and blending rate. Null when none is painted.
	UnsignedByte *m_stochasticData;
	TextureClass *m_stochasticTex;	///< m_stochasticData as the seabed shaders read it, on the water height texture's layout
	Bool m_stochasticTexDirty;	///< m_stochasticData changed since m_stochasticTex was filled
	Real m_stochasticTexExponent;	///< the unpainted weight exponent m_stochasticTex was filled with
	UnsignedInt m_stochasticTexVersion;	///< counts fills of m_stochasticTex

	Int m_numBitmapTiles;	// Number of tiles initialized from bitmaps in m_SourceTiles.
	Int m_numEdgeTiles;	// Number of tiles initialized from bitmaps in m_SourceTiles.

	TileData			*m_sourceTiles[NUM_SOURCE_TILES];	///< Tiles for m_textureClasses
	TileData			*m_edgeTiles[NUM_SOURCE_TILES];	///< Tiles for m_textureClasses
	TileData			*m_sourceNormalTiles[NUM_SOURCE_TILES];	///< Normal map tiles matching m_sourceTiles, null where a class has none
	Bool				m_hasNormalTiles;	///< Some texture class has a normal map
	TileData			*m_sourceHeightTiles[NUM_SOURCE_TILES];	///< Height map tiles matching m_sourceTiles, null where a class has none

#if defined(RTS_ZEROHOUR)
	TileData *m_sourceEmissiveTiles[NUM_SOURCE_TILES];
	Bool m_hasEmissiveTiles;
	TerrainEmissiveTextureClass *m_terrainEmissiveTex;
	Real m_terrainEmissiveScale;
	Bool m_terrainEmissiveTexFailed;
#endif

	TCliffInfo	m_cliffInfo[NUM_CLIFF_INFO];
	Int m_numCliffInfo; ///< Number of cliffInfo's used in m_cliffInfo.

	// Texture classes.  There is one texture class for each bitmap read in.
	// A class may have more than one tile.  For example, if the grass bitmap is
	// 128x128, it creates 4 64x64 tiles, so the grass texture class will have 4 tiles.
	int m_numTextureClasses;
	TXTextureClass m_textureClasses[NUM_TEXTURE_CLASSES];

	// Edge Texture classes.  There is one texture class for each bitmap read in.
	// An edge class will normally have 4 tiles.
	int m_numEdgeTextureClasses;
	TXTextureClass m_edgeTextureClasses[NUM_TEXTURE_CLASSES];

	/** The actual texture used to render the 3d mesh.  Note that it is
	 basically m_SourceTiles laid out in rows, so by itself it is not useful.
	 Use GetUVData to get the mapping info for height cells to map into the
	 texture. */
	TerrainTextureClass *m_terrainTex;
	Int	m_terrainTexHeight; /// Height of m_terrainTex allocated.
	/** The normal maps laid out like m_terrainTex, so the same UVs index both. */
	TerrainNormalTextureClass *m_terrainNormalTex;
	/** The heights the textures blend by, laid out like m_terrainTex. */
	TerrainHeightTextureClass *m_terrainHeightTex;
	Bool m_terrainHeightTexFailed; ///< The height atlas failed to build, so it is not tried again
	/** Per atlas slot, the texture block it belongs to, for the seabed's hex tiling. */
	TextureClass *m_terrainClassMap;
	TerrainTextureClass *m_terrainClassMapAtlas;	///< the atlas m_terrainClassMap was built for
	/** Each texture's sun glint strength and gloss from Terrain.ini, laid out like m_terrainTex. */
	TextureClass *m_terrainGlintMap;
	TerrainTextureClass *m_terrainGlintMapAtlas;	///< the atlas m_terrainGlintMap was built for
	Real m_terrainGlintMapGloss;	///< the default gloss m_terrainGlintMap was built with
	Real m_terrainGlintStrengthScale;	///< the strength a full red channel stands for
	Real m_terrainGlintGlossScale;	///< the gloss a full green channel stands for
	/** The texture that contains the alpha edge tiles that get blended on
			top of the base texture. getAlphaUVData does the mapping. */
	AlphaTerrainTextureClass *m_alphaTerrainTex;
	Int	m_alphaTexHeight; /// Height of m_alphaTerrainTex allocated.

	/** The texture that contains custom blend edge tiles. */
	AlphaEdgeTextureClass *m_alphaEdgeTex;
	Int	m_alphaEdgeHeight; /// Height of m_alphaEdgeTex allocated.

	/// Drawing info - re the part of the map that is being drawn.
	Int m_drawOriginX;
	Int m_drawOriginY;
	Int m_drawWidthX;
	Int m_drawHeightY;

	/// Tiles that hold the alpha channel info.
	static TileData *m_alphaTiles[NUM_ALPHA_TILES];


protected:
	TileData *getSourceTile(UnsignedInt ndx) { if (ndx<NUM_SOURCE_TILES) return(m_sourceTiles[ndx]); return(nullptr); };
	TileData *getEdgeTile(UnsignedInt ndx) { if (ndx<NUM_SOURCE_TILES) return(m_edgeTiles[ndx]); return(nullptr); };
	TileData *getSourceNormalTile(UnsignedInt ndx) { if (ndx<NUM_SOURCE_TILES) return(m_sourceNormalTiles[ndx]); return(nullptr); };
	TileData *getSourceHeightTile(UnsignedInt ndx) { if (ndx<NUM_SOURCE_TILES) return(m_sourceHeightTiles[ndx]); return(nullptr); };
	/// UV mapping data for a cell to map into the terrain texture.
	void getUVForNdx(Int ndx, float *minU, float *minV, float *maxU, float*maxV);
	Bool getUVForTileIndex(Int ndx, Short tileNdx, float U[4], float V[4]);
	Int getTextureClassFromNdx(Int tileNdx);
	void readTexClass(TXTextureClass *texClass, TileData **tileData);
	Bool readMapTiles(TXTextureClass *texClass, const char *textureName, Int numRows, const char *suffix, TileData **tiles);
	Int updateTileTexturePositions(Int *edgeHeight); ///< Places each tile in the texture.
	void initCliffFlagsFromHeights();
	void setCellCliffFlagFromHeights(Int xIndex, Int yIndex);

protected:	 // file reader callbacks.
	static Bool ParseHeightMapDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
	Bool ParseHeightMapData(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseSizeOnlyInChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
	Bool ParseSizeOnly(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseBlendTileDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
	Bool ParseBlendTileData(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseWorldDictDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseObjectsDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseObjectDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
	Bool ParseObjectData(DataChunkInput &file, DataChunkInfo *info, void *userData, Bool readDict);
	static Bool ParseLightingDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);
	static Bool ParseStochasticDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData);

protected:
	WorldHeightMap();			///< Simple constructor for WorldHeightMapEdit class.

public: // constructors/destructors
	WorldHeightMap(ChunkInputStream *pFile, Bool bHMapOnly=false);	// read from file.
	virtual ~WorldHeightMap() override;			// destroy.

public:  // Boundary info
	const VecICoord2D& getAllBoundaries() const { return m_boundaries; }

public:  // height map info.
	static Int getMinHeightValue() {return K_MIN_HEIGHT;}
	/// Highest value a height sample can have: K_MAX_HEIGHT times the HeightMapScale of the map.
	static Int getMaxHeightValue();
	static Bool isValidTotalMapSize(Int width, Int height, Int borderSize); ///< Within MAX_MAP_DIMENSION and MAX_MAP_AREA, width and height include the border
	static Bool isValidPlayableMapSize(Int width, Int height, Int borderSize); ///< Width and height exclude the border

	HeightSampleType *getDataPtr() {return m_data;}


	Int getXExtent() const {return m_width;}	///<number of vertices in x
	Int getYExtent() const {return m_height;}	///<number of vertices in y

	IRegion2D getLogicalBounds() const
	{
		IRegion2D bounds;
		bounds.lo.x = -m_borderSize;
		bounds.lo.y = -m_borderSize;
		bounds.hi.x = m_width - m_borderSize;
		bounds.hi.y = m_height - m_borderSize;
		return bounds;
	}

	Region2D getDrawRegion2D();

	Int getDrawOrgX() {return m_drawOriginX;}
	Int getDrawOrgY() {return m_drawOriginY;}

	Int getDrawWidth() {return m_drawWidthX;}
	Int getDrawHeight() {return m_drawHeightY;}
	void setDrawWidth(Int width) {DEBUG_ASSERTCRASH(width <= m_width, ("Draw width must not exceed map width")); m_drawWidthX = width;}
	void setDrawHeight(Int height) {DEBUG_ASSERTCRASH(height <= m_height, ("Draw height must not exceed map height")); m_drawHeightY = height;}
	virtual Int getBorderSize() override {return m_borderSize;}
  Int getBorderSizeInline() const { return m_borderSize; }
	/// Get height with the offset that HeightMapRenderObjClass uses built in.
	HeightSampleType getDisplayHeight(Int x, Int y) { return m_data[x+m_drawOriginX+m_width*(y+m_drawOriginY)];}

	/// Get height in normal coordinates.
	HeightSampleType getHeight(Int xIndex, Int yIndex)
	{
		Int ndx = (yIndex*m_width)+xIndex;
		if ((ndx>=0) && (ndx<m_dataSize) && m_data)
			return(m_data[ndx]);
		else
			return(0);
	};

	inline Int getStoredWidth() const {return m_width; }
	inline Int getStoredHeight() const {return m_height; }

	///Faster version of above function without all the safety checks
	HeightSampleType getQuickHeight(Int xIndex, Int yIndex) const
	{
		return m_data[yIndex * m_width + xIndex];
	}

	///Check that the map is flat within logical bounds
	Bool isTerrainFlat(const IRegion2D& bounds) const;

	void getUVForBlend(Int edgeClass, Region2D *range);

	DrawArea createDrawArea(Int xOrg, Int yOrg);
	Bool setDrawArea(const DrawArea& drawArea);
	Bool setDrawOrg(Int xOrg, Int yOrg);

	static void freeListOfMapObjects();

	Int getTextureClassNoBlend(Int xIndex, Int yIndex, Bool baseClass=false);
	Int getTextureClass(Int xIndex, Int yIndex, Bool baseClass=false);
	TXTextureClass getTextureFromIndex( Int textureIndex );

public:  // tile and texture info.
	void setTextureLOD(Int lod);	///< set maximum lod level sent to the hardware.
	TextureClass *getTerrainTexture();  //< generates if needed and returns the terrain texture
#if defined(RTS_ZEROHOUR)
	TextureClass *getTerrainEmissiveTexture();
	Real getTerrainEmissiveScale() const { return m_terrainEmissiveScale; }
#endif
	TextureClass *getTerrainNormalTexture();  //< generates if needed and returns the terrain normal maps, or null when there are none
	TextureClass *getTerrainHeightTexture();  //< generates if needed and returns the heights the textures blend by, or null when the card lacks the format
	TextureClass *getTerrainClassMap();  //< generates if needed and returns the atlas slot lookup the seabed shaders read, or null
	/// Fills if needed and returns the painted stochastic terrain as the seabed shaders read it, with plainExponent
	/// as the hex weight exponent where nothing is painted.
	TextureClass *getStochasticTexture(Real plainExponent);
	Bool hasStochastic() const { return m_stochasticData != nullptr; }
	/// Changes whenever getStochasticTexture refills, so after that call it tells a reader of getStochastic the paint changed.
	UnsignedInt getStochasticVersion() const { return m_stochasticTexVersion; }
	/// The painted strength, seed and blending rate of a cell, all zero where nothing is painted.
	void getStochastic(Int xIndex, Int yIndex, UnsignedByte &strength, UnsignedByte &seed, UnsignedByte &rate) const;
	/// Generates if needed and returns each texture's glint strength and gloss, defaultGloss without a GlintGloss, and what a full channel stands for, or null.
	TextureClass *getTerrainGlintMap(Real defaultGloss, Real &strengthScale, Real &glossScale);
	Int getTerrainTexHeight() const { return m_terrainTexHeight; }
	TextureClass *getAlphaTerrainTexture(); //< generates if needed and returns alpha terrain texture
	TextureClass *getEdgeTerrainTexture(); //< generates if needed and returns blend edge texture
	/// UV mapping data for a cell to map into the terrain texture.  Returns true if the textures had to be stretched for cliffs.
	Bool getUVData(Int xIndex, Int yIndex, float U[4], float V[4]);
	Bool getFlipState(Int xIndex, Int yIndex) const;
	///Faster version of above function without all the safety checks - For people that do checks externally.
	Bool getQuickFlipState(Int xIndex, Int yIndex) const
	{
		return m_cellFlipState[yIndex*m_flipStateWidth + (xIndex >> 3)] & (1<<(xIndex&0x7));
	}

	void setFlipState(Int xIndex, Int yIndex, Bool value);
	void clearFlipStates();
	Bool getCliffState(Int xIndex, Int yIndex) const;
	Bool getExtraAlphaUVData(Int xIndex, Int yIndex, float U[4], float V[4], UnsignedByte alpha[4], Bool *flip, Bool *cliff);
	/// UV mapping data for a cell to map into the alpha terrain texture.
	void getAlphaUVData(Int xIndex, Int yIndex, float U[4], float V[4], UnsignedByte alpha[4], Bool *flip);
	void getTerrainColorAt(Real x, Real y, RGBColor *pColor);
	AsciiString getTerrainNameAt(Real x, Real y);
	Bool isCliffMappedTexture(Int xIndex, Int yIndex);


  Bool getSeismicUpdateFlag(Int xIndex, Int yIndex) const;
  void setSeismicUpdateFlag(Int xIndex, Int yIndex, Bool value);
  void clearSeismicUpdateFlags() ;
  virtual Real getSeismicZVelocity(Int xIndex, Int yIndex) const override;
  virtual void setSeismicZVelocity(Int xIndex, Int yIndex, Real value) override;
  void fillSeismicZVelocities( Real value );
  virtual Real getBilinearSampleSeismicZVelocity( Int x, Int y) override;



public:  // Flat tile texture info.
	TerrainTextureClass *getFlatTexture(Int xCell, Int yCell, Int cellWidth, Int pixelsPerCell);  //< generates and returns the terrain texture

	static void setupAlphaTiles();
	UnsignedByte *getPointerToTileData(Int xIndex, Int yIndex, Int width);
	Bool getRawTileData(Short tileNdx, Int width, UnsignedByte *buffer, Int bufLen);
	UnsignedByte *getRGBAlphaDataForWidth(Int width, TBlendTileInfo *pBlend);

public:  // modify height value
	void setRawHeight(Int xIndex, Int yIndex, HeightSampleType height) {
		Int ndx = (yIndex*m_width)+xIndex;
		if ((ndx>=0) && (ndx<m_dataSize) && m_data) m_data[ndx]=height;
	};
public: // Read tile utilities. jba [7/9/2003]
	static File *openTerrainTexture(AsciiString &path, Bool useMissingTexture=TRUE);
	static Bool readTiles(InputStream *pStrm, TileData **tiles, Int numRows, const char *filename=nullptr);
	static Int countTiles(InputStream *pStrm, Bool *halfTile=nullptr, const char *filename=nullptr);

protected:
	void setCliffState(Int xIndex, Int yIndex, Bool state);

};
