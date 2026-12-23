#include <irrlicht/irrlicht.h>
#include <algorithm>
#include "trackball.h"
#include "CSceneGcodeNode.h"
#include "gcodeobjet.h"
#include "irrlicht_function.h"

using namespace irr;

using namespace core;
using namespace scene;
using namespace video;
using namespace io;
using namespace gui;

// le clavier; la souris est gérée par la caméra
class Clavier : public IEventReceiver
{
public:
	Clavier() : node(NULL), camera(NULL), couches(0), quitter(false) {}

	virtual bool OnEvent(const SEvent& event)
	{
		if (event.EventType != EET_KEY_INPUT_EVENT || !event.KeyInput.PressedDown || !node)
		{
			return false;
		}
		switch (event.KeyInput.Key)
		{
			case KEY_UP: node->couche++; break;
			case KEY_DOWN: node->couche--; break;
			case KEY_PRIOR: node->couche += 10; break;
			case KEY_NEXT: node->couche -= 10; break;
			case KEY_HOME: node->couche = 1; break;
			case KEY_END: node->couche = couches; break;
			case KEY_KEY_S: node->seule = !node->seule; break;
			case KEY_KEY_V: node->vide = !node->vide; break;
			case KEY_KEY_C: node->comparaison = !node->comparaison; break;
			case KEY_KEY_R: camera->recadre(); break;
			case KEY_ESCAPE: quitter = true; break;
			default: return false;
		}
		node->couche = clamp(node->couche, std::min(1, couches), couches);
		return true;
	}

	CSceneGcodeNode* node;
	CSceneNodeAnimatorCameraTrackball* camera;
	int couches;
	bool quitter;
};

int render(const Gcodeobjet* model, const Gcodeobjet* comparaison)
{
	Clavier clavier;
	SIrrlichtCreationParameters parametres;
	parametres.DriverType = EDT_OPENGL;
	parametres.WindowSize = dimension2d<u32>(1024, 768);
	parametres.Bits = 24;
	parametres.AntiAlias = 4;
	parametres.EventReceiver = &clavier;
	parametres.LoggingLevel = ELL_WARNING;
	IrrlichtDevice *device = createDeviceEx(parametres);

	if (!device)
	{
		return 1;
	}
	device->setWindowCaption(L"gcode");
	device->setResizable(true);

	IVideoDriver *driver = device->getVideoDriver ();
	ISceneManager *scenemanager = device->getSceneManager ();
	IGUIEnvironment *guienv = device->getGUIEnvironment ();

	//objet
	CSceneGcodeNode* node = new CSceneGcodeNode (scenemanager->getRootSceneNode(), scenemanager);
	node->setGcode (*model);
	if (comparaison)
	{
		node->setComparaison (*comparaison);
	}
	node->setAutomaticCulling (EAC_OFF);

	//camera
	aabbox3df const boite(node->getBoundingBox ());
	f32 const taille(std::max(boite.getExtent ().getLength (), 1.0f));
	ICameraSceneNode *camera = scenemanager->addCameraSceneNode(0);
	camera->setNearValue(taille / 500);
	camera->setFarValue(taille * 50);
	CSceneNodeAnimatorCameraTrackball *animator = new CSceneNodeAnimatorCameraTrackball(
		device->getCursorControl(), boite.getCenter (), taille * 1.0f, 3);
	camera->addAnimator(animator);

	clavier.node = node;
	clavier.camera = animator;
	clavier.couches = model->layers();

	IGUIStaticText* texte = guienv->addStaticText(L"", rect<s32>(10, 10, 700, 120));
	texte->setOverrideColor(SColor(255,230,230,230));

	while (device->run() && !clavier.quitter)
	{
		dimension2d<u32> const ecran(driver->getScreenSize());
		if (ecran.Height > 0)
		{
			camera->setAspectRatio(static_cast<f32>(ecran.Width) / ecran.Height);
		}

		stringw info(L"Couche ");
		info += node->couche;
		info += L" / ";
		info += clavier.couches;
		info += node->seule ? L" (seule)" : L"";
		info += L"\nHaut/Bas, Page, Debut/Fin : choisir la couche   S : couche seule\nV : deplacements a vide (";
		info += node->vide ? L"oui)" : L"non)";
		if (comparaison)
		{
			info += L"   C : fichier compare, en gris (";
			info += node->comparaison ? L"oui)" : L"non)";
		}
		info += L"\nSouris : tourner (gauche), deplacer (droit), zoomer (molette)   R : recadrer   Echap : quitter";
		texte->setText(info.c_str());

		driver->beginScene(true, true, SColor(255, 30, 31, 36));
		scenemanager->drawAll();
		guienv->drawAll();
		driver->endScene();
		device->sleep(10);
	}

	clavier.node = NULL; // des événements peuvent encore arriver pendant la fermeture
	animator->drop();
	node->drop();
	device->drop();

	return 0;
}
