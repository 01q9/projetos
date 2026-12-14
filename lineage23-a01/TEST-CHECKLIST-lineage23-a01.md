# Test checklist — LineageOS 23 unofficial, Galaxy A01 SM-A015M (a01q)

Helper report, 2026-12-13. Nada buildado/flashado/testado em aparelho.
Base atual conhecida: LineageOS 22 unofficial (Android 15), kernel v13-clean-ksu-modern
(4.9.227, KernelSU-Next v3.2.0-legacy/driver 33129, manager v3.2.0), TWRP 3.7.0_12-smiley,
disco descriptografado, WiFi-only (gaveta SIM danificada, sem dados móveis),
2 GB RAM, SDM439/Adreno 505. Backup TWRP prism/boot/recovery/data no SD.

Regra de ouro (skill legacy_android_kernel_userspace): rollback primeiro, um degrau
por vez, registrar o primeiro passo que falha — não veredito geral. Um boot não é
prova (v7 bootou e regrediu pra fastbt01 em uso comum).

## 0. Pré-flash (obrigatório, riscos antes)
- [ ] Bateria >50% + carregador plugado. Nunca flashar/restorar abaixo disso.
- [ ] Backup TWRP atual confirmado no SD (prism/boot/recovery/data) + idealmente
      boot-v13-bom (só Boot) se o roteiro pós-boot v13 já foi feito; conferir onde
      o backup realmente caiu antes de confiar nele.
- [ ] Cópia fora do aparelho: ROM 22 atual + boot v13 + TWRP img (GitHub/pendrive).
- [ ] Hash SHA-256 do zip da 23 conferido no SD (não só na VM); nome/tamanho batem.
- [ ] Plano de resgate no papel: force off Vol-+Power 10s; rcvr3 = Vol++Power
      (solta Power no logo, mantém Vol+), storage = SD; kernel-only = restaurar só
      boot; falha total = prism/boot/recovery/data (data sobrescreve dados novos);
      Format Data + restore total = último recurso; dwn + odin4 de outro host =
      fallback sem TWRP (odin4 no próprio A01 não resgata o A01).
- [ ] Confirmar o que o zip flashea (system/vendor/boot/dtbo/vbmeta?) e se exige
      Format Data / vendor específico / firmware base. Dirty flash 22→23 NÃO assumir.
- [ ] Sem Magisk patch em kernel com KernelSU embutido; manager pareado exato
      anotado antes (v13 = manager v3.2.0, nunca aceitar upgrade v3.4.2).
- [ ] GApps/microG: decidir antes (microG atual; Play Integrity teto baixo,
      não é critério de passa/falha).

## 1. Flash
- [ ] Um zip por vez, sem empilhar kernel/módulo/GApps no mesmo flash.
- [ ] Registrar: arquivo exato, hash, wipe feito (cache/dalvik/data/format),
      mensagens do TWRP (foto se erro), tempo até reboot.

## 2. Primeiro boot (sequência exata importa)
Anotar onde para, nesta ordem:
- [ ] Logo Samsung → aviso vermelho → aviso power → animação Lineage → setup/home.
- [ ] fastbt01 antes do Android = bootloader/packaging/kernel precoce: parar,
      não testar wipe/módulo/app; restaurar só boot do SD e reportar sequência.
- [ ] Bootloop na animação >10 min = init/HAL/SELinux: coletar logcat se adb
      responder, senão foto + tempo; voltar pelo rcvr3.
- [ ] Chegou na home: foto de "Sobre o telefone" (versão Android/Lineage,
      patch, kernel, build) antes de qualquer ajuste.

## 3. Hardware básico (ordem fixa, primeiro que falhar para a fila)
- [ ] Touch + brilho + rotação; botões físicos; vibração.
- [ ] Wi-Fi conecta e navega (PRONTO_WLAN é o histórico frágil: v2-v4 sem Wi-Fi).
- [ ] Bluetooth liga/pareia (funcionava na 22).
- [ ] Áudio: alto-falante, fone, microfone (gravar 5s e ouvir).
- [ ] Câmera traseira/frontal foto+vídeo; lanterna.
- [ ] Sensores: proximidade, acelerômetro, luz (app de sensores ou *#0*# se houver).
- [ ] USB: carga, MTP/adb no PC ou OTG (teclado/SD já provados na 22), adb devices.
- [ ] SD card monta e lê/escreve; armazenamento interno ok.
- [ ] GPS fix (WiFi-only, sem SIM: fix pode demorar, não é falha automática).
- [ ] RIL/modem: baseband já era Unknown na 22 e SIM não funciona — registrar
      estado, NÃO contar como regressão da 23 sem evidência nova.

## 4. Sistema / userspace
- [ ] SELinux enforcing ou permissive? (registrar; permissive = dívida, não passa limpo)
- [ ] Root: manager pareado mostra Working; `su -c id` uid=0; tsu no Termux.
      Se módulos/Zygisk não subirem: suspeitar ksud/init.rc (já instável na 22),
      testar sequência manual post-fs-data/services/boot-completed antes de rebuild.
      Reativar módulos um por vez; PlayIntegrityFix fora da escada.
- [ ] USER_NS: `unshare --user --map-root-user sh -c 'id'` → uid=0 (herança v13;
      se a 23 trocar kernel/config, é aqui que quebra).
- [ ] Termux abre, sshd sobe manual, Tailscale conecta, SSH da VM entra.
- [ ] RAM/fluidez 2 GB: abrir Ajustes+Termux+Firefox sem reboot por pressão
      (histórico: XFCE+VNC+Firefox derrubou). VNC só se precisar, nunca empilhar.
- [ ] Bateria: dreno em repouso 1h + carga normal; aquecimento em uso leve.

## 5. Uso sustentado (o degrau que a v7 não passou)
- [ ] Reboot normal completo 1x (sem rcvr3/fastbt01) e volta pra home.
- [ ] YouTube/vídeo 15-30 min (foi o gatilho do regresso v7) sem reboot espontâneo.
- [ ] Uso comum algumas horas: Wi-Fi ligado, tela liga/desliga, apps abrem.
- [ ] Segundo reboot + overnight em repouso sem cair pra fastbt01.
- Só depois disso chamar de "funciona"; antes é "bootou uma vez".

## 6. Regressões conhecidas pra vigiar
- Wi-Fi morto (PRONTO_WLAN ausente/módulo), touch morto, baseband Unknown
  (pré-existente), ksud não injeta no boot, audit flood/Widevine crash-loop
  (ruído de vendor na 22, não confundir com falha da 23), barra/canvas errado,
  câmera HAL antiga vs Android 16, eBPF/BPF faltando no kernel 4.9 (Android novo
  em kernel velho costuma exigir backport — se bootar sem, registrar o que quebrou).

## 7. Rollback (se qualquer degrau falhar feio)
1. rcvr3, storage SD, carregador plugado, bateria >50%.
2. Só kernel/boot quebrou: restaurar só boot do backup.
3. ROM inteira quebrou: restaurar prism/boot/recovery/data (data sobrescreve).
4. Último recurso: Format Data + restore total; sem TWRP: dwn + odin4 de outro
   host com firmware exato SM-A015M.
5. Confirmar volta: home da 22, Wi-Fi, manager v3.2.0 Working, SSH/Tailscale.

## Registro por tentativa (tabela)
| Data/hora | Arquivo+hash | Wipe | Parou onde | 1º passo falho | Log/foto | Rollback usado |
|---|---|---|---|---|---|---|

## Não verificado
Nenhuma build Lineage 23 pra a01q foi localizada/testada por este helper;
busca web não achou porte 23 pro A01 (só GSI antigos e 22 unofficial da Lizi).
Checklist é preparação de teste, não evidência de que a ROM exista ou boote.
