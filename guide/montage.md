# Monter un pod

[English version](build.md) · [Liste des pièces](parts.md)

Compte 36 à 60 soudures, selon que tes modules ont déjà leurs pattes. Fais **un seul pod d'abord**, jusqu'au test, avant de lancer les autres.

![Le pod en éclaté](../images/02_vue_eclatee.jpg)

## 1. Imprime

Les fichiers sont sur [Printables](https://www.printables.com/). Commence par `essai_joints.stl` : les deux joints de 90 × 5 doivent y tenir serrés. Ensuite la base et l'étrier en PETG foncé, le couvercle en PETG transparent.

Couches de 0,2 mm, 4 parois, remplissage 100 %, sans support. Couvercle lent (25 à 30 mm/s) et peu ventilé : plus il est clair, mieux on voit la couleur.

## 2. Soude les quatre modules

Fer à 350 °C, pièce aérée, lunettes. Chauffe la patte **et** l'anneau 2 secondes, ajoute l'étain du côté opposé au fer, retire l'étain, puis le fer.

| Chauffe | Ajoute l'étain | Retire |
|---|---|---|
| ![](../images/g1.jpg) | ![](../images/g2.jpg) | ![](../images/g3.jpg) |

Les numéros sont imprimés sur la carte. Suis leur ordre.

### ① Le GY-291, qui sent la tape

Barrette dans la rangée ①, côté court vers la carte, module dessus, puces vers le haut. Les noms se font face : GND avec GND.

| Pose | Soude dessous, la 1 puis la 2 | Soude dessus |
|---|---|---|
| ![](../images/gy_pose.jpg) | ![](../images/gy_dessous.jpg) | ![](../images/gy_dessus.jpg) |

Coupe ce qui dépasse à 2 mm. Colle un petit morceau de mousse de 3 mm entre le module et la carte, à l'endroit marqué « CALE TPU ».

### ② L'ESP32-C3, le cerveau

Sa prise USB regarde le trou de la pile. Laisse la zone « ANTENNE » dégagée.

| Pose | Soude dessous, deux coins d'abord | Soude dessus |
|---|---|---|
| ![](../images/esp_pose.jpg) | ![](../images/esp_dessous.jpg) | ![](../images/esp_dessus.jpg) |

### ③ L'aimant mâle, sous la carte

Laisse d'abord les deux moitiés se coller et marque **le même bout** des deux au feutre. Sans ça, tes pods risquent de se repousser. Le mâle (contacts à ressort) va dessous, repère du côté du point blanc.

| Marque | Pose dessous | Soude par le dessus |
|---|---|---|
| ![](../images/aimant_marque.jpg) | ![](../images/aimant_pose.jpg) | ![](../images/aimant_soude.jpg) |

Trois secondes par patte au plus, avec une pause entre chaque : la chaleur abîme les aimants.

### ④ Le vibreur

Colle-le dans son cercle, passe les deux fils, soude dessous. Il n'a pas de sens.

![](../images/vibreur.jpg)

## 3. Prépare les deux câbles

### La pile

> **La seule étape dangereuse.** Les deux fils ne doivent jamais se toucher. Soude sur les languettes, jamais sur la pile. Un fil à la fois, l'autre isolé. Si la pile chauffe, gonfle ou sent, pose-la dehors sur du carrelage.

| Rouge sur +, noir sur − | Isole, puis plie la languette | Vérifie avant de brancher |
|---|---|---|
| ![](../images/pile_souder.jpg) | ![](../images/pile_plier.jpg) | ![](../images/pile_prise.jpg) |

Languettes pliées, la pile fait 69 mm au plus. Au multimètre, pointe rouge sur le fil rouge : entre +3 et +4,2 V. Beaucoup de câbles tout faits sont inversés : le fil rouge doit arriver du côté du + imprimé.

### L'aimant du couvercle

La femelle (contacts plats) va sur le câble à 4 broches, raccourci à 6 cm. Les deux bords sont le 5 V, les deux du milieu la masse. Ne croise pas les fils.

![](../images/aimant_haut.jpg)

## 4. Teste avant de fermer

1. **Rien de branché.** Multimètre en mode bip, pointe noire sur GND, rouge sur 5V, BAT, 4.3V puis 3V3 : aucun bip continu.
2. **Programme l'ESP32**, pile débranchée, par sa propre prise USB. Une fois la pile en place, on n'y accède plus. La méthode est dans [`firmware/`](../firmware).
3. **Branche la pile sur J1.** Vert : tout va bien. Bleu : tout va bien et c'est le maître. Rouge : revois les soudures du GY-291. Rien : branche une seconde un câble USB-C au bord, la protection de la pile attend ce premier coup de charge.
4. **Tape 5 fois vite.** Arc-en-ciel et vibration : tout marche.
5. **Branche la charge.** Voyant rouge : ça charge. Vert : c'est plein.

| Au multimètre | La bonne prise USB |
|---|---|
| ![](../images/multimetre.jpg) | ![](../images/programmer.jpg) |

## 5. Ferme le pod

Débranche la pile avant de commencer.

1. **La mousse de 1 mm.** Colles-en dans les trois berceaux de la base, sur le dos de l'aimant du couvercle, et une rondelle sur chacun des 4 trous de vis de la carte.
2. **La carte.** La prise USB d'abord dans sa fenêtre, puis baisse le reste. L'aimant affleure sous la base.
3. **La pile** dans son trou, + à droite quand la prise USB est en haut. Mousse de 2 mm à chaque bout, contre les butées du couvercle.
4. **La mousse noire**, 64 × 30 mm, 1 mm d'épaisseur, sur le dessus de la pile. Elle la cale et la cache.
5. **L'aimant femelle** dans le couvercle, contacts vers l'extérieur, ton repère du même côté que l'autre. L'étrier le pousse à sa place.
6. **Branche** l'aimant sur J2, puis la pile sur J1 en dernier. Aucun fil sur la pile ni sur les LED.
7. **Quatre vis M3 × 16**, en croix, jusqu'au contact, sans forcer.
8. **Les joints.** Un 90 × 5 en bas, un en haut, le 85 × 3 dans la rainure du dessus. Ils sont tendus : s'ils bougent, mets quelques points de colle silicone.

## 6. Joue

1. Allume un seul pod. Tape 10 fois dessus, vite : il devient le **maître**.
2. Allume les autres d'une tape. Ils le trouvent tout seuls.
3. Scanne le code 1 sous un pod (Wi-Fi), puis le code 2 (la page). À la main : réseau `Coup d'Pod`, mot de passe `tasdupod`, adresse `http://192.168.4.1`.
4. Sans téléphone : 3 tapes rapides, puis une tape par jeu, puis attends 3 secondes.

Pour charger, empile les pods, prises USB du même côté, et branche un seul câble. Au-delà de 5 pods, branche-le dans un pod du milieu. Rien de métallique sur les contacts du dessus.

## Ça ne marche pas ?

| Ce que tu vois | Regarde |
|---|---|
| Rouge au démarrage | Soudures SDA, SCL, VCC et GND du GY-291 |
| Il vibre mais ne s'allume pas | Pattes 10 et 20 de l'ESP32 ; 4,2 à 4,5 V sur le point 4.3V |
| La lumière s'arrête au milieu | La première LED éteinte, ou celle juste avant |
| Rien du tout | Sens de J1, puis 3 à 4,2 V sur BAT, puis 3,3 V sur 3V3 |
| Les tapes ne font rien | INT1 du GY-291 et patte 3 de l'ESP32 |
| L'ordinateur ne voit pas l'ESP32 | Un autre câble, ou BOOT appuyé en branchant |

Toujours bloqué ? [Ouvre une discussion](../../../issues) avec une photo.
