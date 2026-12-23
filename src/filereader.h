#ifndef FILEREADER_H_INCLUDED
#define FILEREADER_H_INCLUDED

#include <map>
#include <string>
#include <vector>

// un mot gcode: une lettre et (peut-être) un nombre, ex: X12.5
struct Mot
{
	char lettre; // toujours en majuscule
	bool aValeur;
	double valeur;
	size_t debut; // position du mot dans le texte: [debut, fin[
	size_t fin;
};

// une ligne de gcode découpée en mots; le texte d'origine est conservé
struct Ligne
{
	std::string texte;
	std::vector<Mot> mots;
	bool opaque;   // commande qui n'est pas composée de mots (macro, texte à afficher, %)
	bool invalide; // contient des éléments non compris (variables, expressions...)

	const Mot* cherche(char lettre) const; // NULL si la lettre est absente
};

Ligne lireligne(const std::string& texte);

// écrit un nombre sans zéros inutiles
std::string ecrirenombre(double valeur, int decimales);

// réécrit la ligne en remplaçant/ajoutant les coordonnées de <valeurs> (indice dans <axes> -> texte).
// Si arc vaut vrai, G2/G3 devient G1 et les mots I J K R P disparaissent.
std::string ecrireligne(const Ligne& ligne, const std::string& axes,
                        const std::map<int, std::string>& valeurs, bool arc);

#endif
