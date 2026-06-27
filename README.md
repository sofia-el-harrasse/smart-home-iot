# 🏠 Maison Intelligente — Projet IoT

Projet réalisé dans le cadre du module **Internet des Objets (IoT)**.

## 📋 Description du projet

Ce projet implémente une **maison intelligente** permettant de contrôler à distance l'éclairage et les volets d'une maison, avec une réponse automatique en cas de détection de fumée.

### Cas d'usage traité

> Contrôle domotique des lumières et volets via MQTT, avec sécurité incendie intégrée (ouverture automatique des volets en cas de détection de fumée).

\---

## 🏗️ Architecture globale

```
┌─────────────────────┐
│   ESP32 (Wokwi)      │
│                      │
│  💡 4 Relais (lumières) │
│  🪟 2 Servos (volets)   │
│  🔥 Capteur fumée       │
│  🔘 4 Boutons physiques │
│  📟 Écran LCD            │
└──────────┬───────────┘
           │ Wi-Fi
           ▼
┌─────────────────────┐
│  Broker MQTT          │
│  (HiveMQ public)      │
│  broker.hivemq.com    │
│  port 1883            │
└──────────┬───────────┘
           │
           ▼
┌─────────────────────┐
│     Node-RED          │
│                      │
│  Dashboard web        │
│  Compteur kWh          │
│  Alertes email         │
│  Planification (cron)  │
└──────────────────────┘
```

\---

## 🔧 Technologies utilisées

|Composant|Technologie|Justification|
|-|-|-|
|Microcontrôleur|ESP32 (simulé Wokwi)|Wi-Fi intégré, faible coût, large communauté|
|Communication L2|Wi-Fi|Infrastructure domestique existante, portée suffisante pour une maison|
|Protocole applicatif|MQTT|Léger, pub/sub adapté à l'IoT, faible consommation bande passante|
|Broker|HiveMQ (public)|Gratuit, accessible pour la simulation, pas de configuration serveur|
|Visualisation|Node-RED|Open-source, dashboard intégré, intégration MQTT native, sans code|
|Notification|Email (SMTP Gmail)|Alerte proactive en cas d'anomalie|

\---

## 📡 Liste des topics MQTT

### Lumières

|Topic|Direction|Valeurs|Description|
|-|-|-|-|
|`home/relay1/cmd`|Node-RED → ESP32|`"1"` / `"0"`|Commande lumière Salon|
|`home/relay2/cmd`|Node-RED → ESP32|`"1"` / `"0"`|Commande lumière Chambre|
|`home/relay3/cmd`|Node-RED → ESP32|`"1"` / `"0"`|Commande lumière Cuisine|
|`home/relay4/cmd`|Node-RED → ESP32|`"1"` / `"0"`|Commande lumière Salle de bain|
|`home/relay1..4/state`|ESP32 → Node-RED|`"1"` / `"0"`|État réel de chaque lumière|

### Volets

|Topic|Direction|Valeurs|Description|
|-|-|-|-|
|`home/volet1/cmd`|Node-RED → ESP32|`"OPEN"` / `"CLOSE"`|Commande volet Salon|
|`home/volet2/cmd`|Node-RED → ESP32|`"OPEN"` / `"CLOSE"`|Commande volet Chambre|
|`home/volet1..2/state`|ESP32 → Node-RED|`"OPEN"` / `"CLOSED"`|État réel de chaque volet|

### Sécurité \& Système

|Topic|Direction|Valeurs|Description|
|-|-|-|-|
|`home/smoke/alert`|ESP32 → Node-RED|`"1"` / `"0"`|Alerte détection de fumée|
|`home/system/status`|ESP32 → Node-RED|`"ESP32 Online"`|Statut de connexion|

\---

## 🔥 Fonctionnement de l'alerte incendie

```
Capteur de fumée détecte un seuil anormal (analogRead > 2000)
        │
        ▼
ESP32 déclenche automatiquement :
        │
        ├──→ Ouverture des volets (servo 0° → 90°)
        ├──→ Allumage de toutes les lumières
        ├──→ Allumage LED rouge d'alerte
        └──→ Publication MQTT home/smoke/alert = "1"
                    │
                    ▼
            Node-RED reçoit l'alerte
                    │
                    └──→ Envoi automatique d'un email d'urgence
```

Cette logique est **gérée entièrement côté ESP32** pour garantir une réaction immédiate même si la connexion à Node-RED est temporairement indisponible.

\---

## ⏰ Automatisation programmée (Node-RED Cron)

Deux nœuds `inject` configurés en mode cron permettent l'ouverture/fermeture automatique des volets :

```
"crontab": "00 07 \* \* \*"   → 07h00 chaque jour → home/volet/cmd = "OPEN"
"crontab": "00 20 \* \* \*"   → 20h00 chaque jour → home/volet/cmd = "CLOSE"
```

Aucune modification du code ESP32 n'est nécessaire — toute la logique de planification est gérée côté Node-RED, ce qui illustre la séparation entre la couche matérielle (ESP32) et la couche orchestration (Node-RED).

\---

## ⚡ Optimisation énergétique

|Mécanisme|Implémentation|
|-|-|
|Light Sleep ESP32|Activé après 30 secondes d'inactivité (`esp\_light\_sleep\_start()`)|
|Lecture capteur non bloquante|Capteur de fumée lu toutes les 2 secondes seulement (`millis()`, pas `delay()`)|
|Micro-délai de boucle|`delay(10)` entre cycles pour limiter la charge CPU|
|Compteur de consommation|Calcul en temps réel des kWh consommés par chaque lumière (Node-RED)|
|Tarification estimée|Coût affiché en DH selon consommation réelle (1.18 DH/kWh)|

### Principe de non-blocage (`millis()` vs `delay()`)

```cpp
// ❌ delay() bloque tout le programme, y compris MQTT
delay(1000);

// ✅ millis() ne bloque jamais, permet le traitement MQTT en continu
if (millis() - lastCheck < 1000) return;
lastCheck = millis();
```

Ce principe est appliqué systématiquement dans le code pour garantir que `client.loop()` (traitement MQTT) ne soit jamais interrompu.

\---

## 📌 Particularité matérielle — broches input-only

Le capteur de fumée est connecté sur la broche **GPIO 34**, qui appartient au groupe des broches *input-only* de l'ESP32 (34, 35, 36, 39). Ces broches ne disposent pas de circuiterie de sortie et sont optimisées pour la lecture analogique (ADC) — elles sont donc idéales pour un capteur, mais ne peuvent jamais piloter un actionneur.

\---

## 🛡️ Sécurité — authentification dashboard

Une authentification HTTP Basic Auth a été ajoutée dans `settings.js` de Node-RED pour protéger l'accès au dashboard `/ui`, répondant ainsi à la limite identifiée d'absence de contrôle d'accès sur un système de contrôle domotique exposé.

\---

## 🔄 Choix MQTT vs MQTTS

Le projet utilise **MQTT (port 1883, non chiffré)** plutôt que MQTTS pour des raisons de simplicité de simulation Wokwi et de compatibilité avec le broker public HiveMQ. En environnement de production réelle, une migration vers **MQTTS (port 8883, TLS)** serait recommandée pour chiffrer les échanges entre l'ESP32 et le broker.

\---

## 📊 Compteur de consommation énergétique

|Pièce|Relais|Puissance simulée|
|-|-|-|
|Salon|Relay 1|60 W|
|Chambre|Relay 2|40 W|
|Cuisine|Relay 3|75 W|
|Salle de bain|Relay 4|25 W|

Le calcul kWh est effectué côté Node-RED via un nœud `function`, avec persistance des données (`flow.set`/`flow.get` + `contextStorage: localfilesystem`) afin que le compteur ne se réinitialise pas à chaque redéploiement.

\---

## 📧 Alerte consommation prolongée

Si une lumière reste allumée plus de **30 minutes**, un email d'alerte est automatiquement envoyé via un nœud `e-mail` (SMTP Gmail), précisant la pièce concernée, la durée et le coût estimé.

\---

## ⚠️ Limites identifiées et améliorations possibles

|Limite|Amélioration envisagée|
|-|-|
|MQTT non chiffré|Migration vers MQTTS (TLS, port 8883)|
|Broker public partagé|Utiliser un broker MQTT privé/dédié|
|Simulation Wokwi (pas de matériel réel)|Déploiement sur ESP32 physique|
|Authentification basique|OAuth2 / gestion multi-utilisateurs|
|Capteur de fumée simulé|Capteur MQ-2 réel avec calibration|

\---

## 📂 Structure des fichiers du projet

```
project/
├── sketch.ino           # Code ESP32 (lumières + volets + fumée)
├── diagram.json          # Schéma Wokwi (composants + connexions)
├── libraries.txt          # PubSubClient, ESP32Servo
└── nodered\_flow.json     # Flow Node-RED (dashboard, kWh, email, cron)
```

\---

## 👤 Auteur

Projet réalisé pour le module **Internet des Objets (IoT)**

