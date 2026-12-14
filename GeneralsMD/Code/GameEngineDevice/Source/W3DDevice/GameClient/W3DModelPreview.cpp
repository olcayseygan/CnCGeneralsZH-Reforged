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
// Modified 2026 by Olcay Seygan for Zero Hour Reforged; see the git history.

// W3DModelPreview.cpp: Display::drawModelPreview on W3D, one unit model drawn live inside a
// rectangle of a shell screen (the skins screen); and Display::drawShowcase, a team's units made the
// same way and stood on the versus load screen's hillside (at the end of the file).
//
// The 3D cursor is the precedent (W3DMouse::draw): a scene of its own and a camera of its own,
// rendered after the interface with the depth cleared, which the interface does not use.  The
// rectangle is an off-centre view plane over the whole screen (ModelPreviewFrame.h), since the
// camera's viewport never reaches Direct3D 11.  There is no scissor, so a turning model is framed by
// the cylinder its body sweeps about its own up axis, which it cannot leave at any turn, and a still
// (a card) by its body's box corners at its one turn (ModelPreviewFrame::fitPoints).  Rotors are
// hidden either way: nothing could clip their tips, and framing them shrank a Chinook to two thirds.
//
// The model is what a Drawable of the template draws in its default state: every W3DModelDraw kind
// of draw module the Drawable would make (the same MinLODRequired filter), each made by the asset
// manager with the skin and the house colour as W3DModelDraw makes it, with what that module hides
// hidden: the state's Hide/ShowSubObject lines, its muzzle flashes and every headlight beam, and its
// state's first animation looping (a Chinook's rotors).  It stands on a low octagonal steel plate with
// a line in the house colour, drawn as 2D triangles projected through the same camera before the
// model, so the model always stands over it.
//
// No GameLogic: no Object, no Drawable, nothing from the logic frame or its random stream.  The
// asset manager and the module data's state lookup are the render's to call (the tick parks the
// render before it touches either).

#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/ModelPreviewFrame.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DVolumetricShadow.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/ModuleFactory.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/LoadScreenLayout.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/scene.h"
#include "WW3D2/camera.h"
#include "WW3D2/light.h"
#include "WW3D2/hlod.h"
#include "WW3D2/hanim.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/render2d.h"
#include "WW3D2/dx11runtime.h"
#include "WW3D2/dx8renderer.h"
#include "Platform/RenderLighting.h"
#include "Platform/RenderPost.h"
#include "Platform/SunShadow.h"
#if defined(_WIN32)
#include "dx11post.h"	// DX11Post_Set_Warps; the library is not built off Windows
#endif

#include <math.h>
#include <string.h>
#include <vector>

namespace {

const float PREVIEW_TAN_HALF = 0.36f;			// about 40 degrees across the rectangle's narrower side
const float PREVIEW_ELEVATION = 0.38f;		// the eye about 22 degrees above the plate
const float PREVIEW_STILL_ELEVATION = 0.50f;	// a still from about 29 degrees, so the roof shows with the side
const float PREVIEW_HELD_SHARE = 0.94f;		// the body inside this share of the rectangle's half spans
const float PREVIEW_DIM = 0.6f;					// the light a look the account lacks is drawn under: dark enough to
																					// read as locked beside an owned one, light enough that Bronze, Gold
																					// and Emerald still tell apart (0.32 made the truck's five one grey)
const float PREVIEW_YAW = -0.70f;					// from the front right of a model facing +X at turn 0
const size_t PREVIEW_MOST_MODELS = 16;		// models kept for a screen that draws several at once

/* The preview's own light, the same every time: retail GameData.ini's afternoon object lights (sun,
	 sky fill, back fill), not the table the last map wrote, which a night or snow match leaves behind. */
struct PreviewLight
{
	float diffuse[3];
	float direction[3];
};
const float PREVIEW_AMBIENT[3] = { 56.0f / 255.0f, 52.0f / 255.0f, 44.0f / 255.0f };
const PreviewLight PREVIEW_LIGHTS[] =
{
	{ { 1.0f, 1.0f, 1.0f },																	{ -0.81f, 0.38f, -0.45f } },
	{ { 60.0f / 255.0f, 60.0f / 255.0f, 80.0f / 255.0f },	{ 0.79f, 0.62f, 0.0f } },
	{ { 30.0f / 255.0f, 30.0f / 255.0f, 20.0f / 255.0f },	{ 0.81f, -0.48f, -0.34f } },
};
const Int PREVIEW_LIGHT_COUNT = sizeof(PREVIEW_LIGHTS) / sizeof(PREVIEW_LIGHTS[0]);

/// a turret's bone in one of the model's parts, as its state names it (TurretBone, AltTurret)
struct PreviewTurret
{
	size_t part;
	Int bone;
	float artAngle;
};

struct PreviewModel
{
	AsciiString templateName;
	AsciiString state;								// the model condition it is shown in; empty for its default
	Int skin;
	Color house;
	std::vector<RenderObjClass *> parts;	// one a draw module; empty when the template has no model
	Vector3 center;										// the middle of what it sweeps turning: on its up axis, its box's middle height
	float radius;											// the sphere round that holding all of it at any turn
	float footprint;									// how far from the axis it reaches sideways
	float body;												// the plate's size: its body round the axis, long guns left out
	Bool drawn;												// one draw went through whole (Direct3D 11 compiles a new program off the frame)
	std::vector<Vector3> corners;			// the visible parts' box corners at the origin pose, rotor discs left out
	std::vector<RenderObjClass *> rotors;	// the rotors' own parts, held, hidden in a still
	float sweep;											// how far the corners reach from the up axis
	float lowZ, highZ;								// and how low and high they go
	std::vector<PreviewTurret> turrets;	// what the load screen's hillside turns
};

SimpleSceneClass *s_scene = NULL;
CameraClass *s_camera = NULL;
LightClass *s_lights[PREVIEW_LIGHT_COUNT] = { NULL };
std::vector<PreviewModel> s_models;				// most recently used last

Bool isNoModel(const AsciiString &name)
{
	return name.isEmpty() || name.compareNoCase("None") == 0;
}

// hide every part on a bone, every level of detail, as WeaponBarrelInfo::setMuzzleFlashHidden does
void hidePartsOnBone(RenderObjClass *robj, Int bone)
{
	if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		HLodClass *hlod = (HLodClass *)robj;
		for (Int lod = 0; lod < hlod->Get_LOD_Count(); ++lod)
			for (Int i = 0; i < hlod->Get_Lod_Model_Count(lod); ++i)
				if (hlod->Get_Lod_Model_Bone(lod, i) == bone)
					hlod->Peek_Lod_Model(lod, i)->Set_Hidden(true);
		return;
	}
	RenderObjClass *child = robj->Get_Sub_Object_On_Bone(0, bone);
	if (child)
	{
		child->Set_Hidden(true);
		child->Release_Ref();
	}
}

// what the real draw module hides on a new model: the state's own list, the muzzle flashes, the headlight beams
void hideLikeTheDrawModule(RenderObjClass *robj, const ModelConditionInfo *state)
{
	for (std::vector<ModelConditionInfo::HideShowSubObjInfo>::const_iterator it = state->m_hideShowVec.begin(); it != state->m_hideShowVec.end(); ++it)
		hideShowSubObject(robj, it->subObjName.str(), it->hide);

	// validateWeaponBarrelInfo's names (MUZZLEFX01 to 99, or the name alone), without its caches,
	// which are the tick's
	char buffer[256];
	for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
	{
		const AsciiString &flash = state->m_weaponMuzzleFlashName[slot];
		if (flash.isEmpty())
			continue;
		Int bone = robj->Get_Bone_Index(flash.str());
		if (bone > 0)
			hidePartsOnBone(robj, bone);
		for (Int i = 1; i <= 99; ++i)
		{
			snprintf(buffer, sizeof(buffer), "%s%02d", flash.str(), i);
			bone = robj->Get_Bone_Index(buffer);
			if (bone > 0)
				hidePartsOnBone(robj, bone);
		}
	}

	for (Int i = 0; i < robj->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *part = robj->Get_Sub_Object(i);
		if (strstr(part->Get_Name(), "HEADLIGHT"))
			part->Set_Hidden(true);
		part->Release_Ref();
	}
}

// one draw module's default state, made and dressed as W3DModelDraw makes it; NULL when it draws nothing
RenderObjClass *makePart(const ThingTemplate *tmpl, const ModelConditionInfo *state, Int skin, Color house)
{
	RenderObjClass *robj = W3DDisplay::m_assetManager->Create_Render_Obj(state->m_modelName.str(), tmpl->getAssetScale(), house, NULL, NULL, skin);
	if (robj == NULL)
		return NULL;

	hideLikeTheDrawModule(robj, state);

	// the state's first animation, looping: a soldier's stance, a Chinook's rotors
	if (!state->m_animations.empty())
	{
		HAnimClass *anim = W3DDisplay::m_assetManager->Get_HAnim(state->m_animations.front().getName().str());
		if (anim)
		{
			robj->Set_Animation(anim, 0, RenderObjClass::ANIM_MODE_LOOP);
			anim->Release_Ref();
		}
	}

	// the top level of detail always: a new HLodClass holds its coarsest
	if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
		((HLodClass *)robj)->Set_LOD_Level(((HLodClass *)robj)->Get_LOD_Count() - 1);
	robj->Set_Ignore_LOD_Cost(true);
	robj->Set_Force_Visible(true);
	return robj;
}

PreviewModel makeModel(const AsciiString &templateName, const AsciiString &stateName, Int skin, Color house)
{
	PreviewModel m;
	m.templateName = templateName;
	m.state = stateName;
	m.skin = skin;
	m.house = house;
	m.center.Set(0, 0, 0);
	m.radius = 1.0f;
	m.footprint = 1.0f;
	m.body = 1.0f;
	m.drawn = FALSE;
	m.sweep = 1.0f;
	m.lowZ = 0.0f;
	m.highZ = 1.0f;

	const ThingTemplate *tmpl = TheThingFactory ? TheThingFactory->findTemplate(templateName, FALSE) : NULL;
	if (tmpl == NULL)
	{
		DEBUG_LOG(("MODELPREVIEW: no template '%s'\n", templateName.str()));
		return m;
	}

	// every draw module a Drawable of it would make (Drawable's constructor), the W3DModelDraw kinds drawn
	Vector3 lo(0, 0, 0), hi(0, 0, 0);
	std::vector<AABoxClass> shown;		// every visible part's own box
	std::vector<RenderObjClass *> shownParts;	// and the part, held; NULL for a model taken whole
	const ModuleInfo &mi = tmpl->getDrawModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
	{
		const ModuleData *mdd = mi.getNthData(i);
		if (mdd == NULL)
			continue;
		if (TheGlobalData->m_useDrawModuleLOD && TheGameLODManager
				&& mdd->getMinimumRequiredGameLOD() > TheGameLODManager->getStaticLODLevel())
			continue;
		const W3DModelDrawModuleData *md = mdd->getAsW3DModelDrawModuleData();
		if (md == NULL)
			continue;
		ModelConditionFlags flags;
		if (stateName.isNotEmpty() && !flags.setBitByName(stateName.str()))
			DEBUG_LOG(("MODELPREVIEW: no model condition '%s'\n", stateName.str()));
		const ModelConditionInfo *state = md->findBestInfo(flags);
		if (state == NULL || isNoModel(state->m_modelName))
			continue;
		RenderObjClass *robj = makePart(tmpl, state, skin, house);
		if (robj == NULL)
		{
			DEBUG_LOG(("MODELPREVIEW: '%s' has no model '%s'\n", templateName.str(), state->m_modelName.str()));
			continue;
		}

		// what shows, not the whole art: the model's box takes in its hidden parts too (the supply
		// truck's reaches 85 units forward, three times its body), so the visible parts' own boxes,
		// posed at the origin
		Vector3 partLo(0, 0, 0), partHi(0, 0, 0);
		Bool any = FALSE;
		robj->Set_Transform(Matrix3D(true));
		robj->Update_Sub_Object_Transforms();
		Bool skinned = FALSE;
		for (Int s = 0; s <= robj->Get_Num_Sub_Objects(); ++s)
		{
			RenderObjClass *sub = NULL;
			AABoxClass box;
			if (s < robj->Get_Num_Sub_Objects())
			{
				sub = robj->Get_Sub_Object(s);
				// a collision box (the worker's PICKBOX, 17 units across) is never drawn
				if (sub->Class_ID() == RenderObjClass::CLASSID_AABOX || sub->Class_ID() == RenderObjClass::CLASSID_OBBOX)
				{
					sub->Release_Ref();
					continue;
				}
				// A skin's box is its rest pose, wider than the stance it is drawn in (the worker's took 18
				// units across a man 4 wide), so a skin is framed by the bones below instead.
				if (sub->Class_ID() == RenderObjClass::CLASSID_MESH)
				{
					MeshModelClass *model = ((MeshClass *)sub)->Get_Model();
					const Bool skin = model && model->Get_Flag(MeshGeometryClass::SKIN);
					REF_PTR_RELEASE(model);
					if (skin)
					{
						skinned |= !sub->Is_Hidden();
						sub->Release_Ref();
						continue;
					}
				}
				box = sub->Get_Bounding_Box();
			}
			else if (skinned)
			{
				// the posed skeleton: every bone above the ground at the state's first frame, padded by a
				// limb's and a head's thickness, standing on the ground
				Vector3 bLo(0, 0, 0), bHi(0, 0, 0);
				Bool bones = FALSE;
				for (Int b = 1; b < robj->Get_Num_Bones(); ++b)
				{
					const Vector3 p = robj->Get_Bone_Transform(b).Get_Translation();
					if (p.Z < -200.0f)
						continue;		// a parked bone, as below
					if (!bones)
						bLo = bHi = p;
					bLo.Update_Min(p);
					bHi.Update_Max(p);
					bones = TRUE;
				}
				if (!bones)
					continue;
				bLo -= Vector3(1.2f, 1.2f, 0.0f);
				bHi += Vector3(1.2f, 1.2f, 1.5f);
				bLo.Z = WWMath::Min(bLo.Z, 0.0f);
				box.Init_Min_Max(bLo, bHi);
			}
			else
				continue;
			// a part whose animation buries it, as an infantryman's stance puts the crate he carries and
			// his mine detector 1392 units under the ground: drawn out of sight there, and framing it
			// shrank the worker to a speck.  Only a part parked that far down: one that hangs a little under
			// the origin is real and stays in the frame.
			// ponytail: a fixed depth, ten times a tall unit's height; a model with real parts that deep needs a relative test
			const Bool buried = box.Center.Z + box.Extent.Z < -200.0f;
			if (buried && sub && !sub->Is_Hidden())
				DEBUG_LOG(("MODELPREVIEW: '%s' part '%s' buried at %.1f, left out of the frame\n", templateName.str(),
					sub->Get_Name(), box.Center.Z + box.Extent.Z));
			if (!(sub && sub->Is_Hidden()) && !buried)
			{
				shown.push_back(box);
				if (sub)
					sub->Add_Ref();
				shownParts.push_back(sub);
				if (!any)
				{
					partLo = box.Center - box.Extent;
					partHi = box.Center + box.Extent;
					any = TRUE;
				}
				else
				{
					partLo.Update_Min(box.Center - box.Extent);
					partHi.Update_Max(box.Center + box.Extent);
				}
			}
			if (sub)
				sub->Release_Ref();
		}
		if (!any)
		{
			AABoxClass box;
			robj->Get_Obj_Space_Bounding_Box(box);
			partLo = box.Center - box.Extent;
			partHi = box.Center + box.Extent;
			shown.push_back(box);
			shownParts.push_back(NULL);
		}
		if (m.parts.empty())
		{
			lo = partLo;
			hi = partHi;
		}
		else
		{
			lo.Update_Min(partLo);
			hi.Update_Max(partHi);
		}
		m.parts.push_back(robj);
		for (Int t = 0; t < MAX_TURRETS; ++t)
		{
			const ModelConditionInfo::TurretInfo &info = state->m_turrets[t];
			if (info.m_turretAngleNameKey == NAMEKEY_INVALID)
				continue;
			const Int bone = robj->Get_Bone_Index(TheNameKeyGenerator->keyToName(info.m_turretAngleNameKey).str());
			if (bone <= 0)
				continue;
			const PreviewTurret turret = { m.parts.size() - 1, bone, info.m_turretArtAngle };
			m.turrets.push_back(turret);
		}
		DEBUG_LOG(("MODELPREVIEW: '%s' skin %d part '%s' box (%.1f,%.1f,%.1f) to (%.1f,%.1f,%.1f)\n", templateName.str(), skin,
			state->m_modelName.str(), partLo.X, partLo.Y, partLo.Z, partHi.X, partHi.Y, partHi.Z));
	}
	if (m.parts.empty())
	{
		DEBUG_LOG(("MODELPREVIEW: nothing to draw for '%s'\n", templateName.str()));
		return m;
	}

	// It turns about its own origin, the upright the game turns it about, so what it sweeps is a
	// cylinder round that axis: its box's farthest corner sideways, its box's height.  The bounding
	// sphere's centre sits well off the axis on a long barrel (a Crusader's 15 units forward), and
	// turning about that centre left the hull off its plate.
	const float farX = WWMath::Max(fabsf(lo.X), fabsf(hi.X));
	const float farY = WWMath::Max(fabsf(lo.Y), fabsf(hi.Y));
	m.footprint = WWMath::Max(sqrtf(farX * farX + farY * farY), 0.5f);
	const float halfHeight = 0.5f * (hi.Z - lo.Z);
	m.center.Set(0.0f, 0.0f, 0.5f * (hi.Z + lo.Z));
	m.radius = sqrtf(m.footprint * m.footprint + halfHeight * halfHeight);

	// The frame holds the body; a rotor is hidden in the preview: a part over twelve times wider than
	// it is tall and at least a quarter of the model's width is a disc (the Chinook's blades reach 20
	// units sideways of a narrow hull; a tank's track is about seven times wider than tall).
	// ponytail: a shape rule, not a name list; a flat wide part of a new model counts as a disc
	float widest = 0.0f;
	for (size_t i = 0; i < shown.size(); ++i)
		widest = WWMath::Max(widest, WWMath::Max(shown[i].Extent.X, shown[i].Extent.Y));
	Vector3 bodyLo(0, 0, 0), bodyHi(0, 0, 0);
	std::vector<size_t> thin;
	for (Int pass = 0; pass < 2 && m.corners.empty(); ++pass)
	{
		for (size_t i = 0; i < shown.size(); ++i)
		{
			const AABoxClass &box = shown[i];
			const float across = WWMath::Max(box.Extent.X, box.Extent.Y);
			if (pass == 0 && box.Extent.Z < 0.08f * across && across > 0.25f * widest)
			{
				thin.push_back(i);
				continue;
			}
			for (Int c = 0; c < 8; ++c)
			{
				const Vector3 corner(box.Center.X + ((c & 1) ? box.Extent.X : -box.Extent.X),
					box.Center.Y + ((c & 2) ? box.Extent.Y : -box.Extent.Y),
					box.Center.Z + ((c & 4) ? box.Extent.Z : -box.Extent.Z));
				if (m.corners.empty())
					bodyLo = bodyHi = corner;
				bodyLo.Update_Min(corner);
				bodyHi.Update_Max(corner);
				m.corners.push_back(corner);
			}
		}
		if (m.corners.empty())
			thin.clear();		// nothing but flat parts: frame them as the body
	}
	// a flat part in the body's top quarter is a rotor (the Chinook's two at 13.8 and 16.0 of 16.8);
	// one lower down (a plate on the Crusader at 6.2 of 11.3) stays out of the frame altogether
	for (size_t t = 0; t < thin.size(); ++t)
	{
		const AABoxClass &box = shown[thin[t]];
		const Bool rotor = box.Center.Z > bodyLo.Z + 0.75f * (bodyHi.Z - bodyLo.Z);
		DEBUG_LOG(("MODELPREVIEW: '%s' flat part at (%.1f,%.1f,%.1f) reach %.1f by %.1f, %s\n", templateName.str(),
			box.Center.X, box.Center.Y, box.Center.Z, box.Extent.X, box.Extent.Y, rotor ? "a rotor" : "left out"));
		if (!rotor)
			continue;
		if (shownParts[thin[t]])
		{
			shownParts[thin[t]]->Add_Ref();
			m.rotors.push_back(shownParts[thin[t]]);
		}
	}
	for (size_t i = 0; i < shownParts.size(); ++i)
		REF_PTR_RELEASE(shownParts[i]);
	m.sweep = 0.5f;
	for (size_t i = 0; i < m.corners.size(); ++i)
		m.sweep = WWMath::Max(m.sweep, sqrtf(m.corners[i].X * m.corners[i].X + m.corners[i].Y * m.corners[i].Y));
	m.lowZ = bodyLo.Z;
	m.highZ = bodyHi.Z;

	// the body round the axis: the box's nearer end each way, mirrored, which leaves out a gun
	// reaching far forward (the Crusader's box runs -15 to +45 on X, its hull about 15 each way)
	const float nearX = WWMath::Max(WWMath::Min(fabsf(bodyLo.X), fabsf(bodyHi.X)), 0.0f);
	const float nearY = WWMath::Max(WWMath::Min(fabsf(bodyLo.Y), fabsf(bodyHi.Y)), 0.0f);
	m.body = WWMath::Max(sqrtf(nearX * nearX + nearY * nearY), 0.25f * m.sweep);

	DEBUG_LOG(("MODELPREVIEW: '%s' skin %d, %d parts, swept radius %.1f, body %.1f, body sweep %.1f, body box (%.1f,%.1f,%.1f) to (%.1f,%.1f,%.1f), %d discs\n",
		templateName.str(), skin, (Int)m.parts.size(), m.footprint, m.body, m.sweep,
		bodyLo.X, bodyLo.Y, bodyLo.Z, bodyHi.X, bodyHi.Y, bodyHi.Z, (Int)m.rotors.size()));
	return m;
}

void releaseModel(PreviewModel &m)
{
	for (size_t i = 0; i < m.rotors.size(); ++i)
		REF_PTR_RELEASE(m.rotors[i]);
	m.rotors.clear();
	for (size_t i = 0; i < m.parts.size(); ++i)
		REF_PTR_RELEASE(m.parts[i]);
	m.parts.clear();
}

PreviewModel *findModel(const AsciiString &templateName, const AsciiString &state, Int skin, Color house)
{
	for (size_t i = 0; i < s_models.size(); ++i)
	{
		if (s_models[i].skin == skin && s_models[i].house == house && s_models[i].templateName == templateName
			&& s_models[i].state == state)
		{
			if (i + 1 < s_models.size())
			{
				PreviewModel used = s_models[i];
				s_models.erase(s_models.begin() + i);
				s_models.push_back(used);
			}
			return &s_models.back();
		}
	}
	// ponytail: an evicted look's munged prototype and recoloured sheets stay until freeModelPreviews
	// (or the next reset) releases unused assets; bounded by the screen's looks in one house colour
	if (s_models.size() >= PREVIEW_MOST_MODELS)
	{
		releaseModel(s_models.front());
		s_models.erase(s_models.begin());
	}
	s_models.push_back(makeModel(templateName, state, skin, house));
	return &s_models.back();
}

void makeScene()
{
	if (s_scene)
		return;
	s_scene = NEW_REF(SimpleSceneClass, ());
	s_camera = NEW_REF(CameraClass, ());

	s_scene->Set_Ambient_Light(Vector3(PREVIEW_AMBIENT[0], PREVIEW_AMBIENT[1], PREVIEW_AMBIENT[2]));
	for (Int i = 0; i < PREVIEW_LIGHT_COUNT; ++i)
	{
		const PreviewLight &l = PREVIEW_LIGHTS[i];
		s_lights[i] = NEW_REF(LightClass, (LightClass::DIRECTIONAL));
		s_lights[i]->Set_Ambient(Vector3(0, 0, 0));
		s_lights[i]->Set_Diffuse(Vector3(l.diffuse[0], l.diffuse[1], l.diffuse[2]));
		s_lights[i]->Set_Specular(Vector3(0, 0, 0));
		// as W3DDisplay::setTimeOfDay places the world's: the light's Z axis is its direction
		Matrix3D mtx;
		mtx.Set(Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(l.direction[0], l.direction[1], l.direction[2]), Vector3(0, 0, 0));
		s_lights[i]->Set_Transform(mtx);
		s_scene->Add_Render_Object(s_lights[i]);
	}
}

// the preview's own light at share of its strength, ambient included
void setPreviewLight(float share)
{
	s_scene->Set_Ambient_Light(Vector3(PREVIEW_AMBIENT[0], PREVIEW_AMBIENT[1], PREVIEW_AMBIENT[2]) * share);
	for (Int i = 0; i < PREVIEW_LIGHT_COUNT; ++i)
	{
		const PreviewLight &l = PREVIEW_LIGHTS[i];
		s_lights[i]->Set_Diffuse(Vector3(l.diffuse[0], l.diffuse[1], l.diffuse[2]) * share);
	}
}

UnsignedInt scaleColor(UnsignedInt argb, float k)
{
	UnsignedInt r = (UnsignedInt)((float)((argb >> 16) & 0xff) * k);
	UnsignedInt g = (UnsignedInt)((float)((argb >> 8) & 0xff) * k);
	UnsignedInt b = (UnsignedInt)((float)(argb & 0xff) * k);
	if (r > 255) r = 255;
	if (g > 255) g = 255;
	if (b > 255) b = 255;
	return (argb & 0xff000000) | (r << 16) | (g << 8) | b;
}

// draws Direct3D 11 has left out so far while a program compiled off the frame; nought on Direct3D 9
unsigned long long drawsWaited()
{
	unsigned shipped = 0, held = 0, offFrame = 0;
	double longest = 0.0;
	unsigned long long waited = 0;
	Direct3D11_Program_Statistics(shipped, held, offFrame, longest, waited);
	return waited;
}

}	// namespace

// W3DDisplay::drawModelPreview ===============================================
//=============================================================================
void W3DDisplay::drawModelPreview( const AsciiString &templateName, Int skin, Color house, Int x, Int y, Int w, Int h, Real turns, Bool dim, Bool still, const char *state )
{
	if( isRecording() ) { record( [=]() { drawModelPreview( templateName, skin, house, x, y, w, h, turns, dim, still, state ); } ); return; }
	if( w <= 0 || h <= 0 || m_assetManager == NULL || templateName.isEmpty() )
		return;

	makeScene();
	PreviewModel *model = findModel( templateName, AsciiString( state ? state : "" ), skin, house );

	// what the 2D layer is holding goes down first, under the model
	flush2D();

	if( !model->parts.empty() )
	{
		const float W = (float)getWidth();
		const float H = (float)getHeight();
		const ModelPreviewFrame::ViewPlane plane = ModelPreviewFrame::forPanel( W, H, (float)x, (float)y, (float)w, (float)h, PREVIEW_TAN_HALF );

		// the plate: an octagon round the model's body, a little wider, never past what the body sweeps
		// (a barrel past the edge reads better than a hull on a plate twice its size); none for a still
		const float plateRadius = still ? 0.0f : WWMath::Min( model->body * 1.25f, model->sweep );
		const float plateThick = plateRadius * 0.10f;
		const float angle = (float)turns * 2.0f * WWMATH_PI;
		const float elevation = still ? PREVIEW_STILL_ELEVATION : PREVIEW_ELEVATION;
		const Vector3 toEye( cosf( PREVIEW_YAW ) * cosf( elevation ), sinf( PREVIEW_YAW ) * cosf( elevation ), sinf( elevation ) );

		// What the frame holds.  A still: the body's box corners at this turn, tight.  Turning: the
		// cylinder the body sweeps and the plate under it, the same at every turn so the model never
		// leaves the rectangle and the frame never breathes.  Rotors are hidden (below), so the body
		// alone sets the size.
		std::vector<Vector3> points;
		const float c = cosf( angle ), s = sinf( angle );
		if( still )
		{
			for( size_t i = 0; i < model->corners.size(); ++i )
			{
				const Vector3 &p = model->corners[ i ];
				points.push_back( Vector3( c * p.X - s * p.Y, s * p.X + c * p.Y, p.Z ) );
			}
		}
		else
		{
			for( Int k = 0; k < 16; ++k )
			{
				const float a = (float)k * WWMATH_PI / 8.0f;
				points.push_back( Vector3( model->sweep * cosf( a ), model->sweep * sinf( a ), model->highZ ) );
				points.push_back( Vector3( model->sweep * cosf( a ), model->sweep * sinf( a ), WWMath::Min( model->lowZ, -plateThick ) ) );
			}
		}

		// across the view (right, up) and toward the eye, then the tightest eye for this rectangle
		Vector3 right( -toEye.Y, toEye.X, 0.0f );
		right.Normalize();
		const Vector3 up( toEye.Y * right.Z - toEye.Z * right.Y, toEye.Z * right.X - toEye.X * right.Z, toEye.X * right.Y - toEye.Y * right.X );
		std::vector<float> across( points.size() ), upward( points.size() ), depth( points.size() );
		float nearest = 0.0f, farthest = 0.0f;
		for( size_t i = 0; i < points.size(); ++i )
		{
			across[ i ] = Vector3::Dot_Product( points[ i ], right );
			upward[ i ] = Vector3::Dot_Product( points[ i ], up );
			depth[ i ] = Vector3::Dot_Product( points[ i ], toEye );
			nearest = i == 0 ? depth[ i ] : WWMath::Max( nearest, depth[ i ] );
			farthest = i == 0 ? depth[ i ] : WWMath::Min( farthest, depth[ i ] );
		}
		const float narrow = (float)WWMath::Min( w, h );
		const ModelPreviewFrame::Fit fit = ModelPreviewFrame::fitPoints( &across[0], &upward[0], &depth[0], (int)points.size(), (int)points.size(),
			PREVIEW_TAN_HALF * (float)w / narrow, PREVIEW_TAN_HALF * (float)h / narrow, PREVIEW_HELD_SHARE, PREVIEW_HELD_SHARE );
		const Vector3 target = fit.centerX * right + fit.centerY * up;
		const float distance = WWMath::Max( fit.distance, nearest + 1.0f );
		const Vector3 eye = target + distance * toEye;

		Matrix3D cameraTransform;
		cameraTransform.Look_At( eye, target, 0.0f );
		s_camera->Set_Transform( cameraTransform );
		s_camera->Set_View_Plane( Vector2( plane.minX, plane.minY ), Vector2( plane.maxX, plane.maxY ) );
		s_camera->Set_Clip_Planes( WWMath::Max( distance - nearest - 2.0f, 0.5f ), distance - farthest + 2.0f );
		Matrix3D modelTransform( true );
		modelTransform.Rotate_Z( angle );
		for( size_t i = 0; i < model->parts.size(); ++i )
			model->parts[ i ]->Set_Transform( modelTransform );

		// Until the model has drawn whole once, no plate and no dim: on Direct3D 11 a new program is
		// compiled off the frame and its draws are left out meanwhile, and a plate standing empty for
		// those frames looks broken.  The model pops in, the plate with it on the next frame.
		const float shade = dim ? PREVIEW_DIM : 1.0f;
		if( model->drawn && !still )
		{
			// the plate, through the camera; the 2D renderer's triangles are drawn in the order added, so
			// the sides first and the top over them hides the far ones from this height
			const UnsignedInt steel = scaleColor( 0xFF3B4148, shade );
			const UnsignedInt line = scaleColor( house != 0 ? ( (UnsignedInt)house | 0xFF000000 ) : 0xFF8A929C, shade );
			Vector2 top[8], bottom[8], inner[8];
			for( Int i = 0; i < 8; ++i )
			{
				const float a = angle + ( (float)i + 0.5f ) * WWMATH_PI / 4.0f;
				Vector3 ndc;
				s_camera->Project( ndc, Vector3( plateRadius * cosf( a ), plateRadius * sinf( a ), 0.0f ) );
				ModelPreviewFrame::ndcToPixel( ndc.X, ndc.Y, W, H, &top[i].X, &top[i].Y );
				s_camera->Project( ndc, Vector3( plateRadius * cosf( a ), plateRadius * sinf( a ), -plateThick ) );
				ModelPreviewFrame::ndcToPixel( ndc.X, ndc.Y, W, H, &bottom[i].X, &bottom[i].Y );
				s_camera->Project( ndc, Vector3( 0.84f * plateRadius * cosf( a ), 0.84f * plateRadius * sinf( a ), 0.0f ) );
				ModelPreviewFrame::ndcToPixel( ndc.X, ndc.Y, W, H, &inner[i].X, &inner[i].Y );
			}
			Vector3 ndc;
			Vector2 middle;
			s_camera->Project( ndc, Vector3( 0.0f, 0.0f, 0.0f ) );
			ModelPreviewFrame::ndcToPixel( ndc.X, ndc.Y, W, H, &middle.X, &middle.Y );

			const Vector2 noUV( 0.0f, 0.0f );
			if( setup2D( NULL, FALSE ) )
				m_2DRender->Enable_Texturing( FALSE );
			for( Int i = 0; i < 8; ++i )
			{
				// a side lit by how far it faces the eye's way round
				const float a = angle + ( (float)i + 1.0f ) * WWMATH_PI / 4.0f;
				const float facing = cosf( a - PREVIEW_YAW );
				const UnsignedInt side = scaleColor( steel, 0.55f + 0.35f * ( facing > 0.0f ? facing : 0.0f ) );
				const Int j = ( i + 1 ) % 8;
				m_2DRender->Add_Tri( top[i], top[j], bottom[j], noUV, noUV, noUV, side );
				m_2DRender->Add_Tri( top[i], bottom[j], bottom[i], noUV, noUV, noUV, side );
			}
			for( Int i = 0; i < 8; ++i )
				m_2DRender->Add_Tri( middle, top[i], top[( i + 1 ) % 8], noUV, noUV, noUV, steel );
			for( Int i = 0; i < 8; ++i )
			{
				m_2DRender->Add_Line( top[i], top[( i + 1 ) % 8], 1.0f, scaleColor( 0xFF6C747E, shade ) );
				m_2DRender->Add_Line( inner[i], inner[( i + 1 ) % 8], 2.0f, line );
			}
			finish2D();
			flush2D();
		}

		// on Direct3D 11 the world's shadow receiving stays on after it, and this perspective draw
		// would sample the shell map's sun map
		Direct3D11_Clear_Shadow_Parameters();

		// a look the account lacks: the same model under a fraction of the light, so the model goes
		// dark and nothing round it does
		setPreviewLight( shade );
		// the rotors stay out: their discs reach half again past a Chinook's hull, framing them shrank
		// the body to two thirds, and there is no scissor to clip their tips at the rectangle
		// ponytail: hidden rather than clipped; a viewport or scissor seam in both backends would let them turn
		for( size_t i = 0; i < model->rotors.size(); ++i )
			model->rotors[ i ]->Set_Hidden( true );
		const unsigned long long waitedBefore = drawsWaited();
		for( size_t i = 0; i < model->parts.size(); ++i )
			s_scene->Add_Render_Object( model->parts[ i ] );
		WW3D::Render( s_scene, s_camera, false, true );
		for( size_t i = 0; i < model->parts.size(); ++i )
			s_scene->Remove_Render_Object( model->parts[ i ] );
		if( drawsWaited() == waitedBefore )
			model->drawn = TRUE;
	}

}  // end drawModelPreview

// W3DDisplay::freeModelPreviews ==============================================
/** the preview's models, lights, camera and scene, for a screen that closes and for shutdown; and the
	* skinned, recoloured prototypes and sheets the models made, which nothing else holds, so nothing of
	* the previews stays behind for a match that follows */
//=============================================================================
void W3DDisplay::freeModelPreviews( void )
{
	const Bool hadModels = !s_models.empty();
	for( size_t i = 0; i < s_models.size(); ++i )
		releaseModel( s_models[i] );
	s_models.clear();
	if( s_scene )
		s_scene->Remove_All_Render_Objects();
	for( Int i = 0; i < PREVIEW_LIGHT_COUNT; ++i )
		REF_PTR_RELEASE( s_lights[i] );
	REF_PTR_RELEASE( s_camera );
	REF_PTR_RELEASE( s_scene );

	if( hadModels && m_assetManager )
		m_assetManager->Release_Unused_Assets();

}  // end freeModelPreviews

// The versus load screen's hillside ===========================================
/* LSScene (Data/Art/W3D, one static HLOD, Z up, the hero's spot at the origin, the camera at -Y) and a
	 team's signature vehicles stood on it by LoadScreenLayout.h's rows, each made as the preview makes its
	 model (makeModel: the template's draw modules in their default state, the house colour, what the
	 module hides hidden).  A unit sits on the ground sub-object LSGROUND, tipped to it, as
	 render_natural.py stands them.  One camera a team, fitted once by LoadShowcase_fit, drifting on the
	 wall clock.  Rendered as the preview is, over whatever 2D went down before it, with the depth cleared;
	 the view plane is the board's frustum widened to the whole screen, so the 2D board over it lines up
	 at any shape of screen.  No GameLogic. */
namespace {

const char *const SHOWCASE_SCENE = "LSScene";
// the light, haze and lens of the approved renders, in the game's terms (the scene's SCENE-SPEC.md, 2026-12-14):
// on flat ground ambient plus sun times N.L is the renders' light to the power 1/2.2
const float SHOWCASE_AMBIENT[3] = { 0.513f, 0.540f, 0.589f };
const PreviewLight SHOWCASE_LIGHTS[] =
{
	{ { 0.803f, 0.652f, 0.468f },	{ 0.5919f, 0.6673f, -0.4520f } },	// the sun from the camera's front left, 26.9 degrees up
};
const Int SHOWCASE_LIGHT_COUNT = sizeof(SHOWCASE_LIGHTS) / sizeof(SHOWCASE_LIGHTS[0]);
const float SHOWCASE_HAZE[3] = { 247.0f / 255.0f, 230.0f / 255.0f, 208.0f / 255.0f };
// the renders mixed toward the haze in linear light, 0 at 450 to 0.92 at 4500; the fog mixes the
// colour as it stands, so the same amounts left a dark crown at 3000 units nearly as dark as at 500.
// This ramp is the one that, on a mid-dark tree, gives the renders' picture (0.28 at 1000, 0.68 at 2500)
const float SHOWCASE_HAZE_NEAR = 0.0f;
const float SHOWCASE_HAZE_FAR = 3900.0f;
const float SHOWCASE_NEAR = 5.0f;
const float SHOWCASE_FAR = 6500.0f;					// the horizon is about 5400 from the camera
const float SHOWCASE_SINK = 0.4f;						// treads pressed into the ground a little
// a mesh's index buffer counts in 16 bits (IndexBufferClass), so a mesh past this many triangles
// overruns it while it registers and breaks the heap
const Int SHOWCASE_MESH_MOST_TRIANGLES = 65535 / 3;

struct ShowcasePlaced
{
	PreviewModel model;
	Int row;
	Vector3 feet;							// the middle of its front edge on the ground
	Vector3 corners[8];				// its visible box in the world
};

struct ShowcaseStage
{
	Int stage;
	Int deepest;							// the back row in use, which decides the foliage shown
	Bool drawn;								// has drawn whole once, no draw left out for a program compiling
	Vector3 shadowLo, shadowHi;				// the world box the sun's map covers, round the units
	std::vector<ShowcasePlaced> units;
	LoadShowcaseCamera camera;
};

/// a scene mesh that shows for some stages only, by the scene's name prefixes: L2_ and L3_ (foliage that
/// would stand in front of row 2 or 3) hide once that row is in use, F1_ to F4_ (scrub filling an empty
/// row) show only while that row is empty
struct ShowcasePart
{
	RenderObjClass *part;
	Int hideFrom;							// hidden when the deepest row in use is this or more
};

// the sun's map reaches this far round the team's units, for the props beside them, and this high over
// them, for the trees
const float SHOWCASE_SHADOW_REACH = 160.0f;
const float SHOWCASE_SHADOW_HEADROOM = 250.0f;
const float SHOWCASE_SHADOW_FOOTROOM = 40.0f;

/** The hillside's scene, which on Direct3D 11 draws as a match does wherever an option means anything
	* without a map: the sun's map first (the Shadows check box and Shadow Quality), Sky And Ground Light,
	* and the Ambient Occlusion option over the opaque draws.  Elsewhere it is the plain scene. */
class ShowcaseSceneClass : public SimpleSceneClass
{
public:
	std::vector<RenderObjClass *> casters;	///< this stage's units and the scene, for this draw only
	RenderObjClass *land;									///< LSGROUND, which takes the shadows and casts none
	Vector3 shadowLo, shadowHi;						///< the world box the sun's map covers
	ShowcaseSceneClass( void ) : land( NULL ) {}
	virtual void Customized_Render( RenderInfoClass &rinfo );
};

void ShowcaseSceneClass::Customized_Render( RenderInfoClass &rinfo )
{
	if( !Direct3D11_Is_Active() )
	{
		SimpleSceneClass::Customized_Render( rinfo );
		return;
	}
	const Bool classic = TheGlobalData->m_classicGraphics;

	// the camera handed to the backend as the shadow pass hands the match's, which the occlusion reads
	Matrix4x4 view;
	DX8Wrapper::Get_Transform( D3DTS_VIEW, view );
	const Matrix4x4 deviceView = view.Transpose();
	Direct3D11_Set_Scene_View( (const float *)&deviceView );

	// Classic graphics has no sun's map (m_shadowMap), and the Shadows box unticked draws none in a match
	if( TheGlobalData->m_shadowMap && TheGlobalData->m_useShadowVolumes && !casters.empty() )
	{
		const Vector3 toSun( -SHOWCASE_LIGHTS[0].direction[0], -SHOWCASE_LIGHTS[0].direction[1],
			-SHOWCASE_LIGHTS[0].direction[2] );
		if( land )
			land->Set_Hidden( true );
		W3DVolumetricShadowManager::renderSceneShadowMap( rinfo.Camera, toSun, shadowLo, shadowHi, &casters[0],
			(Int)casters.size() );
		if( land )
			land->Set_Hidden( false );
	}

	// the match's last lights are not this scene's
	const float noGain[3] = { 0.0f, 0.0f, 0.0f };
	RenderLighting::SetHeadlights( NULL, 0, noGain );
	RenderLighting::SetBlastLights( NULL, 0 );
	RenderLighting::SetHemiAmbient( TheGlobalData->m_hemiAmbient && !classic );

	SimpleSceneClass::Customized_Render( rinfo );

	// the opaque draws down, then the occlusion over them and under whatever blends, as RTS3DScene::Flush;
	// no map's shroud fades it
	TheDX8MeshRenderer.Flush();
	const float wholeRect[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	Direct3D11_Set_Haze_Shroud( NULL, wholeRect );
	RenderPost::OpaqueScene( TheGlobalData->m_ambientOcclusion && !classic );
}

ShowcaseSceneClass *s_showScene = NULL;
CameraClass *s_showCamera = NULL;
LightClass *s_showLights[SHOWCASE_LIGHT_COUNT] = { NULL };
RenderObjClass *s_showGround = NULL;
std::vector<Vector3> s_groundVertices;	// LSGROUND in the world, three a triangle
std::vector<ShowcasePart> s_showParts;
std::vector<ShowcaseStage> s_stages;

/// the highest LSGROUND triangle over x, y; otherwise when there is none there
float showcaseGround(float x, float y, float otherwise)
{
	float best = -1e9f;
	for (size_t i = 0; i + 2 < s_groundVertices.size(); i += 3)
	{
		const Vector3 &a = s_groundVertices[i], &b = s_groundVertices[i + 1], &c = s_groundVertices[i + 2];
		const float det = (b.Y - c.Y) * (a.X - c.X) + (c.X - b.X) * (a.Y - c.Y);
		if (fabsf(det) < 1e-6f)
			continue;
		const float l1 = ((b.Y - c.Y) * (x - c.X) + (c.X - b.X) * (y - c.Y)) / det;
		const float l2 = ((c.Y - a.Y) * (x - c.X) + (a.X - c.X) * (y - c.Y)) / det;
		const float l3 = 1.0f - l1 - l2;
		if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f)
			continue;
		best = WWMath::Max(best, l1 * a.Z + l2 * b.Z + l3 * c.Z);
	}
	return best > -1e8f ? best : otherwise;
}

Bool nameHas(const char *name, const char *upperWord)
{
	char upper[256];
	size_t i = 0;
	for (; name[i] && i + 1 < sizeof(upper); ++i)
		upper[i] = (char)toupper((unsigned char)name[i]);
	upper[i] = 0;
	return strstr(upper, upperWord) != NULL;
}

/// a team's units made, stood on the hill and the camera fitted to them, once a stage
ShowcaseStage &stageFor(Int stage, const std::vector<Display::ShowcaseUnit> &units)
{
	for (size_t i = 0; i < s_stages.size(); ++i)
		if (s_stages[i].stage == stage)
			return s_stages[i];

	ShowcaseStage s;
	s.stage = stage;
	s.drawn = FALSE;
	const Int count = WWMath::Min((Int)units.size(), LOAD_SHOWCASE_MOST);
	std::vector<LoadShowcaseFootprint> prints;
	for (Int i = 0; i < count; ++i)
	{
		ShowcasePlaced placed;
		placed.model = makeModel(units[i].templateName, AsciiString::TheEmptyString, 0, units[i].house);
		placed.row = 0;
		LoadShowcaseFootprint f = { -10.0f, 10.0f, -6.0f, 6.0f };
		if (!placed.model.corners.empty())
		{
			const std::vector<Vector3> &c = placed.model.corners;
			f.alongLo = f.alongHi = c[0].X;
			f.acrossLo = f.acrossHi = c[0].Y;
			for (size_t k = 1; k < c.size(); ++k)
			{
				f.alongLo = WWMath::Min(f.alongLo, c[k].X);
				f.alongHi = WWMath::Max(f.alongHi, c[k].X);
				f.acrossLo = WWMath::Min(f.acrossLo, c[k].Y);
				f.acrossHi = WWMath::Max(f.acrossHi, c[k].Y);
			}
		}
		prints.push_back(f);
		s.units.push_back(placed);
	}
	const std::vector<LoadShowcaseSpot> spots = LoadShowcase_place(prints);

	std::vector<Real> points;
	Int deepest = 0;
	for (Int i = 0; i < count; ++i)
	{
		ShowcasePlaced &u = s.units[i];
		const LoadShowcaseSpot &spot = spots[i];
		const LoadShowcaseFootprint &f = prints[i];
		u.row = spot.row;
		deepest = WWMath::Max(deepest, spot.row);
		// on the ground itself, tipped to the slope under the hull
		const float hl = 0.5f * (f.alongHi - f.alongLo), hw = 0.5f * (f.acrossHi - f.acrossLo);
		const float c = cosf(spot.yaw), sn = sinf(spot.yaw);
		const float front = showcaseGround(spot.x + hl * c, spot.y + hl * sn, spot.z);
		const float back = showcaseGround(spot.x - hl * c, spot.y - hl * sn, spot.z);
		const float left = showcaseGround(spot.x - hw * sn, spot.y + hw * c, spot.z);
		const float right = showcaseGround(spot.x + hw * sn, spot.y - hw * c, spot.z);
		const float z = 0.25f * (front + back + left + right) - (s_groundVertices.empty() ? 0.0f : SHOWCASE_SINK);
		Matrix3D tm(true);
		tm.Set_Translation(Vector3(spot.x, spot.y, z));
		tm.Rotate_Z(spot.yaw);
		tm.Rotate_Y(-atan2f(front - back, 2.0f * hl));
		tm.Rotate_X(atan2f(left - right, 2.0f * hw));
		for (size_t p = 0; p < u.model.parts.size(); ++p)
			u.model.parts[p]->Set_Transform(tm);
		const float lowZ = u.model.corners.empty() ? 0.0f : u.model.lowZ;
		const float highZ = u.model.corners.empty() ? 10.0f : u.model.highZ;
		for (Int k = 0; k < 8; ++k)
		{
			Matrix3D::Transform_Vector(tm, Vector3((k & 1) ? f.alongHi : f.alongLo, (k & 2) ? f.acrossHi : f.acrossLo, (k & 4) ? highZ : lowZ), &u.corners[k]);
			points.push_back(u.corners[k].X);
			points.push_back(u.corners[k].Y);
			points.push_back(u.corners[k].Z);
		}
		// four fifths out from the box's middle: a gun barrel's tip is not the hull's front
		Matrix3D::Transform_Vector(tm, Vector3(0.5f * (f.alongLo + f.alongHi) + 0.8f * hl, 0.5f * (f.acrossLo + f.acrossHi), lowZ), &u.feet);
		points.push_back(u.feet.X);
		points.push_back(u.feet.Y);
		points.push_back(u.feet.Z);
		// a head as tall as the tallest unit, so a team frames the same whatever it drives
		points.push_back(spot.x);
		points.push_back(spot.y);
		points.push_back(z + LOAD_SHOWCASE_HEAD);
	}
	s.camera = LoadShowcase_fit(points, LOAD_SHOWCASE_PITCH[deepest]);
	s.deepest = deepest;
	s.shadowLo.Set(1e9f, 1e9f, 1e9f);
	s.shadowHi.Set(-1e9f, -1e9f, -1e9f);
	for (size_t p = 0; p + 2 < points.size(); p += 3)
	{
		s.shadowLo.Update_Min(Vector3(points[p], points[p + 1], points[p + 2]));
		s.shadowHi.Update_Max(Vector3(points[p], points[p + 1], points[p + 2]));
	}
	s.shadowLo -= Vector3(SHOWCASE_SHADOW_REACH, SHOWCASE_SHADOW_REACH, SHOWCASE_SHADOW_FOOTROOM);
	s.shadowHi += Vector3(SHOWCASE_SHADOW_REACH, SHOWCASE_SHADOW_REACH, SHOWCASE_SHADOW_HEADROOM);
	Int turrets = 0;
	for (size_t i = 0; i < s.units.size(); ++i)
		turrets += (Int)s.units[i].model.turrets.size();
	DEBUG_LOG(("SHOWCASE stage %d: %d units, %d turrets, deepest row %d, pitch %.0f, eye (%.0f, %.0f, %.0f)\n", stage, count,
		turrets, deepest, LOAD_SHOWCASE_PITCH[deepest], s.camera.eye[0], s.camera.eye[1], s.camera.eye[2]));
	s_stages.push_back(s);
	return s_stages.back();
}

}	// namespace

// W3DDisplay::openShowcase ====================================================
/** LSScene and its ground; FALSE when the art is not there, and the load screen keeps its board */
//=============================================================================
Bool W3DDisplay::openShowcase( void )
{
	if( s_showScene )
		return TRUE;
	if( m_assetManager == NULL )
		return FALSE;
	// the game loads every mesh with fog off (meshmdlio.cpp's post_process_fog runs only on request), and
	// without it the haze never reached the scene: the crest's trees stood full dark against the pale sky
	const Bool fogWas = m_assetManager->Get_Activate_Fog_On_Load();
	m_assetManager->Set_Activate_Fog_On_Load( true );
	s_showGround = m_assetManager->Create_Render_Obj( SHOWCASE_SCENE );
	m_assetManager->Set_Activate_Fog_On_Load( fogWas );
	if( s_showGround == NULL )
	{
		DEBUG_LOG(("SHOWCASE: no %s, the load screen keeps its board\n", SHOWCASE_SCENE));
		return FALSE;
	}
	if( s_showGround->Class_ID() == RenderObjClass::CLASSID_HLOD )
		((HLodClass *)s_showGround)->Set_LOD_Level( ((HLodClass *)s_showGround)->Get_LOD_Count() - 1 );
	s_showGround->Set_Ignore_LOD_Cost( true );
	s_showGround->Set_Force_Visible( true );
	s_showGround->Set_Transform( Matrix3D( true ) );
	s_showGround->Update_Sub_Object_Transforms();

	// the ground's triangles in the world, for where each unit stands; the meshes some stages hide
	s_groundVertices.clear();
	s_showParts.clear();
	Bool tooLarge = FALSE;
	RenderObjClass *land = NULL;
	for( Int i = 0; i < s_showGround->Get_Num_Sub_Objects(); ++i )
	{
		RenderObjClass *part = s_showGround->Get_Sub_Object( i );
		const char *dot = strchr( part->Get_Name(), '.' );
		const char *leaf = dot ? dot + 1 : part->Get_Name();
		if( ( leaf[0] == 'L' || leaf[0] == 'F' ) && leaf[1] >= '1' && leaf[1] <= '4' && leaf[2] == '_' )
		{
			ShowcasePart shown = { part, leaf[1] - '0' };
			part->Add_Ref();
			s_showParts.push_back( shown );
		}
		if( part->Class_ID() == RenderObjClass::CLASSID_MESH )
		{
			MeshModelClass *model = ((MeshClass *)part)->Get_Model();
			if( model && model->Get_Polygon_Count() * model->Get_Pass_Count() > SHOWCASE_MESH_MOST_TRIANGLES )
			{
				DEBUG_LOG(("SHOWCASE: %s has %d triangles, past the %d a mesh may hold\n", part->Get_Name(),
					model->Get_Polygon_Count(), SHOWCASE_MESH_MOST_TRIANGLES));
				tooLarge = TRUE;
			}
			if( model && nameHas( part->Get_Name(), "LSGROUND" ) )
			{
				if( land == NULL )
				{
					land = part;
					land->Add_Ref();
				}
				const Matrix3D &tm = part->Get_Transform();
				Vector3 *vertices = model->Get_Vertex_Array();
				const TriIndex *triangles = model->Get_Polygon_Array();
				for( Int t = 0; t < model->Get_Polygon_Count(); ++t )
					for( Int k = 0; k < 3; ++k )
					{
						Vector3 world;
						Matrix3D::Transform_Vector( tm, vertices[ triangles[t][k] ], &world );
						s_groundVertices.push_back( world );
					}
			}
			REF_PTR_RELEASE( model );
		}
		part->Release_Ref();
	}
	// drawn, such a mesh would break the heap; the board stays instead
	if( tooLarge )
	{
		REF_PTR_RELEASE( land );
		closeShowcase();
		return FALSE;
	}

	s_showScene = NEW_REF( ShowcaseSceneClass, () );
	s_showScene->land = land;
	s_showCamera = NEW_REF( CameraClass, () );
	s_showScene->Set_Ambient_Light( Vector3( SHOWCASE_AMBIENT[0], SHOWCASE_AMBIENT[1], SHOWCASE_AMBIENT[2] ) );
	for( Int i = 0; i < SHOWCASE_LIGHT_COUNT; ++i )
	{
		const PreviewLight &l = SHOWCASE_LIGHTS[i];
		s_showLights[i] = NEW_REF( LightClass, ( LightClass::DIRECTIONAL ) );
		s_showLights[i]->Set_Ambient( Vector3( 0, 0, 0 ) );
		s_showLights[i]->Set_Diffuse( Vector3( l.diffuse[0], l.diffuse[1], l.diffuse[2] ) );
		s_showLights[i]->Set_Specular( Vector3( 0, 0, 0 ) );
		Vector3 direction( l.direction[0], l.direction[1], l.direction[2] );
		direction.Normalize();
		Matrix3D mtx;
		mtx.Set( Vector3( 1, 0, 0 ), Vector3( 0, 1, 0 ), direction, Vector3( 0, 0, 0 ) );
		s_showLights[i]->Set_Transform( mtx );
		s_showScene->Add_Render_Object( s_showLights[i] );
	}
	s_showScene->Set_Fog_Enable( true );
	s_showScene->Set_Fog_Color( Vector3( SHOWCASE_HAZE[0], SHOWCASE_HAZE[1], SHOWCASE_HAZE[2] ) );
	s_showScene->Set_Fog_Range( SHOWCASE_HAZE_NEAR, SHOWCASE_HAZE_FAR );
	s_showScene->Add_Render_Object( s_showGround );
	DEBUG_LOG(("SHOWCASE: %s open, %d ground triangles\n", SHOWCASE_SCENE, (Int)s_groundVertices.size() / 3));
	return TRUE;
}

// W3DDisplay::drawShowcase ====================================================
//=============================================================================
void W3DDisplay::drawShowcase( Int stage, std::vector< ShowcaseUnit > &units, const IRegion2D &board, Real seconds )
{
	for( size_t i = 0; i < units.size(); ++i )
		units[i].shown = FALSE;
	// the load screen is never drawn into a recording (those are the match's overlays)
	if( isRecording() || s_showScene == NULL || units.empty() || board.hi.x <= board.lo.x )
		return;

	ShowcaseStage &s = stageFor( stage, units );
	for( size_t i = 0; i < s_showParts.size(); ++i )
		s_showParts[i].part->Set_Hidden( s.deepest >= s_showParts[i].hideFrom );
	flush2D();

	// the handheld drift: the eye sways, the aim turns a fraction of a degree
	const LoadShowcaseDrift drift = LoadShowcase_drift( seconds );
	const Vector3 eye( s.camera.eye[0] + drift.x, s.camera.eye[1] + drift.y, s.camera.eye[2] + drift.z );
	const float pitch = s.camera.pitch + drift.pitch;
	const Vector3 forward( sinf( drift.yaw ) * cosf( pitch ), cosf( drift.yaw ) * cosf( pitch ), -sinf( pitch ) );
	Matrix3D look;
	look.Look_At( eye, eye + 100.0f * forward, 0.0f );
	s_showCamera->Set_Transform( look );

	// the board's frustum, its window shifted for the horizon, widened by the same span a pixel to the screen
	const float W = (float)getWidth();
	const float H = (float)getHeight();
	const float pixel = 2.0f * s.camera.tanHalfX / (float)( board.hi.x - board.lo.x );
	s_showCamera->Set_View_Plane(
		Vector2( -s.camera.tanHalfX - board.lo.x * pixel, s.camera.centreY - s.camera.tanHalfY - ( H - board.hi.y ) * pixel ),
		Vector2( s.camera.tanHalfX + ( W - board.hi.x ) * pixel, s.camera.centreY + s.camera.tanHalfY + board.lo.y * pixel ) );
	s_showCamera->Set_Clip_Planes( SHOWCASE_NEAR, SHOWCASE_FAR );

	// the turrets look about for targets, each on its own seed
	for( size_t i = 0; i < s.units.size(); ++i )
	{
		const PreviewModel &model = s.units[i].model;
		for( size_t t = 0; t < model.turrets.size(); ++t )
		{
			const PreviewTurret &turret = model.turrets[t];
			const Int seed = ( stage * LOAD_SHOWCASE_MOST + (Int)i ) * MAX_TURRETS + (Int)t;
			Matrix3D aim( true );
			aim.Rotate_Z( turret.artAngle + LoadShowcase_turretScan( seconds, seed ) );
			model.parts[ turret.part ]->Capture_Bone( turret.bone );
			model.parts[ turret.part ]->Control_Bone( turret.bone, aim );
		}
	}

	// on Direct3D 11 the world's shadow receiving stays on after it (the preview's note)
	Direct3D11_Clear_Shadow_Parameters();
	s_showScene->casters.push_back( s_showGround );
	for( size_t i = 0; i < s.units.size(); ++i )
		for( size_t p = 0; p < s.units[i].model.parts.size(); ++p )
		{
			s_showScene->Add_Render_Object( s.units[i].model.parts[p] );
			s_showScene->casters.push_back( s.units[i].model.parts[p] );
		}
	s_showScene->shadowLo = s.shadowLo;
	s_showScene->shadowHi = s.shadowHi;
	const unsigned long long waitedBefore = drawsWaited();
	WW3D::Render( s_showScene, s_showCamera, false, true );
	for( size_t i = 0; i < s.units.size(); ++i )
		for( size_t p = 0; p < s.units[i].model.parts.size(); ++p )
			s_showScene->Remove_Render_Object( s.units[i].model.parts[p] );
	s_showScene->casters.clear();
	// the plates and the rest of the board take no shadow
	Direct3D11_Clear_Shadow_Parameters();
	SunShadow::Clear( DX8Wrapper::_Get_D3D_Device() );
	// the post chain over the sky and the hill, as the match runs it over the world before its interface
	// (W3DView::draw): the glow, the grade, the tone mapping and the resolve of the multisampled scene
	if( Direct3D11_Is_Active() )
	{
		W3DShaderManager::beginMainPostScene();
		// a blast's ring left by the match's last view is no part of this picture (W3DView::updateScreenDistortions)
#if defined(_WIN32)
		DX11Post_Set_Warps( NULL, 0 );
#endif
		RenderPost::FinishScene();
	}

	// on Direct3D 11 a new program compiles off the frame and its draws are left out meanwhile: until the
	// stage has drawn whole once nothing counts as shown, and the board covers the half picture
	if( !s.drawn && drawsWaited() != waitedBefore )
		return;
	s.drawn = TRUE;

	// where each one stood, for the plates
	for( size_t i = 0; i < s.units.size() && i < units.size(); ++i )
	{
		const ShowcasePlaced &u = s.units[i];
		ShowcaseUnit &out = units[i];
		out.row = u.row;
		Vector3 ndc;
		if( s_showCamera->Project( ndc, u.feet ) != CameraClass::INSIDE_FRUSTUM )
			continue;
		ModelPreviewFrame::ndcToPixel( ndc.X, ndc.Y, W, H, &out.feetX, &out.feetY );
		float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
		for( Int k = 0; k < 8; ++k )
		{
			float x, y;
			s_showCamera->Project( ndc, u.corners[k] );
			ModelPreviewFrame::ndcToPixel( ndc.X, ndc.Y, W, H, &x, &y );
			lo[0] = WWMath::Min( lo[0], x );
			lo[1] = WWMath::Min( lo[1], y );
			hi[0] = WWMath::Max( hi[0], x );
			hi[1] = WWMath::Max( hi[1], y );
		}
		out.box.lo.x = (Int)lo[0];
		out.box.lo.y = (Int)lo[1];
		out.box.hi.x = (Int)hi[0];
		out.box.hi.y = (Int)hi[1];
		out.shown = !u.model.parts.empty();
	}
}

// W3DDisplay::closeShowcase ===================================================
/** every unit, the scene, and LSScene's prototypes; a team's recoloured unit prototypes stay with the
	* asset manager, which the match itself may use, until the match's reset releases unused assets */
//=============================================================================
void W3DDisplay::closeShowcase( void )
{
	for( size_t i = 0; i < s_stages.size(); ++i )
		for( size_t u = 0; u < s_stages[i].units.size(); ++u )
			releaseModel( s_stages[i].units[u].model );
	s_stages.clear();
	s_groundVertices.clear();
	for( size_t i = 0; i < s_showParts.size(); ++i )
		REF_PTR_RELEASE( s_showParts[i].part );
	s_showParts.clear();
	if( s_showScene )
	{
		s_showScene->Remove_All_Render_Objects();
		s_showScene->casters.clear();
		REF_PTR_RELEASE( s_showScene->land );
	}
	for( Int i = 0; i < SHOWCASE_LIGHT_COUNT; ++i )
		REF_PTR_RELEASE( s_showLights[i] );
	REF_PTR_RELEASE( s_showCamera );
	REF_PTR_RELEASE( s_showScene );
	if( s_showGround == NULL )
		return;
	REF_PTR_RELEASE( s_showGround );

	// the scene's own prototypes (the HLOD and its meshes, all named LSScene...), nothing else's.  A load
	// that got as far as the map's asset purge (doSmartAssetPurgeAndPreload) finds none left: that purge
	// deleted all 83 while the instances held on, so nought here is no leak
	// ponytail: its LSGround textures stay cached until the match's reset releases unused assets
	if( m_assetManager == NULL )
		return;
	std::vector<StringClass> names;
	RenderObjIterator *it = m_assetManager->Create_Render_Obj_Iterator();
	for( it->First(); !it->Is_Done(); it->Next() )
	{
		if( nameHas( it->Current_Item_Name(), "LSSCENE" ) )
			names.push_back( StringClass( it->Current_Item_Name() ) );
	}
	m_assetManager->Release_Render_Obj_Iterator( it );
	for( size_t i = 0; i < names.size(); ++i )
		m_assetManager->Remove_Prototype( names[i] );
	DEBUG_LOG(("SHOWCASE: closed, %d prototypes let go (none left means the map's purge took them)\n", (Int)names.size()));
}
