# Projetos

Snapshot das sources dos projetos da Lizi, salvo em 2026-12-12. As sources tambem continuam na VM do Muse.

## Projetos

- `dynamic-island-11/` - Tweak rootless (Dopamine 3.0, iPhone 11, iOS 18.5) que desenha uma Dynamic Island, com app standalone de configuracoes. Versoes 1.0.0 a 1.2.0, plano da 1.2.1 incluido.
- `ios26-spoofer/` - Tweak rootless que faz o app Muse enxergar iOS 26.0 para passar do gate de login no iOS 18.5.
- `a01-kernel/` - Trabalho nos kernels custom do Galaxy A01 (SM-A015M, a01q): relatorios de build, configs finais, patches (backport de statx na v6, STATX_MNT_ID/UNIQUE na v7), scripts de repack e guias (Flatpak, rebuild do Termux). v7 e a versao conhecida boa: WiFi, USER_NS, KernelSU-Next 1.1.1/driver 12851, Flatpak instalando. v8 foi cancelada antes de terminar.
- `odin4-arm64/` - Scripts e relatorio do build ARM64 estatico (aarch64-musl) do odin4 open source (Llucs/odin4), pra flashear Samsung pelo A01 via OTG.

## O que ficou de fora, e por que

- Binarios: pacotes .deb, imagens boot .img, zips de TWRP, binario odin4 e artefatos de build (.theos, objetos). Source apenas, binario se regenera com os scripts de build.
- Arvores upstream enormes: source completo do kernel (a01-kernel*/kernel-src), clone do odin4, dependencias e toolchains. Ficou so o trabalho nosso: patches, configs, scripts e relatorios.
- Arquivos pessoais do aparelho, como o status do dpkg corrigido.

## Datas

- dynamic-island-11: 2026-12-09 a 2026-12-10
- a01-kernel v1 a v7: 2026-12-10 a 2026-12-11
- ios26-spoofer: 2026-12-11
- odin4-arm64: 2026-12-12
- Snapshot enviado ao GitHub: 2026-12-12
