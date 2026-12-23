/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 4; tab-width: 4 -*-  */
/*
 * gcodeobjet.cc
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

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iostream>
#include <map>
#include <string>
#include <eigen3/Eigen/Dense>
#include "gcodeobjet.h"
#include "filereader.h"

using namespace std;
using Eigen::MatrixXd;
using Eigen::VectorXd;

static double const PI(3.14159265358979323846);
static double const TOLERANCE_COUCHE(0.04); // écart de hauteur (mm) qui fait changer de couche
static double const TOLERANCE_ARC(0.01); // écart max (mm) entre un arc et ses segments

// position corrigée = matrice * position + translation (+ compensation du jeu)
struct Gcodeobjet::Correction
{
	MatrixXd matrice;
	VectorXd translation;
	VectorXd jeu;

	explicit Correction(int n)
		: matrice(MatrixXd::Identity(n, n)), translation(VectorXd::Zero(n)), jeu(VectorXd::Zero(n)) {}
};

// messages d'avertissement: un seul par problème, avec le numéro de la première ligne
class Avertissements
{
public:
	void ajoute(const string& message, size_t ligne)
	{
		pair<size_t, size_t>& a(liste[message]);
		if ( a.second++ == 0 )
		{
			a.first = ligne;
		}
	}
	~Avertissements()
	{
		for ( map<string, pair<size_t, size_t> >::iterator i(liste.begin()) ; i != liste.end() ; ++i )
		{
			cerr << "[ ! ] " << i->first << " (ligne " << i->second.first;
			if ( i->second.second > 1 )
			{
				cerr << ", " << i->second.second << " fois";
			}
			cerr << ")" << endl;
		}
	}
private:
	map<string, pair<size_t, size_t> > liste;
};

// numéro d'un G-code en dixièmes: G92.1 -> 921
static int gcode(const Mot& mot)
{
	return static_cast<int>(lround(mot.valeur * 10));
}

// commentaire de changement de couche: ;LAYER_CHANGE (PrusaSlicer), ;LAYER:3 (Cura),
// ; CHANGE_LAYER (Bambu), ; layer 3 (Simplify3D)
static bool commentairecouche(const string& texte)
{
	size_t i(texte.find(';'));
	if ( i == string::npos || (i = texte.find_first_not_of("; \t", i)) == string::npos )
	{
		return false;
	}
	string mot(texte.substr(i, 13));
	for ( size_t n(0) ; n < mot.size() ; n++ )
	{
		mot[n] = static_cast<char>(toupper(static_cast<unsigned char>(mot[n])));
	}
	return mot.compare(0, 12, "LAYER_CHANGE") == 0 || mot.compare(0, 12, "CHANGE_LAYER") == 0 ||
	       (mot.size() > 6 && (mot.compare(0, 6, "LAYER:") == 0 || mot.compare(0, 6, "LAYER ") == 0) &&
	        string("-0123456789").find(mot[6]) != string::npos);
}

// G-codes qui changent seulement l'état de la machine
static bool gmodal(int code)
{
	return code == 70 || code == 80 || (code >= 170 && code <= 210) || code == 400 || code == 430 ||
	       code == 490 || (code >= 540 && code <= 640) || code == 800 ||
	       code == 900 || code == 901 || code == 910 || code == 911 || (code >= 930 && code <= 990);
}

static string nomg(int code)
{
	return "G" + ecrirenombre(code / 10.0, 1);
}

// Suit l'état de la machine ligne par ligne et applique la correction.
class Gcodeobjet::Parcours
{
public:
	// sortie == NULL: analyse seule
	Parcours(Gcodeobjet& objet, const Correction& correction, vector<string>* sortie);
	void ligne(const string& texte);

private:
	typedef map<int, string> Valeurs;

	bool relatif(int i) const { return i == axeE ? relE : rel; }
	bool longueur(int i) const { return i < utiles || string("ABC").find(axes[i]) == string::npos; }
	int decimales() const { return unite == 1.0 ? 5 : 6; }
	double precision() const { return pow(10.0, -decimales()); }

	void ecrire(const string& texte) { if ( sortie ) { sortie->push_back(texte); } }
	void averti(const string& message) { if ( sortie ) { avertissements.ajoute(message, numero); } }
	void oublie(int i);
	void changeunite(double nouvelle);
	void note(const VectorXd& depart, const VectorXd& point, const vector<bool>& connuAvant);
	void pause(double secondes);
	Valeurs avance(const VectorXd& cible, const vector<bool>& cite, const Ligne* origine);
	void mouvement(const Ligne& l, int g);
	void arc(const Ligne& l, const VectorXd& cible, const vector<bool>& cite);
	void origine(const Ligne& l);

	Gcodeobjet& objet;
	Correction corr;
	vector<string>* sortie;
	Avertissements avertissements;
	size_t numero;

	string axes;   // axes de l'utilisateur, puis tous les autres axes possibles
	int utiles;    // nombre d'axes de l'utilisateur
	int axeE;
	bool lineaire; // la matrice est l'identité et il n'y a pas de jeu à compenser

	VectorXd p;          // position du fichier d'origine
	VectorXd q;          // position réellement écrite
	VectorXd decalage;   // translation + jeu
	vector<bool> connu;  // position donnée en absolu au moins une fois
	vector<bool> cale;   // q correspond à la position corrigée complète
	vector<bool> bouge;  // axes qui bougent pendant la ligne

	bool rel, relE, relEexplicite, centreAbsolu;
	int plan;   // 17, 18 ou 19
	int modal;  // dernier mouvement: 0 à 3
	double unite; // en mm; 25.4 pour les pouces
	bool uniteConnue;

	// pour l'analyse, en mm
	Eigen::Vector3d decalageG92; // ajouté à la position pour retrouver la position physique
	double vitesse;              // mm/s
	double accelTravail, accelRapide;
	int repere;
};

Gcodeobjet::Parcours::Parcours(Gcodeobjet& o, const Correction& c, vector<string>* s)
	: objet(o), corr(1), sortie(s), numero(0), axes(o.axis), utiles(o.naxis),
	  rel(false), relE(false), relEexplicite(false), centreAbsolu(false),
	  plan(17), modal(1), unite(1.0), uniteConnue(false),
	  decalageG92(0, 0, 0), vitesse(0), accelTravail(0), accelRapide(0), repere(0)
{
	string const possibles("XYZABCUVWE");
	for ( size_t i(0) ; i < possibles.size() ; i++ )
	{
		if ( axes.find(possibles[i]) == string::npos )
		{
			axes += possibles[i];
		}
	}
	int const n(axes.size());
	axeE = axes.find('E');

	// les axes que l'utilisateur n'a pas choisis restent inchangés
	corr = Correction(n);
	corr.matrice.topLeftCorner(utiles, utiles) = c.matrice;
	corr.translation.head(utiles) = c.translation;
	corr.jeu.head(utiles) = c.jeu;
	lineaire = corr.matrice.isIdentity(1e-12) && corr.jeu.isZero(0);

	p = q = VectorXd::Zero(n);
	decalage = corr.translation + corr.jeu;
	connu.assign(n, false);
	cale.assign(n, false);
}

void Gcodeobjet::Parcours::oublie(int i)
{
	p(i) = q(i) = 0;
	connu[i] = cale[i] = false;
	size_t const xyz(string("XYZ").find(axes[i]));
	if ( xyz != string::npos )
	{
		decalageG92(xyz) = 0;
	}
}

void Gcodeobjet::Parcours::changeunite(double nouvelle)
{
	if ( uniteConnue && nouvelle != unite )
	{
		for ( size_t i(0) ; i < axes.size() ; i++ )
		{
			if ( longueur(i) )
			{
				double const k(unite / nouvelle);
				p(i) *= k;
				q(i) *= k;
				decalage(i) *= k;
				corr.translation(i) *= k;
				corr.jeu(i) *= k;
			}
		}
	}
	unite = nouvelle;
	uniteConnue = true;
}

// un arrêt complet, même de durée nulle
void Gcodeobjet::Parcours::pause(double secondes)
{
	if ( sortie )
	{
		return;
	}
	Segment s = Segment();
	s.debut = s.fin = objet.segments.empty() ? Eigen::Vector3d(0, 0, 0) : objet.segments.back().fin;
	s.pause = secondes;
	s.repere = repere;
	objet.segments.push_back(s);
}

void Gcodeobjet::Parcours::note(const VectorXd& depart, const VectorXd& point, const vector<bool>& connuAvant)
{
	if ( sortie )
	{
		return;
	}
	Segment s = Segment();
	s.sur = true;
	for ( int i(0) ; i < 3 ; i++ )
	{
		int const a(axes.find("XYZ"[i]));
		s.debut(i) = depart(a) * unite + decalageG92(i);
		s.fin(i) = point(a) * unite + decalageG92(i);
		s.sur = s.sur && (connuAvant[a] || relatif(a) || point(a) == depart(a));
	}
	s.extrusion = (point(axeE) - depart(axeE)) * unite;
	s.longueur = (s.fin - s.debut).norm();
	if ( s.longueur == 0 )
	{
		VectorXd autres(point - depart); // axes A B C U V W
		autres(axeE) = 0;
		s.longueur = autres.norm() * unite;
	}
	if ( s.longueur == 0 )
	{
		s.longueur = fabs(s.extrusion);
	}
	s.vitesse = vitesse;
	s.rapide = modal == 0;
	s.acceleration = s.rapide || s.extrusion == 0 ? accelRapide : accelTravail;
	s.repere = repere;
	objet.segments.push_back(s);

	for ( int i(0) ; i < utiles ; i++ )
	{
		if ( connu[i] )
		{
			objet.minValue(i) = objet.usedAxis[i] ? std::min(objet.minValue(i), point(i)) : point(i);
			objet.maxValue(i) = objet.usedAxis[i] ? std::max(objet.maxValue(i), point(i)) : point(i);
			objet.usedAxis[i] = true;
		}
	}
}

// Avance jusqu'à <cible> et donne les coordonnées à écrire. Un axe absent de la ligne
// (cite == faux) est ajouté quand la correction le fait bouger.
Gcodeobjet::Parcours::Valeurs Gcodeobjet::Parcours::avance(const VectorXd& cible, const vector<bool>& cite,
                                                          const Ligne* origine)
{
	Valeurs valeurs;
	VectorXd const ancien(decalage);

	for ( size_t i(0) ; i < axes.size() ; i++ )
	{
		// le jeu ne change que quand l'axe change de sens; à l'arrêt il garde sa compensation
		if ( corr.jeu(i) != 0 && (connu[i] || relatif(i)) && cible(i) != p(i) )
		{
			decalage(i) = corr.translation(i) + (cible(i) > p(i) ? 2 * corr.jeu(i) : 0);
		}
	}
	VectorXd const complet(corr.matrice * cible + decalage);
	VectorXd const variation(corr.matrice * (cible - p) + decalage - ancien);

	for ( size_t i(0) ; i < axes.size() ; i++ )
	{
		if ( cite[i] && !relatif(i) )
		{
			connu[i] = cale[i] = true;
		}
		double const but(cale[i] ? complet(i) : q(i) + variation(i));
		bool const change(fabs(but - q(i)) > 0.6 * precision());

		if ( !cite[i] && change && !connu[i] && !relatif(i) )
		{
			averti(string("axe ") + axes[i] + " non corrigé tant que sa position n'est pas donnée");
			continue;
		}
		if ( !cite[i] && !change )
		{
			continue;
		}

		double valeur(relatif(i) ? but - q(i) : but);
		string texte(ecrirenombre(valeur, decimales()));
		const Mot* mot(origine && cite[i] ? origine->cherche(axes[i]) : NULL);
		if ( mot && fabs(mot->valeur - valeur) < 0.5 * precision() )
		{
			valeur = mot->valeur; // inchangé: on garde l'écriture d'origine
			texte = origine->texte.substr(mot->debut + 1, mot->fin - mot->debut - 1);
		}
		else
		{
			valeur = round(valeur / precision()) * precision();
		}
		q(i) = relatif(i) ? q(i) + valeur : valeur;
		valeurs[i] = texte;
	}
	p = cible;
	return valeurs;
}

void Gcodeobjet::Parcours::mouvement(const Ligne& l, int g)
{
	VectorXd cible(p);
	vector<bool> cite(axes.size(), false);
	bool aucun(true);

	for ( size_t i(0) ; i < axes.size() ; i++ )
	{
		const Mot* mot(l.cherche(axes[i]));
		if ( mot && mot->aValeur )
		{
			cible(i) = relatif(i) ? p(i) + mot->valeur : mot->valeur;
			cite[i] = true;
			aucun = false;
			bouge[i] = cible(i) != p(i) || (!connu[i] && !relatif(i));
		}
	}

	if ( (g == 2 || g == 3) && (l.cherche('I') || l.cherche('J') || l.cherche('K') || l.cherche('R')) )
	{
		arc(l, cible, cite);
		return;
	}
	if ( aucun )
	{
		ecrire(l.texte);
		return;
	}
	VectorXd const depart(p);
	vector<bool> const connuAvant(connu);
	Valeurs const valeurs(avance(cible, cite, &l));
	note(depart, p, connuAvant);
	ecrire(ecrireligne(l, axes, valeurs, false));
}

void Gcodeobjet::Parcours::arc(const Ligne& l, const VectorXd& cible, const vector<bool>& cite)
{
	static const char* const plans[3][2] = { { "XY", "IJ" }, { "ZX", "KI" }, { "YZ", "JK" } };
	const char* const* noms(plans[plan - 17]);
	int const a(axes.find(noms[0][0])), b(axes.find(noms[0][1]));
	bool const antihoraire(modal == 3);
	VectorXd const depart(p);
	double const da(cible(a) - depart(a)), db(cible(b) - depart(b));
	double ca, cb; // centre
	bool droite(false);

	bouge[a] = bouge[b] = true;

	if ( const Mot* r = l.cherche('R') )
	{
		double const corde(hypot(da, db));
		droite = corde < 1e-9;
		double const h(sqrt(std::max(0.0, r->valeur * r->valeur - corde * corde / 4)));
		double const cote(antihoraire == (r->valeur > 0) ? h : -h);
		ca = depart(a) + da / 2 - (droite ? 0 : cote * db / corde);
		cb = depart(b) + db / 2 + (droite ? 0 : cote * da / corde);
	}
	else
	{
		const Mot* ma(l.cherche(noms[1][0]));
		const Mot* mb(l.cherche(noms[1][1]));
		ca = (ma ? ma->valeur : 0) + (centreAbsolu && ma ? 0 : depart(a));
		cb = (mb ? mb->valeur : 0) + (centreAbsolu && mb ? 0 : depart(b));
	}

	double const r0(hypot(depart(a) - ca, depart(b) - cb));
	double const r1(hypot(cible(a) - ca, cible(b) - cb));
	double const angle0(atan2(depart(b) - cb, depart(a) - ca));
	double balayage(atan2(cible(b) - cb, cible(a) - ca) - angle0);
	if ( antihoraire )
	{
		balayage += balayage <= 1e-9 ? 2 * PI : 0;
	}
	else
	{
		balayage -= balayage >= -1e-9 ? 2 * PI : 0;
	}
	const Mot* tours(l.cherche('P'));
	if ( tours && tours->valeur > 1 )
	{
		balayage += (antihoraire ? 2 : -2) * PI * (floor(tours->valeur) - 1);
	}
	if ( droite || r0 < 1e-9 )
	{
		averti("arc impossible, remplacé par une droite");
		droite = true;
	}

	double const tolerance(TOLERANCE_ARC / unite);
	double const pas(std::min(PI / 8, 2 * acos(std::max(0.0, 1 - tolerance / std::max(r0, r1)))));
	int const segments(droite ? 1 : std::max(1, static_cast<int>(ceil(fabs(balayage) / pas))));

	// Une translation garde un arc intact; toute autre correction déforme le cercle.
	VectorXd const attendu(corr.matrice * p + decalage);
	bool const decoupe(!lineaire || droite || (centreAbsolu && !decalage.isZero(0)) ||
	                   fabs(attendu(a) - q(a)) > precision() || fabs(attendu(b) - q(b)) > precision());
	vector<bool> citeArc(cite);
	citeArc[a] = citeArc[b] = true;

	vector<bool> const connuAvant(connu);
	VectorXd precedent(depart);
	Valeurs entier;
	if ( !decoupe )
	{
		entier = avance(cible, cite, &l);
	}
	for ( int s(1) ; s <= segments ; s++ )
	{
		double const t(static_cast<double>(s) / segments);
		VectorXd point(depart + t * (cible - depart));
		if ( s < segments )
		{
			double const angle(angle0 + t * balayage), rayon(r0 + t * (r1 - r0));
			point(a) = ca + rayon * cos(angle);
			point(b) = cb + rayon * sin(angle);
		}
		if ( decoupe )
		{
			Valeurs const valeurs(avance(point, citeArc, NULL));
			if ( s == 1 )
			{
				ecrire(ecrireligne(l, axes, valeurs, true));
			}
			else
			{
				string texte("G1");
				for ( Valeurs::const_iterator v(valeurs.begin()) ; v != valeurs.end() ; ++v )
				{
					texte += string(" ") + axes[v->first] + v->second;
				}
				ecrire(texte);
			}
		}
		note(precedent, point, connuAvant);
		precedent = point;
	}
	if ( !decoupe )
	{
		ecrire(ecrireligne(l, axes, entier, false));
	}
}

// G92: la machine ne bouge pas, mais sa position change de nom
void Gcodeobjet::Parcours::origine(const Ligne& l)
{
	VectorXd nouveau(p);
	vector<bool> cite(axes.size(), false);
	bool tous(true);

	for ( size_t i(0) ; i < axes.size() ; i++ )
	{
		if ( const Mot* mot = l.cherche(axes[i]) )
		{
			nouveau(i) = mot->valeur;
			cite[i] = true;
			tous = false;
		}
	}
	if ( tous ) // G92 seul: tous les axes à zéro
	{
		nouveau.setZero();
	}

	VectorXd const variation(corr.matrice * (nouveau - p));
	Valeurs valeurs;
	for ( size_t i(0) ; i < axes.size() ; i++ )
	{
		double const valeur(q(i) + variation(i));
		if ( tous )
		{
			connu[i] = true;
			q(i) = valeur;
			if ( fabs(valeur) > 0.6 * precision() )
			{
				valeurs[i] = ecrirenombre(valeur, decimales());
			}
		}
		else if ( cite[i] || (connu[i] && fabs(variation(i)) > 0.6 * precision()) )
		{
			const Mot* mot(l.cherche(axes[i]));
			connu[i] = true;
			q(i) = valeur;
			if ( !mot || fabs(mot->valeur - valeur) >= 0.5 * precision() )
			{
				valeurs[i] = ecrirenombre(valeur, decimales());
			}
		}
	}
	for ( int i(0) ; i < 3 ; i++ )
	{
		int const a(axes.find("XYZ"[i]));
		decalageG92(i) += (p(a) - nouveau(a)) * unite;
	}
	p = nouveau;

	if ( tous )
	{
		ecrire(l.texte);
		if ( !valeurs.empty() )
		{
			ecrire(ecrireligne(lireligne("G92"), axes, valeurs, false));
		}
	}
	else
	{
		ecrire(ecrireligne(l, axes, valeurs, false));
	}
}

void Gcodeobjet::Parcours::ligne(const string& texte)
{
	Ligne const l(lireligne(texte));
	bool aG(false), aAxe(false);
	int mouvementG(-1), autre(-1);
	bool g92(false), g28(false);
	char premier(0);

	numero++;
	bouge.assign(axes.size(), false);
	if ( !sortie && commentairecouche(texte) )
	{
		repere++;
	}

	for ( size_t m(0) ; m < l.mots.size() && !l.opaque ; m++ )
	{
		Mot const& mot(l.mots[m]);
		if ( premier == 0 && mot.lettre != 'N' )
		{
			premier = mot.lettre;
		}
		if ( axes.find(mot.lettre) != string::npos )
		{
			aAxe = true;
		}
		if ( mot.lettre == 'M' && (mot.valeur == 82 || mot.valeur == 83) )
		{
			relE = mot.valeur == 83;
			relEexplicite = true;
		}
		if ( mot.lettre == 'F' && premier != 'M' && premier != 'T' )
		{
			vitesse = mot.valeur * unite / 60;
		}
		if ( mot.lettre == 'M' && mot.valeur == 204 && premier == 'M' )
		{
			const Mot* s(l.cherche('S')); // ancien format: une seule accélération
			const Mot* t(l.cherche('P') ? l.cherche('P') : s);
			const Mot* r(l.cherche('T') ? l.cherche('T') : s);
			accelTravail = t ? t->valeur * unite : accelTravail;
			accelRapide = r ? r->valeur * unite : accelRapide;
		}
		if ( mot.lettre != 'G' || !mot.aValeur )
		{
			continue;
		}

		int const code(gcode(mot));
		aG = true;
		switch ( code )
		{
			case 0: case 10: case 20: case 30: mouvementG = modal = code / 10; break;
			case 170: case 180: case 190: plan = code / 10; break;
			case 200: changeunite(25.4); break;
			case 210: changeunite(1.0); break;
			case 280: g28 = true; break;
			case 900: case 910:
				rel = code == 910;
				if ( !relEexplicite )
				{
					relE = rel;
				}
				break;
			case 901: case 911: centreAbsolu = code == 901; break;
			case 920: g92 = true; break;
			default:
				if ( code >= 540 && code <= 593 ) // changement d'origine: les positions ne sont plus connues
				{
					for ( size_t i(0) ; i < axes.size() ; i++ )
					{
						oublie(i);
					}
				}
				if ( !gmodal(code) )
				{
					autre = code;
				}
		}
	}

	if ( l.invalide && (l.opaque || premier != 'M') )
	{
		averti("ligne non comprise (variable, expression ou sous-programme), laissée telle quelle");
		for ( size_t i(0) ; i < axes.size() ; i++ )
		{
			oublie(i);
		}
		ecrire(l.texte);
	}
	else if ( l.opaque || l.mots.empty() || (!aG && (premier == 'M' || premier == 'T')) )
	{
		ecrire(l.texte);
	}
	else if ( autre >= 0 )
	{
		// palpage, parking, nivellement: tous les axes peuvent bouger
		bool const tous(autre == 120 || autre == 270 || autre == 290 || autre == 300 || autre == 320 || autre == 340);
		if ( aAxe && autre != 40 && !tous )
		{
			averti(nomg(autre) + " n'est pas pris en charge, ligne laissée telle quelle");
		}
		for ( size_t i(0) ; i < axes.size() ; i++ )
		{
			if ( autre != 40 && (tous || autre == 921 || autre == 922 || autre == 923 || l.cherche(axes[i])) )
			{
				oublie(i);
				bouge[i] = autre < 920 && autre != 100;
			}
		}
		if ( autre == 40 ) // P en millisecondes (secondes pour LinuxCNC), S en secondes
		{
			const Mot* ms(l.cherche('P'));
			const Mot* s(l.cherche('S'));
			pause(s ? s->valeur : ms ? ms->valeur / 1000 : 0);
		}
		else if ( tous )
		{
			pause(0);
		}
		ecrire(l.texte);
	}
	else if ( g28 ) // prise d'origine: la position des butées dépend de la machine
	{
		bool const tous(!l.cherche('X') && !l.cherche('Y') && !l.cherche('Z'));
		for ( size_t i(0) ; i < axes.size() ; i++ )
		{
			if ( static_cast<int>(i) != axeE && (tous || l.cherche(axes[i])) )
			{
				oublie(i);
				bouge[i] = true;
			}
		}
		pause(0);
		ecrire(l.texte);
	}
	else if ( g92 )
	{
		origine(l);
	}
	else if ( mouvementG >= 0 || aAxe || l.cherche('I') || l.cherche('J') || l.cherche('K') )
	{
		mouvement(l, modal);
	}
	else
	{
		ecrire(l.texte);
	}

	if ( !sortie )
	{
		objet.movedAxis.push_back(vector<bool>(bouge.begin(), bouge.begin() + utiles));
		objet.command.push_back(l.opaque || !l.mots.empty());
	}
}

Gcodeobjet::Gcodeobjet(istream& file, string letters)
{
	load(file, letters);
}

void Gcodeobjet::load(istream& file, string letters)
{
	string line;
	axis = letters;
	naxis = axis.size();
	lines.clear();
	eol = "\n";

	while ( getline(file, line) )
	{
		if ( !line.empty() && line[line.size() - 1] == '\r' ) // fichier Windows
		{
			line.erase(line.size() - 1);
			eol = "\r\n";
		}
		lines.push_back(line);
	}
	analyse();
}

void Gcodeobjet::save(ostream& file) const
{
	for ( size_t i(0) ; i < lines.size() ; i++ )
	{
		file << lines[i] << eol;
	}
}

void Gcodeobjet::analyse()
{
	segments.clear();
	movedAxis.clear();
	command.clear();
	usedAxis.assign(naxis, false);
	minValue = maxValue = VectorXd::Zero(naxis);

	Parcours parcours(*this, Correction(naxis), NULL);
	for ( size_t i(0) ; i < lines.size() ; i++ )
	{
		parcours.ligne(lines[i]);
	}
	findLayers();
}

// Une couche commence au premier dépôt de matière après un commentaire de couche.
// Sans commentaires, elle commence quand la hauteur du dépôt change.
void Gcodeobjet::findLayers()
{
	extruder = false;
	nlayer = 0;
	bool const commentaires(!segments.empty() && segments.back().repere > 0);
	double hauteur(0);
	int repere(0);

	for ( size_t i(0) ; i < segments.size() ; i++ )
	{
		extruder = extruder || (segments[i].extrusion > 0 && segments[i].debut != segments[i].fin);
	}
	for ( size_t i(0) ; i < segments.size() ; i++ )
	{
		Segment& s(segments[i]);
		s.travail = s.debut != s.fin && (extruder ? s.extrusion > 0 : !s.rapide);
		if ( s.travail )
		{
			bool const nouvelle(commentaires ? s.repere != repere && repere > 0
			                                 : fabs(s.fin.z() - hauteur) > TOLERANCE_COUCHE);
			if ( nlayer == 0 || nouvelle )
			{
				nlayer++;
				hauteur = s.fin.z();
			}
			repere = s.repere;
		}
		s.couche = nlayer;
	}
}

void Gcodeobjet::apply(const Correction& correction)
{
	vector<string> sortie;
	{
		Parcours parcours(*this, correction, &sortie);
		for ( size_t i(0) ; i < lines.size() ; i++ )
		{
			parcours.ligne(lines[i]);
		}
	}
	lines.swap(sortie);
	analyse();
}

void Gcodeobjet::base(const MatrixXd& matrix)
{
	Correction correction(naxis);
	correction.matrice = matrix.inverse();
	apply(correction);
}

void Gcodeobjet::move(const VectorXd& vector)
{
	Correction correction(naxis);
	correction.translation = vector;
	apply(correction);
}

// L'écart entre l'aller et le retour vaut 2 * value
void Gcodeobjet::clearance(const VectorXd& value)
{
	Correction correction(naxis);
	correction.jeu = value;
	apply(correction);
}

void Gcodeobjet::toinch()
{
	convert(true);
}

void Gcodeobjet::tomm()
{
	convert(false);
}

void Gcodeobjet::convert(bool versPouce)
{
	Avertissements avertissements;
	vector<string> sortie;
	string longueurs("XYZUVWEIJKR");
	double const facteur(versPouce ? 1 / 25.4 : 25.4);
	int const decimales(versPouce ? 6 : 5);
	string const cible(versPouce ? "G20" : "G21");
	bool aConvertir(true);     // l'unité courante est celle de départ
	bool uniteDonnee(false);   // le fichier a donné son unité
	bool ajouter(false);       // il faut ajouter G20/G21 au début
	bool tempsInverse(false);  // G93: F n'est pas une vitesse

	for ( size_t i(0) ; i < axis.size() ; i++ ) // A, B, C sont des angles, sauf si l'utilisateur les demande
	{
		if ( longueurs.find(axis[i]) == string::npos )
		{
			longueurs += axis[i];
		}
	}

	for ( size_t n(0) ; n < lines.size() ; n++ )
	{
		Ligne const l(lireligne(lines[n]));
		bool ignore(l.opaque), aG(false);
		string lettres(longueurs);

		if ( l.invalide )
		{
			avertissements.ajoute("ligne non comprise (variable, expression ou sous-programme), laissée telle quelle", n + 1);
			ignore = true;
		}
		for ( size_t m(0) ; m < l.mots.size() && !ignore ; m++ )
		{
			if ( l.mots[m].lettre != 'G' )
			{
				continue;
			}
			int const code(gcode(l.mots[m]));
			aG = true;
			if ( code == 200 || code == 210 )
			{
				aConvertir = (code == 210) == versPouce;
				uniteDonnee = true;
				if ( !aConvertir )
				{
					avertissements.ajoute(string("le fichier est déjà en ") + (versPouce ? "pouces" : "millimètres"), n + 1);
				}
			}
			else if ( code >= 930 && code <= 950 )
			{
				tempsInverse = code == 930;
			}
			else if ( code == 50 )
			{
				lettres += "PQ";
			}
			else if ( code == 730 || code == 830 )
			{
				lettres += "Q";
			}
			else if ( code == 100 )
			{
				lettres.erase(lettres.find('R'), 1); // R est un angle
			}
			else if ( !gmodal(code) && code > 30 && code != 280 && code != 330 && code != 530 && code != 920 &&
			          !(code >= 380 && code <= 385) && !(code >= 810 && code <= 890) )
			{
				ignore = true; // G4 et autres: pas de longueur connue
			}
		}
		if ( !ignore && !aG && l.cherche('M') )
		{
			static const int reglages[] = { 92, 201, 203, 204, 205, 206, 207, 208, 218, 851 };
			int const code(static_cast<int>(l.cherche('M')->valeur));
			if ( find(reglages, reglages + 10, code) != reglages + 10 )
			{
				avertissements.ajoute("M" + ecrirenombre(code, 0) + " contient des longueurs, à convertir à la main", n + 1);
			}
			ignore = true;
		}
		if ( ignore )
		{
			sortie.push_back(l.texte);
			continue;
		}

		string texte;
		size_t position(0);
		for ( size_t m(0) ; m < l.mots.size() ; m++ )
		{
			Mot const& mot(l.mots[m]);
			bool const vitesse(mot.lettre == 'F' && !tempsInverse);
			texte += l.texte.substr(position, mot.debut - position);
			position = mot.fin;

			if ( mot.lettre == 'G' && (gcode(mot) == 200 || gcode(mot) == 210) )
			{
				texte += cible;
			}
			else if ( aConvertir && mot.aValeur && (vitesse || lettres.find(mot.lettre) != string::npos) )
			{
				ajouter = ajouter || !uniteDonnee;
				texte += l.texte[mot.debut] + ecrirenombre(mot.valeur * facteur, decimales);
			}
			else
			{
				texte += l.texte.substr(mot.debut, mot.fin - mot.debut);
			}
		}
		sortie.push_back(texte + l.texte.substr(position));
	}

	if ( ajouter )
	{
		bool const pourcent(!sortie[0].empty() && sortie[0][0] == '%');
		sortie.insert(sortie.begin() + (pourcent ? 1 : 0), cible);
	}
	lines.swap(sortie);
	analyse();
}

bool Gcodeobjet::used(int axe) const
{
	return usedAxis[axe];
}

double Gcodeobjet::max(int axe) const
{
	return maxValue(axe);
}

double Gcodeobjet::min(int axe) const
{
	return minValue(axe);
}

// accesseurs
unsigned int Gcodeobjet::haxis() const
{
	return naxis;
}

unsigned int Gcodeobjet::hline() const
{
	return lines.size();
}

string Gcodeobjet::getLine(unsigned int line) const
{
	return lines[line] + eol;
}

bool Gcodeobjet::isCommand(unsigned int line) const
{
	return command[line];
}

const vector<bool>& Gcodeobjet::moved(unsigned int line) const
{
	return movedAxis[line];
}

const vector<Segment>& Gcodeobjet::getSegments() const
{
	return segments;
}

int Gcodeobjet::layers() const
{
	return nlayer;
}

bool Gcodeobjet::extrudes() const
{
	return extruder;
}

string Gcodeobjet::getLetters() const
{
	return axis;
}
