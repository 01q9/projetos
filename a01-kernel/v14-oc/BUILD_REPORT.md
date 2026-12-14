# A01 kernel v14-oc — v13 + overclock (uma variável)

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15, kernel 4.9.227.
Base: v13-clean-ksu-modern (bootou em aparelho real 2026-12-13, KernelSU-Next
v3.2.0-legacy driver 33129 Working, Zygisk Next Enabled).
**NÃO TESTADO em aparelho. Nada flashado.**

## Mudança única vs v13
`drivers/cpufreq/cpufreq.c`: `store_scaling_max_freq` força policy max =
`cpuinfo.max_freq`, ignorando o teto que userspace escreve. Desbloqueia os
OPPs já existentes na tabela: big 2.016 GHz (teto userspace era 1.7088),
little 1.4592 GHz (era 1.1712). Nenhuma voltagem inventada, nenhum OPP novo.
Thermal/cooling continua limitando. Efeito colateral conhecido: cap manual
abaixo do teto é ignorado (mesmo comportamento do overclock v8).
Config idêntica à v13 (diff vazio). Patch: `v14-oc.patch`.

## Build/verificação (VM)
- Incremental sobre cópia da árvore v13, clang 14.0.6 + GCC ARM 10.3, -j2, EXIT=0.
- Image 41.009.664 B, Image.gz 13.448.416 B.
- IKCONFIG: USER_NS=y, PRONTO_WLAN=y, KPROBES=y, KSU=y, KSU_KPROBES_HOOK=y.
- 150 símbolos ksu_* no System.map (igual v13).
- Repack: ramdisk/DTB/AVB da v13, id mkbootimg recalculado (repack-v14.py).

## Deliverables
- boot-a01q-v14-oc.img — 67.108.864 B
  SHA-256 ff2fd20e9977a0c58c2ff04c63a3c3747a769f8600033650651d1f4d3c0dd8cc
- a01q-kernel-v14-oc-twrp.zip — 15.236.924 B
  SHA-256 2f233c39829d86c13b85392c1476e953febfd30daf65f2d24024897af60fa1a9

## Manager
KernelSU-Next manager v3.2.0 (driver 33129). **Não aceitar upgrade v3.4.2**,
quebra o pareamento. Não patchar com Magisk.

## Teste e riscos — ler antes de flashar
- **Bateria >50%, carregador plugado. Backup TWRP no SD antes** (ideal:
  boot-v13-bom só-Boot; segunda via: zip/img da v13 no SD).
- Flash pelo rcvr3 (TWRP). Passou do logo: conferir
  `/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq` = 2016000 e
  cpu4 = 1459200, WiFi, touch, manager Working, `su -c id`, USER_NS unshare.
  Nota: v14 aqui é overclock (a pedido da Lizi), não o statx do plano antigo;
  statx fica pra próxima.
- OC pode falhar tarde (reboot em uso/calor), não só no boot. Só vira
  known-good após reboot normal + uso sustentado. Não sobrescrever o
  backup da v13 com backup da v14 antes disso.
- Rollback: Volume- + Power 10s, rcvr3, restore só Boot do backup v13.
