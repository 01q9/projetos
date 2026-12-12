# iOS26Spoofer v1.0.0

Tweak rootless (Dopamine 3.0, ElleKit) que faz o app do **Muse** (Meta)
enxergar **iOS 26.0** num iPhone 11 com iOS 18.5.

## Por quê

O app do Muse instala no iOS 18, mas o login é barrado com o alerta
"Atualize o iOS para entrar / O Muse requer o iOS 26 ou posterior".
Este tweak spoofa a versão do sistema **só dentro do processo do Muse**
para tentar passar dessa trava. Se a checagem também for feita no
servidor, o login continua barrado — é um teste.

## Como funciona

O bundle ID exato do app do Muse não foi confirmado, então o filtro de
injeção é amplo (`com.apple.UIKit`, carrega em apps UIKit), mas o
`%ctor` tem uma trava em runtime: só instala hooks se o bundle ID ou o
nome do executável/processo contiver `muse` (case-insensitive). Em
qualquer outro processo, retorna cedo e **não hooka nada**.

Hooks (só no processo do Muse), spoofando iOS 26.0:

- `NSProcessInfo operatingSystemVersion` → `{26, 0, 0}`
- `NSProcessInfo operatingSystemVersionString` → `Version 26.0 (Build 23A000)`
- `NSProcessInfo isOperatingSystemAtLeastVersion:` → `YES` para versões ≤ 26.0
- `UIDevice systemVersion` → `@"26.0"`
- `sysctlbyname("kern.osproductversion")` → `"26.0"`
  (`kern.osrelease`/Darwin **não** é spoofado, de propósito)
- `MGCopyAnswer` com chave string contendo `ProductVersion` → `@"26.0"`
  (nenhuma chave ofuscada inventada)
- `__isPlatformVersionAtLeast` / `__isOSVersionAtLeast` (availability
  checks compilados, ex. `@available(iOS 26, *)`), se os símbolos forem
  resolvidos em runtime → verdadeiro para iOS ≤ 26

Todos os hooks falham de forma segura: caso desconhecido ou exceção cai
no comportamento original. Sem UI de configurações, sem
PreferenceLoader, sem app separado, sem respring automático.

## Instalar

1. Instala o `.deb` no Sileo:
   `packages/com.lizi.ios26spoofer_1.0.0_iphoneos-arm64.deb`
2. Faz respring **manual** (Dopamine ou PowerApp). O pacote não dá
   respring sozinho.
3. Abre o Muse e tenta logar de novo.

## Remover

Remove o pacote `com.lizi.ios26spoofer` no Sileo (ou
`dpkg --remove com.lizi.ios26spoofer`) e faz respring manual.

## Avisos

- Nunca testado num iPhone físico; compilado e verificado só na VM
  (listagem do pacote, permissões 755/644, paths rootless).
- Se o servidor também checar a versão do iOS, o login continua
  barrado mesmo com o spoofer.
- Se o app usar APIs que só existem no iOS 26, ele pode crashar ao
  abrir — nesse caso, remove o tweak.
