# Degrau WiFi wcn36xx — kernel 5.10 pro A01 (SDM439, PRONTO/WCNSS)

Pesquisa somente leitura, 2026-12-15. Árvore inspecionada:
`common-android13-5.10/` (android13-5.10-lts, 5.10.276, commit
`3a8c2a131`). Nada compilado, nada flashado, aparelho não tocado.
Contexto: `PLANO-510.md` degrau 4; no 4.9 o WiFi exige
`PRONTO_WLAN` built-in (prima downstream), no 5.10 o caminho é o
`wcn36xx` mainline.

## Veredito curto

**O driver existe no ACK e é o caminho certo, mas o degrau não é
"ligar CONFIG_WCN36XX".** O que falta não é o driver de WiFi: é a
variante certa do remoteproc (**pronto-v3**, que só entrou no
mainline depois do 5.10 — a árvore local só tem riva/pronto-v1/v2)
e toda a cola do SDM439 que o nó WCNSS pendura (DTS, RPMCC/RPMPD,
pinctrl, regulators PM8953, SMP2P/SMSM, reserved-memory). Firmware
é reaproveitável do vendor atual: `wcnss.mdt`+segmentos e
`WCNSS_qcom_wlan_nv.bin`; `WCNSS_cfg.dat`/`WCNSS_qcom_cfg.ini` são
do prima e o wcn36xx **não lê nenhum dos dois**. E há prova de
hardware no próprio A01: relato experimental (cheip-os) com
wcn36xx fazendo scan/associação/DHCP/HTTPS num kernel mainline —
ou seja, o hardware responde; o trabalho é portar a cola pro 5.10.

## 1. O que existe na árvore local

`drivers/net/wireless/ath/wcn36xx/` existe completo:
`main.c dxe.c txrx.c smd.c pmc.c debug.c testmode.c` + headers,
`Kconfig`, `Makefile`. É o driver mainline clássico, sem patch
ACK/Android por cima (nenhum sinal de prima/qcacld aqui).

Kconfig (`drivers/net/wireless/ath/wcn36xx/Kconfig:2-6`):

```
config WCN36XX
	tristate "Qualcomm Atheros WCN3660/3680 support"
	depends on MAC80211 && HAS_DMA
	depends on QCOM_WCNSS_CTRL || QCOM_WCNSS_CTRL=n
	depends on RPMSG || RPMSG=n
```

- Sobe via `drivers/net/wireless/ath/Kconfig:64`
  (`source .../wcn36xx/Kconfig` dentro de `if WLAN_VENDOR_ATH`).
- No `gki_defconfig`: `CONFIG_CFG80211=y` e `CONFIG_MAC80211=y`
  já vêm ligados (linhas 289/293), `CONFIG_ARCH_QCOM=y` (52),
  `CONFIG_REMOTEPROC=y` (557), `CONFIG_MAILBOX=y` (554),
  `CONFIG_FW_LOADER_USER_HELPER=y` (305) — mas
  `# CONFIG_WLAN_VENDOR_ATH is not set` (358) e **nenhum** dos
  símbolos WCNSS/SMD/RPMSG-QCOM está ligado. Tudo isso é
  fragmento nosso, no degrau do WiFi (não no degrau 0).
- Peças irmãs também presentes na árvore:
  `drivers/remoteproc/qcom_wcnss.c` + `qcom_wcnss_iris.c`
  (PIL do WCNSS), `drivers/soc/qcom/wcnss_ctrl.c` (canal
  WCNSS_CTRL), `drivers/rpmsg/qcom_smd.c` (SMD),
  `drivers/soc/qcom/{smem,smem_state,smp2p,smsm}.c`,
  `drivers/bluetooth` com `BT_QCOMSMD` (HCI sobre SMD, opcional).
- Bindings em texto antigo:
  `Documentation/devicetree/bindings/remoteproc/qcom,wcnss-pil.txt`
  e `.../soc/qcom/qcom,wcnss.txt` (a conversão pra YAML e o
  pronto-v3 vieram depois, ver §5).

Exemplo de nó completo já na árvore pra copiar a *forma* (não os
endereços): `arch/arm64/boot/dts/qcom/msm8916.dtsi:1657-1717`
(pronto-v2 + iris wcn3620 + smd-edge + bt/wifi), com
reserved-memory `wcnss@89300000` de 6 MiB (linha 81) e SMP2P/SMSM
do WCNSS nas linhas 330-384.

## 2. Chips suportados: Pronto × iris

Duas coisas diferentes com nome parecido:

- **Pronto** é o núcleo WCNSS *dentro* do SoC (ARM9 + DXE/CCU).
  O wcn36xx detecta com `is_pronto` lendo o compatible
  `"qcom,pronto"` do nó apontado por `qcom,mmio`
  (`main.c:1340`) — por isso o nó do remoteproc carrega dois
  compatibles: `"qcom,pronto-vX-pil", "qcom,pronto"`.
- **Iris** é o RF externo (WCN3620/3660/3660B/3680). É ele que o
  Kconfig chama de "WCN3660/3680", mas o código aceita mais:

| iris | wcn36xx (`main.c:1363-1369`) | iris/PIL (`qcom_wcnss_iris.c`) | banda no driver |
|---|---|---|---|
| `qcom,wcn3620` | sim | sim | só 2,4 GHz (`main.c:1262`) |
| `qcom,wcn3660` | sim | sim | 2,4 + 5 GHz |
| `qcom,wcn3660b` | sim | **não** (só 3620/3660/3680) | 2,4 + 5 GHz, sem 11ac |
| `qcom,wcn3680` | sim | sim | 2,4 + 5 GHz + VHT/11ac (`main.c:1265`) |

Armadilha do 3660B: o `wcn36xx` reconhece o compatible, mas o
`qcom_wcnss_iris.c` desta árvore **não** — se o A01 fosse 3660B,
o iris nunca registraria e o `wcnss_start` morreria em
"no iris registered" (`qcom_wcnss.c:225`). O compatible
`qcom,wcn3660b` no iris só entrou no mainline em 2021-01,
depois do corte do 5.10; é um patch pequeno de backport se
precisar (usa os mesmos regulators do wcn3680_data).

**Qual iris é o do A01: não confirmado nesta pesquisa.** O A01 é
802.11 b/g/n só 2,4 GHz, o que aponta pra WCN3620 (o iris
2,4 GHz típico da família msm8916/8937), mas isso é inferência
de ficha técnica, não prova. Confirmar antes de escrever DTS:
no DTB stock / fonte downstream 4.9, procurar o nó do WCNSS
(`qcom,wcnss-wlan` / prima) e os regulators/clocks do RF, e
cruzar com as tabelas de tensão do `qcom_wcnss_iris.c`
(wcn3620/wcn3680: vddpa 3,3 V; wcn3660: vddpa 2,9–3,0 V e
vdddig 1,2 V; XO 19,2 MHz no 3620, 48 MHz nos 3660/3680).
Errar o iris = tensão errada no RF. Não chutar.

Modos anunciados pelo driver: station, AP, ad-hoc, mesh
(`main.c:1255-1258`), rate control em hardware
(`HAS_RATE_CONTROL`), ciphers WEP/TKIP/CCMP. Pra Android isso
significa interface `wlan0` mac80211/nl80211 de verdade — o
wpa_supplicant conversa direto; quem espera prima
(`/dev/wcnss_wlan`, fwpath, HAL vendor) é que precisa de ajuste
no degrau Android, não aqui.

## 3. Firmware: o que precisa, o que não precisa

| arquivo | quem pede | obrigatório? |
|---|---|---|
| `wcnss.mdt` + `wcnss.b00`, `b01`, … | remoteproc `qcom_wcnss.c:34` (`WCNSS_FIRMWARE_NAME`), segmentos via `mdt_loader.c:300` | **sim** — é o firmware do núcleo Pronto, autenticado via PAS (id 6) |
| `wlan/prima/WCNSS_qcom_wlan_nv.bin` | `wcnss_ctrl.c` (`NVBIN_FILE`) **e** `wcn36xx` (`wcn36xx.h:32`, `smd.c:517`) | **sim** — NV/calibração/regdom/MAC, baixado pro chip via SMD |
| `WCNSS_cfg.dat` | ninguém (grep zero na árvore) | não — config binária do prima downstream |
| `WCNSS_qcom_cfg.ini` | ninguém (grep zero na árvore) | não — overrides do prima (MAC placeholder, roam, SAR…) |

Detalhes que importam:

- O NV é pedido **duas vezes** por dois donos: o `wcnss_ctrl`
  baixa o NV pelo canal `WCNSS_CTRL` logo que o firmware sobe
  (cold boot), e o `wcn36xx_smd_load_nv()` baixa de novo pelo
  `WLAN_CTRL` ao iniciar a interface. É o comportamento
  mainline normal — os dois apontam pro mesmo caminho
  `wlan/prima/WCNSS_qcom_wlan_nv.bin`, então é um arquivo só
  pra prover. (`MODULE_FIRMWARE(WLAN_NV_FILE)` no fim do
  `main.c` declara isso.)
- MAC: se o nó wifi tiver `local-mac-address`, o driver usa
  (`main.c:1429-1436`); senão vale o que vier do NV. Não
  inventar MAC no DTS sem saber de onde o stock tira o dele
  (persist/NV) — MAC duplicado na rede da Lizi é bug chato de
  caçar depois.
- `cfg.dat`/`cfg.ini`: guardar cópia junto do backup do vendor
  (rollback pro 4.9/prima), mas não gastar tempo colocando no
  caminho do 5.10 — ninguém lê.

### De onde tirar (vendor atual do A01)

Não foi verificado no aparelho nesta pesquisa (somente
leitura, sem tocar no A01); os caminhos abaixo são os usuais
da família SDM439/prima e precisam de um `find` de confirmação
na ROM atual antes de qualquer cópia:

```
find /vendor /odm /persist /mnt/vendor/persist -iname 'wcnss*' 2>/dev/null
find /vendor /odm -path '*prima*' -o -iname 'WCNSS_*' 2>/dev/null
ls -l /vendor/firmware/wcnss.mdt /vendor/etc/firmware/wlan/prima/ 2>/dev/null
```

Candidatos típicos: `/vendor/firmware/wcnss.mdt` (+ `wcnss.bXX`
no mesmo diretório), NV em
`/vendor/etc/firmware/wlan/prima/WCNSS_qcom_wlan_nv.bin`
(frequentemente **symlink pra `/persist/...`**, porque NV tem
calibração e MAC daquele aparelho específico), `cfg.dat`/`ini`
ao lado dele ou em `/vendor/etc/wifi/`.

Regras:

- **NV é do aparelho**: calibração de RF, MAC e domínio
  regulatório. Não usar NV de outro A01/outro modelo, não
  publicar o NV da Lizi (tem MAC), não commitar em GitHub.
- `wcnss.mdt`+segmentos têm que vir do **mesmo vendor** que o
  resto (assinatura PAS/TZ confere a imagem; misturar firmware
  de outra ROM/SoC é pedir `PAS is not available`/auth fail).
- Onde o 5.10 procura: `request_firmware` clássico busca em
  `/lib/firmware/...` (paths do `firmware_loader`), mas no
  Android quem atende é o ueventd com
  `FW_LOADER_USER_HELPER=y`, que procura nos diretórios de
  firmware do vendor. Na prática: deixar
  `/vendor/firmware/wcnss.mdt` (+segmentos) e prover
  `/vendor/firmware/wlan/prima/WCNSS_qcom_wlan_nv.bin`
  (arquivo ou symlink pro NV real), conferindo os
  `firmware_directories` do `ueventd.rc` da ROM atual. Se o
  bring-up for fora do Android (initramfs/Linux), aí é
  `/lib/firmware/wcnss.mdt` e
  `/lib/firmware/wlan/prima/WCNSS_qcom_wlan_nv.bin`, ou
  `firmware_class.path=` na cmdline. Embutir via
  `CONFIG_EXTRA_FIRMWARE` só pro NV em teste descartável —
  NV embutido na Image vaza MAC em todo artefato publicado.

## 4. Dependências (config e subsistemas)

Transporte é **SMD sobre rpmsg**, não QMI/QRTR: grep por
`qmi`/`qrtr` em `wcn36xx/`, `wcnss_ctrl.c` e `qcom_wcnss*.c`
dá zero. QMI só aparece se ligar o sysmon
(`QCOM_SYSMON` → `select QCOM_QMI_HELPERS`,
`drivers/remoteproc/Kconfig:207-212`), que é opcional mas
recomendado (shutdown gracioso/aviso de crash do subsistema).
QRTR não é necessário pro WiFi (pode ser pra modem/serviços,
outro degrau).

Fragmento esperado pro degrau WiFi (tudo `=y`, monolítico;
ainda **não** testado/compilado):

```
CONFIG_WLAN=y
CONFIG_WLAN_VENDOR_ATH=y
CONFIG_CFG80211=y            # já no gki_defconfig
CONFIG_MAC80211=y            # já no gki_defconfig
CONFIG_WCN36XX=y
CONFIG_QCOM_WCNSS_CTRL=y     # drivers/soc/qcom/Kconfig:195, depends RPMSG
CONFIG_QCOM_WCNSS_PIL=y      # drivers/remoteproc/Kconfig:222
CONFIG_REMOTEPROC=y          # já no gki_defconfig
CONFIG_RPMSG=y
CONFIG_RPMSG_QCOM_SMD=y      # depends MAILBOX + QCOM_SMEM, select RPMSG
CONFIG_QCOM_SMEM=y           # depends HWSPINLOCK
CONFIG_HWSPINLOCK_QCOM=y
CONFIG_QCOM_SMP2P=y          # IRQs ready/fatal/handover/stop-ack
CONFIG_QCOM_SMSM=y           # tx-enable / tx-rings-empty do wifi
CONFIG_QCOM_APCS_IPC=y       # mailbox do SMD/SMP2P
CONFIG_QCOM_SCM=y            # PAS auth/reset do firmware
CONFIG_QCOM_SYSMON=y         # opcional, puxa QMI helpers
CONFIG_BT_QCOMSMD=y          # opcional, BT pelo mesmo WCNSS
```

E a cola que esses símbolos penduram (vem do degrau 1 do
plano, não do WiFi): `ARCH_QCOM` (já `=y`), GCC/RPMCC do
msm8917 (`QCOM_RPMCC` existe, o driver do SoC não), RPMPD,
pinctrl msm8917 (na árvore só até `PINCTRL_MSM8916` e
`PINCTRL_MSM8976` — o do 8917/8937 é backport), SPMI +
reguladores PM8953/PMI632, clocks XO/RF via RPMCC. Sem
regulator/clock descrito, o probe do iris/PIL falha antes de
qualquer firmware.

## 5. O que falta no 5.10 pra SDM439 (o buraco de verdade)

1. **pronto-v3 não existe nesta árvore.**
   `qcom_wcnss.c` local só conhece `qcom,riva-pil`,
   `qcom,pronto-v1-pil` e `qcom,pronto-v2-pil`
   (`wcnss_of_match`, fim do arquivo), com regulators
   vddmx/vddcx/vddpx pedidos direto. A família
   msm8917/8937/8953/8976 — e o SDM439 é dessa linhagem —
   usa **pronto-v3**: dois power domains (CX/MX via RPMPD),
   um regulator e o clock XO no próprio nó do remoteproc.
   O suporte a pronto-v3 só entrou no mainline em 2022-09/10
   (série do Vladimir Lypak, mirando MSM8953), caminho do
   6.3 — ou seja, **depois** do 5.10. Backportar é trazer o
   `pronto_v3_data` + o tratamento de power domains
   (`pd_names`, `dev_pm_domain_attach` etc.) adaptado à API
   do 5.10, que ainda não tem essa lógica no `qcom_wcnss.c`.
   Não é cherry-pick limpo, mas é um arquivo só e a referência
   (msm89x7-mainline) já roda isso na família.
   Usar pronto-v2 "pra ver se vai" é errado: as tensões do
   v2 são as do msm8916 (vddmx fixo 1,2875 V) e o modelo de
   power domain é outro — pode até subir em bancada de outro
   SoC, mas no SDM439 é voto de regulator errado.
2. **Nenhum DTS da família.** Zero `msm8917/msm8937/msm8953/
   sdm439` em `arch/arm64/boot/dts/qcom/` (confirmado por
   grep/ls). O nó WCNSS inteiro precisa ser escrito: reg
   ccu/dxe/pmu, IRQs (wdog/fatal/ready/handover/stop-ack via
   SMP2P), `memory-region` (reserved-memory do firmware,
   tamanho/endereço minerados do DTB stock — não copiar os
   6 MiB @ 0x89300000 do msm8916), pinctrl do WCNSS, iris com
   regulators/clock certos (§2), smd-edge (edge 6, remote-pid
   4 no exemplo msm8916 — confirmar no stock), nós `bt` e
   `wifi` com IRQs tx/rx **level-high** e smem-states
   tx-enable/tx-rings-empty. Fonte: DTS da msm89x7-mainline
   adaptado + dados do DTB stock do A01.
3. **A cola do SoC** (degrau 1 do plano): gcc-msm8917,
   pinctrl-msm8917, RPMCC/RPMPD do 8937, TSENS, PM8953.
   O WiFi é consumidor disso tudo; sem degrau 1 não há
   degrau 4. Em especial RPMPD: pronto-v3 pede power domain,
   então RPMPD funcionando é pré-requisito, não enfeite.
4. **Possível backport do iris 3660B** (§2), só se o A01 for
   3660B — decidir depois de confirmar o iris.
5. **Userspace Android**: HAL de WiFi vendor espera prima.
   Com wcn36xx, quem fala nl80211 é o wpa_supplicant; a HAL
   precisa ser a genérica/AOSP ou ajustada, e os serviços que
   escrevem em `/dev/wcnss_wlan`/fwpath têm que sair do init.
   Isso é degrau 5 (Android), registrado aqui pra não
   confundir "wlan0 aparece" com "WiFi no Android pronto".

## 6. Relatos externos (msm8937/SDM439/postmarketOS/A01)

- **A01 (cheip-os, experimental, 2026-12-15):** relato de
  bring-up num SM-A015F/a01q com kernel mainline onde o
  **WCN36xx fez scan, associação, DHCP, reconexão com perfil
  salvo e HTTPS** verificados em hardware; criptografia em
  hardware funcionou com uma mudança chamada
  `WCN36XX_BD_RATE_CTRL` e foi preciso subir
  `wpa_supplicant -u -B` explicitamente pra scan funcionar na
  sessão completa. É relato histórico de um aparelho, sem
  logs/blobs anexados, e o próprio autor diz que não é
  suporte nem daily driver — mas é a prova mais forte de que
  o WCNSS do A01 responde ao wcn36xx. Nota: nesta árvore o
  `WCN36XX_BD_RATE_CTRL` já existe como constante de
  descriptor (`txrx.h:33`, usada em `txrx.c:455,492-495`);
  o que a mudança do relato fez exatamente não está
  publicado — não assumir que o 5.10 já tem o fix, nem que
  falta. Se no bring-up associar mas não passar tráfego
  cifrado, esse é o primeiro lugar pra olhar.
  https://github.com/cheipstudio-cmyk/cheip-os/issues/264
- **postmarketOS samsung-a01q:** existe página do aparelho
  (linkada no relato acima:
  https://wiki.postmarketos.org/wiki/Samsung_Galaxy_A01_(samsung-a01q)),
  mas nesta pesquisa não apareceu relato postmarketOS de
  WiFi funcionando no A01 além do cheip-os — tratar como
  "página existe, WiFi não comprovado por essa via".
- **Família msm8917/8937/8953:** o pronto-v3 foi feito pra
  MSM8953 e a literatura de patches cita
  "pronto-v3 (msm8917/8937/8953/8976)" como o grupo que usa
  essa variante; a msm89x7-mainline (referência do plano)
  cobre 8917/8937/8940/SDM429/SDM439/QM215. Ou seja: o
  caminho wcn36xx+pronto-v3 na família é conhecido e rodado
  em mainline moderno — o trabalho aqui é backport pra
  5.10, não invenção.
- **Pegadinha conhecida do WCN3620:** firmware pode reportar
  scan 2,4 GHz com `rf_band` de 5 GHz; em mainline moderno
  isso já gerou NULL deref e patch de validação de banda
  (2026), e relatos citam o mesmo sintoma em MSM8916/MSM8953
  com WCN3620. Se o A01 for 3620 e o scan derrubar o kernel
  ou classificar rede errada, procurar esse workaround
  (árvore msm8916-mainline tem um) antes de culpar o DTS.
- Doc do driver (antiga, mas confirma firmware/NV):
  https://wireless.docs.kernel.org/en/latest/en/users/drivers/wcn36xx.html
  — diz WCN3660/3680 e que carrega `WCNSS_qcom_wlan_nv.bin`;
  o suporte a 3620 está no código, não na doc.

## 7. Ordem sugerida dentro do degrau (quando chegar nele)

1. Confirmar iris do A01 e dados do nó WCNSS no DTB stock
   (endereços, IRQs, reserved-memory, regulators, edge/pid).
2. Inventariar firmware no vendor atual (§3) e guardar cópia
   com hash fora do aparelho (NV sem publicar).
3. Backport pronto-v3 pro `qcom_wcnss.c` do 5.10 a partir da
   msm89x7-mainline; idem iris 3660B se precisar.
4. DTS do WCNSS no DTS do A01 (degrau 1 já de pé: GCC,
   pinctrl, RPMCC/RPMPD, PM8953).
5. Fragmento de config (§4) tudo `=y`; firmware nos caminhos
   do §3.
6. Marco de prova, nessa ordem: remoteproc sobe sem timeout
   → `WCNSS Version` no log → `wlan0` aparece → scan lista
   rede → associa + DHCP → tráfego cifrado (olhar
   BD_RATE_CTRL se travar aqui) → reboot e repete.
   Flash só com as regras do plano (backup TWRP novo fora do
   SD formatado, bateria >50%, ordem explícita).

## Fontes

- Árvore local `common-android13-5.10` (arquivos/linhas
  citados no texto).
- `PLANO-510.md` (degraus, msm89x7-mainline, cheip-os).
- https://github.com/cheipstudio-cmyk/cheip-os/issues/264
- https://wireless.docs.kernel.org/en/latest/en/users/drivers/wcn36xx.html
- Patches pronto-v3 (2022-09/10, MSM8953) e discussão
  pronto-v1/v2/v3 na lore (2026-12): grupo
  msm8917/8937/8953/8976 = pronto-v3.
