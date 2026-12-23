#ifndef HEADER_H
#define HEADER_H

#include <string>
#include <vector>

extern std::string inFile;
extern std::string outFile;
extern std::string action;
extern std::string ndim;
extern std::vector<std::string> argExtra;

void optreader(int argc, char* argv[]);
void help();
void erreur(const std::string& message); // affiche le message et quitte
double stringtodouble(const std::string& stNumber);
std::vector<std::string> cutsep(const std::string& wstring, char const sep);

#endif
