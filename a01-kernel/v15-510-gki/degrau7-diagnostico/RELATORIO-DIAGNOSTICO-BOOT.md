# Diagnóstico do 1º boot do 5.10 degrau 7 — caiu em download mode

Data do flash (pela Lizi, por conta própria): 2026-12-18 ~2:05 PM -03.
Imagem: `boot-a01q-v15-510-gki-degrau7.img`, 67.108.864 B,
sha256 `ca9b5141f3c93b9bfa2eb4a1fb7d815db75d8ca8e49df1cfe6dfcd912be7ecba`.
Sintoma: logo Samsung Galaxy A01, texto do bootloader no canto
(`CURRENT BINARY: Custom`, `OEM LOCK: OFF (U)`, `udc_start / download mode !!`),
sem Android e sem fbcon relatado. Recuperação fácil: TWRP sem enrolar,
volta pra v14-oc, Android estável. Sem log de boot coletado, sem SSH.
Diagnóstico por código na VM, 8 frentes em paralelo + 2 de construção.

## Causa mais provável (nº 1): merge do DTBO stock falha no ABL

O ABL seleciona o DTB do boot.img por `qcom,msm-id`/`qcom,pmic-id`
(degrau7: 353 / `<0x10016 0x25 0 0>`, idênticos ao stock SDM439) e tenta
aplicar o overlay stock da partição `dtbo` por cima. Os 9 overlays stock
têm 93 `__fixups__` contra labels da base stock; o DTB degrau7 não tem
`__symbols__` (build sem `-@`) e só 24 dos 93 labels existem nos DTS
novos — o primeiro fixup, `mdss_mdp`, não existe (nosso nó é
`mdss: display-subsystem` + `mdp: display-controller`).

Reproduzido na VM com a libfdt da própria árvore:

- DTB degrau7 + overlay stock (os 9): `fdt_overlay_apply = -1
  FDT_ERR_NOTFOUND`, e a libfdt apaga o magic da base no erro
  (`fdt_set_magic(fdt, ~0)` em `fdt_overlay.c`, fixups rodam antes do
  merge). Não sobra DTB válido: abortar pra download mode é o
  comportamento esperado de um ABL baseado em libfdt.
- Controle: base stock + overlay stock = sucesso. DTB degrau7 + overlay
  neutro (ver abaixo) = sucesso, magic intacto.

Era o risco já registrado em `degrau3/DECISAO-DTBO-VBMETA.md`
("comportamento do ABL desconhecido — se ele aborta, cai pra
fastboot/logo"). Só o destino foi surpresa: download mode Samsung em vez
de fastboot. Ressalva honesta: o código do ABL Samsung não está na VM;
o passo final é inferência forte, não leitura direta. O dtbo minerado é
SM-A015F e a unidade é SM-A015M, mas qualquer overlay downstream tem
fixups contra base sem símbolos, então a conclusão não depende disso.

Consequência: provavelmente **o kernel nem executou**. Nenhum driver
probou, nenhum fragmento de overlay foi aplicado (a falha é na fase de
fixups), nós disabled seguiram disabled.

## Hipóteses descartadas (com evidência)

- **Packaging/header/AVB/ramdisk**: mesmo repack da v14 que boota; diff
  da página de header são só 5 faixas (kernel_size, cmdline
  console/fbcon, id, dtb_size). Ramdisk byte-idêntico ao da v14
  (sha256 `8f3eba44…`), gzip Image.gz + DTB separado no campo dtb,
  footer AVBf verifica nos dois. text_offset 0 é válido e menor em tudo.
- **Board-id ausente**: a base stock também não tem `qcom,board-id`;
  board-id vive nos overlays. Não é causa.
- **Charging/QG/ION/DSI/LCDB/PWM/WiFi/eMMC**: disabled, read-only,
  sem HW no init, `no_auto_boot` no Pronto, tuning limitado/assíncrono.
  Desligar charging no probe só mexe no bit de charge-enable, bateria
  presente. Nenhum explica download mode.
- **Ramdisk/init.rc/ksud herdado/vendor modules**: só atuam depois do
  kernel e do init subirem; falham aberto (sem root/módulo), não com
  reset cedo. init.rc esperado pelo KSU é `/system/etc/init/hw/init.rc`;
  path errado = sem injeção, boot normal sem root.
- **Petting do watchdog quebrado**: takeover presente no binário,
  bark=bite=30 s, core peta a cada 15 s enquanto scheduler viver.
  Boot lento pós-probe nunca cairia em download. Watchdog é executor,
  não causa raiz — mas panic pós-probe também viraria download neste
  desenho (`PANIC_TIMEOUT=0`, sem panic notifier desarmando, diferente
  do 4.9 que desliga o WDT no panic).
- **GIC/timer/PSCI/SMP/stack/VA/KASLR formato**: batem com stock ou são
  padrão GKI. Bringup de CPU secundária falhando não derruba boot.
- **Cola SoC (SPMI/pinctrl/RPMPD/regulators)**: IDs, SIDs, voto CX/MX e
  fix l6/l10/l17 always-on conferem no DTB flashado. RPMPD nem vota no
  boot (WCNSS no_auto_boot). Late-cleanup de regulators é quase
  inofensivo aqui (estado de software nasce 0, órfãos nunca desligados;
  genpd CX/MX nasce "off", não é derrubado).

## Suspeitos secundários (se o kernel tiver rodado)

Sem console cedo por construção: earlycon UARTDM nunca registra
(`stdout-path` inerte na 5.10, sem `earlycon=` na cmdline), sem
`console=ttyMSM0`, fbcon simplefb só em device_initcall e dependente do
splash em `0x90001000` (com defeito real formato×stride: `r8g8b8`
24bpp com stride 2880 de 32bpp — efeito só visual). Morte cedo seria
invisível de qualquer forma. Candidatos, em ordem:

1. Hang/panic antes do probe do watchdog (janela ABL→device_initcall,
   referência stock 13–16 s) ou DTB ilegível = loop em
   `setup_machine_fdt`.
2. `clk_disable_unused`/`genpd_power_off_unused` no late_initcall_sync
   gateando clock vivo (sem `CLK_IGNORE_UNUSED` no GCC 8917).
   Teste barato: `clk_ignore_unused pd_ignore_unused` na cmdline.
3. Cadeia SMD→RPM nunca abre → regulators/eMMC em defer eterno →
   panic/hang → bite.
4. `kernelsu_init` early (patch de syscall table via stop_machine) —
   mecanismo padrão do KSU-Next v3.4.2 em GKI 5.10, mas o plano original
   era KSU só depois do 5.10 bootar sem root; falta a baseline sem KSU.
   Isolamento: build só com `CONFIG_KSU=n`.
5. MMIO/clock no probe USB ci-hdrc/PHY 28nm (layout `reg` não
   confirmado no próprio DTS) ou SDHCI.
6. KASLR com seed + desalinhamento, features ARMv8.3+ no A53
   (BTI/PAC/MTE/SVE) — improváveis, baratos de eliminar em build
   diagnóstico (`nokaslr`, desligar features).

Modo de falha diferente do v7–v10: lá era fastboot nativo com DTB stock
intacto (ABL passou da fase DTB, kernel morreu cedo). Aqui é download
mode Samsung, caminho de saída mais cedo na sequência do ABL — coerente
com abort na fase DTB/DTBO, não repetição do loop antigo. A imagem de
isolamento antiga inocentou packaging para kernel+DTB stock; não prova
nada sobre DTB próprio, merge de overlay ou Image 5.10 executando.

## Correção/experimento construído na VM (nada flashado)

**Dtbo neutro** — o 2º experimento já desenhado no
`DECISAO-DTBO-VBMETA.md`: 9 overlays no-op (sem fragmentos/fixups),
mesmos `model`/`qcom,board-id` dos stock, imagem dt_table no formato
stock, boot.img degrau7 **byte a byte idêntico** pra isolar a variável.

- `dtbo-neutro.img` — 8.388.608 B,
  sha256 `8c929421551820f72ba67ead7b7d636b7e0399cbcdc3186bbe9c71474c8b7e76`
- Verificação libfdt: DTB degrau7 + cada neutro = sucesso, magic
  intacto; + stock = falha reproduzida; controles stock OK.
- Detalhes, gerador e roteiro: `README-DTBO-NEUTRO.md` nesta pasta.

**Desconhecido declarado — AVB do dtbo**: o dtbo stock tem vbmeta
embutido assinado SHA256_RSA4096 (diferente do boot, algorithm NONE);
o neutro não tem footer/vbmeta nem trailer Samsung. Se o ABL impuser
verificação de dtbo mesmo desbloqueado, rejeita antes do overlay e um
novo download mode fica inconclusivo quanto à causa nº 1. Variante
AVB-NONE com hash recalculado é o próximo experimento candidato se este
cair igual. Não construída ainda: decisão dela.

Não fazer: compilar DTB com `-@` achando que resolve (só 24/93 labels),
aliasar os 93 labels pra forçar o overlay stock a passar (reativaria
PWM/touch/SDHCI com props downstream e contaminaria charging/ramoops),
zerar dtbo, pôr board-id na base.

## Discriminadores que faltam

1. **pstore/ramoops** do boot falhado: presença de `5.10.276` /
   `bootloader left WDT` prova que o kernel rodou e derruba a causa
   nº 1; ausência é compatível com ABL abortando, mas também com log
   rotacionado no reboot pra v14. Coletor só-leitura pronto em
   `~/workspace/proactivity/pstore-510-2026-12-18/coletar-pstore-510.sh`
   — rodar o quanto antes, antes de outro reboot se possível, e enviar
   a pasta inteira mesmo se o grep não achar (dmesg pode estar
   comprimido `.enc.z`).
2. **Tempo logo→download** no flash que já foi: segundos = abort do
   ABL; ~13–16 s = janela pré-watchdog; 15–30 s = panic pós-probe.
   Não registrado; perguntar pra Lizi sem assumir.

## Próximo teste mínimo (quando ela decidir, portões de sempre)

Backup TWRP novo fora do SD formatado incluindo **dtbo+vbmeta+boot da
unidade dela** com hash → identidade no 4.9 → pstore coletado → bateria
>50% + carregador + medidor USB → ordem explícita dela. Flash do par
dtbo-neutro + boot degrau7 na mesma sessão TWRP, sem reboot no meio
(neutro com boot v14 = sem overlay de placa). **Um boot só**,
cronometrando logo→sinal/download. Coletar pstore antes de outro boot.
Restaurar v14 + dtbo stock juntos e confirmar Android. Interpretação:
passou do ponto (fbcon/ramoops/Android) = overlay era o bloqueador;
download imediato igual = inconclusivo AVB/trailer vs outra causa
pré-kernel, próximo passo variante AVB-NONE ou build diagnóstico
(cmdline earlycon/nokaslr/clk_ignore_unused, sem KSU).

Compilar ≠ bootar continua valendo: o 5.10 ainda não bootou; agora
sabemos provavelmente por quê, e o kernel em si continua não testado.
