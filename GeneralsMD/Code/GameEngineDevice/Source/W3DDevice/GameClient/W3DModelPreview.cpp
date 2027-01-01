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
// rectangle of a shell screen (the Customize page's cards); Display::drawShowcase, a team's units made the
// same way and stood on the versus load screen's hillside; and Display::openUnitStage, one unit made
// the same way and always travelling, in the world's place (both at the end of the file).
//
// The 3D cursor is the precedent (W3DMouse::draw): a scene of its own and a camera of its own,
// rendered after the interface with the depth cleared, which the interface does not use.  The
// rectangle is an off-centre view plane over the whole screen (ModelPreviewFrame.h), since the
// camera's viewport never reaches Direct3D 11.  There is no scissor, so the model is framed by its
// body's box corners at its one turn (ModelPreviewFrame::fitPoints).  Rotors are hidden: nothing could
// clip their tips, and framing them shrank a Chinook to two thirds.
//
// The model is what a Drawable of the template draws in its default state: every W3DModelDraw kind
// of draw module the Drawable would make (the same MinLODRequired filter), each made by the asset
// manager with the skin and the house colour as W3DModelDraw makes it, with what that module hides
// hidden: the state's Hide/ShowSubObject lines, its muzzle flashes and every headlight beam, and its
// state's first animation looping (a Chinook's rotors).
//
// No GameLogic: no Object, no Drawable, nothing from the logic frame or its random stream.  The
// asset manager and the module data's state lookup are the render's to call (the tick parks the
// render before it touches either).

#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/Module/W3DDependencyModelDraw.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/Module/W3DTankDraw.h"
#include "W3DDevice/GameClient/Module/W3DTankTruckDraw.h"
#include "W3DDevice/GameClient/Module/W3DTruckDraw.h"
#include "W3DDevice/GameClient/FireLights.h"
#include "W3DDevice/GameClient/ModelPreviewFrame.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DVolumetricShadow.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/ModuleFactory.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/LoadScreenLayout.h"
#include "GameClient/OnlineHome.h"
#include "GameClient/TankSkin.h"
#include "GameClient/UIStyle.h"
#include "GameClient/UnitStageLayout.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/OverlordContain.h"
#include "GameLogic/Module/RiderChangeContain.h"
#include "Lib/Clock.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/scene.h"
#include "WW3D2/camera.h"
#include "WW3D2/light.h"
#include "WW3D2/hlod.h"
#include "WW3D2/hanim.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/render2d.h"
#include "WW3D2/dynamesh.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/dx11runtime.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/ffshader.h"
#include "Platform/RenderLighting.h"
#include "Platform/RenderPost.h"
#include "Platform/SunShadow.h"
#if defined(_WIN32)
#include "dx11post.h"	// DX11Post_Set_Warps; the library is not built off Windows
#endif

#include <math.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <vector>

namespace {

const float PREVIEW_TAN_HALF = 0.36f;			// about 40 degrees across the rectangle's narrower side
const float PREVIEW_ELEVATION = 0.50f;		// from about 29 degrees, so the roof shows with the side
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

/// one of a template's draw modules, by its place in it
struct PreviewDraw
{
	const ThingTemplate *thing;
	Int module;
};

struct PreviewModel
{
	AsciiString templateName;
	AsciiString state;								// the model conditions it is shown in, a space between two; empty for its default
	Int skin;
	Color house;
	std::vector<RenderObjClass *> parts;	// one a draw module; empty when the template has no model
	std::vector<PreviewDraw> draws;		// each part's draw module,
	std::vector<Vector3> offsets;			// and where on the model it is: a Technical's gunner stands in its bed
	std::vector<Vector3> corners;			// the visible parts' box corners at the origin pose, rotor discs left out
	std::vector<RenderObjClass *> rotors;	// the rotors' own parts, held, hidden in a still
	float lowZ, highZ;								// how low and high the corners go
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
		// where no bone has a flash's name its mesh does, on the gun's own bone: the infantry's (doSingleBoneName)
		const char *dot = strchr(part->Get_Name(), '.');
		const AsciiString mesh(dot ? dot + 1 : part->Get_Name());
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const AsciiString &flash = state->m_weaponMuzzleFlashName[slot];
			if (flash.isNotEmpty() && mesh.startsWithNoCase(flash)
					&& strspn(mesh.str() + flash.getLength(), "0123456789") == (size_t)(mesh.getLength() - flash.getLength()))
				part->Set_Hidden(true);
		}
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

	// the state's first animation, looping: a soldier's stance, a Chinook's rotors.  One that runs back to its
	// start, as a Nuke Cannon's packing does, is seen once it is there
	if (!state->m_animations.empty())
	{
		HAnimClass *anim = W3DDisplay::m_assetManager->Get_HAnim(state->m_animations.front().getName().str());
		if (anim)
		{
			const Bool packed = state->m_mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS;
			robj->Set_Animation(anim, 0, packed ? RenderObjClass::ANIM_MODE_MANUAL : RenderObjClass::ANIM_MODE_LOOP);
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

void placeModel(const PreviewModel &model, const Matrix3D &tm)
{
	for (size_t p = 0; p < model.parts.size(); ++p)
	{
		Matrix3D placed = tm;
		placed.Translate(model.offsets[p]);
		model.parts[p]->Set_Transform(placed);
	}
}

/// what a factory hands over for a template: a Technical's own is only a name for its three chassis
const ThingTemplate *findBuilt(const AsciiString &templateName)
{
	const ThingTemplate *tmpl = TheThingFactory ? TheThingFactory->findTemplate(templateName, FALSE) : NULL;
	if (tmpl == NULL || tmpl->getBuildVariations().empty())
		return tmpl;
	return TheThingFactory->findTemplate(tmpl->getBuildVariations().front(), FALSE);
}

/// every draw module of the Drawables a new one comes with: its own, then those of the gun it is born carrying
/// (the Avenger's laser turret).  The man a Combat Bike is built with adds his condition to flags: without one the
/// bike's draw module shows a Worker who holds nothing, his tools standing in the air beside him
std::vector<PreviewDraw> drawsAsBuilt(const ThingTemplate &tmpl, ModelConditionFlags *flags)
{
	std::vector<const ThingTemplate *> things(1, &tmpl);
	const ModuleInfo &modules = tmpl.getBehaviorModuleInfo();
	for (Int m = 0; m < modules.getCount(); ++m)
	{
		if (modules.getNthName(m) == "RiderChangeContain")
		{
			const RiderChangeContainModuleData &seat = *static_cast<const RiderChangeContainModuleData *>(modules.getNthData(m));
			for (Int r = 0; r < MAX_RIDERS; ++r)
				if (seat.m_riders[r].m_templateName == seat.m_initialPayload.name)
					flags->set(seat.m_riders[r].m_modelConditionFlagType);
		}
		else if (modules.getNthName(m) == "OverlordContain")
		{
			const TemplateNameList &born = static_cast<const OverlordContainModuleData *>(modules.getNthData(m))->m_payloadTemplateNameData;
			for (size_t b = 0; b < born.size(); ++b)
				if (const ThingTemplate *gun = TheThingFactory->findTemplate(born[b], FALSE))
					things.push_back(gun);
		}
	}

	std::vector<PreviewDraw> draws;
	for (size_t t = 0; t < things.size(); ++t)
		for (Int i = 0; i < things[t]->getDrawModuleInfo().getCount(); ++i)
			draws.push_back({ things[t], i });
	return draws;
}

/// the bone of another module's model this one stands on, empty for none
AsciiString boneStoodOn(const W3DModelDrawModuleData *md)
{
	const W3DDependencyModelDrawModuleData *carried = dynamic_cast<const W3DDependencyModelDrawModuleData *>(md);
	return carried ? carried->m_attachToDrawableBoneInContainer : md->m_attachToDrawableBone;
}

/// the model conditions a state's name lists, a space between two
ModelConditionFlags conditionsOf(const AsciiString &stateName)
{
	ModelConditionFlags flags;
	AsciiString left = stateName, condition;
	while (left.nextToken(&condition))
		if (!flags.setBitByName(condition.str()))
			DEBUG_LOG(("MODELPREVIEW: no model condition '%s'\n", condition.str()));
	return flags;
}

PreviewModel makeModel(const AsciiString &templateName, const AsciiString &stateName, Int skin, Color house)
{
	PreviewModel m;
	m.templateName = templateName;
	m.state = stateName;
	m.skin = skin;
	m.house = house;
	m.lowZ = 0.0f;
	m.highZ = 1.0f;

	const ThingTemplate *tmpl = findBuilt(templateName);
	if (tmpl == NULL)
	{
		DEBUG_LOG(("MODELPREVIEW: no template '%s'\n", templateName.str()));
		return m;
	}

	ModelConditionFlags flags = conditionsOf(stateName);

	// every draw module a Drawable of it would make (Drawable's constructor), the W3DModelDraw kinds drawn
	std::vector<AABoxClass> shown;		// every visible part's own box
	std::vector<RenderObjClass *> shownParts;	// and the part, held; NULL for a model taken whole
	const std::vector<PreviewDraw> draws = drawsAsBuilt(*tmpl, &flags);
	for (size_t d = 0; d < draws.size(); ++d)
	{
		const ModuleData *mdd = draws[d].thing->getDrawModuleInfo().getNthData(draws[d].module);
		if (mdd == NULL)
			continue;
		if (TheGlobalData->m_useDrawModuleLOD && TheGameLODManager
				&& mdd->getMinimumRequiredGameLOD() > TheGameLODManager->getStaticLODLevel())
			continue;
		const W3DModelDrawModuleData *md = mdd->getAsW3DModelDrawModuleData();
		if (md == NULL)
			continue;
		const ModelConditionInfo *state = md->findBestInfo(flags);
		if (state == NULL || isNoModel(state->m_modelName))
			continue;
		RenderObjClass *robj = makePart(draws[d].thing, state, skin, house);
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
		Vector3 offset(0, 0, 0);
		for (size_t p = 0; p < m.parts.size(); ++p)		// on another module's bone, as W3DModelDraw::adjustTransformMtx puts it
		{
			const Int bone = m.parts[p]->Get_Bone_Index(boneStoodOn(md).str());
			if (bone > 0)
				offset = m.parts[p]->Get_Bone_Transform(bone).Get_Translation();
		}
		robj->Set_Transform(Matrix3D(offset));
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
		m.parts.push_back(robj);
		m.draws.push_back(draws[d]);
		m.offsets.push_back(offset);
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
	m.lowZ = bodyLo.Z;
	m.highZ = bodyHi.Z;

	DEBUG_LOG(("MODELPREVIEW: '%s' skin %d, %d parts, body box (%.1f,%.1f,%.1f) to (%.1f,%.1f,%.1f), %d discs\n",
		templateName.str(), skin, (Int)m.parts.size(),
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
void W3DDisplay::drawModelPreview( const AsciiString &templateName, Int skin, Color house, Int x, Int y, Int w, Int h, Real turns, Bool dim, const char *state )
{
	if( isRecording() ) { record( [=]() { drawModelPreview( templateName, skin, house, x, y, w, h, turns, dim, state ); } ); return; }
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

		const float angle = (float)turns * 2.0f * WWMATH_PI;
		const Vector3 toEye( cosf( PREVIEW_YAW ) * cosf( PREVIEW_ELEVATION ), sinf( PREVIEW_YAW ) * cosf( PREVIEW_ELEVATION ), sinf( PREVIEW_ELEVATION ) );

		// the frame holds the body's box corners at this turn, tight; rotors are hidden (below)
		std::vector<Vector3> points;
		const float c = cosf( angle ), s = sinf( angle );
		for( size_t i = 0; i < model->corners.size(); ++i )
		{
			const Vector3 &p = model->corners[ i ];
			points.push_back( Vector3( c * p.X - s * p.Y, s * p.X + c * p.Y, p.Z ) );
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
		placeModel( *model, modelTransform );

		// on Direct3D 11 the world's shadow receiving stays on after it, and this perspective draw
		// would sample the shell map's sun map
		Direct3D11_Clear_Shadow_Parameters();

		// a look the account lacks: the same model under a fraction of the light, so the model goes
		// dark and nothing round it does
		setPreviewLight( dim ? PREVIEW_DIM : 1.0f );
		// the rotors stay out: their discs reach half again past a Chinook's hull, framing them shrank
		// the body to two thirds, and there is no scissor to clip their tips at the rectangle
		// ponytail: hidden rather than clipped; a viewport or scissor seam in both backends would let them turn
		for( size_t i = 0; i < model->rotors.size(); ++i )
			model->rotors[ i ]->Set_Hidden( true );
		for( size_t i = 0; i < model->parts.size(); ++i )
			s_scene->Add_Render_Object( model->parts[ i ] );
		WW3D::Render( s_scene, s_camera, false, true );
		for( size_t i = 0; i < model->parts.size(); ++i )
			s_scene->Remove_Render_Object( model->parts[ i ] );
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
const char *const RIDGE_SHEET = "LSSkyRidges.tga";		// far land, its hills behind the crest and the unit stage's horizon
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
	size_t unit;							// which of its team's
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

/// one of RenderLighting::SetBlastLights': where, its reach, its colour, how far it is at its full, and its
/// share on what faces away
struct ShowcaseLamp
{
	float slot[12];
};

/** The hillside's scene, which on Direct3D 11 draws as a match does wherever an option means anything
	* without a map: the sun's map first (the Shadows check box and Shadow Quality), Sky And Ground Light,
	* and the Ambient Occlusion option over the opaque draws.  Elsewhere it is the plain scene. */
class ShowcaseSceneClass : public SimpleSceneClass
{
public:
	std::vector<RenderObjClass *> casters;	///< what throws the sun's shadows
	RenderObjClass *land;									///< a caster's ground, which takes the shadows and casts none
	Vector3 toSun;												///< toward the first light, whose shadows the map holds
	Vector3 shadowLo, shadowHi;						///< the world box the sun's map covers
	float shadowStrength;									///< the share of the light its shadows take, 0 for the match's own
	float shadowBias;											///< units a surface lies behind the map's before it is shaded, 0 for the match's own
	std::vector<ShowcaseLamp> lamps;			///< what is lit at night, on Direct3D 11
	Bool headlit;													///< and the unit's own headlight, with what it adds to each channel
	float headlight[8], headlightGain[3];
	Bool occludesEarly;										///< the chain's own occlusion under whatever blends too, not with the rest of the chain
	ShowcaseSceneClass( void ) : land( NULL ), toSun( 0, 0, 1 ), shadowStrength( 0.0f ), shadowBias( 0.0f ), headlit( FALSE ), occludesEarly( FALSE )
	{
		headlightGain[0] = headlightGain[1] = headlightGain[2] = 0.0f;
	}
	virtual void Customized_Render( RenderInfoClass &rinfo );
};

void ShowcaseSceneClass::Customized_Render( RenderInfoClass &rinfo )
{
	if( !Direct3D11_Is_Active() )
	{
		// the match's last lights are not this scene's
		const float noGain[3] = { 0.0f, 0.0f, 0.0f };
		RenderLighting::SetHeadlights( NULL, 0, noGain );
		RenderLighting::SetBlastLights( NULL, 0 );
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
		if( land )
			land->Set_Hidden( true );
		W3DVolumetricShadowManager::renderSceneShadowMap( rinfo.Camera, toSun, shadowLo, shadowHi, &casters[0],
			(Int)casters.size(), shadowStrength, shadowBias );
		if( land )
			land->Set_Hidden( false );
	}

	RenderLighting::SetHeadlights( headlight, headlit ? 1 : 0, headlightGain );
	RenderLighting::SetBlastLights( lamps.empty() ? NULL : lamps[0].slot, (unsigned)lamps.size() );
	RenderLighting::SetHemiAmbient( TheGlobalData->m_hemiAmbient && !classic );

	SimpleSceneClass::Customized_Render( rinfo );

	// the opaque draws down, then the occlusion over them and under whatever blends, as RTS3DScene::Flush;
	// no map's shroud fades it
	TheDX8MeshRenderer.Flush();
	const float wholeRect[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	Direct3D11_Set_Haze_Shroud( NULL, wholeRect );
	RenderPost::OpaqueScene( TheGlobalData->m_ambientOcclusion && !classic );
	if( occludesEarly )
		RenderPost::BeforeTransparent();
}

/// the wind in the hill's plants, by the match's own options for it (W3DScene.cpp's crowns)
class ShowcaseWindClass : public RenderHookClass
{
public:
	float seconds;
	ShowcaseWindClass( void ) : seconds( 0.0f ) {}
	virtual bool Pre_Render( RenderObjClass *, RenderInfoClass &rinfo )
	{
		if( TheGlobalData->m_leafLightingMotion && TheGlobalData->m_useTreeSway && !TheGlobalData->m_classicGraphics )
			rinfo.drawEffect = DRAW_EFFECT_TREE_LEAVES;
		rinfo.drawEffectParameters[0] = rinfo.drawEffectParameters[1] = rinfo.drawEffectParameters[2] = 0.0f;		// no height: each card by its picture (ffvertex.cpp)
		rinfo.drawEffectParameters[3] = seconds;
		return true;
	}
	virtual void Post_Render( RenderObjClass *, RenderInfoClass &rinfo ) { rinfo.drawEffect = DRAW_EFFECT_NONE; }
};

/// what a scene over the whole screen is made of: its art, its light and its haze
struct ShowcaseLook
{
	const char *art;							// an LSScene... model, whose prototypes go with the scene; NULL where the land is made up as it goes
	const float *ambient;
	const PreviewLight *lights;		// the first throws the shadows
	Int lightCount;
	const float *haze;
	float hazeNear, hazeFar;
};
const ShowcaseLook SHOWCASE_LOOK = { SHOWCASE_SCENE, SHOWCASE_AMBIENT, SHOWCASE_LIGHTS, SHOWCASE_LIGHT_COUNT,
	SHOWCASE_HAZE, SHOWCASE_HAZE_NEAR, SHOWCASE_HAZE_FAR };

struct ShowcaseSet
{
	ShowcaseSceneClass *scene;
	CameraClass *camera;
	std::vector<LightClass *> lights;
	RenderObjClass *ground;
	ShowcaseSet() : scene(NULL), camera(NULL), ground(NULL) {}
};

/// a light's colour and way; the way it travels
Vector3 aimLight(LightClass *light, const PreviewLight &l)
{
	light->Set_Diffuse(Vector3(l.diffuse[0], l.diffuse[1], l.diffuse[2]));
	Vector3 direction(l.direction[0], l.direction[1], l.direction[2]);
	direction.Normalize();
	Matrix3D mtx;
	mtx.Set(Vector3(1, 0, 0), Vector3(0, 1, 0), direction, Vector3(0, 0, 0));
	light->Set_Transform(mtx);
	return direction;
}

/// the scene, its camera, lights, haze and art; FALSE, with nothing made, when the art is not there
Bool openSet(ShowcaseSet &set, const ShowcaseLook &look)
{
	W3DAssetManager *assets = W3DDisplay::m_assetManager;
	if (assets == NULL)
		return FALSE;
	// the game loads every mesh with fog off (meshmdlio.cpp's post_process_fog runs only on request), and
	// without it the haze never reached the scene: the crest's trees stood full dark against the pale sky
	if (look.art)
	{
		const Bool fogWas = assets->Get_Activate_Fog_On_Load();
		assets->Set_Activate_Fog_On_Load(true);
		set.ground = assets->Create_Render_Obj(look.art);
		assets->Set_Activate_Fog_On_Load(fogWas);
		if (set.ground == NULL)
			return FALSE;
		if (set.ground->Class_ID() == RenderObjClass::CLASSID_HLOD)
			((HLodClass *)set.ground)->Set_LOD_Level(((HLodClass *)set.ground)->Get_LOD_Count() - 1);
		set.ground->Set_Ignore_LOD_Cost(true);
		set.ground->Set_Force_Visible(true);
		set.ground->Set_Transform(Matrix3D(true));
		set.ground->Update_Sub_Object_Transforms();
	}

	set.scene = NEW_REF(ShowcaseSceneClass, ());
	set.camera = NEW_REF(CameraClass, ());
	set.scene->Set_Ambient_Light(Vector3(look.ambient[0], look.ambient[1], look.ambient[2]));
	for (Int i = 0; i < look.lightCount; ++i)
	{
		LightClass *light = NEW_REF(LightClass, (LightClass::DIRECTIONAL));
		light->Set_Ambient(Vector3(0, 0, 0));
		light->Set_Specular(Vector3(0, 0, 0));
		const Vector3 direction = aimLight(light, look.lights[i]);
		if (i == 0)
			set.scene->toSun = -direction;
		set.scene->Add_Render_Object(light);
		set.lights.push_back(light);
	}
	set.scene->Set_Fog_Enable(true);
	set.scene->Set_Fog_Color(Vector3(look.haze[0], look.haze[1], look.haze[2]));
	set.scene->Set_Fog_Range(look.hazeNear, look.hazeFar);
	if (set.ground)
		set.scene->Add_Render_Object(set.ground);
	return TRUE;
}

/// the camera where the fit put it plus the drift, its view the board's frustum widened to the whole
/// screen by the same span a pixel, so the 2D board over the scene lines up at any shape of screen
void aimSet(ShowcaseSet &set, const LoadShowcaseCamera &fit, const LoadShowcaseDrift &drift, const IRegion2D &board, float W, float H)
{
	const Vector3 eye(fit.eye[0] + drift.x, fit.eye[1] + drift.y, fit.eye[2] + drift.z);
	const float pitch = fit.pitch + drift.pitch;
	const Vector3 forward(sinf(drift.yaw) * cosf(pitch), cosf(drift.yaw) * cosf(pitch), -sinf(pitch));
	Matrix3D look;
	look.Look_At(eye, eye + 100.0f * forward, 0.0f);
	set.camera->Set_Transform(look);
	const float pixel = 2.0f * fit.tanHalfX / (float)(board.hi.x - board.lo.x);
	set.camera->Set_View_Plane(
		Vector2(-fit.tanHalfX - board.lo.x * pixel, fit.centreY - fit.tanHalfY - (H - board.hi.y) * pixel),
		Vector2(fit.tanHalfX + (W - board.hi.x) * pixel, fit.centreY + fit.tanHalfY + board.lo.y * pixel));
	set.camera->Set_Clip_Planes(SHOWCASE_NEAR, SHOWCASE_FAR);
}

/// the scene drawn and the post chain run over it; FALSE while a draw was left out for a program compiling
Bool renderSet(ShowcaseSet &set)
{
	// on Direct3D 11 the world's shadow receiving stays on after it (the preview's note)
	Direct3D11_Clear_Shadow_Parameters();
	const unsigned long long waitedBefore = drawsWaited();
	WW3D::Render(set.scene, set.camera, false, true);
	// the plates and the rest of the board take no shadow
	Direct3D11_Clear_Shadow_Parameters();
	SunShadow::Clear(DX8Wrapper::_Get_D3D_Device());
	return drawsWaited() == waitedBefore;
}

/// the post chain over the sky and the scene, as the match runs it over the world before its interface
/// (W3DView::draw): the glow, the grade, the tone mapping and the resolve of the multisampled scene
void finishSet()
{
	// a blast's ring left by the match's last view is no part of this picture (W3DView::updateScreenDistortions)
#if defined(_WIN32)
	DX11Post_Set_Warps(NULL, 0);
#endif
	RenderPost::FinishScene();
}

/// a model's turrets look about for targets, each on its own seed: rest radians round from the front,
/// reach the share of the scan's swing it takes
void turnTurrets(const PreviewModel &model, Int seed, Real seconds, float rest, float reach)
{
	for (size_t t = 0; t < model.turrets.size(); ++t)
	{
		const PreviewTurret &turret = model.turrets[t];
		Matrix3D aim(true);
		aim.Rotate_Z(turret.artAngle + rest + reach * LoadShowcase_turretScan(seconds, seed + (Int)t));
		model.parts[turret.part]->Capture_Bone(turret.bone);
		model.parts[turret.part]->Control_Bone(turret.bone, aim);
	}
}

/// the bones the worn skin's model turns by itself, where they are at seconds
void turnSkinBones(const PreviewModel &model, Real seconds)
{
	for (size_t p = 0; p < model.parts.size(); ++p)
		W3DAssetManager::moveSkinBones(model.parts[p], model.skin, (UnsignedInt)(seconds * MSEC_PER_SECOND));
}

/// a model's looping animations where a match's pace has them at seconds: WW3D's own clock stands still while a map
/// loads.  Each seed is elsewhere in the loop, or two of a kind side by side would move as one
void runLoops(const PreviewModel &model, Int seed, Real seconds)
{
	const float SEEDS_APART = 0.618f;		// of a loop
	for (size_t p = 0; p < model.parts.size(); ++p)
	{
		if (model.parts[p]->Class_ID() != RenderObjClass::CLASSID_HLOD)
			continue;
		HLodClass *body = (HLodClass *)model.parts[p];
		float frame = 0.0f, multiplier = 1.0f;
		int frames = 0, mode = RenderObjClass::ANIM_MODE_MANUAL;
		HAnimClass *anim = body->Peek_Animation_And_Info(frame, frames, mode, multiplier);
		if (anim == NULL || mode != RenderObjClass::ANIM_MODE_LOOP || frames < 2)
			continue;		// a packed one stays packed
		const float loops = seconds * GAME_SPEED_PERCENT / 100.0f * anim->Get_Frame_Rate() / (frames - 1) + seed * SEEDS_APART;
		body->Set_Animation(anim, (loops - floorf(loops)) * (frames - 1), RenderObjClass::ANIM_MODE_LOOP);
	}
}

ShowcaseSet s_show;
std::vector<Vector3> s_groundVertices;	// LSGROUND in the world, three a triangle
std::vector<ShowcasePart> s_showParts;
std::vector<ShowcaseStage> s_stages;
TextureClass *s_farHills = NULL;				// LSSkyRidges, behind the crest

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

/// everything openSet made, and the scenes' own prototypes (the HLOD and its meshes, all named LSScene...),
/// nothing else's.  A load that got as far as the map's asset purge (doSmartAssetPurgeAndPreload) finds none
/// left: that purge deleted all 83 while the instances held on, so nought here is no leak
/// ponytail: the hill's LSGround textures stay cached until the match's reset releases unused assets
void closeSet(ShowcaseSet &set)
{
	if (set.scene)
	{
		set.scene->Remove_All_Render_Objects();
		set.scene->casters.clear();
		REF_PTR_RELEASE(set.scene->land);
	}
	for (size_t i = 0; i < set.lights.size(); ++i)
		REF_PTR_RELEASE(set.lights[i]);
	set.lights.clear();
	REF_PTR_RELEASE(set.camera);
	REF_PTR_RELEASE(set.scene);
	if (set.ground == NULL)
		return;
	REF_PTR_RELEASE(set.ground);

	W3DAssetManager *assets = W3DDisplay::m_assetManager;
	if (assets == NULL)
		return;
	std::vector<StringClass> names;
	RenderObjIterator *it = assets->Create_Render_Obj_Iterator();
	for (it->First(); !it->Is_Done(); it->Next())
	{
		if (nameHas(it->Current_Item_Name(), "LSSCENE"))
			names.push_back(StringClass(it->Current_Item_Name()));
	}
	assets->Release_Render_Obj_Iterator(it);
	for (size_t i = 0; i < names.size(); ++i)
		assets->Remove_Prototype(names[i]);
	DEBUG_LOG(("SHOWCASE: closed, %d prototypes let go (none left means the map's purge took them)\n", (Int)names.size()));
}

const SkinLoadout EVERY_SKIN = ~SkinLoadout();

/// the models the template stands in while nothing happens to it, one a draw module
std::vector<AsciiString> defaultModels(const AsciiString &templateName)
{
	const ThingTemplate *tmpl = findBuilt(templateName);
	std::vector<AsciiString> models;
	for (Int i = 0; tmpl && i < tmpl->getDrawModuleInfo().getCount(); ++i)
	{
		const ModuleData *data = tmpl->getDrawModuleInfo().getNthData(i);
		const W3DModelDrawModuleData *draw = data ? data->getAsW3DModelDrawModuleData() : NULL;
		const ModelConditionInfo *state = draw ? draw->findBestInfo(ModelConditionFlags()) : NULL;
		if (state)
			models.push_back(state->m_modelName);
	}
	return models;
}

/// the conditions it is built with: which man sits on a Combat Cycle
ModelConditionFlags conditionsAsBuilt(const AsciiString &templateName)
{
	ModelConditionFlags flags;
	if (const ThingTemplate *tmpl = findBuilt(templateName))
		drawsAsBuilt(*tmpl, &flags);
	return flags;
}

/// the skin a loadout puts in that slot of the template's default model, 0 for none
Int skinWorn(const AsciiString &templateName, const SkinLoadout &skins, TankSkinSlot slot = TANK_SKIN_LOOK)
{
	if (skins.none())
		return 0;
	const std::vector<AsciiString> models = defaultModels(templateName);
	Int skin = 0;
	for (size_t i = 0; skin == 0 && i < models.size(); ++i)
		skin = TankSkin_forModel(skins, models[i].str(), slot);
	return skin;
}

/// a player's unit in his seat's colour and his skin, or the one that stands in for it
PreviewModel makeShowcaseModel(const Display::ShowcaseUnit &unit)
{
	const PreviewModel own = makeModel(unit.templateName, AsciiString::TheEmptyString, skinWorn(unit.templateName, unit.skins), unit.house);
	if (!own.parts.empty() || unit.standIn.isEmpty())
		return own;
	return makeModel(unit.standIn, AsciiString::TheEmptyString, skinWorn(unit.standIn, unit.skins), unit.house);
}

/// a team's units on the ground made, stood on the hill and the camera fitted to them, once a stage
ShowcaseStage &stageFor(Int stage, const std::vector<Display::ShowcaseUnit> &team)
{
	for (size_t i = 0; i < s_stages.size(); ++i)
		if (s_stages[i].stage == stage)
			return s_stages[i];

	ShowcaseStage s;
	s.stage = stage;
	s.drawn = FALSE;
	std::vector<LoadShowcaseFootprint> prints;
	for (size_t i = 0; i < team.size() && s.units.size() < (size_t)LOAD_SHOWCASE_MOST; ++i)
	{
		if (team[i].flies)
			continue;
		ShowcasePlaced placed;
		placed.unit = i;
		placed.model = makeShowcaseModel(team[i]);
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
	const Int count = (Int)s.units.size();
	const std::vector<LoadShowcaseSpot> spots = LoadShowcase_place(prints);

	// a head over each, so a team frames the same whatever it drives, and one all on foot from nearer by
	float tallest = 0.0f;
	for (Int i = 0; i < count; ++i)
		tallest = WWMath::Max(tallest, s.units[i].model.highZ);
	const float head = WWMath::Clamp(LOAD_SHOWCASE_HEADS * tallest, LOAD_SHOWCASE_HEAD_LEAST, LOAD_SHOWCASE_HEAD);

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
		placeModel(u.model, tm);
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
		points.push_back(spot.x);
		points.push_back(spot.y);
		points.push_back(z + head);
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

/// where that point is on a screen of that size
Vector2 pixelOf(const CameraClass &camera, const Vector3 &at, const Vector2 &screen)
{
	Vector3 ndc;
	Vector2 pixel;
	camera.Project(ndc, at);
	ModelPreviewFrame::ndcToPixel(ndc.X, ndc.Y, screen.X, screen.Y, &pixel.X, &pixel.Y);
	return pixel;
}

/// where the horizon crosses the middle of what an eye there sees
Vector2 horizonOf(const CameraClass &camera, const Vector3 &eye, const Vector2 &screen)
{
	const float FAR_OFF = 5000.0f;		// where the level reads as the horizon
	return pixelOf(camera, eye + Vector3(0.0f, FAR_OFF, 0.0f), screen);
}

/// where one stands on the screen, for his plate: his feet, and the box round the corners of his unit
void tellPlace(Display::ShowcaseUnit &unit, const CameraClass &camera, const Vector3 &feet, const Vector3 corners[8], const Vector2 &screen)
{
	Vector3 ndc;
	if (camera.Project(ndc, feet) != CameraClass::INSIDE_FRUSTUM)
		return;
	const Vector2 at = pixelOf(camera, feet, screen);
	unit.feetX = at.X;
	unit.feetY = at.Y;
	Vector2 lo(1e9f, 1e9f), hi(-1e9f, -1e9f);
	for (Int k = 0; k < 8; ++k)
	{
		const Vector2 corner = pixelOf(camera, corners[k], screen);
		lo.Update_Min(corner);
		hi.Update_Max(corner);
	}
	unit.box.lo.x = (Int)lo.X;
	unit.box.lo.y = (Int)lo.Y;
	unit.box.hi.x = (Int)hi.X;
	unit.box.hi.y = (Int)hi.Y;
	unit.shown = TRUE;
}

/// draws what quads adds with a sheet, or with plain colour under NULL
typedef std::function<void(TextureClass *sheet, Bool additive, const std::function<void(Render2DClass &)> &quads)> StagePaint;

UnsignedInt stageColor(const Real colour[3], Real cover)
{
	UnsignedInt whole = (UnsignedInt)(255.0f * cover);
	for (Int c = 0; c < 3; ++c)
		whole = whole << 8 | (UnsignedInt)(255.0f * WWMath::Clamp(colour[c], 0.0f, 1.0f));
	return whole;
}

const Real SHOWCASE_ZENITH[3] = { 211.0f / 255.0f, 207.0f / 255.0f, 189.0f / 255.0f };	// the sky over the hill, at the top of its frame
// the way up over the hill: how far the camera tilts back and how far it rises before the cloud has closed
const float SHOWCASE_TILT = 24.0f * WWMATH_PI / 180.0f;
const float SHOWCASE_LIFT = 220.0f;

// the far hills and the showcase's other half, over the clouds, are made of the unit stage's: after that
void paintHillSky(const StagePaint &paint, float horizon, float high, const Vector2 &screen);
void paintWayUp(const StagePaint &paint, const Vector2 &screen, float up);
Bool drawShowcaseSky(Int stage, std::vector<Display::ShowcaseUnit> &team, const StagePaint &paint, const IRegion2D &board, const Vector2 &screen, float seconds, float up);
Bool isShowcaseSkyReady(Int stage);
void closeShowcaseSky();

}	// namespace

// W3DDisplay::openShowcase ====================================================
/** LSScene and its ground; FALSE when the art is not there, and the load screen keeps its board */
//=============================================================================
Bool W3DDisplay::openShowcase( void )
{
	if( s_show.scene )
		return TRUE;
	if( !openSet( s_show, SHOWCASE_LOOK ) )
	{
		DEBUG_LOG(("SHOWCASE: no %s, the load screen keeps its board\n", SHOWCASE_SCENE));
		return FALSE;
	}

	// the ground's triangles in the world, for where each unit stands; the meshes some stages hide
	s_groundVertices.clear();
	s_showParts.clear();
	Bool tooLarge = FALSE;
	for( Int i = 0; i < s_show.ground->Get_Num_Sub_Objects(); ++i )
	{
		RenderObjClass *part = s_show.ground->Get_Sub_Object( i );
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
				if( s_show.scene->land == NULL )
				{
					s_show.scene->land = part;
					part->Add_Ref();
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
		closeShowcase();
		return FALSE;
	}
	s_show.ground->Set_Render_Hook( new ShowcaseWindClass );		// deleted with the ground
	s_farHills = m_assetManager->Get_Texture( RIDGE_SHEET );
	DEBUG_LOG(("SHOWCASE: %s open, %d ground triangles\n", SHOWCASE_SCENE, (Int)s_groundVertices.size() / 3));
	return TRUE;
}

// W3DDisplay::paintQuads ======================================================
//=============================================================================
void W3DDisplay::paintQuads( TextureClass *sheet, Bool additive, const std::function<void(Render2DClass &)> &quads )
{
	setup2D( NULL, FALSE );
	m_2DRender->Enable_Texturing( sheet != NULL );
	m_2DRender->Set_Texture( sheet );
	if( additive )
		m_2DRender->Enable_Additive( TRUE );
	quads( *m_2DRender );
	finish2D();
	m_2DRender->Enable_Alpha( TRUE );
}

// W3DDisplay::drawShowcase ====================================================
//=============================================================================
Bool W3DDisplay::drawShowcase( Int stage, std::vector< ShowcaseUnit > &units, const IRegion2D &board, Real seconds, Real up )
{
	Bool isAnyAloft = FALSE;
	for( size_t i = 0; i < units.size(); ++i )
	{
		units[i].shown = FALSE;
		isAnyAloft |= units[i].flies;
	}
	// the load screen is never drawn into a recording (those are the match's overlays)
	if( isRecording() || s_show.scene == NULL || units.empty() || board.hi.x <= board.lo.x )
		return FALSE;
	W3DShaderManager::clearProtoHaze();		// the loaded map's haze, sun shafts and horizon are none of the hill's

	flush2D();
	const float W = (float)getWidth();
	const float H = (float)getHeight();
	const Vector2 screen( W, H );
	const StagePaint paint = [this]( TextureClass *sheet, Bool additive, const std::function<void(Render2DClass &)> &quads ) { paintQuads( sheet, additive, quads ); };
	if( up >= LOAD_SHOWCASE_IN_CLOUD )
		return drawShowcaseSky( stage, units, paint, board, screen, seconds, up );
	if( isAnyAloft && !isShowcaseSkyReady( stage ) )
	{
		// the sky's one whole picture under the board's black, before the hill's first: its models, sheets and
		// programs are there when the cloud opens over it
		drawShowcaseSky( stage, units, paint, board, screen, seconds, 1.0f );
		for( size_t i = 0; i < units.size(); ++i )
			units[i].shown = FALSE;
		return FALSE;
	}

	ShowcaseStage &s = stageFor( stage, units );
	for( size_t i = 0; i < s_showParts.size(); ++i )
		s_showParts[i].part->Set_Hidden( s.deepest >= s_showParts[i].hideFrom );

	// the handheld drift: the eye sways, the aim turns a fraction of a degree.  On the way up it looks up first,
	// then the ground sinks away under it
	const float risen = up / LOAD_SHOWCASE_IN_CLOUD;
	LoadShowcaseCamera camera = s.camera;
	camera.pitch -= SHOWCASE_TILT * stageEase( 0.0f, 1.0f, risen );
	camera.eye[2] += SHOWCASE_LIFT * risen * risen;
	aimSet( s_show, camera, LoadShowcase_drift( seconds ), board, W, H );

	paintHillSky( paint, horizonOf( *s_show.camera, Vector3( camera.eye[0], camera.eye[1], camera.eye[2] ), screen ).Y,
		( 1.0f - LOAD_SHOWCASE_HORIZON ) * ( board.hi.y - board.lo.y ), screen );

	for( size_t i = 0; i < s.units.size(); ++i )
	{
		const Int seed = stage * LOAD_SHOWCASE_MOST + (Int)i;
		turnTurrets( s.units[i].model, seed * MAX_TURRETS, seconds, 0.0f, 1.0f );
		runLoops( s.units[i].model, seed, seconds );
		turnSkinBones( s.units[i].model, seconds );
	}

	s_show.scene->casters.push_back( s_show.ground );
	for( size_t i = 0; i < s.units.size(); ++i )
		for( size_t p = 0; p < s.units[i].model.parts.size(); ++p )
		{
			s_show.scene->Add_Render_Object( s.units[i].model.parts[p] );
			s_show.scene->casters.push_back( s.units[i].model.parts[p] );
		}
	s_show.scene->shadowLo = s.shadowLo;
	s_show.scene->shadowHi = s.shadowHi;
	static_cast<ShowcaseWindClass *>( s_show.ground->Get_Render_Hook() )->seconds = seconds;
	const Bool whole = renderSet( s_show );
	for( size_t i = 0; i < s.units.size(); ++i )
		for( size_t p = 0; p < s.units[i].model.parts.size(); ++p )
			s_show.scene->Remove_Render_Object( s.units[i].model.parts[p] );
	s_show.scene->casters.clear();
	if( up > 0.0f )
		RenderPost::BeforeTransparent();		// the chain's occlusion would ink the trees' outlines over the cloud that hides them
	paintWayUp( paint, screen, up );
	if( Direct3D11_Is_Active() )
	{
		W3DShaderManager::beginMainPostScene();
		finishSet();
	}

	// on Direct3D 11 a new program compiles off the frame and its draws are left out meanwhile: until the
	// stage has drawn whole once nothing counts as shown, and the board covers the half picture
	if( !s.drawn && !whole )
		return FALSE;
	s.drawn = TRUE;

	for( size_t i = 0; i < s.units.size(); ++i )
	{
		const ShowcasePlaced &u = s.units[i];
		units[u.unit].row = u.row;
		if( !u.model.parts.empty() )
			tellPlace( units[u.unit], *s_show.camera, u.feet, u.corners, screen );
	}
	return TRUE;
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
	REF_PTR_RELEASE( s_farHills );
	closeShowcaseSky();
	closeSet( s_show );
}

// The online screens' stage ===================================================
/* One unit always on its way, drawn in the world's place while an online screen has it open.  It keeps its place
	 on the board and the land slides back under it: what stands by the way is thrown as it comes and the hour
	 goes round (UnitStageLayout.h), out of the buildings, houses, trees and wrecks the game ships, each joined
	 into a few meshes as it is loaded.  The unit is alone, no other stands or drives anywhere.  The camera keeps
	 the approved picture's aim at every unit (Blender, 2026-12-22) and only dollies, and the way is laid out
	 from the eye, so a Ranger and an Overlord fill the same part of the screen before the same land.  A building
	 stands on a clearing in that land and the eye goes round it: drawn, it is the land, the sun and the sky that
	 turn before an eye that keeps its place.  Wall clock and dice of its own, no GameLogic. */
namespace {

const float STAGE_PITCH = 2.907f;							// degrees down, which puts the horizon at y 398 of the board's 1080
const float STAGE_TAN_HALF_X = 0.34432761f;		// tan 19 degrees
const float STAGE_DISTANCE = 128.0f;					// the picture's eye from its Overlord, which the way is laid out by
const float STAGE_WIDE = 1000.0f / 1920.0f;		// the unit at most, of the picture; a narrow screen has less room (homeStage)
const float STAGE_TALL = 585.0f / 1080.0f;

const float STAGE_TURN = -117.0f * WWMATH_PI / 180.0f;				// the unit's front toward the camera's left
const float STAGE_TURRET_REST = -6.0f * WWMATH_PI / 180.0f;		// its gun a little farther round
const float STAGE_TURRET_SWING = 8.0f * WWMATH_PI / 180.0f;		// swinging this far each way, to the picture's 14 and back
const float STAGE_BURIED = -200.0f;						// a part its animation parks this far down is out of sight (makeModel)
const float STAGE_DRIFT = 0.5f;								// of the load screen's sway, whose units stand farther off
const float STAGE_ROCK = 0.35f * WWMATH_PI / 180.0f;		// a hull rocks on its springs this far each way
const float STAGE_SPARE = 0.9f;							// of the room for the unit: the rest is for the eye's sway
const UnsignedInt STAGE_FADE_MS = 300;				// out of black once it has drawn whole
const UnsignedInt STAGE_WAIT_MOST_MS = 4000;	// black no longer than this, whatever is still compiling

struct StageSide
{
	const char *side;											// the start of a template's owning side; the last row takes the rest
	Color house;
};
const StageSide STAGE_SIDES[STAGE_BASES] =
{
	{ "China", GameMakeColor(176, 24, 18, 255) },
	{ "GLA", GameMakeColor(38, 120, 34, 255) },
	{ "", GameMakeColor(22, 58, 168, 255) },
};

const float STAGE_SLOWEST = 25.0f, STAGE_FASTEST = 90.0f;	// units a second on the ground, whatever its own speed
const float STAGE_GONE = 1300.0f;							// what stands farther from the eye is taken back
const float STAGE_CREST = 0.75f;							// from that share of the way there the land falls off,
const float STAGE_FALLS = 110.0f;							// this far by the end, so that it sinks out of sight before it goes
const float STAGE_LONGEST_STEP = 0.25f;				// seconds one picture takes it on at most: a stall is not made up for
const double STAGE_KIND_EVERY = 0.35;					// seconds between two kinds loaded on the way
const float STAGE_SHADOW_BIAS = 0.8f;					// the match's six units would lift a tuft's whole shadow off it
const float LAND_TILE = 124.0f;								// units one ground sheet covers
const float LAND_ASKEW = 0.45f;								// radians its rows lie off the picture's, which hides that it repeats
const float LAND_NEAREST = 2.5f;							// of the eye's height: from there on the land is in the picture
const float LAND_SPARE = 5.0f;								// past the picture's edge, for the eye's sway
const Int LAND_ROWS = 48, LAND_COLUMNS = 25;

const float ROUND_SECONDS = 70.0f;						// the eye takes round a building
const float ROUND_PITCH = 7.0f;								// degrees down: over the yard, the horizon still in the picture
const float ROUND_TAN_HALF_X = 0.6f;					// wide, or the land behind it would lie too far off to be seen
const float ROUND_CLEAR = 0.15f;							// of the eye distance: leave a row of level ground past the walls
const float ROUND_DISTANCE = 170.0f;					// the eye's from its middle that the land's and the haze's depths are true for
const float ROUND_NEAREST = 1.4f;							// LAND_NEAREST for that camera
const float ROUND_SUN = -50.0f * WWMATH_PI / 180.0f;	// the sun stands to its front right as the page opens
const Int ROUND_SKIES = 4;										// the sides of the game's sky, which close into a ring
const float ROUND_RIDGES = 2.0f;							// strips of LSSkyRidges in that ring
const float ROUND_SKY_SUN = 1.05f;						// where the dawn's sun and the night's moon stand in it, in sides
const char *const ROUND_SKY_SHEETS[][ROUND_SKIES] =
{
	{ "tsdusky_n.tga", "tsdusky_e.tga", "tsdusky_s.tga", "tsdusky_w.tga" },
	{ "tsmoon_n.tga", "tsmoon_e.tga", "tsmoon_s.tga", "tsmoon_w.tga" },
	{ "tsmorningn.tga", "tsmorninge.tga", "tsmornings.tga", "tsmorningw.tga" },
	{ "tsmidday_n.tga", "tsmidday_e.tga", "tsmidday_s.tga", "tsmidday_w.tga" },
	{ "tsrain_n.tga", "tsrain_e.tga", "tsrain_s.tga", "tsrain_w.tga" },
	{ "tsavalanch_n.tga", "tsavalanch_e.tga", "tsavalanch_s.tga", "tsavalanch_w.tga" },
};
const char *const LAND_SHEETS[STAGE_CLIMATES] = { "LSGroundDesert.tga", "LSGroundGrass.tga", "LSGroundSnow.tga" };
const Int RIDGE_STRIPS = 4;										// in LSSkyRidges, one under the other: desert, dunes, grass, snow
const float RIDGE_WIDE_FOR_HIGH = 8.0f;				// a strip's shape
const float RIDGE_ACROSS = 0.42f;							// of a strip, over the picture's width
const float SKY_ACROSS = 0.687f;							// of a sky's sheet, the same
const float RIDGE_SLIDES = 0.0001f;						// of a strip a unit travelled: some 8 pixels a second behind a tank
const float RIDGE_LIT = 1.25f;								// the strips are painted that much darker than their look's tint
const float DUST_HALF_WIDE = 14.0f;						// the hull its sizes were drawn for, an Overlord's
const float DUST_EVERY = 9.0f;								// units of way between two puffs of a track
const Int DUST_PUFFS = 15;										// behind each
const float DUST_SHEET = 0.68f;								// how bright ReforgedSmokeBillow is where it is thick
const Int LAMPS_MOST = 32;										// street lamps in sight at once
const float SHADE_REACH = 1.5f;								// of the hull: its sheet is clear well before its edge
const float SHADE_LIFTED = 0.25f;							// off the land it would else flicker with
const UnsignedInt SHADE_COLOUR = 0xB0000000;

/// what a weather fills the air before the eye with, a box of it that goes round: what leaves it on one side
/// comes in on the other
struct StageFall
{
	Int weather;
	const char *sheet;
	Bool puffs;														// in the cells of the dust's sheet
	Int count;
	float halfWide, halfLong;							// along the way it goes
	Vector3 way;													// units a second over the land, the wind to the right in all of them
	Real colour[3];
	float cover;
};
const char *const DUST_ART = "ReforgedSmokeBillow.tga";
const StageFall STAGE_FALLS_BY[] =
{
	{ STAGE_RAIN, "EXRainDrop.tga", FALSE, 1300, 0.21f, 8.5f, Vector3(190.0f, 0.0f, -760.0f), { 0.80f, 0.89f, 0.93f }, 0.95f },
	{ STAGE_SNOWFALL, "EXSnowFlake1.tga", FALSE, 1800, 0.21f, 0.21f, Vector3(14.0f, 0.0f, -26.0f), { 0.91f, 0.93f, 0.96f }, 0.95f },
	{ STAGE_SANDSTORM, "EXRainDrop.tga", FALSE, 500, 0.12f, 13.0f, Vector3(620.0f, 0.0f, -60.0f), { 0.93f, 0.83f, 0.64f }, 0.26f },
	{ STAGE_SANDSTORM, DUST_ART, TRUE, 60, 9.0f, 18.0f, Vector3(210.0f, 0.0f, 0.0f), { 0.93f, 0.83f, 0.64f }, 0.22f },
};
const float FALLS_FROM = 18.0f, FALLS_TO = 150.0f;	// from the eye, and a drop comes up out of nothing at either end
const float FALLS_LOW = -0.27f, FALLS_HIGH = 0.17f;	// of that far end, from the eye's height

/// a unit shown with what players buy for it standing on it
struct StageRider
{
	const char *templateName, *rider, *bone;
};
const StageRider STAGE_RIDERS[] =
{
	{ "ChinaTankOverlord", "ChinaTankOverlordGattlingCannon", "FIREPOINT01" },
};

/* An aircraft flies instead, low over the same land, up through the clouds, over the sea of them and down again
	 (UnitStage_flight).  The eye flies along ahead of it, so all the air slides back past them at one speed, and
	 what is near crosses the screen the faster.  LSSkyClouds holds eight clouds under the dusk's sun and under the
	 day's (Tools/stage_clouds.py), drawn as 2D from the far ones to the near, behind the land and the unit but
	 for a thin one now and then between it and the eye.  A cloud comes in past one edge and leaves past the
	 other, and is another one the next time. */
const float SKY_TURN = -134.0f * WWMATH_PI / 180.0f;		// the unit's front, and the way it flies
const float SKY_TURN_BEHIND = 150.0f * WWMATH_PI / 180.0f;		// seen from behind: the same way across, its engines to the eye
const float SKY_SPEED = 300.0f;											// units a second, a plane's
const float SKY_ROTOR_FASTER = 1.5f;								// a helicopter at that much of its own speed
const float SKY_MIDDLE = 1.0f - 480.0f / 1080.0f;			// the unit's middle on the board, up from its foot
const float SKY_CLIMB = 4.0f * WWMATH_PI / 180.0f;			// a plane's nose up,
const float SKY_LEAN = -7.0f * WWMATH_PI / 180.0f;			// a helicopter's down
const float SKY_BANK = -17.0f * WWMATH_PI / 180.0f;		// its near wing low, which shows its back
const float SKY_SWAY = 5.0f * WWMATH_PI / 180.0f;			// how far it rolls either side of that, and a third of it in pitch
const float SKY_TREMBLE = 0.0022f;											// radians
const float SKY_VAPOUR_SECONDS = 0.55f;								// how long the thread off a wing tip lasts
const Int SKY_VAPOUR_STEPS = 14;
const float SKY_BURNER = 5.5f;										// the afterburner's glare (JetLenzflare's), half its size
const float SKY_FLAME_SECONDS = 0.09f;						// how long the flame behind it lasts: a match's, three times that, would leave the picture at this speed
const Int SKY_FLAME_STEPS = 36;										// as it narrows from one to the next, fewer show as a stair
const float SKY_FLAME_HALF_WIDE = 1.9f;						// at the engine, of its sheet, whose edges are dark
const Int JET_PUFFS = 24;														// of the flame an ability is shown by
const float JET_LAYERS = 4.0f;										// of them over each other are full fire: where more lie, each burns lower, or it goes white
const float JET_SECONDS = 0.55f;									// from the gun to where one is out,
const float JET_REACH = 46.0f;										// that far from it,
const float JET_SEEN = 0.7f;											// this much of the way in the picture
const float JET_RISE = 7.0f;											// fire goes up as it slows
const float JET_HALF_WIDE = 11.0f;								// at its end
const float JET_BORN = 0.2f;											// of a particle's life: its first colour key is the dark it comes out of
const Int SKY_SPARKS = 9;													// along the flame of an engine
const float SKY_SPARKS_FARTHER = 1.7f;						// than the flame, those thrown off it
const float SKY_VAPOUR_HAZE = 0.35f;							// the haze's colour is that much of the vapour's

/// rows of clouds, evenly deep on the screen between the first and the last of them
enum SkyKind { SKY_SEA, SKY_HEAPS, SKY_BANKS, SKY_WISPS, SKY_KINDS };
struct SkyClouds
{
	SkyKind kind;
	Bool mist;													// only in the thick of the clouds rather than over them
	Int rows;
	float nearest, farthest;						// from the eye, where they come in
	float low, high;										// their middles, from the eye's own height at the top of its round
	float nearWide, farWide;						// a cloud across, as a share of the board
	float spacing;											// from one to the next in a row, in its own width
	Int firstCell, cells;
	float wait;													// units of way with nothing between two
};
const SkyClouds SKY_CLOUDS[] =
{
	{ SKY_SEA, FALSE, 18, 700.0f, 30000.0f, -430.0f, -395.0f, 1.30f, 0.16f, 0.60f, 3, 3, 0.0f },			// the sea of them far below
	{ SKY_HEAPS, FALSE, 4, 1200.0f, 7000.0f, -190.0f, -110.0f, 0.44f, 0.16f, 2.6f, 0, 3, 0.0f },				// heaps standing out of it
	{ SKY_BANKS, FALSE, 2, 520.0f, 900.0f, -40.0f, 60.0f, 0.42f, 0.34f, 9.0f, 0, 6, 600.0f },				// banks sweeping by behind the unit
	{ SKY_WISPS, FALSE, 1, 62.0f, 62.0f, -9.0f, 13.0f, 1.40f, 1.40f, 9.0f, 6, 2, 1200.0f },						// a wisp at the eye
	{ SKY_BANKS, TRUE, 3, 260.0f, 700.0f, -70.0f, 70.0f, 1.10f, 0.80f, 2.0f, 0, 6, 0.0f },							// and all round it
};
/// what an hour makes of them: the half of their sheet, turned over where its sun stands on the other side
struct SkyLight
{
	Bool byDay, mirrored;
	UnsignedInt tints[SKY_KINDS][2];		// at the eye and far off: alpha, then what the sheet's colour is held back to
	UnsignedInt deep[3];								// the haze their sea lies in, from the horizon to the foot of the screen
};
const SkyLight SKY_LIGHTS[STAGE_HOURS] =
{
	{ FALSE, FALSE, { { 0xFF363B4C, 0xD0F0D6CC }, { 0xF0B0A8B0, 0xE0E8D4CC }, { 0xB0E0CCC4, 0xB0E0CCC4 }, { 0xC8FFF0E4, 0xC8FFF0E4 } }, { 0xFFAD7752, 0xFF5B5560, 0xFF2A2E3B } },
	{ TRUE, FALSE, { { 0xFF1A2440, 0xD05C6E9C }, { 0xF0465680, 0xE0647AA8 }, { 0xB0506292, 0xB0506292 }, { 0xC85A6C9C, 0xC85A6C9C } }, { 0xFF2B3A58, 0xFF18223C, 0xFF080C1A } },
	{ FALSE, TRUE, { { 0xFF566A9A, 0xD0F2DEE4 }, { 0xF0B4B4CC, 0xE0F0DCE0 }, { 0xB0E8DCE4, 0xB0E8DCE4 }, { 0xC8F8ECF0, 0xC8F8ECF0 } }, { 0xFFE6BE9E, 0xFF8A8EAC, 0xFF444C6A } },
	{ TRUE, FALSE, { { 0xFFB4C6DE, 0xD0F6F8FC }, { 0xF0D8E0EA, 0xE0F4F6FA }, { 0xB0F4F6FA, 0xB0F4F6FA }, { 0xC8FFFFFF, 0xC8FFFFFF } }, { 0xFFB4C4D6, 0xFF86A2C6, 0xFF46669A } },
};
const char *const SKY_CLOUD_SHEET = "LSSkyClouds.tga";
const float SKY_FOOT = 1650.0f;			// how far off the sea is at the foot of the screen, where its tint is all the near one
const float SKY_NEAR_SIDE = 100.0f;		// a row that comes in closer than this passes before the unit, all its way
const float SKY_MELTS = 45.0f;				// from the eye: a cloud blown at it is thinner from there on, and gone when it is reached
const float SKY_VARIES = 0.22f;				// how far a cloud's width strays from its row's
const Int SKY_CELLS_ACROSS = 2, SKY_CELLS_DOWN = 4;		// of either half of the sheet
/// the rows of its cell a cloud fills (stage_clouds.py prints them): the rest is not worth its pixels
const float SKY_CELL_FILLED[SKY_CELLS_ACROSS * SKY_CELLS_DOWN][2] =
{
	{ 0.12f, 0.93f }, { 0.23f, 0.93f }, { 0.07f, 0.95f }, { 0.35f, 0.92f }, { 0.29f, 0.92f }, { 0.41f, 0.92f }, { 0.10f, 0.91f }, { 0.10f, 0.91f },
};

struct SkyCloud
{
	Vector3 at;
	float halfWide;
	Int cell, hour;												// its picture, under the light it came in by
	UnsignedInt tint;
	Bool nearSide;												// between the unit and the eye
	bool operator<( const SkyCloud &other ) const { return at.Y > other.at.Y; }		// the far ones first
};

/// one kind of the visit, joined into as few meshes as it is drawn by
struct StageModel
{
	std::vector<MeshModelClass *> shapes;
	std::vector<TextureClass *> sheets;		// what those are drawn with, held by them
	float foot;														// its lowest point, where that hangs over the ground
	float reach;													// how far its walls stand from its middle
	StageModel() : foot(0.0f), reach(0.0f) {}
};

/// a kind by day and with its lights on, whichever of the two the visit has needed so far; what has no
/// windows is by day all night
struct StageStocked
{
	StageModel by[2];
	Bool has[2];
	StageStocked() { has[FALSE] = has[TRUE] = FALSE; }
};

/// what stands by the way right now
struct StageStanding
{
	StageThing thing;
	Matrix3D lies;												// turned and tipped, at no place yet
	float height;													// of the ground there
	Bool lit;															// which of its kind's two it is dressed in
	std::vector<MeshClass *> meshes;			// none until it is dressed
};

/// how the way lies under the unit at a moment
struct StageLie
{
	double travelled, foregroundTravelled;
	Vector3 eye;
	Vector3 back;													// lays the way out from the eye rather than from the unit
	float closer;													// the eye's distance as a share of the picture's, the foreground's size
	float level;													// the land's height that lies at nought, under the unit
	float high;														// the eye over the land
	StageSight sight;
	float farther;												// how many times as deep the land lies before the eye as before a tank's
	float nearest;												// of the eye's height: from there on the land is in the picture

	/// from the world to the way: along it and across it
	void toWay(float x, float y, double *along, float *across) const
	{
		x -= back.X;
		y -= back.Y;
		*along = travelled - (x * sight.back[0] + y * sight.back[1]);
		*across = x * sight.right[0] + y * sight.right[1];
	}
	/// the land's height at that depth from the eye, on the stage
	float onStage(float height, float depth) const
	{
		const float over = WWMath::Max(depth / (farther * STAGE_GONE) - STAGE_CREST, 0.0f) / (1.0f - STAGE_CREST);
		return height - level - STAGE_FALLS * over * over;
	}
};

/// what hangs in the stage's air, all of it out of one sheet: drawn after what is solid and hidden behind it
class StageSprites : public DynamicMeshClass
{
public:
	StageSprites(const char *sheet, Int most, Bool glows);
	void begin();
	/// one from middle to its right and its upper edge, its foot in a colour of its own; past the most it holds it is left out
	void add(const Vector3 &middle, const Vector3 &right, const Vector3 &up, const RectClass &cell, UnsignedInt colour, UnsignedInt foot);
	void add(const Vector3 &middle, const Vector3 &right, const Vector3 &up, const RectClass &cell, UnsignedInt colour) { add(middle, right, up, cell, colour, colour); }
	void end();
};

/// the land itself: a net whose squares are even on the screen, laid over the way anew as that goes by under it
class StageGround : public DynamicMeshClass
{
public:
	explicit StageGround(TextureClass *sheet);
	void cover(const StageLand &land, const StageLie &lie, const StageLook &look);
};

/// one of the weather's falls, each drop scattered over the box in shares of it
struct StageAir
{
	const StageFall *fall;
	StageSprites *sprites;
	std::vector<Vector3> scattered;
};

/// the way of one visit and everything by it
struct StageRoad
{
	Int climate, weather;
	Color house;													// of the base by it
	StageDice dice;
	StageLand land;
	StageWay way;
	Int ridge;														// the strip of LSSkyRidges behind it
	std::vector<Int> kinds;								// the visit's, of STAGE_KINDS
	std::vector<StageStocked> stock;			// the ones of them that may stand by the way, in that order
	StageModel coming;										// the next one, while its sheets are read,
	size_t comingKind;										// which that is,
	Bool comingLit;												// and whether with its lights on
	Bool isComing;
	double sinceLast;											// seconds since one came
	std::vector<StageStanding> standing;
	std::vector<StageAir> air;
	StageGround *ground;
	StageSprites *dust, *shade, *lamps;		// the shade is the one right under the unit, which the low sun's shadow leaves out
	StageSprites *vapour, *glare, *flame, *sparks;		// off an aircraft's wing tips and out of its engines
	StageSprites *fire, *greyFire;				// out of a gun whose ability is shown: a flame as it is, and one an ability skin tints
	std::vector<DynamicMeshClass *> hung;	// all of those, to be taken down again
	double travelled, foregroundTravelled;
	double daySeconds;
	double flownSeconds;									// of an aircraft's round, up and down
	StageRoad(Int inClimate, Color inHouse, UnsignedInt seed) : climate(inClimate), weather(STAGE_CLEAR), house(inHouse), dice(seed),
		land(inClimate, dice), way(inClimate, dice.state), ridge(inClimate == STAGE_DESERT ? dice.below(2) : inClimate + 1),
		comingKind(0), comingLit(FALSE), isComing(FALSE), sinceLast(0.0), ground(NULL), dust(NULL), shade(NULL), lamps(NULL),
		vapour(NULL), glare(NULL), flame(NULL), sparks(NULL), fire(NULL), greyFire(NULL), travelled(0.0), foregroundTravelled(0.0), daySeconds(0.0), flownSeconds(0.0) {}
};

/// a wheel of the unit's on its bone
struct StageWheel
{
	size_t part;
	Int bone;
	float turns;													// radians a unit of way
};

/// what an aircraft's engines burn: the particle systems a match lays on them, NULL for what it has none of.
/// The stage draws the same colours itself
struct StageBurner
{
	const ParticleSystemTemplate *glare, *flame, *sparks;
	StageBurner() : glare(NULL), flame(NULL), sparks(NULL) {}
};

/// the one on the stage, which another may take the place of while all else stays
struct StageUnit
{
	AsciiString templateName;
	PreviewModel unit;
	PreviewModel rider;
	size_t riderPart;											// the unit's part and bone the rider stands on
	Int riderBone;
	std::vector<StringClass> prototypes;	// what the asset manager loaded for the unit, given back with it
	Bool flies;													// in the sky's set
	Bool stands;												// a building, which the eye goes round
	Bool isLaid;												// and the land round it is
	float round;												// how far round, radians
	float sunTurned;										// what the hour's sun is turned by for it to stand at ROUND_SUN at first
	float turn;														// which way it flies there
	IRegion2D room;												// its page's on the screen
	Int engineSkin, abilitySkin;
	StageBurner burner;
	TankSkinSlot shown;										// which of its skins' slots its page is at
	const ParticleSystemTemplate *jet;		// what its gun spits, NULL unless an ability is shown
	size_t muzzlePart;										// the part and bone it comes out of
	Int muzzleBone;
	Vector3 spot;													// where it flies: its place in a formation, nought alone
	float ahead;													// seconds its sway is ahead of the clock, or a formation would sway as one
	std::vector<Vector3> wingtips, engines;	// in the unit's own space
	std::vector<StageWheel> wheels;
	Int belts;														// how many of its meshes are tracks,
	float beltSlides;											// and how much of their sheet goes by a unit of way
	float stride;													// units of way one loop of a soldier's run takes him
	float halfLong, halfWide;							// its hull's, for what it throws up and how it lies on the land
	Bool headlights;											// on
	LoadShowcaseCamera camera;
	float focus, sharp;										// the eye distance of the unit's middle, and half its depth
	float speed;													// units a second
	float noseUp;													// radians, a plane's while it climbs
	Bool drawnWhole;											// once, with every program it needs
	StageUnit() : riderPart(0), riderBone(0), flies(FALSE), stands(FALSE), isLaid(FALSE), round(0), sunTurned(0), turn(SKY_TURN), room(), engineSkin(0), abilitySkin(0), shown(TANK_SKIN_LOOK), jet(NULL), muzzlePart(0), muzzleBone(0), spot(0, 0, 0), ahead(0), belts(0), beltSlides(0), stride(0), halfLong(0), halfWide(0), headlights(FALSE), focus(0), sharp(0), speed(0), noseUp(0), drawnWhole(FALSE) {}
	/// nosed up as far as it goes up; a helicopter rises as it is
	void climb(float climbs) { noseUp = !stands && unit.rotors.empty() ? atan2f(climbs, speed) : 0.0f; }
	Bool rolls() const { return belts > 0 || !wheels.empty(); }
	/// where the air an aircraft flies through goes
	Vector3 wind() const { return Vector3(-cosf(turn), -sinf(turn), 0.0f); }
};

struct UnitStage : public StageUnit
{
	RenderObjClass::Material_Override belt;	// where the tracks' sheet is, which their meshes point at
	ShowcaseSet set;
	StageRoad *road;
	std::vector<std::pair<const char *, TextureClass *> > sheets;	// what its 2D has been drawn with, by name
	UnsignedInt openedAt, shownAt, drawnAt;	// wall clock; shownAt 0 until it has drawn whole
	double secondsOpen;										// drawn ones: a minimised window adds none, as it adds none to the day
	UnitStage() : road(NULL), openedAt(0), shownAt(0), drawnAt(0), secondsOpen(0.0) {}
};
UnitStage *s_unitStage = NULL;

Matrix3D stagePlace(float x, float y, float z, float turn)
{
	Matrix3D tm(true);
	tm.Set_Translation(Vector3(x, y, z));
	tm.Rotate_Z(turn);
	return tm;
}

/// a model joins the stage, or leaves it
void addToStage(UnitStage &s, const PreviewModel &model)
{
	for (size_t p = 0; p < model.parts.size(); ++p)
		s.set.scene->Add_Render_Object(model.parts[p]);
}

void takeFromStage(UnitStage &s, PreviewModel &model)
{
	for (size_t p = 0; p < model.parts.size(); ++p)
		s.set.scene->Remove_Render_Object(model.parts[p]);
	releaseModel(model);
}

/// what may be filled of the 16:9 picture, which stands whole in the middle of any screen, in shares of it
struct StageRoom
{
	Real middle, wide, tall;
	Real up;															// from the picture's foot to the feet of what stands, or to the middle of what flies
};

/// the home's room for its unit
StageRoom homeRoom(Bool flies)
{
	const IRegion2D room = homeStage();
	const Real screenWide = TheDisplay->getWidth(), screenTall = TheDisplay->getHeight();
	const Real pictureWide = min(screenWide, screenTall / LOAD_SHOWCASE_ASPECT), pictureTall = pictureWide * LOAD_SHOWCASE_ASPECT;
	const StageRoom fractions = { 0.5f + 0.5f * (room.lo.x + room.hi.x - screenWide) / pictureWide,
		STAGE_SPARE * min(STAGE_WIDE, (room.hi.x - room.lo.x) / pictureWide), STAGE_TALL,
		flies ? SKY_MIDDLE : 0.5f - (room.hi.y - 0.5f * screenTall) / pictureTall };
	return fractions;
}

/// the picture's camera dollied until the points fill that room, what stands with its feet on its line and what
/// flies with its middle there
LoadShowcaseCamera fitStage(const std::vector<Vector3> &points, Bool flies, const StageRoom &room, float pitch = STAGE_PITCH, float tanHalfX = STAGE_TAN_HALF_X)
{
	LoadShowcaseCamera camera = LoadShowcase_camera(pitch);
	camera.tanHalfX = tanHalfX;
	camera.tanHalfY = tanHalfX * LOAD_SHOWCASE_ASPECT;
	camera.centreY = 0.0f;
	// from far off, where the size on the screen goes as the distance, so each round lands closer
	camera.eye[1] = -10.0f * STAGE_DISTANCE;
	for (Int round = 0; round < 32; ++round)
	{
		Real left = 1e9f, right = -1e9f, low = 1e9f, high = -1e9f;
		for (size_t i = 0; i < points.size(); ++i)
		{
			Real across, up;
			if (!LoadShowcase_project(camera, &points[i].X, &across, &up))
				continue;
			left = min(left, across);
			right = max(right, across);
			low = min(low, up);
			high = max(high, up);
		}
		const Real distance = -camera.eye[1];
		camera.eye[0] += (0.5f * (left + right) - room.middle) * 2.0f * camera.tanHalfX * distance;
		const Real off = (flies ? 0.5f * (low + high) : low) - room.up;
		camera.eye[2] += off * 2.0f * camera.tanHalfY * distance;
		camera.eye[1] = -distance * max((right - left) / room.wide, (high - low) / room.tall);
	}
	return camera;
}

void boxOf(const std::vector<Vector3> &points, Vector3 *lo, Vector3 *hi)
{
	*lo = *hi = points[0];
	for (size_t i = 1; i < points.size(); ++i)
	{
		lo->Update_Min(points[i]);
		hi->Update_Max(points[i]);
	}
}

/// every vertex the model shows, in the world as it is posed now, one under the ground as if it lay on it: a
/// box round a slanted wing or a soldier's rest pose is far wider than what is seen.  The rotors stay out, as
/// the versus stage leaves them: their blurred discs reach past the hull and would shrink it
void addPoints(std::vector<Vector3> &points, const PreviewModel &model, float ground)
{
	for (size_t p = 0; p < model.parts.size(); ++p)
	{
		RenderObjClass *whole = model.parts[p];
		whole->Update_Sub_Object_Transforms();
		const Bool single = whole->Class_ID() == RenderObjClass::CLASSID_MESH;
		const Int count = single ? 1 : whole->Get_Num_Sub_Objects();
		for (Int i = 0; i < count; ++i)
		{
			RenderObjClass *part = single ? whole : whole->Get_Sub_Object(i);
			if (part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All()
					&& std::find(model.rotors.begin(), model.rotors.end(), part) == model.rotors.end())
			{
				MeshClass *mesh = (MeshClass *)part;
				MeshModelClass *shape = mesh->Peek_Model();
				std::vector<Vector3> vertices(shape->Get_Vertex_Array(), shape->Get_Vertex_Array() + shape->Get_Vertex_Count());
				const Bool skin = shape->Get_Flag(MeshGeometryClass::SKIN);
				if (skin)
					mesh->Get_Deformed_Vertices(&vertices[0]);
				for (size_t v = 0; v < vertices.size(); ++v)
				{
					Vector3 world = vertices[v];
					if (!skin)
						Matrix3D::Transform_Vector(mesh->Get_Transform(), vertices[v], &world);
					if (world.Z < STAGE_BURIED)
						continue;
					world.Z = WWMath::Max(world.Z, ground);
					points.push_back(world);
				}
			}
			if (!single)
				part->Release_Ref();
		}
	}
}

/// what those points sweep while the eye goes round them: a ring as wide as they are at each of some heights
std::vector<Vector3> sweptRound(const std::vector<Vector3> &points)
{
	enum { LEVELS = 24, BEARINGS = 16 };
	Vector3 lo, hi;
	boxOf(points, &lo, &hi);
	const float step = WWMath::Max((hi.Z - lo.Z) / LEVELS, 0.01f);
	Vector2 widest[LEVELS];
	for (Int level = 0; level < LEVELS; ++level)
		widest[level].Set(0.0f, 0.0f);
	for (size_t i = 0; i < points.size(); ++i)
	{
		Vector2 &level = widest[WWMath::Clamp_Int((Int)((points[i].Z - lo.Z) / step), 0, LEVELS - 1)];
		const float wide = hypotf(points[i].X, points[i].Y);
		level.Set(WWMath::Max(level.X, wide), WWMath::Max(level.Y, points[i].Z));
	}
	std::vector<Vector3> ring;
	for (Int level = 0; level < LEVELS; ++level)
	{
		for (Int b = 0; b < BEARINGS; ++b)
		{
			const float bearing = 2.0f * WWMATH_PI * b / BEARINGS;
			ring.push_back(Vector3(widest[level].X * cosf(bearing), widest[level].X * sinf(bearing), widest[level].Y));
		}
	}
	return ring;
}

/// an aircraft on its way, its nose and its roll that much off its rest, each a share of the most it sways
Matrix3D flightSwayed(const StageUnit &s, float nose, float roll)
{
	Matrix3D tm = stagePlace(s.spot.X, s.spot.Y, s.spot.Z, s.turn);
	tm.Rotate_Y(-(s.unit.rotors.empty() ? SKY_CLIMB : SKY_LEAN) - s.noseUp - SKY_SWAY / 3.0f * nose);
	tm.Rotate_X(SKY_BANK + SKY_SWAY * roll);
	return tm;
}

/// where it is at seconds: it banks and noses about slowly and is never quite still
Matrix3D flightPlace(const StageUnit &s, float seconds)
{
	seconds += s.ahead;
	const float tremble = SKY_TREMBLE * (sinf(seconds * 41.0f) + sinf(seconds * 59.3f + 2.0f));
	Matrix3D tm = flightSwayed(s, sinf(seconds * 0.43f + 0.8f), 0.7f * sinf(seconds * 0.61f) + 0.3f * sinf(seconds * 1.07f + 1.3f));
	tm.Rotate_Y(0.5f * tremble);
	tm.Rotate_X(tremble);
	return tm;
}

/// where a hull is on the land at seconds: level with it, nosed up and down with it, rocking on its springs.  A
/// body on its legs stays upright
Matrix3D drivePlace(const UnitStage &s, const StageLie &lie, float seconds)
{
	if (!s.rolls())
		return stagePlace(0.0f, 0.0f, 0.0f, STAGE_TURN + s.round);
	double along;
	float across;
	lie.toWay(0.0f, 0.0f, &along, &across);
	const StageLand &land = s.road->land;
	const float ahead = land.height(along + s.halfLong, across) - lie.level;
	const float behind = land.height(along - s.halfLong, across) - lie.level;
	Matrix3D tm = stagePlace(0.0f, 0.0f, 0.5f * (ahead + behind), STAGE_TURN);
	tm.Rotate_Y(-atan2f(ahead - behind, 2.0f * s.halfLong) - STAGE_ROCK * (0.6f * sinf(seconds * 8.2f) + 0.4f * sinf(seconds * 3.5f + 1.0f)));
	tm.Rotate_X(STAGE_ROCK * sinf(seconds * 5.1f + 2.0f));
	return tm;
}

/// where a point of an aircraft's own is at seconds
Vector3 flightPoint(const StageUnit &s, float seconds, const Vector3 &own)
{
	Vector3 at;
	Matrix3D::Transform_Vector(flightPlace(s, seconds), own, &at);
	return at;
}

/// one more wheel that turns that far a unit of way, when the model has its bone
void addWheel(UnitStage &s, size_t part, const char *name, float turns)
{
	RenderObjClass *whole = s.unit.parts[part];
	const StageWheel wheel = { part, whole->Get_Bone_Index(name), turns };
	if (wheel.bone <= 0)
		return;
	s.wheels.push_back(wheel);
	for (Int i = 0; i < whole->Get_Num_Sub_Objects_On_Bone(wheel.bone); ++i)
	{
		RenderObjClass *mesh = whole->Get_Sub_Object_On_Bone(i, wheel.bone);
		AABoxClass box;
		mesh->Get_Obj_Space_Bounding_Box(box);
		if (fabsf(box.Center.X) > box.Extent.X || fabsf(box.Center.Z) > box.Extent.Z)
			mesh->Set_Hidden(true);		// not round the axle: an Avenger's lamp, which would circle the whole hull
		mesh->Release_Ref();
	}
}

/// a truck's tyres, whose bones its draw module names
template <class Truck>
void addTyres(UnitStage &s, size_t part, const Truck &truck)
{
	const AsciiString *const names[] = { &truck.m_frontLeftTireBoneName, &truck.m_frontRightTireBoneName, &truck.m_rearLeftTireBoneName,
		&truck.m_rearRightTireBoneName, &truck.m_midFrontLeftTireBoneName, &truck.m_midFrontRightTireBoneName,
		&truck.m_midRearLeftTireBoneName, &truck.m_midRearRightTireBoneName };
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
		addWheel(s, part, names[i]->str(), truck.m_rotationSpeedMultiplier);
}

/// a tank's tracks and road wheels, found as W3DTankDraw finds them: slides is how much of a track's sheet goes by a unit of way
void addBelts(UnitStage &s, size_t part, float slides)
{
	RenderObjClass *whole = s.unit.parts[part];
	for (Int i = 0; i < whole->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *mesh = whole->Get_Sub_Object(i);
		const char *dot = strchr(mesh->Get_Name(), '.');
		MaterialInfoClass *materials = dot && strncasecmp(dot + 1, "TREADS", 6) == 0 ? mesh->Get_Material_Info() : NULL;
		for (Int m = 0; materials && m < materials->Vertex_Material_Count(); ++m)
		{
			TextureMapperClass *mapper = materials->Peek_Vertex_Material(m)->Peek_Mapper();
			if (mapper == NULL || mapper->Mapper_ID() != TextureMapperClass::MAPPER_ID_LINEAR_OFFSET)
				continue;
			((LinearOffsetTextureMapperClass *)mapper)->Set_UV_Offset_Delta(Vector2(0, 0));		// it would run by itself
			mesh->Set_User_Data(&s.belt);
			s.beltSlides = slides;
			++s.belts;
		}
		REF_PTR_RELEASE(materials);
		mesh->Release_Ref();
	}

	const Int WHEELS_A_SIDE = 8;
	for (Int w = 0; w < 2 * WHEELS_A_SIDE; ++w)
	{
		AsciiString name;
		name.format("WHEEL_%c%02d", w < WHEELS_A_SIDE ? 'L' : 'R', w % WHEELS_A_SIDE + 1);
		const Int bone = whole->Get_Bone_Index(name.str());
		float radius = 0.0f;
		for (Int i = 0; bone > 0 && i < whole->Get_Num_Sub_Objects_On_Bone(bone); ++i)
		{
			RenderObjClass *mesh = whole->Get_Sub_Object_On_Bone(i, bone);
			AABoxClass box;
			mesh->Get_Obj_Space_Bounding_Box(box);
			radius = WWMath::Max(radius, WWMath::Max(box.Extent.X, box.Extent.Z));
			mesh->Release_Ref();
		}
		if (radius > 0.0f)
			addWheel(s, part, name.str(), 1.0f / radius);
	}
}

/// how far one loop of a soldier's run takes him: the foot on the ground stands still there, so its way back through
/// the body is his way on.  The INI's own distance is off by up to half, which nobody sees from a match's height
float strideOf(RenderObjClass &body)
{
	const float STEP_LIFTS = 0.35f;		// a foot this little over the lowest is on the ground
	HAnimClass *steps = body.Peek_Animation();
	std::vector<Int> feet;
	for (Int b = 1; b < body.Get_Num_Bones(); ++b)
	{
		const AsciiString name(body.Get_Bone_Name(b));
		if (name.endsWithNoCase("FOOT") || name.endsWithNoCase("TOE0"))
			feet.push_back(b);
	}
	if (steps == NULL || feet.empty())
		return 0.0f;
	std::vector<Vector3> lowest, next;		// the lower foot at each frame, and where that one is a frame on
	std::vector<Vector3> were;
	for (Int frame = 0; frame < steps->Get_Num_Frames(); ++frame)
	{
		body.Set_Animation(steps, (float)frame, RenderObjClass::ANIM_MODE_MANUAL);
		std::vector<Vector3> are;
		for (size_t i = 0; i < feet.size(); ++i)
			are.push_back(body.Get_Bone_Transform(feet[i]).Get_Translation());
		if (!were.empty())
		{
			size_t low = 0;
			for (size_t i = 1; i < feet.size(); ++i)
				if (were[i].Z + are[i].Z < were[low].Z + are[low].Z)
					low = i;
			lowest.push_back(were[low]);
			next.push_back(are[low]);
		}
		were.swap(are);
	}
	float ground = lowest.empty() ? 0.0f : lowest[0].Z;
	for (size_t f = 1; f < lowest.size(); ++f)
		ground = WWMath::Min(ground, lowest[f].Z);
	std::vector<float> goes;
	for (size_t f = 0; f < lowest.size(); ++f)
		if (lowest[f].Z < ground + STEP_LIFTS)
			goes.push_back(lowest[f].X - next[f].X);
	if (goes.empty())
		return 0.0f;
	std::nth_element(goes.begin(), goes.begin() + goes.size() / 2, goes.end());
	return goes[goes.size() / 2] * lowest.size();
}

/// finds what the unit goes on, as its draw modules do in a match; fastest is its speed there, a logic frame
void addRunningGear(UnitStage &s, float fastest)
{
	for (size_t p = 0; p < s.unit.parts.size(); ++p)
	{
		const ModuleInfo &modules = s.unit.draws[p].thing->getDrawModuleInfo();
		const AsciiString kind = modules.getNthName(s.unit.draws[p].module);
		const ModuleData *data = modules.getNthData(s.unit.draws[p].module);
		if (kind == "W3DTankDraw" || kind == "W3DOverlordTankDraw")
			addBelts(s, p, static_cast<const W3DTankDrawModuleData *>(data)->m_treadAnimationRate / fastest);
		else if (kind == "W3DTankTruckDraw")
		{
			const W3DTankTruckDrawModuleData &truck = *static_cast<const W3DTankTruckDrawModuleData *>(data);
			addTyres(s, p, truck);
			addBelts(s, p, truck.m_treadAnimationRate / fastest);
		}
		else if (kind == "W3DTruckDraw" || kind == "W3DOverlordTruckDraw")
		{
			const W3DTruckDrawModuleData &truck = *static_cast<const W3DTruckDrawModuleData *>(data);
			addTyres(s, p, truck);
			addWheel(s, p, truck.m_midMidLeftTireBoneName.str(), truck.m_rotationSpeedMultiplier);
			addWheel(s, p, truck.m_midMidRightTireBoneName.str(), truck.m_rotationSpeedMultiplier);
		}
	}
}

/// all that goes by the way put where that much of it leaves it
void runGear(UnitStage &s, double travelled)
{
	for (size_t i = 0; i < s.wheels.size(); ++i)
	{
		const StageWheel &wheel = s.wheels[i];
		Matrix3D turned(true);
		turned.Rotate_Y((float)fmod(travelled * wheel.turns, 2.0 * WWMATH_PI));
		s.unit.parts[wheel.part]->Capture_Bone(wheel.bone);
		s.unit.parts[wheel.part]->Control_Bone(wheel.bone, turned);
	}
	const double slid = travelled * s.beltSlides;
	s.belt.customUVOffset.Set((float)(ceil(slid) - slid), 0.0f);
	if (s.stride > 0.0f)
	{
		HAnimClass *steps = s.unit.parts[0]->Peek_Animation();
		const double loops = travelled / s.stride;
		s.unit.parts[0]->Set_Animation(steps, (float)(loops - floor(loops)) * (steps->Get_Num_Frames() - 1), RenderObjClass::ANIM_MODE_MANUAL);
	}
}

/// the unit, and what rides it, in its place at seconds, that far on its way: its turrets aside of their rest,
/// scanning reach of the load screen's scan
void poseStageUnit(UnitStage &s, const Matrix3D &place, double travelled, float seconds, float aside, float reach)
{
	runGear(s, travelled);
	placeModel(s.unit, place);
	turnTurrets(s.unit, 0, seconds, STAGE_TURRET_REST + aside, reach);
	turnSkinBones(s.unit, seconds);
	if (s.riderBone > 0)
	{
		placeModel(s.rider, s.unit.parts[s.riderPart]->Get_Bone_Transform(s.riderBone));
		turnTurrets(s.rider, MAX_TURRETS, seconds, aside, reach);
	}
}

/// 0 to 1, always the same for one place's one turn
float skyChance(Int place, Int turn, Int which)
{
	UnsignedInt mixed = (UnsignedInt)place * 73856093u ^ (UnsignedInt)turn * 19349663u ^ (UnsignedInt)which * 83492791u;
	mixed = (mixed ^ (mixed >> 13)) * 1274126177u;
	return (float)((mixed ^ (mixed >> 16)) & 0xFFFF) / 65536.0f;
}

UnsignedInt mixTint(UnsignedInt from, UnsignedInt to, float share)
{
	UnsignedInt mixed = 0;
	for (Int shift = 0; shift < 32; shift += 8)
		mixed |= (UnsignedInt)WWMath::Lerp((float)(from >> shift & 0xFF), (float)(to >> shift & 0xFF), share) << shift;
	return mixed;
}

/// every cloud where the way has it now, from the far ones to the near, of those the height shows; sideways the
/// tangent of half the whole screen's view, past whose edges a cloud comes in and leaves
/// ponytail: no edge past SKY_WIDEST, where a cloud blown away from the eye would never reach it, so three
/// screens side by side see them come and go short of their ends
std::vector<SkyCloud> skyClouds(const StageRoad &road, const StageUnit &craft, const StageFlight &flight, const StageMoment &moment, const Vector3 &eye, float sideways, double secondsOpen)
{
	const Vector3 wind = craft.wind();
	const float SKY_WIDEST = 0.8f;
	sideways = WWMath::Min(sideways, SKY_WIDEST);
	const SkyLight &light = SKY_LIGHTS[moment.hour], &next = SKY_LIGHTS[(moment.hour + 1) % STAGE_HOURS];
	std::vector<SkyCloud> clouds;
	Int place = 0;
	for (size_t i = 0; i < sizeof(SKY_CLOUDS) / sizeof(SKY_CLOUDS[0]); ++i)
	{
		const SkyClouds &layer = SKY_CLOUDS[i];
		const float cover = layer.mist ? flight.veil * flight.above : flight.above;
		const float higher = layer.kind == SKY_SEA || layer.kind == SKY_HEAPS ? STAGE_FLIES_OVER - flight.height : 0.0f;
		UnsignedInt tints[2];
		for (Int end = 0; end < 2; ++end)
		{
			UnsignedInt tint = mixTint(light.tints[layer.kind][end], next.tints[layer.kind][end], moment.share);
			if (layer.kind == SKY_SEA)		// dark only from high over it: from among them they are heaps like the others
				tint = mixTint(tint, mixTint(light.tints[SKY_HEAPS][end], next.tints[SKY_HEAPS][end], moment.share),
					WWMath::Min(higher / (STAGE_FLIES_OVER - STAGE_FLIES_AMONG), 1.0f));
			tints[end] = mixTint(tint & 0x00FFFFFF, tint, cover);
		}
		for (Int row = 0; cover > 0.0f && row < layer.rows; ++row)
		{
			const float share = layer.rows > 1 ? (float)row / (float)(layer.rows - 1) : 0.0f;
			const float depth = 1.0f / WWMath::Lerp(1.0f / layer.nearest, 1.0f / layer.farthest, share);
			const float halfWide = WWMath::Lerp(layer.nearWide, layer.farWide, share) * STAGE_TAN_HALF_X * depth;
			const float edge = sideways * depth + halfWide * (1.0f + SKY_VARIES);
			const float period = 2.0f * edge / (wind.X - sideways * wind.Y) + layer.wait;		// of way
			const Int abreast = WWMath::Max((Int)ceilf(edge / (halfWide * layer.spacing)), 1);
			for (Int beside = 0; beside < abreast; ++beside, ++place)
			{
				const double turns = road.travelled / period + ((float)beside + 0.6f * skyChance(place, 0, 0)) / (float)abreast;
				const Int turn = (Int)turns;
				const float passed = (float)(turns - turn) * period;
				SkyCloud cloud;
				cloud.nearSide = layer.nearest < SKY_NEAR_SIDE;
				cloud.at = eye + wind * passed + Vector3(-edge,
					depth * (1.0f - 0.1f * skyChance(place, turn, 1)), higher + WWMath::Lerp(layer.low, layer.high, skyChance(place, turn, 2)));
				if (cloud.at.Y <= eye.Y)
					continue;		// past the eye while it waits for its next turn: the wind blows this way behind a unit seen from there
				cloud.halfWide = halfWide * (1.0f + SKY_VARIES * (2.0f * skyChance(place, turn, 3) - 1.0f));
				cloud.cell = layer.firstCell + (Int)(skyChance(place, turn, 4) * layer.cells);
				cloud.hour = UnitStage_hourBefore(road.daySeconds, passed / craft.speed, secondsOpen);
				const float ahead = cloud.at.Y - eye.Y;
				const UnsignedInt tint = mixTint(tints[0], tints[1], WWMath::Max(1.0f - SKY_FOOT / ahead, 0.0f));
				cloud.tint = mixTint(tint & 0x00FFFFFF, tint, WWMath::Min(ahead / SKY_MELTS, 1.0f));
				clouds.push_back(cloud);
			}
		}
	}
	std::sort(clouds.begin(), clouds.end());
	return clouds;
}

/// the stage's 2D over the whole screen: where a point of its world is, and how many pixels a unit is there
struct StageView
{
	const CameraClass *camera;
	Vector3 eye;
	float width, height;
	float scale;													// pixels a unit, a unit from the eye

	float pixelsAt(const Vector3 &at) const { return scale / (at.Y - eye.Y); }
	/// the tangent of half the whole screen's view, and a little more
	float sideways() const { return 1.05f * 0.5f * width / scale; }
};

/// what a camera of fitStage's sees, on a board that many pixels a unit of its 1920
StageView stageView(const CameraClass &camera, const LoadShowcaseCamera &fit, float width, float height, float boardScale)
{
	const StageView view = { &camera, Vector3(fit.eye[0], fit.eye[1], fit.eye[2]), width, height, boardScale * 960.0f / fit.tanHalfX };
	return view;
}

/// one of the cloud sheet's pictures, that far to either side of its middle
void addCloud(Render2DClass &draw, const Vector2 &middle, float halfWide, Int cell, const SkyLight &light, UnsignedInt tint)
{
	const float across = 0.5f / SKY_CELLS_ACROSS;
	const float left = (float)(cell % SKY_CELLS_ACROSS + (light.byDay ? SKY_CELLS_ACROSS : 0)) * across, right = left + across;
	const float top = (float)(cell / SKY_CELLS_ACROSS);
	const float *filled = SKY_CELL_FILLED[cell];
	draw.Add_Quad(RectClass(middle.X - halfWide, middle.Y + (filled[0] - 0.5f) * halfWide, middle.X + halfWide, middle.Y + (filled[1] - 0.5f) * halfWide),
		RectClass(light.mirrored ? right : left, (top + filled[0]) / SKY_CELLS_DOWN, light.mirrored ? left : right, (top + filled[1]) / SKY_CELLS_DOWN), tint);
}

void addSkyClouds(Render2DClass &draw, const StageView &view, const std::vector<SkyCloud> &clouds, Bool nearSide)
{
	for (size_t i = 0; i < clouds.size(); ++i)
	{
		const SkyCloud &cloud = clouds[i];
		if (cloud.nearSide != nearSide)
			continue;
		addCloud(draw, pixelOf(*view.camera, cloud.at, Vector2(view.width, view.height)), cloud.halfWide * view.pixelsAt(cloud.at), cloud.cell, SKY_LIGHTS[cloud.hour], cloud.tint);
	}
}

/// every prototype's name, in the order they were added, but for the first so many
std::vector<StringClass> prototypeNames(size_t after = 0)
{
	std::vector<StringClass> names;
	RenderObjIterator *it = W3DDisplay::m_assetManager->Create_Render_Obj_Iterator();
	for (it->First(); !it->Is_Done(); it->Next())
		names.push_back(StringClass(it->Current_Item_Name()));
	W3DDisplay::m_assetManager->Release_Render_Obj_Iterator(it);
	names.erase(names.begin(), names.begin() + after);
	return names;
}

/// a map loaded meanwhile may have purged some already, or stand on some, whose own instances keep them
void letPrototypesGo(std::vector<StringClass> &names)
{
	for (size_t i = 0; W3DDisplay::m_assetManager && i < names.size(); ++i)
		W3DDisplay::m_assetManager->Remove_Prototype(names[i]);
	names.clear();
}

/// the meshes a model shows in its finest level of detail.  A coarser one far off would be seen to change on the
/// way: a power mast's has no lattice, a palm's half a trunk
void addShownMeshes(std::vector<MeshClass *> &meshes, RenderObjClass *model)
{
	if (model->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		// what turns to the camera is a glow or a flash, and cannot be joined
		MeshModelClass *shape = ((MeshClass *)model)->Peek_Model();
		if (model->Is_Not_Hidden_At_All() && !shape->Get_Flag(MeshGeometryClass::ALIGNED) && !shape->Get_Flag(MeshGeometryClass::ORIENTED))
			meshes.push_back((MeshClass *)model);
	}
	else if (model->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		HLodClass *whole = (HLodClass *)model;
		const Int finest = whole->Get_LOD_Count() - 1;
		for (Int i = 0; i < whole->Get_Lod_Model_Count(finest); ++i)
			addShownMeshes(meshes, whole->Peek_Lod_Model(finest, i));
		for (Int i = 0; i < whole->Get_Additional_Model_Count(); ++i)
			addShownMeshes(meshes, whole->Peek_Additional_Model(i));
	}
}

/// as few models as those meshes can be drawn by, in the stage's haze: the game loads every mesh without it
std::vector<MeshModelClass *> joinMeshes(const std::vector<MeshClass *> &meshes)
{
	std::vector<std::vector<MeshClass *> > groups;
	std::vector<Int> vertices, triangles;
	for (size_t i = 0; i < meshes.size(); ++i)
	{
		const MeshModelClass *shape = meshes[i]->Peek_Model();
		size_t g = 0;
		while (g < groups.size() && (!shape->Can_Join(*groups[g][0]->Peek_Model())
			|| !UnitStage_fitsOneModel(vertices[g] + shape->Get_Vertex_Count(), triangles[g] + shape->Get_Polygon_Count(), shape->Get_Pass_Count())))
			++g;
		if (g == groups.size())
		{
			groups.push_back(std::vector<MeshClass *>());
			vertices.push_back(0);
			triangles.push_back(0);
		}
		groups[g].push_back(meshes[i]);
		vertices[g] += shape->Get_Vertex_Count();
		triangles[g] += shape->Get_Polygon_Count();
	}
	std::vector<MeshModelClass *> joined;
	for (size_t g = 0; g < groups.size(); ++g)
	{
		MeshModelClass *model = NEW_REF(MeshModelClass, ());
		model->Join(&groups[g][0], (Int)groups[g].size());
		for (Int pass = 0; pass < model->Get_Pass_Count(); ++pass)
		{
			const Bool several = model->Has_Shader_Array(pass);
			for (Int p = 0; p < (several ? model->Get_Polygon_Count() : 1); ++p)
			{
				ShaderClass shader = model->Get_Shader(p, pass);
				shader.Enable_Fog(model->Get_Name());
				if (several)
					model->Set_Shader(p, shader, pass);
				else
					model->Set_Single_Shader(shader, pass);
			}
		}
		joined.push_back(model);
	}
	return joined;
}

/// while one stands a new model leaves its sheets unread: the first draw with one reads it, or the loader's own
/// thread ahead of that.  A house has a dozen sheets for the four or five it shows
struct SheetsLater
{
	const bool was;
	SheetsLater() : was(WW3D::Get_Thumbnail_Enabled()) { WW3D::Set_Thumbnail_Enabled(true); }
	~SheetsLater() { WW3D::Set_Thumbnail_Enabled(was); }
};

/// a kind as this visit shows it, out of its template or its bare model.  What the asset manager loaded for it
/// goes again at once
StageModel loadStageModel(const char *name, const AsciiString &states, Color house)
{
	const SheetsLater later;
	const size_t prototypesBefore = prototypeNames().size();
	PreviewModel made;
	if (TheThingFactory->findTemplate(name, FALSE))
		made = makeModel(name, states, 0, house);
	else if (RenderObjClass *bare = W3DDisplay::m_assetManager->Create_Render_Obj(name))
	{
		made.parts.push_back(bare);
		made.offsets.push_back(Vector3(0, 0, 0));
	}
	else
		DEBUG_LOG(("UNITSTAGE: no template and no model '%s'\n", name));
	placeModel(made, Matrix3D(true));

	StageModel model;
	std::vector<MeshClass *> meshes;
	for (size_t p = 0; p < made.parts.size(); ++p)
	{
		made.parts[p]->Update_Sub_Object_Transforms();
		addShownMeshes(meshes, made.parts[p]);
	}
	for (size_t i = 0; i < meshes.size(); ++i)
	{
		MaterialInfoClass *drawnWith = meshes[i]->Get_Material_Info();
		for (Int t = 0; t < drawnWith->Texture_Count(); ++t)
			if (std::find(model.sheets.begin(), model.sheets.end(), drawnWith->Peek_Texture(t)) == model.sheets.end())
				model.sheets.push_back(drawnWith->Peek_Texture(t));
		REF_PTR_RELEASE(drawnWith);
	}
	model.shapes = joinMeshes(meshes);

	model.foot = 1e9f;
	for (size_t i = 0; i < model.shapes.size(); ++i)
	{
		AABoxClass box;
		model.shapes[i]->Get_Bounding_Box(&box);
		model.reach = WWMath::Max(model.reach, WWMath::Max(fabsf(box.Center.X) + box.Extent.X, fabsf(box.Center.Y) + box.Extent.Y));
		model.foot = WWMath::Min(model.foot, box.Center.Z - box.Extent.Z);
	}
	model.foot = model.shapes.empty() ? 0.0f : WWMath::Max(model.foot, 0.0f);
	releaseModel(made);
	std::vector<StringClass> loaded = prototypeNames(prototypesBefore);
	letPrototypesGo(loaded);
	return model;
}

StageSprites::StageSprites(const char *sheet, Int most, Bool glows) : DynamicMeshClass(2 * most, 4 * most)
{
	ShaderClass shader = glows ? ShaderClass::_PresetAdditiveSpriteShader : ShaderClass::_PresetAlphaSpriteShader;
	shader.Set_Primary_Gradient(ShaderClass::GRADIENT_MODULATE2X);		// a grey sheet can come out white
	shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	shader.Set_Fog_Func(glows ? ShaderClass::FOG_SCALE_FRAGMENT : ShaderClass::FOG_ENABLE);
	Model->Set_Single_Shader(shader);
	VertexMaterialClass *lit = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Model->Set_Single_Material(lit);
	REF_PTR_RELEASE(lit);
	TextureClass *texture = W3DDisplay::m_assetManager->Get_Texture(sheet);
	Model->Set_Single_Texture(texture);
	REF_PTR_RELEASE(texture);
	Set_Sort_Level(SORT_LEVEL_BIN3);
	TriIndex *triangle = Model->Get_Non_Const_Polygon_Array();
	for (Int i = 0; i < most; ++i)
	{
		const UnsignedShort corner = (UnsignedShort)(4 * i);
		*triangle++ = TriIndex(corner, corner + 1, corner + 2);
		*triangle++ = TriIndex(corner, corner + 2, corner + 3);
	}
}

void StageSprites::begin()
{
	PolyCount = VertCount = 0;
}

void StageSprites::add(const Vector3 &middle, const Vector3 &right, const Vector3 &up, const RectClass &cell, UnsignedInt colour, UnsignedInt foot)
{
	if (VertCount == Model->Get_Vertex_Count())
		return;
	Vector3 *at = Model->Get_Vertex_Array() + VertCount;
	Vector2 *uv = Model->Get_UV_Array(0) + VertCount;
	at[0] = middle - right + up;
	at[1] = middle - right - up;
	at[2] = middle + right - up;
	at[3] = middle + right + up;
	uv[0].Set(cell.Left, cell.Top);
	uv[1].Set(cell.Left, cell.Bottom);
	uv[2].Set(cell.Right, cell.Bottom);
	uv[3].Set(cell.Right, cell.Top);
	unsigned *corner = Model->Get_Color_Array(0) + VertCount;
	corner[0] = corner[3] = colour;
	corner[1] = corner[2] = foot;
	VertCount += 4;
	PolyCount += 2;
}

void StageSprites::end()
{
	Model->Set_Counts(PolyCount, VertCount);
	Invalidate_Cached_Bounding_Volumes();
}

StageGround::StageGround(TextureClass *sheet) : DynamicMeshClass(2 * (LAND_ROWS - 1) * (LAND_COLUMNS - 1), LAND_ROWS * LAND_COLUMNS)
{
	PolyCount = Model->Get_Polygon_Count();
	VertCount = Model->Get_Vertex_Count();
	Model->Set_Counts(PolyCount, VertCount);
	ShaderClass shader = ShaderClass::_PresetOpaqueShader;
	shader.Set_Fog_Func(ShaderClass::FOG_ENABLE);
	Model->Set_Single_Shader(shader);
	VertexMaterialClass *lit = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Model->Set_Single_Material(lit);
	REF_PTR_RELEASE(lit);
	Model->Set_Single_Texture(sheet);
	TriIndex *triangle = Model->Get_Non_Const_Polygon_Array();
	for (Int row = 0; row + 1 < LAND_ROWS; ++row)
	{
		for (Int column = 0; column + 1 < LAND_COLUMNS; ++column)
		{
			const UnsignedShort corner = (UnsignedShort)(row * LAND_COLUMNS + column);
			const UnsignedShort across = corner + LAND_COLUMNS;
			*triangle++ = TriIndex(corner, corner + 1, across + 1);
			*triangle++ = TriIndex(corner, across + 1, across);
		}
	}
}

/// the net over the land as the way lies now, in the look's light, which it takes a corner at a time
void StageGround::cover(const StageLand &land, const StageLie &lie, const StageLook &look)
{
	Vector3 *at = Model->Get_Vertex_Array();
	Vector2 *uv = Model->Get_UV_Array(0);
	unsigned *colour = Model->Get_Color_Array(0);
	const float turnedX = cosf(LAND_ASKEW), turnedY = sinf(LAND_ASKEW);
	// the sheet's own start in double: hours on the way leave a float too coarse for it
	const float startU = (float)fmod(turnedX * lie.travelled, (double)LAND_TILE);
	const float startV = (float)fmod(-turnedY * lie.travelled, (double)LAND_TILE);
	const float nearest = land.clearing > 0.0f ? WWMath::Max(lie.nearest * lie.high, 0.01f) : lie.nearest * lie.high;
	const float farther = powf(lie.farther * STAGE_GONE / nearest, 1.0f / (LAND_ROWS - 1));
	std::vector<float> patches(VertCount);
	float depth = nearest;
	for (Int row = 0, v = 0; row < LAND_ROWS; ++row, depth *= farther)
	{
		for (Int column = 0; column < LAND_COLUMNS; ++column, ++v)
		{
			const float x = lie.eye.X + (2.0f * column / (LAND_COLUMNS - 1) - 1.0f) * (lie.sight.edge * depth + LAND_SPARE);
			const float y = lie.eye.Y + depth;
			double along;
			float across;
			lie.toWay(x, y, &along, &across);
			const float passed = (float)(along - lie.travelled);
			at[v].Set(x, y, lie.onStage(land.height(along, across), depth));
			uv[v].Set((startU + turnedX * passed + turnedY * across) / LAND_TILE, (startV - turnedY * passed + turnedX * across) / LAND_TILE);
			patches[v] = land.tint(along, across);
		}
	}

	const Real *const lights[] = { look.sun, look.fill, look.edge };
	const Real *const from[] = { look.sunFrom, look.fillFrom, look.edgeFrom };
	Vector3 toward[3];
	for (Int l = 0; l < 3; ++l)
	{
		toward[l].Set(from[l][0], from[l][1], from[l][2]);
		toward[l].Normalize();
	}
	for (Int row = 0, v = 0; row < LAND_ROWS; ++row)
	{
		for (Int column = 0; column < LAND_COLUMNS; ++column, ++v)
		{
			const Vector3 right = at[column + 1 < LAND_COLUMNS ? v + 1 : v] - at[column > 0 ? v - 1 : v];
			const Vector3 away = at[row + 1 < LAND_ROWS ? v + LAND_COLUMNS : v] - at[row > 0 ? v - LAND_COLUMNS : v];
			Vector3 up;
			Vector3::Cross_Product(right, away, &up);
			up.Normalize();
			float falls[3];
			for (Int l = 0; l < 3; ++l)
				falls[l] = WWMath::Max(Vector3::Dot_Product(up, toward[l]), 0.0f);
			UnsignedInt whole = 0xFF;
			for (Int c = 0; c < 3; ++c)
			{
				const float light = WWMath::Min(look.ambient[c] + falls[0] * lights[0][c] + falls[1] * lights[1][c] + falls[2] * lights[2][c], 1.0f);
				whole = whole << 8 | (UnsignedInt)(255.0f * WWMath::Min(light * look.ground[c] * patches[v], 1.0f));
			}
			colour[v] = whole;
		}
	}
	Invalidate_Cached_Bounding_Volumes();
}

void undressStanding(UnitStage &s, StageStanding &standing)
{
	for (size_t i = 0; i < standing.meshes.size(); ++i)
	{
		s.set.scene->Remove_Render_Object(standing.meshes[i]);
		REF_PTR_RELEASE(standing.meshes[i]);
	}
	standing.meshes.clear();
}

/// a thing by the way as its kind looks in the light it stands in
void dressStanding(UnitStage &s, StageStanding &standing)
{
	const std::vector<MeshModelClass *> &shapes = s.road->stock[standing.thing.stock].by[standing.lit].shapes;
	for (size_t i = 0; i < shapes.size(); ++i)
	{
		MeshClass *mesh = NEW_REF(MeshClass, ());
		mesh->Set_Model(shapes[i]);
		s.set.scene->Add_Render_Object(mesh);
		standing.meshes.push_back(mesh);
	}
}

/// the light one of the visit's kinds is needed in: its windows' own, where it has any, at night
Bool lightOf(const StageRoad &road, size_t kind, Bool night)
{
	return night && STAGE_KINDS[road.kinds[kind]].pool <= STAGE_TOWER;
}

/// leaves are painted so bright that they would outshine the unit: held back, on materials of their own
void holdLeaves(StageModel &model)
{
	const Vector3 LEAVES(0.70f, 0.67f, 0.68f);
	for (size_t m = 0; m < model.shapes.size(); ++m)
	{
		MeshModelClass *mesh = model.shapes[m];
		const Int count = mesh->Has_Material_Array(0) ? mesh->Get_Vertex_Count() : 1;
		for (Int v = 0; v < count; ++v)
		{
			VertexMaterialClass *painted = mesh->Peek_Material(v);
			Vector3 colour;
			painted->Get_Diffuse(&colour);
			if (colour == LEAVES)
				continue;
			VertexMaterialClass *held = NEW_REF(VertexMaterialClass, (*painted));
			held->Set_Ambient(LEAVES);
			held->Set_Diffuse(LEAVES);
			mesh->Replace_VertexMaterial(painted, held);
			REF_PTR_RELEASE(held);
		}
	}
}

/// the conditions a building stands in there
const char *weatheredStates(const StageRoad &road, Bool lit)
{
	const Bool snow = road.climate == STAGE_SNOW;
	return lit ? (snow ? "NIGHT SNOW" : "NIGHT") : snow ? "SNOW" : "";
}

/// one of the visit's kinds, loaded but for its sheets
StageModel loadKind(const StageRoad &road, size_t kind, Bool lit)
{
	const StageKind &loaded = STAGE_KINDS[road.kinds[kind]];
	StageModel model = loadStageModel(loaded.name, weatheredStates(road, lit), road.house);
	if (lit && model.shapes.empty())
		return loadKind(road, kind, FALSE);		// Chalet2's night in the snow was never made: the house went at dusk
	if (loaded.pool >= STAGE_TREE && loaded.pool <= STAGE_TUFT)
		holdLeaves(model);
	return model;
}

/// that kind may stand by the way from now on, in that light
void stockKind(StageRoad &road, size_t kind, Bool lit, const StageModel &model)
{
	if (kind == road.stock.size())
	{
		const StageStock laid = { STAGE_KINDS[road.kinds[kind]].pool, model.reach };
		road.stock.push_back(StageStocked());
		road.way.add(laid);
	}
	road.stock[kind].by[lit] = model;
	road.stock[kind].has[lit] = TRUE;
}

/// the loader's own thread reads what of its sheets nothing has yet
void readSheets(const StageModel &model)
{
	for (size_t i = 0; i < model.sheets.size(); ++i)
		TextureLoader::Request_Background_Loading(model.sheets[i]);
}

/// the kinds the first picture did without, one after the other while the first ones go by, and then what
/// all of them look like in the light that comes
void bringNextKind(StageRoad &road, double step, Bool night)
{
	road.sinceLast += step;
	if (!road.isComing)
	{
		if (road.sinceLast < STAGE_KIND_EVERY)
			return;
		size_t kind = 0;
		while (kind < road.stock.size() && (road.stock.size() < road.kinds.size() || road.stock[kind].has[lightOf(road, kind, night)]))
			++kind;
		if (kind == road.kinds.size())
			return;
		road.comingKind = kind;
		road.comingLit = lightOf(road, kind, night);
		road.coming = loadKind(road, kind, road.comingLit);
		readSheets(road.coming);
		road.isComing = TRUE;
	}
	for (size_t i = 0; i < road.coming.sheets.size(); ++i)
		if (!road.coming.sheets[i]->Is_Initialized())
			return;
	stockKind(road, road.comingKind, road.comingLit, road.coming);
	road.coming = StageModel();
	road.isComing = FALSE;
	road.sinceLast = 0.0;
}

void releaseStageModel(StageModel &model)
{
	for (size_t m = 0; m < model.shapes.size(); ++m)
		REF_PTR_RELEASE(model.shapes[m]);
}

StageMoment stageMoment(const StageRoad &road)
{
	return UnitStage_moment(road.climate, road.weather, road.daySeconds);
}

/// whether it is night now, or is getting to be
Bool isNightNear(const StageMoment &moment)
{
	return (moment.share > 0.0f ? (moment.hour + 1) % STAGE_HOURS : moment.hour) == STAGE_NIGHT;
}

/// one more sheet of sprites in the stage's air
StageSprites *hangSprites(StageRoad &road, const char *sheet, Int most, Bool glows)
{
	StageSprites *sprites = NEW_REF(StageSprites, (sheet, most, glows));
	road.hung.push_back(sprites);
	return sprites;
}

/// what so many aircraft leave in the air
void hangExhaust(StageRoad &road, Int crafts)
{
	const Int WINGTIPS = 2, ENGINES = 2;
	road.vapour = hangSprites(road, "exjetsmoke.tga", crafts * WINGTIPS * SKY_VAPOUR_STEPS, FALSE);
	road.glare = hangSprites(road, "exlnzflar2.tga", crafts * ENGINES, TRUE);
	road.flame = hangSprites(road, "excontrail.tga", crafts * ENGINES * SKY_FLAME_STEPS, TRUE);
	road.sparks = hangSprites(road, "EXFuzzyDot.tga", crafts * ENGINES * SKY_SPARKS, TRUE);
}

/// the visit's way: its kinds drawn and the first of them loaded, nothing laid yet
void openRoad(UnitStage &s, Int base)
{
	StageDice visit(Clock_Milliseconds());
	Int climate = visit.below(STAGE_CLIMATES);
	s.road = new StageRoad(climate, STAGE_SIDES[base].house, visit.state);
	StageRoad &road = *s.road;
	// the first visit in the dusk the stage is known by, the others at any hour
	static Bool visited = FALSE;
	road.daySeconds = visit.between(0.0f, visited ? STAGE_HOURS * (STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES) : 0.5f * STAGE_HOUR_HOLDS);
	visited = TRUE;
	road.weather = UnitStage_weather(climate, visit);
	size_t first;
	road.kinds = UnitStage_kinds(climate, base, road.dice, &first);
	const Bool night = isNightNear(stageMoment(road));
	for (size_t kind = 0; kind < first; ++kind)
	{
		const Bool lit = lightOf(road, kind, night);
		stockKind(road, kind, lit, loadKind(road, kind, lit));
	}
	TextureClass *sheet = W3DDisplay::m_assetManager->Get_Texture(LAND_SHEETS[climate]);
	road.ground = NEW_REF(StageGround, (sheet));
	road.hung.push_back(road.ground);
	REF_PTR_RELEASE(sheet);
	for (size_t i = 0; i < sizeof(STAGE_FALLS_BY) / sizeof(STAGE_FALLS_BY[0]); ++i)
	{
		const StageFall &fall = STAGE_FALLS_BY[i];
		if (fall.weather != road.weather)
			continue;
		StageAir air;
		air.fall = &fall;
		air.sprites = hangSprites(road, fall.sheet, fall.count, FALSE);
		for (Int drop = 0; drop < fall.count; ++drop)
		{
			const float across = visit.roll(), deep = visit.roll();
			air.scattered.push_back(Vector3(across, deep, visit.roll()));
		}
		road.air.push_back(air);
	}
	road.dust = hangSprites(road, DUST_ART, 2 * DUST_PUFFS, FALSE);
	road.shade = hangSprites(road, "Shadow.tga", 1, FALSE);
	road.shade->Set_Sort_Level(SORT_LEVEL_BIN1);		// under the dust
	road.lamps = hangSprites(road, "EXFuzzyDot.tga", LAMPS_MOST, TRUE);
	hangExhaust(road, 1);
	road.fire = hangSprites(road, "ReforgedFireLoop.tga", JET_PUFFS, TRUE);
	road.greyFire = hangSprites(road, "ReforgedAbilityFlame.tga", JET_PUFFS, TRUE);
	road.flownSeconds = visit.between(0.0f, STAGE_ROUND_MOST);
}

/// no land in the picture: nothing stands by the way any more, and what comes up under the next clouds is new
void leaveLand(UnitStage &s)
{
	StageRoad &road = *s.road;
	for (size_t i = 0; i < road.standing.size(); ++i)
		undressStanding(s, road.standing[i]);
	road.standing.clear();
	road.way.leave();
	s.set.scene->lamps.clear();
}

void closeRoad(UnitStage &s)
{
	if (s.road == NULL)
		return;
	leaveLand(s);
	for (size_t i = 0; i < s.road->stock.size(); ++i)
	{
		releaseStageModel(s.road->stock[i].by[FALSE]);
		releaseStageModel(s.road->stock[i].by[TRUE]);
	}
	releaseStageModel(s.road->coming);
	for (size_t i = 0; i < s.road->hung.size(); ++i)
	{
		s.set.scene->Remove_Render_Object(s.road->hung[i]);
		REF_PTR_RELEASE(s.road->hung[i]);
	}
	delete s.road;
	s.road = NULL;
}

/// a large building pushes the eye back, and the land's depths with it
float landFarther(const StageUnit &s)
{
	return s.stands ? WWMath::Max(-s.camera.eye[1] / ROUND_DISTANCE, 1.0f) : 1.0f;
}

/// how the way lies under the unit now, for a picture that wide: sideways the tangent of half its view, height an
/// aircraft's over it
StageLie lieOf(const UnitStage &s, float sideways, float height)
{
	const StageRoad &road = *s.road;
	const Vector3 eye(s.camera.eye[0], s.camera.eye[1], s.camera.eye[2]);
	// a small unit is seen from close by and the way comes with the eye; a large one only pushes the eye back
	const Vector3 back = s.stands ? Vector3(0.0f, 0.0f, 0.0f) : Vector3(eye.X, WWMath::Max(eye.Y + STAGE_DISTANCE, 0.0f), 0.0f);
	StageLie lie = { road.travelled, road.foregroundTravelled, eye, back, s.stands ? 1.0f : WWMath::Min(-eye.Y / STAGE_DISTANCE, 1.0f), height, eye.Z + height,
		StageSight(s.flies ? s.turn : STAGE_TURN + s.round, 0.0f, eye.Y - back.Y, sideways), landFarther(s), s.stands ? ROUND_NEAREST : LAND_NEAREST };
	if (s.flies)
		return lie;
	double along;
	float across;
	lie.toWay(0.0f, 0.0f, &along, &across);
	lie.level = road.land.height(along, across);
	return lie;
}

/// what a sprite out of a sheet that bright needs to show in that colour
UnsignedInt spriteColour(const Real colour[3], float sheet, float alpha)
{
	const float half = 0.5f / sheet;
	return DX8Wrapper::Convert_Color_Clamp(Vector4(half * colour[0], half * colour[1], half * colour[2], alpha));
}

/// one of the dust sheet's puffs, out of the rows and columns where they are full
RectClass puffCell(StageDice &dice)
{
	const Int SHEET_CELLS = 8, FIRST_COLUMN = 2;
	const float column = (float)(FIRST_COLUMN + dice.below(SHEET_CELLS - FIRST_COLUMN)), row = (float)(1 + 2 * dice.below(SHEET_CELLS / 2));
	return RectClass(column / SHEET_CELLS, row / SHEET_CELLS, (column + 1.0f) / SHEET_CELLS, (row + 1.0f) / SHEET_CELLS);
}

/// where an aircraft's wing tips and burning engines are on it, whose model stands at the origin
void findTipsAndEngines(StageUnit &s)
{
	static const char *const TIPS[] = { "WINGTIP01", "WINGTIP02" };
	static const char *const ENGINES[] = { "ENGINE01", "ENGINE02" };
	for (Int i = 0; i < 2; ++i)
	{
		const Int tip = s.unit.parts[0]->Get_Bone_Index(TIPS[i]);
		if (tip > 0)
			s.wingtips.push_back(s.unit.parts[0]->Get_Bone_Transform(tip).Get_Translation());
		const Int engine = s.unit.parts[0]->Get_Bone_Index(ENGINES[i]);
		if (engine > 0 && s.unit.rotors.empty())		// a propeller burns nothing behind it
			s.engines.push_back(s.unit.parts[0]->Get_Bone_Transform(engine).Get_Translation());
	}
}

/// where what left a point of an aircraft's own that long ago has been blown to
Vector3 blownFrom(const StageUnit &s, const Vector3 &own, float seconds, float age)
{
	return flightPoint(s, seconds - age, own) + s.wind() * (age * s.speed);
}

/// a ribbon of what a point of an aircraft's own has let go for so long, turned to the eye, its sheet that many
/// times along it; halfWide and colour say how it looks at a share of the way to its end
template <class HalfWide, class Colour>
void layRibbon(StageSprites &ribbon, const StageUnit &s, const Vector3 &own, const Vector3 &eye, float seconds, float lasts, Int steps, Int sheets, HalfWide halfWide, Colour colour)
{
	Vector3 was(0.0f, 0.0f, 0.0f);
	UnsignedInt wasColour = 0;
	for (Int step = 0; step <= steps; ++step)
	{
		const float share = (float)step / steps;
		const Vector3 at = blownFrom(s, own, seconds, share * lasts);
		const UnsignedInt isColour = colour(share);
		if (step > 0)
		{
			const Vector3 middle = 0.5f * (was + at), up = 0.5f * (was - at);
			Vector3 right;
			Vector3::Cross_Product(up, middle - eye, &right);
			right.Normalize();
			const float sheetStep = (float)sheets / steps;
			ribbon.add(middle, right * halfWide(share), up, RectClass(0.0f, (step - 1) * sheetStep, 1.0f, step * sheetStep), wasColour, isColour);
		}
		was = at;
		wasColour = isColour;
	}
}

/// the thread of vapour off each wing tip
void trailVapour(StageSprites &vapour, const StageUnit &s, const Vector3 &eye, const Real haze[3], float seconds)
{
	const float THICKEST = 0.59f;
	for (size_t t = 0; t < s.wingtips.size(); ++t)
		layRibbon(vapour, s, s.wingtips[t], eye, seconds, SKY_VAPOUR_SECONDS, SKY_VAPOUR_STEPS, SKY_VAPOUR_STEPS,
			[](float share) { return 0.12f + 1.1f * share; },
			[&](float share) { return spriteColour(haze, SKY_VAPOUR_HAZE, THICKEST * (1.0f - share) * (1.0f - share)); });
}

/// a particle's colour that far through its life, which its last colour key ends, in an ability skin's Tint, out of a sheet that bright
UnsignedInt burntColour(const ParticleSystemTemplate &burnt, float share, Int abilitySkin = 0, float sheet = 1.0f)
{
	const RGBColorKeyframe *keys = burnt.getColorKeys();
	Int last = 0;
	while (last + 1 < MAX_KEYFRAMES && keys[last + 1].frame.raw() > keys[last].frame.raw())
		++last;
	const float frame = share * keys[last].frame.raw();
	Int next = 0;
	while (next < last && keys[next].frame.raw() < frame)
		++next;
	const RGBColorKeyframe &from = keys[next > 0 ? next - 1 : 0], &to = keys[next];
	const float between = next > 0 ? (frame - from.frame.raw()) / (float)(to.frame.raw() - from.frame.raw()) : 0.0f;
	const RGBColor own = { WWMath::Lerp(from.color.red, to.color.red, between), WWMath::Lerp(from.color.green, to.color.green, between), WWMath::Lerp(from.color.blue, to.color.blue, between) };
	const RGBColor burning = TankSkin_tinted(abilitySkin, own);
	const Real colour[3] = { burning.red, burning.green, burning.blue };
	return spriteColour(colour, sheet, 1.0f);
}

/// what the unit's engines burn in the state it stands in, the engine skin's effect in the place of its own
StageBurner burnerOf(const PreviewModel &unit, Int engineSkin)
{
	StageBurner burner;
	for (size_t d = 0; d < unit.draws.size(); ++d)
	{
		const W3DModelDrawModuleData *draw = unit.draws[d].thing->getDrawModuleInfo().getNthData(unit.draws[d].module)->getAsW3DModelDrawModuleData();
		const std::vector<ParticleSysBoneInfo> &bones = draw->findBestInfo(conditionsOf(unit.state))->m_particleSysBones;
		for (size_t b = 0; b < bones.size(); ++b)
		{
			const Bool isEngine = bones[b].boneName.startsWithNoCase("ENGINE") || bones[b].boneName.startsWithNoCase("EXHAUST");
			if (!isEngine || bones[b].particleSystemTemplate == NULL)
				continue;
			const char *inItsPlace = TankSkin_replacementParticles(engineSkin, bones[b].particleSystemTemplate->getName());
			burner.glare = inItsPlace ? TheParticleSystemManager->findTemplate(inItsPlace) : bones[b].particleSystemTemplate;
			const ParticleSystemTemplate *brought = burner.glare ? TheParticleSystemManager->findTemplate(burner.glare->getSlaveSystemName()) : NULL;
			if (brought && brought->isStreak())
			{
				burner.flame = brought;
				burner.sparks = TheParticleSystemManager->findTemplate(brought->getSlaveSystemName());
			}
			return burner;
		}
	}
	return burner;
}

/// the glare in each engine that burns, the flame behind it and what flies along that: sparks thrown to its sides,
/// or knots of light that stay in it where they are not
void burnEngines(StageRoad &road, const StageUnit &s, const Vector3 &eye, float seconds)
{
	const Real WHITE[3] = { 1.0f, 1.0f, 1.0f };
	const float GLARE_BRIGHTEST = 1.0f / 3.0f;		// of its life
	const RectClass whole(0.0f, 0.0f, 1.0f, 1.0f);
	const StageBurner &burner = s.burner;
	for (size_t i = 0; i < s.engines.size(); ++i)
	{
		const float flicker = 1.0f + 0.12f * sinf(seconds * 53.0f + (float)i);
		const float half = SKY_BURNER * flicker;
		road.glare->add(flightPoint(s, seconds, s.engines[i]), Vector3(half, 0.0f, 0.0f), Vector3(0.0f, 0.0f, half), whole,
			burner.glare ? burntColour(*burner.glare, GLARE_BRIGHTEST) : spriteColour(WHITE, 1.0f, 1.0f));
		if (burner.flame)
			layRibbon(*road.flame, s, s.engines[i], eye, seconds, SKY_FLAME_SECONDS, SKY_FLAME_STEPS, 1,
				[&](float share) { return SKY_FLAME_HALF_WIDE * flicker * (1.0f - 0.8f * share); },
				[&](float share) { return burntColour(*burner.flame, share); });
		if (burner.sparks == NULL)
			continue;
		const float thrown = burner.sparks->getFarthestThrow();
		const float lasts = thrown > 0.0f ? SKY_FLAME_SECONDS * SKY_SPARKS_FARTHER : SKY_FLAME_SECONDS;
		for (Int spark = 0; spark < SKY_SPARKS; ++spark)
		{
			const float turns = (spark + 0.5f) / SKY_SPARKS + (thrown > 0.0f ? seconds / lasts : 0.0f);
			const Int turn = (Int)turns, place = (Int)i * SKY_SPARKS + spark;
			const float share = turns - turn;
			const float off = thrown * share;
			const Vector3 at = blownFrom(s, s.engines[i], seconds, share * lasts)
				+ Vector3(off * (2.0f * skyChance(place, turn, 0) - 1.0f), 0.0f, off * (2.0f * skyChance(place, turn, 1) - 1.0f));
			const float wide = 0.5f * burner.sparks->getLargestStartSize() * flicker * (1.0f - 0.6f * share);
			road.sparks->add(at, Vector3(wide, 0.0f, 0.0f), Vector3(0.0f, 0.0f, wide), whole, burntColour(*burner.sparks, share));
		}
	}
}

/// an aircraft just made: where it trails its vapour and burns, and what, the engine skin's effect on it
void fitEngines(StageUnit &s, Int engineSkin)
{
	placeModel(s.unit, Matrix3D(true));
	findTipsAndEngines(s);
	s.engineSkin = engineSkin;
	s.burner = burnerOf(s.unit, engineSkin);
	const std::vector<AsciiString> &putOut = TankSkin_hiddenParts(engineSkin);
	for (size_t i = 0; i < putOut.size(); ++i)
		hideShowSubObject(s.unit.parts[0], putOut[i].str(), TRUE);
}

/// the gun an ability is shown from: the first bone the unit's weapons play their fire at
void findMuzzle(StageUnit &s)
{
	for (size_t d = 0; d < s.unit.draws.size(); ++d)
	{
		const W3DModelDrawModuleData *draw = s.unit.draws[d].thing->getDrawModuleInfo().getNthData(s.unit.draws[d].module)->getAsW3DModelDrawModuleData();
		const ModelConditionInfo *state = draw->findBestInfo(conditionsOf(s.unit.state));
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			AsciiString bone = state->m_weaponFireFXBoneName[slot];
			if (bone.isEmpty())
				continue;
			s.muzzlePart = d;
			s.muzzleBone = s.unit.parts[d]->Get_Bone_Index(bone.str());
			if (s.muzzleBone > 0)
				return;
			bone.concat("01");
			s.muzzleBone = s.unit.parts[d]->Get_Bone_Index(bone.str());
			if (s.muzzleBone > 0)
				return;
		}
	}
}

/// the fire out of the gun whose ability is shown, each flame of it a run of the sheet's frames
void spitFire(StageRoad &road, const StageUnit &s, float seconds)
{
	const Int SHEET_CELLS = 8, FRAMES = SHEET_CELLS * SHEET_CELLS, FRAMES_A_SECOND = 24;
	road.fire->begin();
	road.greyFire->begin();
	if (s.jet)
	{
		StageSprites &fire = s.abilitySkin != 0 ? *road.greyFire : *road.fire;
		const Matrix3D muzzle = s.unit.parts[s.muzzlePart]->Get_Bone_Transform(s.muzzleBone);
		for (Int puff = 0; puff < JET_PUFFS; ++puff)
		{
			const float turns = (puff + 0.5f) / JET_PUFFS + seconds / JET_SECONDS;
			const Int turn = (Int)turns;
			const float share = turns - turn, way = share * (1.6f - 0.6f * share);		// it slows
			const float wide = JET_HALF_WIDE * (0.12f + 0.88f * way) * (0.8f + 0.4f * skyChance(puff, turn, 0));
			const float apart = JET_REACH * (1.6f - 1.2f * share) / JET_PUFFS, layers = 2.0f * wide / apart;
			const float strays = 0.35f * wide;
			const Vector3 at = muzzle.Get_Translation() + muzzle.Get_X_Vector() * (JET_REACH * way)
				+ Vector3(strays * (2.0f * skyChance(puff, turn, 1) - 1.0f), 0.0f, strays * (2.0f * skyChance(puff, turn, 2) - 1.0f) + JET_RISE * share * share);
			const float lean = WWMATH_PI * (2.0f * skyChance(puff, turn, 3) - 1.0f);
			const Vector3 right(wide * cosf(lean), 0.0f, wide * sinf(lean)), up(-wide * sinf(lean), 0.0f, wide * cosf(lean));
			const Int frame = ((Int)(FRAMES * skyChance(puff, turn, 4)) + (Int)(share * JET_SECONDS * FRAMES_A_SECOND)) % FRAMES;
			const float column = (float)(frame % SHEET_CELLS), row = (float)(frame / SHEET_CELLS);
			fire.add(at, right, up, RectClass(column / SHEET_CELLS, row / SHEET_CELLS, (column + 1.0f) / SHEET_CELLS, (row + 1.0f) / SHEET_CELLS),
				burntColour(*s.jet, JET_BORN + (1.0f - JET_BORN) * share, s.abilitySkin, max(1.0f, layers / JET_LAYERS)));
		}
	}
	road.fire->end();
	road.greyFire->end();
}

/// what the aircraft on the stage leave in the air, laid anew
void beginExhaust(StageRoad &road)
{
	StageSprites *const all[] = { road.vapour, road.glare, road.flame, road.sparks };
	for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i)
		all[i]->begin();
}

void endExhaust(StageRoad &road)
{
	StageSprites *const all[] = { road.vapour, road.glare, road.flame, road.sparks };
	for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i)
		all[i]->end();
}

/// the weather's drops, flakes or sand between the eye and what is behind the unit, as much of it as cover
void fillAir(StageRoad &road, const StageLie &lie, const StageLook &look, float speed, double seconds, float cover)
{
	const float SHUTTER = 1.0f / 120.0f;		// a flake that goes fast is seen as the streak it draws in that time
	const Vector3 box(2.0f * lie.sight.edge * FALLS_TO, FALLS_TO - FALLS_FROM, (FALLS_HIGH - FALLS_LOW) * FALLS_TO);
	const Vector3 corner(lie.eye.X - 0.5f * box.X, lie.eye.Y + FALLS_FROM, lie.eye.Z + FALLS_LOW * FALLS_TO);
	const float light = WWMath::Min(0.5f + 0.75f * stageGrey(look.haze), 1.0f);
	for (size_t i = 0; i < road.air.size(); ++i)
	{
		const StageAir &air = road.air[i];
		const StageFall &fall = *air.fall;
		StageSprites &sprites = *air.sprites;
		sprites.Set_Hidden(cover <= 0.0f);
		if (cover <= 0.0f)
			continue;
		const Real tint[3] = { light * fall.colour[0], light * fall.colour[1], light * fall.colour[2] };
		// the air stays over the land, which goes back under the unit
		const Vector3 land(lie.sight.back[0], lie.sight.back[1], 0.0f);
		Vector3 moved;
		for (Int c = 0; c < 3; ++c)
			moved[c] = (float)fmod((fall.way[c] * seconds + land[c] * road.travelled) / box[c], 1.0);
		Vector3 up = fall.way + land * speed, right;
		const float halfLong = WWMath::Max(fall.halfLong, 0.5f * SHUTTER * up.Length());
		const float thinned = cover * fall.cover * fall.halfLong / halfLong;		// it shows no more of itself for being drawn out
		up.Normalize();
		Vector3::Cross_Product(up, Vector3(0.0f, 1.0f, 0.0f), &right);
		right.Normalize();
		up *= halfLong;
		right *= fall.halfWide;
		sprites.begin();
		for (size_t drop = 0; drop < air.scattered.size(); ++drop)
		{
			Vector3 at;
			for (Int c = 0; c < 3; ++c)
			{
				const float share = air.scattered[drop][c] + moved[c];
				at[c] = corner[c] + (share - floorf(share)) * box[c];
			}
			const float depth = at.Y - lie.eye.Y;
			if (fabsf(at.X - lie.eye.X) > lie.sight.edge * depth + halfLong)
				continue;
			const float ends = WWMath::Min(WWMath::Min((depth - FALLS_FROM) / FALLS_FROM, (FALLS_TO - depth) / FALLS_FROM), 1.0f);
			StageDice dice((UnsignedInt)drop);
			sprites.add(at, right, up, fall.puffs ? puffCell(dice) : RectClass(0.0f, 0.0f, 1.0f, 1.0f),
				spriteColour(tint, fall.puffs ? DUST_SHEET : 1.0f, ends * thinned));
		}
		sprites.end();
	}
}

/// the dust behind the unit's two tracks or tyres: a puff stays over the land it was thrown up from, spreads and thins
void raiseDust(UnitStage &s, const StageLie &lie, const StageLook &look)
{
	StageSprites &dust = *s.road->dust;
	dust.begin();
	const float size = s.rolls() ? s.halfWide / DUST_HALF_WIDE : 0.0f;
	const float every = DUST_EVERY * size;
	const double last = size > 0.0f ? floor(lie.travelled / every) : 0.0;
	for (Int n = size > 0.0f ? DUST_PUFFS - 1 : -1; n >= 0; --n)		// the far ones first
	{
		const float behind = (float)(lie.travelled - (last - n) * every);
		const float age = behind / (every * DUST_PUFFS);
		for (Int side = -1; side <= 1; side += 2)
		{
			StageDice dice((UnsignedInt)(2.0 * (last - n) + (side > 0 ? 1.0 : 0.0)));
			dice.roll();
			const float passed = s.halfLong * 0.8f + behind + dice.between(-3.0f, 3.0f) * size;
			const float across = 0.9f * side * s.halfWide + dice.between(-3.0f, 3.0f) * size;
			const float wide = size * (9.0f + 25.0f * age * look.dustHigh);
			const float x = lie.sight.back[0] * passed + lie.sight.right[0] * across;
			const float y = lie.sight.back[1] * passed + lie.sight.right[1] * across;
			double along;
			float over;
			lie.toWay(x, y, &along, &over);
			const Vector3 middle(x, y, s.road->land.height(along, over) - lie.level + 0.3f * wide);
			const float lean = dice.between(-0.3f, 0.3f);
			const Vector3 right(0.75f * wide * cosf(lean), 0.0f, 0.75f * wide * sinf(lean)), up(-0.5f * wide * sinf(lean), 0.0f, 0.5f * wide * cosf(lean));
			const float thick = look.dustCover * powf(1.0f - age, 0.8f) * WWMath::Min(behind / every, 1.0f);
			dust.add(middle, right, up, puffCell(dice), spriteColour(look.dust, DUST_SHEET, thick));
		}
	}
	dust.end();
}

/// the shade on the land right under the unit, which holds it to the ground in every light
void layShade(UnitStage &s, const Matrix3D &place)
{
	StageSprites &shade = *s.road->shade;
	shade.begin();
	Vector3 middle = place.Get_Translation();
	middle.Z += SHADE_LIFTED;
	shade.add(middle, SHADE_REACH * s.halfLong * place.Get_X_Vector(), SHADE_REACH * s.halfWide * place.Get_Y_Vector(),
		RectClass(0.0f, 0.0f, 1.0f, 1.0f), SHADE_COLOUR);
	shade.end();
}

/// what one of the kinds lights at night where it stands, as a match has it (FireLights.h): the ground round a
/// house's windows and under a lamp, on Direct3D 11, and a card on the lamp's head everywhere
void lightUp(UnitStage &s, const StageLook &look, Int stock, Bool lit, const Matrix3D &placed, float scale, float depth)
{
	const Vector3 LAMP_HEAD(13.0f, 0.0f, 24.0f);		// PMStrtLamp's, on the end of its arm
	const float LAMPS_FROM = 500.0f;								// from the eye: their light on the ground comes up out of nothing there
	const Int pool = STAGE_KINDS[s.road->kinds[stock]].pool;
	if (!lit && pool != STAGE_LAMP)
		return;
	const Vector3 foot = placed.Get_Translation();
	NightLights::Light light;
	if (lit)
	{
		const float reach = 0.7f * scale * s.road->stock[stock].by[lit].reach;
		light = NightLights::building(foot.X, foot.Y, foot.Z, reach, reach, reach);
	}
	else
	{
		Vector3 head;
		Matrix3D::Transform_Vector(placed, LAMP_HEAD, &head);
		light = NightLights::lamp(head.X, head.Y, head.Z, head.Z - foot.Z);
		const Vector3 right(light.glowSize, 0.0f, 0.0f), up(0.0f, 0.0f, light.glowSize);
		const Real warm[3] = { light.red, light.green, light.blue };
		s.road->lamps->add(head, right, up, RectClass(0.0f, 0.0f, 1.0f, 1.0f), spriteColour(warm, 1.0f, 1.0f));
	}
	ShowcaseSceneClass &scene = *s.set.scene;
	const float near01 = 1.0f - depth / LAMPS_FROM;
	if (near01 <= 0.0f || scene.lamps.size() >= NightLights::MAX_LIGHTS)
		return;
	float base[3];
	NightLights::lampBase(look.lit, base);
	const float red = near01 * light.red / base[0], green = near01 * light.green / base[1], blue = near01 * light.blue / base[2];
	const ShowcaseLamp lamp = { { light.x, light.y, light.z, light.reach, red, green, blue, light.inner,
		light.ambient * red, light.ambient * green, light.ambient * blue, 0.0f } };
	scene.lamps.push_back(lamp);
}

/// the way moved on under the unit: what has come up to the picture's edge stands by it, what is out of sight goes
void rollRoad(UnitStage &s, const StageLie &lie, const StageLook &look)
{
	StageRoad &road = *s.road;
	// behind a unit seen from there the way comes at the eye, and is past the picture's edge long before this far back
	std::vector<StageThing> laid;
	if (!s.stands)
	{
		const float behind = lie.sight.back[1] > 0.0f ? (STAGE_GONE + lie.sight.eye[1]) / lie.sight.back[1] : STAGE_GONE;
		laid = road.way.lay(lie.travelled, lie.foregroundTravelled, lie.sight, behind);
	}
	else if (!s.isLaid)
		laid = road.way.layRound(road.land.clearing, hypotf(lie.eye.X, lie.eye.Y));
	s.isLaid = s.stands;
	for (size_t i = 0; i < laid.size(); ++i)
	{
		StageStanding standing;
		standing.thing = laid[i];
		standing.lies.Make_Identity();
		standing.lies.Rotate_Z(laid[i].turn);
		standing.lies.Rotate_Y(laid[i].nose);
		standing.lies.Rotate_X(laid[i].side);
		standing.height = road.land.height(laid[i].along, laid[i].across);
		standing.lit = FALSE;
		road.standing.push_back(standing);
	}

	ShowcaseSceneClass &scene = *s.set.scene;
	scene.lamps.clear();
	road.lamps->begin();
	size_t kept = 0;
	for (size_t i = 0; i < road.standing.size(); ++i)
	{
		StageStanding &standing = road.standing[i];
		const StageThing &thing = standing.thing;
		const float closer = thing.foreground ? lie.closer : 1.0f;
		const float passed = (float)((thing.foreground ? lie.foregroundTravelled : lie.travelled) - thing.along);
		const float x = lie.sight.back[0] * passed + lie.sight.right[0] * thing.across;
		const float y = lie.sight.back[1] * passed + lie.sight.right[1] * thing.across;
		Vector3 at(lie.back.X + closer * x, (thing.foreground ? 0.0f : lie.back.Y) + closer * y, 0.0f);
		const float depth = at.Y - lie.eye.Y;
		if (!s.stands && (depth > STAGE_GONE || lie.sight.isPastRight(x, y, thing.reach)))
		{
			undressStanding(s, standing);
			continue;
		}
		if (thing.foreground)
		{
			double along;
			float across;
			lie.toWay(at.X, at.Y, &along, &across);
			standing.height = road.land.height(along, across);
		}
		const float scale = closer * thing.scale;
		// each has its light come on, and go off, in its own part of the crossing
		const StageStocked &stocked = road.stock[thing.stock];
		const Bool night = NightLights::propLit(look.night, (float)thing.along, thing.across);
		const Bool lit = stocked.has[night] ? night : !night;
		if (lit != standing.lit)
			undressStanding(s, standing);
		standing.lit = lit;
		at.Z = lie.onStage(standing.height, depth) - stocked.by[lit].foot * scale;
		if (standing.meshes.empty())
			dressStanding(s, standing);
		Matrix3D placed = standing.lies;
		if (s.stands)
			placed.Pre_Rotate_Z(s.round);
		placed.Scale(scale);
		placed.Set_Translation(at);
		for (size_t m = 0; m < standing.meshes.size(); ++m)
		{
			standing.meshes[m]->Set_ObjectScale(scale);
			standing.meshes[m]->Set_Transform(placed);
			// what goes by behind the unit leaves the sun's map in mid picture, where its shade went off at once
			if (thing.foreground && !s.flies)
				scene.casters.push_back(standing.meshes[m]);
		}
		const float LIT_PAST = 60.0f;		// the picture's edge: farther out a light round a building would take the place of one that is seen
		if (night && (!s.stands || (depth > 0.0f && fabsf(at.X - lie.eye.X) < lie.sight.edge * depth + LIT_PAST)))
			lightUp(s, look, thing.stock, lit, placed, scale, depth / lie.farther);
		if (kept != i)
			std::swap(road.standing[kept], road.standing[i]);
		++kept;
	}
	road.standing.resize(kept);
	road.lamps->end();
	road.ground->cover(road.land, lie, look);
	raiseDust(s, lie, look);
}

/// the unit's headlights as it stands now, on with the night: a match's own (W3DModelDraw::lightHeadlights)
void lightHeadlights(UnitStage &s, const StageLook &look)
{
	const float LIGHTS_ON = 0.5f;		// of the night
	const Bool on = look.night > LIGHTS_ON;
	ShowcaseSceneClass &scene = *s.set.scene;
	scene.headlit = FALSE;
	for (size_t p = 0; p < s.unit.parts.size(); ++p)
	{
		RenderObjClass *part = s.unit.parts[p];
		for (Int i = 0; on != s.headlights && i < part->Get_Num_Sub_Objects(); ++i)
		{
			RenderObjClass *beam = part->Get_Sub_Object(i);
			if (strstr(beam->Get_Name(), "HEADLIGHT"))
				beam->Set_Hidden(!on);
			REF_PTR_RELEASE(beam);
		}
		if (on && !scene.headlit)
			scene.headlit = W3DModelDraw::headlightOf(part, scene.headlight);
	}
	s.headlights = on;
	float base[3];
	NightLights::lampBase(look.lit, base);
	for (Int c = 0; c < 3; ++c)
		scene.headlightGain[c] = NightLights::HEADLIGHT[c] / base[c];
}

/// the look's three lights, the sun first
void lightsOf(const StageLook &look, PreviewLight lights[3])
{
	const Real *const diffuse[] = { look.sun, look.fill, look.edge };
	const Real *const from[] = { look.sunFrom, look.fillFrom, look.edgeFrom };
	for (Int l = 0; l < 3; ++l)
	{
		for (Int c = 0; c < 3; ++c)
		{
			lights[l].diffuse[c] = diffuse[l][c];
			lights[l].direction[c] = -from[l][c];
		}
	}
}

/// the sun goes round with the land it lights; the two softer lights keep to the eye, so no side of a building is dark
void turnSun(StageLook &look, float turn)
{
	const float x = look.sunFrom[0], y = look.sunFrom[1];
	look.sunFrom[0] = x * cosf(turn) - y * sinf(turn);
	look.sunFrom[1] = x * sinf(turn) + y * cosf(turn);
}

/// the scene under that look
void lightSet(ShowcaseSet &set, const StageLook &look)
{
	PreviewLight lights[3];
	lightsOf(look, lights);
	for (size_t l = 0; l < set.lights.size(); ++l)
	{
		const Vector3 direction = aimLight(set.lights[l], lights[l]);
		if (l == 0)
			set.scene->toSun = -direction;
	}
	set.scene->Set_Ambient_Light(Vector3(look.ambient[0], look.ambient[1], look.ambient[2]));
	set.scene->Set_Fog_Color(Vector3(look.haze[0], look.haze[1], look.haze[2]));
	set.scene->Set_Fog_Range(look.hazeNear, look.hazeFar);
	set.scene->shadowStrength = look.shadow;
	set.scene->shadowBias = STAGE_SHADOW_BIAS;
}

/// a texture the stage's 2D is drawn with, held until it closes
TextureClass *stageSheet(UnitStage &s, const char *name)
{
	for (size_t i = 0; i < s.sheets.size(); ++i)
		if (strcmp(s.sheets[i].first, name) == 0)
			return s.sheets[i].second;
	s.sheets.push_back(std::make_pair(name, W3DDisplay::m_assetManager->Get_Texture(name)));
	return s.sheets.back().second;
}

/// the picture's pixels: its middle, the horizon's foot, and how high the wall of sky behind it stands
struct StageBoard
{
	float width, height, scale;
	float middle, foot, wall;
};

/// the sky stands over the horizon as the picture's wall 1500 units off shows it, its foot a little under that
StageBoard skyBoard(const StageView &view, float scale)
{
	const float wall = 1062.0f * scale;
	const Vector2 horizon = horizonOf(*view.camera, view.eye, Vector2(view.width, view.height));
	const StageBoard board = { view.width, view.height, scale, horizon.X, horizon.Y + 0.0435f * wall, wall };
	return board;
}

void paintSkyQuad(const StagePaint &paint, TextureClass *sheet, const RectClass &screen, const RectClass &uv, const Real tint[3], float cover)
{
	paint(sheet, FALSE, [&](Render2DClass &draw) { draw.Add_Quad(screen, uv, stageColor(tint, cover)); });
	// a night sheet is held up to more than itself: the rest of it over it once more
	const Real rest[3] = { cover * (tint[0] - 1.0f), cover * (tint[1] - 1.0f), cover * (tint[2] - 1.0f) };
	if (WWMath::Max(WWMath::Max(rest[0], rest[1]), rest[2]) > 0.0f)
		paint(sheet, TRUE, [&](Render2DClass &draw) { draw.Add_Quad(screen, uv, stageColor(rest, 1.0f)); });
}

/// the game's own sky with its horizon at the foot of ours, that much of it over what is there.  Round a building it is
/// a ring of all four of its sides, turned until its sun stands where the light comes from
void paintSkySheet(UnitStage &s, const StagePaint &paint, const StageBoard &board, const StageSky &sky, const StageLook &look, float cover)
{
	const float side = 1920.0f * board.scale / SKY_ACROSS;		// a sheet's width, in pixels
	const float top = sky.horizon - board.foot * sky.band / board.wall;
	if (!s.stands)
	{
		const RectClass uv(sky.middle - board.middle / side, top, sky.middle + (board.width - board.middle) / side, sky.horizon);
		paintSkyQuad(paint, stageSheet(s, sky.sheet), RectClass(0.0f, 0.0f, board.width, board.foot), uv, look.sky, cover);
		return;
	}
	size_t ring = 0;
	const size_t skies = sizeof(ROUND_SKY_SHEETS) / sizeof(ROUND_SKY_SHEETS[0]);
	while (ring < skies && strcmp(ROUND_SKY_SHEETS[ring][0], sky.sheet) != 0)
		++ring;
	if (ring == skies)
		ring = 0;
	const float TEXEL = 1.0f / 512.0f;
	const float middle = ROUND_SKY_SUN - 1.0f + atan2f(look.sunFrom[1], look.sunFrom[0]) / (0.5f * WWMATH_PI);
	for (Int each = (Int)floorf(middle - board.middle / side); board.middle + (each - middle) * side < board.width; ++each)
	{
		const float left = board.middle + (each - middle) * side;
		TextureClass *sheet = stageSheet(s, ROUND_SKY_SHEETS[ring][(each % ROUND_SKIES + ROUND_SKIES) % ROUND_SKIES]);
		paintSkyQuad(paint, sheet, RectClass(left, 0.0f, left + side, board.foot), RectClass(TEXEL, top, 1.0f - TEXEL, sky.horizon), look.sky, cover);
	}
}

/// the sky of a moment, the light along its horizon and the ridge that stands there, its foot in mist of that colour
void paintSky(UnitStage &s, const StagePaint &paint, const StageBoard &board, const StageMoment &moment, const Real mist[3])
{
	const StageLook &look = moment.look;
	const Bool sameSky = strcmp(moment.sky.sheet, moment.nextSky.sheet) == 0;
	paintSkySheet(s, paint, board, moment.sky, look, 1.0f);
	if (moment.share > 0.0f && !sameSky)
		paintSkySheet(s, paint, board, moment.nextSky, look, moment.share);

	const Int GLOW_BANDS = 8;
	const float glow = look.glowHeight * board.wall;
	paint(NULL, FALSE, [&](Render2DClass &draw)
	{
		for (Int band = 0; band < GLOW_BANDS; ++band)
		{
			UnsignedInt tint[2];
			for (Int end = 0; end < 2; ++end)
			{
				const float up = (float)(band + end) / GLOW_BANDS;
				tint[end] = stageColor(look.glow, 1.0f - up * up * (3.0f - 2.0f * up));
			}
			draw.Add_Quad_VGradient(RectClass(0.0f, board.foot - glow * (band + 1) / GLOW_BANDS, board.width, board.foot - glow * band / GLOW_BANDS), tint[1], tint[0]);
		}
	});

	// the ridge stands a little under the horizon, its own foot in the haze the land ends in
	const float RIDGE_DOWN = 6.0f, RIDGE_MIST = 0.030f, TEXEL = 1.0f / 1024.0f;
	const float ridgeFoot = board.foot + RIDGE_DOWN * board.scale;
	const float high = look.ridgeHeight * board.wall;
	const float across = (s.stands ? SKY_ACROSS * ROUND_RIDGES / ROUND_SKIES : RIDGE_ACROSS) / (1920.0f * board.scale);
	const float slid = s.stands ? ROUND_RIDGES * s.round / (2.0f * WWMATH_PI) : -(float)fmod(s.road->travelled * RIDGE_SLIDES, 1.0);
	const Real lit[3] = { RIDGE_LIT * look.ridge[0], RIDGE_LIT * look.ridge[1], RIDGE_LIT * look.ridge[2] };
	paint(stageSheet(s, RIDGE_SHEET), FALSE, [&](Render2DClass &draw)
	{
		draw.Add_Quad(RectClass(0.0f, ridgeFoot - high, board.width, ridgeFoot), RectClass(slid, (float)s.road->ridge / RIDGE_STRIPS + TEXEL,
			slid + board.width * across, (float)(s.road->ridge + 1) / RIDGE_STRIPS - TEXEL), stageColor(lit, 1.0f));
	});
	paint(NULL, FALSE, [&](Render2DClass &draw)
	{
		draw.Add_Quad_VGradient(RectClass(0.0f, ridgeFoot - RIDGE_MIST * board.wall, board.width, ridgeFoot), stageColor(mist, 0.0f), stageColor(mist, 1.0f));
		draw.Add_Quad(RectClass(0.0f, ridgeFoot, board.width, board.height), stageColor(look.haze, 1.0f));
	});
}

/// under that sky the haze the sea of clouds lies in, dark at the foot of the screen, the cloud it is in over all
/// of that, and the clouds behind what flies: all of them come back, the near ones to go over it
std::vector<SkyCloud> paintOpenAir(UnitStage &s, const StagePaint &paint, const StageBoard &sky, const StageView &view, const StageMoment &moment, const StageFlight &flight)
{
	const float deep = sky.foot + 0.35f * (sky.height - sky.foot);
	const UnsignedInt *is = SKY_LIGHTS[moment.hour].deep, *willBe = SKY_LIGHTS[(moment.hour + 1) % STAGE_HOURS].deep;
	UnsignedInt down[3];
	for (Int i = 0; i < 3; ++i)
	{
		const UnsignedInt colour = mixTint(is[i], willBe[i], moment.share);
		down[i] = mixTint(colour & 0x00FFFFFF, colour, flight.above);
	}
	paint(NULL, FALSE, [&](Render2DClass &draw)
	{
		if (flight.seesLand())			// from low over the land the mist it ends in takes the horizon's light
			draw.Add_Quad_VGradient(RectClass(0.0f, sky.foot, sky.width, deep), stageColor(moment.look.glow, 1.0f), stageColor(moment.look.glow, 0.0f));
		else
		{
			draw.Add_Quad_VGradient(RectClass(0.0f, sky.foot, sky.width, deep), down[0], down[1]);
			draw.Add_Quad_VGradient(RectClass(0.0f, deep, sky.width, sky.height), down[1], down[2]);
		}
		if (flight.veil > 0.0f)
			draw.Add_Quad(RectClass(0.0f, 0.0f, sky.width, sky.height), stageColor(moment.look.haze, flight.veil));
	});
	const std::vector<SkyCloud> clouds = skyClouds(*s.road, s, flight, moment, view.eye, view.sideways(), s.secondsOpen);
	if (!clouds.empty())
		paint(stageSheet(s, SKY_CLOUD_SHEET), FALSE, [&](Render2DClass &draw) { addSkyClouds(draw, view, clouds, FALSE); });
	return clouds;
}

/// all a stage is made of but the models on it, which whoever put them there takes off it first
void closeStage(UnitStage *&s)
{
	closeRoad(*s);
	closeSet(s->set);
	for (size_t i = 0; i < s->sheets.size(); ++i)
		REF_PTR_RELEASE(s->sheets[i].second);
	delete s;
	s = NULL;
}

/// how fast the unit goes in a match at most, a logic frame
float topSpeed(const ThingTemplate &made)
{
	Real fastest = 0.0f;
	const ModuleInfo &modules = made.getBehaviorModuleInfo();
	for (Int m = 0; m < modules.getCount(); ++m)
	{
		const ModuleData *data = modules.getNthData(m);
		if (data == NULL || !data->isAiModuleData())
			continue;
		const LocomotorTemplateVector *set = static_cast<const AIUpdateModuleData *>(data)->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL);
		for (size_t each = 0; set && each < set->size(); ++each)
			fastest = WWMath::Max(fastest, (*set)[each]->getMaxSpeed());
	}
	return fastest;
}

Int textureCount()
{
	Int count = 0;
	HashTemplateIterator<StringClass, TextureClass *> held(W3DDisplay::m_assetManager->Texture_Hash());
	for (held.First(); !held.Is_Done(); held.Next())
		++count;
	return count;
}

}	// namespace

// W3DDisplay::openUnitStage ===================================================
//=============================================================================
Bool W3DDisplay::openUnitStage( const AsciiString &templateName, SkinLoadout skins, TankSkinSlot shown )
{
	const Int skin = skinWorn( templateName, skins ), engineSkin = skinWorn( templateName, skins, TANK_SKIN_ENGINE );
	const Int abilitySkin = skinWorn( templateName, skins, TANK_SKIN_ABILITY );
	const Bool isFromBehind = shown == TANK_SKIN_ENGINE;
	const IRegion2D room = homeStage();
	if( s_unitStage && s_unitStage->templateName == templateName && s_unitStage->unit.skin == skin && s_unitStage->engineSkin == engineSkin
		&& s_unitStage->abilitySkin == abilitySkin && s_unitStage->shown == shown
		&& s_unitStage->room.lo.x == room.lo.x && s_unitStage->room.hi.x == room.hi.x && s_unitStage->room.hi.y == room.hi.y )
		return TRUE;
	const ThingTemplate *tmpl = TheThingFactory ? TheThingFactory->findTemplate( templateName, FALSE ) : NULL;
	const ThingTemplate *made = tmpl ? findBuilt( templateName ) : NULL;		// a mod's build variation may not be there
	if( made == NULL || m_assetManager == NULL )
	{
		closeUnitStage();
		return FALSE;
	}

	const SheetsLater later;
	const UnsignedInt began = Clock_Milliseconds();
	Int base = 0;
	while( !tmpl->getDefaultOwningSide().startsWith( STAGE_SIDES[base].side ) )
		++base;
	const Color house = STAGE_SIDES[base].house;
	const Bool opens = s_unitStage == NULL;
	if( opens )
	{
		s_unitStage = new UnitStage;
		openRoad( *s_unitStage, base );
		const StageLook look = stageMoment( *s_unitStage->road ).look;
		PreviewLight lights[3];
		lightsOf( look, lights );
		const ShowcaseLook set = { NULL, look.ambient, lights, 3, look.haze, look.hazeNear, look.hazeFar };
		openSet( s_unitStage->set, set );
		for( size_t i = 0; i < s_unitStage->road->hung.size(); ++i )
			s_unitStage->set.scene->Add_Render_Object( s_unitStage->road->hung[i] );
	}
	UnitStage &s = *s_unitStage;
	const size_t prototypesBefore = prototypeNames().size();
	const Int texturesBefore = textureCount();
	takeFromStage( s, s.unit );
	takeFromStage( s, s.rider );
	std::vector<StringClass> prototypesOfLast = s.prototypes;
	const Bool stoodBefore = s.stands;
	(StageUnit &)s = StageUnit();
	s.templateName = templateName;
	s.turn = isFromBehind ? SKY_TURN_BEHIND : SKY_TURN;
	s.shown = shown;
	s.room = room;
	s.stands = tmpl->isKindOf( KINDOF_STRUCTURE );
	s.flies = !s.stands && tmpl->isKindOf( KINDOF_AIRCRAFT );
	const float fastest = topSpeed( *made );
	// A building keeps the windows of the hour it opened in.
	const StageMoment opened = stageMoment( *s.road );
	s.unit = makeModel( templateName, s.flies ? "JETAFTERBURNER" : s.stands ? weatheredStates( *s.road, isNightNear( opened ) ) : "MOVING", skin, house );
	const float pace = fastest * LOGICFRAMES_PER_SECOND;
	s.speed = s.stands ? 0.0f : !s.flies ? WWMath::Clamp( pace, STAGE_SLOWEST, STAGE_FASTEST ) : s.unit.rotors.empty() ? SKY_SPEED : WWMath::Clamp( SKY_ROTOR_FASTER * pace, STAGE_FASTEST, SKY_SPEED );
	const Bool stands = !s.unit.parts.empty() && !s.unit.corners.empty();
	if( stands && !s.flies )
	{
		for( size_t i = 0; i < sizeof(STAGE_RIDERS) / sizeof(STAGE_RIDERS[0]); ++i )
		{
			if( templateName != STAGE_RIDERS[i].templateName )
				continue;
			for( size_t p = 0; p < s.unit.parts.size() && s.riderBone <= 0; ++p )
			{
				s.riderPart = p;
				s.riderBone = s.unit.parts[p]->Get_Bone_Index( STAGE_RIDERS[i].bone );
			}
			if( s.riderBone > 0 )
				s.rider = makeModel( STAGE_RIDERS[i].rider, AsciiString::TheEmptyString, skin, house );
		}
	}
	s.prototypes = prototypeNames( prototypesBefore );
	letPrototypesGo( prototypesOfLast );
	if( !stands )
	{
		DEBUG_LOG(("UNITSTAGE: '%s' has no art, the screen keeps its backdrop\n", templateName.str()));
		closeUnitStage();
		return FALSE;
	}
	if( !s.flies )
		s.road->flownSeconds = 0.0;		// an aircraft that takes its place starts out low over the same land

	// the unit, then the camera on it
	for( size_t i = 0; !s.flies && i < s.unit.rotors.size(); ++i )
		REF_PTR_RELEASE( s.unit.rotors[i] );
	if( !s.flies )
		s.unit.rotors.clear();		// makeModel's shape rule takes a Humvee's roof for one
	for( size_t i = 0; i < s.unit.corners.size(); ++i )
	{
		s.halfLong = WWMath::Max( s.halfLong, -s.unit.corners[i].X );		// to its tail: a gun reaches far past its nose
		s.halfWide = WWMath::Max( s.halfWide, fabsf( s.unit.corners[i].Y ) );
	}
	if( !s.stands && made->isKindOf( KINDOF_INFANTRY ) )
		s.stride = strideOf( *s.unit.parts[0] );
	else if( !s.flies && !s.stands && fastest > 0.0f )
		addRunningGear( s, fastest );
	if( s.flies )
		fitEngines( s, engineSkin );
	s.abilitySkin = abilitySkin;
	if( shown == TANK_SKIN_ABILITY )
		findMuzzle( s );
	if( s.muzzleBone > 0 )
	{
		// a skin's own flame where it has one, the unit's plain one for the others to color
		const Int burning = abilitySkin != 0 ? abilitySkin : skinWorn( templateName, EVERY_SKIN, TANK_SKIN_ABILITY );
		const AsciiString flame = TankSkin_abilityParticles( burning );
		const char *inItsPlace = TankSkin_replacementParticles( abilitySkin, flame );
		s.jet = TheParticleSystemManager->findTemplate( inItsPlace ? AsciiString( inItsPlace ) : flame );
	}
	if( s.stride > 0.0f )
	{
		HAnimClass *steps = s.unit.parts[0]->Peek_Animation();
		s.speed = s.stride * steps->Get_Frame_Rate() / ( steps->Get_Num_Frames() - 1 );		// at the pace he was animated in
	}
	// all it does on the stage: both ends of the gun's swing, of an aircraft's sway, and the strides of a loop
	const Int looks = s.flies ? 4 : s.stride > 0.0f ? 8 : 2;
	std::vector<Vector3> points;
	for( Int look = 0; look < looks; ++look )
	{
		const float end = look & 1 ? 1.0f : -1.0f, other = look & 2 ? 1.0f : -1.0f;
		s.climb( other * STAGE_CLIMB_MOST );
		const Matrix3D place = s.flies ? flightSwayed( s, other, end ) : stagePlace( 0.0f, 0.0f, 0.0f, STAGE_TURN );
		poseStageUnit( s, place, s.stride * look / looks, 0.0f, end * STAGE_TURRET_SWING, 0.0f );
		for( size_t i = 0; isFromBehind && i < s.engines.size(); ++i )
		{
			Vector3 engine;
			Matrix3D::Transform_Vector( place, s.engines[i], &engine );
			points.push_back( engine + s.wind() * ( SKY_FLAME_SECONDS * s.speed ) );
		}
		if( s.jet )
		{
			const Matrix3D muzzle = s.unit.parts[s.muzzlePart]->Get_Bone_Transform( s.muzzleBone );
			points.push_back( muzzle.Get_Translation() + muzzle.Get_X_Vector() * ( JET_SEEN * JET_REACH ) );
		}
		addPoints( points, s.unit, s.flies ? STAGE_BURIED : 0.0f );
		addPoints( points, s.rider, 0.0f );
	}
	if( !s.flies || points.empty() )
		points.push_back( Vector3( 0.0f, 0.0f, 0.0f ) );
	if( s.stands )
		points = sweptRound( points );
	Vector3 lo, hi;
	boxOf( points, &lo, &hi );
	s.climb( 0.0f );
	if( s.stands && hi.X <= 0.0f )
	{
		closeUnitStage();
		return FALSE;
	}
	s.camera = s.stands ? fitStage( points, FALSE, homeRoom( FALSE ), ROUND_PITCH, ROUND_TAN_HALF_X ) : fitStage( points, s.flies, homeRoom( s.flies ) );
	if( s.stands && !(s.camera.eye[1] < 0.0f) )
	{
		closeUnitStage();
		return FALSE;
	}
	s.road->land.clearing = s.stands ? hi.X - ROUND_CLEAR * s.camera.eye[1] : 0.0f;
	if( s.stands )
	{
		s.road->travelled = s.road->foregroundTravelled = 0.0;		// it stands where the way begins
		s.sunTurned = ROUND_SUN - atan2f( opened.look.sunFrom[1], opened.look.sunFrom[0] );
	}
	if( s.stands || stoodBefore )
		leaveLand( s );
	s.focus = 0.5f * ( lo.Y + hi.Y ) - s.camera.eye[1];
	s.sharp = 0.5f * ( hi.Y - lo.Y );
	addToStage( s, s.unit );
	addToStage( s, s.rider );
	// the sun's map: the unit, the long shadow it throws to the lower left, and the foreground on its way past
	s.set.scene->shadowLo = lo - Vector3( 80.0f, 80.0f, 10.0f );
	s.set.scene->shadowHi = hi + Vector3( 60.0f, 110.0f, 30.0f );
	if( s.stands )
	{
		// round a building the sun goes all the way
		const float reach = WWMath::Max( 110.0f, 3.5f * hi.Z );		// the long shadow at dawn
		const Vector3 shadow( reach, reach, 10.0f );
		s.set.scene->shadowLo = lo - shadow;
		s.set.scene->shadowHi = hi + shadow;
	}
	if( s.flies )
	{
		// all it shades up there is itself, as far as it sways
		const Vector3 sway( 8.0f, 8.0f, 8.0f );
		s.set.scene->shadowLo = lo - sway;
		s.set.scene->shadowHi = hi + sway;
	}
	const UnsignedInt now = Clock_Milliseconds();
	if( opens )
		s.openedAt = s.drawnAt = now;
	DEBUG_LOG(("UNITSTAGE: '%s' %s in %u ms, box (%.1f,%.1f,%.1f) to (%.1f,%.1f,%.1f), eye (%.1f,%.1f,%.1f), %.0f units a second on %d wheels, %d tracks and strides of %.1f, over %d prototypes and %d textures it loaded %d and %d\n",
		templateName.str(), opens ? "open" : "swapped in", now - began, lo.X, lo.Y, lo.Z, hi.X, hi.Y, hi.Z, s.camera.eye[0], s.camera.eye[1], s.camera.eye[2],
		s.speed, (Int)s.wheels.size(), s.belts, s.stride, (Int)prototypesBefore, texturesBefore, (Int)s.prototypes.size(), textureCount() - texturesBefore));
	return TRUE;
}

// W3DDisplay::getSkinUnits ====================================================
//=============================================================================
void W3DDisplay::getSkinUnits( const AsciiString &templateName, std::vector<AsciiString> &units )
{
	TankSkin_unitsOnPageOf( templateName, defaultModels( templateName ), units );
}

// W3DDisplay::isDrawnAlike ====================================================
//=============================================================================
Bool W3DDisplay::isDrawnAlike( const AsciiString &one, const AsciiString &other )
{
	const std::vector<AsciiString> models = defaultModels( one ), otherModels = defaultModels( other );
	return conditionsAsBuilt( one ) == conditionsAsBuilt( other )
		&& std::equal( models.begin(), models.end(), otherModels.begin(), otherModels.end(),
			[]( const AsciiString &a, const AsciiString &b ) { return a.compareNoCase( b ) == 0; } );
}

// W3DDisplay::closeUnitStage ==================================================
//=============================================================================
void W3DDisplay::closeUnitStage( void )
{
	if( s_unitStage == NULL )
		return;
	releaseModel( s_unitStage->unit );
	releaseModel( s_unitStage->rider );
	std::vector<StringClass> prototypes = s_unitStage->prototypes;
	closeStage( s_unitStage );
	letPrototypesGo( prototypes );
	if( m_assetManager == NULL )
		return;
	m_assetManager->Release_Unused_Assets();
	DEBUG_LOG(("UNITSTAGE: closed, %d prototypes and %d textures held\n", (Int)prototypeNames().size(), textureCount()));
}

// W3DDisplay::isUnitStageOpen =================================================
/** a match that starts under an open stage draws its own world */
//=============================================================================
Bool W3DDisplay::isUnitStageOpen( void ) const
{
	return s_unitStage != NULL && ( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() );
}

// W3DDisplay::drawUnitStage ===================================================
//=============================================================================
void W3DDisplay::drawUnitStage( void )
{
	UnitStage &s = *s_unitStage;
	StageRoad &road = *s.road;
	const UnsignedInt now = Clock_Milliseconds();
	const float seconds = (float)( now - s.openedAt ) / 1000.0f;
	const double step = min( ( now - s.drawnAt ) / 1000.0, (double)STAGE_LONGEST_STEP );
	s.drawnAt = now;
	road.daySeconds += step;
	if( s.flies )
		road.flownSeconds += step;
	StageFlight flight = s.flies ? UnitStage_flight( road.flownSeconds ) : UnitStage_flightAt( 0.0f, 0.0f );
	StageMoment moment = UnitStage_flownMoment( road.climate, road.weather, road.daySeconds, flight );
	if( s.flies )
	{
		moment.look.hazeFar = WWMath::Min( moment.look.hazeFar, STAGE_CREST * STAGE_GONE );		// from up there the land is seen to its edge
		moment.look.ridgeHeight = 0.0f;		// and the ridge is a line ruled across the horizon
	}
	if( s.stands )
	{
		s.round = fmodf( s.round + (float)step * 2.0f * WWMATH_PI / ROUND_SECONDS, 2.0f * WWMATH_PI );
		turnSun( moment.look, s.sunTurned + s.round );
		moment.look.hazeNear *= landFarther( s );
		moment.look.hazeFar *= landFarther( s );
	}
	s.climb( flight.climbs );
	if( s.shownAt != 0 )
		bringNextKind( road, step, isNightNear( moment ) );
	const float W = (float)getWidth();
	const float H = (float)getHeight();
	const IRegion2D board = UIStyle::boardRect( 0, 0, 1920, 1080 );
	const float scale = (float)( board.hi.x - board.lo.x ) / 1920.0f;

	LoadShowcaseDrift drift = LoadShowcase_drift( seconds );
	const float sway = STAGE_DRIFT * WWMath::Min( -s.camera.eye[1] / STAGE_DISTANCE, 1.0f );
	drift.x *= sway;
	drift.y *= sway;
	drift.z *= sway * 0.5f;		// the eye is low: a whole sway would walk the horizon up and down the unit
	drift.yaw *= STAGE_DRIFT;
	drift.pitch *= STAGE_DRIFT;
	aimSet( s.set, s.camera, drift, board, W, H );

	lightSet( s.set, moment.look );

	const StagePaint paint = [this]( TextureClass *sheet, Bool additive, const std::function<void(Render2DClass &)> &quads ) { paintQuads( sheet, additive, quads ); };
	const StageView view = stageView( *s.set.camera, s.camera, W, H, scale );
	const StageBoard sky = skyBoard( view, scale );
	paintSky( s, paint, sky, moment, s.flies ? moment.look.glow : moment.look.haze );
	const float sideways = view.sideways();
	ShowcaseSceneClass &scene = *s.set.scene;
	scene.casters = s.unit.parts;
	scene.casters.insert( scene.casters.end(), s.rider.parts.begin(), s.rider.parts.end() );
	s.secondsOpen += step;
	road.travelled += step * s.speed;
	const StageLie lie = lieOf( s, sideways, flight.height );
	road.foregroundTravelled += step * s.speed / lie.closer;
	const Matrix3D place = s.flies ? flightPlace( s, seconds ) : drivePlace( s, lie, seconds );
	std::vector<SkyCloud> clouds;
	if( s.flies )
		clouds = paintOpenAir( s, paint, sky, view, moment, flight );
	else
		layShade( s, place );
	road.shade->Set_Hidden( s.flies );
	beginExhaust( road );
	trailVapour( *road.vapour, s, view.eye, moment.look.haze, seconds );
	burnEngines( road, s, view.eye, seconds );
	endExhaust( road );
	road.ground->Set_Hidden( !flight.seesLand() );
	road.dust->Set_Hidden( !flight.seesLand() );
	road.lamps->Set_Hidden( !flight.seesLand() );
	if( flight.seesLand() )
		rollRoad( s, lie, moment.look );
	else
		leaveLand( s );
	fillAir( road, lie, moment.look, s.speed, s.secondsOpen, flight.seesLand() ? 1.0f - flight.veil : 0.0f );

	poseStageUnit( s, place, road.travelled, seconds, 0.0f, STAGE_TURRET_SWING / LOAD_SHOWCASE_SCAN_TURN );
	spitFire( road, s, seconds );
	lightHeadlights( s, moment.look );
	// the chain's occlusion comes once a picture, and after the lens it would draw every edge of the blurred base
	// sharp.  It goes on under the dust and the rain; from the air before anything stands in the picture, or it
	// inks the outline of every roof the mist has already hidden
	scene.occludesEarly = !s.flies;
	if( s.flies )
		RenderPost::BeforeTransparent();
	// what a swapped in unit still lacks compiles here and now: the last picture stands a moment longer, where
	// one drawn meanwhile would have the unit in pieces
	Direct3D11_Compile_Off_Frame( s.shownAt == 0 || s.drawnWhole );
	const Bool whole = renderSet( s.set );
	Direct3D11_Compile_Off_Frame( true );
	s.drawnWhole = s.drawnWhole || whole;
	if( !clouds.empty() )
		paint( stageSheet( s, SKY_CLOUD_SHEET ), FALSE, [&]( Render2DClass &draw ) { addSkyClouds( draw, view, clouds, TRUE ); } );
	if( Direct3D11_Is_Active() )
	{
#if defined(_WIN32)
		// the lens on the unit, sharp through its own depth.  Classic graphics keeps the plain haze, and the
		// open sky needs none: its clouds are soft already, and a rotor has no depth of its own to be sharp by.
		// The Depth of Field option is about matches: the stage's land is soft whatever it says
		const Bool lens = !TheGlobalData->m_classicGraphics && flight.seesLand();
		DX11Post_Set_Depth_Of_Field( lens ? DX11_DEPTH_OF_FIELD_LENS : DX11_DEPTH_OF_FIELD_OFF, s.focus, s.sharp );
#endif
		finishSet();
	}

	// black until it has drawn whole once, then out of it
	if( s.shownAt == 0 && ( whole || now - s.openedAt > STAGE_WAIT_MOST_MS ) )
	{
		s.shownAt = now;
		for( size_t i = 0; i < road.stock.size(); ++i )
		{
			readSheets( road.stock[i].by[FALSE] );		// what the first picture did not show yet
			readSheets( road.stock[i].by[TRUE] );
		}
		DEBUG_LOG(("UNITSTAGE: '%s' whole after %u ms\n", s.templateName.str(), now - s.openedAt));
	}
	const UnsignedInt lit = s.shownAt == 0 ? 0 : now - s.shownAt;
	if( lit < STAGE_FADE_MS )
		drawFillRect( 0, 0, getWidth(), getHeight(), GameMakeColor( 0, 0, 0, 255 - 255 * lit / STAGE_FADE_MS ) );
	flush2D();
}

// The versus showcase's sky ===================================================
/** The load screen's other half (LoadShowcaseHalves): a team's aircraft in formation over the unit stage's sea
	 of clouds, in the hill's own light.  The air is one for every team; each team's aircraft and the camera on
	 them are made once.  The clock is the showcase's alone, so a held picture jumps nothing. */
namespace {

const double SHOWCASE_SKY_DAY = STAGE_DAY * (STAGE_HOUR_HOLDS + STAGE_HOUR_CROSSES) + STAGE_HOUR_HOLDS + 36.0;		// more than half way into the dusk: the hill's low warm sun
const float SHOWCASE_SKY_TILT = 9.0f * WWMATH_PI / 180.0f;		// how far back the camera still leans as the cloud opens over the sky
const float SHOWCASE_SKY_FROM = 300.0f;					// how high it is then: in the thick of the clouds
const float SHOWCASE_SKY_AHEAD = 2.3f;						// seconds each aircraft's sway is ahead of the one's before it
const Real SHOWCASE_SKY_ALONE = 0.42f;						// how much of the picture's width one fills,
const Real SHOWCASE_SKY_EACH = 0.18f;						// each more of them,
const Real SHOWCASE_SKY_MOST = 0.84f;						// and all of them at most
const Real SHOWCASE_SKY_TALL = 0.42f;
const Real SHOWCASE_SKY_MIDDLE = 0.526f;

struct ShowcaseFlyer
{
	size_t unit;									// which of its team's
	Int row;
	StageUnit craft;
	Vector3 feet;									// right under it, for the plate
	Vector3 corners[8];						// of all it sways through
};

struct ShowcaseFlight
{
	Int stage;
	Bool drawn;										// whole, once
	std::vector<ShowcaseFlyer> flyers;
	LoadShowcaseCamera camera;
	Vector3 shadowLo, shadowHi;
};

UnitStage *s_showSky = NULL;
std::vector<ShowcaseFlight> s_flights;

UnitStage &showcaseSky()
{
	if (s_showSky)
		return *s_showSky;
	s_showSky = new UnitStage;
	UnitStage &s = *s_showSky;
	s.flies = TRUE;
	s.speed = SKY_SPEED;
	s.road = new StageRoad(STAGE_GRASS, 0, 1);
	s.road->daySeconds = SHOWCASE_SKY_DAY;
	hangExhaust(*s.road, LOAD_SHOWCASE_MOST);
	ShowcaseLook look = SHOWCASE_LOOK;
	look.art = NULL;
	openSet(s.set, look);
	s.set.scene->shadowBias = STAGE_SHADOW_BIAS;
	for (size_t i = 0; i < s.road->hung.size(); ++i)
		s.set.scene->Add_Render_Object(s.road->hung[i]);
	return s;
}

/// a team's aircraft made, put in formation and the camera fitted to them, once a stage
ShowcaseFlight &flightFor(Int stage, const std::vector<Display::ShowcaseUnit> &team)
{
	for (size_t i = 0; i < s_flights.size(); ++i)
		if (s_flights[i].stage == stage)
			return s_flights[i];

	ShowcaseFlight flight;
	flight.stage = stage;
	flight.drawn = FALSE;
	std::vector<Real> widths;
	std::vector<Vector3> los, his;
	for (size_t i = 0; i < team.size() && flight.flyers.size() < (size_t)LOAD_SHOWCASE_MOST; ++i)
	{
		if (!team[i].flies)
			continue;
		ShowcaseFlyer flyer;
		flyer.unit = i;
		flyer.row = 0;
		StageUnit &craft = flyer.craft;
		craft.unit = makeModel(team[i].templateName, "JETAFTERBURNER", skinWorn(team[i].templateName, team[i].skins), team[i].house);
		if (craft.unit.parts.empty())
			continue;
		craft.flies = TRUE;
		craft.speed = SKY_SPEED;
		craft.ahead = SHOWCASE_SKY_AHEAD * i;
		fitEngines(craft, skinWorn(team[i].templateName, team[i].skins, TANK_SKIN_ENGINE));
		std::vector<Vector3> points(1, Vector3(0.0f, 0.0f, 0.0f));
		for (Int end = 0; end < 4; ++end)
		{
			placeModel(craft.unit, flightSwayed(craft, end & 2 ? 1.0f : -1.0f, end & 1 ? 1.0f : -1.0f));
			addPoints(points, craft.unit, STAGE_BURIED);
		}
		Vector3 lo, hi;
		boxOf(points, &lo, &hi);
		widths.push_back(hi.X - lo.X);
		los.push_back(lo);
		his.push_back(hi);
		flight.flyers.push_back(flyer);
	}

	const std::vector<LoadShowcaseSpot> spots = LoadShowcase_fly(widths);
	std::vector<Vector3> corners(1, Vector3(0.0f, 0.0f, 0.0f));
	for (size_t i = 0; i < flight.flyers.size(); ++i)
	{
		ShowcaseFlyer &flyer = flight.flyers[i];
		flyer.row = spots[i].row;
		flyer.craft.spot = Vector3(spots[i].x, spots[i].y, spots[i].z) - 0.5f * (los[i] + his[i]);
		const Vector3 lo = los[i] + flyer.craft.spot, hi = his[i] + flyer.craft.spot;
		flyer.feet.Set(0.5f * (lo.X + hi.X), lo.Y, lo.Z);
		for (Int k = 0; k < 8; ++k)
			flyer.corners[k].Set(k & 1 ? hi.X : lo.X, k & 2 ? hi.Y : lo.Y, k & 4 ? hi.Z : lo.Z);
		corners.insert(corners.end(), flyer.corners, flyer.corners + 8);
	}
	boxOf(corners, &flight.shadowLo, &flight.shadowHi);
	const Int others = WWMath::Max((Int)flight.flyers.size() - 1, 0);
	const StageRoom room = { 0.5f, min(SHOWCASE_SKY_ALONE + SHOWCASE_SKY_EACH * others, SHOWCASE_SKY_MOST), SHOWCASE_SKY_TALL, SHOWCASE_SKY_MIDDLE };
	flight.camera = fitStage(corners, TRUE, room);
	DEBUG_LOG(("SHOWCASE stage %d: %d aircraft, eye (%.0f, %.0f, %.0f)\n", stage, (Int)flight.flyers.size(),
		flight.camera.eye[0], flight.camera.eye[1], flight.camera.eye[2]));
	s_flights.push_back(flight);
	return s_flights.back();
}

/// the stage's sky has been drawn whole, so it opens at once
Bool isShowcaseSkyReady(Int stage)
{
	for (size_t i = 0; i < s_flights.size(); ++i)
		if (s_flights[i].stage == stage)
			return s_flights[i].drawn;
	return FALSE;
}

/// the sky behind the hill: the haze its far end fades into, up to a paler grey at the top of the frame, as the
/// approved renders' dome read on screen, and wooded hills in that haze over the crest
void paintHillSky(const StagePaint &paint, float horizon, float high, const Vector2 &screen)
{
	const Int WOODED = 2;																	// of LSSkyRidges' strips
	const float TALL = 1.35f, DOWN = 0.03f, TEXEL = 1.0f / 1024.0f;		// the strip's height, its lowest hill over the crest's trees, and what of it is under the horizon, in highs
	const float SPREAD = 2.0f;														// a hill that much wider for its height than the strip has it
	const UnsignedInt SHADE = 0xFFB4A49C;									// the strip is painted lighter than the wood before it
	const float HAZED_HIGH = 0.30f, HAZED_LOW = 0.50f;		// how far gone in the haze its top and its foot are
	const float foot = horizon + DOWN * high, top = foot - TALL * high;
	const float across = screen.X / (SPREAD * TALL * high * RIDGE_WIDE_FOR_HIGH);
	paint(NULL, FALSE, [&](Render2DClass &draw)
	{
		const UnsignedInt haze = stageColor(SHOWCASE_HAZE, 1.0f), zenith = stageColor(SHOWCASE_ZENITH, 1.0f);
		draw.Add_Quad(RectClass(0.0f, 0.0f, screen.X, horizon - high), zenith);
		draw.Add_Quad_VGradient(RectClass(0.0f, horizon - high, screen.X, horizon), zenith, haze);
		draw.Add_Quad(RectClass(0.0f, horizon, screen.X, screen.Y), haze);
	});
	paint(s_farHills, FALSE, [&](Render2DClass &draw)
	{
		draw.Add_Quad(RectClass(0.0f, top, screen.X, foot),
			RectClass(0.0f, (float)WOODED / RIDGE_STRIPS + TEXEL, across, (float)(WOODED + 1) / RIDGE_STRIPS - TEXEL), SHADE);
	});
	paint(NULL, FALSE, [&](Render2DClass &draw)
	{
		draw.Add_Quad_VGradient(RectClass(0.0f, top, screen.X, foot), stageColor(SHOWCASE_HAZE, HAZED_HIGH), stageColor(SHOWCASE_HAZE, HAZED_LOW));
	});
}

/// the cloud between the hill and the sky: heaps of it down the whole screen as the camera goes up through them,
/// and a veil that is all there is while the one takes the other's place.  Both are as light as the sky's picture
/// is as a whole, so nothing flashes between a darker hill and that
void paintWayUp(const StagePaint &paint, const Vector2 &screen, float up)
{
	const Int HEAPS = 11;
	const float HEAP_PASSES = 0.42f;		// how much of the way up each takes from over the screen to under it
	const Real VEIL[3] = { 0.565f, 0.510f, 0.485f };
	const UnsignedInt HEAP_TINT = 0xE8B8ACA4;
	if (up <= 0.0f || up >= 1.0f)
		return;
	const float veil = stageEase(0.04f, 0.36f, up) * (1.0f - stageEase(0.58f, 0.95f, up));
	paint(NULL, FALSE, [&](Render2DClass &draw) { draw.Add_Quad(RectClass(0.0f, 0.0f, screen.X, screen.Y), stageColor(VEIL, veil)); });
	paint(stageSheet(showcaseSky(), SKY_CLOUD_SHEET), FALSE, [&](Render2DClass &draw)
	{
		for (Int heap = 0; heap < HEAPS; ++heap)
		{
			const float passed = (up - (1.0f - HEAP_PASSES) * heap / (HEAPS - 1)) / HEAP_PASSES;
			if (passed <= 0.0f || passed >= 1.0f)
				continue;
			const float halfWide = screen.X * WWMath::Lerp(0.35f, 0.60f, skyChance(heap, 0, 0));
			const Vector2 middle(screen.X * skyChance(heap, 0, 1), WWMath::Lerp(-0.5f * halfWide, screen.Y + 0.5f * halfWide, passed));
			addCloud(draw, middle, halfWide, (Int)(skyChance(heap, 0, 2) * SKY_CELLS_ACROSS * SKY_CELLS_DOWN), SKY_LIGHTS[STAGE_DUSK], HEAP_TINT);
		}
	});
}

/// the sky's picture, the camera as far up into it as up has it; FALSE while it is not whole
Bool drawShowcaseSky(Int stage, std::vector<Display::ShowcaseUnit> &team, const StagePaint &paint, const IRegion2D &board, const Vector2 &screen, float seconds, float up)
{
	UnitStage &s = showcaseSky();
	StageRoad &road = *s.road;
	ShowcaseFlight &flight = flightFor(stage, team);
	road.travelled = seconds * s.speed;
	const float risen = stageEase(LOAD_SHOWCASE_IN_CLOUD, 1.0f, up);
	const StageFlight height = UnitStage_flightAt(WWMath::Lerp(SHOWCASE_SKY_FROM, STAGE_FLIES_OVER, risen), 0.0f);
	StageMoment moment = UnitStage_flownMoment(road.climate, road.weather, road.daySeconds, height);
	moment.look.ridgeHeight = 0.0f;

	// it leans back less and less, and comes up to them as it does, which keeps them in the frame
	const float lean = SHOWCASE_SKY_TILT * (1.0f - risen);
	LoadShowcaseCamera camera = flight.camera;
	camera.pitch -= lean;
	camera.eye[2] += camera.eye[1] * tanf(lean);
	aimSet(s.set, camera, LoadShowcase_drift(seconds), board, screen.X, screen.Y);

	const float scale = (float)(board.hi.x - board.lo.x) / 1920.0f;
	const StageView view = stageView(*s.set.camera, camera, screen.X, screen.Y, scale);
	const StageBoard sky = skyBoard(view, scale);
	paintSky(s, paint, sky, moment, moment.look.glow);
	const std::vector<SkyCloud> clouds = paintOpenAir(s, paint, sky, view, moment, height);

	ShowcaseSceneClass &scene = *s.set.scene;
	beginExhaust(road);
	for (size_t i = 0; i < flight.flyers.size(); ++i)
	{
		StageUnit &craft = flight.flyers[i].craft;
		placeModel(craft.unit, flightPlace(craft, seconds));
		const Int seed = stage * LOAD_SHOWCASE_MOST + (Int)i;
		turnTurrets(craft.unit, seed * MAX_TURRETS, seconds, STAGE_TURRET_REST, STAGE_TURRET_SWING / LOAD_SHOWCASE_SCAN_TURN);
		runLoops(craft.unit, seed, seconds);
		trailVapour(*road.vapour, craft, view.eye, moment.look.haze, seconds);
		burnEngines(road, craft, view.eye, seconds);
		addToStage(s, craft.unit);
		scene.casters.insert(scene.casters.end(), craft.unit.parts.begin(), craft.unit.parts.end());
	}
	endExhaust(road);
	scene.shadowLo = flight.shadowLo;
	scene.shadowHi = flight.shadowHi;

	// from the air before anything stands in the picture, as drawUnitStage has it
	RenderPost::BeforeTransparent();
	Direct3D11_Compile_Off_Frame(flight.drawn);
	const Bool whole = renderSet(s.set);
	Direct3D11_Compile_Off_Frame(true);
	for (size_t i = 0; i < scene.casters.size(); ++i)
		scene.Remove_Render_Object(scene.casters[i]);
	scene.casters.clear();
	paint(stageSheet(s, SKY_CLOUD_SHEET), FALSE, [&](Render2DClass &draw) { addSkyClouds(draw, view, clouds, TRUE); });
	paintWayUp(paint, screen, up);
	if (Direct3D11_Is_Active())
	{
		W3DShaderManager::beginMainPostScene();
#if defined(_WIN32)
		DX11Post_Set_Depth_Of_Field(DX11_DEPTH_OF_FIELD_OFF, 0.0f, 0.0f);
#endif
		finishSet();
	}
	flight.drawn = flight.drawn || whole;
	if (!flight.drawn)
		return FALSE;

	for (size_t i = 0; i < flight.flyers.size(); ++i)
	{
		const ShowcaseFlyer &flyer = flight.flyers[i];
		team[flyer.unit].row = flyer.row;
		tellPlace(team[flyer.unit], *s.set.camera, flyer.feet, flyer.corners, screen);
	}
	return TRUE;
}

void closeShowcaseSky()
{
	for (size_t i = 0; i < s_flights.size(); ++i)
		for (size_t each = 0; each < s_flights[i].flyers.size(); ++each)
			releaseModel(s_flights[i].flyers[each].craft.unit);
	s_flights.clear();
	if (s_showSky)
		closeStage(s_showSky);
}

}	// namespace
