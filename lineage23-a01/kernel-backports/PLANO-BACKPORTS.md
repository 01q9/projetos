# Kernel backports A01 (4.9.227 v13) pro LineageOS 23.2 / Android 16

Data: 2026-12-13. **Preparação apenas: nada compilado, nada flashado,
nada testado em aparelho.** Patches gerados de cópias em /tmp; a árvore
`~/workspace/a01-kernel-v13-clean-ksu-modern/kernel-src` não foi modificada
e img/zip da v13 ficaram intactos (hashes no fim).

## Evidência (grep texto, kernel-src da v13)

| Item | Estado real |
|---|---|
| `MADV_WIPEONFORK` / `VM_WIPEONFORK` | **ausentes** (só existe `MADV_DONTFORK`=10). Bionic do Android 16 aborta sem. |
| `cpuset_v2_mode` | **ausente**: `parse_cgroupfs_options` (kernel/cgroup.c:1679) retorna `-ENOENT` pra token desconhecido → mount do init/libprocessgroup falha. Mas a semântica v2 já existe pra hierarchy default: `effective_cpus/mems`, `hotplug_update_tasks` vs `_legacy`, 10 sites decidindo por `cgroup_subsys_on_dfl()` em kernel/cpuset.c. |
| SELinux allowxperm | **parcial**: xperm de ioctl existe (spec 0x01/0x02, `POLICYDB_VERSION_MAX=30`). Falta o spec **0x03 = nlmsg** (`allowxperm ...:netlink_route_socket nlmsg {...}`, upstream d1d991efaf34). Em policyvers 30 o parser atual trata 0x03 como byte de driver ioctl e não consome o byte seguinte → desalinha o stream da policy. |

Correção ao PORT-STATUS: "allowxperm AUSENTE" era impreciso — ioctl
xperm está lá; o que falta é só o tipo nlmsg 0x03.

## Patches (aplicam limpo em cópia, `patch -p1 --dry-run` ok)

1. `0001-madv-wipeonfork.patch` — valores upstream 18/19,
   `VM_WIPEONFORK=0x00800000` (bit livre nesta árvore), guard anon-only
   em `madvise_behavior`, whitelist em `madvise_behavior_valid`, e
   `dup_mmap` pula `copy_page_range` (VMA fica, páginas zeradas no
   filho; `anon_vma_fork` já roda incondicional aqui).
2. `0002-cpuset-v2-mode.patch` — flag `CGRP_ROOT_CPUSET_V2_MODE`,
   parsing + show_options, helper `is_in_v2_mode()` trocando os 10
   sites `on_dfl`, e mount legado fstype `cpuset` repassando a opção
   (hoje ele ignora `data` e descartaria a opção em silêncio).
   Referências upstream: e1cba4b85daa + b8d1b8ee93df (+1bf67c8fdbda).
3. `0003-selinux-nlmsg-xperm-discard.patch` — consome driver+perms do
   spec 0x03 e **descarta** a regra com `pr_warn_once`; spec
   desconhecido >0x03 vira `-EINVAL` explícito. Vale também pra
   conditional avtab (mesmo `avtab_read_item`).

## Decisões / riscos (ler antes de buildar)

- **Não bumpar `POLICYDB_VERSION_MAX` pra 33.** 31=infiniband (ocons
  novos), 32=glblub, 33=filename transitions comprimidas: formato
  binário que este parser não lê. E o secilc do init compila mirando a
  versão que o kernel reporta — bumpar pode piorar. Se a policy vier
  em v33 mesmo assim, aí é outro backport (parser), não este.
- **Descartar nlmsg xperm ≠ enforcement.** O allow base (com a perm
  grossa `nlmsg`) continua valendo: netdomain mantém todos os tipos
  nlmsg (o vazamento MAC/ARP que a policy do 16 quer fechar pra apps
  continua aberto). Serve pra bring-up/permissive; enforcing final
  pede enforcement real em `netlink_send` ou remover as regras da
  sepolicy. Alternativa sem kernel: strip das regras nlmsg no CIL.
- **cpuset_bind**: `is_in_v2_mode()` lê `top_cpuset.css.cgroup->root->flags`;
  confirmar na compilação/boot que no bind o css já foi rebound pro
  root v1. Se não, o branch do bind pega o caminho legacy uma vez.
  Também `update_cpumask()` ainda mascara `cpus_allowed` por
  `cpu_active_mask` (upstream mudou depois) — `cpus_requested` é
  preservado, então hotplug não destrói o pedido, mas conferir.
- **MADV_WIPEONFORK**: conferir interação com mremap/vma_merge (flags
  diferentes não mergeiam, ok em teoria), KSM/THP e smaps (sem flag
  "wf" no /proc, cosmético). Teste userspace mínimo antes do boot 16:
  mmap anon, escrever, madvise 18, fork, filho lê zeros e pai intacto;
  MADV_KEEPONFORK desfaz; em file-backed retorna EINVAL.
- Fora de escopo aqui (continuam bloqueios do porte): eBPF nível 5.4,
  statx (v14 planejado), config BPF. Estes 3 patches não destravam o
  boot do 16 sozinhos.

## Ordem sugerida quando houver build autorizado

1. Aplicar 0001+0002+0003 numa cópia da árvore (nunca na v13 intacta),
   compilar, bootar ainda na LOS 22.2 atual — uma variável por vez:
   kernel novo + userspace conhecido primeiro.
2. Testes no aparelho: madvise/fork (acima); mount cpuset com
   `cpuset_v2_mode` aparece em /proc/mounts e hotplug não apaga
   `cpus` configurado; policy atual (sem nlmsg) carrega igual.
3. Só depois juntar com userspace 23.2. Rollback: backup TWRP SD
   (restore só boot), bateria >50%, plano de papel.

## Integridade v13 (antes = depois, conferido nesta rodada)

- boot img sha256 `f453dc6163cf2b74b6248ff359ba21aafc119e795d75fefa796b1704641d32fc`
- twrp zip sha256 `18c289e1e24c60130a6d925c19c152879131686b3929b84e640abb45b483fe4d`
