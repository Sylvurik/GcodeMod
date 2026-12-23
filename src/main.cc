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
#include <cmath>
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <eigen3/Eigen/Dense>
#include "analyse.h"
#include "mcode.h"
#include "header.h"
#include "filereader.h"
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

// Calcule la base à partir de mesures: XY89.5 (angle en degrés entre les axes)
// ou XY141.8,141 (diagonales d'un carré imprimé, la première part du coin X min Y min)
static MatrixXd mesurebase()
{
	static const string axes("XYZ");
	static double const RADIAN(3.14159265358979323846 / 180);
	Matrix3d cosinus(Matrix3d::Identity()); // cosinus de l'angle entre chaque paire d'axes

	if ( argExtra.empty() )
	{
		erreur("-a skew demande au moins une mesure, ex: XY89.5 ou XY141.8,141");
	}
	for ( size_t n(0) ; n < argExtra.size() ; n++ )
	{
		string const& arg(argExtra[n]);
		size_t const a(arg.size() < 3 ? string::npos : axes.find(arg[0]));
		size_t const b(arg.size() < 3 ? string::npos : axes.find(arg[1]));
		if ( a == string::npos || b == string::npos || a == b )
		{
			erreur("'" + arg + "' doit commencer par un plan: XY, XZ ou YZ");
		}
		if ( ndim.find(axes[a]) == string::npos || ndim.find(axes[b]) == string::npos )
		{
			erreur("'" + arg + "': axe absent de -d " + ndim);
		}
		if ( cosinus(a, b) != 0 )
		{
			erreur("'" + arg + "': plan donné deux fois");
		}

		vector<string> const valeurs(cutsep(arg.substr(2), ','));
		double c(0);
		if ( valeurs.size() == 1 )
		{
			c = cos(stringtodouble(valeurs[0]) * RADIAN);
		}
		else if ( valeurs.size() == 2 )
		{
			double const d1(stringtodouble(valeurs[0])), d2(stringtodouble(valeurs[1]));
			if ( d1 <= 0 || d2 <= 0 )
			{
				erreur("'" + arg + "': les diagonales doivent être positives");
			}
			// côtés égaux: d1² = 2c²(1 + cos), d2² = 2c²(1 - cos)
			c = (d1 * d1 - d2 * d2) / (d1 * d1 + d2 * d2);
		}
		else
		{
			erreur("'" + arg + "' doit contenir un angle ou deux diagonales");
		}
		double const angle(acos(c) / RADIAN);
		if ( !(angle > 60 && angle < 120) )
		{
			erreur("'" + arg + "': l'angle entre les axes doit être entre 60 et 120 degrés");
		}
		cout << "[ i ] angle " << axes[a] << axes[b] << " : " << angle << " degrés" << endl;
		cosinus(a, b) = cosinus(b, a) = c;
	}

	// Vecteurs de longueur 1 ayant ces angles: X sert de référence et Y reste dans le plan XY
	LLT<Matrix3d> const llt(cosinus);
	if ( llt.info() != Success )
	{
		erreur("ces angles sont impossibles ensemble");
	}
	Matrix3d const vecteurs(llt.matrixU());

	size_t const n(ndim.size());
	MatrixXd matrice(MatrixXd::Identity(n, n));
	for ( size_t i(0) ; i < n ; i++ )
	{
		for ( size_t j(0) ; j < n ; j++ )
		{
			size_t const a(axes.find(ndim[i])), b(axes.find(ndim[j]));
			if ( a != string::npos && b != string::npos )
			{
				matrice(i, j) = vecteurs(a, b);
			}
		}
	}

	cout << "[ i ] équivalent à: -d " << ndim << " -a changebase";
	for ( size_t j(0) ; j < n ; j++ )
	{
		cout << ' ' << ndim[j];
		for ( size_t i(0) ; i < n ; i++ )
		{
			cout << (i ? "," : "") << ecrirenombre(matrice(i, j), 8);
		}
	}
	cout << endl;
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

	bool const lecture(action == "min" || action == "max" || action == "view" || action == "analyse");
	bool const ecriture(action == "mcode" || action == "skew" || action == "changebase" || action == "translation" ||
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
	double acceleration(0);
	if ( action == "changebase" )
	{
		matrice = lirebase();
	}
	else if ( action == "skew" )
	{
		matrice = mesurebase();
	}
	else if ( action == "translation" || action == "clearance" )
	{
		vecteur = lirevecteur();
	}
	else if ( action == "analyse" && argExtra.size() == 1 )
	{
		acceleration = stringtodouble(argExtra[0]);
		if ( acceleration <= 0 )
		{
			erreur("l'accélération doit être positive");
		}
	}
	else if ( action == "view" && argExtra.size() == 1 )
	{
		// fichier à comparer, lu plus loin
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
	if ( action == "analyse" )
	{
		cout << "[ a ] analyse" << endl;
		analyse(model, acceleration);
		return 0;
	}
	if ( action == "view" )
	{
#ifdef SANS_VUE
		erreur("programme compilé sans la visualisation");
#else
		if ( argExtra.empty() )
		{
			return render(&model, NULL);
		}
		ifstream autreDoc(argExtra[0].c_str());
		if ( !autreDoc )
		{
			erreur("impossible de lire le fichier à comparer '" + argExtra[0] + "'");
		}
		Gcodeobjet const autre(autreDoc, ndim);
		return render(&model, &autre);
#endif
	}

	if ( action == "changebase" || action == "skew" )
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
