#include "filereader.h"
#include <cctype>
#include <cmath>
#include <locale>
#include <sstream>

using namespace std;

const Mot* Ligne::cherche(char lettre) const
{
	for ( size_t i(0) ; i < mots.size() ; i++ )
	{
		if ( mots[i].lettre == lettre )
		{
			return &mots[i];
		}
	}
	return NULL;
}

static bool espace(char c)
{
	return isspace(static_cast<unsigned char>(c)) != 0;
}

static bool chiffre(char c)
{
	return c >= '0' && c <= '9';
}

static bool alpha(char c)
{
	return isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// les M-codes suivis d'un texte libre (message, nom de fichier)
static bool mcodetexte(double code)
{
	static const int liste[] = { 16, 23, 28, 30, 32, 117, 118, 486, 928 };
	for ( size_t i(0) ; i < sizeof(liste) / sizeof(*liste) ; i++ )
	{
		if ( code == liste[i] )
		{
			return true;
		}
	}
	return false;
}

Ligne lireligne(const string& texte)
{
	Ligne ligne;
	ligne.texte = texte;
	ligne.opaque = false;
	ligne.invalide = false;

	bool premier(true); // premier mot, sans compter le numéro de ligne N
	size_t i(0);
	size_t const taille(texte.size());

	while ( i < taille && texte[i] != ';' )
	{
		char const c(texte[i]);

		if ( espace(c) || c == '/' )
		{
			i++;
		}
		else if ( c == '(' ) // commentaire
		{
			size_t const fin(texte.find(')', i));
			i = fin == string::npos ? taille : fin + 1;
		}
		else if ( c == '%' )
		{
			ligne.opaque = true;
			return ligne;
		}
		else if ( c == '*' ) // somme de contrôle: fausse dès que la ligne change, on la retire avec le numéro
		{
			size_t debut(0);
			if ( !ligne.mots.empty() && ligne.mots[0].lettre == 'N' )
			{
				debut = ligne.mots[0].fin;
				while ( debut < i && espace(texte[debut]) )
				{
					debut++;
				}
			}
			return lireligne(texte.substr(debut, i - debut));
		}
		else if ( alpha(c) && c != '_' )
		{
			Mot mot;
			mot.lettre = static_cast<char>(toupper(static_cast<unsigned char>(c)));
			mot.debut = i;
			mot.aValeur = false;
			mot.valeur = 0;
			i++;

			if ( premier && mot.lettre != 'N' &&
			     ((i < taille && alpha(texte[i])) || mot.lettre == 'O') )
			{
				// macro Klipper (SET_...) ou sous-programme LinuxCNC (o100 sub)
				ligne.opaque = true;
				ligne.invalide = mot.lettre == 'O';
				return ligne;
			}

			// le nombre; pas de strtod: "X1E5" est X1 suivi de E5
			size_t n(i);
			while ( n < taille && espace(texte[n]) )
			{
				n++;
			}
			size_t const debutNombre(n);
			bool aChiffre(false);
			if ( n < taille && (texte[n] == '-' || texte[n] == '+') )
			{
				n++;
			}
			for ( ; n < taille && chiffre(texte[n]) ; n++ )
			{
				aChiffre = true;
			}
			if ( n < taille && texte[n] == '.' )
			{
				for ( n++ ; n < taille && chiffre(texte[n]) ; n++ )
				{
					aChiffre = true;
				}
			}
			if ( aChiffre )
			{
				istringstream flux(texte.substr(debutNombre, n - debutNombre));
				flux.imbue(locale::classic());
				flux >> mot.valeur;
				mot.aValeur = true;
				i = n;
			}
			mot.fin = i;
			ligne.mots.push_back(mot);

			if ( premier && mot.lettre == 'M' && mcodetexte(mot.valeur) )
			{
				ligne.opaque = true;
				return ligne;
			}
			if ( mot.lettre != 'N' )
			{
				premier = false;
			}
		}
		else
		{
			ligne.invalide = true;
			i++;
		}
	}
	return ligne;
}

string ecrirenombre(double valeur, int decimales)
{
	ostringstream flux;
	flux.imbue(locale::classic());
	flux.setf(ios::fixed);
	flux.precision(decimales);
	flux << valeur;

	string texte(flux.str());
	if ( texte.find('.') != string::npos )
	{
		texte.erase(texte.find_last_not_of('0') + 1);
		if ( texte[texte.size() - 1] == '.' )
		{
			texte.erase(texte.size() - 1);
		}
	}
	return texte == "-0" ? "0" : texte;
}

string ecrireligne(const Ligne& ligne, const string& axes, const map<int, string>& valeurs, bool arc)
{
	vector<Mot> const& mots(ligne.mots);
	vector<string> avant(mots.size()); // textes à insérer avant/après chaque mot
	vector<string> apres(mots.size());
	int dernierAxe(-1), dernierG(-1), dernierN(-1);
	bool const arcImplicite(arc && [&]() {
		for ( size_t m(0) ; m < mots.size() ; m++ )
		{
			if ( mots[m].lettre == 'G' && (mots[m].valeur == 2 || mots[m].valeur == 3) )
			{
				return false;
			}
		}
		return true;
	}());

	for ( size_t m(0) ; m < mots.size() ; m++ )
	{
		if ( mots[m].lettre == 'G' )
		{
			dernierG = m;
		}
		else if ( mots[m].lettre == 'N' )
		{
			dernierN = m;
		}
		else if ( axes.find(mots[m].lettre) != string::npos )
		{
			dernierAxe = m;
		}
	}

	// place les axes absents de la ligne, en respectant l'ordre de <axes>
	for ( map<int, string>::const_iterator v(valeurs.begin()) ; v != valeurs.end() ; ++v )
	{
		string const mot(axes[v->first] + v->second);
		if ( ligne.cherche(axes[v->first]) )
		{
			continue;
		}
		bool place(false);
		for ( size_t m(0) ; m < mots.size() && !place ; m++ )
		{
			size_t const axe(axes.find(mots[m].lettre));
			if ( axe != string::npos && static_cast<int>(axe) > v->first )
			{
				avant[m] += mot + ' ';
				place = true;
			}
		}
		if ( !place )
		{
			int const m(dernierAxe >= 0 ? dernierAxe : dernierG);
			if ( m >= 0 )
			{
				apres[m] += ' ' + mot;
			}
			else
			{
				avant[dernierN + 1] += mot + ' ';
			}
		}
	}
	if ( arcImplicite )
	{
		avant[dernierN + 1] = "G1 " + avant[dernierN + 1];
	}

	string resultat;
	size_t position(0);
	for ( size_t m(0) ; m < mots.size() ; m++ )
	{
		string const entre(ligne.texte.substr(position, mots[m].debut - position));
		size_t const axe(axes.find(mots[m].lettre));
		bool const retire(arc && string("IJKRP").find(mots[m].lettre) != string::npos);
		position = mots[m].fin;

		if ( !retire || entre.find_first_not_of(" \t") != string::npos )
		{
			resultat += entre;
		}
		resultat += avant[m];
		if ( axe != string::npos && valeurs.count(axe) )
		{
			resultat += ligne.texte[mots[m].debut] + valeurs.find(axe)->second;
		}
		else if ( arc && mots[m].lettre == 'G' && (mots[m].valeur == 2 || mots[m].valeur == 3) )
		{
			resultat += "G1";
		}
		else if ( !retire )
		{
			resultat += ligne.texte.substr(mots[m].debut, mots[m].fin - mots[m].debut);
		}
		resultat += apres[m];
	}
	return resultat + ligne.texte.substr(position);
}
