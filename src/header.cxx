#include "header.h"
#include <cstdlib>
#include <iostream>
#include <locale>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

string inFile;
string outFile;
string ndim("XYZ");
string action;
vector<string> argExtra;

void erreur(const string& message)
{
	cerr << "[ ! ] Erreur: " << message << endl;
	cerr << "[ i ] faites -h pour voir l'aide" << endl;
	exit(1);
}

// getopt prendrait les nombres négatifs (-a translation -5 0 0) pour des options
void optreader(int argc, char *argv[])
{
	bool options(true);

	for ( int i(1) ; i < argc ; i++ )
	{
		string const arg(argv[i]);

		if ( !options || arg.size() < 2 || arg[0] != '-' || string("0123456789.").find(arg[1]) != string::npos )
		{
			argExtra.push_back(arg);
			continue;
		}
		if ( arg == "--" )
		{
			options = false;
			continue;
		}

		char const option(arg[1]);
		if ( option == 'h' )
		{
			help();
			exit(0);
		}
		if ( option == 'v' )
		{
			cout << "version : 0.4" << endl;
			exit(0);
		}
		if ( string("ioda").find(option) == string::npos )
		{
			erreur("option inconnue " + arg);
		}

		string valeur(arg.substr(2)); // -ifichier ou -i fichier
		if ( valeur.empty() )
		{
			if ( ++i >= argc )
			{
				erreur("il manque la valeur de " + arg);
			}
			valeur = argv[i];
		}
		switch ( option )
		{
			case 'i': inFile = valeur; break;
			case 'o': outFile = valeur; break;
			case 'd': ndim = valeur; break;
			case 'a': action = valeur; break;
		}
	}

	for ( size_t i(0) ; i < ndim.size() ; i++ )
	{
		// les autres lettres ont déjà un sens dans le gcode
		if ( string("ABCDEHUVWXYZ").find(ndim[i]) == string::npos )
		{
			erreur(string("-d: '") + ndim[i] + "' n'est pas un axe");
		}
		if ( ndim.find(ndim[i], i + 1) != string::npos )
		{
			erreur(string("-d: l'axe ") + ndim[i] + " est donné deux fois");
		}
	}
}

double stringtodouble(const string& stNumber)
{
	double dblNumber(0);
	char reste;
	istringstream changetype(stNumber);
	changetype.imbue(locale::classic());
	if ( !(changetype >> dblNumber) || changetype >> reste )
	{
		erreur("'" + stNumber + "' n'est pas un nombre");
	}
	return dblNumber;
}

// le séparateur final est facultatif: "1,2," et "1,2" donnent le même résultat
vector<string> cutsep(const string& wstring, char const sep)
{
	vector<string> table;
	string temp;
	istringstream flux(wstring);

	while ( getline(flux, temp, sep) )
	{
		table.push_back(temp);
	}
	return table;
}

void help()
{
	cout << "help : gcode -[iodhv] -a [ ACTION ]" << endl;
	cout << "-i		chemin du fichier .gcode d'entrée" << endl;
	cout << "-o		chemin du fichier .gcode de sortie" << endl;
	cout << "-d		choisir le nombre d'axe de direction ( mettre les lettres )" << endl;
	cout << "-h		afficher ce message" << endl;
	cout << "-v		version du programme" << endl;
	cout << endl;
	cout << "infos supplémentaires : [ -d ] et  [ -a ]" << endl;
	cout << "[ -d ] par défault les axes sont XYZ(3 axes)" << endl;
	cout << "		ex : -d XYZA (4 axes) <-- différent de -d YAZX" << endl;
	cout << "		la place de chaques lettres à une importance" << endl;
	cout << "		chaques lettres doit être les coordonnées dans le .gcode" << endl;
	cout << endl;
	cout << "[ -a ] [ ACTION ]={ mcode | changebase | skew | inchtomm | mmtoinch | ... }" << endl;
	cout << endl;
	cout << "		[ mcode ] : pas de paramètre particulier" << endl;
	cout << "		ajoute des M64 et M65 pour activer/désactiver les moteurs (LinuxCNC)" << endl;
	cout << "		-d change le comportement de l'action" << endl;
	cout << endl;
	cout << "		[ changebase ] : effectue un changement de base" << endl;
	cout << "		ex: -a changebase XCx,Cy,Cz YCx2,Cy2,Cz2 ZCx3,Cy3,Cz3" << endl;
	cout << "		X et Y sont les vecteurs directeurs de la base" << endl;
	cout << "		X Y sont dans le -d on peut les renommés en A B" << endl;
	cout << endl;
	cout << "		[ skew ] : corrige des axes qui ne sont pas perpendiculaires, d'après des mesures" << endl;
	cout << "		ex: -a skew XY89.5        angle en degrés entre X et Y" << endl;
	cout << "		ex: -a skew XY141.8,141   diagonales d'un carré imprimé sans correction" << endl;
	cout << "		la première diagonale part du coin X min, Y min" << endl;
	cout << "		plans possibles: XY XZ YZ, un plan absent est supposé perpendiculaire" << endl;
	cout << endl;
	cout << "		[ inchtomm ] : convertis les inchs en milimètres" << endl;
	cout << endl;
	cout << "		[ mmtoinch ] : convertis les milimètres en inch" << endl;
	cout << endl;
	cout << "		[ translation ]: effectue une translation" << endl;
	cout << "		-d YAZX -a translation Y A Z X" << endl;
	cout << endl;
	cout << "		[ clearance ] : compense les jeux mécanique" << endl;
	cout << "		-d XYZA -a clearance X Y Z A" << endl;
	cout << "		-d YZ -a clearance Y Z" << endl;
	cout << "		donner la moitié du jeu: l'écart entre l'aller et le retour vaut 2 fois la valeur" << endl;
	cout << endl;
	cout << "		[ min ] / [ max ] : affiche les coordonnées minimum / maximum" << endl;
	cout << endl;
	cout << "		[ analyse ] : dimensions, couches, filament et temps estimé" << endl;
	cout << "		ex: -a analyse 1500       accélération de la machine en mm/s² (facultatif)" << endl;
	cout << endl;
	cout << "		[ view ] : visualiser un fichier .gcode" << endl;
	cout << "		ex: -i corrige.gcode -a view origine.gcode   compare deux fichiers" << endl;
	cout << endl;
	cout << "Exemples:" << endl;
	cout << "gcode -i <path1> -o <path2> -a mcode" << endl;
	cout << "gcode -i <path1> -o <path2> -d XYZA -a mcode" << endl;
	cout << "gcode -i <path1> -o <path2> -a changebase X~,~,~ Y~,~,~ Z~,~,~" << endl;
	cout << "gcode -i <path1> -o <path2> -d XY -a changebase X~,~ Y~,~" << endl;
}
