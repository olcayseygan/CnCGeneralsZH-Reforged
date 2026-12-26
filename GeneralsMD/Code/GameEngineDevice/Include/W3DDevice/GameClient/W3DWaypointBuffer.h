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

// FILE: W3DWaypointBuffer.h ////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Electronic Arts Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2002 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:   Command & Conquers: Generals
//
// File name: W3DWaypointBuffer.h
//
// Created:   Kris Morness, October 2002
//
// Desc:      Draw buffer to handle all the waypoints in the scene. Waypoints
//            are rendered after terrain, after roads & bridges, and after
//            global fog, but before structures, objects, units, trees, etc.
//            This way if we have two waypoints at the bottom of a hill but
//            going through the hill, the line won't get cut off. However, 
//            structures and units on top of paths will render above it. Waypoints
//            are only shown for selected units while in waypoint plotting mode.
//
//-----------------------------------------------------------------------------

#pragma once

#ifndef __W3D_WAYPOINT_BUFFER_H
#define __W3D_WAYPOINT_BUFFER_H

//-----------------------------------------------------------------------------
//           Includes                                                      
//-----------------------------------------------------------------------------
#include "always.h"
#include "rendobj.h"
#include "w3d_file.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "shader.h"
#include "vertmaterial.h"
#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include <vector>

class SegmentedLineClass;
class Player;
class Object;

class W3DWaypointBuffer 
{	
	friend class HeightMapRenderObjClass;
public:

	W3DWaypointBuffer(void);
	~W3DWaypointBuffer(void);

	void takeReadsForRender(void);	///< the order hints, rally lines and pucks, read at the render's sync point
	void drawWaypoints(RenderInfoClass &rinfo);	///< draws what takeReadsForRender took
	void freeWaypointBuffers();
	static Real orderSurfaceZ( Real x, Real y );	///< the drawn ground, a standing bridge's deck or the water, whichever is on top; sync point only

private:
	enum DrawKind { DRAW_PUCK, DRAW_LINE, DRAW_OUTPOST_LINE, DRAW_OUTLINE_WHITE, DRAW_OUTLINE_RED, DRAW_RING, DRAW_RING_GLOW, DRAW_ORDER_LINE, DRAW_ORDER_MARK };
	struct WaypointDraw
	{
		DrawKind kind;
		Bool orderHint;		///< not in the water's mirror pass
		Int first;
		Int count;
		Vector3 color;		///< DRAW_RING, DRAW_RING_GLOW, DRAW_ORDER_LINE and DRAW_ORDER_MARK only: colour, ribbon width and opacity
		Real width;
		Real opacity;
	};
	void record( DrawKind kind, Bool orderHint, Int count, const Vector3 *points );
	void recordRing( DrawKind kind, Int count, const Vector3 *points, const Vector3& color, Real width, Real opacity );

	/** One selected unit's circle on the ground; the selection's circles are drawn as their union */
	struct SelectionCircle
	{
		Real x, y, r;
		Real waterZ;							///< the water's surface when the unit stands in water, else a floor far below
		PathfindLayerEnum layer;
		Vector3 color;
		Real pulse;								///< seconds since the unit was ordered to attack, negative when not lately
	};
	void takeRingView( void );
	void takeSelectionRings( void );
	Bool insideOtherCircle( Int self, Real x, Real y ) const;
	///< m_ringPoints as a closed loop, without a crack where its ends meet, and an attack order's rising copies
	void recordRingLoop( const Vector3& color, Real pulse = -1.0f, Bool withGlow = TRUE, Bool withLine = TRUE );
	Real ringGroundZ( const SelectionCircle& c, Real x, Real y, Real liftScale = 1.0f ) const;
	Real orderGroundZ( Real x, Real y ) const;
	///< the additive glow under it, then the line, bevelled and cut to length
	void recordRingLine( Int count, const Vector3 *points, const Vector3& color, Real alpha = 1.0f, Bool withGlow = TRUE, Bool withLine = TRUE );
	void addSelectionCircle( const Coord3D& pos, Real radius, PathfindLayerEnum layer, const Vector3& color, Real pulse );
	void recordStructureOutline( const Object *obj );	///< a selected building's line round its footprint
	///< a ring of order line round a point: an end or joint, or a mark on water; with a ground, a target's ring riding it, depth tested
	void recordOrderMark( const Vector3& at, Real radius, const Vector3& color, Real width, Real opacity, const SelectionCircle *ground = NULL );
	Bool orderTargetRing( ObjectID id, SelectionCircle& ring ) const;	///< the ground round a unit an order is aimed at, FALSE for a building, an aircraft or a hidden model
	void recordOrderLine( const Vector3& start, const Vector3& end, Bool airborne, const Vector3& color, Real width, Real opacity );
	void recordFlowingDashes( const Vector3& start, const Vector3& end, Real arch, const Vector3& color, Real width );
	void takeBuilderLines( Real width );	///< from every builder of the player's to the building it goes to put up
	void takeWaterMarks( void );											///< the click marker and destination dots on water, after the water
	TextureClass *rimTexture( void );									///< the ribbon's colour between two dark rims, made on first use
	TextureClass *m_rimTexture;
	std::vector<Vector3> m_pulsePoints;
	static Vector3 ringColor( const Player *owner );
	std::vector<ObjectID> m_selectedNexus;		///< the Angry Mobs in this picture's selection
	void recordRingPieces( DrawKind kind, const Vector3& color, Real width, Real opacity, Real behind );
	Vector3 m_ringCamera;											///< the eye at the sync point; the glow lies behind the line along its rays
	std::vector<Vector3> m_cleanPoints;
	std::vector<Vector3> m_bevelPoints;
	std::vector<Vector3> m_piecePoints;
	std::vector<SelectionCircle> m_circles;		///< this picture's selection circles
	std::vector<Int> m_circleNear;						///< for each circle, the circles it overlaps, at m_circleNearFirst
	std::vector<Int> m_circleNearFirst;
	std::vector<Vector3> m_ringPoints;
	std::vector<Int> m_circleGroup;						///< per circle, the first circle of the touching group it belongs to
	std::vector<Bool> m_groupInView;					///< per group, indexed by that first circle: some circle of it is in the camera's view
	std::vector<Int> m_groupStack;						///< the walk that fills m_circleGroup
	std::vector<Bool> m_ringInside;						///< per sample of the circle being traced: under another circle
	std::vector<Vector3> m_runPoints;					///< every circle's uncovered arcs, end to end
	std::vector<Int> m_runFirst;							///< where each arc starts in m_runPoints
	std::vector<Int> m_runCircle;							///< whose arc it is
	std::vector<Bool> m_runUsed;							///< already joined into a loop
	std::vector<Vector3> m_loopPoints;
	Real m_ringWidthScale;
	Real m_orderWidthScale;		///< the order marks': under Classic the zoom out to the farthest the camera goes, under Reforged GROUND_MARKS_ZOOM
	Real m_orderLineZoomScale;	///< the order and rally lines': always follows camera zoom so lines stay visible when zoomed out

	std::vector<WaypointDraw> m_draws;		///< this picture's pucks and lines, in the order they render
	std::vector<Vector3> m_drawPoints;

  void setDefaultLineStyle();
	void setLineStyle( SegmentedLineClass *line, DrawKind kind );	///< a rally line's laser, or a ring's, outline's or order line's rimmed colour
	void queueLine( const WaypointDraw& draw, Vector3 *points );	///< hand the points to a pooled line object (not rendered yet)
	void renderQueuedLines( RenderInfoClass &rinfo );			///< render every queued line; all stay deferred on the static sort list together

	RenderObjClass *m_waypointNodeRobj;
	SegmentedLineClass *m_line;
	TextureClass *m_texture;
	std::vector<SegmentedLineClass *> m_linePool;				///< one line object per line drawn this frame, grown on demand
	std::vector<DrawKind> m_linePoolKinds;							///< what each pooled line is this frame; outlines render under the sun receiver exclusion
	std::vector<Coord3D> m_outlineTrace;								///< a building outline's points, reused frame to frame
	std::vector<Vector3> m_outlinePoints;
	Int m_linesUsed;
};

#endif  // end __W3D_WAYPOINT_BUFFER_H
