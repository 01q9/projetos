# DirtyFrag fork diagnóstico A06 — build report

Data: 2026-12-13. Status: **APK buildado, NÃO testado em aparelho.**
Alvo: Galaxy A06 SM-A065M/DS, One UI 8.0, Android 16, kernel
6.6.82-android15-8-abA065MUBSECZG1-4k (KMI android15-6.6).

## O que é
Fork mínimo do mitschud/DirtyFrag v1.19 (HEAD 88dea67):
- versionName 1.19-a06diag, versionCode 37
- BootReceiver: autorun sempre bloqueado neste build (log v0-diag)
- lkm/dfroot.c: MODULE_VERSION marcador (source apenas)

## O que NÃO é
- O .ko android15-6.6 embutido é o pré-buildado upstream, sem mudança.
  Rebuild do LKM exige DDK android15-6.6, não feito nesta rodada.
- Não é correção do panic. É build diagnóstico seguro pra testar se o
  DirtyFrag v1.19 (com fix MTK reboot da 1.16) já resolve no A06,
  sem risco de autorun/bootloop.

## Build
Gradle daemon morre nesta VM (dispatch failure), então build manual:
cmake NDK r28c (nativo arm64), aapt2 compile/link, javac, d8,
zipalign, apksigner com keystore próprio do fork.
Script: build-manual.sh

## Artefato
- dirtyfrag-1.19-a06diag.apk, 511K
- SHA-256 bdbca4b8269f3b2b7587f0b61a700b2352bc2a7e4648554fdc13decddca072e5
- package df.root, minSdk 31, targetSdk 37, arm64-v8a
- Assinatura própria (não instala por cima do DirtyFrag oficial;
  desinstalar o anterior antes, manager diabl0w KernelSU mantido)

## Teste sugerido (um por vez, A06 aposentado)
1. Manager diabl0w KernelSU instalado, módulos desativados.
2. Instalar este APK, abrir, selecionar manager, Run exploit.
3. Success + sem reboot + manager Working = pegou.
4. Success + logo Samsung = panic pós-load, parar, foto do log.
Nunca Start on Boot/Autorun (bloqueado neste build de qualquer forma).
