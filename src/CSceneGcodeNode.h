/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 4; tab-width: 4 -*-  */
/*
 * gcodeirrlicht.h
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

#ifndef _GCODEIRRLICHT_H_
#define _GCODEIRRLICHT_H_

#include <irrlicht/irrlicht.h>
#include <vector>
#include "gcodeobjet.h"

namespace irr
{
namespace scene
{
class CSceneGcodeNode : public irr::scene::ISceneNode
{
	 public :
		 CSceneGcodeNode (irr::scene::ISceneNode* parent, irr::scene::ISceneManager* scene, irr::s32 id=-1);

		 virtual void OnRegisterSceneNode();
		 virtual void render();

		 virtual const irr::core::aabbox3d<irr::f32>& getBoundingBox() const;
		 virtual irr::u32 getMaterialCount() const;
		 virtual irr::video::SMaterial& getMaterial(irr::u32 i);

		 void setGcode(const Gcodeobjet& model);
		 void setComparaison(const Gcodeobjet& model);// deuxième fichier, affiché en gris clair

		 // affichage //
		 int couche;         // dernière couche affichée
		 bool seule;         // n'affiche que cette couche
		 bool vide;          // affiche les déplacements à vide
		 bool comparaison;   // affiche le deuxième fichier

	 private :
		 // des lignes rangées par couche: fin[c] est le nombre de sommets jusqu'à la couche c
		 struct Lignes
		 {
			 std::vector<irr::video::S3DVertex> sommets;
			 std::vector<irr::u32> fin;
		 };
		 void ajoute(Lignes& lignes, const Gcodeobjet& model, bool travail, bool colore);
		 void dessine(const Lignes& lignes);

		 irr::core::aabbox3d<irr::f32> m_box;
		 irr::video::SMaterial m_material;
		 std::vector<irr::u32> m_indices;
		 Lignes m_travail;
		 Lignes m_vide;
		 Lignes m_comparaison;
		 bool m_boxVide;
};
}
}

#endif // _GCODEIRRLICHT_H_
