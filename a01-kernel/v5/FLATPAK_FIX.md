# Flatpak / bubblewrap no A01 — correção (kernel v5, 4.9.227)

> **Status do kernel: pronto.** WiFi funciona, KernelSU Next 1.1.1 mostra
> Working, e `unshare --user --map-root-user sh -c 'id'` no Termux dá
> `uid=0(root)`. O lado do kernel (USER_NS) está feito. O problema que
> sobrou é só no **bubblewrap** dentro do Alpine.
>
> **NÃO foi testado no celular.** Tudo aqui foi verificado só na VM do
> Muse. O passo "testa no aparelho" é teu, quando acordar.

## O que estava errado (corrigido depois de investigar)

O erro era:

```
bwrap: Can't bind mount /dev/null on null: mount_setattr() failed at "/newroot/dev/null": Function not implemented
```

- `mount_setattr()` só existe no kernel a partir do **5.12**. O kernel do
  A01 é **4.9**, então essa syscall não existe nele.
- O bubblewrap **0.13.0** (lançado 2026-09-22) passou a usar
  `mount_setattr()` para bind mounts, e quando é compilado com
  `-Dassume_kernel=5.12.0` ele **exige** essa syscall em tempo de
  execução — sem fallback. É essa versão que veio no teu Alpine atual
  (Flatpak 1.18.6, glib 2.90, dbus 1.16 — Alpine bem mais novo que a
  v3.22).
- O bubblewrap **0.12.0** (2026-08-26) é a **última versão sem
  `mount_setattr`**: ele usa o `mount()`/remount antigo, que funciona
  no kernel 4.9. Conferido no código-fonte: `grep mount_setattr` em
  0.8.0, 0.10.0 e 0.12.0 dá **zero** ocorrências; em `main` (0.13.x)
  já existe.
- **Não usa o 0.8.0!** O Flatpak 1.15.10 em diante **exige bubblewrap
  >= 0.10.0** (precisa do `--bind-fd`, correção de segurança
  CVE-2024-32462), e o Flatpak 1.18.x mantém esse mínimo. O 0.8.0
  está abaixo do mínimo e o Flatpak 1.18.6 não aceita. O **0.12.0**
  satisfaz o mínimo (>= 0.10.0) e não usa `mount_setattr`. É o alvo
  certo.

## O arquivo

`bubblewrap-0.12.0-r0.apk` — está na pasta `flatpak-fix/` junto com
este arquivo (o Muse manda o link de download).

- Versão: **bubblewrap 0.12.0-r0**, Alpine v3.22, `main/aarch64`
- Tamanho: **30.703 bytes**
- SHA-256: `b462e8a98f67ffb3fdc714d3c8ee0663cced8bf45c92b574a945effa854cdbbb`
- Arquitetura: **ELF64 AArch64** (conferido com `readelf`)
- Dependências: só `libc.musl-aarch64.so.1` e `libcap.so.2`
  (as duas já existem no Alpine)
- `strings` no binário: aparece `bubblewrap 0.12.0` e **nenhuma**
  ocorrência de `mount_setattr`

## Passo 0 — confirma a versão que está instalada

Dentro do Alpine (`proot-distro login alpine`):

```
cat /etc/alpine-release
bwrap --version
apk info bubblewrap
```

Se o `bwrap --version` mostrar **0.13.x**, é ele o problema. Se já
mostrar 0.12.0, o erro é outro e não precisa trocar nada.

## Passo 1 — instala o bubblewrap 0.12.0

Dentro do Alpine, baixa o apk e instala por cima (o `--allow-untrusted`
é porque o apk veio fora do repositório):

```
wget https://dl-cdn.alpinelinux.org/alpine/v3.22/main/aarch64/bubblewrap-0.12.0-r0.apk
apk add --allow-untrusted bubblewrap-0.12.0-r0.apk
bwrap --version
```

Tem que sair `bubblewrap 0.12.0`.

Alternativa, sem baixar o arquivo: adiciona o repositório da v3.22
e pede a versão exata:

```
echo "https://dl-cdn.alpinelinux.org/alpine/v3.22/main" >> /etc/apk/repositories
apk update
apk add bubblewrap=0.12.0-r0
bwrap --version
```

**Não roda `apk upgrade` depois**, senão ele volta o bubblewrap
para o 0.13.x. Se for atualizar o resto, segura o bubblewrap.

## Passo 2 — testa o bwrap

```
bwrap --unshare-user --unshare-pid --dev /dev --proc /proc /bin/sh -c 'id'
```

Esperado: `uid=0(root) gid=0(root)` — sem erro de `mount_setattr`.

> **Atenção, honesto:** testar o `bwrap` **dentro do proot** pode
> falhar por outro motivo — `execvp sh: No such file or directory` —
> porque o proot e o bwrap brigam (o bwrap cria um namespace novo e
> o sistema de arquivos emulado do proot some). Isso já aconteceu
> aqui e **não** é falha do kernel. O teste que decide mesmo é o
> passo 3, rodar um app Flatpak.

## Passo 3 — testa o Flatpak de verdade

```
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
flatpak install --user -y flathub org.gnome.Calculator
flatpak run org.gnome.Calculator
```

O `flatpak run` é o que usa o bwrap de verdade. Se abrir (ou pelo
menos não der mais o erro de `mount_setattr`), o sandbox funcionou.

> **Atenção 2:** app gráfico no Android não tem display (não tem
> X/Wayland rodando no Alpine), então um app de janela pode falhar
> por falta de tela, e não pelo sandbox. Um teste melhor, sem GUI,
> é rodar um shell dentro do runtime:
>
> ```
> flatpak install --user -y flathub org.freedesktop.Platform//24.08
> flatpak run --command=sh org.freedesktop.Platform//24.08
> ```
>
> (o runtime é grande, ~200 MB, baixa com WiFi). Se abrir o shell,
> o sandbox do Flatpak está funcionando.

## Sobre o `flatpak run --no-sandbox`

**Não existe** essa opção no `flatpak run` (o `--no-sandbox` que
aparece por aí é do Chromium/Electron, não do Flatpak). Não tem
como desligar o sandbox do Flatpak — por isso a correção é trocar
o bubblewrap, não desligar nada.

## O que NÃO foi resolvido

- **O `chroot` real no aparelho continua sem explicação.** Entrar
  com `chroot` no rootfs do Alpine (`containers/alpine/rootfs`)
  falha para todo binário (`/bin/sh`, `/bin/busybox`, `/bin/ls`:
  `No such file or directory`), mesmo com `/bin/sh -> /bin/busybox`
  existindo, `/lib/ld-musl-aarch64.so.1` existindo (723.480 bytes)
  e o `strings` do busybox mostrando o interpretador certo
  (`/lib/ld-musl-aarch64.so.1`). Não sei a causa. O proot funciona,
  o chroot não. Se um dia o chroot funcionar, o Flatpak rodaria
  fora do proot, que é o ambiente ideal — mas não é obrigatório
  para o teste do passo 3.
- **Reboot ao abrir Termux/LiveBoot no v5:** aconteceu 2 vezes
  (abrir o Termux e abrir o LiveBoot), depois parou. Não foi
  investigado até o fim. Se voltar, anota o que estava aberto e
  avisa.

## Resumo do que foi verificado na VM (e o que não foi)

Verificado na VM:
- `bubblewrap-0.12.0-r0.apk` baixado do Alpine v3.22 oficial,
  aarch64, SHA-256 acima, `strings` sem `mount_setattr`,
  versão `bubblewrap 0.12.0` no binário.
- Código-fonte do bubblewrap: 0.8.0, 0.10.0 e 0.12.0 sem
  `mount_setattr`; 0.13.0 (NEWS.md, 2026-09-22) introduz o uso
  de `mount_setattr()` e exige kernel 5.12+ quando compilado
  com `-Dassume_kernel=5.12.0`.
- Flatpak: mínimo bubblewrap **0.10.0** desde o 1.15.10
  (Flatpak 1.18.4 também lista `bubblewrap >= 0.10.0`).

NÃO testado (só no aparelho, quando acordar):
- Instalar o apk 0.12.0 no Alpine do A01.
- `bwrap --version` = 0.12.0 no aparelho.
- `flatpak run` de um app no aparelho.
