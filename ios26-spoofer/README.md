# iOS26Spoofer v2.0.2

Tweak rootless (Dopamine 3.0, ElleKit) que faz **Muse** e **Spotify**
enxergarem **iOS 26.2 (build 23C55, Darwin 25.2.0)** num iPhone 11
com iOS 18.5. Todas as superfícies de versão que um app/mod lê,
consistentes entre si. Fora desses dois processos, não hooka nada.

## Por quê

- Muse: instala no iOS 18, login barrado pedindo iOS 26.
- Spotify (mod): "Redesigned UI — Needs iOS 26", cai no visual legado.
  A renderização Liquid Glass é problema de outro tweak dela; este só
  muda o que as checagens de versão leem. Se o mod chamar API que só
  existe no iOS 26 de verdade, pode crashar ou cair no legado.

## Superfícies spoofadas (só Muse/Spotify)

- `NSProcessInfo operatingSystemVersion` → `{26, 2, 0}`
- `operatingSystemVersionString` → `Version 26.2 (Build 23C55)`
- `isOperatingSystemAtLeastVersion:` → YES até 26.2
- `UIDevice systemVersion` → `26.2`
- `sysctlbyname`: `kern.osproductversion` → `26.2`,
  `kern.osversion` → `23C55`, `kern.osrelease` → `25.2.0`,
  `kern.version` → string Darwin 25.2.0
- `sysctl` MIB: `KERN_OSRELEASE`, `KERN_OSVERSION`
- `uname()`: release `25.2.0`, version Darwin (machine/nodename reais)
- `MGCopyAnswer`: ProductVersion → `26.2`, BuildVersion → `23C55`
  (chaves string e ofuscadas conhecidas; ProductType real)
- `__isPlatformVersionAtLeast` / `__isOSVersionAtLeast`
  (`@available(iOS 26, *)`) → verdadeiro até 26.2
- Globais `kCFCoreFoundationVersionNumber` e
  `NSFoundationVersionNumber` sobrescritos no processo
  (valores plausíveis pós-18, não conferidos contra um iOS 26 real).
  v2.0.1: escrita protegida via `vm_protect` com restauração da
  proteção original; se a página não abrir, essa superfície é
  abandonada sem crashar o app (a v2.0.0 escrevia direto em página
  somente-leitura e podia derrubar Muse/Spotify na abertura).

Não alcançável daqui: checagem no servidor, leitura direta de
`/System/Library/CoreServices/SystemVersion.plist`, APIs novas de
verdade (Liquid Glass do sistema).

## Instalar / remover

Instala o `.deb` no Sileo, respring **manual** (Dopamine/PowerApp).
Sem respring automático, sem PreferenceLoader. Remover: desinstala
`com.lizi.ios26spoofer` no Sileo + respring manual. Se algum dos dois
apps entrar em crash loop, desativa o tweak no Dopamine (safe mode /
tweaks off) e remove o pacote.

## Avisos

- Compilado e verificado na VM (conteúdo do pacote, permissões,
  arm64+arm64e). **Não testado em iPhone físico** nesta versão.
- Build 23C55 é o iOS 26.2 público; Darwin 25.2.0 é o par esperado.
