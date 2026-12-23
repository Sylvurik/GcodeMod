/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 4; tab-width: 4 -*-  */
/*
 * main.cc
 * Copyright (C) 2020 sylvain <sylvain@debian>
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

#include <sys/stat.h>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <eigen3/Eigen/Dense>
#include "mcode.h"
#include "header.h"
#include "gcodeobjet.h"
#ifndef SANS_VUE
#include "irrlicht_function.h"
#endif

using namespace std;
using namespace Eigen;

// lit un nombre par axe
static VectorXd lirevecteur()
{
	if ( argExtra.size() != ndim.size() )
	{
		erreur("-a " + action + " demande une valeur par axe (" + ndim + ")");
	}
	VectorXd vecteur(ndim.size());
	for ( size_t i(0) ; i < ndim.size() ; i++ )
	{
		vecteur(i) = stringtodouble(argExtra[i]);
	}
	return vecteur;
}

// lit les vecteurs de la base: X1,0,0 Y0,1,0 Z0,0,1
static MatrixXd lirebase()
{
	size_t const n(ndim.size());
	MatrixXd matrice(MatrixXd::Zero(n, n));
	vector<bool> donne(n, false);

	if ( argExtra.size() != n )
	{
		erreur("-a changebase demande un vecteur par axe (" + ndim + ")");
	}
	for ( size_t i(0) ; i < n ; i++ )
	{
		size_t const axe(argExtra[i].empty() ? string::npos : ndim.find(argExtra[i][0]));
		if ( axe == string::npos || donne[axe] )
		{
			erreur("'" + argExtra[i] + "' doit commencer par un axe de " + ndim + ", donné une seule fois");
		}
		vector<string> const valeurs(cutsep(argExtra[i].substr(1), ','));
		if ( valeurs.size() != n )
		{
			erreur("'" + argExtra[i] + "' doit contenir une coordonnée par axe (" + ndim + ")");
		}
		donne[axe] = true;
		for ( size_t j(0) ; j < n ; j++ )
		{
			matrice(j, axe) = stringtodouble(valeurs[j]);
		}
	}
	if ( !FullPivLU<MatrixXd>(matrice).isInvertible() )
	{
		erreur("les vecteurs de la base ne sont pas indépendants");
	}
	return matrice;
}

static bool memefichier(const string& a, const string& b)
{
	struct stat sa, sb;
	return stat(a.c_str(), &sa) == 0 && stat(b.c_str(), &sb) == 0 &&
	       sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

int main(int argc, char* argv[])
{
	optreader(argc, argv);

	bool const lecture(action == "min" || action == "max" || action == "view");
	bool const ecriture(action == "mcode" || action == "changebase" || action == "translation" ||
	                    action == "inchtomm" || action == "mmtoinch" || action == "clearance");
	if ( !lecture && !ecriture )
	{
		erreur(action.empty() ? "pas d'action (-a)" : "action inconnue " + action);
	}
	if ( ecriture && outFile.empty() )
	{
		erreur("pas de fichier de sortie (-o)");
	}

	// vérifie les arguments avant de toucher aux fichiers
	VectorXd vecteur;
	MatrixXd matrice;
	if ( action == "changebase" )
	{
		matrice = lirebase();
	}
	else if ( action == "translation" || action == "clearance" )
	{
		vecteur = lirevecteur();
	}
	else if ( !argExtra.empty() )
	{
		erreur("argument en trop: " + argExtra[0]);
	}

	ifstream inDoc(inFile.c_str());
	if ( !inDoc )
	{
		erreur("impossible de lire le fichier d'entrée '" + inFile + "'");
	}
	if ( ecriture && memefichier(inFile, outFile) )
	{
		erreur("le fichier de sortie est le fichier d'entrée");
	}

	cout << "[ . ] Chargement du .gcode" << endl;
	Gcodeobjet model(inDoc, ndim);

	if ( action == "min" || action == "max" )
	{
		cout << "[ a ] " << (action == "min" ? "minimum" : "maximum") << endl;
		for ( unsigned int i(0) ; i < model.haxis() ; i++ )
		{
			cout << "[ " << ndim[i] << " ] ";
			if ( model.used(i) )
			{
				cout << (action == "min" ? model.min(i) : model.max(i)) << endl;
			}
			else
			{
				cout << "aucune position" << endl;
			}
		}
		return 0;
	}
	if ( action == "view" )
	{
#ifdef SANS_VUE
		erreur("programme compilé sans la visualisation");
#else
		return render(&model);
#endif
	}

	if ( action == "changebase" )
	{
		cout << "[ a ] changement de base" << endl;
		model.base(matrice);
	}
	else if ( action == "translation" )
	{
		cout << "[ a ] translation" << endl;
		model.move(vecteur);
	}
	else if ( action == "clearance" )
	{
		cout << "[ a ] compensation du jeu mécanique" << endl;
		model.clearance(vecteur);
	}
	else if ( action == "inchtomm" )
	{
		cout << "[ a ] conversion des pouces en millimètres" << endl;
		model.tomm();
	}
	else if ( action == "mmtoinch" )
	{
		cout << "[ a ] conversion des millimètres en pouces" << endl;
		model.toinch();
	}

	cout << "[ s ] création du nouveau .gcode" << endl;
	ofstream outDoc(outFile.c_str(), ios::trunc | ios::binary);
	if ( action == "mcode" )
	{
		vector<bool> actif(model.haxis(), false);
		for ( unsigned int i(0) ; i < model.hline() ; i++ )
		{
			if ( model.isCommand(i) )
			{
				outDoc << mcode(model.moved(i), actif);
			}
			outDoc << model.getLine(i);
		}
	}
	else
	{
		model.save(outDoc);
	}
	outDoc.close();
	if ( !outDoc )
	{
		erreur("impossible d'écrire le fichier de sortie '" + outFile + "'");
	}
	return 0;
}
