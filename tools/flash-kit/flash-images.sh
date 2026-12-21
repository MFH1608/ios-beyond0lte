#!/bin/bash
# flash-images.sh — Flashe boot.img, system.img et userdata.img dans les partitions existantes.
# Téléphone cible : Galaxy S10e SM-G970F (beyond0lte), en TWRP.
# ⚠️ Écriture réelle sur les partitions. Gardes obligatoires avant chaque écriture.
# Variables : ADB (défaut: adb), B2L_SERIAL, B2L_MODEL (défaut: SM-G970F),
#             IMAGES_DIR (défaut: flash-kit/images).

set -euo pipefail

ADB="${ADB:-adb}"
if [[ -n "${B2L_SERIAL:-}" ]]; then ADB="$ADB -s $B2L_SERIAL"; fi
EXPECTED_MODEL="${B2L_MODEL:-SM-G970F}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
IMAGES_DIR="${IMAGES_DIR:-$SCRIPT_DIR/images}"
BOOT_BYTES=57671680
SYSTEM_BYTES=5976883200
USERDATA_BYTES=119126622208

echo "=== Flash des images iOS (flash-images.sh) ==="
echo ""

# 1. Vérification préalable du téléphone
STATE=$($ADB get-state 2>/dev/null </dev/null || echo "unknown")
if [ "$STATE" != "recovery" ]; then
  echo "ERREUR : téléphone pas en TWRP. État : $STATE"
  exit 1
fi
MODEL=$($ADB shell getprop ro.boot.em.model 2>/dev/null </dev/null | tr -d '\r')
if [ "$MODEL" != "$EXPECTED_MODEL" ]; then
  echo "ERREUR : modèle inattendu ($MODEL != $EXPECTED_MODEL)"
  exit 1
fi
UID=$($ADB shell id -u 2>/dev/null </dev/null | tr -d '\r')
if [ "$UID" != "0" ]; then
  echo "ERREUR : pas root (uid=$UID)"
  exit 1
fi
echo "Téléphone vérifié : TWRP root, $EXPECTED_MODEL"
echo ""

# 2. Vérifier que les images existent
for img in boot.img system.img userdata.img; do
  if [ ! -f "$IMAGES_DIR/$img" ]; then
    echo "ERREUR : $IMAGES_DIR/$img introuvable."
    echo "   Génère l'image avec la chaîne de build, puis place-la ici."
    exit 1
  fi
  echo "Trouvé : $img ($(stat -f %z "$IMAGES_DIR/$img" 2>/dev/null || stat -c %s "$IMAGES_DIR/$img") octets)"
done

# 3. Fonction de garde pour une écriture sur une partition
guard_write() {
  local name=$1 blk=$2 expected_size=$3
  local dev actual mounted
  dev=$($ADB shell readlink -f /dev/block/by-name/$name 2>/dev/null </dev/null | tr -d '\r')
  if [ "$dev" != "/dev/block/$blk" ]; then
    echo "  GARDE ÉCHEC : $name -> $dev (attendu /dev/block/$blk)"
    return 1
  fi
  actual=$($ADB shell blockdev --getsize64 "$dev" 2>/dev/null </dev/null | tr -d '\r')
  if [ "$actual" != "$expected_size" ]; then
    echo "  GARDE ÉCHEC : taille $name = $actual (attendu $expected_size)"
    return 1
  fi
  mounted=$($ADB shell "grep -q '^$dev ' /proc/mounts && echo oui || echo non" </dev/null 2>/dev/null | tr -d '\r')
  if [ "$mounted" = "oui" ]; then
    echo "  GARDE ÉCHEC : $name est monté"
    return 1
  fi
  return 0
}

# 4. Flash d'une image avec readback SHA-256
flash_one() {
  local name=$1 blk=$2 expected_size=$3 img=$4
  echo "=== Flash de $name ($blk) ==="
  if ! guard_write "$name" "$blk" "$expected_size"; then
    echo "  ABANDON : garde échouée pour $name"
    return 1
  fi

  local img_size
  img_size=$(stat -f %z "$img" 2>/dev/null || stat -c %s "$img")
  if (( img_size > expected_size )); then
    echo "  ABANDON : image ($img_size) plus grande que la partition ($expected_size)"
    return 1
  fi

  # Hash hôte
  if command -v shasum >/dev/null 2>&1; then
    HOST_HASH=$(shasum -a 256 "$img" | cut -d' ' -f1)
  else
    HOST_HASH=$(sha256sum "$img" | cut -d' ' -f1)
  fi
  echo "  Hash hôte : $HOST_HASH"

  # Push vers /tmp sur le téléphone
  $ADB push "$img" /tmp/b1l-flash.img </dev/null
  PUSH_HASH=$($ADB shell sha256sum /tmp/b1l-flash.img </dev/null | cut -d' ' -f1)
  echo "  Hash après push : $PUSH_HASH"
  if [ "$PUSH_HASH" != "$HOST_HASH" ]; then
    echo "  ERREUR : hash différent après push"
    $ADB shell rm -f /tmp/b1l-flash.img </dev/null
    return 1
  fi

  # Écriture dd
  echo "  Écriture dd vers $blk..."
  $ADB shell "dd if=/tmp/b1l-flash.img of=$blk bs=4096 conv=fsync && sync && rm -f /tmp/b1l-flash.img" </dev/null

  # Readback exact des img_size octets écrits
  echo "  Readback et vérification SHA-256..."
  READBACK_HASH=$($ADB shell "echo 3 > /proc/sys/vm/drop_caches; head -c $img_size $blk | sha256sum" </dev/null | cut -d' ' -f1)
  echo "  Hash relu : $READBACK_HASH"
  if [ "$READBACK_HASH" = "$HOST_HASH" ]; then
    echo "  OK : $name écrit et vérifié (BOOT/SYSTEM/USERDATA-OK)"
  else
    echo "  ERREUR CRITIQUE : readback échoué pour $name !"
    return 1
  fi
  echo ""
}

# 5. Flash boot (sda14, 57 671 680 octets)
flash_one "boot" "sda14" "$BOOT_BYTES" "$IMAGES_DIR/boot.img"

# 6. Flash system (sda25, 5 976 883 200 octets) — grosse image, utiliser chunks si > 5 Gio
# Ici on tente dd direct ; si le téléphone stalle, utiliser flash-chunked.sh à la place.
flash_one "system" "sda25" "$SYSTEM_BYTES" "$IMAGES_DIR/system.img"

# 7. Flash userdata (sda31, 119 126 622 208 octets) — TRÈS grosse image
# Utiliser flash-chunked.sh pour les gros volumes.
echo "=== Flash de userdata (sda31) ==="
echo "ATTENTION : userdata fait ~111 Gio. Utilise flash-chunked.sh pour une écriture par chunks vérifiés."
echo "Exemple :"
echo "  flash-chunked.sh $IMAGES_DIR/userdata.img userdata /dev/block/sda31 $USERDATA_BYTES"
echo ""
echo "Si tu veux quand même tenter un dd direct (déconseillé pour une si grosse image) :"
echo "  flash_one userdata sda31 $USERDATA_BYTES $IMAGES_DIR/userdata.img"

echo ""
echo "=== Flash terminé ==="
echo "Redémarre le téléphone avec : adb reboot"
