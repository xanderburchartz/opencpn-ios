# Connecter votre bateau

L'app reçoit les données du bateau par Wi-Fi : d'un multiplexeur NMEA 0183, d'une passerelle
NMEA 2000 ou d'un serveur Signal K. L'iPhone ou l'iPad doit être sur le réseau du bateau.

Ouvrez **Réglages › Connexions**. Chaque connexion indique si des données arrivent :
**Réception**, **Pas de données** ou **Injoignable**.

## Trouver des sources

Touchez **Chercher des sources**. L'app écoute et cherche sur le réseau :

- des données NMEA en UDP sur les ports 10110, 2000 et 1458 ;
- des données NMEA en TCP sur les ports 10110, 2000, 1456, 1457 et 39150, aux adresses de
  votre propre réseau ;
- des serveurs Signal K.

Choisissez les sources voulues et confirmez. Elles sont ajoutées comme connexions d'entrée,
qui ne font que recevoir.

## Ajouter une connexion vous-même

Touchez **Ajouter une connexion** et choisissez **Réseau**. Réglez ensuite :

| Réglage | Choix |
|---|---|
| **Protocole reseau** | **TCP**, **UDP**, **GPSD** ou **Signal K**, selon votre passerelle ou serveur |
| **Protocole de données** | **NMEA 0183**, ou **NMEA 2000** pour une passerelle NMEA 2000 |
| **Adresse IP** | l'adresse IP de la passerelle ou du serveur |
| **Port com** | le port de la passerelle ou du serveur |

Touchez **Effectué**. Par défaut, le port est 10110 pour TCP et UDP, 2947 pour GPSD et 3000
pour Signal K. Le manuel de votre passerelle indique le protocole et le port qu'elle utilise.

- Les multiplexeurs **NMEA 0183** et les passerelles Wi-Fi envoient le plus souvent en TCP ou
  UDP sur le port 10110.
- **NMEA 2000** arrive dans l'app par une passerelle qui l'envoie sur le réseau, par exemple
  en TCP ou UDP. Choisissez **NMEA 2000** comme protocole de données si la passerelle envoie
  des messages NMEA 2000, ou **NMEA 0183** si elle les convertit.
- **Signal K** : choisissez **Signal K** avec l'adresse du serveur.

Touchez une connexion pour la modifier, balayez-la vers la gauche pour la supprimer, et
désactivez-la avec son interrupteur.

## Émettre

Pour envoyer des données, par exemple vers un pilote automatique, activez **données sortante par
ce port** dans la connexion. C'est désactivé pour une nouvelle connexion. Les réglages d'envoi,
comme le format, se trouvent sur la page Connexions, sous **Sortie vers GPS ou pilote**.

## Pas sur iOS

Les connexions série, USB et Bluetooth ne sont pas disponibles sur iOS.

Pour le détail des réglages de connexion, voir
[Connections dans le manuel d'OpenCPN](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(en anglais).

Suivant : [Gestes](05-gestures.md)
