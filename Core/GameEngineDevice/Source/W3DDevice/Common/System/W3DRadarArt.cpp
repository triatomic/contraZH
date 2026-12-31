/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 TheSuperHackers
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

// The pictures the simplified radar's layouts are made of, computed on the CPU without touching the renderer.

#include "W3DDevice/Common/W3DRadarArt.h"

#include "Common/OptionPreferences.h"

#include <algorithm>

namespace
{

typedef std::vector<Real> Plane;

const RGBColor makeColor( Real red, Real green, Real blue )
{
	RGBColor color;
	color.red = red;
	color.green = green;
	color.blue = blue;
	return color;
}

inline Real saturate( Real value )
{
	return std::clamp( value, 0.0f, 1.0f );
}

inline Real smoothStep( Real lo, Real hi, Real value )
{
	const Real t = saturate( (value - lo) / (hi - lo) );
	return t * t * (3.0f - 2.0f * t);
}

inline RGBColor mix( const RGBColor &a, const RGBColor &b, Real t )
{
	return makeColor( a.red + (b.red - a.red) * t, a.green + (b.green - a.green) * t, a.blue + (b.blue - a.blue) * t );
}

inline RGBColor scale( const RGBColor &a, Real t )
{
	return makeColor( a.red * t, a.green * t, a.blue * t );
}

/// Gaussian blur, the edge cells repeating outwards
void blur( Plane &plane, Int width, Int height, Real sigma )
{
	const Int radius = REAL_TO_INT( 3.0f * sigma ) + 1;
	std::vector<Real> kernel( radius * 2 + 1 );
	Real total = 0.0f;
	for( Int i = -radius; i <= radius; ++i )
	{
		kernel[ i + radius ] = expf( -(Real)(i * i) / (2.0f * sigma * sigma) );
		total += kernel[ i + radius ];
	}
	for( size_t k = 0; k < kernel.size(); ++k )
	{
		kernel[ k ] /= total;
	}

	std::vector<Real> line( std::max( width, height ) + radius * 2 );
	for( Int pass = 0; pass < 2; ++pass )
	{
		const Int lines = pass == 0 ? height : width;
		const Int length = pass == 0 ? width : height;
		const Int step = pass == 0 ? 1 : width;
		const Int stride = pass == 0 ? width : 1;
		for( Int n = 0; n < lines; ++n )
		{
			Real *cells = &plane[ n * stride ];
			for( Int i = 0; i < length + radius * 2; ++i )
			{
				line[ i ] = cells[ clampLowFirst( i - radius, 0, length - 1 ) * step ];
			}
			for( Int i = 0; i < length; ++i )
			{
				Real sum = 0.0f;
				for( Int k = 0; k <= radius * 2; ++k )
				{
					sum += line[ i + k ] * kernel[ k ];
				}
				cells[ i * step ] = sum;
			}
		}
	}
}

/// What the look of each layout's ground is made of
struct Palette
{
	RGBColor shallow, deep, foam;
	Real foamAmount;
	RGBColor bridge;
	RGBColor road;
	Real roadAmount;
	Real reliefBlur, reliefStrength, reliefMin, reliefMax;
};

struct Ground
{
	Int width;
	Int height;
	Plane grey;						///< share of rock and pavement
	Plane sand;						///< share of desert sand
	Plane relief;					///< light on the slope, 1 on flat ground
	Plane slope;
	Plane level;					///< height between the map's low and high land, 0 to 1
	Plane water;
	Plane waterWide;
	Plane waterEdge;
	Plane cliffDistance;	///< texels to the edge of a cliff face, negative on the face
	Plane cliffTop;				///< 1 on the high side of a cliff, 0 at its foot
};

void findTones( const RadarTerrainSamples &samples, Ground &ground )
{
	const size_t count = samples.color.size();
	ground.grey.assign( count, 0.0f );
	ground.sand.assign( count, 0.0f );
	for( size_t i = 0; i < count; ++i )
	{
		if( isManMadeTerrainColor( &samples.color[ i ] ) )
		{
			ground.grey[ i ] = 1.0f;
		}
		else if( isSandTerrainColor( &samples.color[ i ] ) )
		{
			ground.sand[ i ] = 1.0f;
		}
	}
	blur( ground.grey, ground.width, ground.height, 1.0f );
	blur( ground.sand, ground.width, ground.height, 1.0f );
}

inline RGBColor toneAt( const Ground &ground, size_t i, const RGBColor &natural, const RGBColor &sand, const RGBColor &grey )
{
	const Real greyShare = ground.grey[ i ];
	const Real sandShare = std::min( ground.sand[ i ], 1.0f - greyShare );
	return makeColor( natural.red + (grey.red - natural.red) * greyShare + (sand.red - natural.red) * sandShare,
		natural.green + (grey.green - natural.green) * greyShare + (sand.green - natural.green) * sandShare,
		natural.blue + (grey.blue - natural.blue) * greyShare + (sand.blue - natural.blue) * sandShare );
}

/// Light the ground from the north west, which reads as raised rather than sunken
void findRelief( const RadarTerrainSamples &samples, Ground &ground, const Palette &palette )
{
	const Real lightX = -0.55f, lightY = 0.55f, lightZ = 0.63f;
	const Int width = ground.width;
	const Int height = ground.height;
	Plane z = samples.groundZ;
	blur( z, width, height, palette.reliefBlur );
	ground.relief.resize( z.size() );
	ground.slope.resize( z.size() );
	for( Int y = 0; y < height; ++y )
	{
		const Int below = std::max( y - 1, 0 );
		const Int above = std::min( y + 1, height - 1 );
		for( Int x = 0; x < width; ++x )
		{
			const Int left = std::max( x - 1, 0 );
			const Int right = std::min( x + 1, width - 1 );
			const Real dx = (z[ y * width + right ] - z[ y * width + left ]) / ((right - left) * samples.cellWidth);
			const Real dy = (z[ above * width + x ] - z[ below * width + x ]) / ((above - below) * samples.cellHeight);
			const Real sx = dx * palette.reliefStrength;
			const Real sy = dy * palette.reliefStrength;
			const Real light = (lightZ - sx * lightX - sy * lightY) / (lightZ * sqrtf( 1.0f + sx * sx + sy * sy ));
			ground.relief[ y * width + x ] = clampLowFirst( light, palette.reliefMin, palette.reliefMax );
			ground.slope[ y * width + x ] = sqrtf( dx * dx + dy * dy );
		}
	}
}

/// Rank the height between the 3rd and 97th percentile of the land, so one peak or pit does not flatten the rest
void findLevels( const RadarTerrainSamples &samples, Ground &ground )
{
	ground.level = samples.groundZ;
	blur( ground.level, ground.width, ground.height, 1.0f );
	Plane land;
	land.reserve( ground.level.size() );
	for( size_t i = 0; i < ground.level.size(); ++i )
	{
		if( samples.water[ i ] <= 0.0f )
		{
			land.push_back( ground.level[ i ] );
		}
	}
	if( land.empty() )
	{
		land = ground.level;
	}

	const size_t loIndex = land.size() * 3 / 100;
	const size_t hiIndex = std::min( land.size() * 97 / 100, land.size() - 1 );
	std::nth_element( land.begin(), land.begin() + loIndex, land.end() );
	const Real lo = land[ loIndex ];
	std::nth_element( land.begin(), land.begin() + hiIndex, land.end() );
	const Real hi = land[ hiIndex ];

	const Real minRange = 12.0f;
	const Real range = std::max( hi - lo, minRange );
	for( size_t i = 0; i < ground.level.size(); ++i )
	{
		ground.level[ i ] = saturate( (ground.level[ i ] - lo) / range );
	}
}

void findWater( const RadarTerrainSamples &samples, Ground &ground )
{
	ground.water = samples.water;
	ground.waterEdge = samples.water;
	ground.waterWide = samples.water;
	blur( ground.water, ground.width, ground.height, 0.5f );
	blur( ground.waterEdge, ground.width, ground.height, 0.7f );
	blur( ground.waterWide, ground.width, ground.height, 5.0f );
}

/// Sample the plane between its cells to give it scale times as many along each axis
void enlarge( Plane &plane, Int width, Int height, Int scale )
{
	const Plane cells = plane;
	const Int newWidth = width * scale;
	const Int newHeight = height * scale;
	plane.resize( newWidth * newHeight );
	for( Int y = 0; y < newHeight; ++y )
	{
		const Real cellY = clampLowFirst( (y + 0.5f) / scale - 0.5f, 0.0f, (Real)(height - 1) );
		const Int loY = REAL_TO_INT( cellY );
		const Real *lower = &cells[ loY * width ];
		const Real *upper = &cells[ std::min( loY + 1, height - 1 ) * width ];
		const Real ty = cellY - loY;
		for( Int x = 0; x < newWidth; ++x )
		{
			const Real cellX = clampLowFirst( (x + 0.5f) / scale - 0.5f, 0.0f, (Real)(width - 1) );
			const Int left = REAL_TO_INT( cellX );
			const Int right = std::min( left + 1, width - 1 );
			const Real tx = cellX - left;
			const Real low = lower[ left ] + (lower[ right ] - lower[ left ]) * tx;
			const Real high = upper[ left ] + (upper[ right ] - upper[ left ]) * tx;
			plane[ y * newWidth + x ] = low + (high - low) * ty;
		}
	}
}

/// Outline the cliff faces, dropping any too thin to draw
void findCliffs( const RadarTerrainSamples &samples, Ground &ground, Int scale )
{
	const Real faceEdge = 0.25f;	// share of cliff around a texel that makes it part of a face
	const Int margin = 1;				// texels a face reaches past its core
	const Int reach = 4;				// texels from the core that the distance is measured over

	Plane faceShare = samples.cliff;
	Plane faceHeight = samples.cliff;
	for( size_t i = 0; i < faceHeight.size(); ++i )
	{
		faceHeight[ i ] *= samples.groundZ[ i ];
	}
	blur( faceShare, ground.width, ground.height, 3.0f );
	blur( faceHeight, ground.width, ground.height, 3.0f );
	ground.cliffTop.assign( faceShare.size(), 0.0f );
	for( size_t i = 0; i < faceShare.size(); ++i )
	{
		if( faceShare[ i ] > 0.01f )
		{
			ground.cliffTop[ i ] = smoothStep( -0.5f, 0.8f, samples.groundZ[ i ] - faceHeight[ i ] / faceShare[ i ] );
		}
	}
	enlarge( ground.cliffTop, ground.width, ground.height, scale );

	Plane face = samples.cliff;
	blur( face, ground.width, ground.height, 1.0f );
	enlarge( face, ground.width, ground.height, scale );
	const Int width = ground.width * scale;
	const Int height = ground.height * scale;
	std::vector<Bool> core( face.size(), FALSE );
	for( Int y = margin; y < height - margin; ++y )
	{
		for( Int x = margin; x < width - margin; ++x )
		{
			Bool isCore = TRUE;
			for( Int dy = -margin; dy <= margin && isCore; ++dy )
			{
				for( Int dx = -margin; dx <= margin && isCore; ++dx )
				{
					isCore = face[ (y + dy) * width + x + dx ] > faceEdge;
				}
			}
			core[ y * width + x ] = isCore;
		}
	}

	Plane &distance = ground.cliffDistance;
	distance.assign( face.size(), (Real)reach );
	for( Int y = 0; y < height; ++y )
	{
		for( Int x = 0; x < width; ++x )
		{
			const Int i = y * width + x;
			if( !core[ i ] )
			{
				continue;
			}
			distance[ i ] = 0.0f;
			if( core[ i - 1 ] && core[ i + 1 ] && core[ i - width ] && core[ i + width ] )
			{
				continue;
			}
			for( Int ny = std::max( y - reach, 0 ); ny <= std::min( y + reach, height - 1 ); ++ny )
			{
				for( Int nx = std::max( x - reach, 0 ); nx <= std::min( x + reach, width - 1 ); ++nx )
				{
					Real &nearest = distance[ ny * width + nx ];
					nearest = std::min( nearest, sqrtf( (Real)((nx - x) * (nx - x) + (ny - y) * (ny - y)) ) );
				}
			}
		}
	}
	for( size_t i = 0; i < distance.size(); ++i )
	{
		distance[ i ] -= margin + 0.5f;
	}
	blur( distance, width, height, 1.0f );
}

RGBColor averageColor( const std::vector<RGBColor> &colors )
{
	RGBColor sum = makeColor( 0.0f, 0.0f, 0.0f );
	for( size_t i = 0; i < colors.size(); ++i )
	{
		sum.red += colors[ i ].red;
		sum.green += colors[ i ].green;
		sum.blue += colors[ i ].blue;
	}
	return scale( sum, 1.0f / std::max<size_t>( colors.size(), 1 ) );
}

/// Ease a color brighter than the knee towards the limit, which it never passes
RGBColor limitBrightness( const RGBColor &color, Real knee, Real limit )
{
	const Real peak = std::max( color.red, std::max( color.green, color.blue ) );
	if( peak <= knee )
	{
		return color;
	}
	const Real range = limit - knee;
	return scale( color, (knee + range * (1.0f - expf( (knee - peak) / range ))) / peak );
}

RGBColor reliefGround( const Ground &ground, size_t i, Real trees, Real road, const Palette &palette )
{
	RGBColor color = toneAt( ground, i, makeColor( 0.40f, 0.43f, 0.25f ), makeColor( 0.70f, 0.59f, 0.39f ), makeColor( 0.66f, 0.67f, 0.66f ) );
	color = scale( color, 0.76f + 0.34f * ground.level[ i ] );
	color = mix( color, makeColor( 0.20f, 0.28f, 0.14f ), trees * 0.55f );
	color = mix( color, palette.road, road * palette.roadAmount );
	color = scale( color, ground.relief[ i ] );
	color = scale( color, 1.0f - 0.45f * smoothStep( 0.55f, 1.3f, ground.slope[ i ] ) );
	return limitBrightness( color, 0.42f, 0.62f );
}

RGBColor realGround( const Ground &ground, size_t i, const RGBColor &texture, const RGBColor &average, Real trees, Real road, const Palette &palette )
{
	const Real contrast = 1.15f;
	const Real saturation = 0.85f;
	const Real brightness = 0.80f;
	RGBColor color = mix( average, texture, contrast );
	const Real grey = (color.red + color.green + color.blue) / 3.0f;
	color = scale( mix( makeColor( grey, grey, grey ), color, saturation ), brightness );
	color = mix( color, makeColor( 0.12f, 0.19f, 0.09f ), trees * 0.70f );
	color = mix( color, palette.road, road * palette.roadAmount );
	return scale( color, ground.relief[ i ] );
}

RGBColor tacticalGround( const Ground &ground, size_t i, Real road, const Palette &palette )
{
	RGBColor color = mix( makeColor( 0.194f, 0.235f, 0.265f ), makeColor( 0.34f, 0.405f, 0.454f ), ground.level[ i ] );
	color = mix( color, makeColor( 0.105f, 0.125f, 0.145f ), saturate( 0.5f - ground.cliffDistance[ i ] ) * 0.92f );
	const Real edge = saturate( 1.0f - fabsf( ground.cliffDistance[ i ] ) / 1.4f );
	color = mix( color, makeColor( 0.66f, 0.74f, 0.80f ), edge * ground.cliffTop[ i ] * 0.85f );
	return mix( color, palette.road, road * palette.roadAmount );
}

const Palette &getPalette( RadarLayout layout )
{
	static const Palette relief = { { 0.24f, 0.46f, 0.56f }, { 0.08f, 0.19f, 0.32f }, { 0.80f, 0.88f, 0.84f }, 0.45f,
		{ 0.85f, 0.81f, 0.72f }, { 0.80f, 0.76f, 0.66f }, 0.55f, 0.7f, 1.5f, 0.38f, 1.45f };
	static const Palette real = { { 0.17f, 0.40f, 0.44f }, { 0.04f, 0.13f, 0.22f }, { 0.75f, 0.80f, 0.72f }, 0.30f,
		{ 0.62f, 0.60f, 0.55f }, { 0.30f, 0.29f, 0.27f }, 0.75f, 0.5f, 1.9f, 0.30f, 1.60f };
	static const Palette tactical = { { 0.07f, 0.20f, 0.30f }, { 0.04f, 0.11f, 0.18f }, { 0.42f, 0.74f, 0.84f }, 0.75f,
		{ 0.68f, 0.71f, 0.75f }, { 0.60f, 0.62f, 0.66f }, 0.45f };

	switch( layout )
	{
		case RadarLayout_RealGround:
			return real;
		case RadarLayout_Tactical:
			return tactical;
		default:
			return relief;
	}
}

/// Distance from the closed polygon, negative inside
Real polygonDistance( const Coord2D *points, Int count, Real x, Real y )
{
	Real nearest = 1.0e10f;
	Bool inside = FALSE;
	for( Int i = 0, j = count - 1; i < count; j = i++ )
	{
		const Real edgeX = points[ j ].x - points[ i ].x;
		const Real edgeY = points[ j ].y - points[ i ].y;
		const Real toX = x - points[ i ].x;
		const Real toY = y - points[ i ].y;
		const Real t = saturate( (toX * edgeX + toY * edgeY) / (edgeX * edgeX + edgeY * edgeY) );
		const Real awayX = toX - edgeX * t;
		const Real awayY = toY - edgeY * t;
		nearest = std::min( nearest, awayX * awayX + awayY * awayY );
		if( (points[ i ].y > y) != (points[ j ].y > y) && x < edgeX * toY / edgeY + points[ i ].x )
		{
			inside = !inside;
		}
	}
	return inside ? -sqrtf( nearest ) : sqrtf( nearest );
}

inline UnsignedByte coverage( Real distance )
{
	return (UnsignedByte)(saturate( 0.5f - distance ) * 255.0f + 0.5f);
}

void paintShape( std::vector<UnsignedByte> &alpha, const RadarAtlasRect &rect, const Coord2D *points, Int count, Real grow )
{
	for( Int y = 0; y < rect.size; ++y )
	{
		for( Int x = 0; x < rect.size; ++x )
		{
			const Real centre = (Real)(RADAR_SPRITE_SIZE / 2 - 1);
			alpha[ (rect.y + y) * RADAR_ATLAS_WIDTH + rect.x + x ] = coverage( polygonDistance( points, count, x - centre, y - centre ) - grow );
		}
	}
}

inline Real length( Real x, Real y )
{
	return sqrtf( x * x + y * y );
}

/// Distance from a disc ringed by eight rays, negative inside
Real sunDistance( Real x, Real y, Real radius )
{
	Real nearest = length( x, y ) - radius * 0.55f;
	for( Int i = 0; i < 8; ++i )
	{
		const Real angle = i * PI / 4.0f;
		const Real dirX = cosf( angle );
		const Real dirY = sinf( angle );
		const Real along = clampLowFirst( x * dirX + y * dirY, radius * 0.76f, radius );
		nearest = std::min( nearest, length( x - dirX * along, y - dirY * along ) - radius * 0.09f );
	}
	return nearest;
}

/// Distance from a crescent, a disc with another cut out of its upper right, negative inside
Real moonDistance( Real x, Real y, Real radius )
{
	const Real disc = length( x, y ) - radius * 0.85f;
	const Real cut = length( x - radius * 0.55f, y + radius * 0.32f ) - radius * 0.80f;
	return std::max( disc, -cut );
}

/// Points on alternating radii, so equal radii give a regular polygon and unequal ones a star
Int makeStar( Coord2D *points, Int count, Real outer, Real inner )
{
	for( Int i = 0; i < count; ++i )
	{
		const Real angle = -PI / 2.0f + i * 2.0f * PI / count;
		const Real radius = i % 2 == 0 ? outer : inner;
		points[ i ].x = cosf( angle ) * radius;
		points[ i ].y = sinf( angle ) * radius;
	}
	return count;
}

Int makeSquare( Coord2D *points, Real half )
{
	points[ 0 ].x = -half;
	points[ 0 ].y = -half;
	points[ 1 ].x = half;
	points[ 1 ].y = -half;
	points[ 2 ].x = half;
	points[ 2 ].y = half;
	points[ 3 ].x = -half;
	points[ 3 ].y = half;
	return 4;
}

} // namespace

//-------------------------------------------------------------------------------------------------
/** Does this terrain sample read as a man made surface rather than natural ground?
	*
	* The terrain sampler only hands back the averaged color of the texture under the point, so there
	* is nothing in it that says "this is concrete" -- the material has to be guessed from the color.
	* Natural ground keeps a colour cast to it, greens and browns and sand, while rock, concrete and
	* snow all come back close to neutral, so how far the sample sits from grey sorts the two apart.
	*
	* Brightness deliberately does not come into it. Calling anything bright enough man made looks
	* like it would catch pale concrete, but it catches desert sand first: sand is bright and it is
	* everywhere, and a desert then draws as though the whole map were paved. The cast on its own
	* already tells the two apart, sand being warm where concrete is neutral. */
//-------------------------------------------------------------------------------------------------
Bool isManMadeTerrainColor( const RGBColor *color )
{
	const Real greyThreshold = 0.10f;		// below this much colour cast the sample is called man made

	//
	// how far from neutral the colour sits. The spread between the strongest and weakest channel
	// is the cheap stand in for saturation, and it does not need to be more clever than that.
	//
	const Real channelHi = std::max( color->red, std::max( color->green, color->blue ) );
	const Real channelLo = std::min( color->red, std::min( color->green, color->blue ) );
	const Real colorCast = channelHi - channelLo;

	return (colorCast < greyThreshold);

}

//-------------------------------------------------------------------------------------------------
/** Does this natural terrain sample read as desert sand rather than grass, dirt or rock?
	*
	* Sand is the one natural ground that is both warm and bright. Dirt and dry grass share its
	* hue but sit well below it in brightness, and nothing green or blue is sand however bright it
	* is. Measured over the terrain textures the sand tiles average above 0.70 on their strongest
	* channel while temperate rock, cobble and grass top out near 0.66, so the cut sits between
	* the two. Desert cliffs land on the sand side of it, which is where a desert map wants them. */
//-------------------------------------------------------------------------------------------------
Bool isSandTerrainColor( const RGBColor *color )
{
	const Real sandBrightness = 0.68f;		// a warm sample at least this bright is called sand

	const Bool isWarm = (color->red >= color->green && color->green >= color->blue);

	return (isWarm && color->red >= sandBrightness);

}

void RadarTerrainSamples::resize( Int newWidth, Int newHeight )
{
	const size_t count = newWidth * newHeight;
	width = newWidth;
	height = newHeight;
	color.resize( count );
	groundZ.assign( count, 0.0f );
	cliff.assign( count, 0.0f );
	water.assign( count, 0.0f );
	road.assign( count, 0.0f );
	bridge.assign( count, 0.0f );
	trees.assign( count, 0.0f );
}

void RadarTerrainSamples::addRoad( Real x1, Real y1, Real x2, Real y2 )
{
	const Real cell = std::max( cellWidth, cellHeight );
	const Real halfWidth = cell * 0.55f;
	const Real reach = halfWidth + cell;
	const Int loX = std::max<Int>( REAL_TO_INT_FLOOR( (std::min( x1, x2 ) - reach) / cellWidth ), 0 );
	const Int hiX = std::min<Int>( REAL_TO_INT_CEIL( (std::max( x1, x2 ) + reach) / cellWidth ), width - 1 );
	const Int loY = std::max<Int>( REAL_TO_INT_FLOOR( (std::min( y1, y2 ) - reach) / cellHeight ), 0 );
	const Int hiY = std::min<Int>( REAL_TO_INT_CEIL( (std::max( y1, y2 ) + reach) / cellHeight ), height - 1 );
	const Real dx = x2 - x1;
	const Real dy = y2 - y1;
	const Real lengthSquared = std::max( dx * dx + dy * dy, 0.01f );
	for( Int y = loY; y <= hiY; ++y )
	{
		for( Int x = loX; x <= hiX; ++x )
		{
			const Real toX = x * cellWidth - x1;
			const Real toY = y * cellHeight - y1;
			const Real t = saturate( (toX * dx + toY * dy) / lengthSquared );
			const Real awayX = toX - dx * t;
			const Real awayY = toY - dy * t;
			const Real distance = sqrtf( awayX * awayX + awayY * awayY );
			Real &covered = road[ y * width + x ];
			covered = std::max( covered, saturate( (halfWidth - distance) / cell + 0.5f ) );
		}
	}
}

void RadarTerrainSamples::addTree( Real x, Real y )
{
	const Int cellX = REAL_TO_INT_FLOOR( x / cellWidth );
	const Int cellY = REAL_TO_INT_FLOOR( y / cellHeight );
	if( cellX >= 0 && cellX < width && cellY >= 0 && cellY < height )
	{
		trees[ cellY * width + cellX ] += 1.0f;
	}
}

Int getRadarTerrainScale( RadarLayout layout )
{
	return layout == RadarLayout_Tactical ? 2 : 1;
}

void paintRadarTerrain( const RadarTerrainSamples &samples, RadarLayout layout, const RGBColor *waterColor, std::vector<RGBColor> &out )
{
	Palette palette = getPalette( layout );
	const Bool isCustomWater = waterColor != nullptr && layout != RadarLayout_Tactical;
	if( isCustomWater )
	{
		palette.shallow = *waterColor;
		palette.deep = scale( *waterColor, 0.6f );
		palette.foamAmount = 0.0f;
	}
	const Int width = samples.width;
	const Int height = samples.height;
	const size_t count = samples.color.size();

	Ground ground;
	ground.width = width;
	ground.height = height;
	if( layout != RadarLayout_Tactical )
	{
		findRelief( samples, ground, palette );
	}
	findWater( samples, ground );

	std::vector<RGBColor> texture;
	RGBColor average = makeColor( 0.0f, 0.0f, 0.0f );
	if( layout == RadarLayout_RealGround )
	{
		texture = samples.color;
		Plane channel( count );
		for( Int c = 0; c < 3; ++c )
		{
			Real RGBColor::*const member = c == 0 ? &RGBColor::red : (c == 1 ? &RGBColor::green : &RGBColor::blue);
			for( size_t i = 0; i < count; ++i )
			{
				channel[ i ] = texture[ i ].*member;
			}
			blur( channel, width, height, 0.8f );
			for( size_t i = 0; i < count; ++i )
			{
				texture[ i ].*member = channel[ i ];
			}
		}
		average = averageColor( texture );
	}
	else
	{
		if( layout == RadarLayout_Relief )
		{
			findTones( samples, ground );
		}
		findLevels( samples, ground );
	}

	Plane trees = samples.trees;
	blur( trees, width, height, layout == RadarLayout_RealGround ? 1.0f : 1.6f );
	Plane bridge = samples.bridge;
	blur( bridge, width, height, 0.4f );
	Plane roads = samples.road;

	const Int scale = getRadarTerrainScale( layout );
	if( layout == RadarLayout_Tactical )
	{
		findCliffs( samples, ground, scale );
		Plane *const planes[] = { &ground.level, &ground.water, &ground.waterWide, &ground.waterEdge, &trees, &bridge, &roads };
		for( size_t p = 0; p < ARRAY_SIZE( planes ); ++p )
		{
			enlarge( *planes[ p ], width, height, scale );
		}
	}

	out.resize( count * scale * scale );
	for( size_t i = 0; i < out.size(); ++i )
	{
		const Real treeCover = saturate( trees[ i ] * 7.0f );
		const Real road = roads[ i ];
		RGBColor color;
		if( layout == RadarLayout_RealGround )
		{
			color = realGround( ground, i, texture[ i ], average, treeCover, road, palette );
		}
		else if( layout == RadarLayout_Tactical )
		{
			color = tacticalGround( ground, i, road, palette );
		}
		else
		{
			color = reliefGround( ground, i, treeCover, road, palette );
		}

		RGBColor water = mix( palette.shallow, palette.deep, smoothStep( 0.5f, 1.0f, ground.waterWide[ i ] ) );
		if( isCustomWater )
		{
			// a dark outline keeps water visible on ground of the same color
			water = mix( makeColor( 0.0f, 0.0f, 0.0f ), water, 0.40f + 0.60f * smoothStep( 0.80f, 0.98f, ground.waterEdge[ i ] ) );
		}
		color = mix( color, water, smoothStep( 0.35f, 0.65f, ground.water[ i ] ) );
		const Real rim = saturate( 1.0f - fabsf( ground.waterEdge[ i ] - 0.5f ) / 0.30f );
		color = mix( color, palette.foam, rim * palette.foamAmount );
		color = mix( color, palette.bridge, saturate( bridge[ i ] ) );

		out[ i ].red = saturate( color.red );
		out[ i ].green = saturate( color.green );
		out[ i ].blue = saturate( color.blue );
	}
}

void getRadarShroudShades( const RadarLayout *layout, UnsignedInt shades[ RADAR_SHROUD_SHADES ] )
{
	RGBColor fogColor = makeColor( 0.0f, 0.0f, 0.0f );
	RGBColor darkColor = fogColor;
	Real fogAlpha = 127.0f / 255.0f;
	if( layout != nullptr )
	{
		// A see-through grey takes color out of the ground as well as light
		fogAlpha = 0.66f;
		if( *layout == RadarLayout_Tactical )
		{
			fogColor = makeColor( 0.050f, 0.060f, 0.065f );
			darkColor = makeColor( 0.020f, 0.030f, 0.036f );
		}
		else
		{
			fogColor = makeColor( 0.075f, 0.080f, 0.085f );
			darkColor = makeColor( 0.040f, 0.045f, 0.050f );
		}
	}

	for( Int i = 0; i < RADAR_SHROUD_SHADES; ++i )
	{
		const Real t = (Real)i / (RADAR_SHROUD_SHADES - 1);
		const Real fog = fogAlpha * smoothStep( 0.0f, 0.5f, t );
		const Real dark = smoothStep( 0.5f, 1.0f, t );
		const Real alpha = 1.0f - (1.0f - fog) * (1.0f - dark);
		const RGBColor color = mix( fogColor, darkColor, alpha > 0.0f ? dark / alpha : 0.0f );
		shades[ i ] = ((UnsignedInt)(alpha * 255.0f + 0.5f) << 24) | ((UnsignedInt)(color.red * 255.0f + 0.5f) << 16)
			| ((UnsignedInt)(color.green * 255.0f + 0.5f) << 8) | (UnsignedInt)(color.blue * 255.0f + 0.5f);
	}
}

void prepareRadarShroudRows( UnsignedByte *cells, Int width, Int height, Int dirtyLo, Int dirtyHi, Int *firstRow, Int *lastRow )
{
	const Int stride = width + 2;
	for( Int y = dirtyLo + 1; y <= dirtyHi + 1; ++y )
	{
		UnsignedByte *row = cells + y * stride;
		row[ 0 ] = row[ 1 ];
		row[ width + 1 ] = row[ width ];
	}
	if( dirtyLo == 0 )
	{
		memcpy( cells, cells + stride, stride );
	}
	if( dirtyHi == height - 1 )
	{
		memcpy( cells + (height + 1) * stride, cells + height * stride, stride );
	}

	// a changed cell also changes the smoothed rows beside it
	*firstRow = dirtyLo <= 1 ? 0 : dirtyLo;
	*lastRow = dirtyHi >= height - 2 ? height + 1 : dirtyHi + 2;
}

void smoothRadarShroudRow( const UnsignedByte *cells, Int width, Int height, Int textureRow, UnsignedByte *out )
{
	const Int stride = width + 2;
	const UnsignedByte *row = cells + clampLowFirst( textureRow, 1, height ) * stride;
	const UnsignedByte *above = row - stride;
	const UnsignedByte *below = row + stride;
	Int left = above[ 0 ] + 2 * row[ 0 ] + below[ 0 ];
	Int centre = above[ 1 ] + 2 * row[ 1 ] + below[ 1 ];
	for( Int x = 1; x <= width; ++x )
	{
		const Int right = above[ x + 1 ] + 2 * row[ x + 1 ] + below[ x + 1 ];
		out[ x ] = (UnsignedByte)(left + 2 * centre + right);
		left = centre;
		centre = right;
	}
	out[ 0 ] = out[ 1 ];
	out[ width + 1 ] = out[ width ];
}

RadarAtlasRect getRadarSpriteRect( RadarSprite sprite, Bool outline )
{
	const RadarAtlasRect rect = { 128 + sprite * RADAR_SPRITE_SIZE, outline ? 64 : 64 + RADAR_SPRITE_SIZE, RADAR_SPRITE_SIZE };
	return rect;
}

RadarAtlasRect getRadarRingRect( Int ring )
{
	static const RadarAtlasRect rects[ RADAR_RING_COUNT ] = { { 0, 0, 128 }, { 128, 0, 64 }, { 192, 0, 32 } };
	return rects[ ring ];
}

RadarAtlasRect getRadarClockIconRect( RadarClockIcon icon )
{
	const RadarAtlasRect rect = { 128 + icon * RADAR_CLOCK_ICON_SIZE, 96, RADAR_CLOCK_ICON_SIZE };
	return rect;
}

void paintRadarAtlas( Int unitSize, Int structureSize, std::vector<UnsignedByte> &alpha )
{
	alpha.assign( RADAR_ATLAS_WIDTH * RADAR_ATLAS_HEIGHT, 0 );

	const Real outlineWidth = 1.2f;
	for( Int i = 0; i < RADAR_SPRITE_COUNT; ++i )
	{
		Coord2D points[ 24 ];
		Int count;
		switch( i )
		{
			case RADAR_SPRITE_UNIT:
				count = makeStar( points, 24, unitSize * 0.52f, unitSize * 0.52f );
				break;
			case RADAR_SPRITE_SUPPLY:
				count = makeStar( points, 4, structureSize * 0.5f + 1.2f, structureSize * 0.5f + 1.2f );
				break;
			case RADAR_SPRITE_TECH:
				count = makeStar( points, 3, structureSize * 0.5f + 1.5f, structureSize * 0.5f + 1.5f );
				break;
			case RADAR_SPRITE_HERO:
				count = makeStar( points, 10, structureSize * 0.5f + 2.3f, (structureSize * 0.5f + 2.3f) * 0.45f );
				break;
			default:
				count = makeSquare( points, structureSize * 0.5f );
				break;
		}
		paintShape( alpha, getRadarSpriteRect( (RadarSprite)i, TRUE ), points, count, outlineWidth );
		paintShape( alpha, getRadarSpriteRect( (RadarSprite)i, FALSE ), points, count, 0.0f );
	}

	const Real ringHalfWidth = 1.0f;
	for( Int ring = 0; ring < RADAR_RING_COUNT; ++ring )
	{
		const RadarAtlasRect rect = getRadarRingRect( ring );
		const Real centre = (rect.size - 1) * 0.5f;
		const Real radius = rect.size * 0.5f - 2.5f;
		for( Int y = 0; y < rect.size; ++y )
		{
			for( Int x = 0; x < rect.size; ++x )
			{
				const Real distance = sqrtf( (x - centre) * (x - centre) + (y - centre) * (y - centre) );
				alpha[ (rect.y + y) * RADAR_ATLAS_WIDTH + rect.x + x ] = coverage( fabsf( distance - radius ) - ringHalfWidth );
			}
		}
	}

	for( Int icon = 0; icon < RADAR_CLOCK_ICON_COUNT; ++icon )
	{
		const RadarAtlasRect rect = getRadarClockIconRect( (RadarClockIcon)icon );
		const Real centre = (rect.size - 1) * 0.5f;
		const Real radius = rect.size * 0.35f;
		for( Int y = 0; y < rect.size; ++y )
		{
			for( Int x = 0; x < rect.size; ++x )
			{
				const Real distance = icon == RADAR_CLOCK_MOON ? moonDistance( x - centre, y - centre, radius ) : sunDistance( x - centre, y - centre, radius );
				alpha[ (rect.y + y) * RADAR_ATLAS_WIDTH + rect.x + x ] = coverage( distance );
			}
		}
	}
}
