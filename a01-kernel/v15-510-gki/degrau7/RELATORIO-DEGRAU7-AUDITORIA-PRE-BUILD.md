# Degrau 7 — auditoria pré-build (2026-12-18)

Ordem da Lizi: "vamos pro degrau 7 então, só testo isso quando
finalizado pra garantir a estabilidade". Escopo definido: deixar o
5.10 o mais pronto/seguro pro primeiro boot supervisionado sem
teste no aparelho — revisão de estabilidade degraus 4–6, watchdog/
recuperação, config/DTS coerentes, build limpo do zero, pacote de
primeiro boot consolidado. **Nada flashado, aparelho intocado,
sem SSH.**

## Estado: auditoria fechada, build BLOQUEADO aguardando aprovação

Uma checagem de risco de execução sinalizou a árvore do kernel ao
rodar `git status` nela. Pela regra vigente, não posso editar,
compilar, testar nem rodar git dentro dessa árvore sem aprovação
explícita da Lizi depois desse aviso. As 8 frentes de auditoria
read-only rodaram e fecharam; correções e build limpo aguardam o
"pode ir" dela. Artefatos fix1 preservados, hashes em
`baseline-fix1.sha256`.

## Achado crítico (2 frentes independentes)

O DTS fonte **não compila**: falta fechar `pmic@3` em
`pmi632.dtsi` (24 `{` × 23 `}`). O DTB embarcado no boot fix1
(24.959 B, `6f19bab2…`) é de DTS anterior — sem nó de painel,
LCDB sem filhos — porque mtime preservado fez o make ver tudo
"up to date". Segurança hoje: nenhuma piora (tudo disabled/
ausente). Processo: qualquer rebuild limpo quebra; corrigir a
chave muda o DTB (artefato novo, sha novo, decompile conferir
tudo disabled).

## Correções propostas (mínimas, aguardando aprovação)

### Charging PMI632 (alta)
- A1: probe desligar charging no início e em todo caminho de
  erro; só religar no fim. Hoje erro de probe pode deixar
  charging do bootloader ligado sem supervisão.
- A2: decidir bite/suspend/shutdown — hoje bite não desliga
  charging e não há suspend/shutdown; hang/suspend/poweroff =
  charging sem pet. Proposta: suspend/shutdown desligam,
  resume religa; checar `enable_irq_wake`.
- A3: gate pré-enable: presença bateria/thermistor + OV;
  bat-temp/usbin-ov desabilitam até reclassificar. Sem limiar
  térmico inventado.
- M1: UAF de work agendado por IRQ após cancel no remove/erro
  de probe — flag dead/cancel nos labels.
- M2–M7: APSD stale/retry, cache antes da escrita, remove
  checar erros, validar base `reg` como o QG faz, races dpdm/
  retries, QG sticky/hold/info/SDAM defer/supplied_from.
- Tetos fix1 confirmados sem bypass: 500 mA/4,20 V
  pré-identidade, duros 1,0 A/4,40 V, ICL ≤1,0 A.

### ION legado (alta)
- Secure/CP/QSECOM fail-open: nomes CMA não batem com DTS
  (`secure`/`qseecom`/`qseecom-ta`), tudo cai pra system heap
  com sucesso; `ION_FLAG_SECURE` ignorada; PREFETCH/DRAIN
  fingem sucesso. Correção: fail-closed `-EOPNOTSUPP` pra
  CP/SECURE até caminho TZ real; qseecom nome certo sem
  fallback. NÃO só corrigir nomes (entregaria CMA secure
  mapeável a qualquer chamador).
- Vazamento de fd repetível no MAP/SHARE se copy_to_user
  falha; compat 32-bit perdeu ABI v2; máscara/align fail-open;
  user_refs sem teto; dedup IMPORT race. Refcount principal
  limpo, sem UAF achado.

### Watchdog/panic/ramoops
- Petting condicional: se ABL deixou EN=0, ninguém arma e
  panic/hang = parado pra sempre, sem log distinguindo.
  Proposta: log do caso EN=0 + decisão takeover incondicional
  (recomendado pro 1º boot) vs aceitar force-off manual.
- Hang com scheduler vivo mascarado pra sempre
  (OPEN_TIMEOUT=0) — por desenho até init provado.
- Roteiro erra expectativa: panic com WDT armado morde em
  15–30 s → fastboot estacionado, não fica parado. Corrigir doc.
- Ramoops layout/colisão/console/pmsg conferidos, sem mexer;
  PANIC_TIMEOUT=0 correto; record único = um boot só.

### Cola SoC + WiFi
- WiFi provavelmente não sobe: RPMPD cx/mx sem voto de corner
  (valor a confirmar no stock, não chutar); corrida iris ×
  auto_boot sem retry; leaks runtime-PM/disable desbalanceado.
  Proposta 1º boot: auto_boot off/start supervisionado.
- Late-cleanup desliga rails sem consumidor ~30 s (l10/l17,
  l6 do splash) — remover ou always-on enquanto splash vive.
- eMMC nasce HS400 sem tuning provado — tirar HS400 até
  HS200 provar. CQE desligado confirmado. Thermal só hot,
  sem critical/cooling (manter, polling subir).

### DSI/LCDB/PWM (disabled)
- DTB final seguro: mdss/dsi/phy/lcdb/pwm/backlight disabled,
  painel ausente, bias lab/ibb protegido, simplefb só.
- Latentes pra quando ligar: LCDB/painel remove não desliga
  HW, divergência estado em falha ramp/disable, PWM remove
  destrói mutex em erro, PLL reg curto 0x300 vs acesso 0x3f8,
  endpoint DSI sem remote-endpoint.

### KernelSU-Next v3.4.2
- Integração limpa: KSU=y, SUSFS fora do build (fonte morta),
  pin/manager v3.4.2, 262 símbolos, sem manager não quebra.
- Ação pré-flash é estado, não código: permissive herdado da
  cmdline (documentar como escolha bring-up); neutralizar
  ksud/módulos/allowlist herdados do 4.9 no /data; conferir
  path `/system/etc/init/hw/init.rc` na identidade.

### Config/DTS
- Zero =m (1.991 =y), fragmento 200/200 bate, Android/SELinux
  coerentes, VBUS/OTG contido, eMMC sem CQE, gadget peripheral.
- Resíduo cmdline GKI via CMDLINE_EXTEND; sem console UART de
  kernel; MODULES=y sem assinatura (endurecer pós-boot).

## Não verificado
Tudo em aparelho: 5.10 nunca bootou. Compilar ≠ bootar.
Portões: backup TWRP novo fora do SD formatado, identidade
4.9, canário pstore, bateria >50% + carregador + medidor USB,
ordem explícita da Lizi pro flash. Manager 5.10 v3.4.2;
rollback 4.9 exige manager v3.2.0.
