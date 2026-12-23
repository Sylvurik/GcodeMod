# GcodeMod

Les buts de ce programme sont:
- modifier un fichier gcode pour intégrer un MCODE pour activer/désactiver les moteurs pas à pas
quand ils en sont pas utilisés.
- faire des transformations géométriques sur des fichiers .gcode
- visualiser le chemin du .gcode


---------- INSTALL ----------

  juste compiler le programme
  Linux(Debian):

	les dépendances sont: libeigen, irrlicht3D
	installation des dépendances:

	sudo apt-get install g++ cmake libeigen3-dev libirrlicht-dev # sur debian

	cmake -S . -B build
	cmake --build build
	sudo cmake --install build

  Sans la visualisation (pas besoin d'irrlicht): cmake -S . -B build -DAVEC_VUE=OFF
  Lancer les tests (python3): cd build && ctest --output-on-failure

-----------------------------

--------- UNINSTALL ---------

  Linux(Debian):

	sudo rm /usr/local/bin/gcode
-----------------------------

-------------- USE --------------

  S'utilise en ligne de commande pour connaître les différents usages, faites:

	gcode -h

---------------------------------

Exemple:
gcode -i cube.gcode -a view

### Corriger une imprimante qui n'est pas d'équerre

1. Imprimer un grand carré (100 mm par exemple) **sans correction**.
2. Mesurer ses deux diagonales. La première va du coin (X min, Y min) au coin (X max, Y max).
3. Donner les deux mesures au programme:

```
gcode -i cube.gcode -o cube_corrige.gcode -a skew XY141.8,141
```

On peut aussi donner directement l'angle entre les axes (`XY89.5`), et ajouter les plans `XZ` et `YZ`:
`-a skew XY89.5 XZ90.2`. L'axe X sert de référence, et chaque axe est supposé juste en longueur.
Le programme affiche la commande `changebase` équivalente.

Avec `changebase`, on donne soi-même les vecteurs. Pour un axe Y qui penche de 2 % vers X:
gcode -i cube.gcode -o cube_corrige.gcode -a changebase X1,0,0 Y0.02,1,0 Z0,0,1

Les arcs (G2/G3) sont découpés en segments quand la correction les déforme (écart max 0.01 mm).
Les lignes que le programme ne sait pas transformer sont laissées telles quelles, avec un avertissement.

![Screenshot](Screenshot_gcode_view.png)

### Visualiser

La couleur indique la hauteur, du violet (bas) au jaune (haut). Pour contrôler une correction, on peut
superposer le fichier d'origine, en gris:

```
gcode -i cube_corrige.gcode -a view cube.gcode
```

| Touche | Effet |
|---|---|
| Haut / Bas, Page précédente / suivante, Début / Fin | choisir la dernière couche affichée |
| S | n'afficher que cette couche |
| V | afficher les déplacements à vide, en rouge |
| C | afficher ou cacher le fichier comparé |
| Souris: gauche / droit / molette | tourner / déplacer / zoomer |
| R | recadrer |
| Échap | quitter |

### Analyser

```
gcode -i cube.gcode -a analyse
```

Affiche les dimensions, le nombre de couches, les distances, le filament et le temps estimé.
Le temps dépend de l'accélération de la machine (M204 dans le fichier, sinon 1000 mm/s²);
on peut la donner: `-a analyse 1500`. La chauffe et la prise d'origine ne sont pas comptées.
