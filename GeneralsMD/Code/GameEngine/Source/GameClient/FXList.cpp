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
// Modified 2025-2026 by Olcay Seygan for Zero Hour Reforged; see the git history.
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: FXList.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, December 2001
// Desc:   FXList descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameClient/FXList.h"

#include <numeric>
#include <string>
#include <string_view>

#include "Common/DrawModule.h"
#include "Common/LogicThread.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/Display.h"
#include "GameClient/GameClient.h"
#include "GameClient/Drawable.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/SecondDawn.h"
#include "GameClient/SkinProp.h"
#include "GameClient/SkinScreen.h"
#include "GameClient/TankSkin.h"
#include "GameClient/TreeGust.h"
#include "GameClient/View.h"
#include "GameLogic/PartitionManager.h"
#include "WW3D2/skinshader.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

FXListStore *TheFXListStore = NULL;					///< the FXList store definition
thread_local Int FXSkinScope::s_worn = 0;

//-------------------------------------------------------------------------------------------------
static void adjustVector(Coord3D *vec, const Matrix3D* mtx)
{
	if (mtx)
	{
		Vector3 vectmp;
		vectmp.X = vec->x;
		vectmp.Y = vec->y;
		vectmp.Z = vec->z;
		vectmp = mtx->Rotate_Vector(vectmp);
		vec->x = vectmp.X;
		vec->y = vectmp.Y;
		vec->z = vectmp.Z;
	}
}

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE CLASSES ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
void FXObjectView::take( const Object *obj )
{
	id = obj->getID();
	position = *obj->getPosition();
	transform = *obj->getTransformMatrix();
	const Player *player = obj->getControllingPlayer();
	playerIndex = player ? player->getPlayerIndex() : -1;
	const GeometryInfo &geom = obj->getGeometryInfo();
	boundingCircleRadius = geom.getBoundingCircleRadius();
	footprint.x = geom.getMajorRadius();
	footprint.y = geom.getGeomType() == GEOMETRY_BOX ? geom.getMinorRadius() : geom.getMajorRadius();
	height = geom.getMaxHeightAbovePosition();
	Vector3 front(footprint.x, 0.0f, 0.0f);
	transform.Transform_Vector(transform, front, &front);
	door.set(front.X, front.Y, front.Z);
	const ExitInterface *exit = obj->isKindOf(KINDOF_STRUCTURE) ? obj->getObjectExitInterface() : NULL;
	Coord3D rallyPoint;
	if (exit && exit->getNaturalRallyPoint(rallyPoint, FALSE))
		door = rallyPoint;
	alwaysClear = obj->isKindOf(KINDOF_ALWAYS_VISIBLE) || obj->friend_getPartitionData() == NULL;
	onFoot = obj->isKindOf(KINDOF_INFANTRY);
	amount = 0;
	drawable = obj->getDrawable();
}

//-------------------------------------------------------------------------------------------------
void FXNugget::doFXObj(const FXObjectView* primary, const FXObjectView* secondary) const
{
	const Coord3D* p = primary ? &primary->position : NULL;
	const Matrix3D* mtx = primary ? &primary->transform : NULL;
	const Real speed = 0.0f;	// yes, that's right -- NOT the object's speed.
	const Coord3D* s = secondary ? &secondary->position : NULL;
	doFXPos(p, mtx, speed, s);
}

//-------------------------------------------------------------------------------------------------
class SoundFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SoundFXNugget, "SoundFXNugget")		
	
public:

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		AudioEventRTS sound(m_soundName);
		
		if (primary) 
		{
			sound.setPosition(primary);
		}

		TheAudio->addAudioEvent(&sound);
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* secondary = NULL) const
	{
		AudioEventRTS sound(m_soundName);
		if (primary)
		{
			sound.setPlayerIndex(primary->playerIndex);
			sound.setPosition(&primary->position);
		}

		TheAudio->addAudioEvent(&sound);
	}


	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "Name",									INI::parseAsciiString,	NULL, offsetof( SoundFXNugget, m_soundName ) },
			{ 0, 0, 0, 0 }
		};

		SoundFXNugget* nugget = newInstance(SoundFXNugget);	
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

private:
	AsciiString		m_soundName;
};  
EMPTY_DTOR(SoundFXNugget)

//-------------------------------------------------------------------------------------------------
static Real calcDist(const Coord3D& src, const Coord3D& dst)
{
  Real dx = dst.x - src.x;
  Real dy = dst.y - src.y;
  Real dz = dst.z - src.z;
  return sqrt(dx*dx + dy*dy + dz*dz);
}

//-------------------------------------------------------------------------------------------------
class TracerFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TracerFXNugget, "TracerFXNugget")		
public:

	TracerFXNugget()
	{
		m_tracerName.set("GenericTracer");
    m_boneName.clear();
    m_speed.setRaw( 0.0f ); // means "use passed-in speed"
    m_decayAt = 1.0f;
		m_length = 10.0f;
		m_width = 1.0f;
		m_color.red = m_color.green = m_color.blue = 1.0f;
		m_probability = 1.0f;
	}

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx, const Real primarySpeed, const Coord3D *secondary, const Real /*overrideRadius*/ ) const
	{
		if (m_probability <= GameClientRandomValueReal(0, 1))
			return;

		if (primary && secondary)
		{
			Drawable *tracer = TheThingFactory->newDrawable(TheThingFactory->findTemplate(m_tracerName));
			if(!tracer)
				return;
			
			//Kris -- Redid this section Sept 18, 2002
			//Calculate tracer orientations to face from primary to secondary position. This
			//should be the direction that the projectile is being fired towards. It doesn't make
			//sense that the old stuff made use of the muzzle fx bone orientation (because it's a 
			//subobject). It had other problems because of elevation variations the tracers would
			//stay on the ground.
			//tracer->setTransformMatrix(primaryMtx);
			Matrix3D tracerMtx;
			Vector3 pos( primary->x, primary->y, primary->z );
			Vector3 dir( secondary->x - primary->x, secondary->y - primary->y, secondary->z - primary->z );
			dir.Normalize(); //This is fantastically crucial for calling buildTransformMatrix!!!!!
			tracerMtx.buildTransformMatrix( pos, dir );
			tracer->setTransformMatrix( &tracerMtx );
			tracer->setPosition(primary);

			Real speed = m_speed;
			if (speed == 0.0f)
			{
				speed = primarySpeed;
			}

			TracerDrawInterface* tdi = NULL;
			for (DrawModule** d = tracer->getDrawModules(); *d; ++d)
			{
				if ((tdi = (*d)->getTracerDrawInterface()) != NULL)
				{
					tdi->setTracerParms(speed, m_length, m_width, m_color, 1.0f);
					tdi->setTracerReach(calcDist(*primary, *secondary));
				}
			}

			// estimate how long it will take us to get to the destination
			Real dist = calcDist(*primary, *secondary) - m_length;
			Real frames = (dist >= 0.0f && speed >= 0.0f) ? (dist / speed) : 1;
			Int framesAdjusted = REAL_TO_INT_CEIL(frames * m_decayAt);
			tracer->setExpirationDate(TheGameLogic->getFrame() + framesAdjusted);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary and secondary source for this effect"));
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "TracerName",			INI::parseAsciiString,			NULL, offsetof( TracerFXNugget, m_tracerName ) },
			{ "BoneName",				INI::parseAsciiString,			NULL, offsetof( TracerFXNugget, m_boneName ) },
      { "Speed",          SPEED_FIELD( TracerFXNugget, m_speed ) },
      { "DecayAt",        INI::parseReal,             NULL, offsetof( TracerFXNugget, m_decayAt ) },
      { "Length",					INI::parseReal,             NULL, offsetof( TracerFXNugget, m_length ) },
      { "Width",					INI::parseReal,             NULL, offsetof( TracerFXNugget, m_width ) },
      { "Color",					INI::parseRGBColor,					NULL, offsetof( TracerFXNugget, m_color ) },
      { "Probability",		INI::parseReal,             NULL, offsetof( TracerFXNugget, m_probability ) },
			{ 0, 0, 0, 0 }
		};

		TracerFXNugget* nugget = newInstance( TracerFXNugget );	
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

private:
	AsciiString			m_tracerName;
  AsciiString     m_boneName;
  VelocityPerFrame            m_speed;
  Real            m_decayAt;
	Real						m_length;
	Real						m_width;
	RGBColor				m_color;
	Real						m_probability;
};  
EMPTY_DTOR(TracerFXNugget)

//-------------------------------------------------------------------------------------------------
class RayEffectFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RayEffectFXNugget, "RayEffectFXNugget")		
public:

	RayEffectFXNugget()
	{
		m_templateName.clear();
		m_primaryOffset.x = m_primaryOffset.y = m_primaryOffset.z = 0;
		m_secondaryOffset.x = m_secondaryOffset.y = m_secondaryOffset.z = 0;
	}

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * secondary, const Real /*overrideRadius*/ ) const
	{
		const ThingTemplate* tmpl = TheThingFactory->findTemplate(m_templateName);
		DEBUG_ASSERTCRASH(tmpl, ("RayEffect %s not found\n",m_templateName.str()));
		if (primary && secondary && tmpl)
		{
			Coord3D sourcePos = *primary;
			sourcePos.x += m_primaryOffset.x;
			sourcePos.y += m_primaryOffset.y;
			sourcePos.z += m_primaryOffset.z;

			Coord3D targetPos = *secondary;
			targetPos.x += m_secondaryOffset.x;
			targetPos.y += m_secondaryOffset.y;
			targetPos.z += m_secondaryOffset.z;

			TheGameClient->createRayEffectByTemplate(&sourcePos, &targetPos, tmpl);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary AND secondary source for this effect"));
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "Name",									INI::parseAsciiString,			NULL, offsetof( RayEffectFXNugget, m_templateName ) },
			{ "PrimaryOffset",				INI::parseCoord3D,					NULL, offsetof( RayEffectFXNugget, m_primaryOffset ) },
			{ "SecondaryOffset",			INI::parseCoord3D,					NULL, offsetof( RayEffectFXNugget, m_secondaryOffset ) },
			{ 0, 0, 0, 0 }
		};

		RayEffectFXNugget* nugget = newInstance( RayEffectFXNugget ); 
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

private:
	AsciiString			m_templateName;
	Coord3D					m_primaryOffset;
	Coord3D					m_secondaryOffset;
};  
EMPTY_DTOR(RayEffectFXNugget)

//-------------------------------------------------------------------------------------------------
class LightPulseFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(LightPulseFXNugget, "LightPulseFXNugget")		
public:

	LightPulseFXNugget() : m_radius(0), m_increaseFrames(DurationFrames::fromRaw(0)), m_decreaseFrames(DurationFrames::fromRaw(0)), m_boundingCirclePct(0)
	{
		m_color.red = m_color.green = m_color.blue = 0;
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary)
		{
			Real radius = m_radius;

			if (m_boundingCirclePct > 0)
				radius = (primary->boundingCircleRadius * m_boundingCirclePct);

			const RGBColor color = TankSkin_tinted(FXSkinScope::worn(), m_color);
			TheDisplay->createLightPulse(&primary->position, &color, 1, radius, m_increaseFrames, m_decreaseFrames);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
	}

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		if (primary)
		{
			const RGBColor color = TankSkin_tinted(FXSkinScope::worn(), m_color);
			TheDisplay->createLightPulse(primary, &color, 1, m_radius, m_increaseFrames, m_decreaseFrames);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "Color",						INI::parseRGBColor,								NULL, offsetof( LightPulseFXNugget, m_color ) },
			{ "Radius",						INI::parseReal,										NULL, offsetof( LightPulseFXNugget, m_radius ) },
			{ "RadiusAsPercentOfObjectSize",		INI::parsePercentToReal,	NULL, offsetof( LightPulseFXNugget, m_boundingCirclePct ) },
			{ "IncreaseTime",			SPEED_FIELD( LightPulseFXNugget, m_increaseFrames ) },
			{ "DecreaseTime",			SPEED_FIELD( LightPulseFXNugget, m_decreaseFrames ) },
			{ 0, 0, 0, 0 }
		};

		LightPulseFXNugget* nugget = newInstance( LightPulseFXNugget );	
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

private:
	RGBColor			m_color;
	Real					m_radius;
	Real					m_boundingCirclePct;
	DurationFrames		m_increaseFrames;
	DurationFrames		m_decreaseFrames;
};  
EMPTY_DTOR(LightPulseFXNugget)

//-------------------------------------------------------------------------------------------------
class ViewShakeFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ViewShakeFXNugget, "ViewShakeFXNugget")		
public:

	ViewShakeFXNugget() : m_shake(View::SHAKE_NORMAL)
	{
	}

	virtual Real blastMarkRadius() const
	{
		switch (m_shake)
		{
			case View::SHAKE_SUBTLE:	return 10.0f;
			case View::SHAKE_NORMAL:	return 12.0f;
			case View::SHAKE_STRONG:	return 18.0f;
			default:									return 30.0f;
		}
	}

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		if (primary)
		{
			if (TheTacticalView)
				TheTacticalView->shake(primary, m_shake);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "Type",				parseShakeType,								NULL, offsetof( ViewShakeFXNugget, m_shake ) },
			{ 0, 0, 0, 0 }
		};

		ViewShakeFXNugget* nugget = newInstance( ViewShakeFXNugget );	
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

protected:
	static void parseShakeType( INI* ini, void *instance, void *store, const void* /*userData*/ )
	{
		static const LookupListRec shakeTypeNames[] = 
		{
			{ "SUBTLE", View::SHAKE_SUBTLE },
			{ "NORMAL", View::SHAKE_NORMAL },
			{ "STRONG", View::SHAKE_STRONG },
			{ "SEVERE", View::SHAKE_SEVERE },
			{ "CINE_EXTREME", View::SHAKE_CINE_EXTREME },
			{ "CINE_INSANE",  View::SHAKE_CINE_INSANE },
			{ 0, 0 }
		};
		*(Int *)store = INI::scanLookupList(ini->getNextToken(), shakeTypeNames);
	}

private:
	View::CameraShakeType m_shake;

};  
EMPTY_DTOR(ViewShakeFXNugget)

//-------------------------------------------------------------------------------------------------
/** The pressure wave of a blast, for a nuke.  A client-only picture: it goes to the tactical view,
	* which hands it to the post chain, and does nothing on a device without one. */
//-------------------------------------------------------------------------------------------------
class ScreenDistortionFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ScreenDistortionFXNugget, "ScreenDistortionFXNugget")
public:

	ScreenDistortionFXNugget()
	{
		m_info.m_radius = 0.0f;
		m_info.m_pullFrames.setRaw( 0 );
		m_info.m_waveFrames.setRaw( 0 );
		m_info.m_pullStrength = 0.0f;
		m_info.m_waveStrength = 0.0f;
		m_info.m_waveWidth = 0.0f;
	}

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		if (TheTacticalView)
			TheTacticalView->addScreenDistortion(primary, m_info);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "Radius",					INI::parseReal,									NULL, offsetof( ScreenDistortionFXNugget, m_info.m_radius ) },
			{ "PullTime",				SPEED_FIELD( ScreenDistortionFXNugget, m_info.m_pullFrames ) },
			{ "WaveTime",				SPEED_FIELD( ScreenDistortionFXNugget, m_info.m_waveFrames ) },
			{ "PullStrength",		INI::parsePercentToReal,				NULL, offsetof( ScreenDistortionFXNugget, m_info.m_pullStrength ) },
			{ "WaveStrength",		INI::parsePercentToReal,				NULL, offsetof( ScreenDistortionFXNugget, m_info.m_waveStrength ) },
			{ "WaveWidth",			INI::parsePercentToReal,				NULL, offsetof( ScreenDistortionFXNugget, m_info.m_waveWidth ) },
			{ 0, 0, 0, 0 }
		};

		ScreenDistortionFXNugget* nugget = newInstance( ScreenDistortionFXNugget );
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

private:
	ScreenDistortionInfo m_info;
};
EMPTY_DTOR(ScreenDistortionFXNugget)

//-------------------------------------------------------------------------------------------------
class TerrainScorchFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(TerrainScorchFXNugget, "TerrainScorchFXNugget")		
public:

	TerrainScorchFXNugget() : m_scorch(-1), m_radius(0)
	{
	}

	virtual Real blastMarkRadius() const { return -max(m_radius, 1.0f); }

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		if (primary)
		{
			Int scorch = m_scorch;
			if (scorch < 0)
			{
				scorch = GameClientRandomValue( SCORCH_1, SCORCH_4 );
			}
			TheGameClient->addScorch(primary, m_radius, (Scorches)scorch);

			// Battle Marks: a nuke, a MOAB or a Daisy Cutter burns a ring round its scorch and cracks the
			// ground under it, out of the same texture, so no new art.
			const Real RING_FROM_RADIUS = 100.0f;
			if (TheGlobalData->m_groundMarks && m_radius >= RING_FROM_RADIUS)
			{
				const Int RING_MARKS = 12;
				for (Int i = 0; i < RING_MARKS; ++i)
				{
					const Real angle = 2.0f * PI * (Real)i / (Real)RING_MARKS;
					Coord3D at = *primary;
					at.x += 1.1f * m_radius * (Real)cos(angle);
					at.y += 1.1f * m_radius * (Real)sin(angle);
					TheGameClient->addGroundMark(&at, 0.28f * m_radius, SCORCH_1 + i % (SCORCH_4 - SCORCH_1 + 1));
				}
				TheGameClient->addGroundMark(primary, 0.7f * m_radius, SCORCH_CRACKS);
			}
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "Type",				parseScorchType,			NULL, offsetof( TerrainScorchFXNugget, m_scorch ) },
			{ "Radius",			INI::parseReal,				NULL, offsetof( TerrainScorchFXNugget, m_radius ) },
			{ 0, 0, 0, 0 }
		};

		TerrainScorchFXNugget* nugget = newInstance( TerrainScorchFXNugget );	
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

protected:

	static void parseScorchType( INI* ini, void *instance, void *store, const void* /*userData*/ )
	{
		static const LookupListRec scorchTypeNames[] = 
		{
			{ "SCORCH_1",				SCORCH_1 },
			{ "SCORCH_2",				SCORCH_2 },
			{ "SCORCH_3",				SCORCH_3 },
			{ "SCORCH_4",				SCORCH_4 },
			{ "SHADOW_SCORCH",	SHADOW_SCORCH },
			{ "RANDOM",					-1 },
			{ 0, 0 }
		};
		*(Int *)store = INI::scanLookupList(ini->getNextToken(), scorchTypeNames);
	}

private:
	Int		m_scorch;
	Real	m_radius;
};  
EMPTY_DTOR(TerrainScorchFXNugget)

//-------------------------------------------------------------------------------------------------
/** The pressure wave a particle system with a BlastWaveRadius sends out, timed and measured by its
	* size: a shell's is short and faint, a bomb's longer and near the ScreenDistortion of the FX lists.
	* It leaves with the flash, whatever InitialDelay the list gives the system. */
static ScreenDistortionInfo blastWaveOf( Real radius )
{
	const Real SHORTEST_MSEC = 350.0f;
	const Real MSEC_PER_UNIT = 3.5f;
	const Real FAINTEST = 0.035f;
	const Real STRENGTH_PER_UNIT = 0.0005f;
	const Real WIDTH = 0.16f;

	ScreenDistortionInfo wave;
	wave.m_radius = radius;
	wave.m_pullFrames.setRaw( 0 );
	wave.m_waveFrames.setRaw( REAL_TO_UNSIGNEDINT( SHORTEST_MSEC + MSEC_PER_UNIT * radius ) );
	wave.m_pullStrength = 0.0f;
	wave.m_waveStrength = FAINTEST + STRENGTH_PER_UNIT * radius;
	wave.m_waveWidth = WIDTH;
	return wave;
}

//-------------------------------------------------------------------------------------------------
class ParticleSystemFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(ParticleSystemFXNugget, "ParticleSystemFXNugget")		
public:

	ParticleSystemFXNugget()
	{
		m_name.clear();
		m_count = 1;
		m_radius.setRange(0, 0, GameClientRandomVariable::CONSTANT);
		m_height.setRange(0, 0, GameClientRandomVariable::CONSTANT);
		// -1 means "don't mess with it, just accept the particle-system's defaults"
		m_delay.setRange(-1, -1, GameClientRandomVariable::CONSTANT);
		m_offset.x = m_offset.y = m_offset.z = 0;
		m_orientToObject = false;
		m_attachToObject = false;
		m_createAtGroundHeight = FALSE;
		m_useCallersRadius = FALSE;
		m_atTarget = FALSE;
		m_alongShot = FALSE;
		m_alongAtMost = 0.0f;
		m_rotateX = m_rotateY = m_rotateZ = 0;
		m_footprintBox = 0.0f;
		m_hullOffset.zero();
		m_atDoor = FALSE;
		m_onlyOnFoot = m_notOnFoot = FALSE;
		m_onlyOverWater = FALSE;
	}

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx, const Real /*primarySpeed*/, const Coord3D *secondary, const Real overrideRadius ) const
	{
		// AtTarget plays the system where the shot lands rather than at the muzzle: a FireFX is
		// played with the victim's position as its secondary, the same point a Tracer flies to,
		// and an instant-hit gun has no projectile to carry a detonation FX there.
		if (m_atTarget)
		{
			DEBUG_ASSERTCRASH(secondary, ("ParticleSystem %s is AtTarget but the FX has no target\n", m_name.str()));
			reallyDoFX(secondary, m_orientToObject ? primaryMtx : NULL, INVALID_ID, overrideRadius);
		}
		else if (primary && secondary && m_alongShot)
		{
			// AlongShot draws the burst out into a line from the muzzle to where the shot lands
			const Real reach = calcDist(*primary, *secondary);
			Matrix3D aim(1);
			if (reach > 0.0f)
				aim.buildTransformMatrix(Vector3(0.0f, 0.0f, 0.0f), Vector3((secondary->x - primary->x) / reach, (secondary->y - primary->y) / reach, (secondary->z - primary->z) / reach));
			reallyDoFX(primary, &aim, INVALID_ID, m_alongAtMost > 0.0f ? min(reach, m_alongAtMost) : reach);
		}
		else if (primary)
		{
			Coord3D surface = *primary;
			if (m_onlyOverWater && !(TheTerrainLogic && TheTerrainLogic->isUnderwater(primary->x, primary->y, &surface.z)))
				return;
			reallyDoFX(&surface, primaryMtx, INVALID_ID, overrideRadius);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* secondary) const
	{
		if (primary)
		{
			if (primary->onFoot ? m_notOnFoot : m_onlyOnFoot)
				return;

			if (m_ricochet && secondary)
			{
				// HERE WE MUST BUILD A MATRIX WHICH WILL ORIENT THE NEW PARTICLE SYSTEM TO FACE AWAY FROM THE SECONDARY OBJECT
				// THE RESULT SHOULD LOOK LIKE THE DIRECTION OF THE "ATTACK" IS CARRIED THROUGH LIKE A RICOCHET
				Real deltaX = primary->position.x - secondary->position.x;
				Real deltaY = primary->position.y - secondary->position.y;
				Real aimingAngle = atan2(deltaY, deltaX);
				Matrix3D aimingMatrix(1);
				aimingMatrix.Rotate_Z( aimingAngle );

				reallyDoFX(&primary->position, &aimingMatrix, primary->id, 0.0f);
			}
			else
				// if we have an object, then adjust the offset and direction by the object's transformation
				// matrix, so that (say) an offset of +10 in the z axis "follows" the orientation of the object.
				reallyDoFX(m_atDoor ? &primary->door : &primary->position, &primary->transform, primary->id, 0.0f, primary);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "Name",									INI::parseAsciiString,			NULL, offsetof( ParticleSystemFXNugget, m_name ) },
			{ "Count",								INI::parseInt,							NULL, offsetof( ParticleSystemFXNugget, m_count ) },
			{ "Offset",								INI::parseCoord3D,					NULL, offsetof( ParticleSystemFXNugget, m_offset ) },
			{ "Radius",								INI::parseGameClientRandomVariable,		NULL, offsetof( ParticleSystemFXNugget, m_radius ) },
			{ "Height",								INI::parseGameClientRandomVariable,		NULL, offsetof( ParticleSystemFXNugget, m_height ) },
			{ "InitialDelay",					INI::parseGameClientRandomVariable,		NULL, offsetof( ParticleSystemFXNugget, m_delay ) },
			{ "RotateX",							INI::parseAngleReal,				NULL, offsetof( ParticleSystemFXNugget, m_rotateX ) },
			{ "RotateY",							INI::parseAngleReal,				NULL, offsetof( ParticleSystemFXNugget, m_rotateY ) },
			{ "RotateZ",							INI::parseAngleReal,				NULL, offsetof( ParticleSystemFXNugget, m_rotateZ ) },
			{ "OrientToObject",				INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_orientToObject ) },
			{ "Ricochet",				      INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_ricochet ) },
			{ "AttachToObject",				INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_attachToObject ) },
			{ "CreateAtGroundHeight",	INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_createAtGroundHeight ) },
			{ "UseCallersRadius",			INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_useCallersRadius ) },
			{ "AtTarget",							INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_atTarget ) },
			{ "AlongShot",						INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_alongShot ) },
			{ "AlongAtMost",					INI::parseReal,							NULL, offsetof( ParticleSystemFXNugget, m_alongAtMost ) },
			{ "FootprintBox",					INI::parseReal,							NULL, offsetof( ParticleSystemFXNugget, m_footprintBox ) },
			{ "HullOffset",						INI::parseCoord3D,					NULL, offsetof( ParticleSystemFXNugget, m_hullOffset ) },
			{ "AtDoor",								INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_atDoor ) },
			{ "OnlyOnFoot",						INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_onlyOnFoot ) },
			{ "NotOnFoot",						INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_notOnFoot ) },
			{ "OnlyOverWater",				INI::parseBool,							NULL, offsetof( ParticleSystemFXNugget, m_onlyOverWater ) },
			{ 0, 0, 0, 0 }
		};

		ParticleSystemFXNugget* nugget = newInstance( ParticleSystemFXNugget );	
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

protected:

	void reallyDoFX(const Coord3D *primary, const Matrix3D* mtx, ObjectID thingToAttachTo, Real overrideRadius, const FXObjectView *hull = NULL ) const
	{
		Coord3D offset = m_offset;
		// HullOffset counts in halves of the hull's length and width and in its height: 0 0 1 is the middle of any roof
		if (hull)
		{
			offset.x += m_hullOffset.x * hull->footprint.x;
			offset.y += m_hullOffset.y * hull->footprint.y;
			offset.z += m_hullOffset.z * hull->height;
		}
		const Coord3D alongHull = offset;
		if (mtx)
		{
			adjustVector(&offset, mtx);
		}

		const ParticleSystemTemplate *tmp = TheParticleSystemManager->findTemplate(m_name);
		DEBUG_ASSERTCRASH(tmp, ("ParticleSystem %s not found\n",m_name.str()));
		if (tmp)
		{
			if (tmp->getBlastWaveRadius() > 0.0f && TheTacticalView)
				TheTacticalView->addScreenDistortion(primary, blastWaveOf(tmp->getBlastWaveRadius()));

			for (Int i = 0; i < m_count; i++ )
			{
				ParticleSystem *sys = TheParticleSystemManager->createWornParticleSystem(tmp, FXSkinScope::worn());
				if (sys)
				{
					Coord3D newPos;
					Real radius = m_radius.getValue();
					Real angle = GameClientRandomValueReal( 0.0f, 2.0f * PI );

					newPos.x = primary->x + offset.x + radius * cos(angle);
					newPos.y = primary->y + offset.y + radius * sin(angle);
					newPos.z = primary->z + offset.z;
					if( m_createAtGroundHeight && TheTerrainLogic )
					{
						//old way:
						//newPos.z = TheTerrainLogic->getGrsoundHeight( newPos.x, newPos.y ) + 1;// The plus one prevents scissoring with terrain
						
						//new way: now we allow bridges in the GroundHeight.
						PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(&newPos);
						newPos.z = TheTerrainLogic->getLayerHeight( newPos.x, newPos.y, layer );
					}
					else
						newPos.z += m_height.getValue();


					if ((m_orientToObject || m_alongShot) && mtx)
					{
						sys->setLocalTransform(mtx);
					}
					if (m_alongShot)
						sys->setBurstLength(overrideRadius);
					if (m_rotateX != 0.0f)
						sys->rotateLocalTransformX(m_rotateX);
					if (m_rotateY != 0.0f)
						sys->rotateLocalTransformY(m_rotateY);
					if (m_rotateZ != 0.0f)
						sys->rotateLocalTransformZ(m_rotateZ);

					// FootprintBox emits over the caller's hull, this fraction of its length and width, as a
					// flat box turned to its heading, so a long vehicle blasts long.  Played at a position,
					// with no object, the system keeps its own volume.
					if (m_footprintBox > 0.0f && hull)
					{
						Coord3D halfSize;
						halfSize.x = hull->footprint.x * m_footprintBox;
						halfSize.y = hull->footprint.y * m_footprintBox;
						halfSize.z = 0.0f;
						sys->setEmissionVolumeBox(halfSize);
						if (!m_orientToObject)
							sys->rotateLocalTransformZ(mtx->Get_Z_Rotation());
					}

					// an endless system meant to ride an object, played at a bare position, has nothing
					// to end it and would stay all match; EA ends it with its object, so drop it here
					if (m_attachToObject && thingToAttachTo == INVALID_ID && sys->isSystemForever())
					{
						sys->destroy();
						continue;
					}

					// by ID: an object the tick destroyed after asking for this is gone now, and the
					// system lets go of it on its first update as it did of a dying one
					if (m_attachToObject && thingToAttachTo != INVALID_ID)
					{
						// a HullOffset goes along with the object; a plain Offset never did
						if (hull && m_hullOffset.length() > 0.0f)
							sys->setPosition(&alongHull);
						sys->attachToObjectID(thingToAttachTo);
					}
					else
						sys->setPosition( &newPos );

					Real delayInMsec = m_delay.getValue();
					if (delayInMsec >= 0.0f)
					{
						UnsignedInt delayInFrames = REAL_TO_INT_CEIL(ConvertDurationFromMsecsToFrames(delayInMsec));
						sys->setInitialDelay(delayInFrames);
					}

					if( m_useCallersRadius  &&  overrideRadius )
					{
						ParticleSystemInfo::EmissionVolumeType type = sys->getEmisionVolumeType();

						if( type == ParticleSystemInfo::EmissionVolumeType::SPHERE )
							sys->setEmissionVolumeSphereRadius( overrideRadius );
						else if( type == ParticleSystemInfo::EmissionVolumeType::CYLINDER )
							sys->setEmissionVolumeCylinderRadius( overrideRadius );
					}
				}
			}
		}
	}


private:
	AsciiString			m_name;
	Int							m_count;
	Coord3D					m_offset;
	GameClientRandomVariable	m_radius;
	GameClientRandomVariable	m_height;
	GameClientRandomVariable	m_delay;
	Real						m_rotateX, m_rotateY, m_rotateZ;
	Real						m_footprintBox;
	Coord3D					m_hullOffset;
	Bool						m_atDoor;
	Bool						m_onlyOnFoot, m_notOnFoot;
	Bool						m_onlyOverWater;			///< for a list played at a place, and then on the water's surface
	Bool						m_orientToObject;
	Bool						m_attachToObject;
	Bool						m_createAtGroundHeight;
	Bool						m_useCallersRadius;
	Bool						m_atTarget;
	Bool						m_alongShot;
	Real						m_alongAtMost;				///< how far of the shot AlongShot draws the burst out, 0 for all the way
	Bool						m_ricochet;
};  
EMPTY_DTOR(ParticleSystemFXNugget)

//-------------------------------------------------------------------------------------------------
class FXListAtBonePosFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(FXListAtBonePosFXNugget, "FXListAtBonePosFXNugget")		
public:

	FXListAtBonePosFXNugget()
	{
		m_fx = NULL;
    m_boneName.clear();
    m_orientToBone = true;
	}

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		DEBUG_CRASH(("You must use the object form for this effect"));
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary)
		{
      // first, try the unadorned name.
			doFxAtBones(primary, 0);

      // then, try the 01,02,03...etc names.
			doFxAtBones(primary, 1);
		}
		else
		{
			DEBUG_CRASH(("You must have a primary source for this effect"));
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] = 
		{
			{ "FX",								  	INI::parseFXList,			    NULL, offsetof( FXListAtBonePosFXNugget, m_fx ) },
			{ "BoneName",							INI::parseAsciiString,		NULL, offsetof( FXListAtBonePosFXNugget, m_boneName ) },
			{ "OrientToBone",					INI::parseBool,					  NULL, offsetof( FXListAtBonePosFXNugget, m_orientToBone ) },
			{ 0, 0, 0, 0 }
		};

		FXListAtBonePosFXNugget* nugget = newInstance( FXListAtBonePosFXNugget );	
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

protected:

	void doFxAtBones(const FXObjectView* obj, Int start) const
	{
    Coord3D bonePos[MAX_BONE_POINTS];
    Matrix3D boneMtx[MAX_BONE_POINTS];

    const Drawable* draw = obj->drawable;
		if (draw)
		{
			// yes, BONEPOS_CURRENT_CLIENT_ONLY -- this is client-only, so should be safe to do.
			Int count = draw->getCurrentClientBonePositions(m_boneName.str(), start, bonePos, boneMtx, MAX_BONE_POINTS);
			for (Int i = 0; i < count; ++i)
			{
				// Thing::convertBonePosToWorldPos, on the transform the object had at the call
				Coord3D p;
				Matrix3D m;
				m.mul(obj->transform, boneMtx[i]);
				Vector3 v(bonePos[i].x, bonePos[i].y, bonePos[i].z);
				Matrix3D::Transform_Vector(obj->transform, v, &v);
				p.x = v.X;
				p.y = v.Y;
				p.z = v.Z;
				FXList::doFXPos(m_fx, &p, &m, 0.0f, NULL, 0.0f);
			}
		}
	}

private:

	enum { MAX_BONE_POINTS = 40 };

	const FXList*		m_fx;
  AsciiString     m_boneName;
  Bool            m_orientToBone;
};  
EMPTY_DTOR(FXListAtBonePosFXNugget)

//-------------------------------------------------------------------------------------------------
/** Lays a look of SkinCover.h once over the object the list plays on, or with a Radius over every building and vehicle
	* that near, the farther ones later. */
class CoverFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(CoverFXNugget, "CoverFXNugget", 16, 16)
public:

	CoverFXNugget() : m_look(SKIN_COVER_NONE), m_seconds(1.0f), m_color(0), m_radius(0.0f), m_speed(0.0f), m_onlyOwn(FALSE) { }

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		if (primary)
			coverRound(*primary, ANY_PLAYER);
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary == NULL)
			return;
		if (m_radius > 0.0f)
		{
			coverRound(primary->position, m_onlyOwn ? primary->playerIndex : ANY_PLAYER);
			return;
		}
		// asked again: the tick may have destroyed it since the list was called
		const Object *object = TheGameLogic->findObjectByID(primary->id);
		if (object && object->getDrawable())
			object->getDrawable()->skinCover().play(m_look, m_seconds, 0.0f, m_color, TheGameLogic->getFrame());
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const char *const lookNames[] = SKIN_COVER_NAMES;
		static const FieldParse myFieldParse[] =
		{
			{ "Look",				INI::parseIndexList,						lookNames, offsetof( CoverFXNugget, m_look ) },
			{ "Seconds",		INI::parsePositiveNonZeroReal,	NULL, offsetof( CoverFXNugget, m_seconds ) },
			{ "Color",			INI::parseColorInt,							NULL, offsetof( CoverFXNugget, m_color ) },
			{ "Radius",			INI::parseReal,									NULL, offsetof( CoverFXNugget, m_radius ) },
			{ "Speed",			INI::parseReal,									NULL, offsetof( CoverFXNugget, m_speed ) },
			{ "OnlyOwn",		INI::parseBool,									NULL, offsetof( CoverFXNugget, m_onlyOwn ) },
			{ 0, 0, 0, 0 }
		};

		CoverFXNugget* nugget = newInstance( CoverFXNugget );
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

private:

	enum { ANY_PLAYER = -2 };			// -1 is an object without one

	void coverRound(const Coord3D &spot, Int playerIndex) const
	{
		for (Drawable *draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable())
		{
			if (!draw->isAnyKindOf(KINDOFMASK_FS) && !draw->isKindOf(KINDOF_VEHICLE))
				continue;
			if (playerIndex != ANY_PLAYER && draw->getObjectForDraw().playerIndex != playerIndex)
				continue;
			const Real away = (Real)hypot(draw->getPosition()->x - spot.x, draw->getPosition()->y - spot.y);
			if (away <= m_radius)
				draw->skinCover().play(m_look, m_seconds, m_speed > 0.0f ? away / m_speed : 0.0f, m_color, TheGameLogic->getFrame());
		}
	}

	Int			m_look;				///< SkinCoverLook
	Real		m_seconds;
	Color		m_color;			///< 0 for the player's own
	Real		m_radius;			///< 0 for the object alone
	Real		m_speed;			///< world units a second it spreads by, 0 for all at once
	Bool		m_onlyOwn;		///< the object's own player's only
};
EMPTY_DTOR(CoverFXNugget)

//-------------------------------------------------------------------------------------------------
/// Leaves a mark of SkinMark.h on the ground, in the colour of the object's player or, where the list plays at a spot, the local one's.
class MarkFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(MarkFXNugget, "MarkFXNugget", 16, 16)
public:

	MarkFXNugget() : m_saysItsName(FALSE) { m_offset.zero(); }

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real overrideRadius ) const
	{
		if (primary)
			leave(m_look, *primary, primaryMtx, overrideRadius, ThePlayerList->getLocalPlayer());
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary == NULL)
			return;
		SkinMarkLook look = m_look;
		if (m_saysItsName)
		{
			const Object *named = TheGameLogic->findObjectByID(primary->id);
			if (named == NULL || named->getTemplate()->getDisplayName().isEmpty())
				return;
			const UnicodeString &name = named->getTemplate()->getDisplayName();
			look.picture.format("SkinSeal%08X", (UnsignedInt)std::hash<std::u16string_view>()(name.str()));		// short: a shadow keeps 31 letters of it
			TheDisplay->makeTextRing(look.picture, name);
		}
		leave(look, primary->position, &primary->transform, primary->boundingCircleRadius, primary->playerIndex >= 0 ? ThePlayerList->getNthPlayer(primary->playerIndex) : NULL);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "Offset",			INI::parseCoord3D,							NULL, offsetof( MarkFXNugget, m_offset ) },
			{ "SaysItsName",	INI::parseBool,								NULL, offsetof( MarkFXNugget, m_saysItsName ) },
			{ 0, 0, 0, 0 }
		};

		MarkFXNugget* nugget = newInstance( MarkFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		MultiIniFieldParse fields;
		fields.add(THE_SKIN_MARK_FIELDS, offsetof( MarkFXNugget, m_look ));
		fields.add(myFieldParse);
		ini->initFromINIMulti(nugget, fields);
		if ((nugget->m_look.picture.isEmpty() && !nugget->m_saysItsName) || nugget->m_look.seconds <= 0.0f)
		{
			DEBUG_LOG(("A Mark of an FX list needs a Picture, or SaysItsName, and its Seconds\n"));
			throw INI_INVALID_DATA;
		}
	}

private:

	void leave(const SkinMarkLook &look, const Coord3D &spot, const Matrix3D *mtx, Real radius, const Player *player) const
	{
		const Real LIES_ON_IT = 1.0f;
		Coord3D offset = m_offset;
		adjustVector(&offset, mtx);
		offset.add(&spot);
		const Real ground = TheTerrainLogic->getGroundHeight(spot.x, spot.y);
		if (spot.z - ground < LIES_ON_IT)
			offset.z += TheTerrainLogic->getGroundHeight(offset.x, offset.y) - ground;		// down a slope with it
		SkinMark_leave(look, offset, mtx ? mtx->Get_Z_Rotation() : 0.0f, radius, clientPlayerColor(player));
	}

	SkinMarkLook	m_look;
	Coord3D				m_offset;		///< forward, left and up of what it lies under
	Bool					m_saysItsName;	///< the picture is the name of what it lies under, round a ring
};
EMPTY_DTOR(MarkFXNugget)

//-------------------------------------------------------------------------------------------------
/// Presses a picture on the whole screen, wherever the list plays: for lists only their own player sees.
class StampFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(StampFXNugget, "StampFXNugget", 4, 4)
public:

	StampFXNugget() { m_middle.x = m_middle.y = 0.0f; }

	virtual void doFXPos(const Coord3D * /*primary*/, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		SkinScreen_addStamp(m_look, m_middle);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "Middle",			INI::parseCoord2D,							NULL, offsetof( StampFXNugget, m_middle ) },
			{ 0, 0, 0, 0 }
		};

		StampFXNugget* nugget = newInstance( StampFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		MultiIniFieldParse fields;
		fields.add(THE_SKIN_MARK_FIELDS, offsetof( StampFXNugget, m_look ));
		fields.add(myFieldParse);
		ini->initFromINIMulti(nugget, fields);
		if (nugget->m_look.picture.isEmpty() || nugget->m_look.seconds <= 0.0f || nugget->m_look.adds)
		{
			DEBUG_LOG(("A Stamp of an FX list needs a Picture and its Seconds, and cannot Add\n"));
			throw INI_INVALID_DATA;
		}
	}

private:

	SkinMarkLook	m_look;
	Coord2D				m_middle;		///< on the board of 1920 by 1080
};
EMPTY_DTOR(StampFXNugget)

//-------------------------------------------------------------------------------------------------
/// Throws a model of SkinProp.h from what the list plays on, in its player's paint and colour.
class PropFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(PropFXNugget, "PropFXNugget", 4, 4)
public:

	virtual void doFXPos(const Coord3D * /*primary*/, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		DEBUG_CRASH(("You must use the object form for this effect"));
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary && primary->playerIndex >= 0)
			SkinProp_throw(m_look, primary->transform, TankSkin_ofPlayer(primary->playerIndex), clientPlayerColor(ThePlayerList->getNthPlayer(primary->playerIndex)));
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		PropFXNugget* nugget = newInstance( PropFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		MultiIniFieldParse fields;
		fields.add(THE_SKIN_PROP_FIELDS, offsetof( PropFXNugget, m_look ));
		ini->initFromINIMulti(nugget, fields);
		const size_t FEWEST_KEYS = 2;
		if (nugget->m_look.model.isEmpty() || nugget->m_look.keys.size() < FEWEST_KEYS)
		{
			DEBUG_LOG(("A Prop of an FX list needs a Model and at least two Keys, '%s' has %d\n", nugget->m_look.model.str(), (Int)nugget->m_look.keys.size()));
			throw INI_INVALID_DATA;
		}
	}

private:

	SkinPropLook	m_look;
};
EMPTY_DTOR(PropFXNugget)

//-------------------------------------------------------------------------------------------------
/// Has the plane the list plays on rock its wings (Drawable::Rocking).
class RockFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(RockFXNugget, "RockFXNugget", 4, 4)
public:

	RockFXNugget() : m_angle(0.0f), m_seconds(1.0f), m_times(1) { }

	virtual void doFXPos(const Coord3D * /*primary*/, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		DEBUG_CRASH(("You must use the object form for this effect"));
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		const Object *object = primary ? TheGameLogic->findObjectByID(primary->id) : NULL;
		if (object == NULL || object->getDrawable() == NULL)
			return;
		const UnsignedInt frames = REAL_TO_INT(m_seconds * LOGICFRAMES_PER_SECOND);
		const Drawable::Rocking rocking = { m_angle, TheGameLogic->getFrame(), frames, m_times };
		object->getDrawable()->rock(rocking);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "Degrees",		INI::parseAngleReal,						NULL, offsetof( RockFXNugget, m_angle ) },
			{ "Seconds",		INI::parsePositiveNonZeroReal,	NULL, offsetof( RockFXNugget, m_seconds ) },
			{ "Times",			INI::parseInt,									NULL, offsetof( RockFXNugget, m_times ) },
			{ 0, 0, 0, 0 }
		};

		RockFXNugget* nugget = newInstance( RockFXNugget );
		ini->initFromINI(nugget, myFieldParse);
		((FXList*)instance)->addFXNugget(nugget);
	}

private:

	Real	m_angle;
	Real	m_seconds;
	Int		m_times;
};
EMPTY_DTOR(RockFXNugget)

//-------------------------------------------------------------------------------------------------
/// The wind of a blast in the trees round it (TreeGust.h).
class GustFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(GustFXNugget, "GustFXNugget", 4, 4)
public:

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		if (primary)
			TreeGust_blow(m_gust, *primary);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		GustFXNugget* nugget = newInstance( GustFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		ini->initFromINI(&nugget->m_gust, THE_TREE_GUST_FIELDS);
	}

private:

	TreeGust	m_gust;
};
EMPTY_DTOR(GustFXNugget)

//-------------------------------------------------------------------------------------------------
/// A second sunrise over the whole field (SecondDawn.h).
class DawnFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(DawnFXNugget, "DawnFXNugget", 4, 4)
public:

	virtual void doFXPos(const Coord3D * /*primary*/, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		SecondDawn_begin(m_dawn);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		DawnFXNugget* nugget = newInstance( DawnFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		ini->initFromINI(&nugget->m_dawn, THE_SECOND_DAWN_FIELDS);
	}

private:

	SecondDawn	m_dawn;
};
EMPTY_DTOR(DawnFXNugget)

//-------------------------------------------------------------------------------------------------
static Coord3D middleOf(const Object *object)
{
	Coord3D middle = *object->getPosition();
	middle.z += object->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
	return middle;
}

//-------------------------------------------------------------------------------------------------
/// what an FX list put off, each until its logic frame; filled and emptied where no tick runs
struct DueEffect
{
	UnsignedInt frame;
	std::function<void()> play;
};
static std::vector<DueEffect> s_dueEffects;

static void playAfter(Real milliseconds, const std::function<void()> &play)
{
	const DueEffect due = { TheGameLogic->getFrame() + REAL_TO_INT_CEIL(ConvertDurationFromMsecsToFrames(milliseconds)), play };
	s_dueEffects.push_back(due);
}

//-------------------------------------------------------------------------------------------------
void FXList::playDue()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const std::vector<DueEffect>::iterator waiting = std::stable_partition(s_dueEffects.begin(), s_dueEffects.end(),
		[now](const DueEffect &due) { return due.frame <= now; });
	// out of the queue first: what is played may put more in
	const std::vector<DueEffect> due(s_dueEffects.begin(), waiting);
	s_dueEffects.erase(s_dueEffects.begin(), waiting);
	for (size_t i = 0; i < due.size(); ++i)
		due[i].play();
}

//-------------------------------------------------------------------------------------------------
/// Plays another list a while later where this one played, whether what it played on is still there or not.
class LaterFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(LaterFXNugget, "LaterFXNugget", 8, 8)
public:

	LaterFXNugget() : m_fx(NULL), m_delay(0.0f) { }

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real overrideRadius ) const
	{
		if (primary == NULL)
			return;
		const Coord3D spot = *primary;
		const Matrix3D facing = primaryMtx ? *primaryMtx : Matrix3D(1);
		playAfter(m_delay, [this, spot, facing, overrideRadius]() { m_fx->doFXPosNow(&spot, &facing, 0.0f, NULL, overrideRadius); });
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary == NULL)
			return;
		FXObjectView view = *primary;
		view.drawable = NULL;		// it may be gone by then
		const Int worn = FXSkinScope::worn();
		playAfter(m_delay, [this, view, worn]() {
			const FXSkinScope burning(worn);
			m_fx->doFXObjNow(&view, NULL, TheGameLogic->findObjectByID(view.id));
		});
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "FX",					INI::parseFXList,								NULL, offsetof( LaterFXNugget, m_fx ) },
			{ "Delay",			INI::parseReal,									NULL, offsetof( LaterFXNugget, m_delay ) },
			{ 0, 0, 0, 0 }
		};

		LaterFXNugget* nugget = newInstance( LaterFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		ini->initFromINI(nugget, myFieldParse);
		if (nugget->m_fx == NULL || nugget->m_fx == instance)
		{
			DEBUG_LOG(("A Later of an FX list needs another list as its FX\n"));
			throw INI_INVALID_DATA;
		}
	}

private:

	const FXList*	m_fx;
	Real					m_delay;		///< milliseconds
};
EMPTY_DTOR(LaterFXNugget)

//-------------------------------------------------------------------------------------------------
/** Writes what the moment counts over the object: a sign, then its digits, from left to right on the screen, each a list of
	* its own.  FX = <what they open with>: that and Sign, or that and the digit, is the name of each, written before this one. */
class AmountFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(AmountFXNugget, "AmountFXNugget", 4, 4)
public:

	AmountFXNugget() : m_sign(NULL), m_digits(), m_apart(8.0f), m_height(0.0f), m_every(0.0f) { }

	virtual void doFXPos(const Coord3D * /*primary*/, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		DEBUG_CRASH(("You must use the object form for this effect"));
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary == NULL || primary->amount <= 0)
			return;
		std::vector<const FXList *> lists(1, m_sign);
		for (const char digit : std::to_string(primary->amount))
			lists.push_back(m_digits[digit - '0']);
		const Real toTheRight = TheTacticalView->getAngle();
		for (size_t i = 0; i < lists.size(); ++i)
		{
			const FXList *fx = lists[i];
			const Real across = (i - (lists.size() - 1) * 0.5f) * m_apart;
			Coord3D spot = primary->position;
			spot.x += cosf(toTheRight) * across;
			spot.y += sinf(toTheRight) * across;
			spot.z += primary->height + m_height;
			playAfter(i * m_every, [fx, spot]() { FXList::doFXPos(fx, &spot); });
		}
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const FieldParse myFieldParse[] =
		{
			{ "FX",					parseLists,											NULL, 0 },
			{ "Apart",			INI::parseReal,									NULL, offsetof( AmountFXNugget, m_apart ) },
			{ "Height",			INI::parseReal,									NULL, offsetof( AmountFXNugget, m_height ) },
			{ "Every",			INI::parseReal,									NULL, offsetof( AmountFXNugget, m_every ) },
			{ 0, 0, 0, 0 }
		};

		AmountFXNugget* nugget = newInstance( AmountFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		ini->initFromINI(nugget, myFieldParse);
		if (nugget->m_sign == NULL)
		{
			DEBUG_LOG(("An Amount of an FX list needs its FX\n"));
			throw INI_INVALID_DATA;
		}
	}

private:

	enum { DIGITS = 10 };

	static const FXList *listNamed(const AsciiString &name)
	{
		const FXList *fx = TheFXListStore->findFXList(name.str());
		if (fx == NULL)
		{
			DEBUG_LOG(("An Amount of an FX list wants %s written before it\n", name.str()));
			throw INI_INVALID_DATA;
		}
		return fx;
	}

	static void parseLists(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		AmountFXNugget *nugget = (AmountFXNugget *)instance;
		const AsciiString opening = ini->getNextToken();
		AsciiString name;
		name.format("%sSign", opening.str());
		nugget->m_sign = listNamed(name);
		for (Int digit = 0; digit < DIGITS; ++digit)
		{
			name.format("%s%d", opening.str(), digit);
			nugget->m_digits[digit] = listNamed(name);
		}
	}

	const FXList*	m_sign;
	const FXList*	m_digits[DIGITS];
	Real					m_apart;		///< from the middle of one to the next, world units
	Real					m_height;		///< over the top of the object
	Real					m_every;		///< milliseconds from one to the next
};
EMPTY_DTOR(AmountFXNugget)

//-------------------------------------------------------------------------------------------------
std::vector<size_t> FXList_nearestInTurn(const Coord3D &spot, const std::vector<Coord3D> &places, size_t most, Bool isChain)
{
	std::vector<size_t> left(places.size()), order;
	std::iota(left.begin(), left.end(), 0);
	Coord3D from = spot;
	while (order.size() < most && !left.empty())
	{
		const std::vector<size_t>::iterator nearest = std::min_element(left.begin(), left.end(),
			[&](size_t one, size_t other) { return calcDist(from, places[one]) < calcDist(from, places[other]); });
		order.push_back(*nearest);
		if (isChain)
			from = places[*nearest];
		left.erase(nearest);
	}
	return order;
}

//-------------------------------------------------------------------------------------------------
/** Plays another list on each unit round the spot, the nearest first, or Linked from the middle of each to the middle of
	* the one nearest it that is left: a thread, or lightning that leaps.  A unit this screen does not show is passed over. */
class EachFXNugget : public FXNugget
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(EachFXNugget, "EachFXNugget", 16, 16)
public:

	EachFXNugget() : m_fx(NULL), m_whose(WHOSE_ANY), m_radius(0.0f), m_most(MOST_UNLESS_SAID), m_every(0.0f), m_delay(0.0f), m_isLinked(FALSE), m_isFromSpot(FALSE), m_isOnlyAlike(FALSE) { }

	virtual void doFXPos(const Coord3D *primary, const Matrix3D* /*primaryMtx*/, const Real /*primarySpeed*/, const Coord3D * /*secondary*/, const Real /*overrideRadius*/ ) const
	{
		if (primary)
			playRound(*primary, ThePlayerList->getLocalPlayer()->getPlayerIndex(), NULL);
	}

	virtual void doFXObj(const FXObjectView* primary, const FXObjectView* /*secondary*/) const
	{
		if (primary)
			playRound(primary->position, primary->playerIndex, primary->drawable ? primary->drawable->getTemplate() : NULL);
	}

	static void parse(INI *ini, void *instance, void* /*store*/, const void* /*userData*/)
	{
		static const char *const whoseNames[] = { "Anybody", "Own", "Enemies", NULL };		// Whose
		static const FieldParse myFieldParse[] =
		{
			{ "FX",					INI::parseFXList,								NULL, offsetof( EachFXNugget, m_fx ) },
			{ "KindOf",			KindOfMaskType::parseFromINI,		NULL, offsetof( EachFXNugget, m_kindOf ) },
			{ "Whose",			INI::parseIndexList,						whoseNames, offsetof( EachFXNugget, m_whose ) },
			{ "Radius",			INI::parseReal,									NULL, offsetof( EachFXNugget, m_radius ) },
			{ "Most",				INI::parseInt,									NULL, offsetof( EachFXNugget, m_most ) },
			{ "Every",			INI::parseReal,									NULL, offsetof( EachFXNugget, m_every ) },
			{ "Delay",			INI::parseReal,									NULL, offsetof( EachFXNugget, m_delay ) },
			{ "Linked",			INI::parseBool,									NULL, offsetof( EachFXNugget, m_isLinked ) },
			{ "FromSpot",		INI::parseBool,									NULL, offsetof( EachFXNugget, m_isFromSpot ) },
			{ "OnlyAlike",	INI::parseBool,									NULL, offsetof( EachFXNugget, m_isOnlyAlike ) },
			{ 0, 0, 0, 0 }
		};

		EachFXNugget* nugget = newInstance( EachFXNugget );
		((FXList*)instance)->addFXNugget(nugget);
		ini->initFromINI(nugget, myFieldParse);
		if (nugget->m_fx == NULL || nugget->m_fx == instance || nugget->m_kindOf == KINDOFMASK_NONE)
		{
			DEBUG_LOG(("An Each of an FX list needs another list as its FX and a KindOf\n"));
			throw INI_INVALID_DATA;
		}
	}

private:

	enum Whose { WHOSE_ANY, WHOSE_OWN, WHOSE_ENEMY };		///< to the player of the object it plays on, at a spot to the local one
	enum { MOST_UNLESS_SAID = 24 };

	static Bool isShown(const Drawable &draw)
	{
		return !draw.isKindOf(KINDOF_IGNORED_IN_GUI) && !draw.isDrawableEffectivelyHidden() && !draw.getFullyObscuredByShroud();
	}

	static Bool isStillShown(const Object *object)
	{
		return object && object->getDrawable() && isShown(*object->getDrawable());
	}

	Bool isWanted(const Object *object, Int playerIndex) const
	{
		if (m_whose == WHOSE_ANY)
			return TRUE;
		const Int owner = TankSkin_seenPlayerIndex(object);		// a disguised truck is whose it pretends to be
		if (owner < 0 || playerIndex < 0)
			return FALSE;
		return m_whose == WHOSE_OWN ? owner == playerIndex
			: ThePlayerList->getNthPlayer(playerIndex)->getRelationship(ThePlayerList->getNthPlayer(owner)->getDefaultTeam()) == ENEMIES;
	}

	void playRound(const Coord3D &spot, Int playerIndex, const ThingTemplate *alike) const
	{
		playAfter(m_delay, [this, spot, playerIndex, alike]() { playOnThoseThere(spot, playerIndex, alike); });
	}

	void playOnThoseThere(const Coord3D &spot, Int playerIndex, const ThingTemplate *alike) const
	{
		std::vector<ObjectID> units;
		std::vector<Coord3D> places;
		for (const Drawable *draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable())
		{
			const Object *object = draw->getObject();
			if (object == NULL || object->isEffectivelyDead() || !draw->isAnyKindOf(m_kindOf) || !isShown(*draw) || !isWanted(object, playerIndex))
				continue;
			if (m_isOnlyAlike && draw->getTemplate() != alike)
				continue;
			if (m_radius > 0.0f && hypot(draw->getPosition()->x - spot.x, draw->getPosition()->y - spot.y) > m_radius)
				continue;
			units.push_back(object->getID());
			places.push_back(*draw->getPosition());
		}
		const std::vector<size_t> order = FXList_nearestInTurn(spot, places, m_most, m_isLinked);
		for (size_t i = 0; i < order.size(); ++i)
		{
			const ObjectID to = units[order[i]];
			const ObjectID from = i > 0 ? units[order[i - 1]] : INVALID_ID;
			if (!m_isLinked)
				playAfter(i * m_every, [this, to]() { playOn(TheGameLogic->findObjectByID(to)); });
			else if (i > 0 || m_isFromSpot)
				playAfter(i * m_every, [this, spot, from, to]() { playBetween(spot, from, to); });
		}
	}

	void playOn(const Object *unit) const
	{
		if (unit)			// it may have died since it was found
			FXList::doFXObj(m_fx, unit);
	}

	/// from where the two stand by now, INVALID_ID being the spot
	void playBetween(const Coord3D &spot, ObjectID fromID, ObjectID toID) const
	{
		const Object *from = TheGameLogic->findObjectByID(fromID), *to = TheGameLogic->findObjectByID(toID);
		if (!isStillShown(to) || (!isStillShown(from) && fromID != INVALID_ID))
			return;		// dead since, or back in the fog
		const Coord3D start = from ? middleOf(from) : spot, end = middleOf(to);
		FXList::doFXPos(m_fx, &start, NULL, 0.0f, &end);
	}

	const FXList*		m_fx;
	KindOfMaskType	m_kindOf;				///< any one of them
	Int							m_whose;				///< Whose
	Real						m_radius;				///< 0 for the whole map
	Int							m_most;
	Real						m_every;				///< milliseconds from one to the next
	Real						m_delay;				///< milliseconds before the units are looked for
	Bool						m_isLinked;
	Bool						m_isFromSpot;		///< the first link starts at the spot rather than at the first unit
	Bool						m_isOnlyAlike;	///< units of the object's own kind alone
};
EMPTY_DTOR(EachFXNugget)

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

static const FieldParse TheFXListFieldParse[] =
{
	{ "Sound",											SoundFXNugget::parse, 0, 0},		
	{ "RayEffect",									RayEffectFXNugget::parse, 0, 0},		
	{ "Tracer",											TracerFXNugget::parse, 0, 0},		
	{ "LightPulse",									LightPulseFXNugget::parse, 0, 0},		
	{ "ViewShake",									ViewShakeFXNugget::parse, 0, 0},
	{ "ScreenDistortion",						ScreenDistortionFXNugget::parse, 0, 0},
	{ "TerrainScorch",							TerrainScorchFXNugget::parse, 0, 0},		
	{ "ParticleSystem",							ParticleSystemFXNugget::parse, 0, 0},		
	{ "FXListAtBonePos",						FXListAtBonePosFXNugget::parse, 0, 0},
	{ "Cover",											CoverFXNugget::parse, 0, 0},
	{ "Mark",												MarkFXNugget::parse, 0, 0},
	{ "Stamp",											StampFXNugget::parse, 0, 0},
	{ "Prop",												PropFXNugget::parse, 0, 0},
	{ "Later",											LaterFXNugget::parse, 0, 0},
	{ "Amount",											AmountFXNugget::parse, 0, 0},
	{ "Each",												EachFXNugget::parse, 0, 0},
	{ "Rock",												RockFXNugget::parse, 0, 0},
	{ "Gust",												GustFXNugget::parse, 0, 0},
	{ "Dawn",												DawnFXNugget::parse, 0, 0},
	{ NULL, NULL, 0, 0 }  // keep this last
};

//-------------------------------------------------------------------------------------------------
FXList::FXList() : m_markRadius(0.0f), m_splashRadius(0.0f), m_craterRadius(0.0f)
{
}

//-------------------------------------------------------------------------------------------------
FXList::~FXList()
{
	clear();
}

//-------------------------------------------------------------------------------------------------
void FXList::clear()
{
	for (FXNuggetList::iterator it = m_nuggets.begin(); it != m_nuggets.end(); ++it)
	{
		if (*it)
			(*it)->deleteInstance();
	}
	m_nuggets.clear();
	m_markRadius = 0.0f;
	m_splashRadius = 0.0f;
	m_craterRadius = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/** Which lists are a blast that marks the ground goes by name, there being nothing else that says
	* so: a muzzle flash shakes the view as hard as a shell landing, and only fifty lists scorch on
	* their own, none of them a tank shell or a missile.  Client only, read once at parse, and no INI
	* line changes.  A list that scorches already keeps that and takes no burn on top.  Water Splashes
	* takes every blast the name says and every list that scorches: the names a burn leaves out still
	* throw water up, and a nuke goes by no blast's name.  How high it lands is asked where it lands. */
//-------------------------------------------------------------------------------------------------
void FXList::noteBlastByName(const char *name)
{
	static const char *const blasts[] = { "Detonation", "Explosion", "Explode", "Impact", "HitsGround", "HitGround", "Blast", "Crash" };
	static const char *const notBurns[] = { "Toxin", "Anthrax", "EMP", "Bio", "Cleanup", "Garrison", "Disguise", "FlashBang", "Patriot", "Stinger", "Spill" };

	Bool isBlast = FALSE;
	for (size_t i = 0; i < ARRAY_SIZE(blasts); ++i)
		isBlast = isBlast || strstr(name, blasts[i]) != NULL;
	Bool burns = isBlast;
	for (size_t i = 0; i < ARRAY_SIZE(notBurns); ++i)
		burns = burns && strstr(name, notBurns[i]) == NULL;

	Real radius = 10.0f;
	Bool scorches = FALSE;
	for (FXNuggetList::const_iterator it = m_nuggets.begin(); it != m_nuggets.end(); ++it)
	{
		const Real asked = (*it)->blastMarkRadius();
		scorches = scorches || asked < 0.0f;
		radius = max(radius, (Real)fabs(asked));
	}
	m_markRadius = burns && !scorches ? radius : 0.0f;
	m_splashRadius = isBlast || scorches ? radius : 0.0f;
	// A crater under a shell, a missile or a bomb ("Detonation") or anything that shakes the view
	// normally or scorches; a machine gun's "HitsGround", a gattling's "Impacts" and a prop's 10 do not.
	// Radius 10 (a tank shell) digs 8, capped at 24 so a nuke's is still a hole and not a pit.
	const Real CRATER_FROM_RADIUS = 12.0f;
	const Bool digs = burns && (scorches || radius >= CRATER_FROM_RADIUS || strstr(name, "Detonation") != NULL);
	m_craterRadius = digs ? min(0.8f * radius, 24.0f) : 0.0f;
}

//-------------------------------------------------------------------------------------------------
void FXList::leaveBlastMark(const Coord3D *at) const
{
	if ((m_markRadius <= 0.0f && m_craterRadius <= 0.0f) || !TheGlobalData->m_groundMarks)
		return;
	// any higher is a blast in the air or on a roof, and nothing of it lands
	const Real MAX_HEIGHT_OVER_GROUND = 15.0f;
	if (at->z - TheTerrainLogic->getGroundHeight(at->x, at->y) > MAX_HEIGHT_OVER_GROUND)
		return;
	if (m_craterRadius > 0.0f)
		TheGameClient->addCrater(at, m_craterRadius);
	if (m_markRadius <= 0.0f)
		return;
	// which burn by where it fell, not the client's random stream: a run with the option on plays
	// every other client-random effect as a run with it off does
	TheGameClient->addGroundMark(at, m_markRadius, SCORCH_1 + ((REAL_TO_INT(at->x) ^ REAL_TO_INT(at->y)) & 3));
}

//-------------------------------------------------------------------------------------------------
/// a list of the skin's own burns as it is written, and may play the list it stands for
static const Int OWN_LIST_SKIN = 0;

/// the list that skin plays in the place of this one (its FX lines), itself for none
static const FXList *wornList(Int skin, const FXList *fx)
{
	const std::vector<TankSkinSwap> &swaps = TankSkin_effectLists(skin);
	for (size_t i = 0; fx != NULL && i < swaps.size(); ++i)
		if (TheFXListStore->findFXList(swaps[i].from.str()) == fx)
			return TheFXListStore->findFXList(swaps[i].to.str());
	return fx;
}

/// the effect skin of that object's owner that has a list in fx's place for that name, 0 for none
static Int swappingSkin(const FXList *fx, const Object *obj, const AsciiString &name)
{
	const SkinLoadout loadout = TankSkin_ofOwner(obj);
	if (loadout == 0)
		return 0;
	std::vector<Int> skins;
	TankSkin_effectsOf(loadout, name, skins);
	for (size_t i = 0; i < skins.size(); ++i)
		if (wornList(skins[i], fx) != fx)
			return skins[i];
	return 0;
}

//-------------------------------------------------------------------------------------------------
Int FXList::skinFor(const FXList *fx, const Object *obj, const AsciiString &name)
{
	// the unit's own name first: two units may fire the same weapon
	const Int ownSwap = obj ? swappingSkin(fx, obj, obj->getTemplate()->getName()) : 0;
	const Int swapping = ownSwap != 0 ? ownSwap : swappingSkin(fx, obj, name);
	return swapping != 0 ? swapping : TankSkin_forWeapon(TankSkin_ofOwner(obj), name);
}

//-------------------------------------------------------------------------------------------------
void FXList::doFXPos(const FXList *fx, const Coord3D *primary, const Matrix3D *primaryMtx, const Real primarySpeed, const Coord3D *secondary, const Real overrideRadius)
{
	const Int skin = FXSkinScope::worn();
	const FXList *shown = wornList(skin, fx);
	const FXSkinScope burning(shown == fx ? skin : OWN_LIST_SKIN);
	if (shown)
		shown->doFXPos(primary, primaryMtx, primarySpeed, secondary, overrideRadius);
}

//-------------------------------------------------------------------------------------------------
/// the skin in scope, unless it leaves fx as it is and the effect skin for what obj is does not
static Int skinInScopeOrFor(const FXList *fx, const Object *obj)
{
	const Int inScope = FXSkinScope::worn();
	if (obj == NULL || wornList(inScope, fx) != fx)
		return inScope;
	const Int swapping = swappingSkin(fx, obj, obj->getTemplate()->getName());
	return swapping != 0 ? swapping : inScope;
}

//-------------------------------------------------------------------------------------------------
void FXList::doFXPosFor(const FXList *fx, const Object *owner, const Coord3D *primary)
{
	const FXSkinScope burning(skinInScopeOrFor(fx, owner));
	doFXPos(fx, primary);
}

//-------------------------------------------------------------------------------------------------
void FXList::doFXObj(const FXList *fx, const Object *primary, const Object *secondary)
{
	const Int skin = skinInScopeOrFor(fx, primary);
	const FXList *shown = wornList(skin, fx);
	const FXSkinScope burning(shown == fx ? skin : OWN_LIST_SKIN);
	if (shown)
		shown->doFXObj(primary, secondary);
}

//-------------------------------------------------------------------------------------------------
/// what that player's effect skin for the name plays at the moment, NULL for nothing
static const FXList *momentList(const char *moment, Int playerIndex, const AsciiString &name)
{
	const SkinLoadout loadout = TankSkin_ofPlayer(playerIndex);
	if (loadout == 0)
		return NULL;
	std::vector<Int> skins;
	TankSkin_effectsOf(loadout, name, skins);
	AsciiString ofThatName;
	ofThatName.format("%s_%s", moment, name.str());
	for (size_t i = 0; i < skins.size(); ++i)
	{
		const std::vector<TankSkinSwap> &swaps = TankSkin_effectLists(skins[i]);
		for (size_t j = 0; j < swaps.size(); ++j)
			if (swaps[j].from.compareNoCase(moment) == 0 || swaps[j].from.compareNoCase(ofThatName) == 0)
				if (const FXList *fx = TheFXListStore->findFXList(swaps[j].to.str()))
					return fx;
	}
	return NULL;
}

//-------------------------------------------------------------------------------------------------
void FXList::doMoment(const char *moment, const Object *owner, const Object *at)
{
	const FXList *fx = momentList(moment, TankSkin_seenPlayerIndex(owner), owner->getTemplate()->getName());
	const Object *seen = (at ? at : owner)->getOuterObject();
	if (fx == NULL || !seen->isLogicallyVisible())
		return;
	// a mine hides from its first update on and a plan always, so what they are laid with would tell an enemy where they are
	const Player *viewer = ThePlayerList->getLocalPlayer();
	const Bool isPlan = Object_isAwaitingBuilder(seen->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION), seen->getConstructionPercent());
	if ((isPlan || seen->isKindOf(KINDOF_MINE)) && viewer && viewer->isPlayerActive() && viewer->getRelationship(seen->getTeam()) != ALLIES)
		return;
	const FXSkinScope burning(OWN_LIST_SKIN);
	fx->doFXObj(seen);
}

//-------------------------------------------------------------------------------------------------
void FXList::doLink(const char *moment, const Object *owner, const Object *from, const Object *to)
{
	const FXList *fx = momentList(moment, TankSkin_seenPlayerIndex(owner), owner->getTemplate()->getName());
	if (fx == NULL || !owner->isLogicallyVisible())
		return;
	const Coord3D start = middleOf(from), end = middleOf(to);
	const FXSkinScope burning(OWN_LIST_SKIN);
	fx->doFXPos(&start, NULL, 0.0f, &end);
}

//-------------------------------------------------------------------------------------------------
void FXList::doPower(const AsciiString &power, const Object *user, const Coord3D *at)
{
	if (at == NULL && !user->isLogicallyVisible())
		return;
	const Int playerIndex = TankSkin_seenPlayerIndex(user);
	const Bool isOwn = user->getControllingPlayer() == ThePlayerList->getLocalPlayer();
	const FXList *const lists[] = { momentList(SkinMoment::POWER, playerIndex, power), isOwn ? momentList(SkinMoment::OWN_POWER, playerIndex, power) : NULL };
	const Coord3D home = *user->getPosition();
	const Coord3D spot = at ? *at : home;
	for (size_t i = 0; i < ARRAY_SIZE(lists); ++i)
	{
		const FXList *fx = lists[i];
		if (fx == NULL)
			continue;
		LogicThread::callAfterTick( [fx, spot, home, isOwn]() {
			const FXSkinScope burning(OWN_LIST_SKIN);
			// where the user's base lies is told to nobody else
			if (isOwn)
				fx->play(&spot, NULL, 0.0f, &home, 0.0f);
			else
				fx->doFXPosNow(&spot, NULL, 0.0f, NULL, 0.0f);
		} );
	}
}

//-------------------------------------------------------------------------------------------------
void FXList::doStolen(const AsciiString &power, const Object *thief, const Object *victim, Int amount)
{
	const FXList *fx = momentList(SkinMoment::STOLEN, TankSkin_seenPlayerIndex(thief), power);
	if (fx == NULL || !victim->isLogicallyVisible())
		return;
	FXObjectView view;
	view.take(victim);
	view.amount = amount;
	LogicThread::callAfterTick( [fx, view]() {
		const FXSkinScope burning(OWN_LIST_SKIN);
		fx->doFXObjNow(&view, NULL, TheGameLogic->findObjectByID(view.id));
	} );
}

//-------------------------------------------------------------------------------------------------
Bool FXList::doOrder(const char *moment, const Coord3D &at, Real heading, Real radius)
{
	const FXList *fx = momentList(moment, ThePlayerList->getLocalPlayer()->getPlayerIndex(), AsciiString::TheEmptyString);
	if (fx == NULL)
		return FALSE;
	Matrix3D facing(1);
	facing.Rotate_Z(heading);
	const FXSkinScope burning(OWN_LIST_SKIN);
	fx->play(&at, &facing, 0.0f, NULL, radius);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void FXList::doSignal(Int playerIndex, const Coord3D &at)
{
	const FXList *fx = momentList(SkinMoment::SIGNALLED, playerIndex, AsciiString::TheEmptyString);
	if (fx == NULL)
		return;
	LogicThread::callAfterTick( [fx, at]() {
		const FXSkinScope burning(OWN_LIST_SKIN);
		fx->play(&at, NULL, 0.0f, NULL, 0.0f);
	} );
}

//-------------------------------------------------------------------------------------------------
void FXList::doFXPos(const Coord3D *primary, const Matrix3D* primaryMtx, const Real primarySpeed, const Coord3D *secondary, const Real overrideRadius ) const
{
	if (!LogicThread::defersEffects())
	{
		doFXPosNow(primary, primaryMtx, primarySpeed, secondary, overrideRadius);
		return;
	}

	// LOGIC-THREAD.md phase 2, M5: after the tick, in order with its other effects, at the points the
	// call named.  Every nugget dereferences the primary, so it is always there.
	const Coord3D p = *primary;
	const Bool hasMtx = primaryMtx != NULL;
	const Matrix3D mtx = hasMtx ? *primaryMtx : Matrix3D(1);
	const Bool hasSecondary = secondary != NULL;
	const Coord3D s = hasSecondary ? *secondary : p;
	const Int worn = FXSkinScope::worn();
	LogicThread::callAfterTick( [this, p, hasMtx, mtx, primarySpeed, hasSecondary, s, overrideRadius, worn]() {
		const FXSkinScope burning( worn );
		doFXPosNow(&p, hasMtx ? &mtx : NULL, primarySpeed, hasSecondary ? &s : NULL, overrideRadius);
	} );
}

//-------------------------------------------------------------------------------------------------
void FXList::doFXPosNow(const Coord3D *primary, const Matrix3D* primaryMtx, const Real primarySpeed, const Coord3D *secondary, const Real overrideRadius ) const
{
	LOGIC_CENSUS( CENSUS_FXLIST );
	if (ThePartitionManager->getShroudStatusForPlayer(TheObserverCamera.getShroudPlayerIndex(), primary) == CELLSHROUD_CLEAR)
		play(primary, primaryMtx, primarySpeed, secondary, overrideRadius);
}

//-------------------------------------------------------------------------------------------------
void FXList::play(const Coord3D *primary, const Matrix3D* primaryMtx, const Real primarySpeed, const Coord3D *secondary, const Real overrideRadius ) const
{
	for (FXNuggetList::const_iterator it = m_nuggets.begin(); it != m_nuggets.end(); ++it)
	{
		(*it)->doFXPos(primary, primaryMtx, primarySpeed, secondary, overrideRadius);
	}
	leaveBlastMark(primary);
	if (m_splashRadius > 0.0f)
		TheGameClient->splashInWater(primary, m_splashRadius);
}

//-------------------------------------------------------------------------------------------------
void FXList::doFXObj(const Object* primary, const Object* secondary) const
{
	FXObjectView p = {}, s = {};
	if (primary)
		p.take(primary);
	if (secondary)
		s.take(secondary);

	// LOGIC-THREAD.md phase 2, M5: inside a tick the FX plays after it, as the objects stood here
	if (!LogicThread::defersEffects())
	{
		doFXObjNow(primary ? &p : NULL, secondary ? &s : NULL, primary);
		return;
	}
	const Bool hasPrimary = primary != NULL;
	const Bool hasSecondary = secondary != NULL;
	const Int worn = FXSkinScope::worn();
	LogicThread::callAfterTick( [this, p, s, hasPrimary, hasSecondary, worn]() {
		const FXSkinScope burning( worn );
		doFXObjNow(hasPrimary ? &p : NULL, hasSecondary ? &s : NULL, hasPrimary ? TheGameLogic->findObjectByID(p.id) : NULL);
	} );
}

//-------------------------------------------------------------------------------------------------
void FXList::doFXObjNow(const FXObjectView* primary, const FXObjectView* secondary, const Object* primaryObject) const
{
	LOGIC_CENSUS( CENSUS_FXLIST );
	if (primary)
	{
		// The shroud is asked here and not at the call: the object's answer is a cache that can take a
		// ghost snapshot into the scene.  An object the tick destroyed after asking is gone; the cells
		// under its centre and its edge answer instead, any one clear being the object's partial clear.
		const Int shroudPlayer = TheObserverCamera.getShroudPlayerIndex();
		Bool hidden;
		if (primaryObject)
			hidden = primaryObject->getShroudedStatus(shroudPlayer) > OBJECTSHROUD_PARTIAL_CLEAR;
		else if (primary->alwaysClear)
			hidden = FALSE;
		else
		{
			const Real r = primary->boundingCircleRadius;
			const Coord3D &c = primary->position;
			const Coord3D footprint[] = { c, { c.x + r, c.y, c.z }, { c.x - r, c.y, c.z }, { c.x, c.y + r, c.z }, { c.x, c.y - r, c.z } };
			hidden = TRUE;
			for (size_t i = 0; i < ARRAY_SIZE(footprint) && hidden; ++i)
				hidden = ThePartitionManager->getShroudStatusForPlayer(shroudPlayer, &footprint[i]) != CELLSHROUD_CLEAR;
		}
		// An enemy's stealth this screen has not found plays nothing either, or the sparks, flare and
		// light pulse of a hit mark the empty spot.  Its drawable's look is the screen's answer, the
		// one its attached fire and smoke follow.  A dying one plays, as StealthUpdate shows it.
		if (!hidden && primaryObject && !primaryObject->isEffectivelyDead())
		{
			const Drawable *draw = primaryObject->getDrawable();
			hidden = draw && draw->getStealthLook() == STEALTHLOOK_INVISIBLE;
		}
		// A wreck still on the screen gets its blast. The dead stay drawn a while after they pass into the
		// fog (GameClient's grace, so a shot-down aircraft is seen to crash), and a wreck that carried on
		// from the speed it died at often blows up out there: destroyed in the same tick, it left only
		// its fogged cells to answer, and a helicopter lying in plain view vanished without its explosion.
		if (hidden && primary->drawable && !primary->drawable->getFullyObscuredByShroud() &&
				(primaryObject == NULL || primaryObject->isEffectivelyDead()))
			hidden = FALSE;
		if (hidden)
			return;	//the primary object is fogged, shrouded or unseen stealth so don't bother with the effect.
	}

	for (FXNuggetList::const_iterator it = m_nuggets.begin(); it != m_nuggets.end(); ++it)
	{

		// HERE THE PRIMARY IS THE GUY RECEIVING THE FX, AND SECONDARY MIGHT BE THE GUY DEALING IT
		(*it)->doFXObj(primary, secondary);
	}
	if (primary)
	{
		leaveBlastMark(&primary->position);
		if (m_splashRadius > 0.0f)
			TheGameClient->splashInWater(&primary->position, m_splashRadius);
	}
}



//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
FXListStore::FXListStore()
{
}

//-------------------------------------------------------------------------------------------------
FXListStore::~FXListStore()
{
	m_fxmap.clear();
}

//-------------------------------------------------------------------------------------------------
const FXList *FXListStore::findFXList(const char* name) const
{
	if (strcasecmp(name, "None") == 0)
		return NULL;

  FXListMap::const_iterator it = m_fxmap.find(NAMEKEY(name));
  if (it != m_fxmap.end()) 
	{
		return &(*it).second;
	}
	// a Superweapon General's copy the fork's data names, which Classic dropped: EA's plain list is what he had
	if (m_classicDroppedGeneralCopies && strncmp(name, "SupW_", 5) == 0)
		return findFXList(name + 5);
	AsciiString retailName;
	return TheModNamespace.findRetailName(AsciiString(name), MODNAME_FXLIST, &retailName) ? findFXList(retailName.str()) : NULL;
}

//-------------------------------------------------------------------------------------------------
/*static */ void FXListStore::parseFXListDefinition(INI *ini)
{
	// read the FXList name
	const char *c = ini->getNextToken();
	const AsciiString name = c;	// the token's buffer goes on to the next line
	NameKeyType key = TheNameKeyGenerator->nameToKey(c);
	if (TheFXListStore->m_classicDropsBlocks)
	{
		// EA's list stands and a name only the fork has plays nothing.  An FXList is the client's
		// business, so a Classic and a Reforged player can share a match over it.
		if (strncmp(name.str(), "SupW_", 5) == 0)
			TheFXListStore->m_classicDroppedGeneralCopies = TRUE;
		else
			TheFXListStore->m_fxmap[key];
		FXList dropped;
		ini->initFromINI(&dropped, TheFXListFieldParse);
		return;
	}
	if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES)
	{
		FXListStore *store = TheFXListStore;
		if (store->m_fxmap.find(key) == store->m_fxmap.end())
			store->m_addedByMap.push_back(key);
		else if (store->m_beforeMapOverrides.find(key) == store->m_beforeMapOverrides.end()
			&& std::find(store->m_addedByMap.begin(), store->m_addedByMap.end(), key) == store->m_addedByMap.end())
			store->m_beforeMapOverrides[key].swap(store->m_fxmap[key]);	// the game's own list, kept whole
	}
	FXList& fxl = TheFXListStore->m_fxmap[key];
	fxl.clear();
	ini->initFromINI(&fxl, TheFXListFieldParse);
	fxl.noteBlastByName(name.str());
}

//-------------------------------------------------------------------------------------------------
/** A map.ini rewrote FXLists in place and the next match played with them.  The game's own lists
	* go back.  A list the map brought is emptied rather than removed: a weapon whose effect name
	* found nothing at startup was pointed at it when the map loaded (WeaponStore::postProcessLoad),
	* and an empty list draws what the missing one did, nothing. */
//-------------------------------------------------------------------------------------------------
void FXListStore::reset()
{
	s_dueEffects.clear();
	TreeGust_clear();
	SecondDawn_clear();
	SkinScreen_clearStamps();
	for (FXListMap::iterator it = m_beforeMapOverrides.begin(); it != m_beforeMapOverrides.end(); ++it)
	{
		FXList &live = m_fxmap[it->first];
		live.clear();
		live.swap(it->second);
	}
	m_beforeMapOverrides.clear();

	for (size_t i = 0; i < m_addedByMap.size(); ++i)
		m_fxmap[m_addedByMap[i]].clear();
	m_addedByMap.clear();
}

//-------------------------------------------------------------------------------------------------
/*static*/ void INI::parseFXListDefinition(INI *ini)
{
	FXListStore::parseFXListDefinition(ini);
}
