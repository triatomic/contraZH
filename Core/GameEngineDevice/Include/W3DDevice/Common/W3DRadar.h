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

// FILE: W3DRadar.h ///////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, January 2002
// Desc:   W3D radar implementation, this has the necessary device dependent drawing
//				 necessary for the radar

///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/Radar.h"
#include "W3DDevice/Common/W3DRadarArt.h"
#include "WW3D2/ww3dformat.h"
#include <vector>

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class TextureClass;
class SurfaceClass;
class TerrainLogic;
class DisplayString;

// PROTOTYPES /////////////////////////////////////////////////////////////////////////////////////
//-------------------------------------------------------------------------------------------------
/** One rect of a radar blip, in screen pixels. */
//-------------------------------------------------------------------------------------------------
struct RadarBlipRect
{
	Int x;
	Int y;
	Int size;
	Color color;
};
typedef std::vector<RadarBlipRect> RadarBlipRectVec;

//-------------------------------------------------------------------------------------------------
/** One shape of a radar blip, its top left corner in screen pixels. */
//-------------------------------------------------------------------------------------------------
struct RadarBlipSprite
{
	const Image *image;
	Int x;
	Int y;
	Color color;
};
typedef std::vector<RadarBlipSprite> RadarBlipSpriteVec;

//-------------------------------------------------------------------------------------------------
/** W3D radar class.  This has the device specific implementation of the radar such as
	* the drawing routines */
//-------------------------------------------------------------------------------------------------
class W3DRadar : public Radar
{

public:

	W3DRadar();
	virtual ~W3DRadar() override;

	virtual void xfer( Xfer *xfer ) override;

	virtual void init() override;																		///< subsystem init
	virtual void update() override;																	///< subsystem update
	virtual void reset() override;																		///< subsystem reset

	virtual void newMap( TerrainLogic *terrain ) override;				///< reset radar for new map

	virtual void draw( Int pixelX, Int pixelY, Int width, Int height ) override;		///< draw the radar

	virtual void clearShroud() override;
	virtual void setShroudLevel(Int x, Int y, CellShroudStatus setting) override; ///< set the shroud level at shroud cell x,y

	virtual void refreshTerrain( TerrainLogic *terrain ) override;
	virtual void refreshObjects() override;

	virtual void notifyViewChanged() override; ///< signals that the camera view has changed

	virtual Bool hasLayouts() const override { return m_newRadar; }

#if defined(GENONLINE)
	virtual Bool getTerrainImageForStats( UnsignedByte *rgba, UnsignedInt capacity, Int *width, Int *height ) override;	///< the terrain texture as RGBA, read-only

#endif
protected:

	void drawSingleEvent( Int pixelX, Int pixelY, Int width, Int height, Int index );

	Bool legalRadarPoint( Int px, Int py ) const;	///< is the point inside the radar cell grid
	void initializeTextureFormats();				///< find format to use for the radar texture
	void deleteResources();									///< delete resources used
	void drawEvents( Int pixelX, Int pixelY, Int width, Int height);		///< draw all of the radar events
	void drawHeroIcon( Int pixelX, Int pixelY, Int width, Int height, const Coord3D *pos );	//< draw a hero icon
	void drawViewBox( Int pixelX, Int pixelY, Int width, Int height );  ///< draw view box
	void drawLayoutViewBox( const ICoord2D corners[ 4 ], const IRegion2D &clipRegion );
	void drawEventRings( const RadarEvent &event, Int pixelX, Int pixelY, Int width, Int height );
	void drawLayoutBlips( Int pixelX, Int pixelY, Int width, Int height );
	void collectObjectListSprites( const RadarObject *listHead, Int pixelX, Int pixelY, Int width, Int height );	///< append to m_spriteOutlines and m_spriteCores
	void worldToPixel( const Coord3D *world, ICoord2D *pixel, Int pixelX, Int pixelY, Int width, Int height ) const;
	Bool isLayoutPainted() const;					///< is the radar in one of the W3DRadarArt looks
	void updateLayout();										///< repaint the radar when Options.ini RadarLayout changed
	void createTerrainTexture();						///< (re)create the terrain texture in the size the layout needs
	void buildLayoutTerrain( TerrainLogic *terrain );
	void createAtlas();
	void drawClock( Int pixelX, Int pixelY, Int width );	///< the hour of a map that runs through whole days
	void freeClockText();
	void setShroudShades();									///< colors of the shroud in the current layout
	Bool updateShroudTexture();							///< upload the shroud rows that changed, FALSE when there is no shroud to draw
	void buildTerrainTexture( TerrainLogic *terrain );	 ///< create the terrain texture of the radar
	void drawIcons( Int pixelX, Int pixelY, Int width, Int height );	///< draw all of the radar icons
	void updateObjectTexture(TextureClass *texture);
	static Bool canRenderObject( const RadarObject *rObj, const Player *localPlayer );
	static UnsignedByte stealthBlinkAlpha();	///< the alpha a stealthed object blinks at this frame
	void renderObjectList( const RadarObject *listHead, TextureClass *texture );
	void collectObjectListBlips( const RadarObject *listHead, Int pixelX, Int pixelY, Int width, Int height );	///< append to m_blipOutlines and m_blipCores
	void getTerrainTone( RGBColor *color, Real manMadeFraction, Real sandFraction ) const;	///< mix of the three tones
	void interpolateColorForHeight( RGBColor *color,
																	Real height,
																	Real hiZ,
																	Real midZ,
																	Real loZ );		///< "shade" color according to height value
	void reconstructViewBox();							///< remake the view box
	void radarToPixel( const ICoord2D *radar, ICoord2D *pixel,
										 Int radarUpperLeftX, Int radarUpperLeftY,
										 Int radarWidth, Int radarHeight );  ///< convert radar coord to pixel location

	RadarBlipRectVec m_blipOutlines;							///< blip outlines of this frame
	RadarBlipRectVec m_blipCores;									///< blip cores of this frame
	RadarBlipSpriteVec m_spriteOutlines;
	RadarBlipSpriteVec m_spriteCores;

	WW3DFormat m_terrainTextureFormat;						///< format to use for terrain texture
	Image *m_terrainImage;												///< terrain image abstraction for drawing
	TextureClass *m_terrainTexture;								///< terrain background texture
	Int m_terrainScale;														///< texels of the terrain texture per radar cell along each axis

	WW3DFormat m_overlayTextureFormat;						///< format to use for overlay texture
	Image *m_overlayImage;												///< overlay image abstraction for drawing
	TextureClass *m_overlayTexture;								///< overlay texture

	WW3DFormat m_shroudTextureFormat;							///< format to use for shroud texture
	Image *m_shroudImage;													///< shroud image abstraction for drawing
	TextureClass *m_shroudTexture;								///< shroud texture
	Int m_shroudTextureWidth;
	Int m_shroudTextureHeight;
	Int m_shroudCellsX;														///< partition cells of the map
	Int m_shroudCellsY;
	std::vector<UnsignedByte> m_shroudCells;			///< RADAR_SHROUD_ value of every cell inside a border one cell wide
	Int m_shroudDirtyLo;													///< first and last cell row to upload, none when lo is above hi
	Int m_shroudDirtyHi;
	UnsignedInt m_shroudShades[ RADAR_SHROUD_SHADES ];	///< in the shroud texture's format

	TextureClass *m_atlasTexture;									///< blip shapes, event rings and clock icons
	Image *m_spriteImages[ RADAR_SPRITE_COUNT ];
	Image *m_spriteOutlineImages[ RADAR_SPRITE_COUNT ];
	Image *m_ringImages[ RADAR_RING_COUNT ];
	Image *m_clockImages[ RADAR_CLOCK_ICON_COUNT ];

	DisplayString *m_clockText;
	Int m_clockMinutes;														///< minutes since midnight that m_clockText shows
	Int m_clockFontSize;

	Int m_textureWidth;														///< width of the radar in cells
	Int m_textureHeight;													///< height of the radar in cells

	// TheSuperHackers @feature cached Options.ini NewRadar, so the drawing code does not have
	// to reach through TheGlobalData for every blip and every terrain cell.
	Bool m_newRadar;															///< draw outlined blips and a shoreline contour

	RadarLayout m_layout;													///< the look the textures are painted in

	// TheSuperHackers @feature Options.ini BlipSize, resolved to screen pixels once at startup.
	Int m_unitBlipSize;												///< screen size of a unit blip core
	Int m_structureBlipSize;									///< screen size of a structure blip core


	//
	// We want to keep a flag that tells us when to reconstruct the view box.
	// We want to avoid making the view box every frame because the 4 points
	// visible on the edge of the screen will "jitter" unevenly as we translate
	// real world coordinates to integer radar positions.
	//
	Bool m_reconstructViewBox;										///< true when we need to reconstruct the box
	ICoord2D m_viewBox[ 4 ];											///< radar cell points for the 4 corners of view box
#if defined(GENONLINE)
	UnsignedInt m_lastOverlayStep;								///< refresh step of the logic frame the overlay was last drawn for
#endif
};
