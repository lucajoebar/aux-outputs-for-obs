Mittente OMT del plugin, in C++ e senza librerie esterne. Segue il protocollo 1.0 pubblicato in
https://github.com/openmediatransport/libomtnet (PROTOCOL.md) e, dove il documento non basta, il comportamento di libomtnet.

- `omt_sender.*`: connessioni, compressione e invio
- `omt_announce.*`: annuncio in rete (DNS-SD di Windows e macOS, discovery server di OMT)
- `omt_socket.hpp`: differenze tra i socket dei vari sistemi
- `vmx/`: codec VMX, copiato da https://github.com/openmediatransport/libvmx (commit 31724bb, licenza MIT). Unica modifica, in
  `vmxcodec.h`: con `VMX_STATIC` le funzioni non vengono esportate. Per aggiornarlo si ricopiano i file e si rifà quella modifica.

libomt non si usa perché contiene un runtime .NET, che nel processo di OBS si troverebbe accanto a quello del plugin OMT
ufficiale. La prova con il ricevitore ufficiale è in `tests/`.
