# Porte LineageOS 23.2 a01q — status real

Data: 2026-12-13. Nada flashado, nada testado em aparelho.

## Confirmado nesta rodada
- Branches Axel37733 lineage-22.2 existem: device d3814b1, vendor c6bb5cb,
  kernel 412227179 (bate com kernel da ROM instalada g412227179).
- Device tree clonada (leitura): product lineage_a01q, shipping API 29,
  core_64_bit + full_base_telephony, modelo SM-A015F no fingerprint.
- Kernel v13 (4.9): MADV_WIPEONFORK, cpuset_v2_mode e SELinux allowxperm
  AUSENTES (grep vazio) — backports obrigatorios pro Android 16.
- VM: 132GB livres, 7.8GB RAM, 4 vCPU. Build completo LOS23.2 nao cabe
  (estimativa 164-272GB). Nao iniciar repo sync completo nesta VM.

## Autorizacao
- Lizi autorizou em 2026-12-13 processar/buildar as arvores externas na VM.
- Correcao dela: kernels removidos somente da VM, GitHub intocado.
- VM: kernels antigos removidos, restou apenas a01-kernel-v13-clean-ksu-modern
  (img/zip intactos). Espaco livre subiu para ~139GB.
- Device tree adaptada em device-23.2/samsung/a01q (sem prebuilt kernel/dtbo):
  lunch bp4a, hack shell da framework matrix removido, toolchain GCC removida,
  health HIDL 2.1 trocado por health-service.lineage (a confirmar no build).
- Manifest target-level=5 (FCM Android 11): Android 16 suporta oficialmente
  FCM 6+, bloqueio real a resolver com shims/matriz, nao bumpar no papel.

## Adaptacao 22.2 -> 23.2 (a fazer apos autorizacao)
1. AndroidProducts: lunch lineage_a01q-bp4a-userdebug (token bp4a no 23.2).
2. Manter PRODUCT_SHIPPING_API_LEVEL 29 / target FCM original; nao bumpar.
3. Android.mk restantes -> Android.bp; auditar modulos removidos no 16.
4. Sepolicy vendor API 202504; permissive so bring-up.
5. HALs HIDL fora das matrizes 16 (power-stats, health storage): remover/migrar.
6. Remover start precoce netd; Android 16 sobe netd em bpf-progs-loaded.
7. Kernel: backports MADV_WIPEONFORK, cpuset_v2_mode, SELinux xperm 0x03,
   statx (v14 planejado), eBPF nivel 5.4 (montanha) ou degradar userspace.
8. Build em maquina externa/CI com 250GB+ e 32GB RAM, ou expandir VM.

## Rollback
TWRP atual + backup SD prism/boot/recovery/data; bateria >50%;
primeiro boot 16 migra /data (downgrade no mesmo data falha).
