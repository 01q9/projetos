# a01-kernel-510-gki

Port por diversão de kernel 5.10 (base ACK android13-5.10, monolítico,
sem KMI/GKI estrito) pro Samsung Galaxy A01 SM-A015M (a01q, SDM439).

- `PLANO-510.md` — viabilidade, plano em degraus, degrau 0 e 1 executados.
- `a01q-510-degrau0.fragment` / `a01q-510-degrau1.fragment` — config.
- `degrau1/0001-degrau1-cola-sdm439.patch` — cola do SoC sobre a ACK
  `android13-5.10-lts` @ `3a8c2a13` (5.10.276): GCC, RPMCC, RPMPD,
  regulators, pinctrl, watchdog, TSENS, DTS novo.
- `degrau1/RELATORIO-DEGRAU1.md` — o que compilou, hashes, limites.
- `degrau1/dts/` — msm8937.dtsi, sdm439.dtsi, samsung-a01q.dts.
- `repack-510.py` / `repack-510-degrau1.py` — boot.img header v2/AVB.
- Pesquisas: `DEGRAU1-*.md`, `DEGRAU-*.md`.

Estado: degrau 1 compilou (Image+DTB EXIT=0), boot.img local com DTB
novo. **Não testado no aparelho, esperado ainda não bootar até init.**
Flash só com backup TWRP novo fora do SD formatado, bateria >50% e
ordem explícita da Lizi. Rollback: boot v13/v14 das releases.
