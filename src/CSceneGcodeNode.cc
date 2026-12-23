/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 4; tab-width: 4 -*-  */
/*
 * gcodeirrlicht.cc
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

#include "CSceneGcodeNode.h"
#include <algorithm>

using namespace irr;
using namespace core;
using namespace scene;
using namespace video;

// du violet (bas) au jaune (haut)
static SColor couleur(f32 t)
{
	static const int palette[][3] = { { 122, 82, 199 }, { 66, 120, 200 }, { 38, 160, 160 },
	                                  { 90, 200, 100 }, { 253, 231, 60 } };
	f32 const x(clamp(t, 0.0f, 1.0f) * 4);
	int const i(std::min(static_cast<int>(x), 3));
	f32 const r(x - i);
	return SColor(255, static_cast<u32>(palette[i][0] + r * (palette[i + 1][0] - palette[i][0])),
	                   static_cast<u32>(palette[i][1] + r * (palette[i + 1][1] - palette[i][1])),
	                   static_cast<u32>(palette[i][2] + r * (palette[i + 1][2] - palette[i][2])));
}

// Irrlicht a Y vers le haut
static vector3df point(const Eigen::Vector3d& p)
{
	return vector3df(p.x(), p.z(), p.y());
}

CSceneGcodeNode::CSceneGcodeNode(ISceneNode* parent, ISceneManager* scene, s32 id)
: ISceneNode(parent, scene, id), couche(0), seule(false), vide(false), comparaison(true), m_boxVide(true)
{
	m_material.Lighting = false; // les couleurs sont celles des sommets
}

void CSceneGcodeNode::OnRegisterSceneNode ()
{
	if (IsVisible)
	{
		SceneManager->registerNodeForRendering(this);
	}
	ISceneNode::OnRegisterSceneNode ();
}

void CSceneGcodeNode::dessine(const Lignes& lignes)
{
	if (lignes.fin.empty())
	{
		return;
	}
	int const derniere(std::min(couche, static_cast<int>(lignes.fin.size()) - 1));
	if (seule && derniere < couche)
	{
		return;
	}
	u32 const fin(lignes.fin[derniere]);
	u32 debut(seule && derniere > 0 ? lignes.fin[derniere - 1] : 0);

	// par paquets, pour ne pas dépasser les limites de la carte graphique
	u32 const PAQUET(60000);
	for ( ; debut < fin ; debut += PAQUET)
	{
		u32 const n(std::min(PAQUET, fin - debut));
		SceneManager->getVideoDriver()->drawVertexPrimitiveList(&lignes.sommets[debut], n, &m_indices[0], n / 2,
		                                                        EVT_STANDARD, EPT_LINES, EIT_32BIT);
	}
}

void CSceneGcodeNode::render()
{
	IVideoDriver* driver = SceneManager->getVideoDriver();

	driver->setTransform(irr::video::ETS_WORLD, AbsoluteTransformation);
	driver->setMaterial(m_material);
	driver->draw3DBox(m_box, SColor(255,90,90,100));

	if (comparaison)
	{
		dessine(m_comparaison);
	}
	if (vide)
	{
		dessine(m_vide);
	}
	dessine(m_travail);
}

void CSceneGcodeNode::ajoute(Lignes& lignes, const Gcodeobjet& model, bool travail, bool colore)
{
	std::vector<Segment> const& segments(model.getSegments());
	lignes.sommets.clear();
	lignes.fin.assign(model.layers() + 1, 0);

	for (size_t i(0) ; i < segments.size() ; i++)
	{
		Segment const& s(segments[i]);
		if (s.sur && s.travail == travail && s.debut != s.fin)
		{
			SColor c(colore ? couleur(model.layers() > 1 ? (s.couche - 1.0f) / (model.layers() - 1) : 0.5f)
			                : SColor(255,210,210,210));
			if (!travail)
			{
				c = SColor(255,200,80,60);
			}
			lignes.sommets.push_back(S3DVertex(point(s.debut), vector3df(0,1,0), c, vector2df(0,0)));
			lignes.sommets.push_back(S3DVertex(point(s.fin), vector3df(0,1,0), c, vector2df(0,0)));

			if (travail)
			{
				if (m_boxVide)
				{
					m_box.reset(point(s.debut));
					m_boxVide = false;
				}
				m_box.addInternalPoint(point(s.debut));
				m_box.addInternalPoint(point(s.fin));
			}
		}
		lignes.fin[s.couche] = lignes.sommets.size(); // les couches se suivent dans le fichier
	}
	for (size_t i(1) ; i < lignes.fin.size() ; i++)
	{
		lignes.fin[i] = std::max(lignes.fin[i], lignes.fin[i - 1]);
	}
	for (u32 i(m_indices.size()) ; i < 60000 ; i++)
	{
		m_indices.push_back(i);
	}
}

void CSceneGcodeNode::setGcode(const Gcodeobjet& model)
{
	ajoute(m_travail, model, true, true);
	ajoute(m_vide, model, false, true);
	couche = model.layers();
}

void CSceneGcodeNode::setComparaison(const Gcodeobjet& model)
{
	ajoute(m_comparaison, model, true, false);
}

const aabbox3d<f32>& CSceneGcodeNode::getBoundingBox() const
{
	return m_box;
}

u32 CSceneGcodeNode::getMaterialCount () const
{
	return 1;
}

SMaterial& CSceneGcodeNode::getMaterial(u32)
{
	return m_material;
}
