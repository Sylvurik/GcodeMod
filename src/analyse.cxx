#include "analyse.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace std;

static double const ACCELERATION(1000);  // mm/s², si le fichier n'en donne pas
static double const VITESSE(25);         // mm/s, idem (valeur de départ de Marlin)
static double const VITESSE_ANGLE(5);    // mm/s, vitesse gardée dans un angle droit
static double const DIAMETRE(1.75);      // mm, filament
static double const DENSITE(1.24);       // g/cm³, PLA

vector<double> durees(const vector<Segment>& segments, double acceleration)
{
	size_t const n(segments.size());
	vector<double> temps(n, 0), v(n), a(n);
	vector<double> entree(n + 1, 0); // carré de la vitesse au début de chaque segment

	for ( size_t i(0) ; i < n ; i++ )
	{
		Segment const& s(segments[i]);
		v[i] = s.vitesse > 0 ? s.vitesse : VITESSE;
		a[i] = acceleration > 0 ? acceleration : s.acceleration > 0 ? s.acceleration : ACCELERATION;

		if ( i == 0 || s.longueur == 0 || segments[i - 1].longueur == 0 )
		{
			continue;
		}
		Eigen::Vector3d const d0(segments[i - 1].fin - segments[i - 1].debut), d1(s.fin - s.debut);
		if ( d0.isZero(0) || d1.isZero(0) )
		{
			continue; // rétraction: la tête s'arrête
		}
		// plus l'angle est fermé, plus il faut ralentir (même règle que Klipper)
		double const cosinus(d0.normalized().dot(d1.normalized()));
		double const demi(sqrt(max(0.0, (1 + cosinus) / 2)));
		double limite(min(v[i], v[i - 1]));
		limite *= limite;
		if ( demi < 0.999999 )
		{
			limite = min(limite, VITESSE_ANGLE * VITESSE_ANGLE * (sqrt(2.0) - 1) * demi / (1 - demi));
		}
		entree[i] = limite;
	}

	// il faut pouvoir freiner à temps, puis avoir eu le temps d'accélérer
	for ( size_t i(n) ; i-- > 0 ; )
	{
		entree[i] = min(entree[i], entree[i + 1] + 2 * a[i] * segments[i].longueur);
	}
	for ( size_t i(0) ; i < n ; i++ )
	{
		double const l(segments[i].longueur);
		entree[i + 1] = min(entree[i + 1], entree[i] + 2 * a[i] * l);
		if ( l > 0 )
		{
			double const v0(sqrt(entree[i])), v1(sqrt(entree[i + 1]));
			double const sommet(min(v[i], sqrt((2 * a[i] * l + entree[i] + entree[i + 1]) / 2)));
			double const rampes((2 * sommet * sommet - entree[i] - entree[i + 1]) / (2 * a[i]));
			temps[i] = (2 * sommet - v0 - v1) / a[i] + max(0.0, l - rampes) / sommet;
		}
		temps[i] += segments[i].pause;
	}
	return temps;
}

static string duree(double secondes)
{
	long const total(lround(secondes));
	ostringstream texte;
	texte << setfill('0');
	if ( total >= 3600 )
	{
		texte << total / 3600 << " h " << setw(2);
	}
	if ( total >= 60 )
	{
		texte << total / 60 % 60 << " min " << setw(2);
	}
	texte << total % 60 << " s";
	return texte.str();
}

void analyse(const Gcodeobjet& model, double acceleration)
{
	vector<Segment> const& segments(model.getSegments());
	vector<double> const temps(durees(segments, acceleration));
	Eigen::Vector3d mini(0, 0, 0), maxi(0, 0, 0);
	double total(0), travail(0), distance(0), vide(0), filament(0), vmin(0), vmax(0);
	double zPremiere(0), zDerniere(0), pauses(0);
	int retractions(0), sansVitesse(0), sansAcceleration(0);
	bool premier(true), retracte(false);

	for ( size_t i(0) ; i < segments.size() ; i++ )
	{
		Segment const& s(segments[i]);
		total += temps[i];
		pauses += s.pause;
		filament += s.extrusion;
		if ( s.extrusion < 0 && !retracte )
		{
			retractions++;
		}
		retracte = s.extrusion < 0 || (retracte && s.extrusion == 0);
		if ( s.longueur > 0 )
		{
			sansVitesse += s.vitesse <= 0;
			sansAcceleration += s.acceleration <= 0;
		}
		if ( !s.travail )
		{
			vide += (s.fin - s.debut).norm();
			continue;
		}
		travail += temps[i];
		distance += s.longueur;
		double const v(s.vitesse > 0 ? s.vitesse : VITESSE);
		if ( premier )
		{
			mini = maxi = s.fin;
			vmin = vmax = v;
			zPremiere = s.fin.z();
			premier = false;
		}
		if ( s.sur )
		{
			mini = mini.cwiseMin(s.debut);
			maxi = maxi.cwiseMax(s.debut);
		}
		mini = mini.cwiseMin(s.fin);
		maxi = maxi.cwiseMax(s.fin);
		vmin = min(vmin, v);
		vmax = max(vmax, v);
		zDerniere = s.fin.z();
	}

	if ( premier )
	{
		cout << "[ ! ] aucun déplacement qui dépose de la matière" << endl;
		return;
	}

	string const nom(model.extrudes() ? "extrusion" : "travail");
	cout << fixed << setprecision(2);
	for ( int i(0) ; i < 3 ; i++ )
	{
		cout << "[ " << "XYZ"[i] << " ] " << mini(i) << " à " << maxi(i)
		     << " mm (" << maxi(i) - mini(i) << " mm)" << endl;
	}
	cout << "[ i ] couches : " << model.layers();
	if ( model.layers() > 1 && zDerniere > zPremiere )
	{
		cout << ", hauteur moyenne " << (zDerniere - zPremiere) / (model.layers() - 1) << " mm";
	}
	cout << endl;
	cout << "[ i ] " << nom << " : " << distance / 1000 << " m, de " << vmin << " à " << vmax << " mm/s" << endl;
	cout << "[ i ] déplacements à vide : " << vide / 1000 << " m" << endl;
	if ( model.extrudes() )
	{
		double const volume(filament * 3.14159265358979323846 * DIAMETRE * DIAMETRE / 4 / 1000);
		cout << "[ i ] rétractions : " << retractions << endl;
		cout << "[ i ] filament : " << filament / 1000 << " m, " << volume << " cm³, environ "
		     << volume * DENSITE << " g (PLA, diamètre " << DIAMETRE << " mm)" << endl;
	}
	cout << "[ i ] temps estimé : " << duree(total) << " (" << nom << " " << duree(travail);
	if ( pauses > 0 )
	{
		cout << ", pauses " << duree(pauses);
	}
	cout << ")" << endl;
	cout << "[ i ] sans compter la chauffe ni la prise d'origine" << endl;
	if ( acceleration <= 0 && sansAcceleration > 0 )
	{
		cout << "[ i ] accélération absente du fichier : " << setprecision(0) << ACCELERATION
		     << " mm/s² supposés, à préciser avec -a analyse <valeur>" << endl;
	}
	if ( sansVitesse > 0 )
	{
		cout << "[ ! ] " << sansVitesse << " déplacements sans vitesse (F) : " << setprecision(0) << VITESSE
		     << " mm/s supposés" << endl;
	}
}
