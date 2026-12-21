// iOS26Spoofer v2.0.0 — faz Muse e Spotify enxergarem iOS 26.2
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

// ---------------------------------------------------------------- gate

static BOOL DI26IsTargetProcess(void) {
    @try {
        NSString *bundleID = [[NSBundle mainBundle] bundleIdentifier] ?: @"";
        NSString *processName = [[NSProcessInfo processInfo] processName] ?: @"";
        NSString *exePath = [[NSBundle mainBundle] executablePath] ?: @"";
        NSString *exeName = [exePath lastPathComponent] ?: @"";
        for (NSString *candidate in @[bundleID, processName, exeName]) {
            if ([candidate rangeOfString:@"muse"
                                 options:NSCaseInsensitiveSearch].location != NSNotFound ||
                [candidate rangeOfString:@"spotify"
                                 options:NSCaseInsensitiveSearch].location != NSNotFound) {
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

// Globais de versão de framework: sobrescreve o double em memória.
// Quem lê kCFCoreFoundationVersionNumber/NSFoundationVersionNumber
// direto (sem chamada) enxerga valor de iOS 26.
static void DI26OverwriteVersionGlobals(void) {
    void *sym = MSFindSymbol(NULL, "_kCFCoreFoundationVersionNumber");
    if (sym) *(double *)sym = SPOOF_CF_VERSION;
    sym = MSFindSymbol(NULL, "_NSFoundationVersionNumber");
    if (sym) *(double *)sym = SPOOF_FOUNDATION_VERSION;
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
    sym = MSFindSymbol(NULL, "___isPlatformVersionAtLeast");
    if (sym) MSHookFunction(sym, (void *)&hooked_isPlatformVersionAtLeast,
                            (void **)&orig_isPlatformVersionAtLeast);
    sym = MSFindSymbol(NULL, "___isOSVersionAtLeast");
    if (sym) MSHookFunction(sym, (void *)&hooked_isOSVersionAtLeast,
                            (void **)&orig_isOSVersionAtLeast);
    DI26OverwriteVersionGlobals();
}

%ctor {
    @autoreleasepool {
        if (!DI26IsTargetProcess()) return;
        %init;
        DI26InstallCHooks();
    }
}
