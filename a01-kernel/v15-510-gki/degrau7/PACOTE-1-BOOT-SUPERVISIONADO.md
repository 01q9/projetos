# Pacote consolidado — primeiro boot supervisionado 5.10

Consolida (sem substituir) `degrau4/ROTEIRO-IDENTIDADE-4.9.md`,
`degrau3/CANARIO-PSTORE-V14.md`,
`degrau3/ROTEIRO-1-BOOT-SUPERVISIONADO-RAMOOPS.md` e
`degrau3/DECISAO-DTBO-VBMETA.md`, com deltas dos degraus 4–7.
**Um boot só de evidência.** Sucesso = voltar com log e rollback
confirmado, não "Android subiu e abrir app".

## Artefato
Boot final do degrau 7: Image
`f8ec869c6fab6a71411791ba6e56e5cf7d26484cd053bdc443651e0fa654e44b`,
DTB `1f5e94af2ca3b4613a2f74af9f04ed10ec2eeff6d8b916c8ea696aab9feb9af7`,
boot.img `ca9b5141f3c93b9bfa2eb4a1fb7d815db75d8ca8e49df1cfe6dfcd912be7ecba`
(build limpo EXIT=0, 0 warnings; ver RELATORIO-DEGRAU7.md).
Baseline fix1:
Image `857091c4…`, boot `f068eaf7…`, DTB `6f19bab2…`
(ver `baseline-fix1.sha256`). Rollback v14-oc
`ff2fd20e…`, reserva v13 `f453dc61…`. Charging capado
500 mA/4,20 V pré-identidade; DSI/LCDB/backlight disabled;
fbcon simple-framebuffer (hipótese); KSU v3.4.2 built-in;
cmdline permissive = escolha de bring-up documentada.

## Pré-requisitos nesta ordem (todos antes do flash)
1. Identidade no 4.9 só-leitura (roteiro degrau 4) + conferir
   path `/system/etc/init/hw/init.rc`.
2. Neutralizar estado KSU herdado: backup+renomear
   `/data/adb/ksud`, `modules/`, `.allowlist` (ou safe-mode
   volume-down no 1º boot). Manager v3.4.2 só depois do boot
   provado; rollback 4.9 exige manager v3.2.0.
3. Backup TWRP novo fora do SD formatado, bateria >50% +
   carregador, destino confirmado em voz alta, incluindo
   prism/boot/recovery/data + dtbo/vbmeta; copiar pra fora do
   aparelho e conferir na lista Restore.
4. Canário pstore completo v14→v14 aprovado (fases 0–3b;
   proibido `rm` em /sys/fs/pstore; vale o canário completo,
   não o resumo do roteiro). Leitor definido (TWRP ou v14).
5. Só `boot` muda; dtbo/vbmeta/prism/optics/recovery stock.
6. Artefatos no aparelho com sha256 conferido no aparelho
   (boot degrau 7 + rollback v14 + v13). Divergiu = parar.
7. Linha de base v14 filmada com cronômetro.
8. Sessão: bateria >50%, carregador + medidor USB, iPhone
   filmando, cronômetro, papel, roteiro fora do A01, sem pressa.
9. Ordem explícita da Lizi nomeando este boot.

## Dia do teste
- Conferência verbal item a item; "acho que sim" = parar.
- Flash só o já documentado: TWRP Install Image → somente
  Boot → conferir nome/partição → swipe. Sem zip, sem wipe.
  Erro/dúvida: parar, fotografar, não improvisar método.
- Observação sem tocar botão, tempos anotados: ~13 s bite
  pré-takeover → fastboot; panic pós-takeover morde 15–30 s
  → fastboot estacionado (não fica parado, apesar do
  `PANIC_TIMEOUT=0`); parado >60 s = morte antes do probe
  com `EN=0` ou hang com scheduler vivo mascarado pelo ping
  do core (`OPEN_TIMEOUT=0`); teto 3 min sem progresso.
  Watchdog arma incondicionalmente no probe (timeout
  existente de 30 s do DTS) e loga `EN=1`/`EN=0` herdado do
  ABL — conferir essa linha no ramoops ao ler o log.
  Não force-off antes de ~45 s sem aquecimento. Loop: force-off
  no 2º ciclo. Aquecimento forte/cheiro/inchaço/som/artefato:
  force-off imediato. Boot de observação desplugado; plug só
  via medidor depois de sinal de vida, sessão curta, abortar
  desplugando primeiro; parar ≥45 °C (proposta, não medição).
  Charging/KSU/WiFi ficam pra sessão seguinte com log lido.
- Android subiu: fotografar, não abrir app/instalar, copiar
  pstore+dmesg+uname na hora, reportar antes de rebootar.
- Sair e ler imediatamente pelo caminho que o canário provou
  (force-off longo pode matar ramoops — fase 3a decide).
  Copiar pstore pra fora do aparelho com sha256 antes de
  qualquer reboot extra; nunca apagar pstore antes da cópia.
- Rollback confirmado encerra a sessão: v14 normal, uname
  4.9, tela/touch/Wi-Fi/bateria, manager v3.2.0. Se v14 não
  bootar, só Boot v13. Sem TWRP: repetir combo com calma;
  fastboot parado é seguro; não improvisar Odin/download.

## Coleta
`/sys/fs/pstore/` inteiro cru (console/pmsg texto são a
evidência primária; `.enc.z` decodifica na VM), tempos,
bateria início/fim, hash flashado, sintoma, leitor, arquivos
+sha256, foto do tail, rollback, desvios. Vazio também é
resultado se canário passou.

## Não verificado
Identidade, canário, backup novo, medidor, ramoops real,
simplefb no ABL, charging/APSD, WiFi, KSU/manager.
Compilar ≠ bootar: 5.10 nunca bootou.

## Ressalvas da revisão extra (degrau 7)
- DTBO stock: disabled no DTB base não garante disabled após o
  merge do DTBO pelo ABL. Conferir na identidade/primeiro log se
  algum path DSI/LCDB/backlight foi habilitado pelo overlay.
- ION_CMA_HEAP continua ligado (rota pras áreas CMA não-secure;
  secure/qseecom barrados por nome). Desligar é defesa em
  profundidade possível, decisão separada se nada usar.
- KMS/painel NÃO está pronto pra ligar: timings PHY 12nm ausentes,
  LCDB sem gate de setpoint, probe PHY fail-open. Degrau 7 é
  simple-framebuffer apenas.
