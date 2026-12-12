# A01 kernel v9 — BUILD REPORT (hardening pós-bootloop v7/v8, duas versões)

Samsung Galaxy A01 SM-A015M (a01q), SDM439, LineageOS 22 / Android 15.
Autorizado por Lizi 2026-12-12 19:29–19:33 -03. Issue:
https://github.com/01q9/projetos/issues/2
**Não testado em aparelho físico. Correção NÃO provada.**

## Problema

Na v7, usando YouTube normalmente, o A01 reiniciou sozinho e ficou
em bootloop no fastboot nativo Samsung. Parou ao voltar pro kernel
da ROM (pré-v1, estável, sem USER_NS). A v8 herdou o bootloop
(testada 2026-12-12 à noite). Hipótese da Lizi: algum dado de
usuário causa isso só no aparelho dela.

Evidência dmesg: pstore só pmsg-ramoops-0 (sem panic log),
sec_debug.reset_reason=0x7, Widevine HAL crash-loopando, radio HAL
ausente, audit_lost ~185k em 5 min, kgsl perf counter anormal.

## Investigação

- Diff config v7 vs IKCONFIG original: pequeno (USER_NS/PID_NS/
  IPC_NS/SYSVIPC/CGROUP_DEVICE/KPROBES, KSU, PRONTO_WLAN, =m→=y).
  Original: WATCHDOG=y + SOFT_WATCHDOG=y; v7: WATCHDOG desligado
  (QCOM_WATCHDOG_V2=y nos dois). PSTORE_CONSOLE/RAM/PMSG, AUDIT,
  SEC_DEBUG, MSM_VIDC_3X idênticos. Ramoops DT tem
  console/ftrace/pmsg-size 0x40000, mas PSTORE_FTRACE estava off.
- Patches statx v6/v7 revisados: refcount ok, compat ok, sem bug
  óbvio. Improvável relação com YouTube.
- Causas plausíveis ranqueadas (incerteza honesta):
  1. Mismatch source ifoodplayer lineage-19.1 vs vendor/userspace
     Android 15: vidc/kgsl/Widevine (YouTube exercita os três),
     interagindo com userdata/módulos dela (Zygisk Next/Vector em
     /data/adb, dados Widevine/media) que o kernel da ROM tolera.
  2. Pressão de memória 2GB + flood de audit + kswapd, watchdog
     Qualcomm sem pet.
  3. KernelSU kprobes hooks.
  4. Térmica/bateria.
  5. USER_NS/statx/PRONTO: improvável.

## Mudanças v9 (base v7, mínimas)

- Config: WATCHDOG/WATCHDOG_CORE/SOFT_WATCHDOG=y (paridade com
  kernel da ROM), FUNCTION_TRACER+PSTORE_FTRACE=y (próximo crash
  deixa log no ramoops), LOG_BUF_SHIFT 17→18.
- `kernel/audit.c`: audit_rate_limit padrão 20/s (corta flood de
  printk avc; auditctl pode subir). Patch: audit-rate-limit.patch.
- Versão OC: + patch cpufreq da v8 (destrava scaling_max_freq pros
  degraus existentes 2016000/1459200, sem frequência/voltagem nova).
- Sem mount_setattr/WireGuard. KernelSU-Next 12851, clang 14.0.6.

## Verificação

- Build EXIT=0 nas duas (build-v9.log, build-v9-oc.log).
  KernelSU-Next version 12851 no log. Primeira tentativa falhou
  por bc ausente na VM; issue #3 registrada.
- IKCONFIG extraído das duas Image.gz: PRONTO_WLAN=y, USER_NS=y,
  KSU=y, SOFT_WATCHDOG=y, PSTORE_FTRACE=y.
- System.map OC: store_scaling_max_freq, sys_statx, 85 ksu_*.
- Repack igual v7/v8: header/ramdisk/DTBs originais, só kernel_size.
- Zips TWRP contêm boot.img 67,108,864 bytes.

## Deliverables

- `boot-a01q-userns-v9.img` — 67,108,864 bytes, SHA-256
  `3728dba7022b14b166d58bf3d6970585d452123719764a06d1ebfa25f8e2080d`
- `a01q-kernel-userns-v9-twrp.zip` — SHA-256
  `db9668e5e860b0c8a82eecb5664b2feffae209feba517cff83f186459d8b82e4`
- `boot-a01q-userns-v9-oc.img` — 67,108,864 bytes, SHA-256
  `71ac423d4a50859b4b098861ca9aec694f6b0b1602a11f503651aa3dd8398976`
- `a01q-kernel-userns-v9-oc-twrp.zip` — SHA-256
  `92711ede7a24a0161822d3f6e08099685890ee13ae27a4e6f928f8c285a75540`

## Riscos / teste

- **Não testado.** Bootloop pode voltar; v7 não é mais conhecida boa.
- Antes de flashar: backup nomeado do boot atual (ROM) no TWRP e
  cópia fora do aparelho. Não patchar com Magisk. Manager
  KernelSU-Next v1.1.1/12851.
- Teste discriminante sugerido (só com autorização): v9 sem OC
  primeiro; se bootloop, desativar módulos KernelSU (/data/adb) e
  retestar; limpar dados Widevine/media; pegar /sys/fs/pstore após
  crash. OC só depois da sem-OC estável: mais calor/bateria.
