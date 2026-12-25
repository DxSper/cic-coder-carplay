# P1 — write-signed sur la F30 (protocole)

Objectif : prouver que le write-signed (re-signature `000003FC` au moment de l'écriture) persiste après un cycle d'alimentation complet.

## Prérequis
- Clé FAT32 avec la release (binaires write-signed + `MFI/` + autorun) et le marqueur `CFW/fsprobe_write.marker` présent (une insertion = une tentative).
- F30, HmiMain `B1107-501-1123S`, CAFD `007_006_059`.

## Étapes
1. **Insertion** → le menu lit le CAFD (`Cod_Master/CAF_ID` → `007_006_059`), affiche le verdict.
   - Journal : `DXMENU.TXT` (`verdict=1 ... key=007_006_059`).
2. **Un seul OUI molette** (APPLY → tourner vers YES → pousser) → le writer `write-signed` :
   - lecture des 6 blocs Cod_Master + reconstruction (permutation vérifiée par la Signature voiture) ;
   - `ncd_apply_and_sign` → `mod648` + nouvelle Signature ;
   - écriture `Cod_Master/HMI` + `Signature` + `Cod_Backup/HMI` → readback → code 0.
   - Journal : `CODINGMENU.TXT` (lignes `4. verdict`, `4. 648 octets signes reconstruits`, `4. edit-set applique`, `5. ECRIT + RELU`, `fin : code retour=0`).
3. **Retire la clé.** Cycle d'alimentation complet : coupe le contact, sors, **verrouille, 10 minutes**.
4. **Relecture** (rebranche la clé → le menu relit) :
   - `b19=0xcc, b49=0x68, b56=0x6e, b3=0xc1` → **PERSISTÉ** → installation CarPlay.
   - `b19=0x44` → **RETOMBÉ** → la signature est rejetée au boot (récupérer `CODINGMENU.TXT` + `BACKUP/`).

## Résultat
- **P2 (persisté)** : succès, coding confirmé, CarPlay s'installe.
- **P3 (retombé)** : échec, remonter `CODINGMENU.TXT` + la dernière sauvegarde `BACKUP/<epoch>/`.

## Codes de sortie du writer
`0` écrit + relu · `1` erreur rien écrit · `2` refus verdict · `3` dry-run/no-op · `4` rollback réussi · `5` état incohérent (garder le contact, `revert --arm`).
