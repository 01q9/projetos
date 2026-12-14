# A01 kernel v12-clean-ksu — v11-clean + KernelSU-Next

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15.
Issue: https://github.com/01q9/projetos/issues/2
**Não testado em aparelho. Nada flashado, nenhum SSH no aparelho.**

Autorizado por Lizi em 2026-12-13 03:23 -03 ("Faz uma com kernelsu tambem").

## Uma variável vs v11-clean

Base exatamente a v11-clean (clone limpo ifoodplayer
ac651337be4d493f059339c3163546ccc20d5fa2, config do IKCONFIG stock
+ PRONTO_WLAN/Prima + USER_NS/PID_NS/SYSVIPC/CGROUP_DEVICE/KPROBES,
build-fixes.patch, Android clang 14.0.6 r450784d + GCC ARM 10.3).
Única adição: KernelSU-Next v1.1.1 (commit
0d6bdc6364cbfc73517dcfdf7ab23b0ba8045553, driver 12851), mesma
cópia usada em v2–v10. Sem statx, sem overclock, sem outra mudança.
LOCALVERSION continua vazio.

Integração (ksu-integration.patch): symlink drivers/kernelsu,
obj-$(CONFIG_KSU) em drivers/Makefile, source em drivers/Kconfig,
e o path_umount/can_umount em fs/namespace.c + declaração em
fs/internal.h que o Makefile do próprio KernelSU-Next injeta.

Config diff vs v11-clean: só o bloco KernelSU
(CONFIG_KSU=y, CONFIG_KSU_KPROBES_HOOK=y,
CONFIG_KSU_LSM_SECURITY_HOOKS=y, DEBUG/ALLOWLIST off).

## Verificação

- Build: primeira passada falhou no link (undefined reference to
  path_umount — o Makefile do KSU injeta a função em fs/namespace.c
  durante o build, mas o namespace.o copiado da v11 já estava
  compilado; segunda passada recompilou e EXIT=0). Erro registrado
  em issue. Log: "-- KernelSU-Next version: 12851".
- Image descomprimida 41.005.568 B (v11-clean: 38.892.032 B;
  diferença é o KernelSU). Image.gz 13.437.291 B.
- IKCONFIG extraído da Image: USER_NS=y, PRONTO_WLAN=y, KSU=y,
  KPROBES=y, LOCALVERSION="".
- 89 símbolos ksu_* no System.map.
- Empacotamento igual ao da v11-clean (repack-v12.py: id mkbootimg
  recalculado + AVB footer/vbmeta, ramdisk/DTBs originais).

## Deliverables

- boot-a01q-v12-clean-ksu.img — 67.108.864 B,
  SHA-256 d0f4fdd8bf4386c472658e83f54471fcc47e7b76aaee11e372570044ef25002e
- a01q-kernel-v12-clean-ksu-twrp.zip — 15.224.827 B,
  SHA-256 689d3270afdedb9bd632c5db0b1cc63be0057c4186e75f2b51191fac36b3325e
- BUILD_REPORT.md, build-fixes.patch, ksu-integration.patch,
  config-v12-final, config-v11-base, repack-v12.py

## Teste e riscos

Bateria >50%, backup stock no SD/pendrive já existe. Flashar pelo
TWRP (rcvr3) e ver se passa do logo. Root é o KernelSU-Next
embutido: manager tem que ser v1.1.1/driver 12851
(KernelSU_Next_v1.1.1_12851-release.apk), não atualizar pro v3.
**Não patchar com Magisk.** Se v11-clean bootar e esta cair no
fastbt01, o culpado é o KernelSU; se as duas bootarem, próximo é
v13 = +statx. Rollback: restaurar boot stock pelo TWRP.
