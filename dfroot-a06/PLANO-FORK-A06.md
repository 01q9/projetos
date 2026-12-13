# DFRoot/DirtyFrag fork — Galaxy A06 SM-A065M

Data: 2026-12-13. Status: **pesquisa/plano, NÃO buildado, NÃO testado.**
Aparelho: SM-A065M, MT6768, kernel `6.6.82-android15-8-abA065MUBSECZG1-4k`
(KMI android15-6.6, 4K pages). Sintoma: log SUCCESS, depois reboot
(panic presumido), manager "Not installed", Auto Soft Reboot desligado.

## Bloqueio de build nesta rodada
O clone upstream (diabl0w/DFRoot, mitschud/DirtyFrag) falhou no check de
risco de execução da VM. Regra: não buildar/rodar/instalar esse conteúdo
sem autorização explícita da Lizi depois de avisada. Leitura de texto foi
feita. Logo: nenhum APK, nenhum upload de fork nesta rodada.

## Cadeia (upstream, lida)
1. CVE-2026-43284: ESP/AES-CBC descriptografa na page cache de arquivo
   aberto via splice() → escreve bloco alinhado de 16B em libc++.so.
2. splicehelper via crash_dump64 (domínio crash_dump) escreve dfroot.ko
   em arquivo vendor_file.
3. Hook em libc++ dispara no init (uid0/tid1), exec insmod como
   vendor_modprobe.
4. dfroot.ko init: SELinux permissive (selinux_state=false; se não pegar,
   patch avc_has_perm/avc_has_perm_noaudit → ret 0), patch DEFEX
   (task_defex_enforce, task_defex_user_exec → ret 0 via
   aarch64_insn_patch_text), call_usermodehelper → bootstrap → ksud do
   manager (Samsung: diabl0w KernelSU).
5. init retorna -ENODEV de propósito (descarrega; comentário upstream:
   evita callbacks mrdump em MTK). module_exit vazio p/ CFI.

## Onde o panic provavelmente mora (hipóteses ordenadas)
SUCCESS no log = patching da page cache funcionou; panic depois aponta
pro estágio do .ko/bootstrap, não pro exploit em si.
1. **Patch de texto DEFEX/AVC vs RKP/KDP**: aarch64_insn_patch_text em
   função protegida pode faultar/panicar em Samsung com RKP; MTK pode
   não ter RKP igual Exynos — verificar símbolos presentes no A06.
2. **selinux_state layout**: upstream trata como bool*; em 6.6 vendor
   pode ser struct — escrita errada corrompe memória.
3. **subprocess_info layout**: upstream escreve ->path direto; offset
   depende da config vendor android15-6.6.
4. **KMI/vermagic do .ko pré-buildado** android15-6.6 genérico vs vendor
   MTK: símbolos/CFI (CONFIG_CFI_CLANG) divergentes → crash no load.
5. **mrdump MTK**: já mitigado upstream (-ENODEV), mas callback pode
   disparar antes.
6. bootstrap/ksud: ksud do manager incompatível derruba userspace, mas
   reboot com logo = kernel, então menos provável como causa primária.

## Fork proposto (mudanças mínimas, uma por vez)
Base: mitschud/DirtyFrag (fork Samsung, .ko commitados por KMI) ou
diabl0w/DFRoot puro. Diagnóstico antes de "consertar":
- v0-diag: .ko que só faz pr_info em cada etapa e retorna -ENODEV sem
  patch nenhum → separa load/KMI de patch.
- v1: + selinux_state apenas. v2: + DEFEX patch. v3: + UMH/bootstrap.
  Cada degrau: panic sim/não no A06 aposentado (sem dados, laboratório).
- Log persistente: escrever etapa em /dev/kmsg e, se possível, pstore;
  foto do log do app antes do reboot.
- Guardas: checar presença/assinatura dos símbolos DEFEX antes de
  patch; se ausentes, pular (já faz) e logar.
- Nunca Start on Boot/Autorun durante diagnóstico.

## Build (quando autorizado)
- .ko android15-6.6 via DDK/podman upstream (make) ou workflow LKMs;
  APK via gradle assembleRelease com keystore próprio.
- Publicar source em 01q9/projetos `dfroot-a06/` (só diffs/relatórios,
  sem árvore upstream inteira), release só com APK testado em aparelho.
- Manager: diabl0w KernelSU última release Samsung.

## Não comprovado
Nenhum relato confirmado A06/A065M; compatibilidade segue hipótese.
Kernel 6.6.82 < 6.6.138 (fix upstream) = vulnerável em princípio;
backport Samsung pode fechar mesmo assim — mas SUCCESS sugere que o
primitive pegou; o gargalo é pós-exploit.
