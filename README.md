<p align="right"><a href="README.en.md">Read in English</a></p>

![Coup d'Pod, des pods lumineux de réflexes à imprimer et à monter](images/01_couverture.jpg)

# Coup d'Pod

**Un pod s'allume. Tu tapes dessus. Un autre s'allume ailleurs.** C'est tout le jeu, et on a du mal à s'arrêter.

Coup d'Pod, ce sont 1 à 16 pods lumineux sans fil pour les jeux de réflexes, l'entraînement et les duels dans le salon. Tu imprimes le boîtier, une usine assemble la carte, tu soudes quatre modules, et ton téléphone devient le tableau des scores. Pas d'application, pas de compte, pas d'Internet : c'est le pod qui envoie la page.

**[Essaie la démo dans ton navigateur](https://mkl159.github.io/coup-dpod/)** (c'est le vrai programme des pods, simulé) · **[Les fichiers 3D sur Printables](https://www.printables.com/)** · **[Le guide de montage](guide/montage.md)**

> **Prototype.** Le programme tourne sur deux vrais ESP32-C3, sans capteur ni LED pour l'instant, et une première version de la base a été imprimée. Les premières cartes sont en commande : aucun pod complet n'a encore été monté. Si tu te lances maintenant, n'en fais qu'un seul d'abord et [raconte-nous](../../issues).

> La page Printables est en cours de création : le lien direct remplacera ici le lien général.

## Pourquoi tu vas en vouloir une pile

- **16 jeux**, seul ou à deux : Réflexe, Leurre rouge, Mémoire, Bombes, Duel, Ping-pong, Dégaine, Relais…
- **8 jeux sans téléphone.** Trois tapes sur un pod, tu choisis en tapant, tu joues.
- **En français, en anglais et en espagnol.** La page s'ouvre dans la langue de ton téléphone, voix comprise. Pour changer : tout en haut de Réglages.
- **Toute la famille sur le même tableau.** Un prénom et une couleur par joueur, tournoi, défi du jour, tableau de score géant.
- **De quoi s'entraîner.** Des séances toutes prêtes avec leurs repos, et un circuit que tu traces du doigt.
- **46 LED tout autour** : la couleur se voit de côté et de loin.
- **Un seul câble pour toute la pile.** Le courant passe d'un pod à l'autre par les aimants, et ils se le partagent par radio.
- **Ils disent quand ça ne va pas.** Pile faible, signal faible, capteur muet : le pod le montre avec sa lumière, le téléphone explique. Et une visite médicale contrôle capteur, vibreur, lumières et pile.
- **Réglés sur ta table.** Un petit test apprend à chaque pod à ignorer un coup sur la table et à compter ta tape.
- **Mis à jour sans câble.** Tu choisis un fichier dans la page, et tous les pods allumés changent de programme.
- **Tes progrès restent chez toi.** Temps de réaction, records, trophées : le pod maître les garde, rien ne part sur Internet.
- **Des joints en caoutchouc prennent les chocs**, et tu peux en changer la couleur.

![La page du téléphone : choisir un jeu, jouer, voir l'état des pods](images/06_telephone.jpg)

## Des fichiers à la première partie

![Imprimer, commander, programmer, jouer](images/08_du_fichier_au_jeu.jpg)

| Étape | Ce qu'il faut | Où |
|---|---|---|
| 1. Imprimer | Base, couvercle et étrier, en PETG, sans support | [Printables](https://www.printables.com/) |
| 2. Commander la carte | Gerber, liste des composants, positions | [`pcb/`](pcb) |
| 3. Acheter le reste | Pile, modules, joints, mousse | [Liste des pièces](guide/parts.md) |
| 4. Souder et programmer | Un fichier par USB, le même pour tous les pods | [Guide de montage](guide/montage.md) et [`firmware/release/`](firmware/release) |
| 5. Jouer | Scanne le code sous le pod | Chez toi |

## La carte

![La carte ronde et ses 46 LED](images/07_la_carte.jpg)

Ronde, 90,4 mm, 2 couches, avec un trou au milieu : la pile se loge *dans* la carte et le pod ne fait que 26,5 mm de haut. L'usine pose 143 composants, tous du même côté. Tu soudes l'ESP32-C3 SuperMini, le capteur GY-291, le vibreur et un connecteur magnétique. Le [schéma](pcb/schematic.pdf) et la [carte KiCad](pcb/kicad) sont fournis.

## Le programme

Un seul programme Arduino, [`pod.ino`](firmware/pod/pod.ino), et une page web, [`page_src.html`](firmware/page_src.html), rangée compressée dans la puce. Le même programme se compile aussi pour le navigateur : cela donne la [démo](https://mkl159.github.io/coup-dpod/) et **457 essais automatiques** qui jouent les parties, débranchent des pods en pleine manche, perdent des messages radio et vident les piles.

Mesuré sur deux vrais ESP32-C3 avec la version 10 : la page est prête en 0,34 s, 12 téléphones simulés à la fois reçoivent tous leur réponse, le jeu attend 56 ms au pire, et mettre à jour les deux cartes prend 63 s.

## À lire avant de commencer

- Il y a une **pile lithium-ion**. Contrôle le + et le − au multimètre avant de la brancher, ne laisse jamais la charge sans surveillance, n'utilise pas de pile abîmée.
- C'est un projet à monter soi-même, pour des adultes qui soudent. **Ce n'est pas un jouet certifié** : pas pour les jeunes enfants.
- La lumière en plein soleil, la résistance aux chutes et l'autonomie (environ 12 h à 5 pods) sont **calculées, pas mesurées**. Le test de la table et la visite médicale n'ont encore jamais vu de vrai capteur.

## Licence

Tu peux le fabriquer, le modifier et le partager, **mais pas le vendre**. Fichiers de conception, images et guides : [CC BY-NC-SA 4.0](LICENSE-CC-BY-NC-SA-4.0.txt). Code : [PolyForm Noncommercial 1.0.0](LICENSE-CODE-PolyForm-Noncommercial-1.0.0.md). Détails dans [LICENSE.md](LICENSE.md). Tu veux en vendre ? Ouvre une discussion dans « Issues ».

*46 LED, 0 panique.*
