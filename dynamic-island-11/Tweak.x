// DynamicIsland11 v1.2.1 — Dynamic Island no iPhone 11 (iPhone12,1),
// v1.1.1: mesma logica da v1.1.0, SEM respring automatico no postinst/postrm.
// iOS 18.5, Dopamine 3.0 rootless. Autor: Muse — para Lizi.
// Licenca: MIT (ver README.md)
//
// O QUE MUDOU NA v1.1.0 (a v1.0.0 instalava, dava respring e a ilha
// NAO aparecia):
//   1. A v1.0.0 so fazia hook de MGCopyAnswer em runtime. O SpringBoard
//      le o MobileGestalt guardado no boot (cache em
//      /var/containers/Shared/SystemGroup/systemgroup.com.apple.
//      mobilegestaltcache/Library/Caches/com.apple.MobileGestalt.plist),
//      entao o spoof em runtime nao bastava para criar a janela da
//      ilha. A v1.1.0 escreve esse cache de verdade quando o tweak
//      esta ligado (mesma tecnica do VisibleIsland, open source,
//      ethxnn88: CacheExtra -> oPeik/9e8lQWMszEjbPzng ->
//      ArtworkDeviceSubType = 2556; desligado volta para 0). Depois
//      de ligar e dar respring, no proximo boot o SpringBoard le o
//      subtype 2556 e cria a janela da ilha.
//   2. Mesmo assim, a v1.1.0 NAO depende so da ilha da Apple: ela
//      desenha a propria pilula no SpringBoard (UIWindow propria,
//      logo abaixo do notch). Com "Mostrar ilha sempre" ligado
//      (padrao), a pilula aparece na tela inicial mesmo sem musica
//      ou timer — e isso prova que a injecao funcionou.
//   3. Se a ilha da Apple aparecer, ela e reposicionada como no
//      VisibleIsland (SBSystemApertureWindow, y = 22.5 no iPhone 11).
//   4. Menu em Ajustes (PreferenceLoader, DynamicIsland11Prefs),
//      com reload das prefs via Darwin notification, sem reinstalar.
//
// ELLEKIT — como tweaks atuais para Dopamine 3.0 usam ElleKit:
//   O Dopamine injeta tweaks com o ElleKit, que reimplementa a API
//   do MobileSubstrate (MSHookFunction, MSHookMessageEx, MSFindSymbol)
//   e do libhooker. Ou seja, o caminho certo NAO e linkar uma
//   libellekit separada no Theos: e usar a API Substrate de sempre
//   (<substrate.h>, %hook do Logos, MSHookFunction) — o Theos linka
//   o stub libsubstrate.tbd e, em runtime no Dopamine, quem fornece
//   esses simbolos e o ElleKit. E isso que este tweak faz. Nao ha
//   nenhuma dependencia de .deb chamada "ellekit" no control, porque
//   o Dopamine 3.0 ja fornece o ElleKit; colocar um Depends errado
//   quebraria a instalacao no Sileo.
//
// O BUG — rdar:45025538 (barra vermelha no topo, XR / 11):
//   Ao trocar ArtworkDeviceSubType para 2556, o sistema passa a usar
//   o canvas do iPhone 14 Pro: 1179x2556. No iPhone 11 (828x1792),
//   isso desloca a status bar e deixa uma barra vermelha no topo.
//   Fix do Nugget (applyRdarFix / getRdarFixMode), modo 1 para
//   XR/XS/11/11 Pro: canvas 828x1791 (1791, nao 1792, para evitar o
//   off-by-one). Este tweak mantem o canvas nativo e forca a status
//   bar para 44 pt (a do 14 Pro e 54 pt).
//
// NAO testado em dispositivo fisico (ver README.md).

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <MediaPlayer/MediaPlayer.h>
#import <substrate.h>
#import <objc/runtime.h>
#import <sys/sysctl.h>

// ---------------------------------------------------------------------------
// Constantes
// ---------------------------------------------------------------------------
static NSString * const kDynamicIslandGestaltKey = @"YlEtTtHlNesRBMal1CqRaA";
static const int kSpoofedArtworkDeviceSubType = 2556;
static NSString * const kSupportedMachine = @"iPhone12,1"; // iPhone 11
static NSString * const kPrefsChangedNotification = @"com.lizi.dynamicisland11/prefsChanged";
static NSString * const kMobileGestaltCachePath = @"/var/containers/Shared/SystemGroup/systemgroup.com.apple.mobilegestaltcache/Library/Caches/com.apple.MobileGestalt.plist";

static const CGFloat kNativeCanvasWidthPx  = 828.0;
static const CGFloat kNativeCanvasHeightPx = 1792.0;
static const CGFloat kRdarFixCanvasHeightPx = 1791.0;
static const CGFloat kNativeBoundsWidthPt  = 414.0;
static const CGFloat kNativeBoundsHeightPt = 896.0;
static const CGFloat kNativeScale = 2.0;
static const CGFloat kNativeStatusBarHeightPt = 44.0;

// ---------------------------------------------------------------------------
// Estado / preferencias
// ---------------------------------------------------------------------------
static BOOL g_isIPhone11 = NO;
static BOOL g_enabled = YES;
static BOOL g_rdarFixEnabled = YES;
static CGFloat g_yOffset = 12.0;
static BOOL g_hideWhenIdle = NO;
static BOOL g_showAlways = YES;

static NSString *DI11PrefsPath(void) {
    return @"/var/jb/Library/Preferences/com.lizi.dynamicisland11.plist";
}

static void DI11LoadPrefs(void) {
    NSDictionary *prefs = [NSDictionary dictionaryWithContentsOfFile:DI11PrefsPath()];
    if (!prefs) {
        g_enabled = YES; g_rdarFixEnabled = YES; g_yOffset = 12.0;
        g_hideWhenIdle = NO; g_showAlways = YES;
        return;
    }
    if (prefs[@"enabled"] != nil) g_enabled = [prefs[@"enabled"] boolValue];
    if (prefs[@"rdarFix"] != nil) g_rdarFixEnabled = [prefs[@"rdarFix"] boolValue];
    if (prefs[@"yOffset"] != nil) { g_yOffset = [prefs[@"yOffset"] floatValue]; if (g_yOffset < 0) g_yOffset = 0; if (g_yOffset > 60) g_yOffset = 60; }
    if (prefs[@"hideWhenIdle"] != nil) g_hideWhenIdle = [prefs[@"hideWhenIdle"] boolValue];
    if (prefs[@"showAlways"] != nil) g_showAlways = [prefs[@"showAlways"] boolValue];
}

// ---------------------------------------------------------------------------
// MobileGestalt cache — escrita de verdade (fix da v1.0.0)
// ---------------------------------------------------------------------------
// Best-effort: se o arquivo nao existir ou nao der para escrever,
// retorna NO e o tweak segue com o spoof em runtime + a pilula
// propria. Nunca crasha por causa disso.
static BOOL DI11WriteMobileGestaltSubtype(int subtype) {
    @try {
        NSMutableDictionary *plist = [NSMutableDictionary dictionaryWithContentsOfFile:kMobileGestaltCachePath];
        if (!plist) return NO;
        NSMutableDictionary *cacheExtra = plist[@"CacheExtra"];
        if (!cacheExtra) {
            cacheExtra = [NSMutableDictionary dictionary];
            plist[@"CacheExtra"] = cacheExtra;
        } else if (![cacheExtra isKindOfClass:[NSMutableDictionary class]]) {
            cacheExtra = [cacheExtra mutableCopy];
            plist[@"CacheExtra"] = cacheExtra;
        }
        NSMutableDictionary *nested = cacheExtra[@"oPeik/9e8lQWMszEjbPzng"];
        if (!nested) {
            nested = [NSMutableDictionary dictionary];
            cacheExtra[@"oPeik/9e8lQWMszEjbPzng"] = nested;
        } else if (![nested isKindOfClass:[NSMutableDictionary class]]) {
            nested = [nested mutableCopy];
            cacheExtra[@"oPeik/9e8lQWMszEjbPzng"] = nested;
        }
        nested[@"ArtworkDeviceSubType"] = @(subtype);
        return [plist writeToFile:kMobileGestaltCachePath atomically:YES];
    } @catch (NSException *e) {
        return NO;
    }
}

static BOOL DI11IsIPhone11(void) {
    size_t size = 0;
    sysctlbyname("hw.machine", NULL, &size, NULL, 0);
    if (size == 0) return NO;
    char *machine = malloc(size);
    if (!machine) return NO;
    sysctlbyname("hw.machine", machine, &size, NULL, 0);
    NSString *model = [NSString stringWithUTF8String:machine];
    free(machine);
    return [model isEqualToString:kSupportedMachine];
}

static BOOL DI11IsSupportedOS(void) {
    NSOperatingSystemVersion v = [[NSProcessInfo processInfo] operatingSystemVersion];
    if (v.majorVersion < 18) return NO;
    if (v.majorVersion == 18 && v.minorVersion > 5) return NO;
    return YES;
}

// ---------------------------------------------------------------------------
// Ilha propria (v1.1.0) — UIWindow com uma pilula preta, logo abaixo
// do notch. Visivel por padrao quando o tweak esta ligado e
// "Mostrar ilha sempre" esta ligado, mesmo sem musica/timer.
// Toque na pilula expande/recolhe. Sem animacoes da ilha da Apple:
// e uma pilula simples, honesta, que prova que a injecao funcionou
// e mostra hora + musica tocando quando houver.
// ---------------------------------------------------------------------------
@interface DI11IslandWindow : UIWindow
@end
@implementation DI11IslandWindow
- (UIView *)hitTest:(CGPoint)point withEvent:(UIEvent *)event {
    UIView *hit = [super hitTest:point withEvent:event];
    // Full-screen window must not block SpringBoard touches outside pill.
    return (hit == self || hit == self.rootViewController.view) ? nil : hit;
}
@end
static UIWindow *g_islandWindow = nil;
static void DI11CreateIsland(void);
static UIView *g_pill = nil;
static UILabel *g_pillLabel = nil;
static UILabel *g_pillSubLabel = nil;
static BOOL g_expanded = NO;
static NSTimer *g_islandTimer = nil;

static void DI11UpdateIslandContent(void) {
    if (!g_pillLabel || !g_pillSubLabel) return;
    NSString *title = @"Dynamic Island";
    NSString *sub = @"iPhone 11";
    MPMusicPlayerController *player = [MPMusicPlayerController systemMusicPlayer];
    if (player && player.playbackState == MPMusicPlaybackStatePlaying) {
        MPMediaItem *item = player.nowPlayingItem;
        if (item) {
            NSString *t = [item valueForProperty:MPMediaItemPropertyTitle];
            NSString *a = [item valueForProperty:MPMediaItemPropertyArtist];
            if (t) title = t;
            if (a) sub = a;
            else sub = @"Tocando agora";
        } else {
            sub = @"Tocando agora";
        }
    } else {
        NSDateFormatter *fmt = [[NSDateFormatter alloc] init];
        fmt.dateFormat = @"HH:mm";
        sub = [fmt stringFromDate:[NSDate date]];
    }
    g_pillLabel.text = title;
    g_pillSubLabel.text = sub;
}

static void DI11LayoutIsland(void) {
    if (!g_islandWindow || !g_pill) return;
    CGFloat screenW = 414.0;
    CGFloat y = 12.0 + g_yOffset; // logo abaixo do notch (VisibleIsland: 22.5 no iPhone 11)
    CGFloat w = g_expanded ? 360.0 : 126.0;
    CGFloat h = g_expanded ? 120.0 : 37.0;
    g_pill.frame = CGRectMake((screenW - w) / 2.0, y, w, h);
    g_pill.layer.cornerRadius = h / 2.0;
    g_pillLabel.frame = CGRectMake(16, g_expanded ? 14 : 0, w - 32, 20);
    g_pillLabel.hidden = !g_expanded && NO;
    g_pillSubLabel.frame = CGRectMake(16, g_expanded ? 38 : 18, w - 32, 16);
    g_pillSubLabel.hidden = !g_expanded;
    // Recolhida: so o titulo pequeno, centralizado; expandida: titulo + subtitulo.
    if (!g_expanded) {
        g_pillLabel.textAlignment = NSTextAlignmentCenter;
        g_pillLabel.frame = CGRectMake(8, 8, w - 16, 20);
        g_pillLabel.font = [UIFont boldSystemFontOfSize:11];
    } else {
        g_pillLabel.textAlignment = NSTextAlignmentLeft;
        g_pillLabel.font = [UIFont boldSystemFontOfSize:16];
    }
}

static void DI11IslandTapped(void) {
    g_expanded = !g_expanded;
    [UIView animateWithDuration:0.25 animations:^{
        DI11LayoutIsland();
    }];
    DI11UpdateIslandContent();
}

@interface DI11TapTarget : NSObject
- (void)handleTap:(UITapGestureRecognizer *)sender;
@end
@implementation DI11TapTarget
- (void)handleTap:(UITapGestureRecognizer *)sender {
    (void)sender;
    DI11IslandTapped();
}
@end
static DI11TapTarget *g_tapTarget = nil;

static void DI11UpdateIslandVisibility(void) {
    if (!g_islandWindow) { DI11CreateIsland(); if (!g_islandWindow) return; }
    BOOL shouldShow = g_enabled && g_isIPhone11;
    if (shouldShow && g_hideWhenIdle && !g_showAlways) {
        // hideWhenIdle sozinho, sem showAlways: esconde quando ocioso.
        MPMusicPlayerController *player = [MPMusicPlayerController systemMusicPlayer];
        BOOL playing = player && player.playbackState == MPMusicPlaybackStatePlaying;
        shouldShow = playing;
    }
    g_islandWindow.hidden = !shouldShow;
    if (shouldShow) {
        DI11LayoutIsland();
        DI11UpdateIslandContent();
    }
}

static void DI11CreateIsland(void) {
    if (g_islandWindow && !g_islandWindow.windowScene) {
        [g_islandTimer invalidate]; g_islandTimer = nil;
        g_islandWindow.hidden = YES; g_islandWindow = nil; g_pill = nil;
    }
    if (g_islandWindow || !g_enabled || !g_isIPhone11) return;
    UIWindow *win = nil;
    // iOS 18 SpringBoard: a UIWindow without a windowScene is never
    // composited (invisible) even with hidden=NO. Attach to the
    // foreground window scene when available.
    for (UIScene *scene in [UIApplication sharedApplication].connectedScenes) {
        if ([scene isKindOfClass:[UIWindowScene class]] &&
            scene.activationState == UISceneActivationStateForegroundActive) {
            win = [[DI11IslandWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
            break;
        }
    }
    if (!win) {
        for (UIScene *scene in [UIApplication sharedApplication].connectedScenes) {
            if ([scene isKindOfClass:[UIWindowScene class]]) {
                win = [[DI11IslandWindow alloc] initWithWindowScene:(UIWindowScene *)scene];
                break;
            }
        }
    }
    if (!win) return; // no scene yet: retries/prefsChanged will try again
    win.frame = [UIScreen mainScreen].bounds;
    win.windowLevel = UIWindowLevelStatusBar + 100;
    win.backgroundColor = [UIColor clearColor];
    win.userInteractionEnabled = YES;
    win.hidden = NO;

    UIView *pill = [[UIView alloc] init];
    pill.backgroundColor = [UIColor blackColor];
    pill.layer.cornerRadius = 18.5;
    pill.clipsToBounds = YES;
    pill.userInteractionEnabled = YES;

    UILabel *label = [[UILabel alloc] init];
    label.textColor = [UIColor whiteColor];
    label.font = [UIFont boldSystemFontOfSize:11];
    label.textAlignment = NSTextAlignmentCenter;
    label.text = @"Dynamic Island";
    [pill addSubview:label];

    UILabel *sub = [[UILabel alloc] init];
    sub.textColor = [UIColor lightGrayColor];
    sub.font = [UIFont systemFontOfSize:12];
    sub.textAlignment = NSTextAlignmentLeft;
    sub.text = @"iPhone 11";
    [pill addSubview:sub];

    if (!g_tapTarget) g_tapTarget = [[DI11TapTarget alloc] init];
    UITapGestureRecognizer *tap = [[UITapGestureRecognizer alloc]
        initWithTarget:g_tapTarget action:@selector(handleTap:)];
    [pill addGestureRecognizer:tap];
    UIViewController *vc = [[UIViewController alloc] init];
    vc.view.backgroundColor = [UIColor clearColor];
    vc.view.userInteractionEnabled = YES;
    win.rootViewController = vc;
    [vc.view addSubview:pill];
    g_islandWindow = win;
    g_pill = pill;
    g_pillLabel = label;
    g_pillSubLabel = sub;
    DI11LayoutIsland();
    win.hidden = NO;
    DI11UpdateIslandVisibility();
    g_islandTimer = [NSTimer scheduledTimerWithTimeInterval:2.0 repeats:YES block:^(NSTimer *t) {
        (void)t;
        DI11UpdateIslandContent();
        DI11UpdateIslandVisibility();
    }];
}

// ---------------------------------------------------------------------------
// MobileGestalt — MGCopyAnswer (mantido da v1.0.0, agora como apoio,
// nao como unico mecanismo: o cache escrito acima e o que cria a
// ilha da Apple no boot; o spoof em runtime cobre quem pergunta
// depois do boot).
// ---------------------------------------------------------------------------
static CFTypeRef (*orig_MGCopyAnswer)(CFStringRef key) = NULL;

static CFTypeRef hooked_MGCopyAnswer(CFStringRef key) {
    if (g_enabled && g_isIPhone11 && key != NULL) {
        if (CFStringCompare(key, (CFStringRef)kDynamicIslandGestaltKey, 0) == kCFCompareEqualTo) {
            return kCFBooleanTrue;
        }
        if (CFStringCompare(key, CFSTR("ArtworkDeviceSubType"), 0) == kCFCompareEqualTo) {
            int subtype = kSpoofedArtworkDeviceSubType;
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &subtype);
        }
    }
    if (orig_MGCopyAnswer) return orig_MGCopyAnswer(key);
    return NULL;
}

static BOOL (*orig_hasDynamicIsland)(id self, SEL _cmd) = NULL;
static BOOL hooked_hasDynamicIsland(id self, SEL _cmd) {
    if (g_enabled && g_isIPhone11) return YES;
    if (orig_hasDynamicIsland) return orig_hasDynamicIsland(self, _cmd);
    return NO;
}
static void DI11HookHasDynamicIslandIfPresent(void) {
    Class cls = objc_getClass("UIDevice");
    if (!cls) return;
    SEL sel = NSSelectorFromString(@"hasDynamicIsland");
    Method m = class_getInstanceMethod(cls, sel);
    if (!m) {
        sel = NSSelectorFromString(@"_hasDynamicIsland");
        m = class_getInstanceMethod(cls, sel);
        if (!m) return;
    }
    MSHookMessageEx(cls, sel, (IMP)&hooked_hasDynamicIsland, (IMP *)&orig_hasDynamicIsland);
}

// ---------------------------------------------------------------------------
// FIX RDAR:45025538 — UIScreen / status bar (mantido da v1.0.0)
// ---------------------------------------------------------------------------
%hook UIScreen
- (CGRect)bounds {
    CGRect r = %orig;
    if (g_enabled && g_isIPhone11 && g_rdarFixEnabled) {
        if (r.size.width != kNativeBoundsWidthPt || r.size.height != kNativeBoundsHeightPt) {
            return CGRectMake(0, 0, kNativeBoundsWidthPt, kNativeBoundsHeightPt);
        }
    }
    return r;
}
- (CGRect)nativeBounds {
    CGRect r = %orig;
    if (g_enabled && g_isIPhone11 && g_rdarFixEnabled) {
        BOOL heightOK = (r.size.height == kNativeCanvasHeightPx || r.size.height == kRdarFixCanvasHeightPx);
        if (r.size.width != kNativeCanvasWidthPx || !heightOK) {
            return CGRectMake(0, 0, kNativeCanvasWidthPx, kNativeCanvasHeightPx);
        }
    }
    return r;
}
- (CGFloat)nativeScale {
    CGFloat s = %orig;
    if (g_enabled && g_isIPhone11 && g_rdarFixEnabled && s != kNativeScale) return kNativeScale;
    return s;
}
%end

%hook UIApplication
- (CGRect)statusBarFrame {
    CGRect r = %orig;
    if (g_enabled && g_isIPhone11 && g_rdarFixEnabled) {
        if (r.size.height != kNativeStatusBarHeightPt) {
            r = CGRectMake(r.origin.x, r.origin.y + g_yOffset, r.size.width, kNativeStatusBarHeightPt);
        } else if (g_yOffset != 0) {
            r = CGRectMake(r.origin.x, r.origin.y + g_yOffset, r.size.width, r.size.height);
        }
    }
    return r;
}
%end

// ---------------------------------------------------------------------------
// Ilha da Apple, se ela aparecer — reposiciona como o VisibleIsland
// (SBSystemApertureWindow, y = 22.5 no iPhone 11, iPhone12,1).
// Sem isso a ilha da Apple ficaria no meio do notch.
// ---------------------------------------------------------------------------
@interface SBSystemApertureWindow : UIView
@end
@interface _SBSystemApertureMagiciansCurtainView : UIView
@end

%hook SBSystemApertureWindow
- (void)layoutSubviews {
    %orig;
    if (g_enabled && g_isIPhone11 && g_rdarFixEnabled) {
        CGRect frame = self.frame;
        frame.origin.y = 22.5;
        self.frame = frame;
    }
}
%end

%hook _SBSystemApertureMagiciansCurtainView
- (void)didMoveToWindow {
    if (g_enabled && g_isIPhone11 && g_rdarFixEnabled) {
        self.hidden = YES;
    } else {
        %orig;
    }
}
%end

// ---------------------------------------------------------------------------
// Reload de prefs via Darwin notification (do menu em Ajustes)
// ---------------------------------------------------------------------------
static void DI11PrefsChangedCallback(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef userInfo) {
    (void)center; (void)observer; (void)name; (void)object; (void)userInfo;
    DI11LoadPrefs();
    dispatch_async(dispatch_get_main_queue(), ^{
        DI11WriteMobileGestaltSubtype(g_enabled ? kSpoofedArtworkDeviceSubType : 0);
        DI11CreateIsland(); // v1.2.1: not only in %ctor
        DI11UpdateIslandVisibility();
        DI11LayoutIsland();
    });
}

// ---------------------------------------------------------------------------
// Inicializacao
// ---------------------------------------------------------------------------
%ctor {
    @autoreleasepool {
        DI11LoadPrefs();
        g_isIPhone11 = DI11IsIPhone11();
        if (!g_isIPhone11 || !DI11IsSupportedOS()) return;

        // 1) Escreve o cache do MobileGestalt de verdade (fix v1.1.0).
        //    So quando ligado; desligado, volta o subtype para 0
        //    (mesmo padrao do VisibleIsland). Best-effort.
        DI11WriteMobileGestaltSubtype(g_enabled ? kSpoofedArtworkDeviceSubType : 0);

        // 2) Spoof em runtime (apoio) + hasDynamicIsland.
        void *mgSymbol = MSFindSymbol(NULL, "_MGCopyAnswer");
        if (mgSymbol) {
            MSHookFunction(mgSymbol, (void *)&hooked_MGCopyAnswer, (void **)&orig_MGCopyAnswer);
        }
        DI11HookHasDynamicIslandIfPresent();

        // 3) Reload de prefs quando o menu em Ajustes mudar algo.
        CFNotificationCenterAddObserver(CFNotificationCenterGetDarwinNotifyCenter(), NULL,
            DI11PrefsChangedCallback, (CFStringRef)kPrefsChangedNotification, NULL,
            CFNotificationSuspensionBehaviorDeliverImmediately);

        // 4) Ilha propria: cria depois de 1,5 s, quando o SpringBoard
        //    ja montou a tela inicial.
        for (NSNumber *delay in @[@1.5, @3.0, @6.0, @12.0]) {
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)([delay doubleValue] * NSEC_PER_SEC)),
                dispatch_get_main_queue(), ^{
                    DI11CreateIsland();
                    DI11UpdateIslandVisibility();
                });
        }
    }
}
