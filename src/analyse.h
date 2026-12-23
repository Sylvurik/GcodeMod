#ifndef ANALYSE_H_INCLUDED
#define ANALYSE_H_INCLUDED

#include <vector>
#include "gcodeobjet.h"

// Durée de chaque segment, en secondes. La machine accélère, ralentit dans les angles et
// s'arrête aux pauses; <acceleration> (mm/s²) remplace celle du fichier si elle est positive.
std::vector<double> durees(const std::vector<Segment>& segments, double acceleration);

// affiche dimensions, couches, distances, filament et temps
void analyse(const Gcodeobjet& model, double acceleration);

#endif
