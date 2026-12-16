# Degrau 3 — decisão dtbo/vbmeta pro 1º boot (preparado, NÃO executado)

**Decisão: no 1º boot flashar SÓ o `boot`.** dtbo, vbmeta, prism e
optics ficam stock, intocados.

## Por quê
- O DTB novo (samsung-a01q.dtb) não tem `__symbols__`; os fixups dos
  9 overlays stock do dtbo vão falhar. O comportamento do ABL diante
  disso é desconhecido — e é informação: se ele aborta, cai pra
  fastboot/logo e o ramoops/roteiro dizem onde parou; se ele segue
  sem overlay, o kernel sobe com o DTB nosso puro, que é o que
  queremos provar.
- Mexer em dtbo/vbmeta no mesmo experimento mistura variáveis: se
  não bootar, não dá pra saber se foi kernel, overlay ou AVB.
- Rollback fica trivial: restore só do boot v13/v14 no TWRP.

## Proibido (não fazer)
- Zerar/apagar dtbo. Regenerar vbmeta. Usar DTB stock com kernel
  5.10. Adicionar `__symbols__` fake pra overlay stock "passar".
- Flashar qualquer coisa sem: backup TWRP novo fora do SD formatado
  (incl. leitura/backup de dtbo+vbmeta), bateria >50%, carregador,
  ordem explícita da Lizi, canário pstore no v14 antes
  (CANARIO-PSTORE-V14.md), identidade da unidade lida no 4.9
  (painel/touch/board-id), hashes conferidos no aparelho.

## Se o ABL abortar no overlay (2º experimento, separado)
Dtbo neutro com 9 overlays no-op (mesmos board-ids, sem fixup),
mantendo vbmeta stock. Só depois de registrar o resultado do 1º.

## Estado
Nada flashado, aparelho intocado, sem SSH. Documento de decisão.
