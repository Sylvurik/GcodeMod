#!/usr/bin/env python3
"""Tests de gcode. Usage: test_gcode.py <chemin du programme>"""
import math
import os
import random
import re
import subprocess
import sys
import tempfile
import unittest

GCODE = os.path.abspath(sys.argv.pop(1))
PENCHE = ["X1,0,0", "Y0.02,1,0", "Z0,0,1"]  # Y penche de 2 % vers X


def lance(texte, *args, sortie=True, code=0):
    """Lance gcode sur <texte>; donne le fichier produit (ou l'affichage si sortie=False)."""
    with tempfile.TemporaryDirectory() as d:
        entree, produit = os.path.join(d, "e.gcode"), os.path.join(d, "s.gcode")
        with open(entree, "w", newline="") as f:
            f.write(texte)
        with open(produit, "w") as f:
            f.write("ancien contenu\n")
        cmd = [GCODE, "-i", entree] + (["-o", produit] if sortie else []) + list(args)
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=10)
        assert r.returncode == code, (r.returncode, r.stdout, r.stderr)
        if code:
            return r.stderr
        if not sortie:
            return r.stdout
        with open(produit, newline="") as f:
            return f.read()


def simule(texte):
    """Machine minimale: donne les positions physiques (X, Y, Z, E) après chaque mouvement."""
    pos = dict.fromkeys("XYZE", 0.0)   # position physique
    orig = dict.fromkeys("XYZE", 0.0)  # décalage G92
    rel, points = False, []
    for ligne in texte.splitlines():
        mots = re.findall(r"([A-Z])(-?[\d.]+)", ligne.split(";")[0])
        g = [float(v) for l, v in mots if l == "G"]
        val = {l: float(v) for l, v in mots if l != "G"}
        rel = True if 91 in g else False if 90 in g else rel
        if 92 in g:
            for a in "XYZE":
                if a in val:
                    orig[a] = pos[a] - val[a]
            continue
        avant = dict(pos)
        for a in "XYZE":
            if a in val:
                pos[a] = pos[a] + val[a] if rel else val[a] + orig[a]
        if 2 in g or 3 in g:
            cx, cy = avant["X"] + val.get("I", 0), avant["Y"] + val.get("J", 0)
            r = math.hypot(avant["X"] - cx, avant["Y"] - cy)
            points.append(("arc", (cx, cy, r), dict(pos)))
        elif any(a in val for a in "XYZE"):
            points.append(("ligne", None, dict(pos)))
    return points


class ChangeBase(unittest.TestCase):
    def test_axe_absent_de_la_ligne(self):
        self.assertEqual(lance("G1 X0 Y0 Z0\nG1 Y100\nG1 Z50\n", "-a", "changebase", *PENCHE),
                         "G1 X0 Y0 Z0\nG1 X-2 Y100\nG1 Z50\n")

    def test_identite_ne_change_rien(self):
        texte = ("%\nG21 ; X5 Y5\nG90\nM104 S200\nM92 X80 Y80\nM117 X10 Y20\nG28 X0 Y0\nG92 E0\n"
                 "SET_VELOCITY_LIMIT ACCEL=100\ng1 x10.000 y20\nG1X123.4567Y1.5E1.25F1500 (X3)\n"
                 "G2 X20 Y20 I5 J5\nT0\n\nG91\nG1 X1\nG90")
        self.assertEqual(lance(texte, "-a", "changebase", "X1,0,0", "Y0,1,0", "Z0,0,1"), texte + "\n")

    def test_virgule_finale_et_valeurs_negatives(self):
        self.assertEqual(lance("G1 X1 Y100 Z0", "-a", "changebase", "X1,0,0,", "Y-.02,1,0,", "Z0,0,1,"),
                         "G1 X3 Y100 Z0\n")

    def test_relatif(self):
        self.assertEqual(lance("G91\nG1 Y100\nG1 Y-50 F100\n", "-a", "changebase", *PENCHE),
                         "G91\nG1 X-2 Y100\nG1 X1 Y-50 F100\n")

    def test_mouvement_sans_mot_g(self):
        self.assertEqual(lance("G1 X0 Y0\nY100\nN5 Y0\n", "-a", "changebase", *PENCHE),
                         "G1 X0 Y0\nX-2 Y100\nN5 X0 Y0\n")

    def test_axe_inconnu_pas_deplace(self):
        # après G28 la position de X dépend des butées: pas de X inventé
        self.assertEqual(lance("G1 X5 Y5\nG28\nG1 Y100\nG1 X0\n", "-a", "changebase", *PENCHE),
                         "G1 X4.9 Y5\nG28\nG1 Y100\nG1 X-2\n")

    def test_somme_de_controle_retiree(self):
        self.assertEqual(lance("N1 G1 X0 Y100*55\n", "-a", "changebase", *PENCHE), "G1 X-2 Y100\n")

    def test_fichier_windows(self):
        self.assertEqual(lance("G1 X0 Y0\r\nG1 Y100\r\n", "-a", "changebase", *PENCHE),
                         "G1 X0 Y0\r\nG1 X-2 Y100\r\n")

    def test_arc_decoupe(self):
        for sens, i, balayage in (("G2", 10, -2 * math.pi), ("G3", 10, 2 * math.pi)):
            texte = "G1 X0 Y0 Z0 E0\n%s I%d J0 Z1 E5 F900 ; tour\nG1 X0 Y0\n" % (sens, i)
            sortie = lance(texte, "-a", "changebase", *PENCHE)
            self.assertNotRegex(sortie, r"G[23]|[IJ]\d")
            self.assertEqual(sortie.count("F900"), 1)
            points = [p for _, _, p in simule(sortie)][1:-1]
            self.assertGreater(len(points), 20)
            for k, p in enumerate(points, 1):
                a = math.pi + balayage * k / len(points)
                y = 10 * math.sin(a)
                self.assertAlmostEqual(p["X"], 10 + 10 * math.cos(a) - 0.02 * y, places=4)
                self.assertAlmostEqual(p["Y"], y, places=4)
                self.assertAlmostEqual(p["Z"], k / len(points), places=4)
                self.assertAlmostEqual(p["E"], 5 * k / len(points), places=4)

    def test_arc_rayon(self):
        # quart de cercle antihoraire de centre (0,0), puis les trois autres quarts (R négatif)
        for r, y_min in (("R10", 0), ("R-10", None)):
            sortie = lance("G1 X10 Y0\nG3 X0 Y10 %s\n" % r, "-a", "changebase", *PENCHE)
            for _, _, p in simule(sortie):
                x, y = p["X"] + 0.02 * p["Y"], p["Y"]
                c = (0, 0) if y_min == 0 else (10, 10)
                self.assertAlmostEqual(math.hypot(x - c[0], y - c[1]), 10, places=3)

    def test_trajectoire_physique_aleatoire(self):
        alea = random.Random(1)
        base = [[1, 0.02, -0.01], [0.005, 1, 0.03], [0, 0.01, 1]]  # vecteurs en colonnes
        args = [l + ",".join(str(base[i][j]) for i in range(3)) for j, l in enumerate("XYZ")]
        for _ in range(30):
            lignes = ["G92 X0 Y0 Z0 E0", "G1 X0 Y0 Z0"]
            for _ in range(200):
                mots = [a + "%.3f" % alea.uniform(-50, 50) for a in "XYZE" if alea.random() < 0.5]
                tete = alea.choices(["G1", "G92", "G90", "G91"], [20, 1, 1, 1])[0]
                if tete in ("G90", "G91"):
                    lignes.append(tete)
                elif mots:
                    lignes.append(tete + " " + " ".join(mots))
            texte = "\n".join(lignes)
            avant, apres = simule(texte), simule(lance(texte, "-a", "changebase", *args))
            self.assertEqual(len(avant), len(apres))
            for (_, _, p), (_, _, q) in zip(avant, apres):
                for i, a in enumerate("XYZ"):  # base * corrigé = voulu
                    self.assertAlmostEqual(sum(base[i][j] * q[b] for j, b in enumerate("XYZ")), p[a], delta=5e-4)
                self.assertAlmostEqual(p["E"], q["E"], places=6)

    def test_arguments_faux(self):
        for args in (PENCHE[:2], PENCHE[:2] + ["Z0,0"], PENCHE[:2] + ["Y0,0,1"],
                     PENCHE[:2] + ["Z0,0,a"], PENCHE[:2] + ["Z1,0,0"]):
            self.assertIn("Erreur", lance("G1 X0\n", "-a", "changebase", *args, code=1))


class Skew(unittest.TestCase):
    CARRE = "G1 X0 Y0 Z0\nG1 X100\nG1 Y100\nG1 X0\nG1 Y0\nG1 Z100\n"

    @staticmethod
    def imprime(texte, xy, xz=90, yz=90):
        """Pièce réelle sur une machine dont les axes ont ces angles."""
        cxy, cxz, cyz = (math.cos(math.radians(a)) for a in (xy, xz, yz))
        sxy = math.sin(math.radians(xy))
        zy = (cyz - cxy * cxz) / sxy
        zz = math.sqrt(1 - cxz ** 2 - zy ** 2)
        return [(p["X"] + cxy * p["Y"] + cxz * p["Z"], sxy * p["Y"] + zy * p["Z"], zz * p["Z"])
                for _, _, p in simule(texte)]

    def verifie(self, args, *angles):
        voulu = [(p["X"], p["Y"], p["Z"]) for _, _, p in simule(self.CARRE)]
        for a, b in zip(voulu, self.imprime(lance(self.CARRE, "-a", "skew", *args), *angles)):
            for i in range(3):
                self.assertAlmostEqual(a[i], b[i], places=3)

    def test_diagonales_mesurees(self):
        for angle in (88, 91.5):
            c = self.imprime(self.CARRE, angle)  # mesure la pièce imprimée sans correction
            self.verifie(["XY%.6f,%.6f" % (math.dist(c[0], c[2]), math.dist(c[1], c[3]))], angle)

    def test_angles(self):
        self.verifie(["XY89"], 89)
        self.verifie(["YZ91", "XY88.5", "ZX89.2"], 88.5, 89.2, 91)

    def test_ordre_des_axes(self):
        self.assertEqual(simule(lance(self.CARRE, "-a", "skew", "XY88")),
                         simule(lance(self.CARRE, "-d", "EYX", "-a", "skew", "XY88")))

    def test_changebase_equivalent(self):
        with tempfile.TemporaryDirectory() as d:
            e = os.path.join(d, "e")
            with open(e, "w") as f:
                f.write(self.CARRE)
            r = subprocess.run([GCODE, "-i", e, "-o", e + "s", "-a", "skew", "XY88", "XZ91"],
                               capture_output=True, text=True, check=True).stdout
        args = re.search(r"-a changebase (.*)", r).group(1).split()
        self.assertEqual(lance(self.CARRE, "-a", "changebase", *args),
                         lance(self.CARRE, "-a", "skew", "XY88", "XZ91"))

    def test_mesures_fausses(self):
        for args in ([], ["X89"], ["XX89"], ["XYa"], ["XY1,2,3"], ["XY0,1"], ["XY-1,1"], ["XY30"],
                     ["XY100,10"], ["XY89", "YX88"], ["XE89"]):
            self.assertIn("Erreur", lance("G1 X0\n", "-a", "skew", *args, code=1))
        self.assertIn("absent", lance("", "-d", "XY", "-a", "skew", "XZ89", code=1))


class Translation(unittest.TestCase):
    def test_simple_et_negative(self):
        self.assertEqual(lance("G28 X0\nG1 X10 Y20\nG1 Z5 F300", "-a", "translation", "-5", "1", "0.5"),
                         "G28 X0\nG1 X5 Y21\nG1 Z5.5 F300\n")

    def test_relatif_inchange(self):
        self.assertEqual(lance("G1 X0\nG91\nG1 X1\nG90\nG1 X3", "-a", "translation", "100", "0", "0"),
                         "G1 X100\nG91\nG1 X1\nG90\nG1 X103\n")

    def test_arc_conserve(self):
        self.assertEqual(lance("G1 X0 Y0\nG2 X10 Y10 I10 J0 E1", "-a", "translation", "1", "2", "0"),
                         "G1 X1 Y2\nG2 X11 Y12 I10 J0 E1\n")

    def test_g92_ne_decale_pas_deux_fois(self):
        sortie = lance("G92 X0\nG1 X10\nG92 X0\nG1 X10\n", "-a", "translation", "5", "0", "0")
        self.assertEqual([p["X"] for _, _, p in simule(sortie)], [15, 25])

    def test_remplace_la_sortie(self):
        self.assertNotIn("ancien", lance("G1 X0\n", "-a", "translation", "1", "0", "0"))


class Jeu(unittest.TestCase):
    def test_axe_immobile_et_retour(self):
        self.assertEqual(lance("G1 X0\nG1 X10\nG1 X10 F1\nG1 X10 F2\nG1 Y3\nG1 X5\nG1 X2\nG1 X4",
                               "-a", "clearance", "0.5", "0", "0"),
                         "G1 X0.5\nG1 X11\nG1 X11 F1\nG1 X11 F2\nG1 Y3\nG1 X5\nG1 X2\nG1 X5\n")


class Unites(unittest.TestCase):
    def test_mm_vers_pouce(self):
        self.assertEqual(lance("G21\nM104 S200\nG1 X25.4 E2.54 F254\nG2 X0 I12.7 J0\nG4 P100\nG1 A90",
                               "-a", "mmtoinch"),
                         "G20\nM104 S200\nG1 X1 E0.1 F10\nG2 X0 I0.5 J0\nG4 P100\nG1 A90\n")

    def test_ajoute_l_unite(self):
        self.assertEqual(lance("%\nG1 X1\n", "-a", "inchtomm"), "%\nG21\nG1 X25.4\n")

    def test_deja_converti(self):
        self.assertEqual(lance("G21\nG1 X1\n", "-a", "inchtomm"), "G21\nG1 X1\n")


class Moteurs(unittest.TestCase):
    def test_mcode(self):
        self.assertEqual(lance("G1 X10 Y5\n; note\nG1 X20\nM5\n", "-a", "mcode"),
                         "M64 P0\nM64 P1\nG1 X10 Y5\n; note\nM65 P1\nG1 X20\nM65 P0\nM5\n")

    def test_arc_et_prise_d_origine(self):
        self.assertEqual(lance("G28 Z\nG1 X0 Y0\nG2 I5\n", "-a", "mcode"),
                         "M64 P2\nG28 Z\nM64 P0\nM64 P1\nM65 P2\nG1 X0 Y0\nG2 I5\n")


class Analyse(unittest.TestCase):
    def analyse(self, texte, *args):
        return lance(texte, "-a", "analyse", *args, sortie=False)

    def secondes(self, texte, *args):
        r = re.search(r"temps estimé : (?:(\d+) h )?(?:(\d+) min )?(\d+) s", self.analyse(texte, *args))
        h, m, s = (int(v or 0) for v in r.groups())
        return h * 3600 + m * 60 + s

    def test_temps(self):
        # 10 m à 100 mm/s: 100 s + 0,1 s; avec 10 mm/s²: 10 s pour accélérer, autant pour freiner
        self.assertEqual(self.secondes("G1 X0 F6000\nG1 X10000 E1"), 100)
        self.assertEqual(self.secondes("G1 X0 F6000\nG1 X10000 E1", "10"), 110)
        # jamais à pleine vitesse: 2 * sqrt(1000 / 10)
        self.assertEqual(self.secondes("G1 X0 F60000\nG1 X1000 E1", "10"), 20)

    def test_ligne_droite_en_morceaux(self):
        # découper une ligne droite ne doit pas ralentir; un aller-retour oui
        morceaux = "G1 X0 F6000\nM204 S10\n" + "".join("G1 X%d E%d\n" % (x, x) for x in range(1, 1001))
        self.assertEqual(self.secondes(morceaux), 20)
        zigzag = "M204 S10\nG91\nG1 F6000\n" + "G1 X10 E1\nG1 X-10 E1\n" * 50
        self.assertEqual(self.secondes(zigzag), 200)

    def test_pause_et_pouces(self):
        self.assertEqual(self.secondes("G1 X1 E1 F6000\nG4 P5000\nG4 S60"), 65)
        r = self.analyse("G20\nG1 X0 Y0 Z0\nG1 X10 E1 F60")
        self.assertIn("[ X ] 0.00 à 254.00 mm", r)
        self.assertIn("de 25.40 à 25.40 mm/s", r)

    def test_filament(self):
        r = self.analyse("G92 E0\nG1 X0 Y0\nG1 X10 E1000\nG1 E995\nG0 X50\nG1 E1000\nG92 E0\nG1 X60 E500")
        self.assertIn("filament : 1.50 m, 3.61 cm³", r)
        self.assertIn("rétractions : 1", r)
        self.assertIn("à vide : 0.04 m", r)

    def test_couches(self):
        # les sauts en Z à vide ne comptent pas
        base = "G1 X0 Y0 Z0.2\n%sG1 X9 E1\nG0 Z1\nG0 X0\nG1 Z0.2\nG1 X9 E2\nG1 Z0.4\n%sG1 X0 E3\n"
        for c in ("", ";LAYER_CHANGE\n", ";LAYER:0\n", "; layer 1, Z = 0.2\n"):
            r = self.analyse(base % (c, c))
            self.assertIn("couches : 2, hauteur moyenne 0.20 mm", r)
        self.assertIn("couches : 2", self.analyse("; layer_height = 0.2\n" + base % ("", "")))

    def test_sans_extrusion(self):
        r = self.analyse("G0 X0 Y0 Z0\nG0 X500\nG1 X1000 F600")
        self.assertIn("travail : 0.50 m", r)
        self.assertNotIn("filament", r)
        self.assertIn("aucun", self.analyse("G28\n"))

    def test_arguments(self):
        for args in (["0"], ["a"], ["1", "2"]):
            self.assertIn("Erreur", lance("", "-a", "analyse", *args, sortie=False, code=1))


class Divers(unittest.TestCase):
    def test_min_max(self):
        texte = "G28\nG1 Z0.2\nG1 X10 Y0\nG3 X10 Y0 I10\n"
        maxi = re.search(r"\[ X \] (\S+)", lance(texte, "-a", "max", sortie=False)).group(1)
        self.assertAlmostEqual(float(maxi), 30, delta=0.01)  # tolérance sur les arcs
        r = lance(texte, "-a", "min", sortie=False)
        self.assertIn("[ Z ] 0.2", r)
        self.assertIn("[ X ] 10", r)
        self.assertIn("aucune", lance("", "-a", "min", sortie=False))

    def test_erreurs(self):
        self.assertIn("inconnue", lance("", "-a", "rien", code=1))
        self.assertIn("sortie", lance("", "-a", "mcode", sortie=False, code=1))
        self.assertIn("axe", lance("", "-d", "XF", "-a", "mcode", code=1))

    def test_refuse_d_ecraser_l_entree(self):
        with tempfile.NamedTemporaryFile("w+", suffix=".gcode") as f:
            f.write("G1 X1\n")
            f.flush()
            r = subprocess.run([GCODE, "-i", f.name, "-o", f.name, "-a", "mmtoinch"], capture_output=True)
            self.assertEqual(r.returncode, 1)
            f.seek(0)
            self.assertEqual(f.read(), "G1 X1\n")


if __name__ == "__main__":
    unittest.main()
