/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 4; tab-width: 4 -*-  */
/*
 * trackball.h
 * Copyright (C) 2021 sylvain <sylvain@debian>
 *
 * gcode is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 * 
 * gcode is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _TRACKBALL_H_
#define _TRACKBALL_H_

// la classe permet de créer des caméra trackball pour irrlicht
#include <irrlicht/irrlicht.h>

class CSceneNodeAnimatorCameraTrackball : public irr::scene::ISceneNodeAnimator
{

public :

    CSceneNodeAnimatorCameraTrackball(irr::gui::ICursorControl *cursorControl,
                                      const irr::core::vector3df& target,
                                      irr::f32 radius,
                                      irr::f32 rotateSpeed);

	virtual void animateNode(irr::scene::ISceneNode* node, irr::u32 timeMs);
	virtual bool OnEvent(const irr::SEvent& event);
	virtual irr::scene::ISceneNodeAnimator* createClone(irr::scene::ISceneNode* node, irr::scene::ISceneManager* newManager = 0);
	virtual bool isEventReceiverEnabled() const { return true; }

	void recadre();                                 // revient à la vue de départ

private :

	irr::gui::ICursorControl *m_cursorControl;      // allow operations on cursor
	irr::core::vector3df m_startTarget;
	irr::f32 m_startRadius;
	irr::core::vector3df m_target;
	irr::f32 m_radius;                              // distance from target
	irr::f32 m_rotateSpeed;                         // speed of fake world rotation
	bool m_rotating;                                // left mouse button
	bool m_panning;                                 // right mouse button
	irr::core::position2d<irr::f32> m_cursorPos;    // contain the cursor position
	irr::core::vector2df m_pan;                     // déplacement demandé, en fraction de l'écran
	irr::f32 m_yaw;
	irr::f32 m_pitch;
};

#endif // _TRACKBALL_H_
