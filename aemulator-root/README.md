# Root no A-Emulator Plus (Android antigo)

VM Android 1.5-4.2 (ex.: Samsung GT-I9000): em VM settings > Root method escolhe
ChainsDD Superuser, para a VM, em Choose installer ZIP seleciona
Superuser-3.1.3-arm-signed.zip, Save e reinicia a VM por completo.
Dentro do guest aparece o app Superuser; confirma com `su -c id` no terminal
da VM, aprovando o pedido, resultado uid=0.

Zip original ChainsDD 3.1.3 ARM (manager + su), sha256
2b401b8e38c112bab1da034ca7fad06e2b5663922e0d79a6d947af04a8290295.
Fonte indicada na docs/magisk.md do somerandomusernam2/AEmulator-Plus.
Nao testado em aparelho ainda.
