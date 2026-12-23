/* -*- Mode: C; indent-tabs-mode: t; c-basic-offset: 4; tab-width: 4 -*-  */
/*
 * gcodeobjet.h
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

#ifndef _GCODEOBJET_H_
#define _GCODEOBJET_H_

#include <vector>
#include <eigen3/Eigen/Dense>
#include <istream>
#include <ostream>
#include <string>

class Gcodeobjet
{
public:
	 Gcodeobjet(std::istream& file, std::string letters);
	 void load(std::istream& file, std::string letters);// charge un fichier gcode
	 void save(std::ostream& file) const;
	 void base(const Eigen::MatrixXd& matrix);
	 void move(const Eigen::VectorXd& vector);
	 void clearance(const Eigen::VectorXd& value);
	 void toinch();
	 void tomm();
	 bool used(int axe) const;// faux si le fichier ne donne aucune position pour cet axe
	 double max(int axe) const;
	 double min(int axe) const;
	 // accesseurs //
	 unsigned int haxis() const;
	 unsigned int hline() const;
	 std::string getLine(unsigned int line) const;
	 bool isCommand(unsigned int line) const;// faux pour les lignes vides et les commentaires
	 const std::vector<bool>& moved(unsigned int line) const;// les axes qui bougent pendant la ligne
	 std::vector<Eigen::VectorXd>* getTable();
	 std::string getLetters() const;

private:
	 struct Correction;
	 class Parcours;

	 void apply(const Correction& correction);
	 void convert(bool versPouce);
	 void analyse();

	 std::vector<std::string> lines;
	 std::vector<Eigen::VectorXd> position;// tableau avec toutes les coordonnées
	 std::vector<std::vector<bool> > movedAxis;
	 std::vector<bool> command;
	 std::vector<bool> usedAxis;
	 Eigen::VectorXd minValue;
	 Eigen::VectorXd maxValue;
	 unsigned int naxis;
	 std::string axis;
	 std::string eol;
};

#endif // _GCODEOBJET_H_
