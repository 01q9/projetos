# A01 v6 — checklist ao acordar (preparado 2026-12-11)

## Antes de flashar — backup do v5 bom, separado
O zip do v6 só cria `/sdcard/boot-stock-backup.img` se ele ainda NÃO existir,
e o zip do v5 usava o mesmo nome. Ou seja: esse arquivo pode ser de antes do
v5 (kernel com WiFi quebrado ou stock), não do v5 que funciona.
Então, no TWRP, antes de instalar o v6: Backup > marca só **Boot** e salva
com nome tipo `boot-v5-bom`. Não confia só no backup automático do zip.

## Conferir o download (SHA-256, verificado na VM em 2026-12-11)
- `boot-a01q-userns-v6.img` (67.108.864 bytes):
  `7c6eda7087cc58e7f731a7d6449a4cfe1b0922384d4be67587fca475f03e0243`
- `a01q-kernel-userns-v6-twrp.zip` (15.229.705 bytes):
  `41db63e2096b15c2145304593e8611038b49e518e36bfa9a756d3abf945d6ae9`

## Depois de flashar e bootar, nesta ordem
1. WiFi ligou? (regressão do v2–v4 não pode voltar)
2. No Termux: `unshare --user --map-root-user sh -c 'id'` → `uid=0(root)`
3. No Alpine (`proot-distro login alpine`): `bwrap --version` tem que ser
   **0.12.0** (não rodar `apk upgrade`, senão volta o 0.13 com mount_setattr)
4. O teste que falhou antes:
   `flatpak install --user -y flathub org.gnome.Calculator`

## Se der erro de novo
Manda o erro exato/foto. Dois candidatos conhecidos:
- `statx` de novo → o backport não passou pelo proot; investigar isso, não
  rebuildar às cegas.
- `faccessat doesn't support supplied flags` (glib) → bloqueador separado,
  já anotado no BUILD_REPORT.md, não é o statx.

## Rollback
Bootloop ou WiFi morto: TWRP > Restore do backup `boot-v5-bom` (ou Install
Image > Boot com o .img do v5). Não patchar com Magisk: root é o
KernelSU-Next embutido, manager 1.1.1 / driver 12851.
