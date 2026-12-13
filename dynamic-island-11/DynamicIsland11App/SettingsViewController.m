// DynamicIsland11 — app próprio de configurações (v1.2.1).
//
// Substitui o menu do PreferenceLoader, que nunca aparecia em
// Ajustes > Geral. O app é um app UIKit normal, instalado em
// /var/jb/Applications/DynamicIsland11.app, com ícone na tela inicial.
//
// IMPORTANTE — caminho das prefs: o tweak (Tweak.x) NÃO lê
// NSUserDefaults; ele lê direto o arquivo
//   /var/jb/Library/Preferences/com.lizi.dynamicisland11.plist
// com [NSDictionary dictionaryWithContentsOfFile:]. Por isso este
// app lê e escreve EXATAMENTE esse arquivo (NSMutableDictionary
// writeToFile:atomically:), e nunca standardUserDefaults. Depois de
// cada mudança, posta a Darwin notification
// com.lizi.dynamicisland11/prefsChanged para o tweak recarregar.
//
// Quando "enabled" muda, tenta também a mesma escrita no cache do
// MobileGestalt do RootListController antigo (CacheExtra ->
// oPeik/9e8lQWMszEjbPzng -> ArtworkDeviceSubType = 2556 ligado,
// 0 desligado). Best-effort: se falhar, não crasha e só avisa.
#import "SettingsViewController.h"
#import <objc/message.h>
#import <spawn.h>
#import <sys/wait.h>

static NSString * const kPrefsPath = @"/var/jb/Library/Preferences/com.lizi.dynamicisland11.plist";
static NSString * const kMGCachePath = @"/var/containers/Shared/SystemGroup/systemgroup.com.apple.mobilegestaltcache/Library/Caches/com.apple.MobileGestalt.plist";

@interface SettingsViewController ()
@property (nonatomic, strong) NSMutableDictionary *prefs;
@property (nonatomic, strong) UISwitch *enabledSwitch;
@property (nonatomic, strong) UISwitch *showAlwaysSwitch;
@property (nonatomic, strong) UISwitch *rdarFixSwitch;
@property (nonatomic, strong) UISwitch *hideWhenIdleSwitch;
@property (nonatomic, strong) UISlider *yOffsetSlider;
@property (nonatomic, strong) UILabel *yOffsetValueLabel;
@property (nonatomic, strong) UILabel *statusLabel;
@end

@implementation SettingsViewController

#pragma mark - Prefs

- (NSMutableDictionary *)loadPrefs {
    NSDictionary *disk = [NSDictionary dictionaryWithContentsOfFile:kPrefsPath];
    NSMutableDictionary *prefs = [NSMutableDictionary dictionary];
    prefs[@"enabled"] = disk[@"enabled"] ?: @YES;
    prefs[@"showAlways"] = disk[@"showAlways"] ?: @YES;
    prefs[@"rdarFix"] = disk[@"rdarFix"] ?: @YES;
    prefs[@"yOffset"] = disk[@"yOffset"] ?: @12;
    prefs[@"hideWhenIdle"] = disk[@"hideWhenIdle"] ?: @NO;
    return prefs;
}

- (BOOL)savePrefs {
    BOOL ok = [self.prefs writeToFile:kPrefsPath atomically:NO]; // v1.2.1 non-atomic
    CFNotificationCenterPostNotification(CFNotificationCenterGetDarwinNotifyCenter(),
        CFSTR("com.lizi.dynamicisland11/prefsChanged"), NULL, NULL, YES);
    self.statusLabel.text = ok ? @"Salvo." : @"Falha ao salvar o arquivo de prefs.";
    return ok;
}

+ (BOOL)writeMobileGestaltSubtype:(int)subtype {
    @try {
        NSMutableDictionary *plist = [NSMutableDictionary dictionaryWithContentsOfFile:kMGCachePath];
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
        return [plist writeToFile:kMGCachePath atomically:YES];
    } @catch (NSException *e) {
        return NO;
    }
}

#pragma mark - Respring

- (void)respringAsk:(id)sender {
    (void)sender;
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"Respring"
        message:@"Aplicar as mudanças e reiniciar o SpringBoard?"
        preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"Cancelar" style:UIAlertActionStyleCancel handler:nil]];
    [alert addAction:[UIAlertAction actionWithTitle:@"Respring" style:UIAlertActionStyleDestructive handler:^(UIAlertAction *action) {
        (void)action;
        [self respring];
    }]];
    [self presentViewController:alert animated:YES completion:nil];
}

- (void)respring {
    // v1.2.1: sbreload first (same as PowerApp, works rootless);
    // FBSSystemService below is only a fallback (no entitlements).
    for (NSString *path in @[@"/var/jb/usr/bin/sbreload", @"/usr/bin/sbreload"]) {
        if ([[NSFileManager defaultManager] isExecutableFileAtPath:path]) {
            pid_t pid = 0;
            const char *argv[] = {[path UTF8String], NULL};
            if (posix_spawn(&pid, [path UTF8String], NULL, NULL, (char *const *)argv, NULL) == 0) {
                self.statusLabel.text = @"Respring via sbreload...";
                return;
            }
        }
    }
    CFNotificationCenterPostNotification(CFNotificationCenterGetDarwinNotifyCenter(),
        CFSTR("com.lizi.dynamicisland11/prefsChanged"), NULL, NULL, YES);
    @try {
        Class svc = NSClassFromString(@"FBSSystemService");
        if (!svc) svc = NSClassFromString(@"FBSystemService");
        id inst = nil;
        if ([svc respondsToSelector:@selector(sharedService)]) {
            inst = [svc performSelector:@selector(sharedService)];
        } else if ([svc respondsToSelector:@selector(sharedInstance)]) {
            inst = [svc performSelector:@selector(sharedInstance)];
        }
        if (inst && [inst respondsToSelector:@selector(exitAndRelaunch:)]) {
            void (*msgSend)(id, SEL, BOOL) = (void (*)(id, SEL, BOOL))objc_msgSend;
            msgSend(inst, @selector(exitAndRelaunch:), YES);
        }
    } @catch (NSException *e) {
        // Sem FBSSystemService: o usuário dá respring pelo Dopamine/Sileo.
    }
}

#pragma mark - UI

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"DynamicIsland11";
    self.view.backgroundColor = [UIColor systemBackgroundColor];
    self.prefs = [self loadPrefs];

    UIBarButtonItem *respring = [[UIBarButtonItem alloc] initWithTitle:@"Respring"
        style:UIBarButtonItemStylePlain target:self action:@selector(respringAsk:)];
    self.navigationItem.rightBarButtonItem = respring;

    UIScrollView *scroll = [[UIScrollView alloc] init];
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:scroll];
    [NSLayoutConstraint activateConstraints:@[
        [scroll.topAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.topAnchor],
        [scroll.bottomAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.bottomAnchor],
        [scroll.leadingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.leadingAnchor],
        [scroll.trailingAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.trailingAnchor],
    ]];

    UIStackView *stack = [[UIStackView alloc] init];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.spacing = 16;
    stack.translatesAutoresizingMaskIntoConstraints = NO;
    [scroll addSubview:stack];
    [NSLayoutConstraint activateConstraints:@[
        [stack.topAnchor constraintEqualToAnchor:scroll.topAnchor constant:20],
        [stack.bottomAnchor constraintEqualToAnchor:scroll.bottomAnchor constant:-20],
        [stack.leadingAnchor constraintEqualToAnchor:scroll.leadingAnchor constant:20],
        [stack.trailingAnchor constraintEqualToAnchor:scroll.trailingAnchor constant:-20],
        [stack.widthAnchor constraintEqualToAnchor:scroll.widthAnchor constant:-40],
    ]];

    UILabel *header = [[UILabel alloc] init];
    header.text = @"Dynamic Island no iPhone 11\n(iOS 18.5, Dopamine 3.0)";
    header.numberOfLines = 0;
    header.font = [UIFont boldSystemFontOfSize:20];
    [stack addArrangedSubview:header];

    UILabel *hint = [[UILabel alloc] init];
    hint.text = @"Liga a Dynamic Island com o fix do rdar:45025538. Depois de mudar, toque em Respring.";
    hint.numberOfLines = 0;
    hint.font = [UIFont systemFontOfSize:14];
    hint.textColor = [UIColor secondaryLabelColor];
    [stack addArrangedSubview:hint];

    self.enabledSwitch = [self addSwitchRowToStack:stack
        label:@"Ativar Dynamic Island" key:@"enabled" action:@selector(switchChanged:)];
    self.showAlwaysSwitch = [self addSwitchRowToStack:stack
        label:@"Mostrar ilha sempre" key:@"showAlways" action:@selector(switchChanged:)];
    self.rdarFixSwitch = [self addSwitchRowToStack:stack
        label:@"Fix rdar:45025538" key:@"rdarFix" action:@selector(switchChanged:)];
    self.hideWhenIdleSwitch = [self addSwitchRowToStack:stack
        label:@"Esconder quando ociosa" key:@"hideWhenIdle" action:@selector(switchChanged:)];

    UILabel *sliderLabel = [[UILabel alloc] init];
    sliderLabel.text = @"Distância abaixo do notch";
    sliderLabel.font = [UIFont systemFontOfSize:17];
    [stack addArrangedSubview:sliderLabel];

    self.yOffsetSlider = [[UISlider alloc] init];
    self.yOffsetSlider.minimumValue = 0;
    self.yOffsetSlider.maximumValue = 30;
    self.yOffsetSlider.value = [self.prefs[@"yOffset"] floatValue];
    [self.yOffsetSlider addTarget:self action:@selector(sliderChanged:) forControlEvents:UIControlEventValueChanged];
    [stack addArrangedSubview:self.yOffsetSlider];

    self.yOffsetValueLabel = [[UILabel alloc] init];
    self.yOffsetValueLabel.text = [NSString stringWithFormat:@"%.0f", [self.prefs[@"yOffset"] floatValue]];
    self.yOffsetValueLabel.font = [UIFont systemFontOfSize:14];
    self.yOffsetValueLabel.textColor = [UIColor secondaryLabelColor];
    [stack addArrangedSubview:self.yOffsetValueLabel];

    UIButton *respringButton = [UIButton buttonWithType:UIButtonTypeSystem];
    [respringButton setTitle:@"Respring" forState:UIControlStateNormal];
    respringButton.titleLabel.font = [UIFont boldSystemFontOfSize:18];
    [respringButton addTarget:self action:@selector(respringAsk:) forControlEvents:UIControlEventTouchUpInside];
    [stack addArrangedSubview:respringButton];

    self.statusLabel = [[UILabel alloc] init];
    self.statusLabel.text = @"";
    self.statusLabel.numberOfLines = 0;
    self.statusLabel.font = [UIFont systemFontOfSize:13];
    self.statusLabel.textColor = [UIColor secondaryLabelColor];
    [stack addArrangedSubview:self.statusLabel];
}

- (UISwitch *)addSwitchRowToStack:(UIStackView *)stack label:(NSString *)label key:(NSString *)key action:(SEL)action {
    UIStackView *row = [[UIStackView alloc] init];
    row.axis = UILayoutConstraintAxisHorizontal;
    row.distribution = UIStackViewDistributionEqualSpacing;
    row.alignment = UIStackViewAlignmentCenter;

    UILabel *text = [[UILabel alloc] init];
    text.text = label;
    text.font = [UIFont systemFontOfSize:17];
    [row addArrangedSubview:text];

    UISwitch *sw = [[UISwitch alloc] init];
    sw.on = [self.prefs[key] boolValue];
    // O nome da chave vai no accessibilityIdentifier do switch.
    sw.accessibilityIdentifier = key;
    [sw addTarget:self action:action forControlEvents:UIControlEventValueChanged];
    [row addArrangedSubview:sw];

    [stack addArrangedSubview:row];
    return sw;
}

#pragma mark - Actions

- (void)switchChanged:(UISwitch *)sender {
    NSString *key = sender.accessibilityIdentifier;
    if (!key) return;
    self.prefs[key] = @(sender.on);
    BOOL ok = [self savePrefs];
    if (ok && [key isEqualToString:@"enabled"]) {
        BOOL mgOk = [SettingsViewController writeMobileGestaltSubtype:sender.on ? 2556 : 0];
        self.statusLabel.text = mgOk ? @"Salvo. MobileGestalt atualizado." : @"Salvo. (MobileGestalt não pôde ser escrito — dê respring e teste.)";
    }
}

- (void)sliderChanged:(UISlider *)sender {
    float v = roundf(sender.value);
    self.prefs[@"yOffset"] = @(v);
    self.yOffsetValueLabel.text = [NSString stringWithFormat:@"%.0f", v];
    [self savePrefs];
}

@end
