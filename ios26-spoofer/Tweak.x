// iOS26Spoofer — faz o app do Muse (Meta) enxergar iOS 26.0
// num iPhone 11 com iOS 18.5 / Dopamine 3.0 (rootless, ElleKit).
//
// Problema: o app instala no iOS 18, mas o login é barrado com
// "Atualize o iOS para entrar / O Muse requer o iOS 26 ou posterior".
//
// Estratégia: o filtro de injeção é amplo (com.apple.UIKit) porque o
// bundle ID exato do app do Muse não foi confirmado. Por isso o %ctor
// tem uma trava em runtime: só instala hooks se o bundle ID ou o nome
// do executável/processo contiver "muse" (case-insensitive). Em
// qualquer outro processo, retorna cedo e não hooka nada.
//
// Se a trava do login também for checada no servidor, isto não resolve;
// é um teste. Todos os hooks falham de forma segura: qualquer caso
// desconhecido cai no comportamento original.

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <substrate.h>
#include <string.h>
#include <sys/sysctl.h>

// ---------------------------------------------------------------- gate

static BOOL DI26IsMuseProcess(void) {
    @try {
        NSString *bundleID = [[NSBundle mainBundle] bundleIdentifier] ?: @"";
        NSString *processName = [[NSProcessInfo processInfo] processName] ?: @"";
        NSString *exePath = [[NSBundle mainBundle] executablePath] ?: @"";
        NSString *exeName = [exePath lastPathComponent] ?: @"";
        for (NSString *candidate in @[bundleID, processName, exeName]) {
            if ([candidate rangeOfString:@"muse"
                                 options:NSCaseInsensitiveSearch].location != NSNotFound) {
                return YES;
            }
        }
    } @catch (__unused NSException *e) {
        return NO;
    }
    return NO;
}

// ------------------------------------------------------- ObjC hooks

%hook NSProcessInfo

- (NSOperatingSystemVersion)operatingSystemVersion {
    NSOperatingSystemVersion v = {26, 0, 0};
    return v;
}

- (NSString *)operatingSystemVersionString {
    return @"Version 26.0 (Build 23A000)";
}

- (BOOL)isOperatingSystemAtLeastVersion:(NSOperatingSystemVersion)version {
    if (version.majorVersion < 26) return YES;
    if (version.majorVersion == 26 && version.minorVersion == 0 &&
        version.patchVersion == 0) return YES;
    return %orig;
}

%end

%hook UIDevice

- (NSString *)systemVersion {
    return @"26.0";
}

%end

// ---------------------------------------------------------- C hooks

// sysctlbyname: só "kern.osproductversion" -> "26.0".
// kern.osrelease (versão do Darwin) NÃO é spoofado de propósito:
// mexer nisso pode quebrar coisas que dependem do kernel real.
static int (*orig_sysctlbyname)(const char *, void *, size_t *, void *, size_t) = NULL;

static int hooked_sysctlbyname(const char *name, void *oldp, size_t *oldlenp,
                               void *newp, size_t newlen) {
    if (name && strcmp(name, "kern.osproductversion") == 0 && !newp) {
        static const char spoofed[] = "26.0";
        size_t needed = sizeof(spoofed); // inclui o NUL
        if (oldlenp) {
            if (oldp) {
                if (*oldlenp < needed) {
                    *oldlenp = needed;
                    return -1; // ENOMEM, comportamento padrão do sysctl
                }
                memcpy(oldp, spoofed, needed);
            }
            *oldlenp = needed;
        }
        return 0;
    }
    if (orig_sysctlbyname) return orig_sysctlbyname(name, oldp, oldlenp, newp, newlen);
    return -1;
}

// MGCopyAnswer: só chaves string contendo "ProductVersion".
// Nenhuma chave ofuscada inventada.
static CFTypeRef (*orig_MGCopyAnswer)(CFStringRef) = NULL;

static CFTypeRef hooked_MGCopyAnswer(CFStringRef key) {
    @try {
        if (key && CFGetTypeID(key) == CFStringGetTypeID()) {
            NSString *k = (__bridge NSString *)key;
            if ([k rangeOfString:@"ProductVersion"].location != NSNotFound) {
                return CFRetain((__bridge CFTypeRef)@"26.0");
            }
        }
    } @catch (__unused NSException *e) {
        // cai no original abaixo
    }
    if (orig_MGCopyAnswer) return orig_MGCopyAnswer(key);
    return NULL;
}

// dyld / compiler-rt version checks (availability checks compilados,
// ex.: @available(iOS 26, *)). Símbolos resolvidos em runtime; se não
// existirem, pula sem crashar.
static int (*orig_isPlatformVersionAtLeast)(int, int, int, int) = NULL;
static int hooked_isPlatformVersionAtLeast(int platform, int major, int minor, int subminor) {
    // dyld_platform: 1=macOS, 2=iOS, 3=tvOS, 4=watchOS, 6=macCatalyst...
    if (platform == 2 && major < 26) return 1;
    if (platform == 2 && major == 26 && minor == 0 && subminor == 0) return 1;
    if (orig_isPlatformVersionAtLeast)
        return orig_isPlatformVersionAtLeast(platform, major, minor, subminor);
    return 0;
}

static int (*orig_isOSVersionAtLeast)(int, int, int) = NULL;
static int hooked_isOSVersionAtLeast(int major, int minor, int subminor) {
    if (major < 26) return 1;
    if (major == 26 && minor == 0 && subminor == 0) return 1;
    if (orig_isOSVersionAtLeast)
        return orig_isOSVersionAtLeast(major, minor, subminor);
    return 0;
}

static void DI26InstallCHooks(void) {
    void *sym = NULL;

    sym = MSFindSymbol(NULL, "_sysctlbyname");
    if (sym) MSHookFunction(sym, (void *)&hooked_sysctlbyname,
                            (void **)&orig_sysctlbyname);

    sym = MSFindSymbol(NULL, "_MGCopyAnswer");
    if (sym) MSHookFunction(sym, (void *)&hooked_MGCopyAnswer,
                            (void **)&orig_MGCopyAnswer);

    sym = MSFindSymbol(NULL, "___isPlatformVersionAtLeast");
    if (sym) MSHookFunction(sym, (void *)&hooked_isPlatformVersionAtLeast,
                            (void **)&orig_isPlatformVersionAtLeast);

    sym = MSFindSymbol(NULL, "___isOSVersionAtLeast");
    if (sym) MSHookFunction(sym, (void *)&hooked_isOSVersionAtLeast,
                            (void **)&orig_isOSVersionAtLeast);
}

%ctor {
    @autoreleasepool {
        if (!DI26IsMuseProcess()) {
            // Não é o Muse: não hooka absolutamente nada.
            return;
        }
        %init;
        DI26InstallCHooks();
    }
}
