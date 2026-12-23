#ifndef MCODE_H_INCLUDED
#define MCODE_H_INCLUDED

#include <string>
#include <vector>

// commandes à écrire avant une ligne qui fait bouger les axes <bouge>;
// <actif> est l'état des moteurs, mis à jour
std::string mcode(const std::vector<bool>& bouge, std::vector<bool>& actif);

#endif // MCODE_H_INCLUDED
