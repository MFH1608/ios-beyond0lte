#!/bin/bash
# check-device.sh — Vérifie l'état du téléphone avant toute opération de flash
# Téléphone cible : Galaxy S10e SM-G970F (beyond0lte), en TWRP.
# Variables : ADB (défaut: adb), B2L_SERIAL, B2L_MODEL (défaut: SM-G970F).

set -euo pipefail

ADB="${ADB:-adb}"
if [[ -n "${B2L_SERIAL:-}" ]]; then ADB="$ADB -s $B2L_SERIAL"; fi
EXPECTED_MODEL="${B2L_MODEL:-SM-G970F}"

echo "=== Vérification du téléphone (check-device.sh) ==="
echo ""

# 1. État TWRP
STATE=$($ADB get-state 2>/dev/null </dev/null || echo "unknown")
echo "-> État adb : $STATE"
if [ "$STATE" != "recovery" ]; then
  echo "ERREUR : le téléphone n'est pas en TWRP/recovery. État actuel : $STATE"
  echo "   -> Redémarre en recovery (Vol- + Power, puis Vol+ + Power)"
  exit 1
fi
echo "   OK : téléphone en TWRP"

# 2. Root
UID=$($ADB shell id -u 2>/dev/null </dev/null | tr -d '\r' || echo "?")
echo "-> UID sur le téléphone : $UID"
if [ "$UID" != "0" ]; then
  echo "ERREUR : le téléphone n'est pas root (uid=$UID)"
  exit 1
fi
echo "   OK : root (uid=0)"

# 3. Modèle (ro.boot.em.model est le seul fiable sur ROM custom)
MODEL=$($ADB shell getprop ro.boot.em.model 2>/dev/null </dev/null | tr -d '\r' || echo "?")
echo "-> ro.boot.em.model : $MODEL"
if [ "$MODEL" != "$EXPECTED_MODEL" ]; then
  echo "ERREUR : modèle inattendu ($MODEL != $EXPECTED_MODEL). ro.product.device est falsifiable sur ROM custom."
  exit 1
fi
echo "   OK : modèle $EXPECTED_MODEL confirmé"

# 4. Partitions cibles et leurs blocs (mesurés sur le SM-G970F 6 GiB)
echo ""
echo "=== Partitions cibles ==="
for entry in "boot:sda14:57671680" "system:sda25:5976883200" "userdata:sda31:119126622208"; do
  name="${entry%%:*}"
  rest="${entry#*:}"
  blk="${rest%%:*}"
  size="${rest##*:}"
  dev=$($ADB shell readlink -f /dev/block/by-name/$name 2>/dev/null </dev/null | tr -d '\r' || echo "?")
  actual=$($ADB shell blockdev --getsize64 "$dev" 2>/dev/null </dev/null | tr -d '\r' || echo "?")
  mounted=$($ADB shell "grep -q '^$dev ' /proc/mounts && echo MONTÉ || echo libre" </dev/null 2>/dev/null | tr -d '\r')
  echo "  $name -> $dev (attendu /dev/block/$blk) | taille: $actual (attendu $size) | $mounted"
  if [ "$dev" != "/dev/block/$blk" ]; then
    echo "   ERREUR : $name ne pointe pas vers /dev/block/$blk"
    exit 1
  fi
  if [ "$actual" != "$size" ]; then
    echo "   ERREUR : taille de $name incorrecte ($actual != $size)"
    exit 1
  fi
  if [ "$mounted" != "libre" ]; then
    echo "   ERREUR : $name est monté ($mounted)"
    exit 1
  fi
done

echo ""
echo "=== TOUTES LES VÉRIFICATIONS SONT OK ==="
echo "Le téléphone est prêt pour une opération de flash (avec backup d'abord)."
