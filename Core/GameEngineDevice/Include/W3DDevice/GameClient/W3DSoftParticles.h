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

// FILE: W3DSoftParticles.h /////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/dx8compat.h"

class RenderInfoClass;
class Vector4;
struct FlameShaderTuning;
struct BeamShaderTuning;
struct DisruptionShaderInfo;
struct TornadoShaderDraw;
struct CycloneShaderDraw;

// Fades particle sprites near the surface behind them, shades flames as fire, electricity as arcs, beams as lasers and cryo effects as ice, and draws the heat haze behind flames, the disruption behind jammers and the smudges of heat particles.
class W3DSoftParticles : public SoftParticleHookClass
{
public:
	W3DSoftParticles();
	virtual ~W3DSoftParticles() override;

	/// Takes this pass's camera, before its particles draw. They draw with an identity view.
	void beginPass(RenderInfoClass &rinfo);

	/// Whether flame systems get the flame effect at all, loading its shaders on first ask.
	Bool flameEnabled();

	/// Whether electric systems get the electric effect at all, loading its shaders on first ask.
	Bool electricEnabled();

	/// Whether laser beams and streaks get the laser effect at all, loading its shaders on first ask.
	Bool laserEnabled();

	/// Whether cryo beams, streaks and sprites get the cryo effect at all, loading its shaders on first ask.
	Bool cryoEnabled();

	/// The noise laser pulses run on, with pulse x = travel so far, y = world to noise scale, z = swing, which is 0 with laser shading off or no settings.
	IDirect3DTexture8 *getLaserPulse(const BeamShaderTuning *pulses, Vector4 &pulse);

	/// A fresh copy of the scene, which the next pass that copies it replaces, or null.
	IDirect3DTexture8 *copyScene();

	/// Copies the scene for the haze pass. False leaves the haze undrawn.
	Bool beginHaze();

	/// Whether anything gets the disruption effect at all, loading its shaders on first ask.
	Bool disruptionEnabled();

	/// Copies the scene for the disruption pass, whose draws bind only until endDisruption. False leaves them undrawn.
	Bool beginDisruption();
	void endDisruption();

	/// Whether heat particles draw as sprites through the smudge shader, loading it on first ask.
	Bool smudgeEnabled();

	/// Copies the scene inside the clip-space area, least xy and most zw, for the smudge pass, whose draws bind only until endSmudges. False leaves them undrawn.
	Bool beginSmudges(const Vector4 &clipArea);
	void endSmudges();

	/// Whether tornado models get the tornado shader at all, loading it on first ask.
	Bool tornadoEnabled();

	/// Whether cyclone meshes get the cyclone shader at all, loading it on first ask.
	Bool cycloneEnabled();

	/// The effect data is a flame's FlameShaderTuning, a beam's or mesh's BeamShaderTuning, an electric particle's ElectricStyle as a Real, with EFFECT_DISRUPT the draw's DisruptionShaderInfo, with EFFECT_TORNADO the mesh's TornadoShaderDraw or with EFFECT_CYCLONE the mesh's CycloneShaderDraw, and null takes GameData.ini's. EFFECT_SMUDGE takes none.
	virtual bool Begin(const ShaderClass &shader, unsigned effects, const void *effectData) override;
	virtual void End() override;
	virtual bool Next_Pass() override;
	virtual bool Can_Disrupt() override;

	void ReleaseResources();	///< drops the shaders and textures before a device reset; the next draw makes them again

private:
	/// The pixel shaders of one ElectricStyle, 0 where the card cannot run them.
	struct ElectricShaders
	{
		DWORD depth;
		DWORD height;
		DWORD plain;
		DWORD terrain;
	};

	Bool loadShaders();
	void createNoise();
	void createGrain();
	void createBolts();
	Vector4 setClipConstants(Real width, Real height);
	void setWorldConstants(Int firstRegister);
	Bool bindSceneDepth(DWORD shader);
	Bool bindTerrainHeight(DWORD shader);
	void bindFlame(const FlameShaderTuning &tuning, Bool beam, Bool mesh);
	const ElectricShaders &pickElectricShaders(Real style) const;
	void bindElectric(const BeamShaderTuning &tuning, Bool beam, Bool mesh);
	void bindLaser(const BeamShaderTuning &tuning);
	void bindCryo(const BeamShaderTuning &tuning, Bool beam);
	Bool bindHaze(const ShaderClass &shader, const FlameShaderTuning &tuning);
	Bool bindDisruption(const ShaderClass &shader, const DisruptionShaderInfo &info);
	Bool bindSmudge();
	Bool bindTornado(const TornadoShaderDraw &draw);
	void setTornadoPass(Int pass);
	Bool bindCyclone(const CycloneShaderDraw &draw);
	IDirect3DTexture8 *peekReadableSceneDepth();
	void bindSceneCopy();

	DWORD m_depthShader;
	DWORD m_heightShader;
	DWORD m_flameDepthShader;
	DWORD m_flameHeightShader;
	DWORD m_flameShader;
	DWORD m_flameTerrainShader;
	ElectricShaders m_electricShaders[4];	///< one per ElectricStyle
	DWORD m_laserDepthShader;
	DWORD m_laserHeightShader;
	DWORD m_laserShader;
	DWORD m_cryoDepthShader;
	DWORD m_cryoHeightShader;
	DWORD m_cryoShader;
	DWORD m_cryoBeamDepthShader;
	DWORD m_cryoBeamHeightShader;
	DWORD m_cryoBeamShader;
	DWORD m_hazeShader;
	DWORD m_disruptionShaders[3];	///< one per DisruptionShaderInfo::Shape
	DWORD m_smudgeShader;
	DWORD m_tornadoVertexShader;
	DWORD m_tornadoPixelShader;
	DWORD m_cycloneVertexShader;
	DWORD m_cyclonePixelShader;
	IDirect3DTexture8 *m_noise;
	IDirect3DTexture8 *m_bolts;	///< tiling forked lightning for the electric styles but Classic
	IDirect3DTexture8 *m_grain;	///< the tornado's film grain, an unrelated value a texel
	IDirect3DTexture8 *m_sceneCopy;
	Bool m_loaded;
	Bool m_disrupting;	///< between beginDisruption and endDisruption, while the scene copy is the disruption's
	Bool m_smudging;		///< between beginSmudges and endSmudges, while the scene copy is the smudges'
	Real m_smudgeBounds[4];	///< the scene uv the smudges' copy holds, the least x and y, then the most
	unsigned m_bound;		///< effects the current Begin bound, for End to undo
	Int m_tornadoPass;	///< the pass the bound tornado mesh is on
	Real m_tornadoSwirlFacing;	///< the facing a swirl draws with at the foot
	Real m_tornadoFunnel[9 * 4];	///< the funnel's vertex constants 8 to 16, which a swirl's pass replaces
	D3DMATRIX m_view;
	D3DMATRIX m_projection;
	D3DMATRIX m_toWorld;
};

extern W3DSoftParticles *TheW3DSoftParticles;
