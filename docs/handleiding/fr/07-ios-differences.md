# Différences avec la version de bureau

Les cartes, les routes, l'AIS et les compléments fonctionnent comme dans OpenCPN sur un
ordinateur. Le
[manuel d'OpenCPN](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(en anglais) s'applique. Cette page indique ce qui fonctionne autrement sur un iPhone ou un
iPad.

## Réglages au lieu d'Options

**Options** s'appelle **Réglages** et est organisé comme l'app Réglages d'iOS, avec dix
rubriques : Cartes, Cartes et marées, Écran, Unités,
Mon bateau et AIS, Routes et marques, Connexions, Alertes et sons,
Compléments et Informations et réparation. Le champ de recherche en haut trouve un réglage par son
nom.

Certains réglages de la version de bureau ont disparu, car ils n'ont qu'une seule bonne valeur
sur un téléphone ou une tablette. Ils sont toujours activés : OpenGL, le déplacement et le zoom
fluides, l'interface tactile. Nord en haut ou route en haut se règle avec le cadre du compas,
en haut à droite.

Une ligne que vous supprimez dans Réglages reste barrée avec **Défaire** jusqu'à ce que vous
touchiez **Effectué**. **Annuler les changements**, en haut de la page principale des Réglages, fait revenir toutes les lignes
supprimées.

## Menus

Il n'y a pas de barre de menus. Maintenez le doigt sur la carte pour ouvrir le menu de la
carte ([Gestes](05-gestures.md)). Il ne propose que des actions pour l'endroit touché ou
l'objet qui s'y trouve. Nouvelle route, groupes de cartes, zoom et superpositions se trouvent
dans la barre d'outils.

Les panneaux en bas de l'écran, comme GRIB, la liste des cibles AIS et les pilotes
automatiques, ont une poignée en haut. Faites-la glisser pour agrandir ou réduire le panneau,
ou vers le bas pour le fermer.

## Les compléments sont intégrés

iOS ne permet pas à une app de charger des compléments pendant son fonctionnement. Les
compléments font donc partie de l'app. Il n'y a pas de gestionnaire de compléments et vous ne
pouvez pas en ajouter d'autres. Voir [Compléments](06-plugins.md).

## Fichiers

Les cartes, les fichiers GRIB, les traces, les enregistrements VDR et les journaux se trouvent
dans le dossier de l'app. Dans l'app Fichiers, c'est **Sur mon iPhone › OpenCPN** ou
**Sur mon iPad › OpenCPN**.

Pour envoyer une route, une trace ou une marque vers un autre appareil, ouvrez le gestionnaire
de routes et de marques et utilisez **Partager** en bas du menu **⋯** (faites défiler si vous ne le voyez pas). Cela crée un fichier GPX
et ouvre la feuille de partage d'iOS (AirDrop, Mail, Enregistrer dans Fichiers).

## Apparence

- L'interface suit l'apparence claire ou sombre de l'appareil. La carte garde le jeu de
  couleurs Jour, Crépuscule ou Nuit que vous choisissez. En Crépuscule et en Nuit, toute
  l'interface est d'un rouge atténué, y compris les feuilles, les panneaux et les boutons de la carte.
- Le texte suit la taille de texte réglée dans l'app Réglages d'iOS. Les réglages de police
  de la version de bureau ont disparu.
- La barre d'outils et les cadres sur la carte se masquent sur le côté. Touchez l'onglet sur
  le bord pour les faire revenir ([Gestes](05-gestures.md)).

## Barre de carte et bordures

**Réglages › Écran › Barre de carte** contient **Barre des cartes : Voir** et **Informations détaillées**. **Bordure** dans **Réglages › Cartes** active ou désactive les bordures des cartes.

## Non disponible

- Les connexions série et USB. Les données arrivent par le réseau ou par le GPS de l'appareil
  ([Connecter votre bateau](04-connections.md)).
- Les cartes o-charts chiffrées. Le complément o-charts est inclus, mais pas le service qui
  déchiffre ces cartes.

Retour au [sommaire](README.md)
