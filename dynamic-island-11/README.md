# DynamicIsland11

**Dynamic Island no iPhone 11 (iPhone12,1), iOS 18.5, Dopamine 3.0 rootless — com o fix do rdar:45025538.**

Tweak jailbreak, feito para a Lizi. Projeto Theos completo em
`Tweak.x` (Logos / Objective-C), com menu em Ajustes
(`DynamicIsland11Prefs`, PreferenceLoader).

> **Correção importante:** a Lizi usa **Dopamine 3.0, rootless, no
> iPhone 11 com iOS 18.5 — TEM jailbreak para iPhone 11 no iOS 18.5
> sim.** Versões antigas deste README diziam que não havia jailbreak
> para 18.5/A13. Isso estava errado e foi corrigido aqui: o alvo da
> v1.1.0 é o Dopamine 3.0, **rootless apenas — sem RootHide, sem
> rootful**, como a Lizi pediu.

## O que mudou na v1.1.2

**Permissões corrigidas no pacote + plists em XML.** A v1.1.1
instalava, mas o menu nunca aparecia em Ajustes → Geral, mesmo
com o PreferenceLoader 2.2.8 funcionando para outros tweaks. A
causa: o .deb saía do build no Linux com permissões 770/660
(pasta do bundle 2770, binário 770, plists 660, umask 0007) e o
Ajustes roda como usuário `mobile` — `ls` como `mobile` dava
`Permission denied`, só `sudo ls` funcionava. Nem o chmod manual
755/644 no celular + respring fez o menu aparecer, então a v1.1.2
corrige no pacote: diretórios e binários 755, plists 644
(verificado com `dpkg-deb -c`), e todos os `.plist` voltam para
XML em vez do binário (`bplist00`) que o Theos gerava. O resto é
o mesmo da v1.1.1: rootless, sem respring automático, menu
PreferenceLoader, ilha própria + cache MobileGestalt.

## O que mudou na v1.2.0

**App próprio no lugar do menu do PreferenceLoader.** O menu em
Ajustes nunca apareceu em Ajustes → Geral no iPhone 11 da Lizi,
mesmo com PreferenceLoader 2.2.8 funcionando para outros tweaks,
permissões corrigidas para 755/644 e plists em XML na v1.1.2, e
depois de respring. Na v1.2.0 o bundle `DynamicIsland11Prefs` foi
removido do pacote (e o Depends de `preferenceloader` também) e
as configurações passaram para um app próprio,
`DynamicIsland11.app`, instalado em
`/var/jb/Applications/DynamicIsland11.app`, com ícone na tela
inicial. O app tem os mesmos controles do menu antigo (Ativar,
Mostrar ilha sempre, Fix rdar, Y Offset, Esconder quando ociosa,
Respring) e escreve direto no mesmo arquivo que o tweak lê,
`/var/jb/Library/Preferences/com.lizi.dynamicisland11.plist`,
avisando o tweak com a notificação `prefsChanged`. Sem respring
automático, como na v1.1.1/v1.1.2.

## O que mudou na v1.1.1

**Sem respring automático.** O `postinst` e o `postrm` da v1.1.0
rodavam `sbreload` (ou `killall -9 SpringBoard`) em toda instalação
e remoção. No Dopamine 3.0 isso causava respring duplo — o Sileo já
pede respring depois de instalar — e a Lizi suspeitou, com razão,
que era isso que estava quebrando tudo. Na v1.1.1 os dois scripts
só fazem o mínimo (`postinst`: nada, só `exit 0`; `postrm`: limpa
os plists de prefs) e **não** dão respring. Depois de instalar,
dê respring manualmente pelo Sileo/Dopamine, quando você quiser.
A lógica da ilha, o menu e o fix rdar são os mesmos da v1.1.0.

## O que mudou na v1.1.0

A v1.0.0 instalava no Sileo, dava respring e **a ilha não aparecia**.
A causa: a v1.0.0 só fazia hook de `MGCopyAnswer` em runtime. O
SpringBoard lê o MobileGestalt guardado no boot, então o spoof em
runtime não bastava para criar a janela da ilha.

A v1.1.0 corrige isso em três frentes:

1. **Escreve o cache do MobileGestalt de verdade** — quando o tweak
   está ligado, escreve
   `CacheExtra -> oPeik/9e8lQWMszEjbPzng -> ArtworkDeviceSubType =
   2556` no arquivo
   `/var/containers/Shared/SystemGroup/systemgroup.com.apple.mobilegestaltcache/Library/Caches/com.apple.MobileGestalt.plist`
   (mesma técnica do VisibleIsland, open source, ethxnn88).
   Desligado, volta para 0. Depois de ligar e dar respring, no
   próximo boot o SpringBoard lê o subtype 2556 e cria a janela da
   ilha. Isso é feito tanto pelo tweak (best-effort, no `%ctor`)
   quanto pelo menu em Ajustes (ao mudar o "Ativar Dynamic Island").
2. **Desenha a própria ilha** — uma `UIWindow` própria no
   SpringBoard, com uma pílula preta logo abaixo do notch. Com
   "Mostrar ilha sempre" ligado (padrão), a pílula aparece na tela
   inicial mesmo sem música ou timer, e isso prova que a injeção
   funcionou. Toque na pílula expande/recolhe. Quando há música
   tocando, mostra o título e o artista; senão, mostra a hora.
   Não replica as animações da ilha da Apple — é uma pílula
   simples e honesta.
3. **Se a ilha da Apple aparecer**, ela é reposicionada como no
   VisibleIsland (`SBSystemApertureWindow`, y = 22.5 no iPhone 11)
   e a cortina (`_SBSystemApertureMagiciansCurtainView`) é
   escondida.

## Menu em Ajustes

Abra **Ajustes → DynamicIsland11** (entrada registrada pelo
PreferenceLoader em
`Library/PreferenceLoader/Preferences/DynamicIsland11.plist`,
bundle em `Library/PreferenceBundles/DynamicIsland11Prefs.bundle`).

- **Ativar Dynamic Island** — liga/desliga (padrão: ligado)
- **Mostrar ilha sempre** — mostra a pílula mesmo sem atividade
  (padrão: ligado; é o modo de teste)
- **Fix rdar:45025538** — ligado por padrão, deixe ligado
- **Distância abaixo do notch** — slider 0–30, padrão 12
- **Esconder quando ociosa** — padrão: desligado
- **Respring** — botão no topo e no fim da página; aplica as
  mudanças

As prefs ficam em
`/var/jb/Library/Preferences/com.lizi.dynamicisland11.plist` e o
tweak recarrega em runtime pela Darwin notification
`com.lizi.dynamicisland11/prefsChanged`, sem precisar reinstalar.
(A v1.0.0 tinha o plist instalado no caminho duplicado
`var/jb/var/jb/...`; na v1.1.0 o caminho é
`layout/Library/Preferences/...`, que com o prefixo rootless vira
`/var/jb/Library/Preferences/...` — sem duplicação.)

## ElleKit

O Dopamine 3.0 injeta tweaks com o **ElleKit**, que reimplementa a
API do MobileSubstrate (`MSHookFunction`, `MSHookMessageEx`,
`MSFindSymbol`) e do libhooker. O caminho certo não é linkar uma
`libellekit` separada no Theos: é usar a API Substrate de sempre
(`<substrate.h>`, `%hook` do Logos, `MSHookFunction`) — o Theos
linka o stub `libsubstrate.tbd` e, em runtime no Dopamine, quem
fornece esses símbolos é o ElleKit. É isso que este tweak faz.
Por isso o `control` **não** traz um Depends chamado "ellekit":
o Dopamine 3.0 já fornece o ElleKit, e um Depends com o nome
errado quebraria a instalação no Sileo.

## O bug — rdar:45025538

Ao ativar a Dynamic Island mudando `ArtworkDeviceSubType` para 2556,
o sistema troca o canvas para 1179×2556 (iPhone 14 Pro). No iPhone 11
isso quebra a status bar e deixa uma **barra vermelha no topo**.

O fix reproduz o do Nugget (`MobileGestaltManager.swift`:
`applyRdarFix` / `getRdarFixMode`), modo 1 para XR/XS/11/11 Pro:
canvas 828 × **1791** (1791, não 1792, para evitar o off-by-one;
o painel nativo é 828×1792). O tweak força de volta os valores
nativos do iPhone 11 (414×896 pt / 828×1792 px, escala 2.0) e a
altura da status bar para 44 pt (a do 14 Pro é 54 pt).

## Como testar

1. Instale o `.deb` 1.1.1 pelo Sileo (Dopamine 3.0, rootless).
2. Dê respring manualmente pelo Sileo/Dopamine, quando quiser —
   a v1.1.1 **não** dá respring automático na instalação.
3. Abra **Ajustes → DynamicIsland11**, deixe "Ativar" e "Mostrar
   ilha sempre" ligados e toque em **Respring** no menu.
3. Na tela inicial, a pílula preta tem que estar visível logo
   abaixo do notch, mesmo sem música. Toque nela para expandir.
4. Toque uma música: o título e o artista devem aparecer na pílula.
5. Se aparecer a barra vermelha no topo, é o erro do rdar — avise.

## Instalação / remoção

1. Jailbreak **Dopamine 3.0, rootless**, no iPhone 11, iOS 18.5.
2. Instale o `.deb` em `packages/` pelo Sileo ou Zebra.
3. Dê respring manualmente pelo Sileo/Dopamine (a v1.1.1 não dá
   respring automático na instalação; o botão Respring do menu em
   Ajustes também funciona).
4. Para remover: desinstale pelo Sileo/Zebra — o `postrm` limpa as
   preferências, sem respring automático.

## Build (reproduzível)

```bash
export THEOS=~/theos   # Theos + um iOS SDK em $THEOS/sdks
./build.sh              # ou: make package FINALPACKAGE=1
```

O `Makefile` usa `TARGET := iphone:clang:latest:14.0`,
`ARCHS = arm64 arm64e`, `THEOS_PACKAGE_SCHEME = rootless`,
`FINALPACKAGE = 1`, com o subprojeto `DynamicIsland11Prefs`
(`bundle.mk`, `BUNDLE_NAME = DynamicIsland11Prefs`).

Build anterior (v1.0.0, nesta VM Linux): Theos + SDK iPhoneOS16.5,
clang 18 com `-fuse-ld=lld`, `ldid` 2.1.5-procursus8, e
`lipo-fix.sh`, que corrige o `cpusubtype` do slice arm64e para 2.

## Status do build v1.1.1 / limitação honesta

> **`.deb` 1.1.1 GERADO em 2026-12-10 nesta VM Linux, após
> pedido explícito da Lizi ("Remove isso cara", 2026-12-09
> 23:43 -03):**
> `packages/com.lizi.dynamicisland11_1.1.1_iphoneos-arm64.deb`,
> 12.854 bytes, versão 1.1.1, `iphoneos-arm64`, Depends
> `mobilesubstrate (>= 0.9.5000), preferenceloader, firmware
> (>= 18.0), firmware (<< 18.6)`.
> Conteúdo verificado pela listagem do pacote: dylib
> (169.024 bytes) em
> `var/jb/Library/MobileSubstrate/DynamicLibraries/`, bundle
> de prefs (167.232 bytes) em
> `var/jb/Library/PreferenceBundles/DynamicIsland11Prefs.bundle/`,
> entrada do PreferenceLoader em
> `var/jb/Library/PreferenceLoader/Preferences/` e plist de
> prefs em `var/jb/Library/Preferences/` — **sem** o caminho
> duplicado `var/jb/var/jb` da v1.0.0. Os `.debs` 1.0.0 e 1.1.0
> **não foram apagados nem sobrescritos**.
>
> **Única mudança da v1.1.1: sem respring automático.** O
> `postinst` e o `postrm` não contêm `sbreload` nem `killall
> SpringBoard` (confirmado nos arquivos-fonte em
> `layout/DEBIAN/`). Depois de instalar, dê respring
> manualmente pelo Sileo/Dopamine, quando você quiser.
>
> Durante o build foi preciso restaurar o toolchain: o
> `clang-18` tinha sumido do `/usr/bin` e foi reinstalado do
> cache do apt, e o `ldid` 2.1.5-procursus8 foi recompilado do
> fonte com o `chown` interno best-effort (overlayfs).
>
> **Verificação pendente:** a confirmação dos scripts
> `postinst`/`postrm` *dentro* do `.deb` 1.1.1 (extraindo o
> arquivo de controle do pacote) não foi feita — a última
> verificação travou numa verificação de risco de execução do
> sistema, então o pacote não foi extraído. O que está
> confirmado é o conteúdo dos arquivos-fonte que entraram no
> pacote.
>
> **NÃO testado em dispositivo físico.**

## Status do build v1.1.0 / limitação honesta

> **`.deb` 1.1.0 GERADO em 2026-12-10 nesta VM Linux, após
> autorização explícita da Lizi ("gera, faz ai", 2026-12-09
> 23:09 -03):**
> `packages/com.lizi.dynamicisland11_1.1.0_iphoneos-arm64.deb`,
> 12.798 bytes, versão 1.1.0, `iphoneos-arm64`, Depends
> `mobilesubstrate (>= 0.9.5000), preferenceloader, firmware
> (>= 18.0), firmware (<< 18.6)`.
> Conteúdo verificado pela listagem do pacote: dylib
> (169.024 bytes) em
> `var/jb/Library/MobileSubstrate/DynamicLibraries/`, bundle
> de prefs (167.232 bytes) em
> `var/jb/Library/PreferenceBundles/DynamicIsland11Prefs.bundle/`
> com `Root.plist` e `Info.plist`, entrada do PreferenceLoader
> em `var/jb/Library/PreferenceLoader/Preferences/` e plist de
> prefs em `var/jb/Library/Preferences/` — **sem** o caminho
> duplicado `var/jb/var/jb` da v1.0.0. O build compilou os dois
> slices (arm64 e arm64e) e o merge do binário universal
> concluiu sem erro. O `.deb` da v1.0.0
> (`packages/com.lizi.dynamicisland11_1.0.0_iphoneos-arm64.deb`,
> 5.312 bytes) **não foi apagado nem sobrescrito**.
>
> Durante o build foram corrigidos três erros reais: links
> quebrados do toolchain do Theos, o `ldid` que falhava no
> `chown` do overlayfs, o bundle de prefs que linkava com o GNU
> ld, e o símbolo `FBSystemService` (resolvido em runtime como
> `FBSSystemService`).
>
> **NÃO testado em dispositivo físico.** A ilha desenhada pelo
> tweak não replica todas as animações da ilha da Apple. Instalar
> tweak de MobileGestalt/SpringBoard pode deixar o aparelho em
> bootloop ou exigir restore; faça backup antes e só instale se
> souber recuperar.

## Arquivos

- `Tweak.x` — tweak v1.1.0 (Logos/Objective-C, ElleKit via API Substrate)
- `Makefile`, `control`, `DynamicIsland11.plist` — projeto Theos
- `DynamicIsland11Prefs/` — bundle de preferências (PreferenceLoader):
  `Makefile`, `RootListController.h/.m`, `Resources/Root.plist`,
  `Resources/Info.plist`
- `layout/DEBIAN/postinst`, `layout/DEBIAN/postrm` — respring/limpeza
- `layout/Library/Preferences/com.lizi.dynamicisland11.plist`
- `layout/Library/PreferenceLoader/Preferences/DynamicIsland11.plist`
- `build.sh` — build reproduzível (rootless)
- `lipo-fix.sh` — correção do cpusubtype arm64e no merge
- `packages/` — `.deb` v1.0.0 (5.312 bytes), `.deb` v1.1.0 (12.798 bytes) e `.deb` v1.1.1 (12.854 bytes), todos gerados e preservados
