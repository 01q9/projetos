// SPDX-License-Identifier: GPL-2.0
/*
 * ion_msm_compat.c -- Degrau 5 (compilado na VM, NAO TESTADO EM APARELHO)
 *
 * Shim de ABI legada MSM (downstream 4.9, handle-based) sobre o ION
 * ABI v2 da ACK android13-5.10 (fd-based). Ver RELATORIO.md ao lado.
 *
 * Integracao pretendida (patch futuro em drivers/staging/android/ion/):
 *   - este arquivo entra no Makefile junto de ion.o (obj-$(CONFIG_ION));
 *   - ion.c: ion_fops ganha .open/.release daqui e o unlocked_ioctl
 *     desvia pra ion_msm_compat_ioctl() quando o cmd e legado, senao
 *     segue o ion_ioctl() v2 existente (ALLOC 24B/HEAP_QUERY/ABI_VERSION);
 *   - ion.c: .compat_ioctl deixa de ser compat_ptr_ioctl e passa a ser
 *     ion_msm_compat_compat_ioctl() daqui (trata struct 32-bit legada e
 *     repassa o resto pro caminho normal -- a struct v2 tem layout fixo
 *     __u64/__u32, igual em 32 e 64 bits).
 *
 * Degrau 7 (auditoria pre-build): fail-closed pra tudo que promete
 * protecao que nao existe aqui -- heap secure/CP/QSECOM, flag
 * ION_FLAG_SECURE/CP_* e PREFETCH/DRAIN retornam -EOPNOTSUPP em vez
 * de cair pro heap system fingindo sucesso. NAO resolver heap secure
 * por nome CMA: isso entregaria memoria "secure" mapeavel por
 * qualquer chamador, sem SCM/hyp por tras. So volta quando houver
 * caminho TZ real.
 */

#include <linux/compat.h>
#include <linux/dma-buf.h>
#include <linux/err.h>
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/idr.h>
#include <linux/ion.h>
#include <linux/log2.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/uaccess.h>

/* ------------------------------------------------------------------ */
/* ABI legada (copiada de include/uapi/linux/{ion,msm_ion}.h do 4.9)  */
/* Nomes com prefixo legacy_ pra nao colidir com o uapi da ACK.       */
/* ------------------------------------------------------------------ */

struct legacy_ion_allocation_data {	/* 32 B em 64-bit */
	size_t len;
	size_t align;
	unsigned int heap_id_mask;
	unsigned int flags;
	int handle;
};

struct compat_legacy_ion_allocation_data {	/* 20 B em 32-bit */
	compat_size_t len;
	compat_size_t align;
	compat_uint_t heap_id_mask;
	compat_uint_t flags;
	compat_int_t handle;
};

struct legacy_ion_fd_data {		/* 8 B, igual 32/64 */
	int handle;
	int fd;
};

struct legacy_ion_handle_data {		/* 4 B */
	int handle;
};

struct legacy_ion_custom_data {		/* 16 B em 64-bit */
	unsigned int cmd;
	unsigned long arg;
};

struct compat_legacy_ion_custom_data {	/* 8 B em 32-bit */
	compat_uint_t cmd;
	compat_ulong_t arg;
};

struct legacy_ion_flush_data {		/* 24 B em 64-bit */
	int handle;
	int fd;
	void *vaddr;
	unsigned int offset;
	unsigned int length;
};

struct compat_legacy_ion_flush_data {	/* 20 B em 32-bit */
	compat_int_t handle;
	compat_int_t fd;
	compat_uptr_t vaddr;
	compat_uint_t offset;
	compat_uint_t length;
};

#define LEGACY_ION_IOC_MAGIC	'I'
#define LEGACY_ION_IOC_ALLOC	_IOWR(LEGACY_ION_IOC_MAGIC, 0, \
				      struct legacy_ion_allocation_data)
#define COMPAT_LEGACY_ION_IOC_ALLOC _IOWR(LEGACY_ION_IOC_MAGIC, 0, \
				      struct compat_legacy_ion_allocation_data)
#define LEGACY_ION_IOC_FREE	_IOWR(LEGACY_ION_IOC_MAGIC, 1, \
				      struct legacy_ion_handle_data)
#define LEGACY_ION_IOC_MAP	_IOWR(LEGACY_ION_IOC_MAGIC, 2, \
				      struct legacy_ion_fd_data)
#define LEGACY_ION_IOC_SHARE	_IOWR(LEGACY_ION_IOC_MAGIC, 4, \
				      struct legacy_ion_fd_data)
#define LEGACY_ION_IOC_IMPORT	_IOWR(LEGACY_ION_IOC_MAGIC, 5, \
				      struct legacy_ion_fd_data)
#define LEGACY_ION_IOC_CUSTOM	_IOWR(LEGACY_ION_IOC_MAGIC, 6, \
				      struct legacy_ion_custom_data)
#define COMPAT_LEGACY_ION_IOC_CUSTOM _IOWR(LEGACY_ION_IOC_MAGIC, 6, \
				      struct compat_legacy_ion_custom_data)
#define LEGACY_ION_IOC_SYNC	_IOWR(LEGACY_ION_IOC_MAGIC, 7, \
				      struct legacy_ion_fd_data)

/* CUSTOM MSM: magic 'M', tambem aceitos direto no /dev/ion (o ion.c
 * do 4.9 despachava CLEAN/INV/CLEAN_INV sem passar pelo CUSTOM). */
#define LEGACY_MSM_MAGIC	'M'
#define LEGACY_ION_IOC_CLEAN_CACHES	_IOWR(LEGACY_MSM_MAGIC, 0, \
					      struct legacy_ion_flush_data)
#define LEGACY_ION_IOC_INV_CACHES	_IOWR(LEGACY_MSM_MAGIC, 1, \
					      struct legacy_ion_flush_data)
#define LEGACY_ION_IOC_CLEAN_INV_CACHES	_IOWR(LEGACY_MSM_MAGIC, 2, \
					      struct legacy_ion_flush_data)
#define COMPAT_LEGACY_ION_IOC_CLEAN_CACHES \
	_IOWR(LEGACY_MSM_MAGIC, 0, struct compat_legacy_ion_flush_data)
#define COMPAT_LEGACY_ION_IOC_INV_CACHES \
	_IOWR(LEGACY_MSM_MAGIC, 1, struct compat_legacy_ion_flush_data)
#define COMPAT_LEGACY_ION_IOC_CLEAN_INV_CACHES \
	_IOWR(LEGACY_MSM_MAGIC, 2, struct compat_legacy_ion_flush_data)
/* PREFETCH/DRAIN: struct ion_prefetch_data (32 B / 16 B compat).
 * Nao definimos a struct: pool seguro nao existe, entao o shim
 * responde -EOPNOTSUPP sem olhar o conteudo (fail-closed, degrau 7;
 * antes fingia sucesso). So o numero importa, e ele e montado a mao
 * pra nao depender de sizeof. */
#define LEGACY_ION_IOC_PREFETCH		_IOWR(LEGACY_MSM_MAGIC, 3, char[32])
#define LEGACY_ION_IOC_DRAIN		_IOWR(LEGACY_MSM_MAGIC, 4, char[32])
#define COMPAT_LEGACY_ION_IOC_PREFETCH	_IOWR(LEGACY_MSM_MAGIC, 3, char[16])
#define COMPAT_LEGACY_ION_IOC_DRAIN	_IOWR(LEGACY_MSM_MAGIC, 4, char[16])

/* ids legados MSM (enum ion_heap_ids do msm_ion.h 4.9) */
#define LEGACY_HEAP_CP_MM	8
#define LEGACY_HEAP_SECURE	9
#define LEGACY_HEAP_SECURE_DISPLAY 10
#define LEGACY_HEAP_CP_MFC	12
#define LEGACY_HEAP_SPSS	13
#define LEGACY_HEAP_SECURE_CARVEOUT 14
#define LEGACY_HEAP_CP_WB	16
#define LEGACY_HEAP_QSECOM_TA	19
#define LEGACY_HEAP_CAMERA	20
#define LEGACY_HEAP_SYSTEM_CONTIG 21
#define LEGACY_HEAP_ADSP	22
#define LEGACY_HEAP_PIL1	23
#define LEGACY_HEAP_SF		24
#define LEGACY_HEAP_SYSTEM	25
#define LEGACY_HEAP_PIL2	26
#define LEGACY_HEAP_QSECOM	27
#define LEGACY_HEAP_AUDIO	28
#define LEGACY_HEAP_MM_FIRMWARE	29

/* flags legadas que importam aqui */
#define LEGACY_ION_FLAG_CACHED		1
#define LEGACY_ION_FLAG_CACHED_NEEDS_SYNC 2
#define LEGACY_ION_FLAG_POOL_FORCE_ALLOC (1U << 16)
#define LEGACY_ION_FLAG_SECURE		(1U << 31)

/*
 * Flags aceitas: CACHED/CACHED_NEEDS_SYNC (semantica de cache que o
 * shim mantem) e POOL_FORCE_ALLOC (so desempenho; buffer continua
 * valido sem ele). Qualquer outra -- CP_* (bits 17-27, 29, 30),
 * ALLOW_NON_CONTIG (28, modificador de heap secure), SECURE (31) ou
 * bit desconhecido -- promete protecao/semantica que nao existe
 * aqui: -EOPNOTSUPP, nunca ignorar em silencio.
 */
#define LEGACY_ION_FLAGS_ALLOWED \
	(LEGACY_ION_FLAG_CACHED | LEGACY_ION_FLAG_CACHED_NEEDS_SYNC | \
	 LEGACY_ION_FLAG_POOL_FORCE_ALLOC)

/*
 * Heaps legados que exigem TZ/CP/QSECOM de verdade. Pedir qualquer
 * um deles (mesmo junto de SYSTEM como "fallback") e -EOPNOTSUPP:
 * entregar system/CMA mapeavel como se fosse secure e exatamente o
 * fail-open que o degrau 7 fecha. Bit 31 e o reservado do
 * ION_FLAG_SECURE na mascara.
 */
#define LEGACY_HEAP_SECURE_MASK \
	((1U << LEGACY_HEAP_CP_MM) | (1U << LEGACY_HEAP_SECURE) | \
	 (1U << LEGACY_HEAP_SECURE_DISPLAY) | (1U << LEGACY_HEAP_CP_MFC) | \
	 (1U << LEGACY_HEAP_SPSS) | (1U << LEGACY_HEAP_SECURE_CARVEOUT) | \
	 (1U << LEGACY_HEAP_CP_WB) | (1U << LEGACY_HEAP_QSECOM_TA) | \
	 (1U << LEGACY_HEAP_QSECOM) | (1U << 31))

/* Heaps legados sem equivalente, traduzidos pro system (degrau 5).
 * Nenhum promete protecao; system_contig nao garante contiguidade. */
#define LEGACY_HEAP_SYSTEM_FALLBACK_MASK \
	((1U << LEGACY_HEAP_SYSTEM) | (1U << LEGACY_HEAP_CAMERA) | \
	 (1U << LEGACY_HEAP_SYSTEM_CONTIG) | (1U << LEGACY_HEAP_ADSP) | \
	 (1U << LEGACY_HEAP_PIL1) | (1U << LEGACY_HEAP_SF) | \
	 (1U << LEGACY_HEAP_PIL2) | (1U << LEGACY_HEAP_AUDIO) | \
	 (1U << LEGACY_HEAP_MM_FIRMWARE))

/*
 * Teto de user_refs por handle: IMPORT repetido do mesmo fd soma
 * ref sem limite no desenho original e estouraria o int. 1024 e
 * ordens de magnitude acima do uso real (gralloc importa poucas
 * vezes); acima disso, -EOVERFLOW.
 */
#define ION_MSM_MAX_USER_REFS	1024

/* ------------------------------------------------------------------ */
/* Estado por arquivo aberto (= "client" do modelo antigo)            */
/* ------------------------------------------------------------------ */

struct ion_msm_entry {
	struct dma_buf *dmabuf;	/* ref segurada pela entrada */
	int user_refs;		/* ALLOC/IMPORT somam, FREE subtrai */
};

struct ion_msm_client {
	struct mutex lock;
	struct idr handles;	/* int (>0) -> struct ion_msm_entry * */
};

int ion_msm_compat_open(struct inode *inode, struct file *filp)
{
	struct ion_msm_client *client;

	client = kzalloc(sizeof(*client), GFP_KERNEL);
	if (!client)
		return -ENOMEM;
	mutex_init(&client->lock);
	idr_init(&client->handles);
	filp->private_data = client;
	return 0;
}

int ion_msm_compat_release(struct inode *inode, struct file *filp)
{
	struct ion_msm_client *client = filp->private_data;
	struct ion_msm_entry *entry;
	int id;

	/* fechar o /dev/ion solta todos os handles, igual ao
	 * ion_client_destroy() do 4.9. Buffers com fd aberto em outro
	 * lugar sobrevivem pela ref do fd. */
	idr_for_each_entry(&client->handles, entry, id) {
		dma_buf_put(entry->dmabuf);
		kfree(entry);
	}
	idr_destroy(&client->handles);
	kfree(client);
	filp->private_data = NULL;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Traducao de mascara legada -> mascara ACK (system = bit 0)         */
/* ------------------------------------------------------------------ */

/*
 * Traducao fail-closed (degrau 7). Retorna 0 e preenche *mask_out,
 * ou erro negativo:
 *   -EOPNOTSUPP: mascara pede heap secure/CP/QSECOM (mesmo junto de
 *     SYSTEM). Nao existe SCM/hyp/QSECOM aqui; entregar system ou
 *     CMA mapeavel fingindo protecao e o fail-open fechado aqui.
 *     Quem chamava com fallback precisa rechamar sem o bit secure
 *     pra degradar de forma explicita (ex.: Widevine L3).
 *   -ENODEV: mascara 0 ou so com bits desconhecidos. E a semantica
 *     do 4.9 (nenhum heap casa -> -ENODEV); antes o shim caia pro
 *     system e alocava. Bit desconhecido ao lado de bit conhecido
 *     continua ignorado, igual ao 4.9.
 * Mascara toda-1 mantem a convencao do 4.9 (system), checada antes
 * do bit secure porque ali ela nao significa pedido de secure.
 */
static int ion_msm_translate_mask(unsigned int legacy_mask,
				  unsigned int *mask_out)
{
	if (legacy_mask == 0xFFFFFFFFU) {
		*mask_out = ION_HEAP_SYSTEM;
		return 0;
	}

	if (legacy_mask & LEGACY_HEAP_SECURE_MASK) {
		pr_warn_ratelimited("ion_msm_compat: heap secure/CP/QSECOM legado sem suporte (mascara %#x)\n",
				    legacy_mask);
		return -EOPNOTSUPP;
	}

	if (!(legacy_mask & LEGACY_HEAP_SYSTEM_FALLBACK_MASK)) {
		pr_warn_ratelimited("ion_msm_compat: mascara legada %#x sem heap conhecido\n",
				    legacy_mask);
		return -ENODEV;
	}

	*mask_out = ION_HEAP_SYSTEM;
	return 0;
}

/* ------------------------------------------------------------------ */
/* Operacoes                                                          */
/* ------------------------------------------------------------------ */

static int ion_msm_add_handle(struct ion_msm_client *client,
			      struct dma_buf *dmabuf)
{
	struct ion_msm_entry *entry;
	int id;

	entry = kzalloc(sizeof(*entry), GFP_KERNEL);
	if (!entry)
		return -ENOMEM;
	entry->dmabuf = dmabuf;
	entry->user_refs = 1;

	mutex_lock(&client->lock);
	/* handle tem que ser > 0: o flush MSM usa handle>0 pra decidir
	 * entre handle e fd. */
	id = idr_alloc(&client->handles, entry, 1, 0, GFP_KERNEL);
	mutex_unlock(&client->lock);
	if (id < 0)
		kfree(entry);
	return id;
}

static long ion_msm_alloc(struct ion_msm_client *client, size_t len,
			  size_t align, unsigned int legacy_mask,
			  unsigned int legacy_flags, int *handle_out)
{
	struct dma_buf *dmabuf;
	unsigned int flags = 0;
	unsigned int mask;
	int id, ret;

	if (!len)
		return -EINVAL;

	/*
	 * Align fail-closed: o core ACK so garante PAGE_ALIGN, entao
	 * align > PAGE_SIZE nao pode ser honrado nem ignorado em
	 * silencio (quem pede alinhamento fisico e recebe menos
	 * quebra longe daqui). -EOPNOTSUPP deixa o chamador cair pra
	 * um caminho que ele conhece. Align nao-potencia-de-2 e
	 * invalido na ABI.
	 */
	if (align && !is_power_of_2(align))
		return -EINVAL;
	if (align > PAGE_SIZE) {
		pr_warn_ratelimited("ion_msm_compat: align %zu sem suporte\n",
				    align);
		return -EOPNOTSUPP;
	}

	if (legacy_flags & ~LEGACY_ION_FLAGS_ALLOWED) {
		pr_warn_ratelimited("ion_msm_compat: flags legadas %#x sem suporte (secure/CP?)\n",
				    legacy_flags);
		return -EOPNOTSUPP;
	}

	ret = ion_msm_translate_mask(legacy_mask, &mask);
	if (ret)
		return ret;

	/* So CACHED atravessa; a manutencao manual vem pelos ioctls
	 * de cache daqui. */
	if (legacy_flags & LEGACY_ION_FLAG_CACHED)
		flags |= ION_FLAG_CACHED;

	dmabuf = ion_alloc(len, mask, flags);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	id = ion_msm_add_handle(client, dmabuf);
	if (id < 0) {
		dma_buf_put(dmabuf);
		return id;
	}
	*handle_out = id;
	return 0;
}

static long ion_msm_free(struct ion_msm_client *client, int handle)
{
	struct ion_msm_entry *entry;

	mutex_lock(&client->lock);
	entry = idr_find(&client->handles, handle);
	if (!entry) {
		mutex_unlock(&client->lock);
		return -EINVAL;
	}
	if (--entry->user_refs > 0) {
		mutex_unlock(&client->lock);
		return 0;
	}
	idr_remove(&client->handles, handle);
	mutex_unlock(&client->lock);

	dma_buf_put(entry->dmabuf);
	kfree(entry);
	return 0;
}

/*
 * MAP e SHARE sao a mesma coisa no 4.9 (ion_share_dma_buf_fd) e aqui.
 *
 * O fd e reservado (get_unused_fd_flags) mas so instalado
 * (fd_install) depois do copy_to_user dar certo: instalar antes e
 * falhar o copy vazava 1 fd por -EFAULT, repetivel ate estourar o
 * limite do processo. No erro, put_unused_fd + fput devolvem tudo.
 * A ref extra do get_file e a que o fd_install consome; a ref do
 * handle continua intacta, entao MAP/SHARE pode repetir.
 */
static long ion_msm_share_to_user(struct ion_msm_client *client,
				  struct legacy_ion_fd_data *data,
				  void __user *uarg)
{
	struct ion_msm_entry *entry;
	struct file *file;
	int fd;

	mutex_lock(&client->lock);
	entry = idr_find(&client->handles, data->handle);
	if (!entry) {
		mutex_unlock(&client->lock);
		return -EINVAL;
	}
	file = entry->dmabuf->file;
	get_file(file);
	mutex_unlock(&client->lock);

	fd = get_unused_fd_flags(O_CLOEXEC);
	if (fd < 0) {
		fput(file);
		return fd;
	}
	data->fd = fd;
	if (copy_to_user(uarg, data, sizeof(*data))) {
		put_unused_fd(fd);
		fput(file);
		return -EFAULT;
	}
	fd_install(fd, file);
	return 0;
}

static long ion_msm_import(struct ion_msm_client *client, int fd,
			   int *handle_out)
{
	struct dma_buf *dmabuf;
	struct ion_msm_entry *entry, *new_entry;
	int id;

	dmabuf = dma_buf_get(fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	/* Entrada especulativa alocada fora do lock; descartada se o
	 * dedup achar o buffer ja registrado. */
	new_entry = kzalloc(sizeof(*new_entry), GFP_KERNEL);
	if (!new_entry) {
		dma_buf_put(dmabuf);
		return -ENOMEM;
	}
	new_entry->dmabuf = dmabuf;
	new_entry->user_refs = 1;

	/*
	 * 4.9 dedupava: importar o mesmo buffer no mesmo client
	 * devolve o mesmo handle e soma user_ref. Busca, soma e
	 * registro acontecem sob o mesmo lock: soltar entre a busca
	 * e o idr_alloc deixava dois IMPORTs concorrentes criarem
	 * dois handles pro mesmo buffer, com refs divididas.
	 * Diferenca pro 4.9: ele rejeitava dma-buf de outro exporter;
	 * aqui aceitamos qualquer um (gralloc pode importar de
	 * dma-heap/DRM).
	 */
	mutex_lock(&client->lock);
	idr_for_each_entry(&client->handles, entry, id) {
		if (entry->dmabuf != dmabuf)
			continue;
		if (entry->user_refs >= ION_MSM_MAX_USER_REFS) {
			mutex_unlock(&client->lock);
			kfree(new_entry);
			dma_buf_put(dmabuf);
			return -EOVERFLOW;
		}
		entry->user_refs++;
		mutex_unlock(&client->lock);
		kfree(new_entry);
		dma_buf_put(dmabuf);
		*handle_out = id;
		return 0;
	}
	id = idr_alloc(&client->handles, new_entry, 1, 0, GFP_KERNEL);
	mutex_unlock(&client->lock);
	if (id < 0) {
		kfree(new_entry);
		dma_buf_put(dmabuf);
		return id;
	}
	*handle_out = id;
	return 0;
}

/*
 * Cache: o ponto fragil do shim.
 *
 * 4.9 fazia manutencao de verdade por pagina/vaddr (msm_ion.c:
 * ion_pages_cache_ops/ion_no_pages_cache_ops com __dma_flush_area e
 * afins), e o SYNC fazia dma_sync_sg_for_device(NULL, ...) direto no
 * sg_table. A ACK nao expoe o sg_table do buffer pro shim; o que da
 * pra chamar e dma_buf_begin/end_cpu_access(), que no ion_dma_buf.c
 * da ACK so sincroniza attachments *mapeados* (a->mapped) e so se o
 * buffer for CACHED. Consequencias:
 *   - buffer que nenhum driver importou/mapeou via dma-buf: no-op
 *     (ok se e so CPU; errado se um driver legado acessa o buffer
 *     por fora do dma-buf, ex. mapeando iommu na mao);
 *   - offset/length/vaddr do flush sao ignorados: sincroniza o
 *     buffer inteiro (correto, so mais caro);
 *   - begin/end_cpu_access_partial existe na ACK mas retorna
 *     -EOPNOTSUPP (nenhum heap implementa), entao nao usamos.
 */
static long ion_msm_cache_op(struct ion_msm_client *client,
			     unsigned int cmd, int handle, int fd)
{
	struct dma_buf *dmabuf = NULL;
	long ret = 0;

	if (handle > 0) {
		struct ion_msm_entry *entry;

		mutex_lock(&client->lock);
		entry = idr_find(&client->handles, handle);
		if (entry) {
			dmabuf = entry->dmabuf;
			get_file(dmabuf->file);
		}
		mutex_unlock(&client->lock);
		if (!dmabuf)
			return -EINVAL;
	} else {
		dmabuf = dma_buf_get(fd);
		if (IS_ERR(dmabuf))
			return PTR_ERR(dmabuf);
	}

	switch (cmd) {
	case LEGACY_ION_IOC_CLEAN_CACHES:
		/* CPU escreveu, device vai ler: writeback */
		ret = dma_buf_end_cpu_access(dmabuf, DMA_TO_DEVICE);
		break;
	case LEGACY_ION_IOC_INV_CACHES:
		/* device escreveu, CPU vai ler: invalidate */
		ret = dma_buf_begin_cpu_access(dmabuf, DMA_FROM_DEVICE);
		break;
	case LEGACY_ION_IOC_CLEAN_INV_CACHES:
		ret = dma_buf_end_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
		if (!ret)
			ret = dma_buf_begin_cpu_access(dmabuf,
						       DMA_BIDIRECTIONAL);
		break;
	default:
		ret = -ENOTTY;
		break;
	}

	dma_buf_put(dmabuf);
	return ret;
}

static long ion_msm_sync(struct ion_msm_client *client, int fd)
{
	struct dma_buf *dmabuf;
	long ret;

	/* ION_IOC_SYNC do 4.9: dma_sync_sg_for_device(BIDIRECTIONAL).
	 * Equivalente mais proximo: end_cpu_access(BIDIRECTIONAL). */
	dmabuf = dma_buf_get(fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);
	ret = dma_buf_end_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
	dma_buf_put(dmabuf);
	return ret;
}

/* ------------------------------------------------------------------ */
/* Despacho 64-bit                                                    */
/* ------------------------------------------------------------------ */

static long ion_msm_custom(struct ion_msm_client *client,
			   unsigned int cmd, unsigned long arg, bool compat);

long ion_msm_compat_ioctl(struct file *filp, unsigned int cmd,
			  unsigned long arg)
{
	struct ion_msm_client *client = filp->private_data;
	void __user *uarg = (void __user *)arg;

	switch (cmd) {
	case LEGACY_ION_IOC_ALLOC: {
		struct legacy_ion_allocation_data data;
		long ret;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_msm_alloc(client, data.len, data.align,
				    data.heap_id_mask, data.flags,
				    &data.handle);
		if (ret)
			return ret;
		if (copy_to_user(uarg, &data, sizeof(data))) {
			ion_msm_free(client, data.handle);
			return -EFAULT;
		}
		return 0;
	}
	case LEGACY_ION_IOC_FREE: {
		struct legacy_ion_handle_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_msm_free(client, data.handle);
	}
	case LEGACY_ION_IOC_MAP:
	case LEGACY_ION_IOC_SHARE: {
		struct legacy_ion_fd_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_msm_share_to_user(client, &data, uarg);
	}
	case LEGACY_ION_IOC_IMPORT: {
		struct legacy_ion_fd_data data;
		long ret;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		ret = ion_msm_import(client, data.fd, &data.handle);
		if (ret)
			return ret;
		if (copy_to_user(uarg, &data, sizeof(data))) {
			ion_msm_free(client, data.handle);
			return -EFAULT;
		}
		return 0;
	}
	case LEGACY_ION_IOC_SYNC: {
		struct legacy_ion_fd_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_msm_sync(client, data.fd);
	}
	case LEGACY_ION_IOC_CUSTOM: {
		struct legacy_ion_custom_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_msm_custom(client, data.cmd, data.arg, false);
	}
	case LEGACY_ION_IOC_CLEAN_CACHES:
	case LEGACY_ION_IOC_INV_CACHES:
	case LEGACY_ION_IOC_CLEAN_INV_CACHES: {
		struct legacy_ion_flush_data data;

		if (copy_from_user(&data, uarg, sizeof(data)))
			return -EFAULT;
		return ion_msm_cache_op(client, cmd, data.handle, data.fd);
	}
	case LEGACY_ION_IOC_PREFETCH:
	case LEGACY_ION_IOC_DRAIN:
		/* Pool seguro nao existe: fail-closed, nao sucesso
		 * fingido. Quem chama na inicializacao do video recebe
		 * erro explicito e degrada pelo caminho dele. */
		return -EOPNOTSUPP;
	default:
		return -ENOTTY;
	}
}

static long ion_msm_custom(struct ion_msm_client *client,
			   unsigned int cmd, unsigned long arg, bool compat)
{
	void __user *uarg = compat ? compat_ptr(arg) : (void __user *)arg;

	switch (cmd) {
	case LEGACY_ION_IOC_CLEAN_CACHES:
	case LEGACY_ION_IOC_INV_CACHES:
	case LEGACY_ION_IOC_CLEAN_INV_CACHES: {
		struct legacy_ion_flush_data data;

		if (compat) {
			struct compat_legacy_ion_flush_data data32;

			if (copy_from_user(&data32, uarg, sizeof(data32)))
				return -EFAULT;
			data.handle = data32.handle;
			data.fd = data32.fd;
			data.vaddr = compat_ptr(data32.vaddr);
			data.offset = data32.offset;
			data.length = data32.length;
		} else if (copy_from_user(&data, uarg, sizeof(data))) {
			return -EFAULT;
		}
		return ion_msm_cache_op(client, cmd, data.handle, data.fd);
	}
	case COMPAT_LEGACY_ION_IOC_CLEAN_CACHES:
		return ion_msm_custom(client, LEGACY_ION_IOC_CLEAN_CACHES,
				      arg, true);
	case COMPAT_LEGACY_ION_IOC_INV_CACHES:
		return ion_msm_custom(client, LEGACY_ION_IOC_INV_CACHES,
				      arg, true);
	case COMPAT_LEGACY_ION_IOC_CLEAN_INV_CACHES:
		return ion_msm_custom(client,
				      LEGACY_ION_IOC_CLEAN_INV_CACHES,
				      arg, true);
	case LEGACY_ION_IOC_PREFETCH:
	case LEGACY_ION_IOC_DRAIN:
	case COMPAT_LEGACY_ION_IOC_PREFETCH:
	case COMPAT_LEGACY_ION_IOC_DRAIN:
		return -EOPNOTSUPP;
	default:
		return -ENOTTY;
	}
}

/* ------------------------------------------------------------------ */
/* Despacho compat (blob 32-bit)                                      */
/* ------------------------------------------------------------------ */

/*
 * Substitui o compat_ptr_ioctl da ACK. So ALLOC e CUSTOM (e o flush
 * dentro do CUSTOM) tem layout 32-bit diferente; FREE/MAP/SHARE/
 * IMPORT/SYNC sao structs de int, identicas. O caminho v2 tambem e
 * layout-fixo, entao o que nao for legado vai pro ion_ioctl()
 * normal: aqui retornamos -ENOIOCTLCMD e o wrapper em ion.c
 * (ion_compat_ioctl) repassa com compat_ptr(). Sem esse repasse o
 * -ENOIOCTLCMD virava -ENOTTY no VFS e a ABI v2 32-bit morria
 * (degrau 7).
 */
long ion_msm_compat_compat_ioctl(struct file *filp, unsigned int cmd,
				 unsigned long arg)
{
	struct ion_msm_client *client = filp->private_data;
	void __user *uarg = compat_ptr(arg);

	switch (cmd) {
	case COMPAT_LEGACY_ION_IOC_ALLOC: {
		struct compat_legacy_ion_allocation_data data32;
		int handle;
		long ret;

		if (copy_from_user(&data32, uarg, sizeof(data32)))
			return -EFAULT;
		ret = ion_msm_alloc(client, data32.len, data32.align,
				    data32.heap_id_mask, data32.flags,
				    &handle);
		if (ret)
			return ret;
		data32.handle = handle;
		if (copy_to_user(uarg, &data32, sizeof(data32))) {
			ion_msm_free(client, handle);
			return -EFAULT;
		}
		return 0;
	}
	case COMPAT_LEGACY_ION_IOC_CUSTOM: {
		struct compat_legacy_ion_custom_data data32;

		if (copy_from_user(&data32, uarg, sizeof(data32)))
			return -EFAULT;
		/* cmd interno pode vir na forma 32-bit ou 64-bit
		 * conforme o libion; ion_msm_custom aceita as duas. */
		return ion_msm_custom(client, data32.cmd, data32.arg, true);
	}
	case COMPAT_LEGACY_ION_IOC_CLEAN_CACHES:
	case COMPAT_LEGACY_ION_IOC_INV_CACHES:
	case COMPAT_LEGACY_ION_IOC_CLEAN_INV_CACHES: {
		struct compat_legacy_ion_flush_data data32;
		unsigned int cmd64;

		if (copy_from_user(&data32, uarg, sizeof(data32)))
			return -EFAULT;
		cmd64 = (cmd == COMPAT_LEGACY_ION_IOC_CLEAN_CACHES) ?
			LEGACY_ION_IOC_CLEAN_CACHES :
			(cmd == COMPAT_LEGACY_ION_IOC_INV_CACHES) ?
			LEGACY_ION_IOC_INV_CACHES :
			LEGACY_ION_IOC_CLEAN_INV_CACHES;
		return ion_msm_cache_op(client, cmd64, data32.handle,
					data32.fd);
	}
	case COMPAT_LEGACY_ION_IOC_PREFETCH:
	case COMPAT_LEGACY_ION_IOC_DRAIN:
		return -EOPNOTSUPP;
	case LEGACY_ION_IOC_FREE:
	case LEGACY_ION_IOC_MAP:
	case LEGACY_ION_IOC_SHARE:
	case LEGACY_ION_IOC_IMPORT:
	case LEGACY_ION_IOC_SYNC:
		/* layout identico: reaproveita o caminho 64-bit */
		return ion_msm_compat_ioctl(filp, cmd,
					    (unsigned long)uarg);
	default:
		return -ENOIOCTLCMD;
	}
}

/* O cmd e legado? Usado pelo ion_ioctl() da ACK pra desviar. */
bool ion_msm_compat_is_legacy_cmd(unsigned int cmd)
{
	switch (cmd) {
	case LEGACY_ION_IOC_ALLOC:
	case LEGACY_ION_IOC_FREE:
	case LEGACY_ION_IOC_MAP:
	case LEGACY_ION_IOC_SHARE:
	case LEGACY_ION_IOC_IMPORT:
	case LEGACY_ION_IOC_CUSTOM:
	case LEGACY_ION_IOC_SYNC:
	case LEGACY_ION_IOC_CLEAN_CACHES:
	case LEGACY_ION_IOC_INV_CACHES:
	case LEGACY_ION_IOC_CLEAN_INV_CACHES:
	case LEGACY_ION_IOC_PREFETCH:
	case LEGACY_ION_IOC_DRAIN:
		return true;
	default:
		return false;
	}
}
