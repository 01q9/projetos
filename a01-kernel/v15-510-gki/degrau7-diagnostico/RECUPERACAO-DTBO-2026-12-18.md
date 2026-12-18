# Recuperação dtbo A01 — 2026-12-18 (sem backup da unidade)

Estado: boot = v14-oc, dtbo = neutro sem footer AVB rejeitado pelo ABL
(download mode), sem backup do dtbo stock da unidade SM-A015M.

## Arquivo de volta (rota 1, recomendada)

`dtbo-stock-doador-a015f.img` — 8.388.608 B,
sha256 `d01e60aedd5219881dd7263d434ba8119588f7c7d233eb9c3cdd7b13c9fc6591`.
Cópia byte-idêntica de `degrau1/staging/dtbo/dtbo.img` /
`lineage23-a01/upstream/device_a01q/prebuilt/dtbo.img`.
Dtbo stock assinado SM-A015F build `A015FXXU5BVG2` (CIS/SER):
dt_table magic `d7b7ab1e`, total_size 1.793.003, 9 overlays
(board-id `<0xb 0xf1..0xf9>`, idênticos salvo model/board-id),
trailer Samsung `SignerVer02`, vbmeta embutido SHA256_RSA4096
(flags=0, rollback 0), footer `AVBf`. O `dtb.img` ao lado do doador
é byte-idêntico ao DTB do boot v14 que boota na unidade; mesma
família a01q/SDM439/placa QL1695; 17 painéis e 2 touch dentro dos
overlays, seleção runtime.

**Desconhecido declarado:** equivalência F↔M nunca provada (dtbo da
unidade nunca foi lido); conteúdo da partição `vbmeta` dela
desconhecido (pode pinar hash do dtbo original). Modo de falha
esperado se recusar: download mode de novo, sem dano novo, TWRP
continua a porta. Dtbo sozinho não sobe binário/fuse (isso é BL,
que não se toca). Não tocar em vbmeta junto: v14 bootava com o
vbmeta atual; vbmeta stock flags=0 poderia rejeitar a v14 (AVB NONE).

## Instruções exatas (TWRP, ela flasha por decisão dela)

Antes: bateria >50%, carregador plugado, hash do arquivo conferido
no destino (`sha256sum`), arquivo onde o TWRP enxerga.

1. Sair do download: Volume− + Power ~7–10 s; logo em seguida
   Volume+ + Power pro TWRP (caminho que ela já fez fácil).
2. Backup do estado atual: Backup → Boot + DTBO + VBMeta (se
   listados; se DTBO/VBMeta não aparecerem, parar e mandar foto).
3. Install → Install Image → selecionar `dtbo-stock-doador-a015f.img`.
4. Marcar **somente DTBO**. Se DTBO não estiver na lista: parar,
   foto, não improvisar outra partição.
5. Deslizar pra flashar. Esperado: escrita com sucesso, sem erro
   de tamanho. Sem wipe, sem flashar mais nada junto.
6. Reboot → System. Esperado: logo → aviso bootloader desbloqueado
   → animação LineageOS → Android, touch/brilho/charging normais.
7. Se bootar: backup de verdade já (TWRP boot+dtbo+vbmeta, cópia
   fora do aparelho) antes de qualquer experimento 5.10.

Plano B se cair em download de novo: voltar ao TWRP do mesmo jeito;
conferir arquivo/partição/hash; próxima rota é dtbo de firmware
oficial SM-A015M (última ZTO `A015MUBS5CWI3`, binary 5; dtbo.img.lz4
dentro do AP, baixar via Bifrost/FUS ~3,4 GB, extrair só dtbo);
depois, só com evidência, discutir vbmeta. Último recurso AP stock
+ HOME_CSC via Odin (perde TWRP/v14, pode exigir wipe). Nunca BL,
nunca relock, nunca CSC comum sem aceitar apagar dados.

## Variante AVB-NONE (frente B, NÃO é a volta com v14)

`dtbo-neutro-avbnone.img` — 8.388.608 B,
sha256 `0f3ebfb1194681b4c224f865679ebd002cb5190976d6b0ab92caea8ece5a6bfc`.
Neutro (9 overlays no-op, corpo byte-idêntico) + vbmeta
algorithm=NONE em offset 4096 + hash descriptor `dtbo` verificado +
footer `AVBf`, espelhando a forma do boot v14 aceito nesta unidade
(NONE, sem trailer). Gerador: `gerar-dtbo-neutro-avbnone.py`;
evidência: `README-DTBO-AVBNONE.md`. flags=0 de propósito (flags
só valem no vbmeta de topo).

Incertezas: chain do vbmeta da unidade desconhecida; trailer
SignerVer02 ausente (desnecessário no boot, desconhecido no dtbo).
Validação = teste isolado dela (só dtbo + v14) — mas atenção:
overlays no-op + v14 = sem overlay de placa (painel/touch/charging/
SDHCI; sdhc_1 eMMC disabled na base) → esperado boot incompleto/
tela quebrada mesmo se o ABL aceitar. Serve como par do boot 5.10
degrau 7 depois da recuperação + backup, não como restauração.

Nada flashado por nós, sem SSH no aparelho.
