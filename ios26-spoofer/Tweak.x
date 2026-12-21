// iOS26Spoofer v2.0.2 — faz Muse e Spotify enxergarem iOS 26.2
// num iPhone 11 com iOS 18.5 / Dopamine 3.0 (rootless, ElleKit).
//
// v1: só Muse, 26.0/23A000 (build inventado), poucas superfícies.
// v2 (2026-12-21, pedido da Lizi "altera tudo"): Muse + Spotify,
// iOS 26.2 build 23C55 (build real), Darwin 25.2.0, e TODAS as
// superfícies de leitura de versão alcançáveis de dentro do processo:
//   NSProcessInfo (versão/string/atLeast), UIDevice.systemVersion,
//   sysctlbyname + sysctl MIB (osproductversion/osversion/osrelease/
//   version), uname(), MGCopyAnswer (ProductVersion/BuildVersion e
//   variantes), __isPlatformVersionAtLeast/__isOSVersionAtLeast
//   (@available), e os globais kCFCoreFoundationVersionNumber /
//   NSFoundationVersionNumber sobrescritos em memória.
//
// Consistência é o ponto: toda superfície responde 26.2 / 23C55 /
// Darwin 25.2.0. Resposta inconsistente é como mod detecta spoof.
//
// O que isto NÃO faz: não dá Liquid Glass nem APIs do iOS 26. Se o
// app/mod chamar API que só existe no 26, pode crashar ou cair no
// visual legado. Spoof muda o que a checagem de versão lê, só isso.
//
// Trava em runtime: só hooka se bundle/processo/executável contiver
// "muse" ou "spotify". Qualquer outro processo: retorna cedo.
// Hooks falham de forma segura: desconhecido cai no original.

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <substrate.h>
#include <string.h>
#include <strings.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#include <errno.h>
#include <mach/mach.h>
#include <unistd.h>
#include <os/log.h>
#include <stdarg.h>
#include <mach-o/dyld.h>

// ---------------------------------------------------- identidade spoofada
#define SPOOF_MAJOR 26
#define SPOOF_MINOR 2
#define SPOOF_PATCH 0
#define SPOOF_VERSION_STR "26.2"
#define SPOOF_BUILD_STR "23C55"
#define SPOOF_DARWIN_STR "25.2.0"
// Valores plausíveis acima dos do iOS 18 (exatos do 26 não publicados
// no SDK que temos; marcados como aproximados no README).
#define SPOOF_CF_VERSION 2350.0
#define SPOOF_FOUNDATION_VERSION 3400.0


// ------------------------------------------------- diagnostico (v2.0.2)
// Log removivel: DI26_DEBUG_LOG 0 desliga tudo. Escreve em os_log e
// em ios26spoofer.log no tmp/Documents do container do app (sandbox
// nao deixa /var/mobile). Uma linha por superficie (primeiro hit),
// pra nao spammar. Serve pra provar injecao e qual superficie o
// mod realmente le.
#define DI26_DEBUG_LOG 1
#if DI26_DEBUG_LOG
static void DI26Log(NSString *fmt, ...) {
    @try {
        va_list ap; va_start(ap, fmt);
        NSString *msg = [[NSString alloc] initWithFormat:fmt arguments:ap];
        va_end(ap);
        os_log(OS_LOG_DEFAULT, "[iOS26Spoofer] %{public}@", msg);
        NSString *line = [NSString stringWithFormat:@"%@ %@\n",
            [NSDate date], msg];
        NSMutableArray *dirs = [NSMutableArray array];
        NSString *tmp = NSTemporaryDirectory();
        if (tmp) [dirs addObject:tmp];
        NSArray *docs = NSSearchPathForDirectoriesInDomains(
            NSDocumentDirectory, NSUserDomainMask, YES);
        if (docs.count) [dirs addObject:docs[0]];
        for (NSString *dir in dirs) {
            NSString *path = [dir stringByAppendingPathComponent:
                              @"ios26spoofer.log"];
            NSFileHandle *fh = [NSFileHandle fileHandleForWritingAtPath:path];
            if (!fh) {
                [[NSFileManager defaultManager] createFileAtPath:path
                    contents:nil attributes:nil];
                fh = [NSFileHandle fileHandleForWritingAtPath:path];
            }
            if (fh) {
                [fh seekToEndOfFile];
                [fh writeData:[line dataUsingEncoding:NSUTF8StringEncoding]];
                [fh closeFile];
            }
        }
    } @catch (__unused NSException *e) {}
}
static void DI26LogOnce(const char *key, NSString *fmt, ...) {
    static NSMutableSet *seen = nil;
    @synchronized ([NSObject class]) {
        if (!seen) seen = [NSMutableSet set];
        NSString *k = @(key);
        if ([seen containsObject:k]) return;
        [seen addObject:k];
    }
    va_list ap; va_start(ap, fmt);
    NSString *msg = [[NSString alloc] initWithFormat:fmt arguments:ap];
    va_end(ap);
    DI26Log(@"%@", msg);
}
#else
#define DI26Log(...) do {} while (0)
#define DI26LogOnce(...) do {} while (0)
#endif

// ---------------------------------------------------------------- gate

static BOOL DI26ContainsTarget(NSString *candidate) {
    if (!candidate.length) return NO;
    for (NSString *needle in @[@"muse", @"spotify", @"eevee"]) {
        if ([candidate rangeOfString:needle
                             options:NSCaseInsensitiveSearch].location != NSNotFound)
            return YES;
    }
    return NO;
}

static BOOL DI26IsTargetProcess(void) {
    @try {
        NSBundle *main = [NSBundle mainBundle];
        NSDictionary *info = [main infoDictionary] ?: @{};
        NSArray *candidates = @[
            [main bundleIdentifier] ?: @"",
            [[NSProcessInfo processInfo] processName] ?: @"",
            [main executablePath] ?: @"",
            [main bundlePath] ?: @"",
            info[@"CFBundleDisplayName"] ?: @"",
            info[@"CFBundleName"] ?: @"",
            info[@"CFBundleExecutable"] ?: @"",
        ];
        for (NSString *candidate in candidates) {
            if (DI26ContainsTarget(candidate)) {
                DI26Log(@"ctor: alvo detectado bundle=%@ processo=%@ exe=%@",
                        [main bundleIdentifier],
                        [[NSProcessInfo processInfo] processName],
                        [main executablePath]);
                return YES;
            }
        }
    } @catch (__unused NSException *e) {
        return NO;
    }
    return NO;
}

static BOOL DI26AtLeast(long major, long minor, long patch) {
    if (major != SPOOF_MAJOR) return SPOOF_MAJOR > major;
    if (minor != SPOOF_MINOR) return SPOOF_MINOR > minor;
    return SPOOF_PATCH >= patch;
}

// ------------------------------------------------------- ObjC hooks

%hook NSProcessInfo

- (NSOperatingSystemVersion)operatingSystemVersion {
    DI26LogOnce("NSProcessInfo.operatingSystemVersion",
                @"hit NSProcessInfo.operatingSystemVersion");
    NSOperatingSystemVersion v = {SPOOF_MAJOR, SPOOF_MINOR, SPOOF_PATCH};
    return v;
}

- (NSString *)operatingSystemVersionString {
    return @"Version " SPOOF_VERSION_STR " (Build " SPOOF_BUILD_STR ")";
}

- (BOOL)isOperatingSystemAtLeastVersion:(NSOperatingSystemVersion)version {
    return DI26AtLeast(version.majorVersion, version.minorVersion,
                       version.patchVersion);
}

%end

%hook UIDevice

- (NSString *)systemVersion {
    DI26LogOnce("UIDevice.systemVersion", @"hit UIDevice.systemVersion");
    return @SPOOF_VERSION_STR;
}

%end

// ---------------------------------------------------------- C hooks

static const char *DI26SysctlSpoof(const char *name) {
    if (!name) return NULL;
    if (strcmp(name, "kern.osproductversion") == 0) return SPOOF_VERSION_STR;
    if (strcmp(name, "kern.osversion") == 0) return SPOOF_BUILD_STR;
    if (strcmp(name, "kern.osrelease") == 0) return SPOOF_DARWIN_STR;
    if (strcmp(name, "kern.version") == 0)
        return "Darwin Kernel Version " SPOOF_DARWIN_STR ": "
               "root:xnu-12377.61.12~1/RELEASE_ARM64_T8030";
    return NULL;
}

static int DI26WriteString(const char *spoofed, void *oldp, size_t *oldlenp) {
    size_t needed = strlen(spoofed) + 1;
    if (oldlenp) {
        if (oldp) {
            if (*oldlenp < needed) {
                *oldlenp = needed;
                errno = ENOMEM;
                return -1;
            }
            memcpy(oldp, spoofed, needed);
        }
        *oldlenp = needed;
    }
    return 0;
}

static int (*orig_sysctlbyname)(const char *, void *, size_t *, void *, size_t) = NULL;
static int hooked_sysctlbyname(const char *name, void *oldp, size_t *oldlenp,
                               void *newp, size_t newlen) {
    const char *spoofed = newp ? NULL : DI26SysctlSpoof(name);
    if (spoofed) return DI26WriteString(spoofed, oldp, oldlenp);
    if (orig_sysctlbyname) return orig_sysctlbyname(name, oldp, oldlenp, newp, newlen);
    return -1;
}

static int (*orig_sysctl)(int *, u_int, void *, size_t *, void *, size_t) = NULL;
static int hooked_sysctl(int *name, u_int namelen, void *oldp, size_t *oldlenp,
                         void *newp, size_t newlen) {
    if (!newp && name && namelen >= 2 && name[0] == CTL_KERN) {
        const char *spoofed = NULL;
        if (name[1] == KERN_OSRELEASE) spoofed = SPOOF_DARWIN_STR;
        else if (name[1] == KERN_OSVERSION) spoofed = SPOOF_BUILD_STR;
        if (spoofed) return DI26WriteString(spoofed, oldp, oldlenp);
    }
    if (orig_sysctl) return orig_sysctl(name, namelen, oldp, oldlenp, newp, newlen);
    return -1;
}

// uname: release/version spoofados; sysname/nodename/machine reais.
static int (*orig_uname)(struct utsname *) = NULL;
static int hooked_uname(struct utsname *buf) {
    int rc = orig_uname ? orig_uname(buf) : -1;
    if (rc == 0 && buf) {
        strlcpy(buf->release, SPOOF_DARWIN_STR, sizeof(buf->release));
        strlcpy(buf->version,
                "Darwin Kernel Version " SPOOF_DARWIN_STR ": "
                "root:xnu-12377.61.12~1/RELEASE_ARM64_T8030",
                sizeof(buf->version));
    }
    return rc;
}

// MGCopyAnswer: ProductVersion -> 26.2, BuildVersion -> 23C55.
// Chaves plain e contendo esses nomes; nenhuma chave ofuscada inventada
// (chave ofuscada que não conhecemos cai no original = vazamento
// conhecido, listado no README).
static CFTypeRef (*orig_MGCopyAnswer)(CFStringRef) = NULL;
static CFTypeRef hooked_MGCopyAnswer(CFStringRef key) {
    @try {
        if (key && CFGetTypeID(key) == CFStringGetTypeID()) {
            NSString *k = (__bridge NSString *)key;
            if ([k rangeOfString:@"ProductVersion"].location != NSNotFound)
                return CFRetain((__bridge CFTypeRef)@SPOOF_VERSION_STR);
            if ([k rangeOfString:@"BuildVersion"].location != NSNotFound)
                return CFRetain((__bridge CFTypeRef)@SPOOF_BUILD_STR);
        }
    } @catch (__unused NSException *e) {
    }
    if (orig_MGCopyAnswer) return orig_MGCopyAnswer(key);
    return NULL;
}

// Availability checks compilados (@available(iOS 26, *)).
static int (*orig_isPlatformVersionAtLeast)(int, int, int, int) = NULL;
static int hooked_isPlatformVersionAtLeast(int platform, int major, int minor, int subminor) {
    // dyld_platform: 1=macOS, 2=iOS, 3=tvOS, 4=watchOS, 6=macCatalyst
    if (platform == 2) return DI26AtLeast(major, minor, subminor) ? 1 : 0;
    if (orig_isPlatformVersionAtLeast)
        return orig_isPlatformVersionAtLeast(platform, major, minor, subminor);
    return 0;
}

static int (*orig_isOSVersionAtLeast)(int, int, int) = NULL;
static int hooked_isOSVersionAtLeast(int major, int minor, int subminor) {
    return DI26AtLeast(major, minor, subminor) ? 1 : 0;
}

// Swift #available(iOS 26, *) chama isto no libswiftCore.
static int (*orig_swift_isOSVersionAtLeast)(unsigned int, unsigned int,
                                            unsigned int) = NULL;
static int hooked_swift_isOSVersionAtLeast(unsigned int major,
                                           unsigned int minor,
                                           unsigned int patch) {
    DI26LogOnce("swift_isOSVersionAtLeast",
                @"hit _swift_stdlib_isOSVersionAtLeast(%u,%u,%u)",
                major, minor, patch);
    return DI26AtLeast(major, minor, patch) ? 1 : 0;
}

// CFCopySystemVersionDictionary: quem le versao por aqui nao passa
// por NSProcessInfo/UIDevice/sysctl.
static CFDictionaryRef (*orig_CFCopySystemVersionDictionary)(void) = NULL;
static CFDictionaryRef hooked_CFCopySystemVersionDictionary(void) {
    DI26LogOnce("CFCopySystemVersionDictionary",
                @"hit CFCopySystemVersionDictionary");
    NSDictionary *d = @{
        @"ProductName": @"iPhone OS",
        @"ProductVersion": @SPOOF_VERSION_STR,
        @"BuildVersion": @SPOOF_BUILD_STR,
    };
    return CFRetain((__bridge CFDictionaryRef)d);
}

// v2.0.2, licao do Taurus: o gate dele e @available(iOS 26.0, *)
// (SGRedesignAvailable, tweak/Sources/Core/SGUIMode.m) e a string do
// dialogo e UIDevice.systemVersion (App/Pages.m unavailableRow).
// @available compila pra chamada a __isPlatformVersionAtLeast, e essa
// funcao do compiler-rt pode vir COPIADA estaticamente dentro do
// binario/dylib que chama (Spotify, Taurus). Hookar so o simbolo
// global que MSFindSymbol(NULL) acha nao alcanca a copia local.
// Entao: procura o simbolo em TODAS as imagens carregadas e hooka
// cada endereco distinto. Idem __isOSVersionAtLeast.
static void DI26HookSymbolInAllImages(const char *name, void *replacement,
                                      void **origSlot) {
    NSMutableSet *seen = [NSMutableSet set];
    uint32_t count = _dyld_image_count();
    for (uint32_t i = 0; i < count; i++) {
        const char *path = _dyld_get_image_name(i);
        if (!path) continue;
        MSImageRef image = MSGetImageByName(path);
        if (!image) continue;
        void *sym = MSFindSymbol(image, name);
        if (!sym) continue;
        NSValue *key = [NSValue valueWithPointer:sym];
        if ([seen containsObject:key]) continue;
        [seen addObject:key];
        void *orig = NULL;
        MSHookFunction(sym, replacement, &orig);
        if (origSlot && !*origSlot) *origSlot = orig;
        DI26Log(@"hook %s em %s (%p)", name, path, sym);
    }
    if (!seen.count) {
        // Nenhuma imagem exporta: tenta o lookup global classico.
        void *sym = MSFindSymbol(NULL, name);
        if (sym) {
            MSHookFunction(sym, replacement, origSlot);
            DI26Log(@"hook %s via lookup global (%p)", name, sym);
        } else {
            DI26Log(@"hook %s: simbolo nao encontrado em imagem nenhuma",
                    name);
        }
    }
}

// Globais de versão de framework: sobrescreve o double em memória.
// Quem lê kCFCoreFoundationVersionNumber/NSFoundationVersionNumber
// direto (sem chamada) enxerga valor de iOS 26.
//
// v2.0.1: escrita protegida. Esses globais são `const double` e moram
// em página somente-leitura (__DATA_CONST); escrever direto, como a
// v2.0.0 fazia, pode derrubar o app na abertura com EXC_BAD_ACCESS.
// Agora: consulta a proteção atual da página, abre escrita com
// VM_PROT_COPY, escreve, restaura a proteção original. Se qualquer
// passo falhar, desiste dessa superfície sem crashar (fail safe).
static void DI26SafeOverwriteDouble(void *sym, double value) {
    if (!sym) return;
    vm_size_t pageSize = (vm_size_t)getpagesize();
    vm_address_t page = (vm_address_t)sym & ~(pageSize - 1);

    vm_address_t regionAddr = page;
    vm_size_t regionSize = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t objectName = MACH_PORT_NULL;
    kern_return_t kr = vm_region_64(mach_task_self(), &regionAddr,
                                      &regionSize, VM_REGION_BASIC_INFO_64,
                                      (vm_region_info_t)&info, &count,
                                      &objectName);
    vm_prot_t originalProt = (kr == KERN_SUCCESS)
        ? info.protection
        : VM_PROT_READ;
    if (objectName != MACH_PORT_NULL)
        mach_port_deallocate(mach_task_self(), objectName);

    kr = vm_protect(mach_task_self(), page, pageSize, FALSE,
                         VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY);
    if (kr != KERN_SUCCESS) return; // sem escrita segura, sem crash
    *(double *)sym = value;
    vm_protect(mach_task_self(), page, pageSize, FALSE, originalProt);
}

static void DI26OverwriteVersionGlobals(void) {
    DI26SafeOverwriteDouble(
        MSFindSymbol(NULL, "_kCFCoreFoundationVersionNumber"),
        SPOOF_CF_VERSION);
    DI26SafeOverwriteDouble(
        MSFindSymbol(NULL, "_NSFoundationVersionNumber"),
        SPOOF_FOUNDATION_VERSION);
}

static void DI26InstallCHooks(void) {
    void *sym = NULL;
    sym = MSFindSymbol(NULL, "_sysctlbyname");
    if (sym) MSHookFunction(sym, (void *)&hooked_sysctlbyname,
                            (void **)&orig_sysctlbyname);
    sym = MSFindSymbol(NULL, "_sysctl");
    if (sym) MSHookFunction(sym, (void *)&hooked_sysctl, (void **)&orig_sysctl);
    sym = MSFindSymbol(NULL, "_uname");
    if (sym) MSHookFunction(sym, (void *)&hooked_uname, (void **)&orig_uname);
    sym = MSFindSymbol(NULL, "_MGCopyAnswer");
    if (sym) MSHookFunction(sym, (void *)&hooked_MGCopyAnswer,
                            (void **)&orig_MGCopyAnswer);
    DI26HookSymbolInAllImages("___isPlatformVersionAtLeast",
                              (void *)&hooked_isPlatformVersionAtLeast,
                              (void **)&orig_isPlatformVersionAtLeast);
    DI26HookSymbolInAllImages("___isOSVersionAtLeast",
                              (void *)&hooked_isOSVersionAtLeast,
                              (void **)&orig_isOSVersionAtLeast);
    DI26HookSymbolInAllImages("_swift_stdlib_isOSVersionAtLeast",
                              (void *)&hooked_swift_isOSVersionAtLeast,
                              (void **)&orig_swift_isOSVersionAtLeast);
    sym = MSFindSymbol(NULL, "_CFCopySystemVersionDictionary");
    if (sym) MSHookFunction(sym,
                            (void *)&hooked_CFCopySystemVersionDictionary,
                            (void **)&orig_CFCopySystemVersionDictionary);
    DI26OverwriteVersionGlobals();
    DI26Log(@"ctor: hooks instalados");
}

%ctor {
    @autoreleasepool {
        if (!DI26IsTargetProcess()) return;
        %init;
        DI26InstallCHooks();
    }
}
