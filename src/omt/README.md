libomt.h: interfaccia C di Open Media Transport (https://github.com/openmediatransport/libomt), licenza MIT
(LICENSE.txt). Le librerie libomt e libvmx vengono scaricate dalla release ufficiale durante la build e
installate accanto al plugin.

Unica modifica a libomt.h: il `#pragma comment(lib, "libomt.lib")` è racchiuso in `#ifndef OMT_NO_AUTOLINK`,
perché il plugin carica libomt a runtime invece di collegarla.
