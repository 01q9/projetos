# A01 kernel v15 GPU OC — pesquisa (não buildado, inviável sem inventar OPP)

Data: 2026-12-14. Pedido: v14-oc + overclock GPU Adreno 505, só OPPs
existentes, nenhuma voltagem inventada.

## Veredito: não há o que desbloquear
Diferente da CPU (userspace capava em 1.7088/1.1712 abaixo dos OPPs
existentes 2.016/1.4592), a GPU já roda no teto máximo existente:

- Aparelho real (SSH, leitura): `gpu_available_frequencies` =
  650/560/510/400/320 MHz, `max_gpuclk` = 650000000, devfreq
  `max_freq` = 650000000, governor msm-adreno-tz. Nenhum cap de
  userspace abaixo do topo. Chip é speed-bin 0 (o melhor bin).
- DTB stock no boot.img (SDM439, 2º FDT): bins de GPU
  bin0 topo 650 MHz, bin1 560, bin2 510, bin3 320. Nenhum OPP >650.
- Clock driver `drivers/clk/msm/clock-gcc-8952.c`:
  `ftbl_gcc_oxili_gfx3d_clk_sdm439` termina em 650 MHz
  (gpll3 1.3 GHz /1); fmax por corner: LOWER 320, LOW 400,
  NOMINAL 510, NOM_PLUS 560, HIGH 650. Não existe corner acima
  de VDD_DIG_HIGH pra GPU.

Acima de 650 MHz exigiria entrada nova na tabela de clock + fmax
além do corner HIGH = voltagem/caracterização inventada, fora do
combinado (mesmo motivo de recusar CPU 3 GHz). Não buildado,
nada publicado, v14-oc continua a atual.

## Alternativa sem kernel (não é OC)
Travar o piso via devfreq (`min_freq=650000000` em
/sys/class/devfreq/1c00000.qcom,kgsl-3d0) força 650 MHz sempre:
ganho só em benchmark curto, custo calor/bateria, governor já
sobe pro topo sob carga. Reversível escrevendo 320000000 de volta.
