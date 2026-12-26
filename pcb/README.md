# Board

**[Français plus bas](#français)**

![Top view to compare with the preview of the factory](check-image.jpg)

| Folder | For |
|---|---|
| `jlcpcb/` | JLCPCB: Gerber, BOM, placement (CPL) |
| `other-fab/` | PCBWay and others: Gerber, BOM in Excel with manufacturer references, KiCad placement |
| `kicad/` | The source, to change the board |
| `schematic.pdf` | The full schematic |

## Order from JLCPCB

1. Add `V3_1_gerber.zip`. The size must read 90.4 × 90.4 mm.
2. PCB Color `Black`, Surface Finish `LeadFree HASL`, Via Plating Method `Not Specified`. Leave the rest.
3. Turn on **PCB Assembly**: `Economic`, `Top Side`, **Confirm Parts Placement: Yes**.
4. BOM file: `V3_2_composants.csv`. CPL file: `V3_3_positions.csv`. All 32 lines must be ticked.
5. In the preview, compare with the picture above: the cut corner of each LED faces the white dot, the USB socket sticks out of the edge, and the two white sockets J1 and J2 fill their frame. **Don't pay if J1 is turned round: it would swap the battery + and −.**

U1, U2, M1 and J4 stay empty: those are the parts you solder.

In December 2026 we estimated 79 to 91 € for 5 assembled boards, delivery and VAT to France included. Only the basket tells the real price.

**The first batch is still on order: these files passed every check on a computer, but no assembled board has been tested yet.**

## Français

1. Envoie `V3_1_gerber.zip`. La taille affichée doit être 90,4 × 90,4 mm.
2. Couleur `Black`, finition `LeadFree HASL`, « Via Plating Method » `Not Specified`. Laisse le reste.
3. Allume **PCB Assembly** : `Economic`, `Top Side`, **Confirm Parts Placement : Yes**.
4. BOM : `V3_2_composants.csv`. CPL : `V3_3_positions.csv`. Les 32 lignes doivent être cochées.
5. Compare l'aperçu avec l'image : coin coupé de chaque LED face au point blanc, prise USB qui dépasse, prises J1 et J2 dans leur cadre. **Ne paie pas si J1 est à l'envers : le + et le − de la pile seraient échangés.**

U1, U2, M1 et J4 restent vides : c'est toi qui les soudes. Prix estimé en décembre 2026 : 79 à 91 € les 5 cartes assemblées, livraison et TVA comprises. **La première série est encore en commande : ces fichiers ont passé tous les contrôles sur ordinateur, mais aucune carte assemblée n'a encore été essayée.**
