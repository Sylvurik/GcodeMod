/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 4; tab-width: 4 -*-  */
/*
 * trackball.cc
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

#include <irrlicht/irrlicht.h>
#include <cmath>
#include "trackball.h"

using namespace irr;
using namespace core;
using namespace scene;
using namespace gui;

#define MAXANGLE 1.55f

CSceneNodeAnimatorCameraTrackball::CSceneNodeAnimatorCameraTrackball(
	ICursorControl *cursorControl,
	const vector3df& target,
	f32 radius,
	f32 rotateSpeed)
	: m_cursorControl(cursorControl),
	m_startTarget(target),
	m_startRadius(radius),
	m_rotateSpeed(rotateSpeed),
	m_rotating(false),
	m_panning(false)
{
	m_cursorPos = m_cursorControl->getRelativePosition();
	recadre();
}

void CSceneNodeAnimatorCameraTrackball::recadre()
{
	m_target = m_startTarget;
	m_radius = m_startRadius;
	m_pan = vector2df(0, 0);
	m_yaw = -2.0f; // vue de devant, légèrement de côté
	m_pitch = 0.6f;
}

bool CSceneNodeAnimatorCameraTrackball::OnEvent(const SEvent& event)
{
	if (event.EventType != EET_MOUSE_INPUT_EVENT)
	{
		return false;
	}
	switch (event.MouseInput.Event)
	{
		case EMIE_LMOUSE_PRESSED_DOWN: m_rotating = true; break;
		case EMIE_LMOUSE_LEFT_UP: m_rotating = false; break;
		case EMIE_RMOUSE_PRESSED_DOWN: m_panning = true; break;
		case EMIE_RMOUSE_LEFT_UP: m_panning = false; break;
		case EMIE_MOUSE_WHEEL:
			// un cran change la distance de 10 %: le zoom reste précis de près
			m_radius = clamp(m_radius * powf(0.9f, event.MouseInput.Wheel), m_startRadius / 100, m_startRadius * 10);
			break;
		case EMIE_MOUSE_MOVED:
		{
			position2df const cursor(m_cursorControl->getRelativePosition());
			vector2df const move(cursor - m_cursorPos);
			m_cursorPos = cursor;
			if (m_rotating)
			{
				m_yaw -= move.X * m_rotateSpeed;
				m_pitch = clamp(m_pitch + move.Y * m_rotateSpeed, -MAXANGLE, MAXANGLE);
			}
			else if (m_panning)
			{
				m_pan += move;
			}
			break;
		}
		default: return false;
	}
	return true;
}

void CSceneNodeAnimatorCameraTrackball::animateNode(ISceneNode* node, u32)
{
	if (!node || node->getType() != ESNT_CAMERA) { return; }
	ICameraSceneNode* camera = static_cast<ICameraSceneNode*>(node);

	vector3df const direction(cosf(m_pitch) * cosf(m_yaw), sinf(m_pitch), cosf(m_pitch) * sinf(m_yaw));

	if (m_pan.X != 0 || m_pan.Y != 0)
	{
		// le point sous la souris suit la souris
		vector3df const right(vector3df(0, 1, 0).crossProduct(-direction).normalize());
		vector3df const up((-direction).crossProduct(right).normalize());
		f32 const height(2 * m_radius * tanf(camera->getFOV() / 2));
		m_target += up * (m_pan.Y * height) - right * (m_pan.X * height * camera->getAspectRatio());
		m_pan = vector2df(0, 0);
	}
	camera->setTarget(m_target);
	camera->setPosition(m_target + direction * m_radius);
}

ISceneNodeAnimator* CSceneNodeAnimatorCameraTrackball::createClone(ISceneNode*, ISceneManager*)
{
	return 0;
}
