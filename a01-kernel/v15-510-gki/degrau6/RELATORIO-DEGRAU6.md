# Degrau 6 — KernelSU-Next v3.4.2 built-in (2026-12-16/17)

Último degrau da ordem "só pare no ultimo degrau".
**Nada flashado, aparelho intocado, root não provado** —
kernel 5.10 ainda nem bootou. Manager par é o **v3.4.2**;
rollback pro 4.9 exige reinstalar manager **v3.2.0**
(não aceitar upgrade de manager no kernel 4.9).

## Integração

- Clone pinado: KernelSU-Next tag `v3.4.2`, commit
  `4c706b5938665866ebe16944a481a7b91e3396af`,
  rev-list 3355 → KSU_VERSION 33355.
- `kernel/` copiado pra `drivers/kernelsu/` (129 arquivos
  no patch), `include/uapi` dereferenciado do symlink
  pra raiz do repo, Kbuild com fallback de versão pinado
  (33355/v3.4.2, sem fetch de rede no build),
  `drivers/Makefile`+`drivers/Kconfig` ligados.
- Config Parte 9: `CONFIG_KSU=y` (built-in, não LKM —
  monolítico não tem KMI), KPROBES/KPROBE_EVENTS/
  KRETPROBES/EXT4/OVERLAY =y conferidos no .config final.
  SUSFS fora, como planejado.

## Build

1ª tentativa EXIT=2: `fatal error: 'uapi/app_profile.h'
file not found` — symlink `include/uapi -> ../../uapi`
quebrava na cópia; dereferenciado. Registrado issue #9.
2ª tentativa **EXIT=0, 0 warnings** (só avisos de versão
fallback do Kbuild, esperados com pin). 262 símbolos
`ksu_*` no System.map.

| artefato | tamanho | sha256 |
|---|---|---|
| Image-5.10.276-a01q-degrau6 | 31.074.816 B | `223b0c466267c212e867a3ab46c5cc2efc5596f93722be1e5c35b1ed1708c3ed` |
| samsung-a01q-degrau6.dtb | 24.959 B | `6f19bab27c8bf114584ff548463d6f8591ffe479786b102fd59b00551fad850a` |
| boot-a01q-v15-510-gki-degrau6.img | 67.108.864 B | `5bd7f63c2076e23f06c1a2e59889998b483dc3ce1da59e04722dc0ded5a309f2` |
| a01q-510-degrau6.fragment | — | `a7c0f7f89cf45dcfca92ff3751e8c9fbe1b99b2a8d0d105826e0608f9c413430` |
| 0006-degrau6-kernelsu-next-v3.4.2.patch | 33.269 linhas, 1,2 MB | `14da09956bf41fecb84b43032d6fc9edc232c420155a1962bcc02dbe99a2c7f0` |
| idem .patch.gz (sobe pro GitHub) | 307 KB | `7c2e8a218e01416788865885a06c37dfa45c740204ebd75bcc846c91f42effcd` |

## Verificado / não verificado

Verificado: compila EXIT=0, KSU=y no .config final,
boot.img header v2 self-verify, pin registrado.
Não verificado: boot, manager reconhecendo driver,
su, módulo, reboot, uso sustentado — tudo depende de
backup TWRP novo fora do SD formatado, bateria >50%,
carregador, identidade no 4.9 e ordem explícita de
flash da Lizi. Fim da escada de build (degraus 4, 3.5,
5, 6 fechados nesta sessão).
