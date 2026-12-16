# Degrau 1/2 — Watchdog do SDM439/MSM8937 no kernel 5.10 do A01

Pesquisa somente leitura, 2026-12-15. Nada compilado, nada flashado.
Base: plano em `PLANO-510.md`, árvore ACK local
`common-android13-5.10/` (android13-5.10-lts, 5.10.276) e o DTB stock
`dtb-stock-a01q.dtb` que já estava na pasta (dois DTBs concatenados:
MSM8953+PMI632 e SDM439 MTP; o nó de watchdog é idêntico nos dois).

## TL;DR — a armadilha principal

**Só declarar o nó no DTS e ligar `CONFIG_QCOM_WDT=y` NÃO resolve.**
O `qcom-wdt.c` da ACK 5.10 registra o watchdog no core, mas:

1. não lê o registrador `WDT_EN` no probe;
2. nunca seta `WDOG_HW_RUNNING`;
3. não chama `start`/`ping` por conta própria.

Ou seja: se o ABL/TZ deixou o watchdog não-seguro armado (é o sintoma
conhecido: bite em ~12 s e ABL estaciona em fastboot, igual ao loop
v7–v10 no 4.9), o driver mainline **assiste ao bite sem petar**, até
algum userspace abrir `/dev/watchdog`. O mecanismo do core pra isso
existe (`CONFIG_WATCHDOG_HANDLE_BOOT_ENABLED`, default `y`), mas ele só
peta se o driver marcar `WDOG_HW_RUNNING` — e o qcom-wdt desta árvore
não marca. **O pet cedo precisa de um patch pequeno no probe** (ver
estratégia recomendada abaixo), não é só config + DTS.

## O hardware (ground truth do DTB stock do A01)

Extraído por parse do FDT de `dtb-stock-a01q.dtb`, nó
`/soc/qcom,wdt@b017000`, idêntico nos dois DTBs concatenados:

```dts
qcom,wdt@b017000 {
	compatible = "qcom,msm-watchdog";   /* downstream, NÃO casa com mainline */
	reg = <0x0b017000 0x1000>;
	reg-names = "wdt-base";
	interrupts = <0 3 0>, <0 4 0>;      /* GIC SPI 3 e SPI 4 (bark/bite) */
	qcom,bark-time = <13000>;           /* ms: 0x32c8 */
	qcom,pet-time = <9360>;             /* ms: 0x2490 */
	qcom,ipi-ping;
	qcom,wakeup-enable;
	qcom,scandump-size = <0x40000>;
	status = "okay";
};
```

Leitura disso:

- É o watchdog **não-seguro do APSS** (apps processor), bloco KPSS em
  `0x0b017000`. Não confundir com o watchdog seguro do TZ (bark 6 s /
  bite 22 s, petado pelo próprio TrustZone; se ele morde, o TZ morreu
  — não é problema nosso nem dá pra desligar do HLOS) nem com watchdog
  de PMIC (PM8916/PMI632 têm o seu; não é o que morde no bring-up).
- Tempos stock: **bark 13 s, pet a cada 9,36 s**. O bite vem logo
  depois do bark (no downstream, bite = bark + ~1 s; a doc da Qualcomm
  cita o padrão bark 11 s / bite 12 s / pet 10 s). Isso casa com o
  "~12 s" observado — a janela real a partir do handoff do ABL é da
  ordem de 13–14 s sem pet.
- `qcom,ipi-ping`: o downstream, antes de petar, manda IPI pras outras
  CPUs e só peta se todas responderem — watchdog de verdade (detecta
  CPU travada), não só "timer thread viva". O mainline não tem isso.
- Não há nenhum nó `sec_*`/Samsung no DTB stock: `sec_debug`,
  `sec_reboot`, `sec_param` são código de kernel downstream, não
  hardware descrito em DT (ver seção Samsung).

## O que existe na árvore ACK local (grep, 2026-12-15)

`drivers/watchdog/qcom-wdt.c` **existe** na ACK android13-5.10.
`CONFIG_QCOM_WDT` (tristate, `depends on ARCH_QCOM || COMPILE_TEST`,
select `WATCHDOG_CORE`). O `gki_defconfig` já traz `CONFIG_WATCHDOG=y`
e `CONFIG_WATCHDOG_CORE=y`, mas **não** traz `QCOM_WDT` — precisa
entrar no fragmento do A01 como `=y` (built-in; módulo chega tarde
demais e o monolítico nem tem KMI pra isso).

Compatibles que o **driver** (of_table) aceita nesta árvore — só três:

| compatible | layout de registradores | pretimeout (bark IRQ) |
|---|---|---|
| `qcom,kpss-timer` | APCS timer (RST 0x38, EN 0x40, STS 0x44, BARK 0x4C, BITE 0x5C) | não |
| `qcom,scss-timer` | idem APCS | não |
| `qcom,kpss-wdt` | **KPSS (RST 0x4, EN 0x8, STS 0xC, BARK 0x10, BITE 0x14)** | sim |

O binding `Documentation/devicetree/bindings/watchdog/qcom-wdt.yaml`
lista mais nomes (`qcom,apss-wdt-qcs404/sc7180/sdm845/sm8150`,
`qcom,kpss-wdt-apq8064/ipq4019/ipq8064/msm8960`), mas eles só
funcionam porque os DTS declaram o fallback junto, ex. sdm845.dtsi:

```dts
watchdog@17980000 {
	compatible = "qcom,apss-wdt-sdm845", "qcom,kpss-wdt";
	reg = <0 0x17980000 0 0x1000>;
	clocks = <&sleep_clk>;
};
```

**Não há compatible pra msm8917/msm8937/sdm439** — nem no driver, nem
no binding, nem DTS (`msm8916.dtsi` da árvore nem declara nó de
watchdog; só o `timer@b020000`). Isso vale também pro mainline atual:
a família 8917/8937/SDM439 entrou no mainline em 2023–2026 por
GCC/pinctrl/RPM/DTS, mas watchdog específico dela não apareceu — os
SoCs vizinhos usam o padrão "nome específico + fallback
`qcom,kpss-wdt`". Pro A01, o layout certo é o **KPSS** (é o mesmo mapa
de registradores que o `watchdog_v2.c` downstream usa em
`0x0b017000`: RST/EN/STS/BARK/BITE em 0x4/0x8/0xC/0x10/0x14), então
declarar o fallback genérico basta; um `qcom,apss-wdt-sdm439` na
frente é cosmético/documental e exigiria tocar o binding pra
`dtbs_check` não reclamar.

Comportamento do driver (lido inteiro):

- Probe: pega `reg` (+ `cpu-offset` opcional, coisa do layout APCS
  por-CPU — **não usar** no SDM439, a base já é o bloco do WDT),
  exige `clocks` (um só), lê a taxa, rejeita taxa 0 ou > 0x10000000,
  pede a IRQ opcional (se `interrupts` existir e o GIC ainda não
  estiver pronto, retorna `-EPROBE_DEFER`), lê `WDT_STS` só pra
  `bootstatus`, timeout default 30 s ou `timeout-sec` do DT,
  registra no core. **Não starta, não peta, não desliga.**
- `start`: zera EN, escreve RST=1, BARK=(timeout−pretimeout)×rate,
  BITE=timeout×rate, EN=1. `ping`: RST=1. `stop`: EN=0.
  `restart`: programa bite de 128 ms e espera — vira restart handler
  via core.
- Suspend/resume: para no suspend se ativo, retoma no resume.
- Pretimeout default 1 s quando há IRQ: bark dispara
  `watchdog_notify_pretimeout()` (governor noop/panic), bite 1 s
  depois se ninguém petar.

Dois detalhes de relógio/contador:

- O WDT conta no **sleep clock (~32,768 kHz)**. O driver usa a taxa do
  `clocks` pra converter segundos→ticks. Se o DTS apontar pra um clock
  do GCC que ainda não foi backportado, o probe entra em
  `-EPROBE_DEFER` eterno = bite garantido. A saída é declarar um
  `fixed-clock` de 32768 Hz no DTS (é o que o `msm8916.dtsi` faz com
  `sleep_clk`, lá 32764 Hz) — zero dependência da cola do SoC.
- O `max_timeout` calculado pelo driver 5.10 é
  `0x10000000 / rate` ≈ 8192 s, mas em SoCs recentes da família os
  campos BARK/BITE têm **20 bits**: a 32 kHz o teto real é ~32 s
  (corrigido no mainline em 2024 com `max_tick_count`). Se o SDM439
  também é 20 bits (não verificado; o stock usa 13 s, bem abaixo),
  `timeout-sec` acima de 31 estoura o campo e pode virar timeout
  curtíssimo. **Manter timeout ≤ 30 s** (30×32768 = 983040 < 2^20).
  O default de 30 s do driver já é seguro nesse sentido; declarar
  explícito mesmo assim.

## O que o DTS novo precisa declarar

```dts
/ {
	clocks {
		sleep_clk: sleep-clk {
			compatible = "fixed-clock";
			#clock-cells = <0>;
			clock-frequency = <32768>;
		};
	};

	soc {
		watchdog@b017000 {
			compatible = "qcom,kpss-wdt";
			reg = <0x0b017000 0x1000>;
			clocks = <&sleep_clk>;
			timeout-sec = <30>;
			/* interrupts omitido no bring-up inicial, ver abaixo */
			status = "okay";
		};
	};
};
```

- `compatible`, `reg`, `clocks` são os únicos obrigatórios do binding.
- `interrupts`: o stock tem SPI 3 e SPI 4. O mainline usa só a
  primeira (bark) como pretimeout. **Omitir no primeiro bring-up**:
  sem IRQ não há pretimeout, mas start/ping/stop funcionam igual, e
  some o risco de `-EPROBE_DEFER`/trigger errado (o stock declara
  tipo 0; nos DTS mainline recentes o bark é `IRQ_TYPE_EDGE_RISING` —
  qual é o certo no SDM439 é não-verificado). Adicionar depois, com o
  kernel já vivo, se quiser bark→panic com dump. Se adicionar, é
  `<GIC_SPI 3 IRQ_TYPE_EDGE_RISING>` a testar, não fato.
- Nada de `qcom,bark-time`/`pet-time`/`ipi-ping`/`scandump-size`:
  são propriedades do downstream, o mainline ignora (e o binding com
  `unevaluatedProperties: false` reprova no `dtbs_check`).
- `status = "disabled"` **não desliga o hardware** (ver estratégias).

## Downstream Samsung/Qualcomm: o que ele faz diferente

No 4.9 stock quem cuida do watchdog é o `watchdog_v2.c` da Qualcomm
(`compatible = "qcom,msm-watchdog"`), não userspace:

1. **Probe cedo e reconfigura**: lê bark/pet do DT, programa
   BARK/BITE, liga o WDT e agenda delayed work que peta a cada
   `pet-time` (9,36 s no A01), com IPI-ping nas outras CPUs antes.
   Userspace não participa do pet em operação normal.
2. **Bark = pânico com dump**: o handler da IRQ de bark chama o
   caminho de `sec_debug` (registra reboot reason, tenta dump/
   scandump de 256 KB, panic). Bite sem bark tratado = TZ afirma
   PS_HOLD, PMIC reseta, e o ABL lê o reboot reason (IMEM/param) e
   estaciona em fastboot/download em vez de bootar de novo — é o
   comportamento que a Lizi viu no loop v7–v10. Ou seja, "estaciona
   em fastboot" é decisão do ABL a partir do reason, não do kernel.
3. **`sec_reboot`/`sec_param`**: traduzem `reboot download|recovery|
   bootloader|...` do init pros magic values que o ABL entende
   (partição param/IMEM) e fazem o warm reset via watchdog/PS_HOLD.
   Sem eles, `reboot download` do Android não tem pra onde ir — mas
   isso é problema do degrau Android, não do bring-up.
4. **`sec_debug`**: reboot reason, upload mode, crash key, last_kmsg
   e afins. Nada disso é necessário pra sobreviver ao bite; o que
   importa no degrau 1/2 é só não deixar o bite acontecer e, se
   acontecer, o ABL cair num estado conhecido (fastboot) do qual dá
   pra recuperar com TWRP — que é o comportamento atual.

Equivalentes mainline que já existem na ACK: `qcom_scm` tem
download-mode (`qcom_scm.download_mode=1` faz warmboot cair no
download mode da Qualcomm/EDL; default desligado,
`CONFIG_QCOM_SCM_DOWNLOAD_MODE_DEFAULT` não está no gki_defconfig —
**manter desligado**, senão panic vira EDL em vez de fastboot
conhecido) e o restart handler do próprio qcom-wdt. Stub de
`sec_reboot` só entra em pauta quando o init subir e alguém pedir
`reboot download`.

## Estratégias de bring-up, com riscos

### A. `status = "disabled"` no DTS (ou nem declarar o nó)

- **Não funciona sozinha.** Disabled só impede o probe do driver; se
  o ABL armou o WDT, ninguém peta nem desliga e o bite vem igual —
  exatamente o sintoma v7–v10. Só "funciona" se o bootloader não
  armar o WDT, que não é o caso observado no A01.
- Risco: falsa confiança. É a opção que parece resolver e não resolve.
- Variante que funciona: **desligar no hardware cedo** — um
  `arch_initcall`/stub mínimo que faz `writel(0, 0x0b017000 + 0x8)`
  (WDT_EN=0) antes de qualquer coisa. O WDT não-seguro é acessível do
  HLOS (o downstream escreve nele), então deve funcionar. Riscos:
  kernel travado de verdade nunca reseta sozinho (no bring-up isso é
  até desejável pra depurar; em uso real, não), e se o endereço/layout
  estiver errado, escreve em registrador vizinho — mitigado pelo DTB
  stock + layout KPSS conferidos acima. Boa como plano B/diagnóstico:
  se com WDT_EN=0 cedo o aparelho para de cair em fastboot, provou
  que era watchdog e não outra coisa.

### B. Pet cedo no kernel (recomendada)

`CONFIG_QCOM_WDT=y` built-in + nó DTS acima + **patch mínimo no
probe** pra assumir o watchdog já armado. Duas formas, da menor pra
maior intervenção:

1. No probe, se `readl(WDT_EN) & 1`: setar `WDOG_HW_RUNNING` antes de
   registrar. Aí o core, com `CONFIG_WATCHDOG_HANDLE_BOOT_ENABLED=y`
   (default `y` no Kconfig; não está explícito no gki_defconfig,
   declarar no fragmento pra não depender de default) e
   `CONFIG_WATCHDOG_OPEN_TIMEOUT=0` (default 0 = infinito), peta
   sozinho até userspace abrir `/dev/watchdog`. É o caminho que o
   core foi desenhado pra fazer; o patch é de poucas linhas.
2. Ou, mais bruto: no fim do probe, chamar `qcom_wdt_start()` direto
   e deixar o core petar via HW_RUNNING do mesmo jeito. Reprograma
   bark/bite pros valores do DT (30 s) em vez dos do ABL — mais
   folga, mas muda o estado que o ABL deixou; a forma 1 preserva e só
   peta.

Riscos e cuidados:

- **Janela do probe**: `module_platform_driver` built-in roda em
  device_initcall; do handoff do ABL até lá são normalmente <1 s se
  nada deferir. O que mata é dependência: clock do GCC (evitado com
  fixed-clock), IRQ (evitada omitindo `interrupts`), ou probe atrás
  de algo que trava. Se o kernel travar antes do probe, bite e
  fastboot — que vira sinal diagnóstico, não bug do watchdog.
- **Mascara hang de userspace**: com OPEN_TIMEOUT=0 o kernel peta pra
  sempre mesmo se o init nunca subir. Pro degrau 1/2 é o desejado
  (queremos o kernel vivo pra colher pstore/USB). Quando o Android
  subir, apertar: `watchdog.open_timeout=60` na cmdline ou um
  watchdogd de userspace assumindo — aí hang de init volta a resetar.
- **Timeout ≤ 30 s** pelo teto de 20 bits (acima). E pretimeout: sem
  IRQ, sem bark; com IRQ depois, bark = timeout−1 s.
- Restart handler do qcom-wdt pode competir com o do `qcom_scm`/
  PS_HOLD; conferir prioridade quando reboot for testado, não agora.

### C. `CONFIG_WATCHDOG_NOWAYOUT=y`

- Só muda a semântica de fechar `/dev/watchdog`: uma vez aberto,
  fechar (ou o processo morrer) não para o WDT; só o magic close
  `V` pararia, e com NOWAYOUT nem isso.
- **Não starta, não peta, não salva do bite do ABL.** Sozinho é
  inútil pro bring-up. Faz sentido depois, em produção, pra
  watchdogd morto não desarmar a proteção — ao custo de depuração
  mais chata (não dá pra desligar o WDT pra testar). Não ligar agora.

### D. Pet via userspace/init (`watchdogd` abrindo `/dev/watchdog`)

- É o modelo mainline/GKI normal: kernel registra, userspace abre e
  peta. Mas no degrau 1/2 o init pode nem chegar lá (sem eMMC, sem
  /data, SELinux, dev node), e a janela é ~13 s desde o ABL. O
  Android genérico não peta watchdog de hardware por conta própria;
  quem faz isso em árvore vendor é um serviço `watchdogd` do vendor
  init.rc — não verificado se o vendor do a01q tem um, e no 4.9 nem
  precisava porque o kernel petava sozinho.
- Risco: apostar o bring-up inteiro no elo mais tardio e frágil.
  Userspace assume depois, com o kernel petando até lá (estratégia B
  com OPEN_TIMEOUT finito faz essa transição sozinha).

### Resumo

| Estratégia | Salva do bite do ABL? | Risco principal |
|---|---|---|
| A. disabled no DTS | **Não** | falsa confiança; bite igual |
| A'. WDT_EN=0 cedo (stub) | Sim | sem reset automático em hang; ótimo p/ diagnóstico |
| **B. QCOM_WDT=y + patch HW_RUNNING** | **Sim** | mascara hang de init até apertar OPEN_TIMEOUT |
| C. NOWAYOUT | Não | nenhum efeito no bring-up |
| D. watchdogd userspace | Talvez, tarde demais | init pode não chegar em ~13 s |

## Recomendação pro degrau 1/2

1. Fragmento: `CONFIG_QCOM_WDT=y`,
   `CONFIG_WATCHDOG_HANDLE_BOOT_ENABLED=y`,
   `CONFIG_WATCHDOG_OPEN_TIMEOUT=0` (explícitos), NOWAYOUT desligado.
2. DTS: nó `watchdog@b017000` com `compatible = "qcom,kpss-wdt"`,
   `reg = <0x0b017000 0x1000>`, `clocks = <&sleep_clk>` fixed-clock
   32768, `timeout-sec = <30>`, sem `interrupts` por enquanto.
3. Patch mínimo no probe do qcom-wdt: detectar `WDT_EN` ligado e
   setar `WDOG_HW_RUNNING` (forma B.1). Sem isso, 1+2 não petam.
4. Plano B de diagnóstico pronto: stub de `WDT_EN=0` cedo pra isolar
   "é watchdog?" de qualquer outro travamento — e como rede de
   segurança se o probe deferir por algo imprevisto.
5. Manter `qcom_scm.download_mode` desligado; `sec_debug`/
   `sec_reboot` não portar agora (stub só quando `reboot download`
   importar, degrau Android).
6. Depois que o init subir estável: `watchdog.open_timeout` finito
   ou watchdogd, IRQ de bark (SPI 3, trigger a verificar) com
   governor panic se quiser imitar o downstream, e aí sim avaliar
   NOWAYOUT.

Nada disso muda as travas do plano: flash só com backup TWRP novo
fora do SD formatado, bateria >50% e ordem explícita da Lizi.

## Fontes

- Árvore local: `common-android13-5.10/drivers/watchdog/qcom-wdt.c`,
  `drivers/watchdog/Kconfig`, `drivers/watchdog/watchdog_dev.c`
  (HANDLE_BOOT_ENABLED), `Documentation/devicetree/bindings/watchdog/qcom-wdt.yaml`,
  `arch/arm64/boot/dts/qcom/{sdm845,msm8916}.dtsi`,
  `arch/arm64/configs/gki_defconfig`, `drivers/firmware/qcom_scm.c`.
- DTB stock local: `dtb-stock-a01q.dtb` (parse de FDT, nó
  `/soc/qcom,wdt@b017000` nos dois DTBs concatenados).
- Qualcomm Linux Debug Guide (bark/bite/pet, secure vs non-secure):
  https://docs.qualcomm.com/doc/80-70017-12/topic/general_system_debugging.html
- qcom-wdt mainline, teto de 20 bits/`max_tick_count` (2024):
  https://git.ti.com/cgit/ti-linux-kernel/ti-linux-kernel/log/drivers/watchdog/qcom-wdt.c?h=11.00.09&showmsg=1
- Origem do driver (KPSS, MSM8960/APQ8064/IPQ8064, interface via
  userspace): https://www.spinics.net/lists/arm-kernel/msg365581.html
- Samsung `sec_param`/`sec_reboot`/`sec_debug` (visão geral):
  https://deepwiki.com/gmh5225/A146B-KSU/7.1-samsung-platform-services-and-debug
- `qcom_scm` download mode (magic em RAM, warmboot):
  https://git.ti.com/cgit/ti-linux-kernel/ti-linux-kernel/log/?id=eb297bc716ec2cb3147e6e99002e37058c65cba3&showmsg=1
