#include <sstream>
#include <string>
#include <vector>
#include "mcode.h"

using namespace std;

string mcode(const vector<bool>& bouge, vector<bool>& actif)
{
	ostringstream ngc;

	for ( size_t i(0) ; i < bouge.size() ; i++ )
	{
		if ( bouge[i] != actif[i] )
		{
			ngc << (bouge[i] ? "M64 P" : "M65 P") << i << '\n'; // active / désactive le moteur
			actif[i] = bouge[i];
		}
	}
	return ngc.str();
}
