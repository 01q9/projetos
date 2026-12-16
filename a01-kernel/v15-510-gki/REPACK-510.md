# Repack boot.img 5.10 degrau 0 — método v13/v14 reaproveitado

Preparação somente: nada compilado, nada empacotado com Image real/falsa,
nada flashado, aparelho intocado. Script: `repack-510.py` (nesta pasta).
Saída prevista: `boot-a01q-v15-510-gki-degrau0.img`.

## Fontes encontradas na VM

- `~/workspace/a01-kernel-v13-clean-ksu-modern/repack-v13.py`
- `~/workspace/a01-kernel-v14-oc/repack-v14.py` — idêntico ao v13 exceto
  3 linhas de caminho (ORIG/KERN/OUT). Python puro (`struct`+`hashlib`);
  **sem mkbootimg, sem avbtool** (não estão no PATH da VM).
- `~/workspace/a01-kernel-v13-clean-ksu-modern/boot-a01q-v13-clean-ksu-modern.img`
  — 67.108.864 B, sha256 `f453dc6163cf2b74b6248ff359ba21aafc119e795d75fefa796b1704641d32fc`
- `~/workspace/a01-kernel-v14-oc/boot-a01q-v14-oc.img`
  — 67.108.864 B, sha256 `ff2fd20e9977a0c58c2ff04c63a3c3747a769f8600033650651d1f4d3c0dd8cc`
  (cópias idênticas em `flashable/boot.img` de cada pasta).
- O doador original do v13, `~/workspace/a01-kernel/boot.img`, **não existe
  mais na VM** (kernels antigos removidos em 2026-12-14). Não há ramdisk/DTB
  soltos: vivem embutidos nos boot.img acima. O v14 é o doador vivo — e é
  seguro: ramdisk e DTB dele são byte-idênticos aos do v13 (sha256 abaixo).

## Como o repack v13/v14 funciona (lido, não executado)

Cadeia: v13 pegou ramdisk/DTB/AVB do boot.img original e trocou o kernel
pelo `Image.gz` novo; v14 fez o mesmo usando o boot.img do v13 como doador.
Ou seja, só o blob do kernel muda; todo o resto é herdado.

1. **Header v2**: copia a primeira página (2048 B) do doador inteira —
   magic `ANDROID!`, endereços (kernel `0x80008000`, ramdisk `0x82000000`,
   tags `0x81e00000`, dtb `0x181f00000`), `page_size=2048`,
   `header_version=2`, `os_version=0x1e00018b`, `name=msm8937`, cmdline e
   extra_cmdline (vazia), `header_size=1660`, `dtb_size`. Remenda só:
   - `kernel_size` (offset 8) = tamanho do kernel novo;
   - `id` (offset 576, 32 B) = SHA1 de kernel, ramdisk, second vazio e DTB,
     cada blob seguido do seu tamanho em u32 little-endian, + 12 zeros.
     (Recovery_dtbo não entra no SHA1 — desvio do mkbootimg canônico, mas é
     o método que bootou no v13/v14; `recovery_dtbo_size=0` e
     `second_size=0` no doador. Não "consertar": uma variável por vez.)
2. **Corpo**: header (1 página) + kernel + ramdisk do doador + DTB do
   doador, cada blob com padding de zeros até múltiplo de 2048.
   - Kernel embutido é **Image.gz** (gzip `1f8b`), não Image crua:
     v13 = 13.447.964 B, v14 = 13.448.416 B.
   - Ramdisk: 1.709.399 B, gzip, sha256
     `8f3eba44bd974bf06b4d4b7ac4b38188c28fabebeb747f0fb5faeadf6e0ff25e`
   - DTB: 608.913 B, magic `d00dfeed`, sha256
     `c344b543abd310fdf72d5067d5e2cf68c5d02bce60152e0c0311256744ad4a75`
   - Cmdline herdada: `console=null androidboot.console=ttyMSM0
     androidboot.hardware=qcom user_debug=30 msm_rtb.filter=0x237
     ehci-hcd.park=3 androidboot.bootdevice=7824900.sdhci
     lpm_levels.sleep_disabled=1 androidboot.usbconfigfs=true
     loop.max_part=7 printk.devkmsg=on androidboot.selinux=permissive`
3. **AVB**: footer de 64 B (`AVBf`, big-endian) lido do fim do doador pra
   localizar o vbmeta (704 B, `AVB0`, avbtool 1.3.0, **não assinado**:
   `algorithm=0`/NONE, `auth_size=0` — por isso remendar descriptor não
   quebra assinatura nenhuma). No hash descriptor da partição `boot`
   (offset fixo 256 no vbmeta, tag 2, sha256, salt/digest de 32 B):
   - `image_size` (desc+16) = tamanho do corpo novo;
   - `salt` = `sha256(kernel)` (determinístico, não aleatório como o
     avbtool faria);
   - `digest` = `sha256(salt + corpo)`.
   Saída = corpo + vbmeta + zeros até 64 MiB − 64 + footer `AVBf` novo
   (major/minor do doador; `original_image_size` e `vbmeta_offset` =
   tamanho do corpo). Final: exatamente 67.108.864 B.
   No v13/v14 o corpo tinha 15.771.648 B (kernel gz ~13,4 MB + ramdisk
   1,7 MB + DTB 0,6 MB + header).

## O que o `repack-510.py` reaproveita e o que é novo

Reaproveitado sem mudança de formato: doador v14, header herdado com os
mesmos 2 remendos, ordem/padding dos blobs, SHA1 do id, remendo AVB
(salt/digest/footer), tamanho final 64 MiB.

Novo (só embalagem/validação):
- CLI com argumentos (`IMAGE[.gz]`, `--donor`, `--out`, `--dry-run`,
  `--no-gzip`, `--force`) em vez de caminhos hardcoded.
- Aceita Image arm64 crua (magic `ARM\x64` no offset 56) e gzipa
  deterministicamente (mtime=0) pro formato Image.gz provado no ABL;
  Image.gz entra como está (confere magic arm64 do conteúdo). `--no-gzip`
  embute crua — não provado.
- Falha alto (exit ≠ 0, sem saída parcial) se: Image inexistente/vazia/
  sem magic; doador errado (magic, page, v2, name, second/recovery_dtbo
  ≠ 0, vbmeta assinado, descriptor inesperado); kernel estourando o
  orçamento da partição (máx. p/ este doador: 64.785.664 B de kernel
  embutido com padding ≈ 61,78 MiB); saída já existente sem `--force`.
- Auto-verificação em memória antes de gravar (header v2, cmdline igual
  à do doador, id, footer, salt/digest AVB) e sha256 impresso.
- Escrita via arquivo temporário + rename.

Testado nesta preparação: só `python3 -m py_compile`, `--help` e
`--dry-run` sem Image (valida o doador). **Nenhum empacotamento executado**,
nem com Image falsa.

Uso futuro (quando existir Image 5.10 de verdade):
`python3 repack-510.py <Image|Image.gz>` →
`boot-a01q-v15-510-gki-degrau0.img` nesta pasta.

## Riscos e rollback

- **Esperado não bootar**: DTB/DTBO stock têm bindings downstream do 4.9
  (`qcom,gcc-sdm439`, pinctrl/rpm downstream etc.) que não casam com
  5.10 ACK/mainline; sem cola de SoC (clocks/pinctrl/DTS) o kernel morre
  cedo — logo da Samsung (bootloader) ou queda pro fastboot, sintoma
  igual ao loop v7–v10. É artefato de degrau 0 / teste de isolamento,
  não kernel utilizável. Ramdisk/cmdline herdados também pressupõem o
  mundo 4.9 (init, módulos .ko antigos, SELinux permissive).
- Watchdog sem pet pode estacionar em fastboot (~12 s) — não confundir
  com "quase bootou". Marco real seria pstore/ramoops ou USB enumerando.
- **Flash proibido** sem backup TWRP novo fora do SD formatado
  (2026-12-14), bateria >50% com carregador, e ordem explícita da Lizi.
- Rollback: Volume− + Power 10 s, rcvr3 (TWRP), restore **só Boot** do
  v13/v14 (img na VM e nas releases do GitHub; v14 também em
  `/sdcard/kernels` no aparelho). Nunca Magisk. Manager KernelSU v3.2.0
  continua sendo o par dos kernels 4.9.
