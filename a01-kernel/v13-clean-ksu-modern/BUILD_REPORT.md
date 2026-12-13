# A01 kernel v13-clean-ksu-modern — KSU moderno na base v11-clean

Samsung Galaxy A01 SM-A015M (a01q), LineageOS 22 / Android 15, kernel 4.9.227.
Issue: https://github.com/01q9/projetos/issues/2
**Não testado em aparelho. Nada flashado, nenhum SSH no aparelho.**
Autorizado por Lizi em 2026-12-13 03:53 -03 ("ksu moderno nesse kernel, usa a v11 de base").

## Resultado curto

KSU moderno **puro** (KernelSU-Next main v3.4.0) **não compila** no 4.9.
KSU moderno **legacy** (KernelSU-Next v3.2.0-legacy, driver 33129) **compila**
com shims pequenos. Esta imagem é a legacy. Uma variável vs v11-clean:
só o KernelSU.

## Main v3.4.0 — erros concretos (verificado, não chute)

Clone rifsxd/KernelSU-Next tag v3.4.0 (1a879d6a), integrado na cópia da
v11-clean, `make drivers/kernelsu/`:

1. `hook/syscall_hook.h: error: unknown type name 'syscall_fn_t'`
   (tipo arm64 só existe em kernel novo; shim typedef tentado)
2. `feature/sulog.c: fatal error: 'linux/compiler_types.h' file not found`
   (header 5.3+; shim wrapper tentado)
3. `hook/lsm_hook.c`: LSM mudou de hlist pra list em 5.x —
   `incompatible pointer types ... struct hlist_node`, `no member named
   'pprev'`, `no member named 'lsm' in 'struct security_hook_list'`,
   `no member named 'first' in 'struct list_head'`.
   Sem guards <5.0 no código. Corrigir isso é port, não shim. Paramos aqui
   (timebox), base intacta. Patch dos shims tentados: ksu-v340-shims.patch.

## Legacy v3.2.0-legacy — o que compilou

Tag v3.2.0-legacy (9b08e88862000d5c50fb2e43a5b75123cf472e54, 2026-04-15),
camada compat/ com guards explícitos pra 4.9/4.14. Log de build:
`-- KernelSU-Next version: 33129`.

Integração: symlink drivers/kernelsu -> ksu-next-src/kernel,
obj-$(CONFIG_KSU) em drivers/Makefile, source em drivers/Kconfig.
Config diff vs v11-clean: exatamente 11 linhas adicionadas, 0 mudadas —
CONFIG_KSU=y, CONFIG_KSU_KPROBES_HOOK=y (manual hook off), resto off.
Pré-requisitos já =y na v11 (KPROBES, OVERLAY_FS, TMPFS_XATTR...).

Shims necessários (pequenos, documentados):
- ksu-legacy-shims.patch: cast `(void *)p` em kvfree, compat/kernel_compat.c
- include/linux/compiler_types.h: wrapper pra linux/compiler.h (5.3+)
- include/uapi/linux/sched/types.h + include/linux/sched/types.h:
  sched_attr (4.13+), guard __KERNEL__ pra não redefinir o de linux/sched.h
- Kbuild do próprio KSU injeta via sed: path_umount/can_umount em
  fs/namespace.c + fs/internal.h, atomic_t filter_count em
  include/linux/seccomp.h. Verificado presente na árvore.

## Verificação

- Build completa EXIT=0 (Image.gz), clang 14.0.6 + GCC ARM 10.3, -j2.
- Image 41.009.664 B (v11-clean: 38.892.032), Image.gz 13.447.964 B.
- IKCONFIG da Image: USER_NS=y, PRONTO_WLAN=y, KPROBES=y, KSU=y,
  KSU_KPROBES_HOOK=y, manual hook off.
- 150 símbolos ksu_* no System.map. Versão driver: 33129.
- Empacotamento igual v11-clean (repack-v13.py: id mkbootimg + AVB,
  ramdisk/DTBs originais). update-binary do zip corrigido: nome interno
  boot.img e banner v13 (o da v11 ainda dizia v6/statx/12851 e extraía
  boot-a01q-userns-v8.img — zip da v11 falharia na extração, sem flashar).
- Erros no caminho: os do main v3.4.0 acima + kvfree const + sched/types
  + expr syntax error (ruído conhecido) — registrados em issue.

## Deliverables

- boot-a01q-v13-clean-ksu-modern.img — 67.108.864 B,
  SHA-256 f453dc6163cf2b74b6248ff359ba21aafc119e795d75fefa796b1704641d32fc
- a01q-kernel-v13-clean-ksu-modern-twrp.zip — ~15 MB,
  SHA-256 18c289e1e24c60130a6d925c19c152879131686b3929b84e640abb45b483fe4d
- BUILD_REPORT.md, config-v13-final, repack-v13.py,
  ksu-legacy-shims.patch, ksu-v340-shims.patch

## Manager (pareamento)

Driver 33129 é da linha legacy 3.2. Manager tem que ser da mesma linha
legacy/modern 3.x — **não** o manager v1.1.1/12851 da v12 (pareamento
inverso), e não assumir que manager main mais novo fala com driver legacy
sem confirmar na tela do app. Confirmar versão exata do APK antes de
instalar; se o manager disser driver incompatível, não forçar.

## Teste e riscos

Bateria >50%, backup stock no SD/pendrive, plano no papel.
Flashar pelo rcvr3 (TWRP) e ver se passa do logo. Checklist em ordem:
boot, touch, WiFi, manager reconhece driver 33129, root, USER_NS
(unshare --user), Flatpak. Primeiro passo que falhar é o que importa.
**Não patchar com Magisk.** Rollback: restaurar boot stock pelo TWRP.
Se v11-clean boota e esta cai no fastbt01, culpado é o KSU legacy.
Escada: v14 = +statx (só depois desta bootar).
