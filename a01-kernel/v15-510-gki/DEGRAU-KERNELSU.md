# Degrau KernelSU — kernel 5.10 monolítico do A01 (a01q/SDM439)

Pesquisa somente leitura, 2026-12-15. Nada clonado, nada compilado,
árvore ACK não editada. Este degrau só começa **depois** do kernel
5.10 bootar e chegar no Android sem root (degrau 6 do PLANO-510.md).
Primeiro root puro; SUSFS depois, nunca junto.

## Veredito: qual branch/tag

**Branch principal (`next`), tag pinada `v3.4.2`, built-in
(`CONFIG_KSU=y`). NÃO a branch `legacy`.**

O raciocínio que importa: o aparelho é non-GKI, mas a **árvore** é
ACK android13-5.10, ou seja, código GKI 2.0. A divisão do
KernelSU-Next é por versão de kernel, não por aparelho:

- Branch principal (`next`): GKI 5.10+ (built-in ou LKM). O suporte
  a 4.x foi removido dela na linha v3.0.1.
- Branch `legacy`: non-GKI 4.4–5.4, backport pra kernels velhos.
  É a que o A01 usa hoje no 4.9 (v3.2.0-legacy, driver 33129) e a
  que o guia "non GKI Integration" manda passar pro setup.sh —
  esse guia é genérico pra kernel velho, **não** é a receita pra
  uma árvore 5.10. Copiar o `bash -s legacy` dele aqui seria o
  erro fácil.
- LKM pré-compilado continua fora: exige KMI preservada, que o
  monolítico não tem (PLANO-510.md). Built-in é o único caminho.

Manager: APK da mesma release v3.4.2 (troca obrigatória na prática,
como já está no plano). Rollback 5.10→4.9 exige reinstalar o
manager v3.2.0, par do driver legacy 33129 — não aceitar upgrade
de manager no kernel 4.9. Guardar os dois APKs offline antes de
flashar qualquer coisa.

## Hooks: kprobes primeiro, manual só como plano B

Em 5.10 ACK o caminho normal do KernelSU-Next principal é hook
dinâmico (kprobes/kretprobes + tracepoint de syscall), sem patch
manual na árvore. Isso casa com o monolítico: zero diff em fs/,
reversível desligando config.

Config necessária (guia non-GKI do projeto + requisitos usuais):

```
CONFIG_KSU=y
CONFIG_KPROBES=y
CONFIG_KPROBE_EVENTS=y
CONFIG_MODULES=y        # KPROBES depende de MODULES (arch/Kconfig:78)
CONFIG_EXT4_FS=y
CONFIG_OVERLAY_FS=y
```

Ressalva honesta: `CONFIG_KSU_KPROBE_HOOKS=y` aparece no guia
non-GKI (contexto legacy). Se esse símbolo existe com esse nome
no Kconfig da tag v3.4.2 da branch principal, **não foi verificado**
— conferir no `kernel/Kconfig` do clone na hora da integração,
antes de escrever fragmento. Símbolo inexistente em fragmento só
gera aviso do merge_config e some em silêncio, então a conferência
é no `.config` final, não no fragmento.

Plano B (só se kprobe quebrar/bootloopar): hooks manuais nos cinco
pontos clássicos. As assinaturas do guia são da linha legacy;
**não misturar** patch legacy com driver da branch principal sem
conferir os headers da tag pinada. Diagnóstico de kprobe quebrado
segundo o guia: comentar `ksu_sucompat_init()`/`ksu_ksud_init()`
em `kernel/ksu.c` — se bootar, o problema é kprobe, não o resto.

## O que já existe na árvore local (grep, 2026-12-15)

Árvore: `common-android13-5.10/` (5.10.276, android13-5.10-lts).

- **`path_umount` nativo**: `fs/namespace.c:1748`, protótipo em
  `fs/internal.h:100`. Kernel ≥5.9 já traz; nenhum backport
  necessário (no 4.9 ele precisava ser portado). Confirmado.
- `gki_defconfig` já traz: `CONFIG_KPROBES=y` (:98),
  `CONFIG_MODULES=y` (:103), `CONFIG_EXT4_FS=y` (:580),
  `CONFIG_OVERLAY_FS=y` (:597), `CONFIG_KALLSYMS_ALL=y` (:37),
  `CONFIG_TMPFS=y` (:602), `CONFIG_SECURITY_SELINUX=y` (:667).
  Faltam explícitos no defconfig: `KPROBE_EVENTS` (bool, depende
  de KPROBES — ligar no fragmento) e `KRETPROBES` (def_bool y se
  KPROBES+HAVE_KRETPROBES, arch/Kconfig:208 — deve vir sozinho,
  conferir no .config final).
- arm64 seleciona `HAVE_KPROBES` (arch/arm64/Kconfig:195) e
  `HAVE_SYSCALL_TRACEPOINTS` (:194) — pré-requisitos de hook
  dinâmico presentes.
- Pontos de hook manual (plano B), todos presentes com os nomes
  esperados: `do_execve`/`compat_do_execve`/`do_execveat_common`
  (fs/exec.c:2036/2057/1896), `do_faccessat` + `SYSCALL_DEFINE3
  (faccessat)` (fs/open.c:398/470), `vfs_read` (fs/read_write.c:480)
  e `SYSCALL_DEFINE3(read)` (:646), `vfs_statx`/`vfs_fstatat`/
  `SYSCALL_DEFINE4(newfstatat)` (fs/stat.c:174/215/380),
  `SYSCALL_DEFINE4(reboot)` (kernel/reboot.c:313),
  `input_handle_event` (drivers/input/input.c:378, safe mode),
  `devpts_get_priv` (fs/devpts/inode.c:605), `slow_avc_audit`
  (security/selinux/avc.c:771).
- Nenhum resíduo de KSU na árvore (grep `ksu` em drivers/Kconfig
  e fs/Kconfig: vazio). Árvore limpa pra integração.

Nota de bring-up: relato em kernel Samsung 5.10 com KernelSU-Next
v3.4.2 built-in menciona patch em `kernel/seccomp.c` pro manager
detectar o driver sob o filtro seccomp de app do Android 15.
Não aplicar preventivamente; se o manager disser "não instalado"
com kernel bootando, esse é o primeiro suspeito a investigar.

## Procedimento ordenado (quando o 5.10 bootar)

Pré-condições: kernel 5.10 bootando até Android sem KSU, backup
TWRP novo fora do SD formatado, bateria >50%, APKs dos managers
v3.4.2 e v3.2.0 guardados offline, imagem 5.10-sem-KSU guardada
como rollback imediato do degrau.

1. Na raiz da árvore ACK, rodar o setup pinando a tag (o script
   clona o repo, faz checkout do argumento, cria symlink
   `drivers/kernelsu` → `KernelSU-Next/kernel` e adiciona as
   linhas em `drivers/Makefile`/`drivers/Kconfig`; sem argumento
   ele pegaria a última tag, o que não queremos — reprodutibilidade
   manda pinar):
   `curl -LSs "https://raw.githubusercontent.com/KernelSU-Next/KernelSU-Next/next/kernel/setup.sh" | bash -s v3.4.2`
   Preferível: baixar o script, ler, depois executar — ele faz
   `git stash`/`git pull` dentro do clone e edita Makefile/Kconfig
   via sed. Conferir o diff depois (`git diff drivers/`).
2. Ler `KernelSU-Next/kernel/Kconfig` da tag e confirmar os
   símbolos reais (KSU, hook type, depends) antes de escrever
   config. Registrar o commit exato do checkout.
3. Fragmento novo `a01q-510-ksu.fragment` somado ao fragmento do
   degrau vigente: `CONFIG_KSU=y`, `CONFIG_KPROBES=y`,
   `CONFIG_KPROBE_EVENTS=y` (+ símbolo de hook que o passo 2
   confirmar). Nada de SUSFS, nada de manual hook nesta rodada.
4. Gerar `.config` e **verificar no .config final** que KSU,
   KPROBES, KPROBE_EVENTS e KRETPROBES ficaram `=y` (símbolo que
   cai por dependência some sem erro). Se KSU cair, ler o depends
   do passo 2 em vez de forçar.
5. Compilar, empacotar com o repack de sempre (header v2, AVB
   recalculado), guardar imagem + config + commit do KSU juntos.
6. Flash só com ordem explícita da Lizi. Instalar manager v3.4.2
   junto (não antes: manager novo no kernel 4.9 quebra o par).
7. Prova em ordem: boot completo → manager reconhece o driver →
   `su` num app autorizado → módulo simples → reboot normal →
   uso sustentado. Um boot não é known-good, como nos v13/v14.
8. Rollback do degrau: imagem 5.10-sem-KSU (manager v3.4.2 pode
   ficar, só mostra não instalado) ou, voltando pro 4.9,
   reinstalar manager v3.2.0 antes de cobrar root dele.
9. Só depois de root puro provado: avaliar SUSFS como degrau
   separado, com patches próprios pra 5.10.

## Fontes

- Guia non-GKI do KernelSU-Next (setup.sh, configs kprobe, hooks
  manuais legacy, diagnóstico de kprobe):
  https://wiki.x01.dpdns.org/index.php?title=KernelSU-Next/non_GKI_Integration&diff=282&oldid=191
- setup.sh da branch `next` lido direto (argumento = tag/commit,
  symlink drivers/kernelsu, sed em Makefile/Kconfig, --cleanup):
  https://raw.githubusercontent.com/KernelSU-Next/KernelSU-Next/next/kernel/setup.sh
- Divisão de branches (legacy 4.4–5.4 / principal GKI 5.10+,
  v3.4.2): https://github.com/fynks/awesome-kernelsu
- Guia oficial KernelSU non-GKI (arquivo, path_umount só <5.9):
  https://kernelsu.org/guide/how-to-integrate-for-non-gki.html
- Árvore local `common-android13-5.10/` — greps citados acima.
