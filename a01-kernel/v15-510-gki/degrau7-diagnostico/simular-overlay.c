/*
 * Simulacao libfdt do que o ABL faz: fdt_open_into(base) num buffer
 * maior + fdt_overlay_apply(buffer, overlay).
 *
 * Uso: simular-overlay <base.dtb> <overlay.dtbo> [folga_bytes]
 * Saida: ret do apply, magic da base antes/depois, totalsize, model.
 * Exit 0 se apply==0 e magic intacto; 1 caso contrario.
 *
 * Compilar com o libfdt da arvore common-android13-5.10 (ver README).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "libfdt.h"

static void *read_file(const char *path, long *size_out)
{
	FILE *f = fopen(path, "rb");
	void *buf;
	long size;

	if (!f) { perror(path); exit(2); }
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	buf = malloc(size);
	if (fread(buf, 1, size, f) != (size_t)size) {
		fprintf(stderr, "leitura curta: %s\n", path);
		exit(2);
	}
	fclose(f);
	*size_out = size;
	return buf;
}

int main(int argc, char **argv)
{
	long base_size, ov_size;
	void *base, *overlay, *work;
	long slack = 1024 * 1024;
	int ret;
	uint32_t magic_before, magic_after;
	const char *model;
	int len;

	if (argc < 3) {
		fprintf(stderr, "uso: %s <base.dtb> <overlay.dtbo> [folga]\n",
			argv[0]);
		return 2;
	}
	if (argc > 3)
		slack = atol(argv[3]);

	base = read_file(argv[1], &base_size);
	overlay = read_file(argv[2], &ov_size);

	if (fdt_check_header(base) != 0) {
		printf("base invalida (fdt_check_header)\n");
		return 2;
	}
	if (fdt_check_header(overlay) != 0) {
		printf("overlay invalido (fdt_check_header)\n");
		return 2;
	}

	work = malloc(base_size + ov_size + slack);
	ret = fdt_open_into(base, work, base_size + ov_size + slack);
	if (ret != 0) {
		printf("fdt_open_into falhou: %d (%s)\n", ret,
		       fdt_strerror(ret));
		return 2;
	}

	magic_before = fdt_magic(work);
	ret = fdt_overlay_apply(work, overlay);
	magic_after = fdt_magic(work);

	printf("base=%s (%ld B) overlay=%s (%ld B) folga=%ld\n",
	       argv[1], base_size, argv[2], ov_size, slack);
	printf("fdt_overlay_apply ret=%d (%s)\n", ret,
	       ret ? fdt_strerror(ret) : "ok");
	printf("magic antes=0x%08x depois=0x%08x %s\n", magic_before,
	       magic_after,
	       magic_after == FDT_MAGIC ? "INTACTO" : "APAGADO/CORROMPIDO");
	if (magic_after == FDT_MAGIC) {
		printf("totalsize depois=%u\n", fdt_totalsize(work));
		model = fdt_getprop(work, 0, "model", &len);
		if (model)
			printf("model da base depois=%.*s\n", len, model);
		printf("fdt_check_header depois=%d\n",
		       fdt_check_header(work));
	}

	return (ret == 0 && magic_after == FDT_MAGIC) ? 0 : 1;
}
