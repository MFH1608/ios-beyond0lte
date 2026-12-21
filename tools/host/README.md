# tools/host — outils côté PC (ex `~/Developer/s10-port/b1l-tools`)

Importés tels quels le 2026-12-04, sans les copies `.before-*` ni les binaires construits (`.ipa`, `nc-static`).
Changements à l'import :
- le numéro de série du téléphone et le chemin d'`adb` viennent de `B2L_SERIAL` et `ADB` (voir `config/local.env.example`) ;
- `b1l-build.sh` construit le dépôt qui le contient ; `system-add-*` et `system-pull-changed.sh` utilisent
  `tools/host/` du dépôt par défaut (`B1L_TOOLS` pour surcharger) et `out/live/` du dépôt (`B2L_LIVE_DIR`).

Cible par défaut : **Galaxy S10e SM-G970F (`beyond0lte`)**. Les gardes utilisent `B2L_MODEL` (défaut `SM-G970F`),
`B2L_SYSTEM_BLOCK`/`B2L_SYSTEM_BYTES` (défaut `/dev/block/sda25` / `5976883200`) et `B2L_BOOT_BLOCK`/`B2L_BOOT_BYTES`
(défaut `/dev/block/sda14` / `57671680`). Pour le S10/S10+ : `B2L_MODEL=SM-G973F` ou `SM-G975F`, et
`B2L_SYSTEM_BYTES=7340032000` sur le S10.

Ces scripts écrivent sur le téléphone (`flash-*`, `system-add-*`, `install-*`, `set-*`) : ne jamais les lancer sans
l'accord du propriétaire. Les chemins de travail restent surchargeables par `S10_PORT`, `B2L_ROOT`, `MU_WORK`,
`PY_ENV`, `GL_BUILD` et `SET_BUILD`.
