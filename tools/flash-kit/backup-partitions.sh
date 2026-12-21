#!/bin/bash
# backup-partitions.sh — Sauvegarde les partitions importantes avant toute modification.
# Utilise adb depuis TWRP. Ne touche AUCUNE partition en écriture (lecture seule).
# Variables : ADB (défaut: adb), B2L_SERIAL, B2L_MODEL (défaut: SM-G970F),
#             BACKUP_DIR (défaut: flash-kit/backup-<date>).

set -euo pipefail

ADB="${ADB:-adb}"
if [[ -n "${B2L_SERIAL:-}" ]]; then ADB="$ADB -s $B2L_SERIAL"; fi
EXPECTED_MODEL="${B2L_MODEL:-SM-G970F}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DATE=$(date +%Y%m%d_%H%M%S)
BACKUP_DIR="${BACKUP_DIR:-$SCRIPT_DIR/backup-$DATE}"

echo "=== Sauvegarde des partitions importantes ==="
echo "Répertoire de destination : $BACKUP_DIR"
mkdir -p "$BACKUP_DIR"

# Vérification préalable
STATE=$($ADB get-state 2>/dev/null </dev/null || echo "unknown")
if [ "$STATE" != "recovery" ]; then
  echo "ERREUR : le téléphone n'est pas en TWRP. État : $STATE"
  exit 1
fi
MODEL=$($ADB shell getprop ro.boot.em.model 2>/dev/null </dev/null | tr -d '\r')
if [ "$MODEL" != "$EXPECTED_MODEL" ]; then
  echo "ERREUR : modèle inattendu ($MODEL != $EXPECTED_MODEL)"
  exit 1
fi
DEV_UID=$($ADB shell id -u 2>/dev/null </dev/null | tr -d '\r')
if [ "$DEV_UID" != "0" ]; then
  echo "ERREUR : le téléphone n'est pas root (uid=$DEV_UID)"
  exit 1
fi

echo "Téléphone vérifié : TWRP root, $EXPECTED_MODEL"
echo ""

# Liste des partitions à sauvegarder (nom:bloc:taille_attendue), mesurée sur SM-G970F.
declare -a PARTS=(
  "boot:sda14:57671680"
  "system:sda25:5976883200"
  "userdata:sda31:119126622208"
  "recovery:sda15:67633152"
  "dtb:sda12:8388608"
  "dtbo:sda13:8388608"
  "vbmeta:sda23:65536"
  "efs:sda3:20971520"
  "sec_efs:sda7:20971520"
  "cpefs:sdd1:6291456"
  "radio:sda16:52428800"
  "keystorage:sda6:524288"
  "steady:sda9:4194304"
  "persistent:sda18:524288"
  "misc:sda19:1048576"
  "param:sda4:8388608"
  "up_param:sda5:8388608"
  "uh:sda10:2097152"
  "uhcfg:sda11:4194304"
)

for entry in "${PARTS[@]}"; do
  name="${entry%%:*}"
  rest="${entry#*:}"
  blk="${rest%%:*}"
  size="${rest##*:}"

  echo "--- Sauvegarde de $name ($blk) ---"

  # Vérifier que le bloc existe
  dev=$($ADB shell readlink -f /dev/block/by-name/$name 2>/dev/null </dev/null | tr -d '\r' || echo "")
  if [ -z "$dev" ]; then
    echo "  SKIP : bloc by-name/$name introuvable"
    continue
  fi
  echo "  Bloc : $dev"

  # Vérifier que ce n'est pas monté
  mounted=$($ADB shell "awk -v d='$dev' -v n='$name' '\$1==d || \$1 ~ (\"/by-name/\" n \"\$\") {found=1} END{print found?\"oui\":\"non\"}' /proc/mounts" </dev/null 2>/dev/null | tr -d '\r')
  if [ "$mounted" = "oui" ]; then
    echo "  SKIP : $name est monté, ne peut pas être sauvé à chaud"
    continue
  fi

  # Taille attendue vérifiée avant lecture
  actual=$($ADB shell blockdev --getsize64 "$dev" 2>/dev/null </dev/null | tr -d '\r')
  if [ "$actual" != "$size" ]; then
    echo "  ERREUR : taille inattendue pour $name ($actual != $size)"
    continue
  fi

  # Sauvegarde via hash sur le téléphone, puis pull
  echo "  Lecture de $name vers l'hôte..."
  $ADB shell "dd if=$dev bs=4194304 2>/dev/null | sha256sum" </dev/null | tee "$BACKUP_DIR/${name}.sha256.phone"

  $ADB pull "$dev" "$BACKUP_DIR/${name}.img" </dev/null 2>/dev/null || {
    echo "  ERREUR : échec du pull de $name"
    continue
  }

  # Vérifier le hash côté hôte
  if command -v shasum >/dev/null 2>&1; then
    HOST_HASH=$(shasum -a 256 "$BACKUP_DIR/${name}.img" | cut -d' ' -f1)
  else
    HOST_HASH=$(sha256sum "$BACKUP_DIR/${name}.img" | cut -d' ' -f1)
  fi
  PHONE_HASH=$(head -c 64 "$BACKUP_DIR/${name}.sha256.phone")
  echo "  Hash téléphone : $PHONE_HASH"
  echo "  Hash hôte      : $HOST_HASH"
  if [ "$HOST_HASH" = "$PHONE_HASH" ]; then
    echo "  OK : hash identique"
  else
    echo "  ERREUR : hash différent ! Le fichier peut être corrompu."
  fi
  echo ""
done

echo "=== Sauvegarde terminée dans $BACKUP_DIR ==="
echo "Conserve ce dossier en sécurité. Il contient l'IMEI et des données sensibles."
